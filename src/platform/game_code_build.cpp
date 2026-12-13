// Spielcode beim Nutzer erzeugen: dieselben Schritte wie recomp/build-x64.sh (SR, Nacharbeit, NASM),
// die Python-Hilfen (expand_sci.py, fix_data_refs.py, compact_source.py, repair_short_jumps.py) hier
// in C++. Ergebnis muss Byte für Byte dem beim Bauen erzeugten Objekt entsprechen; load() prüft das
// über die Symboladressen.
//
// Werkzeuge: <Programmordner>/rekompilierer/ mit SR(.exe), nasm(.exe), SR.cfg, x64/ (eigene .sci/.inc)
// und x64-support/ (SR-Makros); in Entwicklungs-Builds die Pfade aus dem Build.
#include "platform/game_code.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#endif

namespace bs::game_code {
namespace fs = std::filesystem;
namespace {

#ifdef _WIN32
constexpr const char *kExe = ".exe";
#else
constexpr const char *kExe = "";
#endif

struct Tools {
    fs::path sr, nasm, recomp, support;  // recomp: SR.cfg und x64/
};

bool find_tools(Tools &t, std::string &why) {
    std::error_code ec;
    if (const char *b = SDL_GetBasePath()) {
        const fs::path r = fs::path(std::u8string(reinterpret_cast<const char8_t *>(b))) / "rekompilierer";
        if (fs::is_directory(r, ec)) {
            t = {r / (std::string("SR") + kExe), r / (std::string("nasm") + kExe), r, r / "x64-support"};
            return true;
        }
    }
#ifdef BS_DEV_SR
    (void)why;
    t = {BS_DEV_SR, "nasm", BS_DEV_RECOMP, BS_DEV_SR_SUPPORT};
    return true;
#else
    why = "Ordner „rekompilierer“ neben dem Programm fehlt";
    return false;
#endif
}

bool read_file(const fs::path &p, std::string &out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}

bool write_file(const fs::path &p, const std::string &s) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << s;
    return bool(f);
}

// Programm im Ordner cwd starten, Ausgabe nach log (stdout und stderr), Exit-Code zurück (-1: Start
// fehlgeschlagen).
int run(const fs::path &exe, const std::vector<std::string> &args, const fs::path &cwd, const fs::path &log) {
#ifdef _WIN32
    std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    for (const std::string &a : args) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, a.c_str(), -1, nullptr, 0);
        std::wstring w(size_t(n > 0 ? n - 1 : 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, a.c_str(), -1, w.data(), n);
        cmd += L" \"" + w + L"\"";
    }
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE out = CreateFileW(log.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = si.hStdError = out;
    PROCESS_INFORMATION pi{};
    const bool ok = CreateProcessW(exe.wstring().c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                   nullptr, cwd.wstring().c_str(), &si, &pi);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (!ok) return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return int(code);
#else
    // fork statt posix_spawn: das Arbeitsverzeichnis per posix_spawn_file_actions_addchdir_np gibt es
    // erst ab glibc 2.29, das Paket soll auch auf älteren Systemen laufen. Im Kind nur
    // async-signal-sichere Aufrufe (der Aufrufer ist ein Thread des Startmenüs).
    std::vector<std::string> all{exe.string()};
    all.insert(all.end(), args.begin(), args.end());
    std::vector<char *> argv;
    for (auto &a : all) argv.push_back(a.data());
    argv.push_back(nullptr);
    const std::string dir = cwd.string(), out = log.string();
    const bool path = exe.has_parent_path();
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        const int fd = open(out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (chdir(dir.c_str()) != 0 || fd < 0 || dup2(fd, 1) < 0 || dup2(fd, 2) < 0) _exit(127);
        if (path) execv(argv[0], argv.data());
        else execvp(argv[0], argv.data());
        _exit(127);
    }
    int st = 0;
    if (waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
#endif
}

// --- LE-Datei (wie tools/exe/lefile.py, nur was expand_sci braucht) --------------------------------

struct Le {
    std::string d;
    struct Obj {
        uint32_t vsize, base, first_page, num_pages;
        std::string data;
    };
    std::vector<Obj> objs;
    std::set<uint32_t> targets;
    std::map<uint32_t, uint32_t> sites;  // off32-Stelle -> Ziel

    uint32_t u32(size_t o) const {
        uint32_t v;
        std::memcpy(&v, d.data() + o, 4);
        return v;
    }
    uint16_t u16(size_t o) const { return uint16_t(uint8_t(d[o]) | uint8_t(d[o + 1]) << 8); }
    uint8_t u8(size_t o) const { return uint8_t(d[o]); }

    bool parse(std::string &why) {
        if (d.size() < 0x40 || d.compare(0, 2, "MZ") != 0) return why = "DEMO.EXE: kein MZ-Kopf", false;
        const size_t L = u32(0x3C);
        if (L + 0xAC > d.size() || d.compare(L, 2, "LE") != 0) return why = "DEMO.EXE: kein LE-Kopf", false;
        const uint32_t num_pages = u32(L + 0x14), page = u32(L + 0x28), last = u32(L + 0x2C);
        const uint32_t ot = u32(L + 0x40), no = u32(L + 0x44), pm = u32(L + 0x48), fpt = u32(L + 0x68),
                       frt = u32(L + 0x6C), data_off = u32(L + 0x80);
        for (uint32_t i = 0; i < no; ++i) {
            const size_t e = L + ot + i * 24;
            Obj o{u32(e), u32(e + 4), u32(e + 12), u32(e + 16), {}};
            for (uint32_t k = 0; k < o.num_pages; ++k) {
                const size_t m = L + pm + 4 * (o.first_page + k - 1);
                const uint32_t num = u8(m) << 16 | u8(m + 1) << 8 | u8(m + 2), typ = u8(m + 3);
                std::string pd;
                if (typ == 3) pd.assign(page, '\0');
                else if (typ == 0) {
                    const size_t size = num == num_pages ? last : page, off = data_off + size_t(num - 1) * page;
                    if (off + size > d.size()) return why = "DEMO.EXE beschädigt", false;
                    pd = d.substr(off, size);
                } else return why = "DEMO.EXE: Seitentyp nicht unterstützt", false;
                if (k + 1 < o.num_pages) pd.resize(page, '\0');
                o.data += pd;
            }
            o.data.resize(std::min<size_t>(o.data.size(), o.vsize));
            objs.push_back(std::move(o));
        }
        for (uint32_t i = 0; i < num_pages; ++i) {
            const uint32_t lp = i + 1;
            int obj = -1;
            for (size_t k = 0; k < objs.size(); ++k)
                if (objs[k].first_page <= lp && lp < objs[k].first_page + objs[k].num_pages) obj = int(k);
            if (obj < 0) return why = "DEMO.EXE: Seite ohne Objekt", false;
            size_t p = L + frt + u32(L + fpt + 4 * i);
            const size_t end = L + frt + u32(L + fpt + 4 * (i + 1));
            while (p < end) {
                const uint8_t src = u8(p), flg = u8(p + 1);
                p += 2;
                std::vector<int16_t> offs;
                int nsrc = -1;
                if (src & 0x20) nsrc = u8(p++);
                else offs.push_back(int16_t(u16(p))), p += 2;
                if (flg & 3) return why = "DEMO.EXE: externe Fixups nicht unterstützt", false;
                uint32_t tobj;
                if (flg & 0x40) tobj = u16(p), p += 2;
                else tobj = u8(p++);
                bool has_off = (src & 0xF) != 2;
                uint32_t toff = 0;
                if (has_off) {
                    if (flg & 0x10) toff = u32(p), p += 4;
                    else toff = u16(p), p += 2;
                }
                if (flg & 4) return why = "DEMO.EXE: additive Fixups nicht unterstützt", false;
                for (int k = 0; k < nsrc; ++k) offs.push_back(int16_t(u16(p))), p += 2;
                if (!has_off || tobj < 1 || tobj > objs.size()) continue;
                const Obj &o = objs[size_t(obj)];
                for (int16_t so : offs) {
                    const uint32_t s = o.base + (lp - o.first_page) * page + uint32_t(int32_t(so));
                    const uint32_t t = objs[tobj - 1].base + toff;
                    targets.insert(t);
                    if ((src & 0xF) == 7) sites[s] = t;
                }
            }
            if (p != end) return why = "DEMO.EXE: Fixup-Tabelle beschädigt", false;
        }
        return true;
    }

    int byte_at(uint32_t a) const {
        for (const Obj &o : objs)
            if (a >= o.base && a - o.base < o.data.size()) return uint8_t(o.data[a - o.base]);
        return -1;
    }
};

bool parse_hex(const std::string &s, size_t &i, uint32_t &v) {
    const size_t b = i;
    v = 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        const int h = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (h < 0) break;
        v = v * 16 + uint32_t(h);
    }
    return i > b;
}

// {DATA:loc_A-loc_B} -> Bytes aus der EXE (expand_sci.py)
bool expand(const Le &le, uint32_t start, uint32_t end, std::string &out) {
    char buf[32];
    std::vector<int> run;
    auto flush = [&] {
        if (run.empty()) return;
        out += "|db ";
        for (size_t k = 0; k < run.size(); ++k) {
            std::snprintf(buf, sizeof buf, "%s0x%02X", k ? ", " : "", run[k]);
            out += buf;
        }
        run.clear();
    };
    std::snprintf(buf, sizeof buf, "loc_%X:", start);
    out += buf;
    for (uint32_t a = start; a < end;) {
        if (a != start && le.targets.count(a)) {
            flush();
            std::snprintf(buf, sizeof buf, "|loc_%X:", a);
            out += buf;
        }
        if (auto it = le.sites.find(a); it != le.sites.end() && a + 4 <= end) {
            flush();
            std::snprintf(buf, sizeof buf, "|dd loc_%X", it->second);
            out += buf;
            a += 4;
            continue;
        }
        const int b = le.byte_at(a);
        if (b < 0) return false;
        run.push_back(b);
        if (run.size() == 16) flush();
        ++a;
    }
    flush();
    return true;
}

bool expand_sci(const Le &le, const std::string &in, std::string &out) {
    static const std::string tag = "{DATA:loc_";
    out.clear();
    size_t i = 0;
    for (size_t p; (p = in.find(tag, i)) != std::string::npos;) {
        size_t q = p + tag.size();
        uint32_t a, b;
        if (!parse_hex(in, q, a) || in.compare(q, 5, "-loc_") != 0) return false;
        q += 5;
        if (!parse_hex(in, q, b) || q >= in.size() || in[q] != '}') return false;
        out.append(in, i, p - i);
        if (!expand(le, a, b, out)) return false;
        i = q + 1;
    }
    out.append(in, i);
    return true;
}

// "(loc_S + (k))" im Datenbereich eines Ersatzes -> "(loc_A + (S+k-A))" (fix_data_refs.py)
std::string fix_data_refs(const std::string &s, const std::map<uint32_t, std::pair<uint32_t, uint32_t>> &ranges) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    char buf[48];
    for (size_t p; (p = s.find("(loc_", i)) != std::string::npos;) {
        size_t q = p + 5;
        uint32_t loc, k = 0;
        bool ok = parse_hex(s, q, loc) && s.compare(q, 4, " + (") == 0;
        if (ok) {
            q += 4;
            const size_t d = q;
            while (q < s.size() && std::isdigit(uint8_t(s[q]))) k = k * 10 + uint32_t(s[q] - '0'), ++q;
            ok = q > d && s.compare(q, 2, "))") == 0;
        }
        auto it = ok ? ranges.find(loc) : ranges.end();
        if (it == ranges.end() || loc + k < it->second.first || loc + k >= it->second.second) {
            out.append(s, i, p + 5 - i);
            i = p + 5;
            continue;
        }
        const uint32_t a = it->second.first;
        std::snprintf(buf, sizeof buf, "(loc_%X + (%u))", a, loc + k - a);
        out.append(s, i, p - i);
        out += buf;
        i = q + 2;
    }
    out.append(s, i);
    return out;
}

