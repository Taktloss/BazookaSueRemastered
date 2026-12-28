#include "platform/game_code.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <unordered_map>
#include <vector>

#include "platform/game_code_table.h"
#include "platform/vmem.h"

namespace bs::game_code {
namespace fs = std::filesystem;
namespace {

constexpr uintptr_t kBase = 0x20000000;  // wie BASE in recomp/symbols.py
#ifndef _WIN32
// Unter Linux gehört der Bereich zum Programmabbild (--section-start, CMakeLists.txt), sonst legt der
// Kernel ab und zu den Heap (brk) dorthin: gemessen bei 5 von 1200 Starts.
constexpr size_t kAreaSize = 0x400000;
__attribute__((section(".spielcode,\"aw\",@nobits#"), used)) alignas(4096) uint8_t g_area[kAreaSize];
#endif

// Bereich für den Spielcode, les- und schreibbar, mit Nullen gefüllt
bool reserve(size_t size) {
#ifndef _WIN32
    return uintptr_t(g_area) == kBase && size <= kAreaSize;
#else
    return vmem::alloc_at(kBase, size);
#endif
}

constexpr uint32_t SHF_ALLOC = 2, SHT_SYMTAB = 2, SHT_RELA = 4, SHT_NOBITS = 8;
constexpr uint16_t SHN_UNDEF = 0, SHN_ABS = 0xFFF1;
constexpr uint32_t R_64 = 1, R_PC32 = 2, R_PLT32 = 4, R_32 = 10, R_32S = 11;

template <class T> T rd(const std::vector<uint8_t> &d, size_t off) {
    T v;
    std::memcpy(&v, d.data() + off, sizeof v);
    return v;
}

struct Section {
    uint32_t name, type;
    uint64_t flags, offset, size;
    uint32_t link, info;
    uint64_t entsize;
    uintptr_t addr = 0;  // geladen, 0 = nicht geladen
};

struct Sym {
    std::string name;
    uint16_t shndx;
    uint64_t value;
    bool global;
};

struct Object {
    std::vector<uint8_t> d;
    std::vector<Section> secs;
    std::vector<Sym> syms;
    uint32_t symtab = 0;
    uintptr_t end = kBase;
};

bool parse(const fs::path &file, Object &o, std::string &why) {
    std::ifstream f(file, std::ios::binary);
    if (!f) return why = "Spielcode fehlt (" + file.string() + ")", false;
    o.d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    const auto &d = o.d;
    if (d.size() < 0x40 || std::memcmp(d.data(), "\x7f" "ELF\x02\x01", 6) != 0 || rd<uint16_t>(d, 0x12) != 62)
        return why = "Spielcode ist kein x86-64-ELF-Objekt", false;
    const uint64_t shoff = rd<uint64_t>(d, 0x28);
    const uint16_t shentsize = rd<uint16_t>(d, 0x3A), shnum = rd<uint16_t>(d, 0x3C);
    if (shentsize != 64 || shoff + uint64_t(shnum) * 64 > d.size()) return why = "Spielcode beschädigt", false;
    uintptr_t cur = kBase;
    for (unsigned i = 0; i < shnum; ++i) {
        const size_t h = shoff + i * 64;
        Section s{rd<uint32_t>(d, h), rd<uint32_t>(d, h + 4), rd<uint64_t>(d, h + 8), rd<uint64_t>(d, h + 0x18),
                  rd<uint64_t>(d, h + 0x20), rd<uint32_t>(d, h + 0x28), rd<uint32_t>(d, h + 0x2C),
                  rd<uint64_t>(d, h + 0x38)};
        if (s.type != SHT_NOBITS && s.offset + s.size > d.size()) return why = "Spielcode beschädigt", false;
        if (s.flags & SHF_ALLOC) {  // Regel wie recomp/symbols.py
            cur = (cur + 0xFFF) & ~uintptr_t(0xFFF);
            s.addr = cur;
            cur += s.size;
        }
        if (s.type == SHT_SYMTAB) o.symtab = i;
        o.secs.push_back(s);
    }
    o.end = cur;
    if (!o.symtab) return why = "Spielcode ohne Symboltabelle", false;
    const Section &st = o.secs[o.symtab], &str = o.secs[st.link];
    for (uint64_t k = 0; k < st.size / 24; ++k) {
        const size_t e = st.offset + k * 24;
        const uint32_t n = rd<uint32_t>(d, e);
        if (n >= str.size) return why = "Spielcode beschädigt", false;
        o.syms.push_back({reinterpret_cast<const char *>(d.data() + str.offset + n), rd<uint16_t>(d, e + 6),
                          rd<uint64_t>(d, e + 8), (d[e + 4] >> 4) == 1});
    }
    return true;
}

uintptr_t sym_addr(const Object &o, const Sym &s) {
    if (s.shndx == SHN_ABS) return s.value;
    if (s.shndx < o.secs.size() && o.secs[s.shndx].addr) return o.secs[s.shndx].addr + s.value;
    return 0;
}

// Liegen alle Symbole dort, wo der Port sie beim Bauen festgelegt hat?
bool matches(const Object &o, std::string &why) {
    if (o.end != kEnd) return why = "Spielcode passt nicht zu diesem Port (andere Größe)", false;
    std::unordered_map<std::string, uintptr_t> have;
    for (const Sym &s : o.syms)
        if (s.global && s.shndx != SHN_UNDEF) have[s.name] = sym_addr(o, s);
    for (size_t i = 0; i < kNumExports; ++i) {
        auto it = have.find(kExports[i].name);
        if (it == have.end() || it->second != kExports[i].addr)
            return why = std::string("Spielcode passt nicht zu diesem Port (") + kExports[i].name + ")", false;
    }
    return true;
}

// FNV-1a, 64 Bit: erkennt beschädigte Dateien
std::string checksum(const std::vector<uint8_t> &d) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint8_t b : d) h = (h ^ b) * 0x100000001b3ull;
    char s[17];
    std::snprintf(s, sizeof s, "%016llx", (unsigned long long)h);
    return s;
}

