// Schnellspeichern (F5) und Schnellladen (F9) – Port, nicht im Original.
// Nutzt die Speicher- und Laderoutinen der Engine, Platz 99 „Schnellspeicher“; die Datei ist ein
// normaler Spielstand und erscheint auch im Optionsmenü (docs/quicksave.md).
#pragma once

namespace bs::quicksave {

void request_save();
void request_load();

}  // namespace bs::quicksave
