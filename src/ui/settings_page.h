// Reiter und Zeilen der Einstellungen, gemeinsam für Startmenü und F11 im Spiel.
#pragma once

#include "gfx/settings.h"

namespace bs::ui {

// Reiter „Bild“: true, wenn etwas geändert wurde
bool picture_rows(gfx::settings::Video &v);
bool subtitle_row(gfx::settings::Video &v);
bool music_row(gfx::settings::Video &v);
// Reiter „Tasten“: Übersicht, nicht änderbar
void key_rows();

}  // namespace bs::ui
