// Tastatur (BIOS int 16h).
//
// Die Engine liest Tasten nur über int 16h AH=00h/01h, ohne eigenen int-09h-Handler und ohne Port 60h
// [B] (0x1E756, docs/input.md). SDL-Tastenereignisse werden deshalb in BIOS-Tastencodes umgesetzt
// (AH = Scancode Satz 1, AL = Zeichen in CP437) und in einen Puffer wie den des BIOS gelegt.
#pragma once

#include <SDL3/SDL_keyboard.h>

#include <cstdint>
#include <string>

namespace bs::input {

// Zeichen aus der Kommandozeile (--keys) in den Puffer legen.
void queue_keys(const std::string &keys);

// Taste gedrückt (auch Wiederholung): in BIOS-Code umsetzen und puffern.
void key_down(SDL_Scancode sc, SDL_Keymod mod);

// Nächste Taste (BIOS-Format), blockiert: verarbeitet solange Fensterereignisse.
uint16_t read_key();
// Taste vorhanden? Liefert sie, ohne sie zu entnehmen.
bool peek_key(uint16_t *key);
void clear_keys();

}  // namespace bs::input
