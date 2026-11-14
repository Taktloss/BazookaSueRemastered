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

// 0x23AF0: getönte Stufe. EAX Anzahl Farben (16 Bit), EDX Quelle, EBX Ziel, CX Stufe (0–64; darüber
// läse das Original hinter seine Tabelle). Helligkeit L = cc·r + cd·g + ce·b (Gewichte
// [0x868CC..CE]); je Kanal k: Grauwert a = ck·L / 630 ([0x868C8..CA]), gemischt mit der Farbe nach
// Tabelle T (Start 64·256, je Stufe −[0x868CB]·256 und −0x140, nicht unter 0, ÷ 256):
// ((64 − T[s])·a + T[s]·Farbe) / 64 · s / 64. Grün und Blau werden nach dem Schreiben des vorigen
// Kanals neu gelesen (wie im Original, wichtig bei Überlappung).
void palette_tint(Regs &r) {
    const uint32_t n = uint16_t(r.eax), level = uint16_t(r.ecx);
    uint32_t src = r.edx, dst = r.ebx;
    uint8_t t[65];
    int32_t acc = 0x4000;
    const int32_t step = int32_t(mem::obj3<uint8_t>(0x868CB)) << 8;
    for (int i = 64; i >= 0; --i) {
        acc -= step;
        if (acc < 0) acc = 0;
        t[i] = uint8_t(acc >> 8);
        acc -= 0x140;
        if (acc < 0) acc = 0;
    }
    const auto w = [](uint32_t a) { return int32_t(mem::obj3<uint8_t>(a)); };
    const int32_t tl = t[level], inv = 0x40 - tl, lv = int32_t(level);
    uint32_t last_b = 0;
    auto mix = [&](int32_t weight, int32_t lum, int32_t c) {
        const int32_t a = weight * lum / 0x276;
        return uint8_t((inv * a + tl * c) / 64 * lv / 64);
    };
    for (uint32_t i = 0; i < n; ++i, src += 3, dst += 3) {
        const int32_t g = rb(src + 1) & 0x3F, red = rb(src) & 0x3F, b = rb(src + 2) & 0x3F;
        const int32_t lum = int32_t(uint16_t(w(0x868CD) * g + w(0x868CC) * red + w(0x868CE) * b));
        wb(dst, mix(w(0x868C8), lum, red));
        wb(dst + 1, mix(w(0x868C9), lum, rb(src + 1) & 0x3F));
        last_b = rb(src + 2) & 0x3Fu;
        wb(dst + 2, mix(w(0x868CA), lum, int32_t(last_b)));
    }
    r.eax = n, r.edx = 0;
    if (n) r.ebx = level, r.ecx = last_b;
    else r.ebx = uint32_t(acc), r.ecx = 0xFFFFFFFF;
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
