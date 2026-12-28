// Hotspot-Anzeige (Port, nicht im Original): blendet auf Tastendruck (F12) die Umrisse der
// Klickziele des aktuellen Raums ein – Bereiche der Mausmaske türkis, Objekte gelb, das Ziel unter
// dem Mauszeiger heller.
// Was davon wirklich anklickbar ist, entscheidet erst das Raumskript; Dekoration wird mit
// markiert (docs/hotspots.md).
#pragma once

#include <cstdint>

struct SDL_Renderer;

namespace bs::gfx::hotspots {

enum class Mode { Off, All, Objects, Regions };
void cycle();  // F12: aus → alles → nur Objekte → nur Bereiche → aus
Mode mode();
void set_mode(Mode m);
// Zeichnet über das Spielbild (Größe w×h, logische Koordinaten); mx/my = Mauszeiger darin.
void draw(SDL_Renderer *ren, int w, int h, int mx, int my);
void release();  // vor dem Renderer freigeben

}  // namespace bs::gfx::hotspots
