// Ersatz des FLC-Bilddekoders der Engine (Original 0x202E0, docs/ersatz.md).
//
// Eingang EAX = Film-Datensatz. Die Funktion sucht ab dem aktuellen Lesezeiger das nächste Bild
// (Chunk 0xF1FA, 0xF100 wird übersprungen), dekodiert dessen Unter-Chunks direkt in ein Zielbild
// und gibt in EAX Flags zurück: Bit 0 = Pixel geändert, Bit 1 = Palette geändert. Alle anderen
// Register bleiben erhalten.
//
// Film-Datensatz [B] (Felder unausgerichtet):
//   +0x02 u32 Lesezeiger (nächstes Bild)      +0x3B u8  Farbversatz (wird auf jeden Pixel addiert)
//   +0x23 s32 Ziel-x   +0x27 s32 Ziel-y        +0x3F s32 Anzahl Palettenfarben ab dem Versatz
//   +0x2B s32 Quell-x  +0x2F s32 Quell-y       +0x43 s32 Änderung: linker Rand (schneller Pfad)
//   +0x33 s32 Breite   +0x37 s32 Höhe          +0x47 s32 Änderung: obere Zeile
//   +0x53 u32 Zielbild (s16 Breite, s16 Höhe,  +0x4B s32 Änderung: Breite
//             Pixel ab +6)                     +0x4F s32 Änderung: Höhe
//   +0x5B u32 Palette (3 Byte je Farbe, 6 Bit) +0x6B/+0x6D u16 Breite/Höhe des Films
//
// Der Ausschnitt wird auf das Zielbild zugeschnitten. Passt der Film genau (Versatz 0, kein
// Quellversatz, gleiche Größe), nimmt das Original einen schnellen Pfad ohne Einzelpixelprüfung und
// merkt sich das geänderte Rechteck; sonst prüft es jedes Pixel gegen den Ausschnitt.
//
// Eigenheiten des Originals, die der Ersatz übernimmt [B]:
// - DELTA_FLC (7) im zugeschnittenen Pfad: Die Zeilenzahl wird vorab auf 0 heruntergezählt, danach
//   wird nur die erste Zeile mit Paketen bearbeitet (oder übersprungen), dann endet der Chunk.
// - DELTA_FLI (12) liest je Zeile zuerst einen Spaltenversatz und dann die Paketanzahl (Standard-FLI
//   hat nur die Paketanzahl).
// - Wortweise Kopien addieren den Versatz als 16-Bit-Wert (Übertrag ins obere Byte).
// - Beim zugeschnittenen Wiederholen von Wortpaaren wechseln die beiden Bytes nur bei sichtbaren
//   Pixeln.
// - Bilder mit Größe ≤ 16 setzen den Lesezeiger hinter den Bildkopf statt hinter das Bild.
#include <cstring>

#include "ersatz/ersatz.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

uint8_t rb(uint32_t a) { return *static_cast<const uint8_t *>(mem::ptr(a)); }
void wb(uint32_t a, uint8_t v) { *static_cast<uint8_t *>(mem::ptr(a)) = v; }
uint16_t rw(uint32_t a) {
    uint16_t v;
    std::memcpy(&v, mem::ptr(a), 2);
    return v;
}
void ww(uint32_t a, uint16_t v) { std::memcpy(mem::ptr(a), &v, 2); }
int32_t rd(uint32_t a) {
    int32_t v;
    std::memcpy(&v, mem::ptr(a), 4);
    return v;
}
void wd(uint32_t a, int32_t v) { std::memcpy(mem::ptr(a), &v, 4); }
void copy(uint32_t dst, uint32_t src, uint32_t n) { std::memmove(mem::ptr(dst), mem::ptr(src), n); }
void fill(uint32_t dst, uint8_t v, uint32_t n) { std::memset(mem::ptr(dst), v, n); }

