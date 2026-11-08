// VESA BIOS Extensions (int 10h über DPMI 0300h) und VGA-Standardmodi (int 10h/00h).
//
// Bildspeicher: 4 MiB in einem memfd. Das Fenster A (64 KiB bei 0xA0000) ist eine gemeinsame
// Abbildung des memfd ab Bank·64 KiB; ein Bankwechsel (4F05h) blendet nur um.
#pragma once

#include <cstdint>

#include "runtime/cpu.h"

namespace bs::gfx::vesa {

void init();
void int10(RealModeRegs &r);

// Was die Anzeige gerade zeigen soll.
struct View {
    const uint8_t *mem = nullptr;  // Anfang des Bildspeichers
    uint32_t mem_size = 0;
    uint32_t start = 0;            // Byte-Offset des Anzeigestarts
    uint32_t pitch = 0;            // Bytes je Zeile
    int width = 0, height = 0;     // 0: Textmodus, nichts anzeigen
};
View view();

}  // namespace bs::gfx::vesa
