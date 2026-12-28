#include "ui/settings_page.h"

#include "ui/menu.h"

namespace bs::ui {

bool picture_rows(gfx::settings::Video &v) {
    int f = int(v.filter);
    bool changed = menu::choice("Bildfilter", &f, {"Aus", "Scharf-Weich", "Runde Kanten (xBRZ)"},
                                "Aus zeigt jeden Bildpunkt wie im Original, Scharf-Weich gleicht krumme Größen aus, xBRZ rundet Kanten ab.");
    v.filter = gfx::settings::Filter(f);
    changed |= menu::toggle("Nur ganze Vergrößerung", &v.integer,
                            "Alle Bildpunkte sind gleich groß, dafür bleibt ein Rand um das Bild.");
    changed |= menu::toggle("Röhrenmonitor", &v.crt, "Feine dunkle Zeilen wie auf einem alten Bildschirm.");
    return changed;
}

bool subtitle_row(gfx::settings::Video &v) {
    return menu::toggle("Untertitel", &v.subtitles, "Zeigt den Text zur Sprachausgabe unter dem Spielbild.");
}

bool music_row(gfx::settings::Video &v) {
    return menu::choice("Musik", &v.music, {"Aus", "Wie im Original", "Lauter", "Viel lauter"},
                        "Im Original ist die Musik viel leiser als Sprache und Vorspann.");
}

void key_rows() {
    menu::info("Linksklick", "gehen, benutzen, Gespräch weiter");
    menu::info("Rechtsklick", "Aktionen; auf Sue: Inventar");
    menu::info("F5 / F9", "schnell speichern / schnell laden");
    menu::info("F11", "Einstellungen");
    menu::info("F12", "zeigen, wo man klicken kann (halten oder antippen)");
    menu::info("Alt + Enter", "Vollbild an oder aus");
}

}  // namespace bs::ui
