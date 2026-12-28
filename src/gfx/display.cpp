#include "gfx/display.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "gfx/hotspots.h"
#include "gfx/settings.h"
#include "gfx/vesa.h"
#include "gfx/vga.h"
#include "input/keyboard.h"
#include "input/mouse.h"
#include "input/script.h"
#include "platform/app_icon.h"
#include "platform/log.h"
#include "runtime/game_state.h"
#include "runtime/quicksave.h"
#include "ui/overlay.h"
#include "xbrz.h"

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

// Bildausgabe (docs/gfx.md §5): Filter, ganzzahlige Skalierung, Röhreneffekt
settings::Video g_video;
SDL_Texture *g_prescale = nullptr;  // Scharf-Weich: ganzzahlig vergrößertes Zwischenbild
int g_prescale_k = 0;
SDL_Texture *g_scan = nullptr;
// xBRZ: auf der CPU vergrößertes Bild, nur neu gerechnet, wenn sich das Spielbild ändert
SDL_Texture *g_xbrz_tex = nullptr;
int g_xbrz_k = 0;
std::vector<uint32_t> g_xbrz_src, g_xbrz_out;
bool g_xbrz_dirty = true;      // Scanline-Maske (1 Pixel breit, 4 Zeilen je Bildzeile)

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

// Mit BS_SHOTS_FENSTER=1 speichert „shot“ zusätzlich das fertige Fensterbild (<name>_fenster.bmp).
bool g_window_shots = false, g_shot_pending = false;
std::string g_shot_name;

