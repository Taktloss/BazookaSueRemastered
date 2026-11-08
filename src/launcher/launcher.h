// Startmenü (Dear ImGui): Spieldaten (CD-Abbild oder Ordner) und CD-Musik wählen, Optionen,
// einmaliges Einrichten aus dem Abbild. Erscheint, wenn der Port ohne Spielverzeichnis startet.
// Auswahl bleibt in launcher.cfg im Benutzerordner (docs/launcher.md).
#pragma once

#include <filesystem>
#include <optional>

namespace bs::launcher {

struct Choice {
    std::filesystem::path game_dir;   // Ordner, aus dem das Spiel liest
    std::filesystem::path cd_source;  // Rohabbild oder Ordner mit trackNN.wav; leer = stumm
    bool intro = true;
    bool fullscreen = false;
};

// Zeigt das Menü; nullopt, wenn der Nutzer es schließt, ohne zu spielen.
std::optional<Choice> run();

}  // namespace bs::launcher
