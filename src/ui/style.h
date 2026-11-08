// Gemeinsamer ImGui-Stil für Startmenü und Overlay.
#pragma once

struct SDL_Window;

namespace bs::ui {

void apply_style();
// Schrift und Skalierung passend zum Fenster (Standardschrift als Vektorschrift).
void setup_fonts(SDL_Window *win, float size);
// Überschrift in Akzentfarbe mit Trennlinie.
void heading(const char *text);

}  // namespace bs::ui