enum Field : uint32_t {
    kRead = 0x02, kDstX = 0x23, kDstY = 0x27, kSrcX = 0x2B, kSrcY = 0x2F, kW = 0x33, kH = 0x37,
    kColor = 0x3B, kPalCount = 0x3F, kDirtyX = 0x43, kDirtyY = 0x47, kDirtyW = 0x4B, kDirtyH = 0x4F,
    kImage = 0x53, kPalette = 0x5B, kFlcW = 0x6B, kFlcH = 0x6D,
};

struct Frame {
    uint32_t a;          // Datensatz
    int32_t stride;      // Breite des Zielbilds
    int32_t sx, sy;      // Quellversatz (nach Zuschnitt)
    int32_t w, h;        // Ausschnitt (nach Zuschnitt)
    int32_t right;       // sx + w: erste Spalte rechts außerhalb (in Filmkoordinaten)
    int32_t bottom;      // sy + h
    uint32_t dst;        // Zielpixel der linken oberen Ecke des Ausschnitts
    uint32_t origin;     // Zielpixel von Filmpunkt (0, 0)
    uint32_t row_dst;    // Zielpixel von Filmspalte 0 in der ersten Ausschnittzeile
    uint8_t c;           // Farbversatz
    uint16_t cc;         // Versatz in beiden Bytes
    bool fast;
    uint32_t flc_w;
    bool visible(int32_t x) const { return x >= sx && x < right; }
};

// Palette (Chunk 4: 8 Bit je Kanal → >> 2; Chunk 11: schon 6 Bit)
void palette(const Frame &f, uint32_t p, int shift) {
    const uint32_t pal = uint32_t(rd(f.a + kPalette));
    if (!pal) return;
    uint16_t packets = rw(p);
    p += 2;
    uint32_t e = pal + f.c * 3u;
    int32_t left = rd(f.a + kPalCount);
    while (packets != 0) {
        const uint8_t skip = rb(p);
        left -= skip;
        if (left <= 0) return;
        e += skip * 3u;
        uint8_t n = rb(p + 1);  // 0 = 256
        p += 2;
        do {
            for (int k = 0; k < 3; ++k) wb(e++, uint8_t(rb(p++) >> shift));
            if (--left == 0) break;
        } while (--n != 0);
        --packets;
    }
}

