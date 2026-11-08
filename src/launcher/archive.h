// Archiv der gestrichenen Inhalte (Port, nicht im Original): Filme, Musik, Sprachzeilen und
// Geräusche auf der CD, die kein Skript benutzt (docs/cut_content.md, docs/archive.md).
// Die Liste entsteht zur Laufzeit aus den Spieldaten des Nutzers; im Repo stehen nur eigene
// Beschreibungen.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace bs::archive {

enum class Kind { Film, Music, Speech, Sound };

struct Item {
    Kind kind;
    std::string name;   // Anzeige, z. B. „TRAILER2.FLC“ oder „037\S0370100.WAV“
    std::string dos;    // DOS-Pfad für Musik („C:\MIDI\…“), sonst leer
    std::filesystem::path file;
    std::string note;   // eigene Beschreibung (leer, wenn nichts Besonderes bekannt ist)
};

// Durchsucht das Spielverzeichnis; Dateien, deren Name in keinem Skript (CODE, INTRO/CODE) vorkommt.
std::vector<Item> scan(const std::filesystem::path &game_dir);

}  // namespace bs::archive