// SR unter Windows schreibt CRLF; wie unter Linux weiterarbeiten, damit NASM dasselbe Objekt erzeugt
std::string lf(std::string s) {
    std::erase(s, '\r');
    return s;
}

std::vector<std::string> lines(const std::string &s) {
    std::vector<std::string> v;
    size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find('\n', i);
        e = e == std::string::npos ? s.size() : e + 1;
        v.push_back(s.substr(i, e - i));
        i = e;
    }
    return v;
}

// gleiche aufeinanderfolgende db-Zeilen zu "times n" (compact_source.py)
std::string compact(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    std::string rep;
    size_t n = 0;
    auto trim_eq = [](const std::string &l, const char *w) {
        size_t a = l.find_first_not_of(" \t\r\n"), b = l.find_last_not_of(" \t\r\n");
        return a != std::string::npos && l.compare(a, b - a + 1, w) == 0;
    };
    auto flush = [&] {
        if (n == 0) return;
        if (trim_eq(rep, "resb 1")) out += "resb " + std::to_string(n) + "\n";
        else if (n <= 2) for (size_t k = 0; k < n; ++k) out += rep;
        else out += "times " + std::to_string(n) + " " + rep;
    };
    for (const std::string &l : lines(s)) {
        if (n && l == rep) {
            ++n;
            continue;
        }
        flush();
        if (l.rfind("db ", 0) == 0 || trim_eq(l, "resb 1")) rep = l, n = 1;
        else rep.clear(), n = 0, out += l;
    }
    flush();
    return out;
}