// DELTA_FLC (7): Zeilen mit Wortpaketen
void delta_flc(const Frame &f, uint32_t p) {
    uint16_t lines = rw(p);
    p += 2;
    uint32_t d = f.origin;
    if (!f.fast) {
        int32_t above = f.sy, below = f.bottom;  // sy − y bzw. sy + h − y
        int16_t w;
        for (;;) {
            w = int16_t(rw(p));
            p += 2;
            if (w >= 0) break;
            if ((w & 0xC000) == 0x8000 && above < 1 && below > 0 && int32_t(f.flc_w) - 1 < f.right)
                wb(d + f.flc_w - 1, uint8_t(uint8_t(w) + f.c));
            if ((w & 0xC000) == 0xC000) {
                d += uint32_t(-int32_t(w) * f.stride);
                above += w;
                below += w;
            }
        }
        int16_t n = w;
        if (above >= 1 || below <= 0) {
            return;  // Pakete würden nur übersprungen, der Chunk endet danach ohnehin
        }
        int32_t x = 0;
        for (; n > 0; --n) {
            const uint8_t skip = rb(p);
            x += skip;
            d += skip;
            int8_t cnt = int8_t(rb(p + 1));
            p += 2;
            if (cnt > 0) {
                if (x >= f.sx && x + 2 * cnt <= f.right) {
                    x += 2 * cnt;
                    for (; cnt > 0; --cnt, d += 2, p += 2) ww(d, uint16_t(f.cc + rw(p)));
                } else {
                    for (int16_t i = int16_t(2 * cnt); i > 0; --i, ++d, ++p, ++x)
                        if (f.visible(x)) wb(d, uint8_t(f.c + rb(p)));
                }
            } else {
                const uint16_t v = uint16_t(f.cc + rw(p));
                p += 2;
                if (x >= f.sx && x - 2 * cnt <= f.right) {
                    x -= 2 * cnt;
                    for (; cnt < 0; ++cnt, d += 2) ww(d, v);
                } else {
                    uint8_t lo = uint8_t(v), hi = uint8_t(v >> 8);
                    for (int16_t i = int16_t(2 * cnt); i < 0; ++i, ++d, ++x)
                        if (f.visible(x)) {
                            wb(d, lo);
                            std::swap(lo, hi);
                        }
                }
            }
        }
        (void)lines;
        return;
    }
    if (lines == 0) return;
    wd(f.a + kDirtyH, lines);
    bool first = true;
    for (;;) {
        int16_t w;
        for (;;) {
            w = int16_t(rw(p));
            p += 2;
            if (w >= 0) break;
            if ((w & 0xC000) == 0x8000) wb(d + f.w - 1, uint8_t(w));
            if ((w & 0xC000) == 0xC000) {
                d += uint32_t(-int32_t(w) * f.stride);
                const uint32_t fld = f.a + (first ? kDirtyY : kDirtyH);
                wd(fld, rd(fld) - w);
            }
        }
        const uint32_t next = d + uint32_t(f.stride);
        if (w != 0) {
            if (int32_t(rb(p)) < rd(f.a + kDirtyX)) wd(f.a + kDirtyX, rb(p));
            const uint32_t start = d;
            uint16_t n = uint16_t(w);
            do {
                d += rb(p);
                int8_t cnt = int8_t(rb(p + 1));
                p += 2;
                if (cnt > 0) {
                    copy(d, p, 2u * cnt);
                    d += 2u * cnt;
                    p += 2u * cnt;
                } else {
                    const uint16_t v = rw(p);
                    p += 2;
                    for (; cnt < 0; ++cnt, d += 2) ww(d, v);
                }
            } while (--n != 0);
            if (int32_t(d - start) > rd(f.a + kDirtyW)) wd(f.a + kDirtyW, int32_t(d - start));
        }
        if (--lines == 0) break;
        d = next;
        first = false;
    }
    wd(f.a + kDirtyW, rd(f.a + kDirtyW) - rd(f.a + kDirtyX));
}

// DELTA_FLI (12) in der Lesart der Engine: je Zeile Spaltenversatz, Paketanzahl, Pakete
void delta_fli(const Frame &f, uint32_t p) {
    const uint16_t y0 = rw(p);
    uint16_t lines = rw(p + 2);
    p += 4;
    uint32_t row = f.origin + uint32_t(y0 * f.stride);
    if (!f.fast) {
        int32_t above = f.sy - y0, below = f.bottom - y0;
        for (; lines != 0; --lines, --above, --below, row += uint32_t(f.stride)) {
            const uint8_t first = rb(p);
            uint8_t packets = rb(p + 1);
            p += 2;
            int32_t x = first;
            uint32_t d = row + first;
            if (above >= 1 || below <= 0) {
                for (; packets != 0; --packets) {
                    const int8_t cnt = int8_t(rb(p + 1));
                    p += 2;
                    p += cnt > 0 ? uint32_t(cnt) : 1u;
                }
                continue;
            }
            for (; packets != 0; --packets) {
                const uint8_t skip = rb(p);
                x += skip;
                d += skip;
                int8_t cnt = int8_t(rb(p + 1));
                p += 2;
                if (cnt > 0) {
                    if (x >= f.sx && x + cnt <= f.right) {
                        x += cnt;
                        for (; cnt > 0; --cnt) wb(d++, uint8_t(f.c + rb(p++)));
                    } else {
                        for (; cnt > 0; --cnt, ++d, ++p, ++x)
                            if (f.visible(x)) wb(d, uint8_t(f.c + rb(p)));
                    }
                } else {
                    const uint8_t v = uint8_t(f.c + rb(p++));
                    if (x >= f.sx && x - cnt <= f.right) {
                        x -= cnt;
                        for (; cnt < 0; ++cnt) wb(d++, v);
                    } else {
                        for (; cnt < 0; ++cnt, ++d, ++x)
                            if (f.visible(x)) wb(d, v);
                    }
                }
            }
        }
        return;
    }
    wd(f.a + kDirtyY, y0);
    wd(f.a + kDirtyH, lines);
    for (; lines != 0; --lines) {
        const uint32_t start = row, next = row + uint32_t(f.stride);
        const uint8_t first = rb(p);
        if (int32_t(first) < rd(f.a + kDirtyX)) wd(f.a + kDirtyX, first);
        uint32_t d = row + first;
        uint8_t packets = rb(p + 1);
        p += 2;
        for (; packets != 0; --packets) {
            d += rb(p);
            const int8_t cnt = int8_t(rb(p + 1));
            p += 2;
            if (cnt > 0) {
                copy(d, p, uint32_t(cnt));
                d += uint32_t(cnt);
                p += uint32_t(cnt);
            } else {
                fill(d, rb(p), uint32_t(-cnt));
                d += uint32_t(-cnt);
                ++p;
            }
        }
        if (int32_t(d - start) > rd(f.a + kDirtyW)) wd(f.a + kDirtyW, int32_t(d - start));
        row = next;
    }
    wd(f.a + kDirtyW, rd(f.a + kDirtyW) - rd(f.a + kDirtyX));
}

