#include "gfx/hotspots.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <vector>

#include "ersatz/ersatz.h"
#include "gfx/vesa.h"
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
// Lage des Spielfelds auf dem Bildschirm, wie die Bildschirmausgabe 0x269F0 sie rechnet [B]:
// Byte = (y + [ABC70] − Scroll y + [ABC8C]) · Zeilenlänge + x + [ABC6C] − Scroll x + [ABC80] + [ABC88].
// [ABC6C]/[ABC70] zentrieren Räume, die kleiner als das Feld sind (0x24310); [ABC80] ist der
// Versatz des Felds in Bytes (z. B. 60 Zeilen), [ABC88]/[ABC8C] folgen beim Hardware-Scrollen dem
// Scroll (0x241C0). Feldgröße [ABC90]/[ABC94].
constexpr uint32_t kCenterX = 0xABC6C, kCenterY = 0xABC70, kFieldOff = 0xABC80, kHwX = 0xABC88, kHwY = 0xABC8C;
constexpr uint32_t kFieldW = 0xABC90, kFieldH = 0xABC94, kPitch = 0xABC7C;

// Welt → Bildschirm: Bildschirm = Welt + (dx, dy); sichtbar nur im Feld.
struct Field {
    int dx = 0, dy = 0;          // Welt → Bildschirm
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // Feld auf dem Bildschirm (halboffen)
} g_field;

template <class T>
T rd(uint32_t linear) {
    return *static_cast<const T *>(mem::ptr(linear));
}

Mode g_mode = Mode::Off, g_kind = Mode::All;  // Einstellung; Art, die F12 zeigt
bool g_held = false;                          // F12 ist unten
uint64_t g_down_at = 0;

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

// --- Darstellung: Jeder Bildpunkt gehört wie beim Treffertest zu höchstens einem Ziel, das vorderste
// gewinnt. So überschneiden sich keine Umrisse. Gezeichnet wird als eigene Ebene
// über dem fertigen Bild, weich auf die Fenstergröße gezogen.

// Ziel: 0 keins, 1–255 Bereich der Mausmaske, ab 256 Objekt (Platz in der Liste)
using Label = uint16_t;
constexpr Label kFirstObject = 256;
std::vector<Label> g_label, g_label_old;
std::vector<uint8_t> g_dist;     // Abstand zum nächsten Rand in Drittelpunkten
std::vector<Label> g_near;       // Ziel an diesem Rand
std::vector<uint32_t> g_layer;
Label g_hover_old = 0;
SDL_Texture *g_tex = nullptr;
int g_tw = 0, g_th = 0;

constexpr int kReach = 21;       // so weit wirkt der Rand (Drittelpunkte)
constexpr uint32_t kObjectColor = 0xFFD23C, kRegionColor = 0x2FE0D0;

// Abstand jedes Punkts zum nächsten Rand zwischen zwei Zielen (Chamfer 3-4, zwei Durchgänge)
void distances(int w, int h) {
    g_dist.assign(size_t(w) * h, uint8_t(kReach));
    g_near.assign(size_t(w) * h, 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            const Label p = g_label[i];
            auto edge = [&](Label q) {
                if (q != p) g_dist[i] = 0, g_near[i] = p ? p : q;
            };
            if (x) edge(g_label[i - 1]);
            if (x + 1 < w) edge(g_label[i + 1]);
            if (y) edge(g_label[i - w]);
            if (y + 1 < h) edge(g_label[i + w]);
        }
    auto take = [&](size_t i, size_t j, int cost) {
        const int d = g_dist[j] + cost;
        if (d < g_dist[i]) g_dist[i] = uint8_t(d), g_near[i] = g_near[j];
    };
    for (int y = 1; y < h; ++y)
        for (int x = 1; x + 1 < w; ++x) {
            const size_t i = size_t(y) * w + x;
            take(i, i - 1, 3), take(i, i - w, 3), take(i, i - w - 1, 4), take(i, i - w + 1, 4);
        }
    for (int y = h - 2; y >= 0; --y)
        for (int x = w - 2; x > 0; --x) {
            const size_t i = size_t(y) * w + x;
            take(i, i + 1, 3), take(i, i + w, 3), take(i, i + w + 1, 4), take(i, i + w - 1, 4);
        }
}