// "short jump is out of range" -> langer Sprung (repair_short_jumps.py)
std::string near_jump(const std::string &l) {
    if (l.rfind("jmp short ", 0) == 0) return "jmp" + l.substr(9);
    const size_t sp = l.find(' ');
    const std::string first = l.substr(0, sp + 1);
    std::string second = l.substr(sp + 1);
    second.erase(0, second.find_first_not_of(" \t"));
    if (first.rfind("j", 0) == 0 && second.rfind("short ", 0) == 0) return first + "near " + second.substr(6);
    return first + "near " + second;
}

bool repair_short_jumps(const fs::path &dir, const std::string &errors) {
    std::map<fs::path, std::set<size_t>> fix;
    for (const std::string &l : lines(errors)) {
        const size_t a = l.find(':'), b = a == std::string::npos ? a : l.find(':', a + 1);
        if (b == std::string::npos) continue;
        const bool num = b > a + 1 && std::all_of(l.begin() + long(a) + 1, l.begin() + long(b), [](char c) { return c >= '0' && c <= '9'; });
        if (num && l.compare(b + 1, 34, " error: short jump is out of range") == 0)
            fix[dir / l.substr(0, a)].insert(size_t(std::stoul(l.substr(a + 1, b - a - 1))));
        else if (l.find(" error: ") != std::string::npos) return false;  // anderer Fehler: nicht reparierbar
    }
    for (const auto &[file, nums] : fix) {
        std::string s;
        if (!read_file(file, s)) return false;
        auto v = lines(s);
        std::string out;
        for (size_t k = 0; k < v.size(); ++k) out += nums.count(k + 1) ? near_jump(v[k]) : v[k];
        if (!write_file(file, out)) return false;
    }
    return !fix.empty();
}

