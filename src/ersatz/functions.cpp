// Ersatzfunktionen. Jede bildet das Original Schritt für Schritt nach, auch in den Registern, die
// Aufrufer danach noch lesen. Prüfung: BS_ERSATZ=pruefen (docs/ersatz.md).
#include <cstring>

#include "ersatz/ersatz.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

template <class T>
T rd(uint32_t lin) {
    T v;
    std::memcpy(&v, mem::ptr(lin), sizeof v);
    return v;
}
uint8_t b(uint32_t lin) { return *static_cast<const uint8_t *>(mem::ptr(lin)); }

// Engine-Variablen (Original-Adressen in obj3, docs/hotspots.md) [B]
constexpr uint32_t kLastX = 0xA6F64, kLastY = 0xA6F68;  // int32: zuletzt getestete Position
constexpr uint32_t kForce = 0xA6870;                    // int32: ≠ 0 erzwingt neuen Test
constexpr uint32_t kHitKind = 0xABA2A;                  // u16: 0 nichts, 1 Objekt, 2 Bereich der Maske
constexpr uint32_t kHitId = 0xABA2C;                    // u16: Objekt-ID bzw. Maskenwert
constexpr uint32_t kListHead = 0x86830, kListEnd = 0x86874, kCursorObj = 0xA7310;
constexpr uint32_t kMaskPtr = 0xA6F60, kMaskW = 0xABA26, kMaskH = 0xABA24, kMaskFormat = 0xABC5C;
constexpr uint32_t kMaskRows = 0xA237C, kCrcTable = 0x86958;

// Objektdatensatz (0x46 Byte) [B]
namespace obj {
constexpr uint32_t kFlags = 0x0D, kNext = 0x04, kX = 0x0E, kY = 0x12, kW = 0x26, kH = 0x2A, kSprite = 0x38,
                   kId = 0x40;
}

// Liegt (lx, row) auf einem deckenden Pixel des Sprites? lx relativ zur linken Kante (gespiegelt
// schon umgerechnet), row relativ zur oberen. Formate wie in docs/hotspots.md [B].
bool sprite_hit(uint32_t o, uint32_t sprite, int32_t lx, int32_t row) {
    const uint32_t base = sprite + 6;
    switch (rd<uint16_t>(sprite + 4) & 0x0F00) {
        case 0x100: {  // je Zeile 4 Byte: u16 Offset (Bit 15 frei), u8 Anfang, u8 Breite
            const uint32_t e = base + uint32_t(row) * 4;
            lx -= b(e + 2);
            if (lx < 0 || lx >= int32_t(b(e + 3))) return false;
            return b(e + (rd<uint16_t>(e) & 0x7FFF) + uint32_t(lx)) != 0;
        }
        case 0x200: {  // je Zeile 8 Byte: u32 Offset (Bit 31 frei), u16 Anfang, u16 Breite
            const uint32_t e = base + uint32_t(row) * 8;
            lx -= rd<uint16_t>(e + 4);
            if (lx < 0 || lx >= int32_t(rd<uint16_t>(e + 6))) return false;
            return b(e + (rd<uint32_t>(e) & 0x7FFFFFFF) + uint32_t(lx)) != 0;
        }
        case 0x300: {  // je Zeile u32: Anfang Bit 25–30, Breite Bit 17–24, Offset Bit 0–16
            const uint32_t e = base + uint32_t(row) * 4, v = rd<uint32_t>(e);
            lx -= int32_t((v >> 25) & 0x3F);
            if (lx < 0 || uint32_t(lx) >= ((v >> 17) & 0xFF)) return false;
            return b(e + (v & 0x1FFFF) + uint32_t(lx)) != 0;
        }
        case 0x400: {  // je Zeile 6 Byte: u16 Anfang (12 Bit), u32 Breite Bit 20–31 / Offset Bit 0–19
            const uint32_t e = base + uint32_t(row) * 6;
            lx -= rd<uint16_t>(e) & 0xFFF;
            const uint32_t v = rd<uint32_t>(e + 2);
            if (lx < 0 || uint32_t(lx) >= (v >> 20)) return false;
            return b(e + 2 + (v & 0xFFFFF) + uint32_t(lx)) != 0;
        }
        default:  // ungepackt, Breite des Objekts
            return b(sprite + 6 + uint32_t(lx) + uint32_t(row) * rd<uint32_t>(o + obj::kW)) != 0;
    }
}

}  // namespace

bool object_pixel(uint32_t o, int32_t lx, int32_t ly) {
    if (b(o + obj::kFlags) & 0x40) return true;  // ganzes Rechteck zählt
    const uint32_t sprite = rd<uint32_t>(o + obj::kSprite);
    if (b(sprite + 4) & 1) lx = rd<int32_t>(o + obj::kW) - 1 - lx;  // gespiegelt
    return sprite_hit(o, sprite, lx, ly);
}