// Farbe und Deckkraft je Abstand, einmal gerechnet. Keine Linien: Die Umgebung wird abgedunkelt, die
// Ziele behalten ihre Farben und leuchten am Rand weich. Bereiche (Türen, Wege) sind groß und liegen
// hinter allem, sie bekommen nur einen Hauch Farbe; das Ziel unter dem Mauszeiger leuchtet stärker.
enum Kind { kObject, kRegion, kHoverObject, kHoverRegion, kKinds };
struct Ramp {
    uint32_t in[kKinds][kReach + 1], out[kKinds][kReach + 1];
    static constexpr float kDim = 0.50f;  // Abdunklung der Umgebung

    // Farbe c mit Deckkraft a über Schwarz mit Deckkraft dim, als ein ARGB-Wert
    static uint32_t over(uint32_t c, float a, float dim) {
        const float sum = a + dim * (1 - a);
        if (sum <= 0) return 0;
        uint32_t r = uint32_t(sum * 255 + 0.5f) << 24;
        for (int sh = 0; sh < 24; sh += 8) r |= uint32_t(float(c >> sh & 255) * a / sum + 0.5f) << sh;
        return r;
    }
    Ramp() {
        struct Look { uint32_t color; float rim, fill, glow; };
        static constexpr Look look[kKinds] = {{kObjectColor, 0.42f, 0.00f, 0.75f},
                                              {kRegionColor, 0.16f, 0.09f, 0.16f},
                                              {0xFFF0B0, 0.60f, 0.16f, 1.00f},
                                              {0xA8FFF4, 0.30f, 0.20f, 0.40f}};
        for (int k = 0; k < kKinds; ++k)
            for (int i = 0; i <= kReach; ++i) {
                const float f = 1.0f - float(i) / kReach;  // 1 am Rand, 0 am Ende der Reichweite
                in[k][i] = over(look[k].color, look[k].fill + look[k].rim * f * f * f, 0);
                out[k][i] = over(look[k].color, look[k].glow * f * f, kDim);
            }
    }
};

void paint(int w, int h, Label hover) {
    static const Ramp ramp;
    static const uint32_t dim = Ramp::over(0, 0, Ramp::kDim);
    g_layer.resize(size_t(w) * h);
    for (size_t i = 0; i < g_layer.size(); ++i) {
        const Label p = g_label[i], t = p ? p : g_near[i];
        if (!t) {
            g_layer[i] = dim;
            continue;
        }
        const int k = (t >= kFirstObject ? kObject : kRegion) + (t == hover ? kHoverObject : 0);
        g_layer[i] = (p ? ramp.in : ramp.out)[k][g_dist[i]];
    }
}

}  // namespace

void toggle() {
    g_mode = g_mode == Mode::Off ? g_kind : Mode::Off;
    static const char *names[] = {"aus", "Objekte und Bereiche", "nur Objekte", "nur Bereiche"};
    log::info("Hotspot-Anzeige: %s", names[int(g_mode)]);
}

void key_down(uint64_t ms) {
    g_held = true;
    g_down_at = ms;
}

void key_up(uint64_t ms) {
    if (!g_held) return;
    g_held = false;
    if (ms - g_down_at < 400) toggle();
}

Mode mode() { return g_mode; }
void set_mode(Mode m) {
    g_mode = m;
    if (m != Mode::Off) g_kind = m;
}

