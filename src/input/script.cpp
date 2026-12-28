#include "gfx/hotspots.h"
#include "runtime/quicksave.h"
#include "ui/overlay.h"
#include "input/script.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "gfx/display.h"
#include "input/keyboard.h"
#include "input/mouse.h"
#include "platform/log.h"
#include "runtime/game_state.h"

namespace bs::input::script {
namespace {

// Eine Zeile: "<ms> <Befehl> <Argumente>", Zeit ab Programmstart.
struct Entry {
    uint64_t ms;
    std::string cmd;
    std::vector<std::string> args;
};
std::vector<Entry> g_entries;
size_t g_next = 0;
std::mutex g_live_mutex;
std::vector<Entry> g_live;  // aus BS_CONTROL, nach Zeit sortiert eingefügt
int g_x = 0, g_y = 0;
uint32_t g_buttons = 0;

uint32_t button_bit(const std::string &s) { return s == "r" ? 2u : s == "m" ? 4u : 1u; }

// "shift+ctrl+F3" -> Scancode + Modifikatoren (Namen wie SDL_GetScancodeFromName)
bool parse_key(const std::string &spec, SDL_Scancode *sc, SDL_Keymod *mod) {
    *mod = SDL_KMOD_NUM;
    std::string rest = spec;
    for (size_t p; (p = rest.find('+')) != std::string::npos && p + 1 < rest.size();) {
        const std::string m = rest.substr(0, p);
        rest = rest.substr(p + 1);
        if (m == "shift") *mod |= SDL_KMOD_LSHIFT;
        else if (m == "ctrl") *mod |= SDL_KMOD_LCTRL;
        else if (m == "alt") *mod |= SDL_KMOD_LALT;
        else return false;
    }
    *sc = SDL_GetScancodeFromName(rest.c_str());
    return *sc != SDL_SCANCODE_UNKNOWN;
}

void run(const Entry &e) {
    log::info("Eingabe-Script: %llu %s", (unsigned long long)e.ms, e.cmd.c_str());
    auto arg = [&](size_t i) { return i < e.args.size() ? e.args[i] : std::string(); };
    if (e.cmd == "key") {
        SDL_Scancode sc;
        SDL_Keymod mod;
        if (parse_key(arg(0), &sc, &mod)) {
            if (sc == SDL_SCANCODE_F12) gfx::hotspots::toggle();  // wie im Fenster (display.cpp)
            else if (sc == SDL_SCANCODE_F11) ui::overlay::toggle();
            else if (sc == SDL_SCANCODE_F5) quicksave::request_save();
            else if (sc == SDL_SCANCODE_F9) quicksave::request_load();
            else key_down(sc, mod);
        }
        else log::warn("Eingabe-Script: unbekannte Taste %s", arg(0).c_str());
    } else if (e.cmd == "text") {
        queue_keys(arg(0));
    } else if (e.cmd == "move") {
        g_x = std::atoi(arg(0).c_str()), g_y = std::atoi(arg(1).c_str());
        mouse::update(g_x, g_y, g_buttons);
    } else if (e.cmd == "down" || e.cmd == "up") {
        const uint32_t b = button_bit(arg(0));
        g_buttons = e.cmd == "down" ? (g_buttons | b) : (g_buttons & ~b);
        mouse::update(g_x, g_y, g_buttons);
    } else if (e.cmd == "shot") {
        gfx::display::save_shot(arg(0).c_str());
    } else if (e.cmd == "quit") {
        game::quit_app();  // wie Fenster schließen
    } else {
        log::warn("Eingabe-Script: unbekannter Befehl %s", e.cmd.c_str());
    }
}

// Zeile "<Befehl> <Argumente>" zum Zeitpunkt ms als Einträge anhängen (click zerlegt).
void add(std::vector<Entry> &out, uint64_t ms, const std::string &cmd, std::vector<std::string> args) {
    if (cmd == "click") {  // click x y [l|r]: bewegen, drücken, nach 100 ms loslassen
        const std::string b = args.size() > 2 ? args[2] : "l";
        out.push_back({ms, "move", {args.at(0), args.at(1)}});
        out.push_back({ms, "down", {b}});
        out.push_back({ms + 100, "up", {b}});
    } else {
        out.push_back({ms, cmd, std::move(args)});
    }
}

void control_thread(std::string path) {
    for (;;) {
        std::ifstream in(path);  // blockiert, bis ein Schreiber öffnet
        if (!in) {
            log::warn("BS_CONTROL: %s nicht lesbar", path.c_str());
            return;
        }
        for (std::string line; std::getline(in, line);) {
            std::istringstream ss(line);
            std::string cmd;
            if (!(ss >> cmd) || cmd[0] == '#') continue;
            std::vector<std::string> args;
            for (std::string a; ss >> a;) args.push_back(a);
            std::lock_guard lock(g_live_mutex);
            add(g_live, SDL_GetTicks(), cmd, std::move(args));
            std::stable_sort(g_live.begin(), g_live.end(),
                             [](const Entry &a, const Entry &b) { return a.ms < b.ms; });
        }
    }
}

}  // namespace

void init() {
    if (const char *ctl = std::getenv("BS_CONTROL")) {
        std::thread(control_thread, std::string(ctl)).detach();
        log::info("Live-Steuerung über %s", ctl);
    }
    const char *path = std::getenv("BS_INPUT");
    if (!path) return;
    std::ifstream in(path);
    if (!in) log::fatal("BS_INPUT: %s nicht lesbar", path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        Entry e;
        if (!(ss >> e.ms >> e.cmd)) continue;
        for (std::string a; ss >> a;) e.args.push_back(a);
        add(g_entries, e.ms, e.cmd, e.args);
    }
    log::info("Eingabe-Script %s: %zu Einträge", path, g_entries.size());
}

void poll() {
    const uint64_t now = SDL_GetTicks();
    while (g_next < g_entries.size() && g_entries[g_next].ms <= now) run(g_entries[g_next++]);
    std::vector<Entry> due;
    {
        std::lock_guard lock(g_live_mutex);
        size_t n = 0;
        while (n < g_live.size() && g_live[n].ms <= now) ++n;
        due.assign(g_live.begin(), g_live.begin() + n);
        g_live.erase(g_live.begin(), g_live.begin() + n);
    }
    for (const auto &e : due) run(e);
}

}  // namespace bs::input::script