void hit_test(Regs &r) {
    const int32_t x = int32_t(r.eax), y = int32_t(r.edx);
    if (mem::obj3<int32_t>(kForce) == 0 && x == mem::obj3<int32_t>(kLastX) && y == mem::obj3<int32_t>(kLastY))
        return;  // Position unverändert: Ergebnis gilt weiter
    mem::obj3<int32_t>(kLastX) = x;
    mem::obj3<int32_t>(kLastY) = y;
    mem::obj3<uint16_t>(kHitKind) = 0;
    mem::obj3<int32_t>(kForce) = 0;
    uint16_t &kind = mem::obj3<uint16_t>(kHitKind), &id = mem::obj3<uint16_t>(kHitId);

    // 1. Objekte in Listenreihenfolge (vorderstes zuerst); der Mauszeiger selbst zählt nicht.
    const uint32_t end = mem::obj3_lin(kListEnd), cursor = mem::obj3_lin(kCursorObj);
    for (uint32_t o = mem::obj3<uint32_t>(kListHead); o != end; o = rd<uint32_t>(o + obj::kNext)) {
        const int32_t ox = rd<int32_t>(o + obj::kX), oy = rd<int32_t>(o + obj::kY);
        const int32_t w = rd<int32_t>(o + obj::kW), h = rd<int32_t>(o + obj::kH);
        if (x < ox || x >= ox + w || y < oy || y >= oy + h || o == cursor) continue;
        if (object_pixel(o, x - ox, y - oy)) {
            kind = 1;
            id = rd<uint16_t>(o + obj::kId);
            break;
        }
    }
    if (kind != 0) return;

    // 2. Bereiche der Mausmaske (Türen, Ausgänge, Laufbereich)
    const uint32_t mask = mem::obj3<uint32_t>(kMaskPtr);
    const int32_t mw = mem::obj3<uint16_t>(kMaskW), mh = mem::obj3<uint16_t>(kMaskH);
    if (mask == 0 || x < 0 || y < 0 || x >= mw || y >= mh) return;
    kind = 2;
    switch (mem::obj3<uint8_t>(kMaskFormat)) {
        case 0:  // ungepackt, 16 Byte Kopf
            id = b(mask + 0x10 + uint32_t(y) * uint32_t(mw) + uint32_t(x));
            break;
        case 1: {  // zeilenweise RLE
            Regs q{mask, uint32_t(x), uint32_t(y), mem::obj3_lin(kMaskRows), 0, 0, 0};
            mask_row_value(q);
            id = uint8_t(q.eax);
            break;
        }
        default: break;  // unbekanntes Format: Art 2, Wert unverändert (wie im Original)
    }
}

// Eingabe: EAX Maske, EDX Zeilentabelle, EBX x, ECX y. Ausgabe AL; EBX, ECX, EDX verändert wie im
// Original (die Aufrufer lesen nur AL, der Vergleich prüft trotzdem alles).
// Zeile: Bytes 11cccccc vvvvvvvv = c-mal v, sonst ein einzelnes Pixel mit diesem Wert.
void mask_row_value(Regs &r) {
    uint32_t p = rd<uint32_t>(r.edx + r.ecx * 4);
    if (b(r.eax + 2) != 1) {
        r.eax = p & 0xFFFFFF00u;
        return;
    }
    r.ecx = (r.ecx & 0xFFFF00FFu) | 0xC000u;
    for (;;) {
        const uint8_t dl = b(p++), dh = dl & 0xC0;
        r.edx = (r.edx & 0xFFFF0000u) | uint32_t(dh) << 8 | dl;
        if (dh == 0xC0) {
            const uint8_t value = b(p++);
            r.ecx = (r.ecx & 0xFFFFFF00u) | value;
            r.edx = dl & 0x3F;
            if (int32_t(r.ebx) < int32_t(r.edx)) {
                r.eax = (p & 0xFFFFFF00u) | value;
                return;
            }
            r.ebx -= r.edx;
        } else if (r.ebx-- == 0) {
            r.eax = (p & 0xFFFFFF00u) | dl;
            return;
        }
    }
}

// Eingabe: EAX Puffer, EDX Länge. Ausgabe: EAX CRC (Startwert 0, ohne Endinvertierung), EDX = −1.
void crc32(Regs &r) {
    uint32_t crc = 0;
    for (uint32_t p = r.eax, n = r.edx; n; --n, ++p) crc = (crc >> 8) ^ mem::obj3<uint32_t>(kCrcTable + 4 * ((crc ^ b(p)) & 0xFF));
    r.eax = crc;
    r.edx = 0xFFFFFFFFu;
}

}  // namespace bs::ersatz

