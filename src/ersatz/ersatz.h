// Ersatz von Original-Funktionen durch lesbaren C++-Code (Phase 4, docs/ersatz.md).
//
// Am Anfang der Original-Funktion steht per instruction_replacements.sci ein Haken (bridge.asm,
// bs_hook_<adr>), der bs_hook_dispatch aufruft. Je nach BS_ERSATZ:
//   an (Standard)  nur der Ersatz läuft
//   aus            nur das Original läuft
//   pruefen        beide laufen; Register und Speicherwirkung werden verglichen, Abweichungen
//                  protokolliert. Weiter geht es mit dem Ergebnis des Originals.
#pragma once

#include <cstdint>

namespace bs::ersatz {

// Gastregister in der Reihenfolge, die bridge.asm ablegt.
struct Regs {
    uint32_t eax, ebx, ecx, edx, esi, edi, ebp;
};

// Treffertest Maus → Objekt/Bereich (Original 0x13170).
void hit_test(Regs &r);
// Hat das Objekt (Datensatz, lineare Adresse) am Punkt (lx, ly) relativ zu seiner linken oberen
// Ecke einen deckenden Pixel? Teil des Treffertests, auch für die Hotspot-Anzeige.
bool object_pixel(uint32_t obj, int32_t lx, int32_t ly);
// Wert einer Zeile der Mausmaske im Format 1 (Original 0x1DF30).
void mask_row_value(Regs &r);
// CRC-32 ohne Vor- und Nachbearbeitung (Original 0x28EE0).
void crc32(Regs &r);

}  // namespace bs::ersatz
