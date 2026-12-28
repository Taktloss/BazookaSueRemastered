// Schnellspeichern (F5) und Schnellladen (F9) – Port, nicht im Original.
// Nutzt die Speicher- und Laderoutinen der Engine, Platz 99 „Schnellspeicher“; die Datei ist ein
// normaler Spielstand und erscheint auch im Optionsmenü (docs/quicksave.md).
#pragma once

namespace bs::quicksave {

void request_save();
void request_load();

// Im Intro aus: Es ist dieselbe Engine mit eigenen Skripten und würde den Spielstand des Spiels
// überschreiben.
void set_enabled(bool on);

}  // namespace bs::quicksave
