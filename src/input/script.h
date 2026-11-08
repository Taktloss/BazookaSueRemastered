// Eingabe-Script zum Testen ohne Fenster (BS_INPUT=<Datei>), siehe docs/input.md.
// Live-Steuerung (BS_CONTROL=<FIFO>): dieselben Befehle ohne Zeitangabe, ausgeführt bei Eingang.
#pragma once

namespace bs::input::script {

void init();  // liest BS_INPUT, falls gesetzt; startet BS_CONTROL, falls gesetzt
void poll();  // fällige Einträge ausführen (aus gfx::display::pump)

}  // namespace bs::input::script