// BYTE_RUN (15): Vollbild, lauflängenkodiert
void byte_run(const Frame &f, uint32_t p) {
    uint32_t out = f.row_dst;
    if (!f.fast) {
        // Zeilen oberhalb des Ausschnitts überspringen
        for (uint32_t rows = uint32_t(f.sy); rows != 0; --rows) {
            ++p;
            for (int32_t x = int32_t(f.flc_w); x != 0;) {
                const int8_t cnt = int8_t(rb(p++));
                if (cnt < 0) {
                    x += cnt;
                    p += uint32_t(-cnt);
                } else {
                    ++p;
                    x -= cnt;
                }
            }
        }
        for (uint32_t rows = uint32_t(f.h); rows != 0; --rows) {
            ++p;
            for (int32_t x = 0; x != int32_t(f.flc_w);) {
                int8_t cnt = int8_t(rb(p++));
                if (cnt < 0) {
                    if (x >= f.sx && x - cnt <= f.right) {
                        x -= cnt;
                        for (; cnt < 0; ++cnt) wb(out++, uint8_t(f.c + rb(p++)));
                    } else {
                        for (; cnt < 0; ++cnt, ++out, ++p, ++x)
                            if (f.visible(x)) wb(out, uint8_t(f.c + rb(p)));
                    }
                } else {
                    const uint8_t v = uint8_t(f.c + rb(p++));
                    if (x >= f.sx && x + cnt <= f.right) {
                        x += cnt;
                        fill(out, v, uint32_t(cnt));
                        out += uint32_t(cnt);
                    } else {
                        for (; cnt > 0; --cnt, ++out, ++x)
                            if (f.visible(x)) wb(out, v);
                    }
                }
            }
            out += uint32_t(f.stride - int32_t(f.flc_w));
        }
        return;
    }
    for (uint32_t rows = uint32_t(f.h); rows != 0; --rows) {
        const uint32_t next = out + uint32_t(f.stride);
        ++p;
        if (f.w != 0)
            for (int32_t x = 0; x != f.w;) {
                const int8_t cnt = int8_t(rb(p++));
                if (cnt < 0) {
                    x -= cnt;
                    copy(out, p, uint32_t(-cnt));
                    out += uint32_t(-cnt);
                    p += uint32_t(-cnt);
                } else {
                    x += cnt;
                    fill(out, rb(p++), uint32_t(cnt));
                    out += uint32_t(cnt);
                }
            }
        out = next;
    }
}

// FLI_COPY (16): Vollbild, roh
void raw_copy(const Frame &f, uint32_t p) {
    uint32_t d = f.dst;
    if (!f.fast) {
        p += f.flc_w * uint32_t(f.sy) + uint32_t(f.sx);
        for (uint32_t rows = uint32_t(f.h); rows != 0; --rows) {
            for (int32_t k = f.w; k > 0; --k) wb(d++, uint8_t(f.c + rb(p++)));
            p += f.flc_w - uint32_t(f.w);
            d += uint32_t(f.stride - f.w);
        }
        return;
    }
    for (uint32_t rows = uint32_t(f.h); rows != 0; --rows) {
        copy(d, p, uint32_t(f.w));
        d += uint32_t(f.stride);
        p += uint32_t(f.w);
    }
}

}  // namespace

