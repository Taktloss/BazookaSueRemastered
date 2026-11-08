#include "launcher/launcher.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "launcher/setup.h"
#include "platform/log.h"

namespace bs::launcher {
namespace fs = std::filesystem;
namespace {

std::string u8(const fs::path &p) { return log::u8(p); }
fs::path from_u8(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }

// --- Einstellungen (launcher.cfg im Benutzerordner, Zeilen „schlüssel=wert“, UTF-8) ---

struct Settings {
    fs::path source, cd;
    bool intro = true, fullscreen = false;
};

fs::path settings_file() {
    char *pref = SDL_GetPrefPath("BazookaSueRemastered", "BazookaSue");
    fs::path p = pref ? from_u8(pref) : fs::path(".");
    SDL_free(pref);
    return p / "launcher.cfg";
}

Settings load() {
    Settings s;
    std::ifstream f(settings_file(), std::ios::binary);
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "quelle") s.source = from_u8(v);
        else if (k == "cd") s.cd = from_u8(v);
        else if (k == "intro") s.intro = v == "1";
        else if (k == "vollbild") s.fullscreen = v == "1";
    }
    return s;
}

void save(const Settings &s) {
    std::ofstream f(settings_file(), std::ios::binary | std::ios::trunc);
    f << "quelle=" << u8(s.source) << "\ncd=" << u8(s.cd) << "\nintro=" << (s.intro ? 1 : 0)
      << "\nvollbild=" << (s.fullscreen ? 1 : 0) << "\n";
}

// --- Dateiauswahl (SDL-Dialoge laufen asynchron, Ergebnis kommt evtl. aus einem anderen Thread) ---

enum class Target { Source, Cd };
struct Pick {
    std::mutex m;
    bool ready = false;
    Target target{};
    std::string path;
};
Pick g_pick;
Target g_pending_target{};

void SDLCALL on_pick(void *, const char *const *list, int) {
    if (list == nullptr || list[0] == nullptr) return;  // Fehler oder abgebrochen
    std::lock_guard lock(g_pick.m);
    g_pick.ready = true;
    g_pick.target = g_pending_target;
    g_pick.path = list[0];
}

const SDL_DialogFileFilter kImageFilter[] = {
    {"CD-Abbild (*.img, *.bin, *.iso)", "img;bin;iso;IMG;BIN;ISO"},
    {"Alle Dateien", "*"},
};

void pick_image(SDL_Window *w, Target t, const fs::path &start) {
    g_pending_target = t;
    const std::string loc = start.empty() ? std::string() : u8(start.parent_path());
    SDL_ShowOpenFileDialog(on_pick, nullptr, w, kImageFilter, 2, loc.empty() ? nullptr : loc.c_str(), false);
}

void pick_folder(SDL_Window *w, Target t, const fs::path &start) {
    g_pending_target = t;
    const std::string loc = u8(start);
    SDL_ShowOpenFolderDialog(on_pick, nullptr, w, loc.empty() ? nullptr : loc.c_str(), false);
}

// --- Darstellung ---

const ImVec4 kOk{0.45f, 0.85f, 0.45f, 1}, kBad{1.0f, 0.45f, 0.45f, 1}, kDim{0.65f, 0.65f, 0.7f, 1};
const ImVec4 kAccent{0.85f, 0.20f, 0.45f, 1};

void style() {
    ImGui::StyleColorsDark();
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = 0;
    s.FrameRounding = 6;
    s.GrabRounding = 6;
    s.FramePadding = {10, 6};
    s.ItemSpacing = {10, 10};
    s.Colors[ImGuiCol_WindowBg] = {0.09f, 0.07f, 0.12f, 1};
    s.Colors[ImGuiCol_Button] = {0.55f, 0.13f, 0.32f, 1};
    s.Colors[ImGuiCol_ButtonHovered] = kAccent;
    s.Colors[ImGuiCol_ButtonActive] = {0.95f, 0.30f, 0.55f, 1};
    s.Colors[ImGuiCol_CheckMark] = {1.0f, 0.55f, 0.75f, 1};
    s.Colors[ImGuiCol_FrameBg] = {0.18f, 0.14f, 0.22f, 1};
    s.Colors[ImGuiCol_FrameBgHovered] = {0.26f, 0.19f, 0.31f, 1};
    s.Colors[ImGuiCol_PlotHistogram] = kAccent;
    s.Colors[ImGuiCol_Separator] = {0.35f, 0.25f, 0.40f, 1};
}

