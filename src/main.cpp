// Bazooka Sue Remastered: Einstieg.
//
// Aufruf: bazookasue [<Spielverzeichnis>] [--save <Verzeichnis>] [-- <Befehlszeile für das Spiel>]
//   Ohne Spielverzeichnis erscheint das Startmenü (launcher/launcher.h): Spieldaten aus CD-Abbild
//   oder Ordner, CD-Musik, Intro, Vollbild.
//   Spielverzeichnis: Ordner mit den Originaldaten (CODE, DAT, FLC, …), z. B. die entpackte CD.
//   --save: Ordner für alles, was das Spiel schreibt (Standard: SDL-Pref-Pfad).
//   --cd: CD-Audio aus dem Rohabbild der Original-CD (2352 Byte/Sektor) oder einem Verzeichnis mit
//         trackNN.wav; ohne --cd bleibt die CD-Musik stumm.
//   --intro: erst das Intro, dann das Spiel (wie SUE.BAT der CD: cd intro, demo, cd .., demo).
//            Das Intro ist dieselbe Engine mit INTRO\SUE.CFG. --intro-only: nur das Intro.
//   --einrichten <Abbild>: Spieldaten aus dem CD-Abbild einrichten, ohne Startmenü, dann Ende.
//   --vollbild: im Vollbild starten (wie die Option im Startmenü).
//   --keys: Zeichen, die das Spiel zuerst als Tasten bekommt (zum Testen; sonst SDL-Eingabe).
// Umgebung: BS_TRACE=int,dos,dpmi,port,mem|all; BS_SHOTS=<Verzeichnis> (Bildschirmfotos),
//           BS_SHOT_EVERY=<n> (jedes n-te Bild, Standard 60)
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

#include "audio/music.h"
#include "cdaudio/mscdex.h"
#include "dos/install.h"
#include "dos/vfs.h"
#include "gfx/display.h"
#include "gfx/settings.h"
#include "gfx/vesa.h"
#include "input/keyboard.h"
#include "game/subtitles.h"
#include "launcher/launcher.h"
#include "launcher/setup.h"
#include "platform/game_code.h"
#include "platform/log.h"
#include "platform/pit.h"
#include "runtime/game_state.h"
#include "runtime/memory.h"
#include "runtime/quicksave.h"
#include "runtime/realmode.h"