void flc_frame(Regs &r) {
    Frame f{};
    f.a = r.eax;
    const uint32_t a = f.a;
    const uint32_t img = uint32_t(rd(a + kImage));
    f.stride = int16_t(rw(img));
    const int32_t img_h = int16_t(rw(img + 2));
    int32_t dx = rd(a + kDstX), dy = rd(a + kDstY);
    f.sx = rd(a + kSrcX);
    f.sy = rd(a + kSrcY);
    f.w = rd(a + kW);
    f.h = rd(a + kH);
    wd(a + kDirtyX, 0x7FFFFFFF);
    wd(a + kDirtyY, 0);
    wd(a + kDirtyW, 0);
    wd(a + kDirtyH, f.h);
    f.c = rb(a + kColor);
    f.cc = uint16_t(f.c << 8 | f.c);
    f.flc_w = rw(a + kFlcW);
    // Zuschnitt auf das Zielbild
    if (dx < 0) f.sx -= dx, f.w += dx, dx = 0;
    if (dy < 0) f.sy -= dy, f.h += dy, dy = 0;
    if (dx + f.w > f.stride) f.w -= dx + f.w - f.stride;
    if (dy + f.h > img_h) f.h -= dy + f.h - img_h;
    f.fast = f.c == 0 && int32_t(f.flc_w) == f.w && int32_t(rw(a + kFlcH)) == f.h && f.sx == 0 && f.sy == 0;

    // nächstes Bild suchen
    uint32_t p = uint32_t(rd(a + kRead)), size;
    for (;;) {
        p += 4;
        size = uint32_t(rd(p - 4));
        const uint16_t type = rw(p);
        p += 2;
        if (type == 0xF100) p += size - 6;
        if (type == 0xF1FA) break;
    }
    uint16_t chunks = rw(p);
    p += 10;
    uint8_t flags = 0;
    if (size <= 16 || chunks == 0 || f.w <= 0 || f.h <= 0) {
        wd(a + kRead, int32_t(p));
    } else {
        wd(a + kRead, int32_t(p - 16 + size));
        f.right = f.sx + f.w;
        f.bottom = f.sy + f.h;
        const uint32_t base = img + 6;
        f.dst = base + uint32_t(dx) + uint32_t(dy * f.stride);
        f.origin = base + uint32_t(dx - f.sx) + uint32_t((dy - f.sy) * f.stride);
        f.row_dst = base + uint32_t(dx - f.sx) + uint32_t(dy * f.stride);
        do {
            const uint32_t chunk = p, csize = uint32_t(rd(p));
            const uint32_t data = p + 6;
            switch (rw(p + 4)) {
                case 4: flags |= 2, palette(f, data, 2); break;
                case 11: flags |= 2, palette(f, data, 0); break;
                case 7: flags |= 1, delta_flc(f, data); break;
                case 12: flags |= 1, delta_fli(f, data); break;
                case 13:  // BLACK: Ausschnitt mit dem Farbversatz füllen
                    flags |= 1;
                    for (uint32_t rows = uint32_t(f.h), d = f.dst; rows != 0; --rows, d += uint32_t(f.stride))
                        fill(d, f.c, uint32_t(f.w));
                    break;
                case 15: flags |= 1, byte_run(f, data); break;
                case 16: flags |= 1, raw_copy(f, data); break;
                default: break;
            }
            p = chunk + csize;
            poll_timer();
        } while (--chunks != 0);
    }
    if (rd(a + kDirtyW) == 0) {
        wd(a + kDirtyW, f.w);
        wd(a + kDirtyX, 0);
    }
    r.eax = flags;
}

}  // namespace bs::ersatz