void heading(const char *text) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1.0f, 0.65f, 0.80f, 1});
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::Separator();
}

void path_line(const fs::path &p, const char *empty) {
    if (p.empty()) ImGui::TextColored(kDim, "%s", empty);
    else ImGui::TextWrapped("%s", u8(p).c_str());
}

// Zum Testen: mit BS_SHOTS=<Verzeichnis> ein Bild des Menüs als launcher.bmp speichern.
void shot(SDL_Renderer *ren) {
    const char *dir = std::getenv("BS_SHOTS");
    if (!dir) return;
    if (SDL_Surface *s = SDL_RenderReadPixels(ren, nullptr)) {
        SDL_SaveBMP(s, (std::string(dir) + "/launcher.bmp").c_str());
        SDL_DestroySurface(s);
    }
}

}  // namespace

std::optional<Choice> run() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) log::fatal("SDL_Init: %s", SDL_GetError());
    SDL_Window *win = nullptr;
    SDL_Renderer *ren = nullptr;
    if (!SDL_CreateWindowAndRenderer("Bazooka Sue Remastered", 820, 680, SDL_WINDOW_RESIZABLE |
                                     SDL_WINDOW_HIGH_PIXEL_DENSITY, &win, &ren))
        log::fatal("Fenster: %s", SDL_GetError());
    SDL_SetRenderVSync(ren, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;  // keine imgui.ini anlegen
    io.Fonts->AddFontDefaultVector();
    style();
    ImGui::GetStyle().FontSizeBase = 19.0f;
    ImGui::GetStyle().FontScaleDpi = SDL_GetWindowDisplayScale(win);
    ImGui_ImplSDL3_InitForSDLRenderer(win, ren);
    ImGui_ImplSDLRenderer3_Init(ren);

    Settings st = load();
    setup::Check src = setup::check_source(st.source);
    setup::Progress prog;
    std::thread worker;
    bool installing = false, quit = false, play = false;
    unsigned frame = 0;
    std::string install_error;

    while (!quit && !play) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
        }
        {
            std::lock_guard lock(g_pick.m);
            if (g_pick.ready) {
                g_pick.ready = false;
                if (g_pick.target == Target::Source) {
                    st.source = from_u8(g_pick.path);
                    src = setup::check_source(st.source);
                    install_error.clear();
                } else {
                    st.cd = from_u8(g_pick.path);
                }
                save(st);
            }
        }
        if (installing && prog.finished) {
            worker.join();
            installing = false;
            if (prog.failed) install_error = "Einrichten fehlgeschlagen: " + prog.error;
            else play = true;
        }
        if (SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(20);
            continue;
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        const ImGuiViewport *vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("Start", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.8f);
        ImGui::TextColored(kAccent, "Bazooka Sue");
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextColored(kDim, "Remastered - native Portierung");
        ImGui::TextColored(kDim, "Benötigt die Original-CD (als Abbild oder kopierten Ordner).");

        ImGui::BeginDisabled(installing);
        heading("Spieldaten");
        path_line(st.source, "Noch nichts gewählt.");
        if (ImGui::Button("CD-Abbild wählen...")) pick_image(win, Target::Source, st.source);
        ImGui::SameLine();
        if (ImGui::Button("Ordner wählen...")) pick_folder(win, Target::Source, st.source);
        ImGui::TextColored(src.ok ? kOk : (st.source.empty() ? kDim : kBad), "%s", src.message.c_str());

        heading("CD-Musik");
        const bool from_image = src.ok && src.kind == setup::Kind::Image && src.has_cd_audio;
        if (from_image) {
            ImGui::TextColored(kOk, "Kommt aus dem CD-Abbild.");
        } else {
            path_line(st.cd, "Keine - die CD-Musik bleibt stumm (Effekte und MIDI-Musik laufen).");
            if (ImGui::Button("Rohabbild wählen...")) pick_image(win, Target::Cd, st.cd);
            ImGui::SameLine();
            if (ImGui::Button("Ordner mit trackNN.wav...")) pick_folder(win, Target::Cd, st.cd);
            if (!st.cd.empty()) {
                ImGui::SameLine();
                if (ImGui::Button("Entfernen")) st.cd.clear(), save(st);
            }
        }

        heading("Optionen");
        if (ImGui::Checkbox("Intro abspielen", &st.intro)) save(st);
        if (ImGui::Checkbox("Im Vollbild starten (umschalten im Spiel: Alt+Enter)", &st.fullscreen)) save(st);
        ImGui::TextDisabled("Im Spiel: F12 zeigt Hotspots (alles / nur Objekte / nur Bereiche / aus).");
        ImGui::EndDisabled();

        heading("Spielstände");
        {
            char *pref = SDL_GetPrefPath("BazookaSueRemastered", "BazookaSue");
            ImGui::TextColored(kDim, "%s", pref ? pref : "?");
            ImGui::SameLine();
            if (pref && ImGui::SmallButton("Öffnen")) SDL_OpenURL((std::string("file://") + pref).c_str());
            SDL_free(pref);
        }

        // Fußzeile: Fortschritt beim Einrichten, Spielen/Beenden
        const float h = ImGui::GetFrameHeightWithSpacing() * (installing || !install_error.empty() ? 3.2f : 1.6f);
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - h - ImGui::GetStyle().WindowPadding.y);
        if (installing) {
            const double total = double(prog.total ? prog.total.load() : 1);
            const float f = float(double(prog.done) / total);
            char label[64];
            std::snprintf(label, sizeof label, "%.0f / %.0f MB", double(prog.done) / 1e6, total / 1e6);
            ImGui::TextUnformatted("Spieldaten werden aus dem Abbild eingerichtet (einmalig)...");
            ImGui::ProgressBar(f, ImVec2(-1, 0), label);
        } else if (!install_error.empty()) {
            ImGui::TextColored(kBad, "%s", install_error.c_str());
        }
        if (installing) {
            if (ImGui::Button("Abbrechen", ImVec2(160, 0))) prog.cancel = true;
        } else {
            ImGui::BeginDisabled(!src.ok);
            if (ImGui::Button("Spielen", ImVec2(160, 0))) {
                if (src.kind == setup::Kind::Image && !setup::installed(st.source)) {
                    prog.done = prog.total = 0;
                    prog.cancel = prog.finished = prog.failed = false;
                    install_error.clear();
                    installing = true;
                    worker = std::thread([&prog, path = st.source] { setup::install(path, prog); });
                } else {
                    play = true;
                }
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Beenden", ImVec2(160, 0))) quit = true;
        }
        ImGui::End();

        ImGui::Render();
        SDL_SetRenderScale(ren, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColor(ren, 23, 18, 31, 255);
        SDL_RenderClear(ren);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), ren);
        if (++frame == 10) shot(ren);
        SDL_RenderPresent(ren);
    }
    if (installing) {  // Fenster während des Einrichtens geschlossen
        prog.cancel = true;
        worker.join();
    }

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    if (!play) return std::nullopt;

    save(st);
    Choice c;
    c.game_dir = setup::game_dir_for(st.source);
    c.cd_source = src.kind == setup::Kind::Image && src.has_cd_audio ? st.source : st.cd;
    c.intro = st.intro;
    c.fullscreen = st.fullscreen;
    return c;
}

}  // namespace bs::launcher
