#include "gfx/display.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "gfx/vesa.h"
#include "gfx/vga.h"
#include "input/mouse.h"
#include "platform/log.h"
#include "runtime/game_state.h"

namespace bs::gfx::display {
namespace {

SDL_Window *g_window = nullptr;
SDL_Renderer *g_renderer = nullptr;
SDL_Texture *g_texture = nullptr;
int g_tex_w = 0, g_tex_h = 0;
uint32_t g_argb[256];
bool g_pal_dirty = true;
std::vector<uint32_t> g_pixels;
uint64_t g_last_present = 0;

// Bildschirmfotos zum Testen: BS_SHOTS=<Verzeichnis> speichert jedes BS_SHOT_EVERY-te Bild (Standard
// 60) als BMP.
const char *g_shot_dir = nullptr;
unsigned g_shot_every = 60;
unsigned g_frame = 0;

void update_palette() {
    const auto &p = vga::palette();
    for (int i = 0; i < 256; ++i) {
        // 6 Bit -> 8 Bit wie üblich: Wert·4 plus obere Bits
        auto c = [](uint8_t v) { return uint32_t((v << 2) | (v >> 4)); };
        g_argb[i] = 0xFF000000u | (c(p[i][0]) << 16) | (c(p[i][1]) << 8) | c(p[i][2]);
    }
    g_pal_dirty = false;
}

void save_shot(int w, int h) {
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, g_pixels.data(), w * 4);
    if (!s) return;
    char name[512];
    std::snprintf(name, sizeof name, "%s/frame_%05u.bmp", g_shot_dir, g_frame);
    if (!SDL_SaveBMP(s, name)) log::warn("Bildschirmfoto %s: %s", name, SDL_GetError());
    SDL_DestroySurface(s);
}

void pump_events() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
            case SDL_EVENT_QUIT:
                log::info("Fenster geschlossen");
                game::exit_game(0);
            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                // Fensterkoordinaten -> Pixel des Spielbildes (logische Darstellung)
                float wx = 0, wy = 0, lx = 0, ly = 0;
                const SDL_MouseButtonFlags b = SDL_GetMouseState(&wx, &wy);
                SDL_RenderCoordinatesFromWindow(g_renderer, wx, wy, &lx, &ly);
                uint32_t buttons = 0;
                if (b & SDL_BUTTON_LMASK) buttons |= 1;
                if (b & SDL_BUTTON_RMASK) buttons |= 2;
                if (b & SDL_BUTTON_MMASK) buttons |= 4;
                input::mouse::update(int(lx), int(ly), buttons);
                break;
            }
            default: break;
        }
    }
}

}  // namespace

void init() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) log::fatal("SDL_Init: %s", SDL_GetError());
    if (!SDL_CreateWindowAndRenderer("Bazooka Sue", 640 * 2, 480 * 2, SDL_WINDOW_RESIZABLE,
                                     &g_window, &g_renderer))
        log::fatal("Fenster: %s", SDL_GetError());
    SDL_SetRenderVSync(g_renderer, 0);
    g_shot_dir = std::getenv("BS_SHOTS");
    if (const char *n = std::getenv("BS_SHOT_EVERY")) g_shot_every = std::atoi(n) > 0 ? unsigned(std::atoi(n)) : 60;
    log::info("Grafik: SDL-Videotreiber %s", SDL_GetCurrentVideoDriver());
}

void shutdown() {
    if (g_texture) SDL_DestroyTexture(g_texture);
    if (g_renderer) SDL_DestroyRenderer(g_renderer);
    if (g_window) SDL_DestroyWindow(g_window);
    SDL_Quit();
}

void palette_changed() { g_pal_dirty = true; }

void present_if_due() {
    if (SDL_GetTicksNS() - g_last_present >= 1'000'000'000ull / 60) present();
}

void present() {
    g_last_present = SDL_GetTicksNS();
    pump_events();
    const vesa::View v = vesa::view();
    if (v.width == 0 || g_renderer == nullptr) return;
    if (v.width != g_tex_w || v.height != g_tex_h) {
        if (g_texture) SDL_DestroyTexture(g_texture);
        g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_XRGB8888,
                                      SDL_TEXTUREACCESS_STREAMING, v.width, v.height);
        SDL_SetTextureScaleMode(g_texture, SDL_SCALEMODE_NEAREST);
        SDL_SetRenderLogicalPresentation(g_renderer, v.width, v.height,
                                         SDL_LOGICAL_PRESENTATION_LETTERBOX);
        g_tex_w = v.width;
        g_tex_h = v.height;
        g_pixels.assign(size_t(v.width) * v.height, 0);
        input::mouse::set_screen(v.width, v.height);
    }
    if (g_pal_dirty) update_palette();
    // Sichtbaren Ausschnitt ab dem Anzeigestart umsetzen; der Bildspeicher läuft am Ende um.
    for (int y = 0; y < v.height; ++y) {
        uint32_t off = (v.start + uint32_t(y) * v.pitch) % v.mem_size;
        uint32_t *dst = &g_pixels[size_t(y) * v.width];
        for (int x = 0; x < v.width; ++x) {
            dst[x] = g_argb[v.mem[off]];
            if (++off == v.mem_size) off = 0;
        }
    }
    SDL_UpdateTexture(g_texture, nullptr, g_pixels.data(), v.width * 4);
    SDL_RenderClear(g_renderer);
    SDL_RenderTexture(g_renderer, g_texture, nullptr, nullptr);
    SDL_RenderPresent(g_renderer);
    ++g_frame;
    if (g_shot_dir && g_frame % g_shot_every == 0) save_shot(v.width, v.height);
}

}  // namespace bs::gfx::display
