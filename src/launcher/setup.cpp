#include "launcher/setup.h"

#include <SDL3/SDL.h>

#include <fstream>
#include <vector>

#include "dos/vfs.h"
#include "launcher/iso9660.h"

#ifndef BS_DEMO_EXE_SIZE
#define BS_DEMO_EXE_SIZE 0
#endif

namespace bs::setup {
namespace fs = std::filesystem;
namespace {

constexpr const char *kMarker = ".bs_installiert";
constexpr uint64_t kExeSize = BS_DEMO_EXE_SIZE;  // Größe der DEMO.EXE, aus der gebaut wurde

fs::path from_utf8(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string exe_mismatch(uint64_t size) {
    if (kExeSize == 0 || size == kExeSize) return {};
    return "DEMO.EXE hat " + std::to_string(size) + " Byte, der Port wurde aber aus einer mit " +
           std::to_string(kExeSize) + " Byte gebaut (andere Version?)";
}

// Kennung eines Abbilds für die Markierung: Pfad und Größe.
std::string image_id(const fs::path &image) {
    std::error_code ec;
    const auto size = fs::file_size(image, ec);
    const auto s = fs::absolute(image, ec).u8string();
    return std::string(s.begin(), s.end()) + "\n" + std::to_string(ec ? 0 : size);
}

}  // namespace

fs::path install_dir() {
    char *pref = SDL_GetPrefPath("BazookaSueRemastered", "Spieldaten");
    fs::path p = pref ? fs::path(std::u8string(reinterpret_cast<const char8_t *>(pref))) : fs::path("Spieldaten");
    SDL_free(pref);
    return p;
}

Check check_source(const fs::path &source) {
    Check c;
    std::error_code ec;
    if (source.empty()) {
        c.message = "Noch keine Spieldaten gewählt.";
        return c;
    }
    if (fs::is_directory(source, ec)) {
        c.kind = Kind::Folder;
        const fs::path exe = vfs::child(source, "DEMO.EXE");
        if (!fs::is_regular_file(exe, ec)) {
            c.message = "In diesem Ordner fehlt DEMO.EXE - bitte den Hauptordner der CD wählen.";
            return c;
        }
        if (auto m = exe_mismatch(fs::file_size(exe, ec)); !m.empty()) {
            c.message = m;
            return c;
        }
        c.ok = true;
        c.message = "Ordner mit Spieldaten erkannt.";
        return c;
    }
    if (!fs::is_regular_file(source, ec)) {
        c.message = "Datei oder Ordner nicht gefunden.";
        return c;
    }
    c.kind = Kind::Image;
    iso::Image img;
    if (!img.open(source)) {
        c.message = "Kein lesbares CD-Abbild: " + img.error() + ".";
        return c;
    }
    uint64_t exe = 0;
    bool found = false;
    img.walk([&](const iso::Entry &e) {
        if (!e.dir && e.raw_path == "DEMO.EXE") found = true, exe = e.size;
    });
    if (!found) {
        c.message = "Im Abbild fehlt DEMO.EXE - ist das die Bazooka-Sue-CD?";
        return c;
    }
    if (auto m = exe_mismatch(exe); !m.empty()) {
        c.message = m;
        return c;
    }
    c.ok = true;
    c.has_cd_audio = img.raw();
    c.message = img.raw() ? "CD-Abbild erkannt (mit CD-Musik)."
                          : "CD-Abbild erkannt (nur Daten, ohne CD-Musik).";
    if (installed(source)) c.message += " Spieldaten sind bereits eingerichtet.";
    return c;
}

bool installed(const fs::path &image) {
    std::ifstream f(install_dir() / kMarker, std::ios::binary);
    if (!f) return false;
    const std::string have((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return have == image_id(image);
}

fs::path game_dir_for(const fs::path &source) {
    std::error_code ec;
    return fs::is_directory(source, ec) ? source : install_dir();
}

void install(const fs::path &image, Progress &p) {
    auto fail = [&](std::string msg) {
        p.error = std::move(msg);
        p.failed = true;
        p.finished = true;
    };
    iso::Image img;
    if (!img.open(image)) return fail(img.error());
    std::vector<iso::Entry> files;
    uint64_t total = 0;
    if (!img.walk([&](const iso::Entry &e) {
            files.push_back(e);
            if (!e.dir) total += e.size;
        }))
        return fail("Verzeichnisbaum des Abbilds ist beschädigt");
    p.total = total;

    const fs::path dst = install_dir();
    std::error_code ec;
    fs::remove(dst / kMarker, ec);  // erst nach vollständigem Auslesen wieder setzen
    std::vector<uint8_t> buf(2048 * 256);
    for (const iso::Entry &e : files) {
        if (p.cancel) return fail("abgebrochen");
        // Namen auf der CD sind CP437 (wie tools/inventory/bs_extract.py, docs/inventory.md §4)
        const fs::path target = dst / from_utf8(vfs::cp437_to_utf8(e.raw_path));
        if (e.dir) {
            fs::create_directories(target, ec);
            if (ec) return fail("Ordner " + vfs::cp437_to_utf8(e.raw_path) + " lässt sich nicht anlegen");
            continue;
        }
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out) return fail("Datei " + vfs::cp437_to_utf8(e.raw_path) + " lässt sich nicht schreiben");
        uint32_t lba = e.lba, left = e.size;
        while (left > 0) {
            if (p.cancel) return fail("abgebrochen");
            const uint32_t n = left < buf.size() ? left : uint32_t(buf.size());
            if (!img.read(lba, n, buf.data())) return fail("Lesefehler im Abbild");
            out.write(reinterpret_cast<const char *>(buf.data()), n);
            lba += n / 2048;
            left -= n;
            p.done += n;
        }
        if (!out) return fail("Schreibfehler (Platte voll?)");
    }
    std::ofstream(dst / kMarker, std::ios::binary) << image_id(image);
    p.finished = true;
}

}  // namespace bs::setup
