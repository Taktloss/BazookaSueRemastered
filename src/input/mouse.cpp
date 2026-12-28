#include "input/mouse.h"

#include <algorithm>

#include "platform/log.h"
#include "runtime/interrupts.h"

namespace bs::input::mouse {
namespace {

// Mauskoordinaten nach dem Microsoft-Maustreiber: Bereich per 07h/08h, Standard 0–639 × 0–199.
int g_x = 0, g_y = 0;
int g_min_x = 0, g_max_x = 639, g_min_y = 0, g_max_y = 199;
uint32_t g_buttons = 0;
int g_visible = -1;  // Zähler wie beim Treiber: sichtbar bei 0
int g_screen_w = 640, g_screen_h = 480;
uint32_t g_press_count[3] = {}, g_release_count[3] = {};
int g_press_x[3] = {}, g_press_y[3] = {}, g_release_x[3] = {}, g_release_y[3] = {};
int g_last_px = 0, g_last_py = 0;  // für Mickey-Zähler (0Bh)
int g_mickey_x = 0, g_mickey_y = 0;

void clamp() {
    g_x = std::clamp(g_x, g_min_x, g_max_x);
    g_y = std::clamp(g_y, g_min_y, g_max_y);
}

// Pixel -> Treiberkoordinaten. Die Engine setzt den Bereich in Achteln (Breite·8) und teilt die
// Werte aus 03h durch 8 [B] (0x28D30, 0x28E80). Der Faktor kommt aus der Breite; senkrecht wird
// nur begrenzt, nicht gestreckt: im Spiel setzt die Engine 0–5112 × 0–2872, also Zeile 0–359 [B]
// (int 33h 07h/08h, Lauf vom 2026-11-08). So begrenzt auch der
// DOS-Treiber.
void remap() {
    const int w = std::max(1, g_screen_w);
    const int k = std::max(1, (g_max_x - g_min_x + 1 + w / 2) / w);  // 0..5112 bei 640 -> 8
    // Ist der Bereich niedriger als der Bildschirm, liegt er mittig: das Spielfeld hat 360 Zeilen ab
    // Zeile 60, und die Engine zeichnet den Zeiger um diese 60 Zeilen versetzt [V] (passt zu den
    // Messungen vom 2026-11-08: ohne Versatz lag der Zeiger 60 Zeilen zu tief).
    const int range_h = (g_max_y - g_min_y + 1 + k / 2) / k;
    const int off_y = std::max(0, (g_screen_h - range_h) / 2);
    g_x = g_last_px * k;
    g_y = (g_last_py - off_y) * k;
    clamp();
}

}  // namespace

void set_screen(int width, int height) {
    g_screen_w = width;
    g_screen_h = height;
}

void update(int px, int py, uint32_t buttons) {
    g_mickey_x += px - g_last_px;  // Mickeys: 1 je Pixel [V], die Engine nutzt 0Bh nicht
    g_mickey_y += py - g_last_py;
    g_last_px = px;
    g_last_py = py;
    remap();
    for (int b = 0; b < 3; ++b) {
        const bool was = g_buttons & (1u << b), is = buttons & (1u << b);
        if (is && !was) ++g_press_count[b], g_press_x[b] = g_x, g_press_y[b] = g_y;
        if (!is && was) ++g_release_count[b], g_release_x[b] = g_x, g_release_y[b] = g_y;
    }
    g_buttons = buttons;
}

void int33(CpuRegs &r) {
    const uint16_t fn = r.eax.w.x;
    switch (fn) {
        case 0x00:  // Zurücksetzen: AX = FFFFh installiert, BX = Tastenzahl
            g_visible = -1;
            g_min_x = 0, g_max_x = 639, g_min_y = 0, g_max_y = 199;
            r.eax.w.x = 0xFFFF;
            r.ebx.w.x = 2;
            return;
        case 0x01: ++g_visible; return;  // anzeigen (Zeiger zeichnet das Spiel selbst [V])
        case 0x02: --g_visible; return;  // verbergen
        case 0x03:                       // Position und Tasten
            r.ebx.w.x = uint16_t(g_buttons);
            r.ecx.w.x = uint16_t(g_x);
            r.edx.w.x = uint16_t(g_y);
            return;
        case 0x04:  // Position setzen
            g_x = int16_t(r.ecx.w.x);
            g_y = int16_t(r.edx.w.x);
            clamp();
            return;
        case 0x05:    // Tastendruck-Zähler: BX Taste
        case 0x06: {  // Tastenloslass-Zähler
            const int b = std::min<int>(r.ebx.w.x, 2);
            const bool press = fn == 0x05;
            r.eax.w.x = uint16_t(g_buttons);
            r.ebx.w.x = uint16_t(press ? g_press_count[b] : g_release_count[b]);
            r.ecx.w.x = uint16_t(press ? g_press_x[b] : g_release_x[b]);
            r.edx.w.x = uint16_t(press ? g_press_y[b] : g_release_y[b]);
            (press ? g_press_count : g_release_count)[b] = 0;
            return;
        }
        case 0x07:  // waagrechter Bereich CX..DX
            g_min_x = std::min<int>(int16_t(r.ecx.w.x), int16_t(r.edx.w.x));
            g_max_x = std::max<int>(int16_t(r.ecx.w.x), int16_t(r.edx.w.x));
            remap();
            return;
        case 0x08:  // senkrechter Bereich
            g_min_y = std::min<int>(int16_t(r.ecx.w.x), int16_t(r.edx.w.x));
            g_max_y = std::max<int>(int16_t(r.ecx.w.x), int16_t(r.edx.w.x));
            remap();
            return;
        case 0x0B:  // Mickey-Zähler seit letztem Aufruf
            r.ecx.w.x = uint16_t(int16_t(g_mickey_x));
            r.edx.w.x = uint16_t(int16_t(g_mickey_y));
            g_mickey_x = g_mickey_y = 0;
            return;
        case 0x0F:  // Mickey/Pixel-Verhältnis: ohne Wirkung
        case 0x1A:  // Empfindlichkeit
            return;
        default: interrupts::unimplemented("int 33h", r);
    }
}

void state(uint32_t &buttons, int &x, int &y) {
    buttons = g_buttons;
    x = g_x;
    y = g_y;
}

void pixel(int &x, int &y) {
    x = g_last_px;
    y = g_last_py;
}

void set_buttons_for_test(uint32_t buttons) { g_buttons = buttons; }

void reset() {
    g_min_x = 0, g_max_x = 639, g_min_y = 0, g_max_y = 199;
    g_buttons = 0;
    g_visible = -1;
    for (int b = 0; b < 3; ++b) g_press_count[b] = g_release_count[b] = 0;
    g_mickey_x = g_mickey_y = 0;
    remap();
}

}  // namespace bs::input::mouse
