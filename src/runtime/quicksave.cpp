#include "runtime/quicksave.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "dos/vfs.h"
#include "platform/log.h"
#include "runtime/game_state.h"
#include "runtime/memory.h"

extern "C" {
uint32_t bs_call_guest_eax(uint32_t *esp_slot, uint32_t address, uint32_t eax);
uint32_t bs_vm_pending = 0;
void bs_run_vm_hook();
// Engine-Funktionen, sichtbar über recomp/x64/global_aliases.sci
extern uint8_t bs_engine_load_game[], bs_engine_save_game[], bs_engine_after_load[], bs_engine_load_room[];
}

namespace bs::quicksave {
namespace {

// Engine (Original-Adressen) [B], docs/quicksave.md
// Funktionen: 0x1EDA0 laden, 0x1F0A0 speichern (EAX = Dateiname, != 0 bei Erfolg), 0x18DC0 nach dem
// Laden (wie Optionsmenü 0x18D8C), 0x1DFC0 Raum laden (EAX = [0xABB32], 0 = Fehler)
uint32_t fn(uint8_t *label) { return uint32_t(reinterpret_cast<uintptr_t>(label)); }
constexpr uint32_t kSaveDir = 0xA5F24;     // Pfad-Präfix für Spielstände (C-String)
constexpr uint32_t kSlots = 0xA6124;       // 100 × 18 Byte: belegt, Name (17)
constexpr uint32_t kCurName = 0xABC3A;     // Name des aktuellen Spielstands
constexpr uint32_t kRoomArg = 0xABB32;
constexpr uint32_t kScriptPc = 0xA6848, kScriptStop = 0x86824;
constexpr uint32_t kHeader = 0xABB24, kHeaderSize = 0x12B;    // Kopf des Spielstands
constexpr uint32_t kVars = 0xA6844, kVarCount = 0x92514;      // Skriptvariablen: Zeiger, Anzahl (Wort)
constexpr int kSlot = 99;
constexpr const char *kName = "Schnellspeicher";

enum Request : uint32_t { None, Save, Load, SaveQuit };
std::atomic<uint32_t> g_request{None};
std::atomic<bool> g_enabled{true};
std::atomic<Exit> g_exit{Exit::None};

void request(Request r) {
    if (!g_enabled) return log::info("Schnellspeichern/-laden: im Intro nicht verfügbar");
    g_request.store(r);
    std::atomic_ref<uint32_t>(bs_vm_pending).store(1);
}

// Dateiname wie im Optionsmenü („%ssave%02d.sav“) unterhalb des Gaststacks ablegen und den
// Stackzeiger so weit absenken, dass die gerufene Funktion ihn nicht überschreibt.
uint32_t put_filename(uint32_t *esp) {
    char name[160];
    std::snprintf(name, sizeof name, "%ssave%02d.sav",
                  reinterpret_cast<const char *>(mem::obj3_ptr(kSaveDir)), kSlot);
    const uint32_t buf = (*esp - 0x100) & ~3u;
    std::memcpy(mem::ptr(buf), name, std::strlen(name) + 1);
    *esp = buf - 0x10;
    return buf;
}

bool do_save() {
    uint32_t *esp = game::esp_slot();
    const uint32_t keep = *esp;
    uint8_t *slot = mem::obj3_ptr(kSlots + 18u * kSlot);
    std::memset(slot + 1, 0, 17);
    std::memcpy(slot + 1, kName, std::strlen(kName));
    std::memcpy(mem::obj3_ptr(kCurName), slot + 1, 17);
    const uint32_t file = put_filename(esp);
    const uint32_t ok = bs_call_guest_eax(esp, fn(bs_engine_save_game), file);
    *esp = keep;
    if (ok) slot[0] = 1;
    log::info("Schnellspeichern (Platz %d): %s", kSlot, ok ? "gespeichert" : "Fehler");
    return ok != 0;
}

void do_save_and_quit() {
    if (!do_save()) return g_exit.store(Exit::Failed);
    SDL_Event e{};  // wie Fenster schließen
    e.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&e);
}

void do_load() {
    uint32_t *esp = game::esp_slot();
    const uint32_t keep = *esp;
    const uint32_t file = put_filename(esp);
    char path[160];
    std::strncpy(path, static_cast<const char *>(mem::ptr(file)), sizeof path - 1);
    path[sizeof path - 1] = 0;
    // Gibt es den Spielstand nicht, meldet die Engine einen Fehler und bricht ab; vorher prüfen.
    if (!vfs::find(path)) {
        *esp = keep;
        log::info("Schnellladen: noch kein Schnellspeicher vorhanden");
        return;
    }
    // Die Engine liest Kopf und Variablen direkt an ihren Platz und prüft erst danach. Lehnt sie den
    // Spielstand ab, den alten Stand zurückholen, sonst spielt man mit fremden Werten weiter.
    uint8_t *header = mem::obj3_ptr(kHeader);
    uint8_t *vars = static_cast<uint8_t *>(mem::ptr(mem::obj3<uint32_t>(kVars)));
    const std::vector<uint8_t> old_header(header, header + kHeaderSize);
    const std::vector<uint8_t> old_vars(vars, vars + 4u * mem::obj3<uint16_t>(kVarCount));
    const uint32_t ok = bs_call_guest_eax(esp, fn(bs_engine_load_game), file);
    if (!ok) {
        std::memcpy(header, old_header.data(), old_header.size());
        std::memcpy(vars, old_vars.data(), old_vars.size());
    }
    if (ok) {
        bs_call_guest_eax(esp, fn(bs_engine_after_load), 0);
        if (bs_call_guest_eax(esp, fn(bs_engine_load_room), mem::obj3<uint32_t>(kRoomArg)) == 0)
            mem::obj3<uint32_t>(kScriptPc) = mem::obj3_lin(kScriptStop);
    }
    *esp = keep;
    log::info("Schnellladen (Platz %d): %s", kSlot, ok ? "geladen" : "Fehler");
}

}  // namespace

void request_save() { request(Save); }
void request_load() { request(Load); }
bool enabled() { return g_enabled; }

void request_save_and_quit() {
    if (!g_enabled) return;
    g_exit = Exit::Saving;
    request(SaveQuit);
}
void cancel_save_and_quit() {
    uint32_t r = SaveQuit;
    g_request.compare_exchange_strong(r, None);
    g_exit = Exit::None;
}
Exit exit_state() { return g_exit; }

void set_enabled(bool on) {
    g_enabled = on;
    g_request.store(None);
}

}  // namespace bs::quicksave

// Aus bs_vm_hook (bridge.asm) im Spiel-Thread, zwischen zwei Skriptbefehlen.
void bs_run_vm_hook() {
    using namespace bs::quicksave;
    std::atomic_ref<uint32_t>(bs_vm_pending).store(0);
    switch (g_request.exchange(None)) {
        case Save: do_save(); break;
        case Load: do_load(); break;
        case SaveQuit: do_save_and_quit(); break;
        default: break;
    }
}
