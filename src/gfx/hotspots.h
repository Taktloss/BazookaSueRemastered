// Hotspot-Anzeige (Port, nicht im Original): blendet auf Tastendruck (F12) die
// Klickziele des aktuellen Raums ein – Bereiche der Mausmaske türkis, Objekte gelb, das Ziel unter
// dem Mauszeiger heller.
// Was davon wirklich anklickbar ist, entscheidet erst das Raumskript; Dekoration wird mit
// markiert (docs/hotspots.md).
#pragma once

#include <cstdint>

struct SDL_Renderer;

namespace bs::gfx::hotspots {

enum class Mode { Off, All, Objects, Regions };
// F12: gedrückt halten zeigt die Stellen, solange die Taste unten ist; kurz antippen schaltet sie
// dauerhaft an (in der zuletzt gewählten Art) oder aus. Zeiten in Millisekunden.
void key_down(uint64_t ms);
void key_up(uint64_t ms);
void toggle();
Mode mode();  // Einstellung, ohne die gehaltene Taste
void set_mode(Mode m);
// Zeichnet über das Spielbild (Größe w×h, logische Koordinaten); mx/my = Mauszeiger darin.
void draw(SDL_Renderer *ren, int w, int h, int mx, int my);
void release();  // vor dem Renderer freigeben

}  // namespace bs::gfx::hotspots
