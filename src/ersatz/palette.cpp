// Ersatz der Palettenfunktionen der Engine (docs/ersatz.md). Farben haben 6 Bit je Kanal wie im
// VGA-DAC; die Ausgabe geht direkt an die DAC-Nachbildung (gfx/vga) statt über die Ports.

#include "ersatz/ersatz.h"
#include "gfx/vga.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

uint8_t rb(uint32_t a) { return *static_cast<const uint8_t *>(mem::ptr(a)); }
void wb(uint32_t a, uint8_t v) { *static_cast<uint8_t *>(mem::ptr(a)) = v; }

constexpr uint16_t kDacWrite = 0x3C8, kDacData = 0x3C9;

}  // namespace

// 0x23A40: Helligkeitsstufe anwenden. EAX Anzahl Farben, EDX Quelle, EBX Ziel, CX Stufe:
// 64 = unverändert, darunter abdunkeln (c · s / 64), darüber aufhellen (c + (63 − c) · (s − 64) / 64).
// Die Schleife zählt 16 Bit (Anzahl · 3), das Ergebnis wird auf 6 Bit begrenzt.
void palette_brightness(Regs &r) {
    r.eax *= 3;
    const uint16_t n = uint16_t(r.eax);
    const uint16_t level = uint16_t(r.ecx);
    for (uint16_t i = 0; i < n; ++i, ++r.edx, ++r.ebx) {
        const uint32_t c = rb(r.edx);
        uint32_t v;
        if (level == 64) {
            v = c & 0x3F;
            r.ecx = (r.ecx & 0xFFFFFF00) | v;  // nur CL wird überschrieben
        } else {
            // Werte über 63 machen (63 − c) negativ; das Original schiebt arithmetisch
            v = level < 64 ? (c * level >> 6) & 0x3F
                           : uint32_t(int32_t(c) + ((63 - int32_t(c)) * int32_t(level - 64) >> 6)) & 0x3F;
            r.ecx = v;
        }
        wb(r.ebx, uint8_t(v));
    }
}

// 0x23CF0: Farben in den DAC schreiben. EAX Quelle (3 Byte je Farbe), DX erster Index, BX Anzahl.
// Danach stehen in EAX/EDX die Werte des letzten Port-Aufrufs (0x5658B), BX ist 0.
void palette_upload(Regs &r) {
    const uint8_t first = uint8_t(r.edx);
    gfx::vga::out(kDacWrite, first);
    uint32_t last = first, port = kDacWrite;
    uint32_t src = r.eax;
    for (uint16_t n = uint16_t(r.ebx); n != 0; --n) {
        for (int k = 0; k < 3; ++k) {
            last = rb(src++);
            gfx::vga::out(kDacData, uint8_t(last));
        }
        port = kDacData;
        poll_timer();
    }
    r.ebx &= 0xFFFF0000;
    r.eax = (port & 0xFFFFFF00) | last;
    r.edx = port;
}

}  // namespace bs::ersatz
