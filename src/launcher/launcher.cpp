#include "launcher/launcher.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string>
#include <atomic>
#include <sstream>
#include <thread>
#include <vector>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "dos/vfs.h"
#include "gfx/flc.h"
#include "gfx/settings.h"
#include "launcher/archive_view.h"
#include "launcher/setup.h"
#include "platform/app_icon.h"
#include "platform/game_code.h"
#include "ui/menu.h"
#include "ui/settings_page.h"
#include "ui/style.h"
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

// --- Hintergrund: Bild aus einem Film auf der CD des Nutzers (nichts davon liegt im Port) ---

SDL_Texture *load_picture(SDL_Renderer *ren, const fs::path &game_dir, ui::menu::Backdrop &back) {
    gfx::Flc film;
    if (!film.open(vfs::child(game_dir, "FLC/MOTNIGH0.FLC")) || !film.next()) return nullptr;
    std::vector<uint32_t> px(size_t(film.width()) * size_t(film.height()));
    film.to_xrgb(px.data());
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STATIC, film.width(), film.height());
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, px.data(), film.width() * 4);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    back.w = float(film.width()), back.h = float(film.height());
    return t;
}

// --- Testen ---
// BS_SHOTS=<Verzeichnis>: Bild des Menüs als launcher.bmp (Bild Nr. BS_SHOT_FRAME, Standard 10).
// BS_MENUE="runter enter bild:daten maus:400,300 klick …": bedient das Menü, ein Befehl je 4 Bilder.

unsigned g_shot_frame = 10;

void shot(SDL_Renderer *ren, const std::string &name) {
    const char *dir = std::getenv("BS_SHOTS");
    if (!dir) return;
    if (SDL_Surface *s = SDL_RenderReadPixels(ren, nullptr)) {
        SDL_SaveBMP(s, (std::string(dir) + "/" + name + ".bmp").c_str());
        SDL_DestroySurface(s);
    }
}

class TestInput {
public:
    TestInput() {
        if (const char *e = std::getenv("BS_MENUE")) m_in.str(e);
        else m_in.setstate(std::ios::eofbit);
    }
    // Vor NewFrame aufrufen; gibt den Namen eines gewünschten Bildes zurück.
    std::string step(unsigned frame) {
        ImGuiIO &io = ImGui::GetIO();
        if (frame % 4 == 2) {
            if (m_key != ImGuiKey_None) io.AddKeyEvent(m_key, false), m_key = ImGuiKey_None;
            if (m_down) io.AddMouseButtonEvent(0, false), m_down = false;
        }
        std::string c;
        if (frame % 4 != 0 || frame < 8 || !(m_in >> c)) return {};
        if (c.rfind("bild:", 0) == 0) return c.substr(5);
        if (c == "klick") io.AddMouseButtonEvent(0, m_down = true);
        else if (float x, y; std::sscanf(c.c_str(), "maus:%f,%f", &x, &y) == 2) io.AddMousePosEvent(x, y);
        else {
            static const std::pair<const char *, ImGuiKey> keys[] = {
                {"hoch", ImGuiKey_UpArrow}, {"runter", ImGuiKey_DownArrow}, {"links", ImGuiKey_LeftArrow},
                {"rechts", ImGuiKey_RightArrow}, {"enter", ImGuiKey_Enter}, {"esc", ImGuiKey_Escape},
                {"q", ImGuiKey_Q}, {"e", ImGuiKey_E}};
            for (const auto &[n, k] : keys)
                if (c == n) io.AddKeyEvent(m_key = k, true);
            if (m_key == ImGuiKey_None) log::warn("BS_MENUE: unbekannt: %s", c.c_str());
        }
        return {};
    }

private:
    std::istringstream m_in;
    ImGuiKey m_key = ImGuiKey_None;
    bool m_down = false;
};

enum class Page { Start, Data, Settings, Work };

std::string file_name(const fs::path &p) { return u8(p.has_filename() ? p.filename() : p); }

}  // namespace

