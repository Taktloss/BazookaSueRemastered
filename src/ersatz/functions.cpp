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
    // poll_timer() steht genau dort, wo das Rekompilat den Timer abfragt (Rücksprung, unbedingte
    // Sprünge, Aufrufe); so laufen Animationen im selben Takt wie mit dem Original.
    const uint32_t end = mem::obj3_lin(kListEnd), cursor = mem::obj3_lin(kCursorObj);
    for (uint32_t o = mem::obj3<uint32_t>(kListHead); o != end;) {
        const int32_t ox = rd<int32_t>(o + obj::kX), oy = rd<int32_t>(o + obj::kY);
        const int32_t w = rd<int32_t>(o + obj::kW), h = rd<int32_t>(o + obj::kH);
        bool hit = false;
        if (!(x < ox || x >= ox + w || y < oy || y >= oy + h || o == cursor)) {
            if (b(o + obj::kFlags) & 0x40) {  // ganzes Rechteck zählt
                kind = 1;
                id = rd<uint16_t>(o + obj::kId);
                poll_timer();
                return;
            }
            const uint32_t fmt = rd<uint16_t>(rd<uint32_t>(o + obj::kSprite) + 4) & 0x0F00;
            if (fmt > 0x400) poll_timer();
            hit = object_pixel(o, x - ox, y - oy);
            if (hit) {
                if (fmt == 0x100 || fmt == 0x200) poll_timer();
                kind = 1;
                id = rd<uint16_t>(o + obj::kId);
            }
        }
        o = rd<uint32_t>(o + obj::kNext);
        if (o == end) break;
        poll_timer();
        if (hit) break;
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
            poll_timer();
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
        poll_timer();  // Rücksprung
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
void update(int32_t x, int32_t y, int32_t w, int32_t h, bool defer);  // 0x26660, siehe unten

void blit(uint32_t sprite, uint32_t x, uint32_t y, int32_t skip, uint32_t row0, int32_t W, uint32_t H,
          bool transparent, const Regs &r) {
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

    for (uint32_t row = 0; row < H; ++row, rowp += uint32_t(stride), poll_timer()) {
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
    (void)r;
    update_area(int32_t(x), int32_t(y), W, int32_t(H), false);
}

void blit_regs(Regs &r, bool transparent) {
    blit(r.eax, r.edx, r.ebx, int32_t(r.ecx), stack_arg(0), int32_t(stack_arg(1)), stack_arg(2), transparent, r);
}

}  // namespace

void blit_opaque(Regs &r) { blit_regs(r, false); }

// 0x27540: auf das Zielbild zuschneiden, dann deckend kopieren (0x27710). Register wie 0x27710,
// Stack: erste Zeile, Breite, Höhe. Links/oben verschiebt der Zuschnitt Spalte und Zeile im Sprite.
void blit_opaque_clipped(Regs &r) {
    int32_t x = int32_t(r.edx), y = int32_t(r.ebx), skip = int32_t(r.ecx);
    int32_t row0 = int32_t(stack_arg(0)), w = int32_t(stack_arg(1)), h = int32_t(stack_arg(2));
    if (x < 0) w += x, skip -= x, x = 0;
    if (y < 0) row0 -= y, h += y, y = 0;
    const uint32_t buf = mem::obj3<uint32_t>(kTarget);
    const int32_t stride = rd<int16_t>(buf), height = rd<int16_t>(buf + 2);
    if (x + w > stride) w = stride - x;
    if (y + h > height) h = height - y;
    if (h > 0 && w > 0) blit(r.eax, uint32_t(x), uint32_t(y), skip, uint32_t(row0), w, uint32_t(h), false, r);
}
void blit_transparent(Regs &r) { blit_regs(r, true); }

// ---------------------------------------------------------------------------------------------
// Bild zusammensetzen und ausgeben [B]
//
// Bild (Puffer): +0 s16 Breite, +2 s16 Höhe, +6 Pixel. Der Zielpuffer der Kopierroutinen steht in
// [0x868BC] (Hintergrund des Raums in Weltkoordinaten).
namespace {

constexpr uint32_t kDrawEnabled = 0xABF02;     // u8: ≠ 0 → geänderte Bereiche sofort ausgeben
constexpr uint32_t kDrawList = 0x86874;        // Zeichenliste (hinten → vorn), verkettet über +0
constexpr uint32_t kDrawListEnd = 0x8682C;     // Endmarke der Zeichenliste
constexpr uint32_t kStaging = 0x868C0, kStagingEnd = 0x868C4, kStagingCur = 0xABCC4;  // Zwischenspeicher
constexpr uint32_t kViewX0 = 0xABCA4, kViewY0 = 0xABC98, kViewX1 = 0xABCAC, kViewY1 = 0xABC9C;
constexpr uint32_t kDrawMode = 0xABF01, kScreenW = 0xABEF8;
extern "C" uint8_t bs_orig_269F0[];  // Streifen auf den Bildschirm (VESA, Bankumschaltung)

uint32_t addr(const uint8_t *label) { return uint32_t(reinterpret_cast<uintptr_t>(label)); }

// Rechteck kopieren (0x284A0): aus [0x868BC] ab (sx, sy) in das Bild dst ab (dx, dy), w × h.
void copy_rect(uint32_t dst, int32_t sx, int32_t sy, int32_t dx, int32_t dy, int32_t w, int32_t h) {
    const uint32_t src = mem::obj3<uint32_t>(kTarget);
    const int32_t sstride = rd<int16_t>(src), dstride = rd<int16_t>(dst);
    uint32_t s = src + 6 + uint32_t(sx) + uint32_t(sstride * sy);
    uint32_t d = dst + 6 + uint32_t(dx) + uint32_t(dstride * dy);
    // Original: 16er-Blöcke und Rest; bei w ≤ 0 nur der Rest, also nichts
    const int32_t n = (w / 16 > 0 ? (w / 16) * 16 : 0) + (w & 15);
    for (int32_t y = 0; y < h; ++y, s += uint32_t(sstride), d += uint32_t(dstride), poll_timer())
        if (n > 0) std::memmove(mem::ptr(d), mem::ptr(s), size_t(n));
}

// Ausschnitt [x0, x1) × [y0, y1) der Welt in das Bild img zusammensetzen (0x27310): Hintergrund,
// dann alle Objekte der Zeichenliste, die den Ausschnitt schneiden.
void compose(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t img) {
    const uint8_t enabled = mem::obj3<uint8_t>(kDrawEnabled);
    const uint32_t target = mem::obj3<uint32_t>(kTarget);
    mem::obj3<uint8_t>(kDrawEnabled) = 0;  // Kopierroutinen melden keine Bereiche
    if (target) copy_rect(img, x0, y0, 0, 0, rd<int16_t>(img), rd<int16_t>(img + 2));
    else std::memset(mem::ptr(img + 6), 0, size_t(rd<int16_t>(img) * rd<int16_t>(img + 2)));
    mem::obj3<uint32_t>(kTarget) = img;
    const uint32_t end = mem::obj3_lin(kDrawListEnd);
    for (uint32_t o = mem::obj3<uint32_t>(kDrawList); o != end; o = rd<uint32_t>(o), poll_timer()) {
        int32_t ox = rd<int32_t>(o + 0x0E), oy = rd<int32_t>(o + 0x12);
        int32_t w = rd<int32_t>(o + 0x26), h = rd<int32_t>(o + 0x2A);
        if (ox + w <= x0 || ox >= x1 || oy + h <= y0 || oy >= y1) continue;
        int32_t cl = 0, ct = 0;  // links/oben abgeschnitten
        if (ox < x0) cl = x0 - ox, w -= cl, ox += cl;
        if (oy < y0) ct = y0 - oy, h -= ct, oy += ct;
        if (ox + w > x1) w = x1 - ox;
        if (oy + h > y1) h = y1 - oy;
        // Spiegelbits des Objekts (+8) für die Dauer des Zeichnens ins Sprite übernehmen
        const uint32_t sprite = rd<uint32_t>(o + 0x38);
        const uint16_t saved = rd<uint16_t>(sprite + 4);
        const uint16_t flags = uint16_t(saved | (rd<uint16_t>(o + 8) & 3));
        std::memcpy(mem::ptr(sprite + 4), &flags, 2);
        if ((rd<uint16_t>(o + 0x0C) & 0xF) == 1) {  // sichtbar
            const bool opaque = b(o + 0x0D) & 0x40;
            const Regs none{};
            blit(sprite, uint32_t(ox - x0), uint32_t(oy - y0), cl + rd<int32_t>(o + 0x16),
                 uint32_t(ct + rd<int32_t>(o + 0x1A)), w, uint32_t(h), !opaque, none);
        }
        std::memcpy(mem::ptr(sprite + 4), &saved, 2);
    }
    mem::obj3<uint32_t>(kTarget) = target;
    mem::obj3<uint8_t>(kDrawEnabled) = enabled;
}

uint32_t block_size(uint32_t blk) {
    return ((uint32_t(rd<uint16_t>(blk + 6)) * rd<uint16_t>(blk + 8) + 15) >> 2) << 2;
}

// Alle Streifen im Zwischenspeicher ausgeben und ihn leeren.
void flush() {
    const uint32_t first = mem::obj3<uint32_t>(kStaging);
    for (uint32_t c = first; c != mem::obj3<uint32_t>(kStagingCur); c += block_size(c), poll_timer()) {
        Regs r{c + 6, rd<uint16_t>(c + 2), 0, rd<uint16_t>(c), 0, 0, 0};
        call_guest(addr(bs_orig_269F0), r);
    }
    mem::obj3<uint32_t>(kStagingCur) = first;
}

// Geänderten Bereich (Welt) neu zusammensetzen und ausgeben (0x26660). defer: nur sammeln,
// Ausgabe beim nächsten Aufruf ohne defer.
void update(int32_t x, int32_t y, int32_t w, int32_t h, bool defer) {
    if (mem::obj3<uint32_t>(kStaging) == 0 || mem::obj3<uint8_t>(kDrawEnabled) == 0) return;
    const int32_t vx0 = mem::obj3<int32_t>(kViewX0), vy0 = mem::obj3<int32_t>(kViewY0);
    const int32_t vx1 = mem::obj3<int32_t>(kViewX1), vy1 = mem::obj3<int32_t>(kViewY1);
    if (x < vx0) w -= vx0 - x, x = vx0;
    if (y < vy0) h -= vy0 - y, y = vy0;
    if (x + w > vx1) w = vx1 - x;
    if (y + h > vy1) h = vy1 - y;
    if (w <= 0 || h <= 0) {
        if (!defer) flush();
        return;
    }
    // auf ganze 4-Pixel-Gruppen ausrichten (Bildschirm- bzw. Fensterkoordinaten)
    if (mem::obj3<uint8_t>(kDrawMode) & 2) {
        w += x & 3, x &= ~3, w = ((w + 3) >> 2) << 2;
        if (x + w > int32_t(mem::obj3<uint16_t>(kScreenW))) w = int32_t(mem::obj3<uint16_t>(kScreenW)) - x;
    } else {
        x -= vx0;
        w += x & 3, x &= ~3, w = ((w + 3) >> 2) << 2;
        x += vx0;
        if (x + w > vx1) w = vx1 - x;
    }
    const int32_t x1 = x + w;
    int32_t left = h;
    for (;;) {
        const int32_t avail = int32_t(mem::obj3<uint32_t>(kStagingEnd) - mem::obj3<uint32_t>(kStagingCur)) - 12;
        int32_t rows;
        if (w * left <= avail) rows = left, left = 0;
        else rows = avail / w, left -= rows;
        if (rows) {  // Streifen: +0 x, +2 y, +6 Bild (Breite, Höhe, 0, Pixel)
            const uint32_t c = mem::obj3<uint32_t>(kStagingCur);
            const uint16_t head[] = {uint16_t(x), uint16_t(y)}, img[] = {uint16_t(w), uint16_t(rows), 0};
            std::memcpy(mem::ptr(c), head, 4);
            std::memcpy(mem::ptr(c + 6), img, 6);
            compose(x, y, x1, y + rows, c + 6);
            mem::obj3<uint32_t>(kStagingCur) = c + ((uint32_t(rows * w) + 15) >> 2 << 2);
            y += rows;
        }
        if (left == 0) break;
        flush();  // Zwischenspeicher voll
        defer = false;
    }
    if (!defer) flush();
}

}  // namespace

void copy_rect(Regs &r) {
    copy_rect(r.eax, int32_t(r.edx), int32_t(r.ebx), int32_t(r.ecx), int32_t(stack_arg(0)), int32_t(stack_arg(1)),
              int32_t(stack_arg(2)));
}

void compose(Regs &r) { compose(int32_t(r.eax), int32_t(r.edx), int32_t(r.ebx), int32_t(r.ecx), stack_arg(0)); }

// EAX x, EDX y, EBX Breite, ECX Höhe; Stack: Bit 0 = nur sammeln.
void update_area(int32_t x, int32_t y, int32_t w, int32_t h, bool defer) {
    if (checking()) return record_area({x, y, w, h, defer});
    update(x, y, w, h, defer);
}

void update_rect(Regs &r) {
    update(int32_t(r.eax), int32_t(r.edx), int32_t(r.ebx), int32_t(r.ecx), stack_arg(0) & 1);
}

}  // namespace bs::ersatz
