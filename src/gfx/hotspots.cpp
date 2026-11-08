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
constexpr uint32_t kScript = 0xA6860, kScriptSize = 0x9271C;  // geladenes Skript, Länge in Byte
constexpr int kFieldTop = 60, kFieldH = 360;                 // Spielfeld auf dem Bildschirm

template <class T>
T rd(uint32_t linear) {
    return *static_cast<const T *>(mem::ptr(linear));
}

Mode g_mode = Mode::Off;

// Nummern, die das Skript abfragt: Befehl 4 (Bereich) und 5 (Objekt), Aufbau
// [Befehl][Nummer][Sprungziel dword, relativ zum Skriptanfang] (Handler 0x13760/0x137D0) [B].
struct Asked {
    uint32_t base = 0, size = 0;
    bool region[256] = {}, object[256] = {};
} g_asked;

void scan_script() {
    const uint32_t base = mem::obj3<uint32_t>(kScript), size = mem::obj3<uint32_t>(kScriptSize);
    if (base == g_asked.base && size == g_asked.size) return;
    g_asked = {};
    g_asked.base = base;
    g_asked.size = size;
    if (base == 0 || size < 6 || size > (16u << 20)) return;
    int nr = 0, no = 0;
    for (uint32_t i = 0; i + 6 <= size; ++i) {
        const uint8_t op = rd<uint8_t>(base + i);
        if (op != 4 && op != 5) continue;
        if (rd<uint32_t>(base + i + 2) >= size) continue;  // Sprungziel muss im Skript liegen
        const uint8_t id = rd<uint8_t>(base + i + 1);
        bool &f = op == 4 ? g_asked.region[id] : g_asked.object[id];
        if (!f) f = true, ++(op == 4 ? nr : no);
    }
    for (int v = 0; v < 256; ++v)
        if (g_asked.region[v]) log::trace(log::Channel::Int, "Hotspots: Skript fragt Bereich %d ab", v);
    log::info("Hotspots: Skript %u Byte, %d Bereichs- und %d Objektnummern abgefragt", size, nr, no);
}
std::vector<uint8_t> g_hit;  // Deckmaske des gerade gezeichneten Objekts

// Dekodierte Maske, neu bei Raumwechsel (anderer Zeiger oder andere Größe).
struct Mask {
    uint32_t ptr = 0;
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    uint8_t walk = 0;  // Nummer mit den meisten Pixeln
    uint8_t at(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? 0 : px[size_t(y) * w + x]; }
} g_mask;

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
    size_t count[256] = {};
    g_mask.walk = 0;
    for (uint8_t v : g_mask.px) ++count[v];
    for (int v = 1; v < 256; ++v)
        if (count[v] > count[g_mask.walk]) g_mask.walk = uint8_t(v);
    for (int v = 1; v < 256; ++v)
        if (count[v]) log::trace(log::Channel::Int, "Hotspots: Bereich %d: %zu Pixel", v, count[v]);
    log::info("Hotspots: Mausmaske %d×%d (Format %u) gelesen", w, h, fmt);
    return true;
}

// Hat das Objekt am Punkt (lx, ly) relativ zu seiner linken oberen Ecke einen Pixel? Nachbau des
// Treffertests 0x13170 (Formate 0x100–0x400 zeilenweise gepackt, sonst roh) [B].
bool opaque(uint32_t obj, int w, int lx, int ly) {
    if (rd<uint8_t>(obj + 0x0D) & 0x40) return true;  // ganzes Rechteck zählt
    const uint32_t spr = rd<uint32_t>(obj + 0x38);
    if (rd<uint8_t>(spr + 4) & 1) lx = w - 1 - lx;   // gespiegelt
    const uint32_t s = spr + 6;
    uint32_t e, start, len, px;
    switch (rd<uint16_t>(spr + 4) & 0x0F00) {
        case 0x100:
            e = s + 4u * ly;
            start = rd<uint8_t>(e + 2), len = rd<uint8_t>(e + 3);
            px = e + (rd<uint16_t>(e) & 0x7FFF);
            break;
        case 0x200:
            e = s + 8u * ly;
            start = rd<uint16_t>(e + 4), len = rd<uint16_t>(e + 6);
            px = e + (rd<uint32_t>(e) & 0x7FFFFFFF);
            break;
        case 0x300: {
            e = s + 4u * ly;
            const uint32_t d = rd<uint32_t>(e);
            start = d >> 25 & 0x3F, len = d >> 17 & 0xFF;
            px = e + (d & 0x1FFFF);
            break;
        }
        case 0x400: {
            e = s + 6u * ly;
            start = rd<uint16_t>(e) & 0xFFF;
            const uint32_t d = rd<uint32_t>(e + 2);
            len = d >> 20;
            px = e + 2 + (d & 0xFFFFF);
            break;
        }
        default: return rd<uint8_t>(s + uint32_t(ly) * w + lx) != 0;
    }
    const int x = lx - int(start);
    return x >= 0 && uint32_t(x) < len && rd<uint8_t>(px + x) != 0;
}