fs::path sum_path(fs::path file) { return file += ".pruefsumme"; }

// Gilt für den Spielcode, den die Einrichtung abgelegt hat. Entwicklungs-Builds und BS_SPIELCODE
// haben keine Prüfsumme und werden ohne geladen.
bool intact(const Object &o, const fs::path &file, std::string &why) {
    std::ifstream f(sum_path(file));
    std::string want;
    if (!(f >> want)) {
        const char *e = std::getenv("BS_SPIELCODE");
        if ((e && *e) || file != cache_path()) return true;
        return why = "Spielcode ohne Prüfsumme (ältere Version)", false;
    }
    return want == checksum(o.d) || (why = "Spielcode beschädigt (Prüfsumme)", false);
}

}  // namespace

bool write_checksum(const fs::path &file) {
    std::ifstream f(file, std::ios::binary);
    const std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::ofstream out(sum_path(file), std::ios::trunc);
    out << checksum(d) << '\n';
    return !d.empty() && bool(out.flush());
}

fs::path cache_path() {
    if (const char *e = std::getenv("BS_SPIELCODE"); e && *e) return e;
    char *p = SDL_GetPrefPath("BazookaSueRemastered", "Spielcode");
    fs::path r = p ? fs::path(std::u8string(reinterpret_cast<const char8_t *>(p))) : fs::path("Spielcode");
    SDL_free(p);
    return r / "DEMO.o";
}

fs::path path() {
#ifdef BS_DEV_GAME_CODE
    std::error_code ec;
    if (!std::getenv("BS_SPIELCODE") && fs::is_regular_file(BS_DEV_GAME_CODE, ec)) return BS_DEV_GAME_CODE;
#endif
    return cache_path();
}

bool ready(std::string *why, const fs::path &file) {
    std::string w;
    Object o;
    const fs::path f = file.empty() ? path() : file;
    const bool ok = parse(f, o, w) && intact(o, f, w) && matches(o, w);
    if (why) *why = w;
    return ok;
}

bool load(std::string *why) {
    std::string dummy;
    std::string &w = why ? *why : dummy;
    Object o;
    const fs::path file = path();
    if (!parse(file, o, w) || !intact(o, file, w) || !matches(o, w)) return false;
    const size_t g = vmem::granularity(), size = (o.end - kBase + g - 1) / g * g;
    if (!reserve(size)) return w = "Adressbereich für den Spielcode ist belegt", false;
    for (const Section &s : o.secs)
        if (s.addr && s.type != SHT_NOBITS) std::memcpy(reinterpret_cast<void *>(s.addr), o.d.data() + s.offset, s.size);

    std::unordered_map<std::string, uintptr_t> imports;
    for (size_t i = 0; i < kNumImports; ++i) imports[kImports[i].name] = kImports[i].addr;
    std::vector<uintptr_t> addr(o.syms.size());
    for (size_t k = 0; k < o.syms.size(); ++k) {
        const Sym &s = o.syms[k];
        if (s.shndx != SHN_UNDEF) addr[k] = sym_addr(o, s);
        else if (k != 0) {
            auto it = imports.find(s.name);
            if (it == imports.end()) return w = "Spielcode braucht unbekanntes Symbol " + s.name, false;
            addr[k] = it->second;
        }
    }
    for (const Section &r : o.secs) {
        if (r.type != SHT_RELA || r.link != o.symtab || r.info >= o.secs.size() || !o.secs[r.info].addr) continue;
        const uintptr_t base = o.secs[r.info].addr;
        for (uint64_t k = 0; k < r.size / 24; ++k) {
            const size_t e = r.offset + k * 24;
            const uint64_t off = rd<uint64_t>(o.d, e), info = rd<uint64_t>(o.d, e + 8);
            const int64_t add = rd<int64_t>(o.d, e + 16);
            const uint32_t type = uint32_t(info), si = uint32_t(info >> 32);
            if (si >= addr.size() || off + 4 > o.secs[r.info].size) return w = "Spielcode beschädigt", false;
            const uintptr_t P = base + off;
            const int64_t S = int64_t(addr[si]), v = type == R_PC32 || type == R_PLT32 ? S + add - int64_t(P) : S + add;
            void *at = reinterpret_cast<void *>(P);
            if (type == R_64) {
                std::memcpy(at, &v, 8);
                continue;
            }
            const bool fits = type == R_32 ? v >= 0 && v <= int64_t(UINT32_MAX) : v >= INT32_MIN && v <= INT32_MAX;
            if ((type != R_32 && type != R_32S && type != R_PC32 && type != R_PLT32) || !fits)
                return w = "Spielcode: Relokation " + std::to_string(type) + " nicht ladbar", false;
            const uint32_t v32 = uint32_t(v);
            std::memcpy(at, &v32, 4);
        }
    }
    if (!vmem::make_code_writable(reinterpret_cast<void *>(kBase), reinterpret_cast<void *>(kBase + size)))
        return w = "Spielcode lässt sich nicht ausführbar machen", false;
    return true;
}

}  // namespace bs::game_code