// ---------------------------------------------------------------------------------------------
// Sprites in den Bildpuffer (docs/ersatz.md, Formate docs/hotspots.md) [B]
//
// EAX Sprite, EDX Ziel-x, EBX Ziel-y, ECX erste Quellspalte; Stack: erste Quellzeile, Breite, Höhe.
// Ziel: Puffer [0x868BC] (+0 s16 Zeilenlänge, +6 Pixel). Gespiegelte Sprites (Bit 0 von +4) laufen
// von rechts nach links; die Quellspalte zählt dann von rechts. Zum Schluss meldet die Funktion das
// Rechteck an 0x26660 (Liste der geänderten Bereiche).
namespace bs::ersatz {
namespace {

constexpr uint32_t kTarget = 0x868BC;
extern "C" uint8_t bs_orig_26660[];  // Rechteck in die Liste der geänderten Bereiche

void blit(Regs &r, bool transparent) {
    const uint32_t sprite = r.eax, x = r.edx, y = r.ebx;
    int32_t skip = int32_t(r.ecx);
    const uint32_t row0 = stack_arg(0);
    const int32_t W = int32_t(stack_arg(1));
    const uint32_t H = stack_arg(2);
    const uint32_t buf = mem::obj3<uint32_t>(kTarget);
    const int32_t stride = rd<int16_t>(buf), sw = rd<int16_t>(sprite);
    uint32_t rowp = buf + 6 + x + uint32_t(int32_t(y) * stride);
    const bool mirrored = b(sprite + 4) & 1;
    if (mirrored) skip = sw - (W + skip);

    int fmt = 0;
    switch (rd<uint16_t>(sprite + 4) & 0x0F00) {
        case 0x100: fmt = 1; break;
        case 0x200: fmt = 2; break;
        case 0x300: fmt = 3; break;
        case 0x400: fmt = 4; break;
        default: break;
    }
    static constexpr uint32_t kEntry[] = {0, 4, 8, 4, 6};
    uint32_t e = sprite + 6 + row0 * kEntry[fmt];
    uint32_t raw = sprite + 6 + uint32_t(skip) + uint32_t(sw) * row0;  // nur Format 0

    for (uint32_t row = 0; row < H; ++row, rowp += uint32_t(stride)) {
        int32_t n = W, len, start = 0;
        uint32_t src;
        bool holes = true;  // Zeile enthält Farbe 0 (sonst wird einfach kopiert)
        uint32_t off_mask = 0;
        if (fmt == 0) {
            len = W, src = raw;
        } else {
            switch (fmt) {
                case 1:
                    len = b(e + 3), start = b(e + 2), off_mask = rd<uint16_t>(e);
                    holes = off_mask & 0x8000, src = e + (off_mask & 0x7FFF);
                    break;
                case 2: {
                    const uint32_t v = rd<uint32_t>(e);
                    len = rd<uint16_t>(e + 6), start = rd<uint16_t>(e + 4);
                    holes = v & 0x80000000u, src = e + (v & 0x7FFFFFFF);
                    break;
                }
                case 3: {
                    const uint32_t v = rd<uint32_t>(e);
                    len = int32_t((v >> 17) & 0xFF), start = int32_t((v >> 25) & 0x3F);
                    holes = v & 0x80000000u, src = e + (v & 0x1FFFF);
                    break;
                }
                default: {  // 4: u16 Anfang (Bit 15 = Löcher), dann u32 wie oben
                    const uint16_t s = rd<uint16_t>(e);
                    const uint32_t v = rd<uint32_t>(e + 2);
                    start = s & 0xFFF, holes = s & 0x8000;
                    len = int32_t(v >> 20), src = e + 2 + (v & 0xFFFFF);
                    break;
                }
            }
            e += kEntry[fmt];
        }
        // Linke Kante: Zeile beginnt erst nach der ersten sichtbaren Spalte → Ziel verschieben,
        // sonst die übersprungenen Quellpixel auslassen.
        int32_t off = 0;
        if (fmt != 0) {
            off = skip - start;
            if (off < 0) {
                n += off;
            } else {
                src += uint32_t(off), len -= off, off = 0;
            }
        }
        if (!transparent) holes = false;
        int32_t done = 0;
        if (n > 0 && len > 0) {
            if (n > len) n = len;
            uint8_t *s = static_cast<uint8_t *>(mem::ptr(src));
            if (!mirrored) {
                uint8_t *d = static_cast<uint8_t *>(mem::ptr(rowp - uint32_t(off)));
                if (holes) {
                    for (int32_t i = 0; i < n; ++i)
                        if (s[i]) d[i] = s[i];
                } else {
                    std::memmove(d, s, size_t(n));
                }
            } else {
                uint8_t *d = static_cast<uint8_t *>(mem::ptr(rowp + uint32_t(off + W - 1)));
                for (int32_t i = 0; i < n; ++i)
                    if (!holes || s[i]) *(d - i) = s[i];
            }
            done = n;
        }
        if (fmt == 0) raw += uint32_t(done) + uint32_t(sw - W);
    }
    if (!checking()) {
        Regs d{x, uint32_t(W), H, y, r.esi, r.edi, r.ebp};
        call_guest(uint32_t(reinterpret_cast<uintptr_t>(bs_orig_26660)), d, {0});
    }
}

}  // namespace

void blit_opaque(Regs &r) { blit(r, false); }
void blit_transparent(Regs &r) { blit(r, true); }

}  // namespace bs::ersatz
