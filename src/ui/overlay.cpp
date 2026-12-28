#include "ui/overlay.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cfloat>
#include <string>
#include <vector>

#include "gfx/display.h"
#include "audio/music.h"
#include "gfx/hotspots.h"
#include "game/subtitles.h"
#include "gfx/settings.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "platform/log.h"
#include "runtime/quicksave.h"
#include "ui/menu.h"
#include "ui/settings_page.h"
#include "ui/style.h"

namespace bs::ui::overlay {
namespace {

SDL_Window *g_win = nullptr;
SDL_Renderer *g_ren = nullptr;
bool g_open = false;
bool g_exit_page = false;    // „Spiel beenden“
uint64_t g_save_until = 0;   // „Speichern und beenden“ läuft
std::string g_exit_error;

}  // namespace

void init(SDL_Window *win, SDL_Renderer *ren) {
    g_win = win;
    g_ren = ren;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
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
    g_exit_page = false;
    g_exit_error.clear();
    if (g_save_until) quicksave::cancel_save_and_quit(), g_save_until = 0;
    // Solange es zu ist, sieht ImGui keine Ereignisse: beim Schließen gehaltene Tasten vergessen
    if (g_win) ImGui::GetIO().ClearInputKeys(), ImGui::GetIO().ClearInputMouse();
    log::info("Einstellungen %s", g_open ? "geöffnet" : "geschlossen");
}

bool event(const SDL_Event &e) {
    if (!g_win || !g_open) return false;
    ImGui_ImplSDL3_ProcessEvent(&e);
    switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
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

// „Spiel beenden“: Das Spiel läuft unter dem Menü weiter und speichert zwischen zwei Skriptbefehlen.
void exit_page() {
    menu::begin("Beenden", {.over_game = true});
    menu::place(39, 12, 100);
    menu::title("SPIEL BEENDEN");
    menu::space(3);
    menu::card(32);
    const bool can = quicksave::enabled();
    if (g_save_until) {
        if (quicksave::exit_state() == quicksave::Exit::Failed) g_exit_error = "Speichern fehlgeschlagen.";
        else if (SDL_GetTicks() > g_save_until) g_exit_error = "Speichern geht hier gerade nicht.";
        if (!g_exit_error.empty()) quicksave::cancel_save_and_quit(), g_save_until = 0;
    }
    const bool saving = g_save_until != 0;
    if (menu::action("Speichern und beenden", "", "Speichert als „Schnellspeicher“. Weiter geht es später mit F9.",
                     can && !saving)) {
        g_exit_error.clear();
        g_save_until = SDL_GetTicks() + 3000;
        quicksave::request_save_and_quit();
    }
    if (menu::action("Ohne Speichern beenden", "", "Alles seit dem letzten Speichern geht verloren.", !saving)) {
        SDL_Event e{};
        e.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&e);
    }
    if (menu::action("Zurück", "", nullptr, !saving) || (menu::back_pressed() && !saving)) g_exit_page = false;
    menu::space(2);
    if (saving) menu::text("Wird gespeichert …");
    else if (!g_exit_error.empty()) menu::text(g_exit_error, menu::Tone::Bad);
    else if (!can) menu::text("Im Vorspann gibt es nichts zu speichern.");
    menu::place(39, 76, 100);
    menu::help_line();
    menu::end("", "Pfeiltasten: wählen    Enter: nehmen    Esc: zurück");
}

}  // namespace

bool draw(float gx, float gy, float gw, float gh) {
    if (!g_win) return false;
    static gfx::settings::Video v = gfx::settings::load();
    const auto subs = v.subtitles ? subtitles::current() : std::vector<std::string>{};
    if (!g_open && subs.empty()) return false;
    bool changed = false;
    // Eigener Zeiger nur bei offenen Einstellungen, sonst stünde er mit den Untertiteln im Bild
    // (der System-Zeiger ist im Spiel ausgeblendet).
    ImGui::GetIO().MouseDrawCursor = g_open;
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (!subs.empty()) draw_subtitles(subs, gx, gy, gw, gh);
    if (!g_open) {
        ImGui::Render();
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_ren);
        return false;
    }

    if (g_exit_page) {
        exit_page();
        ImGui::Render();
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_ren);
        return false;
    }

    static int tab = 0;
    menu::begin(("Spiel" + std::to_string(tab)).c_str(), {.over_game = true});
    menu::place(39, 12, 100);
    menu::title("EINSTELLUNGEN");
    menu::tabs({"BILD", "TON", "HILFEN", "TASTEN"}, &tab);
    menu::card(tab == 3 ? 52.0f : 40.0f);
    if (tab == 0) {
        changed |= picture_rows(v);
        bool full = SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN;
        if (menu::toggle("Vollbild", &full, "Geht auch jederzeit mit Alt + Enter."))
            SDL_SetWindowFullscreen(g_win, full);
    } else if (tab == 1) {
        if (music_row(v)) {
            changed = true;
            audio::music::set_user_gain(v.music_gain());
        }
        changed |= subtitle_row(v);
    } else if (tab == 2) {
        int hs = int(gfx::hotspots::mode());
        if (menu::choice("Klickbare Stellen zeigen", &hs, {"Aus", "Alles", "Nur Gegenstände", "Nur Bereiche"},
                         "Hebt hervor, worauf das Spiel an dieser Stelle reagiert. Im Spiel: F12 halten oder antippen."))
            gfx::hotspots::set_mode(gfx::hotspots::Mode(hs));
    } else {
        key_rows();
    }
    if (menu::action("Zurück zum Spiel", "", nullptr)) g_open = false;
    if (menu::action("Spiel beenden", "", "Auf Wunsch mit Speichern.")) g_exit_page = true;
    menu::place(39, tab == 3 ? 86.0f : 77.0f, 100);
    menu::help_line();
    if (menu::back_pressed()) g_open = false;
    menu::end("", "Pfeiltasten: wählen und ändern    Q / E: Seite    F11 / Esc: zurück zum Spiel");

    ImGui::Render();
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_ren);
    if (changed) {
        gfx::settings::save(v);
        gfx::display::set_video(v);
    }
    return changed;
}

}  // namespace bs::ui::overlay