// Zeile, die mit from beginnt (whole: genau from), durch to ersetzen; Rest der Zeile bleibt
bool replace_line(std::string &s, const std::string &from, const std::string &to, bool whole = true) {
    const size_t p = s.find("\n" + from + (whole ? "\n" : ""));
    if (p == std::string::npos) return false;
    s.replace(p + 1, from.size(), to);
    return true;
}

}  // namespace

void build(const fs::path &game_dir, Progress &p) {
    auto fail = [&](std::string msg) {
        p.error = std::move(msg);
        p.failed = true;
        p.finished = true;
    };
    Tools t;
    std::string why;
    if (!find_tools(t, why)) return fail(why);
    const fs::path target = cache_path(), work = target.parent_path() / "arbeit";
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::create_directories(work, ec);
    if (ec) return fail("Ordner " + work.string() + " lässt sich nicht anlegen");

    // 1. EXE lesen, Steuerdateien und Makros in den Arbeitsordner (alles relativ, auch für NASM)
    p.step = 1;
    Le le;
    fs::path exe = game_dir / "DEMO.EXE";
    for (const auto &e : fs::directory_iterator(game_dir, ec)) {  // Groß-/Kleinschreibung egal
        std::string n = e.path().filename().string();
        for (char &c : n) c = char(std::toupper(uint8_t(c)));
        if (n == "DEMO.EXE") exe = e.path();
    }
    if (!read_file(exe, le.d)) return fail("DEMO.EXE nicht lesbar (" + exe.string() + ")");
    if (!le.parse(why)) return fail(why);
    if (!write_file(work / "DEMO.EXE", le.d)) return fail("Schreibfehler im Arbeitsordner");
    fs::copy_file(t.recomp / "SR.cfg", work / "SR.cfg", fs::copy_options::overwrite_existing, ec);
    if (ec) return fail("SR.cfg fehlt");
    for (const fs::path &dir : {t.recomp / "x64", t.support}) {
        for (const auto &e : fs::directory_iterator(dir, ec)) {
            const std::string ext = e.path().extension().string();
            if (ext == ".inc") fs::copy_file(e.path(), work / e.path().filename(), fs::copy_options::overwrite_existing, ec);
            if (ext != ".sci") continue;
            std::string in, out;
            if (!read_file(e.path(), in) || !expand_sci(le, in, out) || !write_file(work / e.path().filename(), out))
                return fail("Steuerdatei " + e.path().filename().string() + " nicht verarbeitbar");
        }
        if (ec) return fail("Werkzeugordner unvollständig: " + dir.string());
    }

    // 2. SR
    p.step = 2;
    if (run(t.sr, {"DEMO.EXE", "DEMO.asm"}, work, work / "sr.log") != 0) return fail("SR fehlgeschlagen (" + (work / "sr.log").string() + ")");

    // 3. Nacharbeit wie build-x64.sh
    p.step = 3;
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> ranges;
    {
        std::string sci;
        read_file(t.recomp / "x64" / "instruction_replacements.sci", sci);
        for (const std::string &l : lines(sci)) {
            size_t i = 0;
            uint32_t s, a, b;
            if (l.rfind("loc_", 0) != 0) continue;
            i = 4;
            if (!parse_hex(l, i, s) || i >= l.size() || l[i] != ',') continue;
            const size_t d = l.find("{DATA:loc_");
            if (d == std::string::npos) continue;
            i = d + 10;
            if (parse_hex(l, i, a) && l.compare(i, 5, "-loc_") == 0 && (i += 5, parse_hex(l, i, b))) ranges[s] = {a, b};
        }
    }
    for (const auto &e : fs::directory_iterator(work, ec)) {
        const std::string n = e.path().filename().string();
        if (n.rfind("seg", 0) != 0 || e.path().extension() != ".inc") continue;
        std::string s;
        if (!read_file(e.path(), s) || !write_file(e.path(), compact(fix_data_refs(lf(s), ranges))))
            return fail("Nacharbeit an " + n + " fehlgeschlagen");
    }
    std::string asm_;
    if (!read_file(work / "DEMO.asm", asm_) || (asm_ = lf(asm_)).empty() ||
        !replace_line(asm_, "section cseg01 progbits alloc exec nowrite", "section cseg01 progbits alloc exec write", false) ||
        !replace_line(asm_, "%include \"seg01.inc\"",
                      "global bs_code_begin, bs_code_end\nbs_code_begin:\n%include \"seg01.inc\"\nbs_code_end:") ||
        !write_file(work / "DEMO.asm", asm_))
        return fail("DEMO.asm hat nicht die erwartete Form");

    // 4. NASM, kurze Sprünge bei Bedarf verlängern
    bool ok = false;
    for (int pass = 1; pass <= 3 && !ok; ++pass) {
        p.step = 3 + pass;
        fs::remove(work / "a.a", ec);
        ok = run(t.nasm, {"-felf64", "-O1", "-w+orphan-labels", "-w-number-overflow", "-Z", "a.a", "DEMO.asm", "-o", "DEMO.o"},
                 work, work / "nasm.log") == 0;
        if (ok) break;
        std::string err;
        read_file(work / "a.a", err);
        if (!repair_short_jumps(work, err)) return fail("NASM fehlgeschlagen (" + (work / "a.a").string() + ")");
    }
    if (!ok) return fail("NASM fehlgeschlagen (" + (work / "a.a").string() + ")");

    fs::rename(work / "DEMO.o", target, ec);
    if (ec) return fail("Spielcode lässt sich nicht ablegen: " + target.string());
    if (!ready(&why, target)) return fail(why);
    fs::remove_all(work, ec);
    p.finished = true;
}

}  // namespace bs::game_code
