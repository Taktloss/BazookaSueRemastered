#include "gfx/hotspots.h"

#include <vector>

#include "platform/log.h"
#include "runtime/memory.h"

namespace bs::gfx::hotspots {
namespace {

// Engine-Variablen (Original-Adressen in obj3, docs/hotspots.md) [B]
constexpr uint32_t kScrollX = 0xABCA8, kScrollY = 0xABCA0;  // int32, Weltpixel
constexpr uint32_t kMaskPtr = 0xA6F60;                       // lineare Adresse der Mausmaske
constexpr uint32_t kRoomW = 0xABA26, kRoomH = 0xABA24;       // uint16
constexpr uint32_t kMaskFormat = 0xABC5C;                    // 0 roh, 1 zeilenweise RLE
constexpr uint32_t kMaskRows = 0xA237C;                      // Format 1: Zeilenzeiger (dword je Zeile)
constexpr uint32_t kListHead = 0x86830;                      // Zeiger auf das erste Objekt
constexpr uint32_t kListEnd = 0x86874;                       // Endmarke der Objektliste
constexpr uint32_t kObjects = 0xA7310;                       // Eintrag 0 = Mauszeiger
constexpr int kFieldTop = 60, kFieldH = 360;                 // Spielfeld auf dem Bildschirm

bool g_on = false;

// Dekodierte Maske, neu bei Raumwechsel (anderer Zeiger oder andere Größe).
struct Mask {
    uint32_t ptr = 0;
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    uint8_t at(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? 0 : px[size_t(y) * w + x]; }
} g_mask;

template <class T>
T rd(uint32_t linear) {
    return *static_cast<const T *>(mem::ptr(linear));
}

bool load_mask() {
    const uint32_t p = mem::obj3<uint32_t>(kMaskPtr);
    const int w = mem::obj3<uint16_t>(kRoomW), h = mem::obj3<uint16_t>(kRoomH);
    if (p == 0 || w <= 0 || w > 8192 || h <= 0 || h > 1024) return false;
    if (p == g_mask.ptr && w == g_mask.w && h == g_mask.h) return true;
    g_mask.ptr = p;
    g_mask.w = w;
    g_mask.h = h;
    g_mask.px.assign(size_t(w) * h, 0);
    const uint8_t fmt = mem::obj3<uint8_t>(kMaskFormat);
    for (int y = 0; y < h; ++y) {
        uint8_t *row = &g_mask.px[size_t(y) * w];
        if (fmt == 0) {
            const uint8_t *src = static_cast<const uint8_t *>(mem::ptr(p + 0x10 + uint32_t(y) * w));
            std::copy(src, src + w, row);
            continue;
        }
        // Format 1: PCX-artige Lauflänge (Dekoder im Original 0x1DF30)
        uint32_t s = mem::obj3<uint32_t>(kMaskRows + 4u * y);
        if (s == 0) continue;
        for (int x = 0; x < w;) {
            uint8_t b = rd<uint8_t>(s++);
            int n = 1;
            if ((b & 0xC0) == 0xC0) n = b & 0x3F, b = rd<uint8_t>(s++);
            while (n-- > 0 && x < w) row[x++] = b;
        }
    }
    log::info("Hotspots: Mausmaske %d×%d (Format %u) gelesen", w, h, fmt);
    return true;
}

uint32_t region_color(uint8_t id) {
    // gut unterscheidbare Farben, nach Bereichsnummer verteilt
    static const uint32_t pal[] = {0xFF4040, 0x40FF40, 0x40A0FF, 0xFF40FF, 0x40FFFF, 0xFF9020, 0xA060FF, 0xFFFFFF};
    return pal[(id * 7u + id / 10u) % 8];
}

void put(uint32_t *px, int w, int h, int x, int y, uint32_t c) {
    if (x >= 0 && y >= kFieldTop && x < w && y < kFieldTop + kFieldH && y < h) px[size_t(y) * w + x] = c;
}

void rect(uint32_t *px, int w, int h, int x0, int y0, int rw, int rh, uint32_t c) {
    for (int t = 0; t < 1; ++t) {
        for (int x = x0; x < x0 + rw; ++x) put(px, w, h, x, y0 + t, c), put(px, w, h, x, y0 + rh - 1 - t, c);
        for (int y = y0; y < y0 + rh; ++y) put(px, w, h, x0 + t, y, c), put(px, w, h, x0 + rw - 1 - t, y, c);
    }
}

}  // namespace

void toggle() {
    g_on = !g_on;
    log::info("Hotspot-Anzeige %s", g_on ? "an" : "aus");
}

bool enabled() { return g_on; }

void draw(uint32_t *px, int w, int h) {
    if (!g_on || w != 640 || h < kFieldTop + kFieldH) return;
    if (!load_mask()) return;
    const int sx = mem::obj3<int32_t>(kScrollX), sy = mem::obj3<int32_t>(kScrollY);

    // Bereiche der Mausmaske: Ränder jeder Nummer einfärben
    for (int y = 0; y < kFieldH; ++y) {
        for (int x = 0; x < w; ++x) {
            const int wx = x + sx, wy = y + sy;
            const uint8_t v = g_mask.at(wx, wy);
            if (v == 0) continue;
            uint32_t &d = px[size_t(y + kFieldTop) * w + x];
            const uint32_t c = region_color(v);
            if (g_mask.at(wx - 1, wy) != v || g_mask.at(wx + 1, wy) != v || g_mask.at(wx, wy - 1) != v ||
                g_mask.at(wx, wy + 1) != v)
                d = c;
            else  // Fläche halb durchsichtig einfärben
                d = (d >> 1 & 0x7F7F7F) + (c >> 1 & 0x7F7F7F);
        }
    }

    // Objekte: Liste nach Priorität, Eintrag 0 (Mauszeiger) auslassen
    const uint32_t end = mem::obj3_lin(kListEnd), cursor = mem::obj3_lin(kObjects);
    uint32_t p = mem::obj3<uint32_t>(kListHead);
    for (int guard = 0; p != 0 && p != end && guard < 1024; ++guard, p = rd<uint32_t>(p + 4)) {
        if (p == cursor) continue;
        const int ox = rd<int32_t>(p + 0x0E), oy = rd<int32_t>(p + 0x12);
        const int ow = rd<int32_t>(p + 0x26), oh = rd<int32_t>(p + 0x2A);
        if (ow <= 0 || oh <= 0 || ow > 2048 || oh > 1024) continue;
        rect(px, w, h, ox - sx, oy - sy + kFieldTop, ow, oh, 0xFFFF00);
    }
}

}  // namespace bs::gfx::hotspots
