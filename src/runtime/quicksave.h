// Schnellspeichern (F5) und Schnellladen (F9) – Port, nicht im Original.
// Nutzt die Speicher- und Laderoutinen der Engine, Platz 99 „Schnellspeicher“; die Datei ist ein
// normaler Spielstand und erscheint auch im Optionsmenü (docs/quicksave.md).
#pragma once

namespace bs::quicksave {

void request_save();
void request_load();
bool enabled();

// „Speichern und beenden“ (F11): speichert wie F5 und schließt danach das Spiel. Klappt es nicht,
// läuft das Spiel weiter.
enum class Exit { None, Saving, Failed };
void request_save_and_quit();
void cancel_save_and_quit();
Exit exit_state();

// Im Intro aus: Es ist dieselbe Engine mit eigenen Skripten und würde den Spielstand des Spiels
// überschreiben.
void set_enabled(bool on);

}  // namespace bs::quicksave