void draw(SDL_Renderer *ren, int w, int h, int mx, int my) {
    // Loslassen verpasst (Einstellungen offen, Fenster gewechselt)
    if (g_held && !SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_F12]) g_held = false;
    const Mode show = g_mode == Mode::Off && g_held ? g_kind : g_mode;
    if (show == Mode::Off) return;
    const int pitch = mem::obj3<int32_t>(kPitch);
    const gfx::vesa::View v = gfx::vesa::view();
    if (pitch <= 0 || uint32_t(pitch) != v.pitch || !load_mask()) return;
    scan_script();
    const int sx = mem::obj3<int32_t>(kScrollX), sy = mem::obj3<int32_t>(kScrollY);
    {
        // Feldversatz und Anzeigestart in Zeilen und Spalten zerlegen
        const int off = mem::obj3<int32_t>(kFieldOff) + mem::obj3<int32_t>(kHwX) +
                        mem::obj3<int32_t>(kHwY) * pitch - int(v.start);
        const int oy = off >= 0 ? off / pitch : -((-off + pitch - 1) / pitch), ox = off - oy * pitch;
        const int fx = ox + mem::obj3<int32_t>(kCenterX), fy = oy + mem::obj3<int32_t>(kCenterY);
        g_field = {fx - sx, fy - sy, fx, fy, fx + std::min(mem::obj3<int32_t>(kFieldW), g_mask.w),
                   fy + std::min(mem::obj3<int32_t>(kFieldH), g_mask.h)};
    }
    // sichtbarer Teil des Felds; nur er wird gerechnet, sein Rand zählt nicht als Umriss
    const int x0 = std::max(0, g_field.x0), y0 = std::max(0, g_field.y0);
    const int fw = std::min(w, g_field.x1) - x0, fh = std::min(h, g_field.y1) - y0;
    if (fw < 4 || fh < 4) return;
    g_label.assign(size_t(fw) * fh, 0);

    if (show == Mode::All || show == Mode::Objects) {
        // Objekte, vorderstes zuerst wie im Treffertest; Eintrag 0 (Mauszeiger) auslassen
        const uint32_t end = mem::obj3_lin(kListEnd), cursor = mem::obj3_lin(kObjects);
        uint32_t p = mem::obj3<uint32_t>(kListHead);
        for (int n = 0; p != 0 && p != end && n < 1024; ++n, p = rd<uint32_t>(p + 4)) {
            if (p == cursor || !g_asked.object[rd<uint16_t>(p + 0x40) & 0xFF]) continue;
            const int ow = rd<int32_t>(p + 0x26), oh = rd<int32_t>(p + 0x2A);
            if (ow <= 0 || oh <= 0 || ow > 2048 || oh > 1024) continue;
            const int bx = rd<int32_t>(p + 0x0E) + g_field.dx - x0, by = rd<int32_t>(p + 0x12) + g_field.dy - y0;
            for (int y = std::max(0, -by); y < oh && by + y < fh; ++y)
                for (int x = std::max(0, -bx); x < ow && bx + x < fw; ++x) {
                    Label &l = g_label[size_t(by + y) * fw + bx + x];
                    if (!l && ersatz::object_pixel(p, x, y)) l = Label(kFirstObject + n);
                }
        }
    }
    // Bereiche der Mausmaske darunter. Die Lauffläche (größter Bereich) bleibt frei, sie ist kein
    // Gegenstand [V: größter Bereich = Lauffläche].
    if (show == Mode::All || show == Mode::Regions)
        for (int y = 0; y < fh; ++y)
            for (int x = 0; x < fw; ++x) {
                Label &l = g_label[size_t(y) * fw + x];
                if (l) continue;
                const uint8_t m = g_mask.at(x + x0 - g_field.dx, y + y0 - g_field.dy);
                if (m && m != g_mask.walk && g_asked.region[m]) l = m;
            }

    mx -= x0, my -= y0;
    const Label hover = mx >= 0 && my >= 0 && mx < fw && my < fh ? g_label[size_t(my) * fw + mx] : Label(0);
    const bool resized = !g_tex || g_tw != fw || g_th != fh;
    const bool moved = resized || g_label != g_label_old;
    if (resized) {
        if (g_tex) SDL_DestroyTexture(g_tex);
        g_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, fw, fh);
        if (!g_tex) return;
        SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(g_tex, SDL_SCALEMODE_LINEAR);
        g_tw = fw, g_th = fh;
    }
    if (moved) {
        distances(fw, fh);
        g_label_old = g_label;
    }
    if (moved || hover != g_hover_old) {
        paint(fw, fh, hover);
        SDL_UpdateTexture(g_tex, nullptr, g_layer.data(), fw * 4);
        g_hover_old = hover;
    }
    const SDL_FRect dst{float(x0), float(y0), float(fw), float(fh)};
    SDL_RenderTexture(ren, g_tex, nullptr, &dst);
}

void release() {
    if (g_tex) SDL_DestroyTexture(g_tex);
    g_tex = nullptr;
}

}  // namespace bs::gfx::hotspots
