// Start des Rekompilats: Variablen des Watcom-Startcodes setzen, __InitRtns und main_ aufrufen.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bs::game {

struct StartParams {
    std::string program_path = "C:\\DEMO.EXE";  // argv[0], DOS-Schreibweise
    std::string cmdline;                         // Befehlszeile ohne Programmnamen
    std::vector<std::string> environment = {"PATH=C:\\", "COMSPEC=C:\\COMMAND.COM"};
};

// Läuft, bis das Spiel int 21h/4Ch aufruft. Rückgabe: Exit-Code des Spiels.
// Ein weiterer Aufruf startet das Programm neu wie DOS nach dem Beenden: Datensegment und
// beschreibbarer Code aus dem Schnappschuss vor dem ersten Lauf, Heap, Dateien, Vektoren, Timer,
// Maus und Ton zurückgesetzt. So spielt ein Prozess Intro und Spiel nacheinander (SUE.BAT).
int run(const StartParams &params);

// Speicherstelle des 32-Bit-Stackzeigers (r11d), solange das Spiel läuft.
uint32_t *esp_slot();

// Von int 21h/4Ch aufgerufen.
[[noreturn]] void exit_game(int code);

// Fenster geschlossen: beendet den Lauf und das ganze Programm, auch wenn danach noch das Spiel käme
// (Intro). quit_requested() fragt das nach run() ab.
[[noreturn]] void quit_app();
bool quit_requested();

}  // namespace bs::game
