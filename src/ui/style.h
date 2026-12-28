// Schriften und ImGui-Stil für Startmenü, Archiv und Overlay.
#pragma once

struct ImFont;
struct SDL_Window;

namespace bs::ui {

void apply_style();
// Lädt die eingebetteten Menüschriften; size = Größe für ImGui-Widgets (Archiv).
void setup_fonts(SDL_Window *win, float size);
ImFont *font_title();  // Noto Sans Condensed Black
ImFont *font_text();   // Noto Sans SemiBold (Standardschrift)

}  // namespace bs::ui
