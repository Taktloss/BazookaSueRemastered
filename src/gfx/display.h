// Ausgabe des Bildspeichers in ein SDL3-Fenster.
#pragma once

#include <cstdint>

#include "gfx/settings.h"

namespace bs::gfx::display {

// fullscreen: gleich im Vollbild starten (Startmenü), sonst Fenster.
void init(bool fullscreen = false);
void shutdown();

// Neues Bild ausgeben (aus dem VESA-Bildspeicher) und Ereignisse abarbeiten.
void present();
void palette_changed();
// Wie ein Monitor, der den Bildspeicher laufend ausliest: gibt ein Bild aus, wenn seit dem letzten
// mehr als 1/60 s vergangen ist. Aufruf aus dem Timer (runtime/timer.cpp).
void present_if_due();
// Fensterereignisse abarbeiten (Tastatur, Maus, Schließen) und das Eingabe-Script abfragen.
void pump();
// Aktuelles Bild als BMP speichern (Eingabe-Script „shot“), Name ohne Endung unter BS_SHOTS.
void save_shot(const char *name);
// Bildeinstellungen sofort anwenden (Overlay)
void set_video(const settings::Video &v);

}  // namespace bs::gfx::display
