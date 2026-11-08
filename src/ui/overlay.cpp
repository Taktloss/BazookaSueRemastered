#include "ui/overlay.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cfloat>
#include <string>
#include <vector>

#include "gfx/display.h"
#include "gfx/hotspots.h"
#include "game/subtitles.h"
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

namespace {

// Untertitel im schwarzen Balken unter dem Spielfeld (Bildzeilen 420–480), weiß mit dunklem Rand.
void draw_subtitles(const std::vector<std::string> &lines, float gx, float gy, float gw, float gh) {
    const float bar_y = gy + gh * 420.0f / 480.0f, bar_h = gh * 60.0f / 480.0f;
    const float size = std::min(gh * 22.0f / 480.0f, bar_h / (float(lines.size()) * 1.12f));
    ImFont *font = ImGui::GetFont();
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    const ImU32 color = subtitles::sue_speaking() ? IM_COL32(255, 160, 205, 255) : IM_COL32(255, 245, 210, 255);
    const float block = size * 1.12f * float(lines.size());
    float y = bar_y + (bar_h - block) * 0.5f;
    for (const auto &l : lines) {
        const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0, l.c_str());
        const float x = gx + (gw - ts.x) * 0.5f;
        const float o = std::max(1.0f, size / 14.0f);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                if (dx || dy) dl->AddText(font, size, {x + dx * o, y + dy * o}, IM_COL32(0, 0, 0, 230), l.c_str());
        dl->AddText(font, size, {x, y}, color, l.c_str());
        y += size * 1.12f;
    }
}

}  // namespace

bool draw(float gx, float gy, float gw, float gh) {
    if (!g_win) return false;
    static gfx::settings::Video v = gfx::settings::load();
    const auto subs = v.subtitles ? subtitles::current() : std::vector<std::string>{};
    if (!g_open && subs.empty()) return false;
    bool changed = false;
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (!subs.empty()) draw_subtitles(subs, gx, gy, gw, gh);
    if (!g_open) {
        ImGui::Render();
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_ren);
        return false;
    }

    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y},
                                                   IM_COL32(0, 0, 0, 110));
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowBgAlpha(0.94f);
    ImGui::Begin("Einstellungen", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings);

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
    changed |= ImGui::Checkbox("Untertitel zur Sprachausgabe", &v.subtitles);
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
