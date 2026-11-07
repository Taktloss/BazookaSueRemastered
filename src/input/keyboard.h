// Tastatur (BIOS int 16h, DOS-Tastaturfunktionen).
//
// Stand Meilenstein „Start“: Es gibt noch kein Fenster. Tasten kommen aus einer Warteschlange
// (Kommandozeile --keys), danach blockierend von stdin. Die SDL-Eingabe ersetzt das später.
#pragma once

#include <cstdint>
#include <string>

namespace bs::input {

void queue_keys(const std::string &keys);

// Nächste Taste (BIOS-Format: AH = Scancode, AL = ASCII), blockiert.
uint16_t read_key();
// Taste vorhanden? Liefert sie, ohne sie zu entnehmen.
bool peek_key(uint16_t *key);

}  // namespace bs::input
