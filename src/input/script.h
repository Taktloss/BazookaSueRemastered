// Eingabe-Script zum Testen ohne Fenster (BS_INPUT=<Datei>), siehe docs/input.md.
#pragma once

namespace bs::input::script {

void init();  // liest BS_INPUT, falls gesetzt
void poll();  // fällige Einträge ausführen (aus gfx::display::pump)

}  // namespace bs::input::script
