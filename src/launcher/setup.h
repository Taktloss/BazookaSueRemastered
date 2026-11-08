// Spieldaten einrichten: Quelle prüfen (CD-Abbild oder Ordner) und ein Abbild einmalig in den
// Benutzerordner auslesen. Dort liest der Port die Daten wie aus einem entpackten Ordner
// (docs/launcher.md).
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>

namespace bs::setup {

enum class Kind { None, Folder, Image };

struct Check {
    Kind kind = Kind::None;
    bool ok = false;
    bool has_cd_audio = false;  // Rohabbild mit Audiospur
    std::string message;        // für die Anzeige (UTF-8)
};

// Ordner: DEMO.EXE vorhanden und passend zum Build. Abbild: ISO 9660 lesbar, DEMO.EXE darin.
Check check_source(const std::filesystem::path &source);

// Zielordner für ausgelesene Abbilder (SDL-Pref-Pfad „Spieldaten“).
std::filesystem::path install_dir();

// Ist das Abbild schon vollständig nach install_dir() ausgelesen?
bool installed(const std::filesystem::path &image);

struct Progress {
    std::atomic<uint64_t> done{0}, total{0};
    std::atomic<bool> cancel{false}, finished{false}, failed{false};
    std::string error;  // gültig, sobald finished && failed
};
// Liest alle Dateien des Abbilds nach install_dir() aus; blockiert (im eigenen Thread aufrufen).
void install(const std::filesystem::path &image, Progress &p);

// Ordner, aus dem das Spiel liest: der Ordner selbst bzw. install_dir() bei einem Abbild.
std::filesystem::path game_dir_for(const std::filesystem::path &source);

}  // namespace bs::setup
