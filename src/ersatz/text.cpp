// Ersatz der Textausgabe der Engine: Textbreite (Original 0x224C0) und Text zeichnen (0x22820),
// docs/ersatz.md.
//
// Schrift-Datensatz [B]:
//   +0x00 u32 Art: 0 = 1 Bit je Pixel (Farbe aus dem Aufruf), 1 = 8 Bit je Pixel (0 = durchsichtig)
//   +0x04 u32 erstes Zeichen          +0x14 u32 Glyphendaten
//   +0x08 u32 Zeilenhöhe              +0x18 s32 Bytes je Glyphenzeile
//   +0x0C u32 feste Vorschubbreite    +0x1C u32 Glyphentabelle (u32 je Zeichen, s. u.)
//   +0x10 s32 Grundlinie (y-Versatz)  +0x20 u32 Vorschubtabelle (u16 je Zeichen) oder 0
//                                     +0x24 u32 x-Versatztabelle (s16 je Zeichen) oder 0
// Glyphe Art 0: Bit 0–15 Breite in Pixeln, 16–19 erstes Bit im Wort, 20–31 Wortversatz;
// Art 1: Bit 0–15 Breite, 16–31 Byteversatz. Ein Eintrag 0 heißt: Zeichen fehlt in der Schrift.
//
// Texte sind DOS-kodiert (Codepage 437). Umlaute werden auf Latin-1 umgesetzt; fehlt die Glyphe,
// schreibt die Engine „ae“, „oe“, „ue“, „ss“ bzw. „Ae“/„AE“ (je nachdem, ob danach ein
// Kleinbuchstabe folgt). Zeichen unterhalb des ersten Zeichens der Schrift werden übersprungen.
#include <cstring>

#include "ersatz/ersatz.h"
#include "platform/log.h"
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
uint32_t rd(uint32_t a) {
    uint32_t v;
    std::memcpy(&v, mem::ptr(a), 4);
    return v;
}

constexpr uint32_t kTarget = 0x868BC;  // Zielbild (s16 Breite, Pixel ab +6) [B]

struct Font {
    uint32_t a;
    uint32_t first() const { return rd(a + 0x04); }
    uint32_t glyph_table() const { return rd(a + 0x1C); }
    // Eintrag in der Glyphentabelle; idx kann (wie im Original) vor der Tabelle liegen.
    uint32_t glyph(int32_t idx) const { return rd(glyph_table() + uint32_t(idx * 4)); }
    uint32_t advance(uint8_t idx) const {
        const uint32_t t = rd(a + 0x20);
        return t ? rw(t + idx * 2u) : rd(a + 0x0C);
    }
    int32_t x_offset(uint8_t idx) const {
        const uint32_t t = rd(a + 0x24);
        return t ? int16_t(rw(t + idx * 2u)) : 0;
    }
};

// CP437-Umlaute → Latin-1
uint8_t to_latin1(uint8_t c) {
    switch (c) {
        case 0x84: return 0xE4;  // ä
        case 0x94: return 0xF6;  // ö
        case 0x81: return 0xFC;  // ü
        case 0x8E: return 0xC4;  // Ä
        case 0x99: return 0xD6;  // Ö
        case 0x9A: return 0xDC;  // Ü
        case 0xE1: return 0xDF;  // ß
        default: return c;
    }
}
bool lower_follows(uint8_t n) {
    switch (n) {
        case 0x84: case 0xE4: case 0x94: case 0xF6: case 0x81: case 0xFC: case 0xE1: case 0xDF: return true;
        default: return n >= 'a' && n <= 'z';
    }
}

// Zeichen für Zeichen wie die Engine: Umsetzung, Ersatz fehlender Umlaute, Überspringen zu kleiner
// Zeichen. Liefert den Index in die Tabellen der Schrift.
struct Reader {
    const Font &f;
    uint32_t s;
    uint8_t pending = 0;
    bool next(uint8_t &idx) {
        for (;;) {
            uint8_t c;
            if (pending) {
                c = pending;
                pending = 0;
            } else {
                c = rb(s++);
                if (c == 0) return false;
                c = to_latin1(c);
                // nur bei Umlauten prüft die Engine, ob die Glyphe fehlt
                const bool umlaut = c == 0xE4 || c == 0xF6 || c == 0xFC || c == 0xDF || c == 0xC4 ||
                                    c == 0xD6 || c == 0xDC;
                if (umlaut && f.glyph(int32_t(c) - int32_t(f.first())) == 0) switch (c) {
                        case 0xE4: c = 'a', pending = 'e'; break;
                        case 0xF6: c = 'o', pending = 'e'; break;
                        case 0xFC: c = 'u', pending = 'e'; break;
                        case 0xDF: c = 's', pending = 's'; break;
                        case 0xC4: case 0xD6: case 0xDC:
                            c = c == 0xC4 ? 'A' : c == 0xD6 ? 'O' : 'U';
                            pending = lower_follows(rb(s)) ? 'e' : 'E';
                            break;
                        default: break;
                    }
            }
            if (int32_t(c) >= int32_t(f.first())) {
                idx = uint8_t(c - uint8_t(f.first()));
                return true;
            }
        }
    }
};

