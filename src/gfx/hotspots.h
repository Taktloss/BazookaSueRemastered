// Hotspot-Anzeige (Port, nicht im Original): blendet auf Tastendruck (F12) die Umrisse der
// Klickziele des aktuellen Raums ein – Bereiche der Mausmaske farbig, Objekte gelb umrissen.
// Was davon wirklich anklickbar ist, entscheidet erst das Raumskript; Dekoration wird mit
// markiert (docs/hotspots.md).
#pragma once

#include <cstdint>

namespace bs::gfx::hotspots {

enum class Mode { Off, All, Objects, Regions };
void cycle();  // F12: aus → alles → nur Objekte → nur Bereiche → aus
Mode mode();
void set_mode(Mode m);
// Zeichnet in ein XRGB-Bild der Größe w×h (Spielbildschirm 640×480, Spielfeld ab Zeile 60).
void draw(uint32_t *pixels, int w, int h);

}  // namespace bs::gfx::hotspots