void window_shot() {
    g_shot_pending = false;
    if (SDL_Surface *s = SDL_RenderReadPixels(g_renderer, nullptr)) {
        SDL_SaveBMP(s, (std::string(g_shot_dir) + "/" + g_shot_name + "_fenster.bmp").c_str());
        SDL_DestroySurface(s);
    }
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

void apply_presentation() {
    if (g_tex_w == 0) return;
    SDL_SetRenderLogicalPresentation(g_renderer, g_tex_w, g_tex_h,
                                     g_video.integer ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
                                                     : SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

// Scharf-Weich: erst mit Nearest auf das größte ganzzahlige Vielfache unterhalb der Fenstergröße, dann
// linear auf die Endgröße. Pixel bleiben scharf, ohne ungleich breite Pixel bei krummen Faktoren.
SDL_Texture *sharp(float scale) {
    const int k = std::max(1, int(scale));
    if (float(k) == scale || scale < 1.0f) {
        SDL_SetTextureScaleMode(g_texture, float(k) == scale ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
        return g_texture;
    }
    if (k != g_prescale_k || !g_prescale) {
        if (g_prescale) SDL_DestroyTexture(g_prescale);
        g_prescale = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET,
                                       g_tex_w * k, g_tex_h * k);
        SDL_SetTextureScaleMode(g_prescale, SDL_SCALEMODE_LINEAR);
        g_prescale_k = k;
    }
    SDL_SetTextureScaleMode(g_texture, SDL_SCALEMODE_NEAREST);
    SDL_SetRenderTarget(g_renderer, g_prescale);
    SDL_RenderTexture(g_renderer, g_texture, nullptr, nullptr);
    SDL_SetRenderTarget(g_renderer, nullptr);
    return g_prescale;
}

// xBRZ (external/xbrz): Faktor passend zur Fenstergröße (2–4), danach linear auf die Endgröße.
// Gerechnet in Streifen auf mehreren Kernen.
SDL_Texture *xbrz_scaled(float scale) {
    const int k = std::clamp(int(std::ceil(scale)), 2, 4);
    const size_t n = size_t(g_tex_w) * g_tex_h;
    if (k != g_xbrz_k || !g_xbrz_tex) {
        if (g_xbrz_tex) SDL_DestroyTexture(g_xbrz_tex);
        g_xbrz_tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                                       g_tex_w * k, g_tex_h * k);
        SDL_SetTextureScaleMode(g_xbrz_tex, SDL_SCALEMODE_LINEAR);
        g_xbrz_k = k;
        g_xbrz_out.assign(n * k * k, 0);
        g_xbrz_dirty = true;
    }
    if (!g_xbrz_dirty && g_xbrz_src.size() == n && std::memcmp(g_xbrz_src.data(), g_pixels.data(), n * 4) == 0)
        return g_xbrz_tex;
    g_xbrz_src = g_pixels;
    g_xbrz_dirty = false;
    const uint64_t t0 = SDL_GetTicksNS();
    const int threads = std::clamp(int(std::thread::hardware_concurrency()), 1, 8);
    const int rows = (g_tex_h + threads - 1) / threads;
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t) {
        const int y0 = t * rows, y1 = std::min(g_tex_h, y0 + rows);
        if (y0 >= y1) break;
        pool.emplace_back([=] {
            xbrz::scale(size_t(k), g_xbrz_src.data(), g_xbrz_out.data(), g_tex_w, g_tex_h,
                        xbrz::ColorFormat::rgb, xbrz::ScalerCfg(), y0, y1);
        });
    }
    for (auto &th : pool) th.join();
    static uint64_t sum = 0;
    static unsigned calls = 0;
    sum += SDL_GetTicksNS() - t0;
    if (++calls == 100)
        log::info("xBRZ %d×: %.1f ms je Bild (%d Kerne)", k, double(sum) / calls / 1e6, threads);
    SDL_UpdateTexture(g_xbrz_tex, nullptr, g_xbrz_out.data(), g_tex_w * k * 4);
    return g_xbrz_tex;
}

// Röhreneffekt: Maske mit Helligkeitsverlauf je Bildzeile, multiplikativ über das Bild gelegt.
void scanlines(float scale) {
    if (scale < 1.5f) return;  // zu klein, ergäbe nur Moiré
    if (!g_scan) {
        g_scan = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STATIC, 1, 480 * 4);
        std::vector<uint32_t> m(480 * 4);
        static const uint8_t ramp[4] = {255, 255, 225, 150};
        for (size_t i = 0; i < m.size(); ++i) m[i] = ramp[i % 4] * 0x010101u;
        SDL_UpdateTexture(g_scan, nullptr, m.data(), 4);
        SDL_SetTextureBlendMode(g_scan, SDL_BLENDMODE_MOD);
        SDL_SetTextureScaleMode(g_scan, SDL_SCALEMODE_LINEAR);
    }
    const SDL_FRect src{0, 0, 1, float(g_tex_h * 4)};
    SDL_RenderTexture(g_renderer, g_scan, &src, nullptr);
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
    app_icon::set(g_window);
    if (fullscreen) SDL_SetWindowFullscreen(g_window, true);
    SDL_SetRenderVSync(g_renderer, 0);
    g_video = settings::load();
    ui::overlay::init(g_window, g_renderer);
    g_shot_dir = std::getenv("BS_SHOTS");
    g_window_shots = g_shot_dir && std::getenv("BS_SHOTS_FENSTER");
    // BS_SHOT_EVERY=0: nur Bilder aus dem Eingabe-Script („shot“)
    if (const char *n = std::getenv("BS_SHOT_EVERY")) g_shot_every = unsigned(std::max(0, std::atoi(n)));
    // Die Engine zeichnet ihren eigenen Mauszeiger [B] (Bildschirmfotos, docs/input.md).
    SDL_HideCursor();
    input::script::init();
    log::info("Grafik: SDL-Videotreiber %s", SDL_GetCurrentVideoDriver());
}

void set_video(const settings::Video &v) {
    g_video = v;
    apply_presentation();
}