namespace {

#ifdef _WIN32
// Windows übergibt main die Argumente in der ANSI-Codepage; fs::path erwartet hier UTF-8.
std::vector<std::string> utf8_args() {
    std::vector<std::string> out;
    int n = 0;
    wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
    for (int i = 0; w && i < n; ++i) {
        const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(size_t(len > 0 ? len - 1 : 0), '\0');
        WideCharToMultiByte(CP_UTF8, 0, w[i], -1, s.data(), len, nullptr, nullptr);
        out.push_back(std::move(s));
    }
    if (w) LocalFree(w);
    return out;
}
#endif

int usage() {
    std::fputs("Aufruf: bazookasue [<Spielverzeichnis>] [--save <Verzeichnis>] [--keys <Tasten>] "
               "[--cd <Abbild|Verzeichnis>] [--intro|--intro-only] [-- <Argumente>]\n",
               stderr);
    return 2;
}

int fail_box(const std::string &msg) {
    bs::log::warn("%s", msg.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Bazooka Sue Remastered", msg.c_str(), nullptr);
    return 1;
}

}  // namespace

int main(int argc, char **argv) {
    using namespace bs;
    log::init_from_env();
#ifdef _WIN32
    std::vector<std::string> args = utf8_args();
    std::vector<char *> arg_ptrs;
    for (std::string &a : args) arg_ptrs.push_back(a.data());
    if (!args.empty()) argc = int(args.size()), argv = arg_ptrs.data();
#endif

    std::filesystem::path game_dir, save_dir, cd_source;
    game::StartParams params;
    bool intro = false, game = true;
    bool fullscreen = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            save_dir = argv[++i];
        } else if (std::strcmp(argv[i], "--intro") == 0) {
            intro = true;
        } else if (std::strcmp(argv[i], "--intro-only") == 0) {
            intro = true, game = false;
        } else if (std::strcmp(argv[i], "--cd") == 0 && i + 1 < argc) {
            cd_source = argv[++i];
        } else if (std::strcmp(argv[i], "--einrichten") == 0 && i + 1 < argc) {
            // Spieldaten ohne Startmenü aus einem CD-Abbild einrichten (wie „Spielen“ im Menü)
            const std::filesystem::path img = argv[++i];
            const setup::Check c = setup::check_source(img);
            std::printf("%s\n", c.message.c_str());
            if (!c.ok || c.kind != setup::Kind::Image) return 1;
            setup::Progress p;
            setup::install(img, p);
            if (p.failed) return std::printf("Fehler: %s\n", p.error.c_str()), 1;
            std::printf("Eingerichtet: %s (%.0f MB)\n", log::u8(setup::install_dir()).c_str(), double(p.done) / 1e6);
            return 0;
        } else if (std::strcmp(argv[i], "--vollbild") == 0) {
            fullscreen = true;
        } else if (std::strcmp(argv[i], "--keys") == 0 && i + 1 < argc) {
            input::queue_keys(argv[++i]);
        } else if (std::strcmp(argv[i], "--") == 0) {
            for (++i; i < argc; ++i) {
                if (!params.cmdline.empty()) params.cmdline += ' ';
                params.cmdline += argv[i];
            }
        } else if (game_dir.empty()) {
            game_dir = argv[i];
        } else {
            return usage();
        }
    }
    if (game_dir.empty()) {
        const auto choice = launcher::run();
        if (!choice) return 0;
        game_dir = choice->game_dir;
        if (cd_source.empty()) cd_source = choice->cd_source;
        intro = choice->intro;
        fullscreen = choice->fullscreen;
    }
    if (!std::filesystem::is_directory(game_dir)) {
        log::warn("Spielverzeichnis %s nicht gefunden", log::u8(game_dir).c_str());
        return 1;
    }
    if (save_dir.empty()) {
        char *pref = SDL_GetPrefPath("BazookaSueRemastered", "BazookaSue");
        if (pref == nullptr) log::fatal("SDL_GetPrefPath: %s", SDL_GetError());
        save_dir = pref;
        SDL_free(pref);
    }

    // Spielcode (Rekompilat der DEMO.EXE): fehlt er, aus der EXE des Nutzers erzeugen, dann laden
    {
        std::string why;
        if (!game_code::ready(&why)) {
            log::info("Spielcode: %s, übersetze DEMO.EXE (einmalig)", why.c_str());
            game_code::Progress gp;
            game_code::build(game_dir, gp);
            if (gp.failed) return fail_box("Spielcode ließ sich nicht erzeugen: " + gp.error);
        }
        if (!game_code::load(&why)) return fail_box(why);
        log::info("Spielcode: %s", log::u8(game_code::path()).c_str());
    }
    mem::init();
    gfx::vesa::init();
    gfx::display::init(fullscreen);
    audio::music::set_user_gain(gfx::settings::load().music_gain());
    pit::init();
    vfs::init(game_dir, save_dir);
    if (const auto code = vfs::find("C:\\CODE")) subtitles::load(*code);
    install::ensure_config();
    cdaudio::init(cd_source);
    realmode::init();
    int code = 0;
    if (intro) {
        game::StartParams p = params;
        p.program_path = "C:\\INTRO\\DEMO.EXE";
        quicksave::set_enabled(false);
        code = game::run(p);
        quicksave::set_enabled(true);
        log::info("Intro beendet (Code %d)", code);
    }
    if (game && !game::quit_requested()) code = game::run(params);
    pit::shutdown();
    cdaudio::shutdown();
    gfx::display::shutdown();
    log::info("Exit-Code %d", code);
    return code;
}
