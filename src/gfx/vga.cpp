#include "gfx/vga.h"

#include <SDL3/SDL.h>

#include "gfx/display.h"

namespace bs::gfx::vga {
namespace {

Palette g_pal{};
uint8_t g_write_index = 0, g_read_index = 0;
int g_write_comp = 0, g_read_comp = 0;

// Strahlrücklauf: 60 Hz wie 640×480 auf VGA [V] (Modus noch zu bestätigen), Rücklauf = die ersten
// 1,4 ms jeder Periode (≈ 45 von 525 Zeilen).
constexpr uint64_t kFrameNs = 1'000'000'000ull / 60;
constexpr uint64_t kRetraceNs = kFrameNs * 45 / 525;
uint64_t g_last_frame = ~0ull;
uint64_t g_last_poll = 0;

uint8_t status() {
    const uint64_t now = SDL_GetTicksNS();
    g_last_poll = now;
    const uint64_t frame = now / kFrameNs;
    const uint64_t phase = now % kFrameNs;
    if (phase < kRetraceNs) {
        if (frame != g_last_frame) {  // erster Blick in diesen Rücklauf: Bild ausgeben
            g_last_frame = frame;
            display::present();
        }
        return 0x08 | 0x01;
    }
    // Außerhalb des Rücklaufs: nicht leer warten, sondern schlafen, bis er beginnt. Die
    // Warteschleifen der Engine (0x2382F, 0x28FB6 …) fragen sonst tausendfach ab.
    const uint64_t wait = kFrameNs - phase;
    if (wait > 200'000) SDL_DelayPrecise(wait - 100'000);
    return 0x00;
}

}  // namespace

const Palette &palette() { return g_pal; }

bool retrace_polled_recently() { return SDL_GetTicksNS() - g_last_poll < 100'000'000ull; }

bool handles_port(uint16_t port) { return (port >= 0x3C6 && port <= 0x3C9) || port == 0x3DA; }

uint8_t in(uint16_t port) {
    switch (port) {
        case 0x3C6: return 0xFF;  // Pixelmaske
        case 0x3C7: return 0x00;  // DAC-Zustand
        case 0x3C8: return g_write_index;
        case 0x3C9: {
            const uint8_t v = g_pal[g_read_index][g_read_comp];
            if (++g_read_comp == 3) g_read_comp = 0, ++g_read_index;
            return v;
        }
        case 0x3DA: return status();
        default: return 0xFF;
    }
}

DacState dac_state() { return {g_pal, g_write_index, g_read_index, g_write_comp, g_read_comp}; }
void set_dac_state(const DacState &s) {
    g_pal = s.pal, g_write_index = s.write_index, g_read_index = s.read_index;
    g_write_comp = s.write_comp, g_read_comp = s.read_comp;
    display::palette_changed();
}

void out(uint16_t port, uint8_t value) {
    switch (port) {
        case 0x3C7: g_read_index = value, g_read_comp = 0; break;
        case 0x3C8: g_write_index = value, g_write_comp = 0; break;
        case 0x3C9:
            g_pal[g_write_index][g_write_comp] = value & 0x3F;
            if (++g_write_comp == 3) g_write_comp = 0, ++g_write_index;
            display::palette_changed();
            break;
        default: break;
    }
}

}  // namespace bs::gfx::vga
