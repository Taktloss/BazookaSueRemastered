// Ausgabe des Bildspeichers in ein SDL3-Fenster.
#pragma once

#include <cstdint>

namespace bs::gfx::display {

void init();
void shutdown();

// Neues Bild ausgeben (aus dem VESA-Bildspeicher) und Ereignisse abarbeiten.
void present();
void palette_changed();
// Wie ein Monitor, der den Bildspeicher laufend ausliest: gibt ein Bild aus, wenn seit dem letzten
// mehr als 1/60 s vergangen ist. Aufruf aus dem Timer (runtime/timer.cpp).
void present_if_due();

}  // namespace bs::gfx::display