uint32_t region_color(uint8_t id) {
    // gut unterscheidbare Farben, nach Bereichsnummer verteilt
    static const uint32_t pal[] = {0xFF4040, 0x40FF40, 0x40A0FF, 0xFF40FF, 0x40FFFF, 0xFF9020, 0xA060FF, 0xFFFFFF};
    return pal[(id * 7u + id / 10u) % 8];
}

void put(uint32_t *px, int w, int h, int x, int y, uint32_t c) {
    if (x >= 0 && y >= kFieldTop && x < w && y < kFieldTop + kFieldH && y < h) px[size_t(y) * w + x] = c;
}

}  // namespace

void cycle() {
    g_mode = Mode((int(g_mode) + 1) % 4);
    static const char *names[] = {"aus", "Objekte und Bereiche", "nur Objekte", "nur Bereiche"};
    log::info("Hotspot-Anzeige: %s", names[int(g_mode)]);
}

Mode mode() { return g_mode; }
void set_mode(Mode m) { g_mode = m; }

void draw(uint32_t *px, int w, int h) {
    if (g_mode == Mode::Off || w != 640 || h < kFieldTop + kFieldH) return;
    if (!load_mask()) return;
    scan_script();
    const int sx = mem::obj3<int32_t>(kScrollX), sy = mem::obj3<int32_t>(kScrollY);

    // Bereiche der Mausmaske: Ränder jeder Nummer einfärben. Die Lauffläche (größter Bereich) bleibt
    // frei, sie ist kein Gegenstand [V: größter Bereich = Lauffläche].
    if (g_mode == Mode::All || g_mode == Mode::Regions) for (int y = 0; y < kFieldH; ++y) {
        for (int x = 0; x < w; ++x) {
            const int wx = x + sx, wy = y + sy;
            const uint8_t v = g_mask.at(wx, wy);
            if (v == 0 || v == g_mask.walk || !g_asked.region[v]) continue;
            uint32_t &d = px[size_t(y + kFieldTop) * w + x];
            const uint32_t c = region_color(v);
            if (g_mask.at(wx - 1, wy) != v || g_mask.at(wx + 1, wy) != v || g_mask.at(wx, wy - 1) != v ||
                g_mask.at(wx, wy + 1) != v)
                d = c;
            else  // Fläche halb durchsichtig einfärben
                d = (d >> 1 & 0x7F7F7F) + (c >> 1 & 0x7F7F7F);
        }
    }

    if (g_mode != Mode::All && g_mode != Mode::Objects) return;
    // Objekte: Liste nach Priorität, Eintrag 0 (Mauszeiger) auslassen
    const uint32_t end = mem::obj3_lin(kListEnd), cursor = mem::obj3_lin(kObjects);
    uint32_t p = mem::obj3<uint32_t>(kListHead);
    for (int guard = 0; p != 0 && p != end && guard < 1024; ++guard, p = rd<uint32_t>(p + 4)) {
        if (p == cursor || !g_asked.object[rd<uint16_t>(p + 0x40) & 0xFF]) continue;
        const int ox = rd<int32_t>(p + 0x0E), oy = rd<int32_t>(p + 0x12);
        const int ow = rd<int32_t>(p + 0x26), oh = rd<int32_t>(p + 0x2A);
        if (ow <= 0 || oh <= 0 || ow > 2048 || oh > 1024) continue;
        // Deckmaske mit 1 Pixel Rand, dann Umriss: deckender Pixel mit freiem Nachbarn
        const int mw = ow + 2;
        g_hit.assign(size_t(mw) * (oh + 2), 0);
        for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) g_hit[size_t(y + 1) * mw + x + 1] = opaque(p, ow, x, y);
        const int bx = ox - sx, by = oy - sy + kFieldTop;
        for (int y = 1; y <= oh; ++y)
            for (int x = 1; x <= ow; ++x) {
                const size_t i = size_t(y) * mw + x;
                if (g_hit[i] && !(g_hit[i - 1] && g_hit[i + 1] && g_hit[i - mw] && g_hit[i + mw]))
                    put(px, w, h, bx + x - 1, by + y - 1, 0xFFFF00);
            }
    }
}

}  // namespace bs::gfx::hotspots
