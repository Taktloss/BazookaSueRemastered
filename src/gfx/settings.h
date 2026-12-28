// Einstellungen des Ports (nicht im Original): Filter, ganzzahlige Skalierung, Röhreneffekt,
// Untertitel, Lautstärke der Musik.
// Gespeichert in anzeige.cfg im Benutzerordner; Startmenü und Overlay (F11) teilen sie.
#pragma once

namespace bs::gfx::settings {

enum class Filter { Pixel, Sharp, Xbrz };

struct Video {
    Filter filter = Filter::Sharp;
    bool integer = false;  // nur ganzzahlige Vielfache, Rand drumherum
    bool crt = false;      // Scanlines wie ein Röhrenmonitor
    bool subtitles = true; // Untertitel zur Sprachausgabe (game/subtitles.h)
    int music = 1;         // 0 aus, 1 wie im Original, 2 lauter, 3 viel lauter
    float music_gain() const { return music <= 0 ? 0.0f : music == 1 ? 1.0f : music == 2 ? 3.0f : 8.0f; }
};

Video load();
void save(const Video &v);

}  // namespace bs::gfx::settings
