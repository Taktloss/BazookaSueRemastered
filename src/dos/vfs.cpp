#include "dos/vfs.h"

#include <cstdint>
#include <map>
#include <system_error>
#include <vector>

#include "platform/log.h"

namespace fs = std::filesystem;

namespace bs::vfs {
namespace {

using log::Channel;

fs::path g_game, g_save;

// CP437 0x80–0xFF als Unicode (IBM-Codepage 437).
constexpr char32_t kCp437High[128] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF,
    0x00EE, 0x00EC, 0x00C4, 0x00C5, 0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
    0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192, 0x00E1, 0x00ED, 0x00F3, 0x00FA,
    0x00F1, 0x00D1, 0x00AA, 0x00BA, 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557,
    0x255D, 0x255C, 0x255B, 0x2510, 0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
    0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567, 0x2568, 0x2564, 0x2565, 0x2559,
    0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4,
    0x221E, 0x03C6, 0x03B5, 0x2229, 0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
    0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0,
};

// Großschreibung wie DOS (Länderinfo Codepage 437): ASCII und die Umlaute mit Großbuchstaben.
uint8_t dos_upper(uint8_t c) {
    if (c >= 'a' && c <= 'z') return uint8_t(c - 32);
    switch (c) {
        case 0x81: return 0x9A;  // ü
        case 0x84: return 0x8E;  // ä
        case 0x94: return 0x99;  // ö
        case 0x82: return 0x90;  // é
        case 0x86: return 0x8F;  // å
        case 0x87: return 0x80;  // ç
        case 0x91: return 0x92;  // æ
        case 0xA4: return 0xA5;  // ñ
        default: return c;
    }
}

std::string dos_key(const std::string &cp437) {
    std::string k;
    for (unsigned char c : cp437) k.push_back(char(dos_upper(c)));
    return k;
}

// UTF-8 -> CP437; nicht darstellbare Zeichen werden zu '?'.
std::string utf8_to_cp437(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        char32_t cp;
        int n;
        if (c < 0x80) cp = c, n = 1;
        else if ((c >> 5) == 6) cp = c & 0x1F, n = 2;
        else if ((c >> 4) == 14) cp = c & 0x0F, n = 3;
        else cp = c & 0x07, n = 4;
        for (int j = 1; j < n && i + j < s.size(); ++j) cp = (cp << 6) | (s[i + j] & 0x3F);
        i += n;
        if (cp < 0x80) {
            out.push_back(char(cp));
            continue;
        }
        char mapped = '?';
        for (int j = 0; j < 128; ++j)
            if (kCp437High[j] == cp) mapped = char(0x80 + j);
        out.push_back(mapped);
    }
    return out;
}

// Pfadteile eines DOS-Pfads (ohne Laufwerk, ohne leere Teile und ".").
std::vector<std::string> split(const char *dos_path) {
    std::string p(dos_path);
    if (p.size() >= 2 && p[1] == ':') p.erase(0, 2);
    std::vector<std::string> parts;
    std::string cur;
    auto flush = [&] {
        if (cur == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (!cur.empty() && cur != ".") {
            parts.push_back(cur);
        }
        cur.clear();
    };
    for (char c : p) {
        if (c == '\\' || c == '/') flush();
        else cur.push_back(c);
    }
    flush();
    return parts;
}

// Sucht in dir einen Eintrag, dessen Name nach DOS-Regeln gleich name ist.
std::optional<fs::path> match(const fs::path &dir, const std::string &name) {
    const std::string want = dos_key(name);
    std::error_code ec;
    for (const auto &e : fs::directory_iterator(dir, ec)) {
        const std::string host = e.path().filename().string();
        if (dos_key(utf8_to_cp437(host)) == want || dos_key(host) == want) return e.path();
    }
    return std::nullopt;
}

// Löst parts unter root auf. Nicht gefundene Teile ab missing_from werden (für neue Dateien)
// in UTF-8 umgesetzt angehängt, wenn allow_missing gilt.
std::optional<fs::path> resolve(const fs::path &root, const std::vector<std::string> &parts,
                                bool allow_missing) {
    fs::path cur = root;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (auto m = match(cur, parts[i])) {
            cur = *m;
        } else if (allow_missing) {
            for (size_t j = i; j < parts.size(); ++j) cur /= cp437_to_utf8(dos_key(parts[j]));
            return cur;
        } else {
            return std::nullopt;
        }
    }
    return cur;
}

}  // namespace

void init(const fs::path &game_dir, const fs::path &save_dir) {
    g_game = game_dir;
    g_save = save_dir;
    std::error_code ec;
    fs::create_directories(g_save, ec);
    if (ec) log::fatal("Speicherverzeichnis %s: %s", log::u8(g_save).c_str(), ec.message().c_str());
    log::info("Spieldaten: %s", log::u8(g_game).c_str());
    log::info("Spielstände/Einstellungen: %s", log::u8(g_save).c_str());
}

std::optional<fs::path> find(const char *dos_path) {
    const auto parts = split(dos_path);
    std::error_code ec;
    if (auto p = resolve(g_save, parts, false); p && fs::is_regular_file(*p, ec)) return p;
    if (auto p = resolve(g_game, parts, false); p && fs::exists(*p, ec)) return p;
    return std::nullopt;
}

std::optional<fs::path> find_saved(const char *dos_path) {
    std::error_code ec;
    if (auto p = resolve(g_save, split(dos_path), false); p && fs::is_regular_file(*p, ec)) return p;
    return std::nullopt;
}

std::optional<fs::path> writable(const char *dos_path, bool copy_original) {
    const auto parts = split(dos_path);
    if (parts.empty()) return std::nullopt;
    auto target = resolve(g_save, parts, true);
    if (!target) return std::nullopt;
    std::error_code ec;
    fs::create_directories(target->parent_path(), ec);
    if (copy_original && !fs::exists(*target, ec)) {
        if (auto orig = resolve(g_game, parts, false); orig && fs::is_regular_file(*orig, ec)) {
            fs::copy_file(*orig, *target, ec);
            if (ec) return std::nullopt;
            fs::permissions(*target, fs::perms::owner_read | fs::perms::owner_write,
                            fs::perm_options::add, ec);
            log::trace(Channel::Dos, "Original kopiert: %s", log::u8(*target).c_str());
        }
    }
    return target;
}

bool remove(const char *dos_path) {
    auto p = resolve(g_save, split(dos_path), false);
    std::error_code ec;
    return p && fs::remove(*p, ec);
}

std::string dos_name(const fs::path &file) {
    const std::string host = file.filename().string();
    const std::string conv = utf8_to_cp437(host);
    return dos_key(conv.find('?') == std::string::npos ? conv : host);  // '?': war schon CP437
}

std::string dos_upper_text(const std::string &cp437) { return dos_key(cp437); }

fs::path child(const fs::path &dir, const char *name) {
    if (auto p = resolve(dir, split(name), false)) return *p;
    return dir / name;
}

std::string cp437_to_utf8(const std::string &s) {
    std::string out;
    for (unsigned char c : s) {
        if (c < 0x80) {
            out.push_back(char(c));
            continue;
        }
        const char32_t cp = kCp437High[c - 0x80];
        if (cp < 0x800) {
            out.push_back(char(0xC0 | (cp >> 6)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(char(0xE0 | (cp >> 12)));
            out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(char(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

}  // namespace bs::vfs
