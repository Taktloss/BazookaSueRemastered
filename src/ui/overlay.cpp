#include "ui/overlay.h"

#include <SDL3/SDL.h>

#include "gfx/display.h"
#include "gfx/hotspots.h"
#include "gfx/settings.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "platform/log.h"
#include "ui/style.h"

namespace bs::ui::overlay {
namespace {

SDL_Window *g_win = nullptr;
SDL_Renderer *g_ren = nullptr;
bool g_open = false;

}  // namespace

void init(SDL_Window *win, SDL_Renderer *ren) {
    g_win = win;
    g_ren = ren;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.MouseDrawCursor = true;  // der System-Zeiger ist im Spiel ausgeblendet
    apply_style();
    setup_fonts(win, 19.0f);
    ImGui_ImplSDL3_InitForSDLRenderer(win, ren);
    ImGui_ImplSDLRenderer3_Init(ren);
}

void shutdown() {
    if (!g_win) return;
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    g_win = nullptr;
}

bool open() { return g_open; }

void toggle() {
    g_open = !g_open;
    log::info("Einstellungen %s", g_open ? "geöffnet" : "geschlossen");
}

bool event(const SDL_Event &e) {
    if (!g_win || !g_open) return false;
    ImGui_ImplSDL3_ProcessEvent(&e);
    switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
            if (e.key.scancode == SDL_SCANCODE_ESCAPE) g_open = false;
            [[fallthrough]];
        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_TEXT_INPUT:
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_WHEEL: return true;
        default: return false;
    }
}

bool draw() {
    if (!g_win || !g_open) return false;
    bool changed = false;
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y},
                                                   IM_COL32(0, 0, 0, 110));
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowBgAlpha(0.94f);
    ImGui::Begin("Einstellungen", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings);

    static gfx::settings::Video v = gfx::settings::load();
    heading("Bild");
    int f = int(v.filter);
    ImGui::SetNextItemWidth(280);
    if (ImGui::Combo("Filter", &f, "Pixelig\0Scharf-Weich\0xBRZ (Kanten gerundet)\0"))
        v.filter = gfx::settings::Filter(f), changed = true;
    changed |= ImGui::Checkbox("Ganzzahlig skalieren", &v.integer);
    changed |= ImGui::Checkbox("Röhreneffekt (Scanlines)", &v.crt);
    bool full = SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN;
    if (ImGui::Checkbox("Vollbild (Alt+Enter)", &full)) SDL_SetWindowFullscreen(g_win, full);

    heading("Hilfen");
    int hs = int(gfx::hotspots::mode());
    ImGui::SetNextItemWidth(280);
    if (ImGui::Combo("Hotspots (F12)", &hs, "Aus\0Objekte und Bereiche\0Nur Objekte\0Nur Bereiche\0"))
        gfx::hotspots::set_mode(gfx::hotspots::Mode(hs));

    ImGui::Spacing();
    if (ImGui::Button("Zurück zum Spiel (F11 / Esc)")) g_open = false;
    ImGui::End();

    ImGui::Render();
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_ren);
    if (changed) {
        gfx::settings::save(v);
        gfx::display::set_video(v);
    }
    return changed;
}

}  // namespace bs::ui::overlay