std::optional<Choice> run() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) log::fatal("SDL_Init: %s", SDL_GetError());
    SDL_Window *win = nullptr;
    SDL_Renderer *ren = nullptr;
    int ww = 1280, wh = 720;
    if (const char *e = std::getenv("BS_FENSTER")) std::sscanf(e, "%dx%d", &ww, &wh);  // zum Testen
    // Immer im Fenster; Vollbild gibt es auf Wunsch erst mit „Spielen“
    if (!SDL_CreateWindowAndRenderer("Bazooka Sue Remastered", ww, wh, SDL_WINDOW_RESIZABLE |
                                     SDL_WINDOW_HIGH_PIXEL_DENSITY, &win, &ren))
        log::fatal("Fenster: %s", SDL_GetError());
    SDL_SetWindowMinimumSize(win, 640, 360);
    app_icon::set(win);
    SDL_SetRenderVSync(ren, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;  // keine imgui.ini anlegen
    ui::apply_style();
    ui::setup_fonts(win, 19.0f);
    ImGui_ImplSDL3_InitForSDLRenderer(win, ren);
    ImGui_ImplSDLRenderer3_Init(ren);

    Settings st = load();
    gfx::settings::Video video = gfx::settings::load();
    setup::Check src;
    bool data_ready = false;  // Ordner oder schon ausgelesenes Abbild
    ui::menu::Backdrop back;
    const auto refresh = [&] {
        src = setup::check_source(st.source);
        data_ready = src.ok && (src.kind == setup::Kind::Folder || setup::installed(st.source));
        if (data_ready && !back.picture) back.picture = load_picture(ren, setup::game_dir_for(st.source), back);
    };
    refresh();

    setup::Progress prog;
    game_code::Progress gprog;    // Spielcode aus DEMO.EXE übersetzen (nach dem Einrichten der Daten)
    std::atomic<bool> work_done{false};
    bool need_data = false;
    std::thread worker;
    Page page = Page::Start;
    int tab = 0;
    bool installing = false, quit = false, play = false, show_archive = false;
    // Testen: BS_ARCHIV=<Name> öffnet das Archiv und spielt den Eintrag ab (docs/archive.md)
    const char *archiv_test = std::getenv("BS_ARCHIV");
    if (const char *n = std::getenv("BS_SHOT_FRAME")) g_shot_frame = unsigned(std::atoi(n));
    if (archiv_test) show_archive = true;
    TestInput test;
    unsigned frame = 0;
    std::string install_error;

    const auto take_source = [&](const fs::path &p) {
        st.source = p;
        install_error.clear();
        refresh();
        save(st);
    };
    const auto start = [&] {
        need_data = src.kind == setup::Kind::Image && !setup::installed(st.source);
        if (!need_data && game_code::ready()) {
            play = true;
            return;
        }
        prog.done = prog.total = 0;
        prog.cancel = prog.finished = prog.failed = false;
        gprog.step = 0;
        gprog.finished = gprog.failed = false;
        work_done = false;
        install_error.clear();
        installing = true;
        page = Page::Work;
        worker = std::thread([&prog, &gprog, &work_done, need = need_data, path = st.source] {
            if (need) setup::install(path, prog);
            if (!prog.failed && !game_code::ready()) game_code::build(setup::game_dir_for(path), gprog);
            work_done = true;
        });
    };

    while (!quit && !play) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
            // Abbild oder Ordner aufs Fenster ziehen
            if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data && !installing && !show_archive) {
                take_source(from_u8(ev.drop.data));
                page = Page::Data;
            }
        }
        {
            std::lock_guard lock(g_pick.m);
            if (g_pick.ready) {
                g_pick.ready = false;
                if (g_pick.target == Target::Source) take_source(from_u8(g_pick.path));
                else st.cd = from_u8(g_pick.path), save(st);
            }
        }
        if (installing && work_done) {
            worker.join();
            installing = false;
            refresh();
            if (prog.failed) install_error = prog.cancel ? "Einrichten abgebrochen." : "Einrichten fehlgeschlagen: " + prog.error;
            else if (gprog.failed) install_error = "Spielcode ließ sich nicht erzeugen: " + gprog.error;
            else play = true;
            if (!play) page = Page::Data;
        }
        if (SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(20);
            continue;
        }

        const std::string want_shot = test.step(frame);
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        namespace menu = ui::menu;
        if (show_archive) {
            show_archive = archive::draw_view(ren, setup::game_dir_for(st.source), archiv_test);
            archiv_test = nullptr;
        } else if (page == Page::Start) {
            menu::begin("Start", back);
            menu::logo(9, 11, 20);
            menu::place(9, 43, 80);
            if (src.ok) {
                if (menu::entry("SPIELEN")) start();
            } else if (menu::entry("SPIELDATEN WÄHLEN")) {
                page = Page::Data;
            }
            if (menu::entry("EINSTELLUNGEN")) page = Page::Settings, tab = 0;
            if (src.ok && menu::entry("SPIELDATEN")) page = Page::Data;
            if (data_ready && menu::entry("ARCHIV")) show_archive = true;
            if (menu::entry("BEENDEN") || menu::back_pressed()) quit = true;
            menu::end(!src.ok ? "Du brauchst deine Original-CD, als Abbild oder als Ordner."
                      : data_ready ? "Spieldaten bereit"
                                   : "Beim ersten Start wird das Spiel einmalig eingerichtet.",
                      "Pfeiltasten: wählen    Enter: nehmen    Esc: beenden");
        } else if (page == Page::Data) {
            menu::begin("Daten", back);
            menu::place(20, 9, 137);
            menu::title("SPIELDATEN");
            menu::space(2);
            menu::card(56);
            const bool image = src.kind == setup::Kind::Image, folder = src.kind == setup::Kind::Folder;
            if (menu::action("CD-Abbild wählen", image ? file_name(st.source) : "",
                             "Eine Datei mit der Endung .img, .bin oder .iso. Du kannst sie auch aufs Fenster ziehen."))
                pick_image(win, Target::Source, st.source);
            if (menu::action("Ordner der CD wählen", folder ? u8(st.source) : "",
                             "Die eingelegte CD oder ein Ordner, in den du ihren ganzen Inhalt kopiert hast."))
                pick_folder(win, Target::Source, st.source);
            menu::text(install_error.empty() ? src.message : install_error,
                       !install_error.empty()      ? menu::Tone::Bad
                       : src.ok                    ? menu::Tone::Good
                       : st.source.empty()         ? menu::Tone::Dim
                                                   : menu::Tone::Bad);
            menu::space(2);
            if (src.ok && image && src.has_cd_audio) {
                menu::action("CD-Musik", "kommt aus dem CD-Abbild", nullptr, false);
            } else {
                if (menu::action("CD-Musik aus Rohabbild", fs::is_directory(st.cd) ? "" : file_name(st.cd),
                                 "Ohne CD-Musik ist nur das Intro still, Musik und Geräusche im Spiel laufen trotzdem."))
                    pick_image(win, Target::Cd, st.cd);
                if (menu::action("CD-Musik aus Ordner", fs::is_directory(st.cd) ? u8(st.cd) : "",
                                 "Ein Ordner mit Dateien namens track02.wav."))
                    pick_folder(win, Target::Cd, st.cd);
                if (!st.cd.empty() && menu::action("CD-Musik entfernen", "", nullptr)) st.cd.clear(), save(st);
            }
            menu::space(2);
            if (menu::action("Spielstände öffnen", "", "Öffnet den Ordner mit deinen Spielständen und Einstellungen.")) {
                char *pref = SDL_GetPrefPath("BazookaSueRemastered", "BazookaSue");
                if (pref) SDL_OpenURL((std::string("file://") + pref).c_str());
                SDL_free(pref);
            }
            if (src.ok && menu::action("Spielen", "", data_ready ? nullptr : "Richtet das Spiel einmalig ein (rund 470 MB) und startet es."))
                start();
            menu::place(20, 83.5f, 137);
            menu::help_line();
            if (menu::back_pressed()) page = Page::Start;
            menu::end("", "Pfeiltasten: wählen    Enter: nehmen    Esc: zurück");
        } else if (page == Page::Settings) {
            menu::begin(("Einstellungen" + std::to_string(tab)).c_str(), back);
            menu::place(20, 9, 110);
            menu::title("EINSTELLUNGEN");
            menu::tabs({"BILD", "SPIEL", "TASTEN"}, &tab);
            menu::card(40);
            if (tab == 0) {
                if (ui::picture_rows(video)) gfx::settings::save(video);
                if (menu::toggle("Im Vollbild spielen", &st.fullscreen,
                                 "Gilt ab „Spielen“, dieses Menü bleibt im Fenster. Im Spiel: Alt + Enter."))
                    save(st);
            } else if (tab == 1) {
                if (menu::toggle("Intro zeigen", &st.intro, "Spielt vor dem Spiel den Vorspann. Ein Mausklick überspringt ihn."))
                    save(st);
                if (ui::music_row(video)) gfx::settings::save(video);
                if (ui::subtitle_row(video)) gfx::settings::save(video);
            } else {
                ui::key_rows();
            }
            menu::place(20, 76, 110);
            menu::help_line();
            if (menu::back_pressed()) page = Page::Start;
            menu::end("", "Pfeiltasten: wählen und ändern    Q / E: Seite    Esc: zurück");
        } else {
            menu::begin("Arbeit", back);
            menu::place(20, 32, 137);
            menu::title("EINMALIGE EINRICHTUNG");
            menu::space(2);
            menu::card(24);
            const bool copying = need_data && !prog.finished;
            char label[64];
            if (copying) {
                const double total = double(prog.total ? prog.total.load() : 1);
                std::snprintf(label, sizeof label, "%.0f von %.0f MB", double(prog.done) / 1e6, total / 1e6);
                menu::text("Die Spieldaten werden aus dem Abbild kopiert.");
                menu::progress(float(double(prog.done) / total), label);
            } else {
                std::snprintf(label, sizeof label, "Schritt %d von %d", gprog.step.load(), gprog.steps.load());
                menu::text("Der Spielcode wird aus deiner DEMO.EXE übersetzt. Das dauert einige Sekunden.");
                menu::progress(float(gprog.step) / float(gprog.steps), label);
            }
            // Das Übersetzen lässt sich nicht abbrechen
            if (menu::action("Abbrechen", prog.cancel ? "wird beendet" : "", nullptr, copying && !prog.cancel) ||
                (copying && menu::back_pressed()))
                prog.cancel = true;
            menu::end("", copying ? "Enter: abbrechen" : "");
        }

        ImGui::Render();
        SDL_SetRenderScale(ren, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColor(ren, 20, 13, 36, 255);
        SDL_RenderClear(ren);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), ren);
        if (++frame == g_shot_frame) shot(ren, "launcher");
        if (!want_shot.empty()) shot(ren, want_shot);
        SDL_RenderPresent(ren);
    }
    archive::close_view();
    if (installing) {  // Fenster während des Einrichtens geschlossen
        prog.cancel = true;
        worker.join();
    }

    if (back.picture) SDL_DestroyTexture(back.picture);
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
