#include "game/subtitles.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <vector>

#include "dos/vfs.h"
#include "platform/log.h"

namespace bs::subtitles {

// Die Skripte schreiben den Apostroph als " (0x22): „ich bin"s“, „is"n“, „nun "aben“; dasselbe
// Zeichen steht auch für echte Anführungszeichen („"Swampie"“). Zwischen zwei Buchstaben und ohne
// passendes Gegenstück wird es zum Apostroph, ein Paar (öffnend vor, schließend nach einem Wort)
// bleibt. Text in CP437.
std::string fix_apostrophes(std::string t) {
    auto letter = [](unsigned char c) {
        return std::isalpha(c) || c == 0x81 || c == 0x84 || c == 0x8E || c == 0x94 || c == 0x99 || c == 0x9A || c == 0xE1;
    };
    const size_t n = t.size();
    auto at = [&](size_t i) -> unsigned char { return i < n ? static_cast<unsigned char>(t[i]) : 0; };
    std::vector<size_t> open;
    for (size_t i = 0; i < n; ++i) {
        if (t[i] != '"') continue;
        const bool before = i > 0 && letter(at(i - 1)), after = letter(at(i + 1));
        if (before && after) t[i] = '\'';
        else if (after) open.push_back(i);  // öffnend (oder Apostroph am Wortanfang)
        else if (before || (i > 0 && std::ispunct(at(i - 1)))) {
            if (!open.empty()) open.pop_back();  // schließt das letzte öffnende: echtes Paar
            else t[i] = '\'';
        }
    }
    for (size_t i : open) t[i] = '\'';
    return t;
}
namespace {

// Operanden je Skriptbefehl 0x00–0x5A (docs/formats/code.md, tools/formats/bs_code.py) [B]:
// b/S/P 1 Byte, w/v/h/n 2, d/u/j/o/f/l 4, z nullterminiert, X Sonderfall (DEBUG, PLAY_ANIM_FILE).
constexpr const char *kOps[0x5B] = {
    "", "jP", "vd", "dd", "bj", "bj", "vdj", "hb", "h", "X", "", "v", "u", "j", "j", "P", "flh", "h",
    "", "", "", "", "hb", "o", "", "", "hb", "S", "S", "h", "hj", "h", "h", "", "h", "Shb", "b", "h",
    "S", "hbb", "z", "dv", "j", "dd", "dd", "", "u", "uu", "", "", "X", "vv", "vdj", "", "vdj", "", "",
    "n", "n", "vv", "", "dd", "dd", "hh", "", "nz", "n", "z", "", "S", "S", "hh", "hw", "S", "S", "b",
    "", "", "n", "n", "z", "nbb", "nbb", "nb", "nb", "b", "", "n", "uv", "", ""};
constexpr uint8_t kGosub = 0x0D, kGoto = 0x0E, kSetText = 0x28, kSampleLoad = 0x41;

struct Insn {
    uint8_t op = 0;
    uint32_t size = 0, jump = 0;  // jump: erster j-Operand
    std::string text;             // erster z-Operand (CP437)
};

uint32_t u32(const std::vector<uint8_t> &d, size_t p) {
    return d[p] | d[p + 1] << 8 | d[p + 2] << 16 | uint32_t(d[p + 3]) << 24;
}

// Ein Befehl ab pc in d[0, end); false bei unbekanntem Befehl oder Überlauf.
bool decode(const std::vector<uint8_t> &d, size_t pc, size_t end, Insn &in) {
    const size_t start = pc;
    if (pc >= end || d[pc] > 0x5A) return false;
    in = {};
    in.op = d[pc++];
    auto need = [&](size_t n) { return pc + n <= end; };
    auto zstr = [&](std::string *out) {
        const auto *p = static_cast<const uint8_t *>(std::memchr(d.data() + pc, 0, end - pc));
        if (!p) return false;
        const size_t n = size_t(p - (d.data() + pc));
        if (out) out->assign(reinterpret_cast<const char *>(d.data() + pc), n);
        pc += n + 1;
        return true;
    };
    if (in.op == 0x09) {  // DEBUG: Unterbefehl, 0x5D/0x5E mit 4 × u16
        if (!need(1)) return false;
        const uint8_t sub = d[pc++];
        if (sub == 0x5D || sub == 0x5E) pc += 8;
    } else if (in.op == 0x32) {  // PLAY_ANIM_FILE: Flags bestimmen die Operanden
        if (!need(1)) return false;
        const uint8_t f = d[pc++];
        if (f & 0x20) pc += 4;
        if (f & 0x10) {
            if (!zstr(nullptr)) return false;
        } else {
            pc += (f & 0x02) ? 2 : 4;
        }
    } else {
        for (const char *k = kOps[in.op]; *k; ++k) {
            if (*k == 'z') {
                if (!zstr(in.text.empty() ? &in.text : nullptr)) return false;
                continue;
            }
            const size_t n = std::strchr("bSP", *k) ? 1 : std::strchr("wvhn", *k) ? 2 : 4;
            if (!need(n)) return false;
            if (*k == 'j' && in.jump == 0) in.jump = u32(d, pc);
            pc += n;
        }
    }
    if (pc > end) return false;
    in.size = uint32_t(pc - start);
    return true;
}

using Page = std::vector<std::string>;
std::unordered_map<std::string, std::vector<Page>> g_lines;  // WAV (Großbuchstaben) → Seiten

std::string key(std::string s) {
    for (char &c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}

// Sucht in einem Skript das Muster des Compilers für Sprachzeilen:
//   IF_VAR_EQ var[6], 1, @Sprache ; GOTO @Text
//   Sprache: … SAMPLE_LOAD n, "<wav>" … GOTO @Ende
//   Text:    SET_TEXT "…" … GOSUB (zeigt eine Seite) … bis @Ende
int scan(const std::vector<uint8_t> &d) {
    static const uint8_t pat[] = {0x06, 0x06, 0x00, 0x01, 0x00, 0x00, 0x00};
    int found = 0;
    for (size_t i = 0; i + 16 <= d.size(); ++i) {
        if (std::memcmp(d.data() + i, pat, sizeof pat) != 0 || d[i + 11] != kGoto) continue;
        const uint32_t speech = u32(d, i + 7), text = u32(d, i + 12);
        if (speech >= text || text < 5 || text > d.size() || d[text - 5] != kGoto) continue;
        const uint32_t end = u32(d, text - 4);
        if (end <= text || end > d.size()) continue;
        std::vector<std::string> wavs;
        Insn in;
        for (size_t pc = speech; pc < text && decode(d, pc, text, in); pc += in.size)
            if (in.op == kSampleLoad) wavs.push_back(key(in.text));
        std::vector<Page> pages(1);
        for (size_t pc = text; pc < end && decode(d, pc, end, in); pc += in.size) {
            if (in.op == kSetText) pages.back().push_back(vfs::cp437_to_utf8(fix_apostrophes(in.text)));
            else if (in.op == kGosub && !pages.back().empty()) pages.emplace_back();
        }
        if (pages.back().empty()) pages.pop_back();
        if (wavs.empty() || pages.empty()) continue;
        for (const auto &w : wavs) g_lines[w] = pages;
        ++found;
    }
    return found;
}

// Laufender Untertitel
std::string g_wav;
std::vector<Page> g_pages;
std::vector<double> g_until;  // Ende jeder Seite in Sekunden ab Start
uint64_t g_start = 0;

}  // namespace

void load(const std::filesystem::path &code_file) {
    std::ifstream f(code_file, std::ios::binary);
    const std::vector<uint8_t> blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    int found = 0;
    // Records: Kopf 0x20 Byte (u32 Länge, …, Typ 'S' = Skript bei +9), Daten danach (code.md §1) [B]
    for (size_t off = 0; off + 0x20 <= blob.size();) {
        const uint32_t size = u32(blob, off);
        if (std::memcmp(blob.data() + off, "Compiled", 8) == 0 || off + 0x20 + size > blob.size()) break;
        if (blob[off + 9] == 'S') {
            std::vector<uint8_t> d(blob.begin() + off + 0x20, blob.begin() + off + 0x20 + size);
            found += scan(d);
        }
        off += 0x20 + size;
    }
    log::info("Untertitel: %d Sprachzeilen, %zu Aufnahmen mit Text", found, g_lines.size());
}

void start(const std::string &wav, double seconds) {
    const auto it = g_lines.find(key(wav));
    if (it == g_lines.end()) return;
    g_wav = it->first;
    g_pages = it->second;
    // Seiten anteilig nach Textlänge über die Dauer der Aufnahme verteilen
    size_t total = 0;
    for (const auto &p : g_pages)
        for (const auto &l : p) total += l.size() + 1;
    g_until.clear();
    double t = 0;
    for (const auto &p : g_pages) {
        size_t n = 0;
        for (const auto &l : p) n += l.size() + 1;
        t += seconds * double(n) / double(total ? total : 1);
        g_until.push_back(t);
    }
    g_start = SDL_GetTicksNS();
}

void stop(const std::string &wav) {
    if (!g_wav.empty() && key(wav) == g_wav) g_wav.clear(), g_pages.clear();
}

bool sue_speaking() {
    const auto slash = g_wav.find_last_of('\\');
    const size_t i = slash == std::string::npos ? 0 : slash + 1;
    return i < g_wav.size() && g_wav[i] == 'S';
}

std::vector<std::string> current() {
    if (g_pages.empty()) return {};
    const double t = double(SDL_GetTicksNS() - g_start) / 1e9;
    for (size_t i = 0; i < g_pages.size(); ++i)
        if (t < g_until[i]) return g_pages[i];
    // Etwas nachlaufen lassen, falls die Aufnahme länger dauert als gemessen
    return t < g_until.back() + 0.5 ? g_pages.back() : std::vector<std::string>{};
}

}  // namespace bs::subtitles
