// Ersatz der Bildschirmausgabe der Engine (Original 0x269F0, docs/ersatz.md).
//
// Das Original kopiert ein Bild zeilenweise durch das VESA-Fenster A in den Bildspeicher und
// schaltet dabei über DPMI/int 10h 4F05h die Bänke um, auch mitten in einer Zeile. Der Ersatz
// rechnet dieselben Bänke und Versätze aus, schreibt aber direkt in den Bildspeicher. Die
// eingeblendete Bank und die Variable der Engine dafür ([0xABC78]) bleiben unverändert und damit
// zueinander stimmig; andere Routinen prüfen vor jedem Zugriff gegen [0xABC78] [B].
//
// Variablen der Engine [B] (aus 0x269F0):
//   0xABC6C/0xABC70 s32  Weltversatz x/y         0xABCA8/0xABCA0 s32  Ausschnitt links/oben
//   0xABC80/0xABC88 s32  Spaltenversatz           0xABC8C         s32  Zeilenversatz
//   0xABC7C         s32  Bytes je Bildschirmzeile 0xABCE4         u32  Granularität
//   0xABCEC         u32  Fenstergrenze (Zeile passt noch, wenn Versatz + Breite ≤ Grenze)
//   0xABCDC         u32  Fenstergröße (Versatz nach dem Umschalten)
//   0xABEFC         u16  Bänke je Fenster         0xABEFA         u16  Fensternummer (0xFFFF: keins)
#include <algorithm>
#include <cstring>

#include "ersatz/ersatz.h"
#include "gfx/vesa.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

template <class T>
T var(uint32_t a) {
    return mem::obj3<T>(a);
}
int16_t s16(uint32_t lin) {
    int16_t v;
    std::memcpy(&v, mem::ptr(lin), 2);
    return v;
}

struct Place {
    uint32_t bank, offset;  // wie das Original: Bank und Versatz im Fenster
};

// Erste Zielstelle des Bildes (x, y) wie im Original.
Place first_place(int32_t x, int32_t y) {
    const int32_t col = x + var<int32_t>(0xABC6C) - var<int32_t>(0xABCA8) + var<int32_t>(0xABC80) + var<int32_t>(0xABC88);
    const int32_t row = y + var<int32_t>(0xABC70) - var<int32_t>(0xABCA0) + var<int32_t>(0xABC8C);
    const uint32_t off = uint32_t(row * var<int32_t>(0xABC7C) + col);
    const uint32_t gran = var<uint32_t>(0xABCE4);
    return {off / gran, off % gran};
}

void put(uint32_t bank, uint32_t offset, const uint8_t *src, uint32_t n) {
    gfx::vesa::vram_write(bank, offset, src, n);
}

}  // namespace

// EAX Bild (s16 Breite, s16 Höhe, Pixel ab +6), EDX x, EBX y.
void screen_output(Regs &r) {
    // Nur für das, was der Port anbietet: Fenster A mit 64 KiB Granularität und Größe
    if (var<uint16_t>(0xABEFA) == 0xFFFF || var<uint32_t>(0xABCE4) != gfx::vesa::kBankSize ||
        var<uint32_t>(0xABCDC) != gfx::vesa::kBankSize || var<uint32_t>(0xABCEC) > gfx::vesa::kBankSize) {
        call_original(0x269F0, r);
        return;
    }
    const uint32_t img = r.eax;
    const int32_t w = s16(img), h = s16(img + 2);
    const int32_t pitch = var<int32_t>(0xABC7C);
    const uint32_t limit = var<uint32_t>(0xABCEC), window = var<uint32_t>(0xABCDC);
    const uint32_t step = var<uint16_t>(0xABEFC);
    Place p = first_place(int32_t(r.edx), int32_t(r.ebx));
    const uint8_t *src = static_cast<const uint8_t *>(mem::ptr(img + 6));
    for (int32_t row = h; row > 0; --row, src += w) {
        if (p.offset + uint32_t(w) <= limit) {
            put(p.bank, p.offset, src, uint32_t(w));
        } else {
            // Zeile reicht über das Fensterende: erster Teil in dieser Bank, Rest in der nächsten
            const int32_t first = int32_t(limit - p.offset);
            const uint32_t k = first > 0 ? uint32_t(first) : 0;
            put(p.bank, p.offset, src, k);
            p.offset -= window;
            p.bank += step;
            put(p.bank, p.offset + k, src + k, uint32_t(w) - k);
        }
        p.offset += uint32_t(pitch);
        poll_timer();
    }
}

// Bereich des Bildspeichers, den die Ausgabe berühren kann (für den Prüfmodus).
void screen_output_range(const Regs &r, uint8_t *&start, size_t &size) {
    start = nullptr, size = 0;
    const int32_t w = s16(r.eax), h = s16(r.eax + 2);
    if (w <= 0 || h <= 0) return;
    const Place p = first_place(int32_t(r.edx), int32_t(r.ebx));
    uint8_t *a = gfx::vesa::vram_at(p.bank, p.offset);
    if (!a) return;
    const uint64_t want = uint64_t(h - 1) * uint32_t(var<int32_t>(0xABC7C)) + uint32_t(w);
    const uint64_t linear = uint64_t(p.bank) * gfx::vesa::kBankSize + p.offset;
    const uint64_t n = std::min<uint64_t>(want, gfx::vesa::kVramBytes - linear);
    start = a, size = size_t(n);
}

}  // namespace bs::ersatz