uint32_t width_of(uint32_t str, const Font &f) {
    Reader rd_{f, str};
    uint32_t w = 0;
    for (uint8_t idx; rd_.next(idx);) w += f.advance(idx);
    return w;
}

}  // namespace

void text_width(Regs &r) {
    const Font f{r.edx};
    r.eax = width_of(r.eax, f);
    r.edx &= 0xFFFF0000;  // DL/DH enden auf 0 (Endezeichen), der Rest bleibt
}

// 0x22210: Breite des Textes str in der Schrift font, höchstens limit (vorzeichenbehaftet): passt das
// nächste Zeichen nicht mehr, endet der Text dort (0 an die Stelle des Zeichens, bei ersetzten
// Umlauten an die des Umlauts). Die Engine nimmt ohne Vorschubtabelle wie sonst die feste Breite.
uint32_t fit_text(uint32_t str, uint32_t font, int32_t limit, bool cut) {
    const Font f{font};
    Reader in{f, str};
    int32_t w = 0;
    for (uint8_t idx; in.next(idx);) {
        const int32_t n = w + int32_t(f.advance(idx));
        if (n > limit) {
            if (cut) wb(in.s - 1, 0);  // zuletzt gelesenes Zeichen (beim zweiten Teil eines Umlauts dieser)
            break;
        }
        w = n;
    }
    return uint32_t(w);
}

// EAX x, EDX y, EBX Text, ECX Schrift; Stack: Farbe, Schlüsselfarbe (Art 1: dieser Wert wird durch die
// Farbe ersetzt, −1 = keine). Danach wird der Bereich ausgegeben (0x26660).
void draw_text(Regs &r) { draw_text_at(int32_t(r.eax), r.edx, r.ebx, r.ecx, uint8_t(stack_arg(0)), stack_arg(1)); }
void draw_text_at(int32_t x, uint32_t ry, uint32_t str, uint32_t font, uint8_t color, uint32_t key) {
    Regs r{0, str, font, ry, 0, 0, 0};
    const Font f{r.ecx};
    const uint32_t kind = rd(f.a);
    const uint32_t text_w = width_of(r.ebx, f);
    if (kind > 1) {
        static bool once = false;
        if (!once) log::warn("Ersatz Text: unbekannte Schriftart %u, nichts gezeichnet", kind), once = true;
        return;
    }
    const int32_t h = int32_t(rd(f.a + 0x08));
    const int32_t y = int32_t(r.edx) - int32_t(rd(f.a + 0x10));
    const uint32_t tgt = mem::obj3<uint32_t>(kTarget);
    const int32_t stride = int16_t(rw(tgt));
    const uint32_t data = rd(f.a + 0x14);
    const int32_t row_bytes = int32_t(rd(f.a + 0x18));
    uint32_t pos = tgt + 6 + uint32_t(x) + uint32_t(y * stride);
    Reader in{f, r.ebx};
    for (uint8_t idx; in.next(idx); pos += f.advance(idx)) {
        uint32_t d0 = pos + uint32_t(f.x_offset(idx));
        const uint32_t g = f.glyph(idx);
        const uint32_t w = g & 0xFFFF;
        if (kind == 0) {
            const uint32_t words = row_bytes / 2 * 2;  // Zeilenbreite auf ganze Wörter (Richtung 0)
            uint32_t src = data + (g >> 20) * 2;
            for (int32_t row = 0; row < h; ++row, d0 += uint32_t(stride), src += words) {
                uint32_t d = d0, n = w, p = src;
                for (uint32_t bit = (g >> 16) & 0xF; n != 0; bit = 0) {
                    const uint16_t word = rw(p);
                    p += 2;
                    for (; bit < 16 && n != 0; ++bit, ++d, --n)
                        if (word & (0x8000u >> bit)) wb(d, color);
                }
            }
        } else {
            uint32_t src = data + (g >> 16);
            for (int32_t row = 0; row < h; ++row) {
                for (uint32_t k = 0; k < w; ++k, ++d0) {
                    const uint8_t b = rb(src++);
                    if (b) wb(d0, key != 0xFFFFFFFF && b == key ? color : b);
                }
                d0 += uint32_t(stride) - w;
                src += uint32_t(row_bytes) - w;
            }
        }
        poll_timer();
    }
    update_area(x, y, int32_t(text_w + 1), h, false);
}

}  // namespace bs::ersatz
