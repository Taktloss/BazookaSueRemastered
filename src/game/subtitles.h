// Untertitel für die Sprachausgabe (Port, nicht im Original).
// Das Spiel hat zu jeder Sprachzeile denselben Text im Skript: Zweig „Sprache aus“ (var[6] != 1) mit
// SET_TEXT-Zeilen. Beim Start liest der Port CODE und ordnet jedem Sprach-WAV seine Textseiten zu;
// spielt die Engine das WAV ab, zeigt das Overlay den Text (docs/subtitles.md).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bs::subtitles {

// CODE des Spiels einlesen (einmal beim Start).
void load(const std::filesystem::path &code_file);
// Sprachaufnahme gestartet (Name relativ zum WAV-Verzeichnis, wie in SAMPLE_LOAD) / beendet.
void start(const std::string &wav, double seconds);
void stop(const std::string &wav);
// Aktuelle Textzeilen (UTF-8), leer wenn nichts anzuzeigen ist.
std::vector<std::string> current();
// Spricht gerade Sue? Aufnahmen „S…“ sind Sue, „P…“ Gesprächspartner [V: aus den Dateinamen].
bool sue_speaking();

}  // namespace bs::subtitles