void shutdown() {
    ui::overlay::shutdown();
    if (g_prescale) SDL_DestroyTexture(g_prescale);
    if (g_xbrz_tex) SDL_DestroyTexture(g_xbrz_tex);
    if (g_scan) SDL_DestroyTexture(g_scan);
    hotspots::release();
    if (g_texture) SDL_DestroyTexture(g_texture);
    if (g_renderer) SDL_DestroyRenderer(g_renderer);
    if (g_window) SDL_DestroyWindow(g_window);
    SDL_Quit();
}

void palette_changed() { g_pal_dirty = true; }

void save_shot(const char *name) {
    write_bmp(name);
    if (g_window_shots) g_shot_pending = true, g_shot_name = name;
}

void pump() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        // F11: Einstellungen (Port); geht nicht ans Spiel
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F11) {
            if (!e.key.repeat) {
                ui::overlay::toggle();
                g_mouse_buttons = 0;
            }
            continue;
        }
        if (ui::overlay::event(e)) continue;
        // F5/F9: Schnellspeichern/-laden (Port, docs/quicksave.md); die Engine nutzt nur F1–F4
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
            (e.key.scancode == SDL_SCANCODE_F5 || e.key.scancode == SDL_SCANCODE_F9)) {
            if (e.key.scancode == SDL_SCANCODE_F5) quicksave::request_save();
            else quicksave::request_load();
            continue;
        }
        switch (e.type) {
            case SDL_EVENT_QUIT:
                log::info("Fenster geschlossen");
                game::quit_app();
            case SDL_EVENT_KEY_DOWN:
                // Alt+Enter: Vollbild umschalten (Port, nicht im Original)
                if (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)) {
                    if (!e.key.repeat)
                        SDL_SetWindowFullscreen(g_window, !(SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN));
                    break;
                }
                // F12: Hotspot-Anzeige (Port, docs/hotspots.md); geht nicht ans Spiel
                if (e.key.scancode == SDL_SCANCODE_F12) {
                    if (!e.key.repeat) hotspots::key_down(e.key.timestamp / 1'000'000);
                    break;
                }
                input::key_down(e.key.scancode, e.key.mod);
                break;
            case SDL_EVENT_KEY_UP:
                if (e.key.scancode == SDL_SCANCODE_F12) hotspots::key_up(e.key.timestamp / 1'000'000);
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
        g_tex_w = v.width;
        g_tex_h = v.height;
        if (g_prescale) SDL_DestroyTexture(g_prescale), g_prescale = nullptr;
        if (g_xbrz_tex) SDL_DestroyTexture(g_xbrz_tex), g_xbrz_tex = nullptr;
        apply_presentation();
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
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    SDL_FRect out{};
    SDL_GetRenderLogicalPresentationRect(g_renderer, &out);
    const float scale = out.w / float(g_tex_w);
    SDL_Texture *img = g_texture;
    switch (g_video.filter) {
        case settings::Filter::Pixel: SDL_SetTextureScaleMode(g_texture, SDL_SCALEMODE_NEAREST); break;
        case settings::Filter::Sharp: img = sharp(scale); break;
        case settings::Filter::Xbrz: img = xbrz_scaled(scale); break;
    }
    SDL_RenderTexture(g_renderer, img, nullptr, nullptr);
    if (g_video.crt) scanlines(scale);
    {
        int mx = 0, my = 0;
        input::mouse::pixel(mx, my);
        hotspots::draw(g_renderer, v.width, v.height, mx, my);
    }
    SDL_SetRenderLogicalPresentation(g_renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    ui::overlay::draw(out.x, out.y, out.w, out.h);  // Untertitel und Einstellungen
    apply_presentation();
    if (g_window_shots && g_shot_pending) window_shot();
    SDL_RenderPresent(g_renderer);
    ++g_frame;
    if (g_shot_dir && g_shot_every && g_frame % g_shot_every == 0) {
        char name[32];
        std::snprintf(name, sizeof name, "frame_%05u", g_frame);
        write_bmp(name);
    }
}

}  // namespace bs::gfx::display
