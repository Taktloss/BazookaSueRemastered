// Rekompilat der DEMO.EXE (Spielcode) zur Laufzeit laden und beim Nutzer erzeugen.
//
// Der Port enthält den Spielcode nicht. Die Einrichtung übersetzt die DEMO.EXE von der CD des Nutzers
// einmalig mit SR und NASM (build()), das Ergebnis liegt im Pref-Ordner „Spielcode“. Beim Start lädt
// load() das ELF64-Objekt an die feste Adresse, die der Port beim Bauen erwartet (recomp/symbols.py),
// und prüft, dass alle Symbole dort liegen.
#pragma once

#include <atomic>
#include <filesystem>
#include <string>

namespace bs::game_code {

// Ort, an dem die Einrichtung den Spielcode ablegt: BS_SPIELCODE, sonst Pref-Ordner „Spielcode“.
std::filesystem::path cache_path();

// Spielcode, der geladen wird: in Entwicklungs-Builds build/recomp/DEMO.o, sonst cache_path().
std::filesystem::path path();

// Prüft ohne zu laden, ob file (leer: path()) existiert und zu diesem Port passt. Fehlertext in *why.
bool ready(std::string *why = nullptr, const std::filesystem::path &file = {});

// Legt die Prüfsumme neben file ab (build()); ready() und load() vergleichen sie.
bool write_checksum(const std::filesystem::path &file);

// Lädt den Spielcode. Fehlertext in *why.
bool load(std::string *why);

struct Progress {
    std::atomic<int> step{0}, steps{6};
    std::atomic<bool> finished{false}, failed{false};
    std::string error;  // gültig, sobald finished && failed
};

// Übersetzt game_dir/DEMO.EXE nach cache_path(). Blockiert (einige Sekunden), für einen Hintergrund-Thread.
void build(const std::filesystem::path &game_dir, Progress &p);

}  // namespace bs::game_code
