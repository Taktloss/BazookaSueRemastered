// Gemeinsames Menü für Startbildschirm und Einstellungen im Spiel (F11), docs/launcher.md.
// Eigene Zeilen statt ImGui-Widgets: Maus und Tasten teilen sich genau einen markierten Eintrag, das
// zuletzt benutzte Gerät bestimmt ihn. Alle Maße in „u“ = 1 % der Höhe eines 16:9-Kastens.
//
//   begin(...); if (entry("SPIELEN")) ...; end("Tastenhinweise");
#pragma once

#include <initializer_list>
#include <string>

struct ImFont;
struct SDL_Texture;

namespace bs::ui::menu {

struct Backdrop {
    SDL_Texture *picture = nullptr;  // Bild aus den Spieldaten des Nutzers, sonst nur Farbverlauf
    float w = 0, h = 0;
    bool over_game = false;  // im Spiel: Spielbild bleibt abgedunkelt sichtbar
};

// page: Name der Seite; jede merkt sich ihre markierte Zeile
void begin(const char *page, const Backdrop &back);
void end(const std::string &status, const char *hints);
bool back_pressed();  // Esc oder Rücktaste, nur zwischen begin und end

void logo(float x, float y, float height);
void place(float x, float y, float width);  // Lage der folgenden Zeilen
void card(float height);                    // dunkle Fläche hinter den folgenden Zeilen
void space(float u);

// Große Einträge der Startseite
bool entry(const char *title, bool enabled = true);
// Überschrift und Reiter (Q/E blättert)
void title(const char *text);
void tabs(std::initializer_list<const char *> names, int *current);
// Einstellungszeilen: Name links, Wert rechts, help erscheint für die markierte Zeile
bool toggle(const char *name, bool *value, const char *help);
bool choice(const char *name, int *value, std::initializer_list<const char *> options, const char *help);
bool action(const char *name, const std::string &value, const char *help, bool enabled = true);
void info(const char *name, const char *value);  // nicht wählbar
void help_line();                                 // Erklärung der markierten Zeile

enum class Tone { Dim, Good, Bad };
void text(const std::string &s, Tone tone = Tone::Dim);
void progress(float part, const char *label);

}  // namespace bs::ui::menu
