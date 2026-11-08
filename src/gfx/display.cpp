#include "gfx/display.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "gfx/hotspots.h"
#include "gfx/vesa.h"
#include "gfx/vga.h"
#include "input/keyboard.h"
#include "input/mouse.h"
#include "input/script.h"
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
uint32_t g_mouse_buttons = 0;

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

void write_bmp(const char *name) {
    if (!g_shot_dir || g_tex_w == 0) return;
    SDL_Surface *s = SDL_CreateSurfaceFrom(g_tex_w, g_tex_h, SDL_PIXELFORMAT_XRGB8888, g_pixels.data(),
                                           g_tex_w * 4);
    if (!s) return;
    const std::string path = std::string(g_shot_dir) + "/" + name + ".bmp";
    if (!SDL_SaveBMP(s, path.c_str())) log::warn("Bildschirmfoto %s: %s", path.c_str(), SDL_GetError());
    SDL_DestroySurface(s);
}

// Fensterkoordinaten -> Pixel des Spielbildes (logische Darstellung)
void mouse_event(float wx, float wy) {
    float lx = 0, ly = 0;
    SDL_RenderCoordinatesFromWindow(g_renderer, wx, wy, &lx, &ly);
    input::mouse::update(int(lx), int(ly), g_mouse_buttons);
}

uint32_t button_bit(uint8_t b) {
    return b == SDL_BUTTON_LEFT ? 1u : b == SDL_BUTTON_RIGHT ? 2u : b == SDL_BUTTON_MIDDLE ? 4u : 0u;
}

}  // namespace

void init(bool fullscreen) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) log::fatal("SDL_Init: %s", SDL_GetError());
    if (!SDL_CreateWindowAndRenderer("Bazooka Sue", 640 * 2, 480 * 2, SDL_WINDOW_RESIZABLE,
                                     &g_window, &g_renderer))
        log::fatal("Fenster: %s", SDL_GetError());
    if (fullscreen) SDL_SetWindowFullscreen(g_window, true);
    SDL_SetRenderVSync(g_renderer, 0);
    g_shot_dir = std::getenv("BS_SHOTS");
    // BS_SHOT_EVERY=0: nur Bilder aus dem Eingabe-Script („shot“)
    if (const char *n = std::getenv("BS_SHOT_EVERY")) g_shot_every = unsigned(std::max(0, std::atoi(n)));
    // Die Engine zeichnet ihren eigenen Mauszeiger [B] (Bildschirmfotos, docs/input.md).
    SDL_HideCursor();
    input::script::init();
    log::info("Grafik: SDL-Videotreiber %s", SDL_GetCurrentVideoDriver());
}

void shutdown() {
    if (g_texture) SDL_DestroyTexture(g_texture);
    if (g_renderer) SDL_DestroyRenderer(g_renderer);
    if (g_window) SDL_DestroyWindow(g_window);
    SDL_Quit();
}

void palette_changed() { g_pal_dirty = true; }

void save_shot(const char *name) { write_bmp(name); }

void pump() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
            case SDL_EVENT_QUIT:
                log::info("Fenster geschlossen");
                game::exit_game(0);
            case SDL_EVENT_KEY_DOWN:
                // Alt+Enter: Vollbild umschalten (Port, nicht im Original)
                if (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)) {
                    if (!e.key.repeat)
                        SDL_SetWindowFullscreen(g_window, !(SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN));
                    break;
                }
                // F12: Hotspot-Anzeige (Port, docs/hotspots.md); geht nicht ans Spiel
                if (e.key.scancode == SDL_SCANCODE_F12) {
                    if (!e.key.repeat) hotspots::toggle();
                    break;
                }
                input::key_down(e.key.scancode, e.key.mod);
                break;
            case SDL_EVENT_MOUSE_MOTION: mouse_event(e.motion.x, e.motion.y); break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (e.button.down) g_mouse_buttons |= button_bit(e.button.button);
                else g_mouse_buttons &= ~button_bit(e.button.button);
                mouse_event(e.button.x, e.button.y);
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: g_mouse_buttons = 0; break;
            default: break;
        }
    }
    input::script::poll();
}

void present_if_due() {
    if (vga::retrace_polled_recently()) return;  // die Engine synchronisiert selbst
    if (SDL_GetTicksNS() - g_last_present >= 1'000'000'000ull / 60) present();
}

void present() {
    g_last_present = SDL_GetTicksNS();
    pump();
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
    hotspots::draw(g_pixels.data(), v.width, v.height);
    SDL_UpdateTexture(g_texture, nullptr, g_pixels.data(), v.width * 4);
    SDL_RenderClear(g_renderer);
    SDL_RenderTexture(g_renderer, g_texture, nullptr, nullptr);
    SDL_RenderPresent(g_renderer);
    ++g_frame;
    if (g_shot_dir && g_shot_every && g_frame % g_shot_every == 0) {
        char name[32];
        std::snprintf(name, sizeof name, "frame_%05u", g_frame);
        write_bmp(name);
    }
}

}  // namespace bs::gfx::display
