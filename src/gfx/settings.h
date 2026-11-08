// Bildeinstellungen des Ports (nicht im Original): Filter, ganzzahlige Skalierung, Röhreneffekt.
// Gespeichert in anzeige.cfg im Benutzerordner; Startmenü und Overlay (F11) teilen sie.
#pragma once

namespace bs::gfx::settings {

enum class Filter { Pixel, Sharp, Xbrz };

struct Video {
    Filter filter = Filter::Sharp;
    bool integer = false;  // nur ganzzahlige Vielfache, Rand drumherum
    bool crt = false;      // Scanlines wie ein Röhrenmonitor
    bool subtitles = true; // Untertitel zur Sprachausgabe (game/subtitles.h)
};

Video load();
void save(const Video &v);

}  // namespace bs::gfx::settings
