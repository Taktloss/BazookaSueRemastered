// Einstellungs-Overlay im Spiel (Port, nicht im Original): F11 öffnet und schließt es.
// Solange es offen ist, bekommt das Spiel weder Maus noch Tastatur.
#pragma once

union SDL_Event;
struct SDL_Window;
struct SDL_Renderer;

namespace bs::ui::overlay {

void init(SDL_Window *win, SDL_Renderer *ren);
void shutdown();
bool open();
void toggle();
// Ereignis ans Overlay; true, wenn es das Spiel nicht mehr bekommen soll.
bool event(const SDL_Event &e);
// Zeichnet Overlay und Untertitel im Fensterkoordinatensystem; game = Rechteck des Spielbilds.
// true, wenn Bildeinstellungen geändert wurden.
bool draw(float gx, float gy, float gw, float gh);

}  // namespace bs::ui::overlay
