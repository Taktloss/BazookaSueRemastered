// Maus (int 33h, im Protected Mode direkt aufgerufen). Den Zustand liefert gfx/display aus den
// SDL-Ereignissen, umgerechnet in Bildschirmpixel des aktuellen Modus.
#pragma once

#include <cstdint>

#include "runtime/cpu.h"

namespace bs::input::mouse {

void int33(CpuRegs &r);

// Von der Anzeige: Position in Pixeln des Spielbildes, Tastenzustand (Bit 0 links, 1 rechts, 2 Mitte).
void update(int x, int y, uint32_t buttons);
void set_screen(int width, int height);
void reset();
// Wie int 33h 03h: Tasten (Bit 0 links, 1 rechts, 2 Mitte) und Treiberkoordinaten.
void state(uint32_t &buttons, int &x, int &y);  // Treiberzustand wie nach dem Laden
// Letzte Position in Pixeln des Spielbildes, wie update() sie bekam.
void pixel(int &x, int &y);
// Nur für den Selbsttest des Ersatzes: Tastenzustand direkt setzen (ohne Klickzähler).
void set_buttons_for_test(uint32_t buttons);

}  // namespace bs::input::mouse
