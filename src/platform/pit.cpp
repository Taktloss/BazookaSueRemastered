// Nachbildung des PIT, soweit das Spiel ihn nutzt:
// - Kanal 0 bestimmt die Frequenz von IRQ 0. Teiler 0 bedeutet 65536 (18,2 Hz, BIOS-Standard).
// - Das Spiel schreibt den Befehl 0B6h (Kanal 2!) nach 43h und den Teiler dann nach 40h
//   (Kanal 0), z. B. bei der Soundbibliothek 0x2E853 [B]. Auf echter Hardware wirkt der Teiler auf
//   Kanal 0, weil dessen Zugriffsart (Low/High-Byte) vom BIOS bleibt. Genauso hier: Jeder Kanal hat
//   seine eigene Zugriffsart, Datenports schreiben in ihren eigenen Kanal.
// Takt: Ein SDL-Timer-Thread zählt bs_timer_pending hoch; SR_CheckTimer (bridge.asm) ruft dann
// im Spiel-Thread bs_run_timer auf, das die Handler ausführt (runtime/timer.cpp).
#include "platform/pit.h"

#include <SDL3/SDL.h>

#include <atomic>

#include "platform/log.h"

extern "C" uint32_t bs_timer_pending;

namespace bs::pit {
namespace {

constexpr double kInputHz = 1193181.666;
constexpr uint32_t kMaxPending = 8;  // nicht mehr Ticks aufstauen (Spiel steht z. B. im Debugger)

struct Channel {
    uint32_t reload = 65536;
    uint8_t access = 3;  // 1 = Low, 2 = High, 3 = Low dann High
    bool high_next = false;
    uint8_t low = 0;
};
Channel g_ch[3];
std::atomic<uint64_t> g_period_ns{uint64_t(1e9 * 65536 / kInputHz)};
SDL_TimerID g_timer = 0;

void set_reload(int ch, uint32_t v) {
    const uint32_t old = g_ch[ch].reload;
    g_ch[ch].reload = v ? v : 65536;
    if (ch == 0 && g_ch[0].reload != old) {
        g_period_ns = uint64_t(1e9 * g_ch[0].reload / kInputHz);
        // Der Engine-Handler 0x29020 programmiert bei jedem Tick neu -> nur Änderungen melden.
        log::trace(log::Channel::Port, "PIT Kanal 0: Teiler %u = %.1f Hz", g_ch[0].reload,
                   kInputHz / g_ch[0].reload);
    }
}

Uint64 tick(void *, SDL_TimerID, Uint64) {
    std::atomic_ref<uint32_t> pending(bs_timer_pending);
    if (pending.load(std::memory_order_relaxed) < kMaxPending)
        pending.fetch_add(1, std::memory_order_release);
    return g_period_ns.load(std::memory_order_relaxed);
}

}  // namespace

void init() {
    if (!SDL_InitSubSystem(SDL_INIT_EVENTS)) log::fatal("SDL: %s", SDL_GetError());
    g_timer = SDL_AddTimerNS(g_period_ns, tick, nullptr);
    if (g_timer == 0) log::fatal("SDL_AddTimerNS: %s", SDL_GetError());
}

void reset() {
    for (int ch = 0; ch < 3; ++ch) {
        set_reload(ch, 65536);
        g_ch[ch].access = 3;
        g_ch[ch].high_next = false;
    }
}

void shutdown() {
    if (g_timer) SDL_RemoveTimer(g_timer);
    g_timer = 0;
}

bool handles_port(uint16_t port) { return port >= 0x40 && port <= 0x43; }

uint8_t in(uint16_t port) {
    // Zählerstand lesen: wird bisher nicht gebraucht; grob aus der Zeit ableiten.
    if (port == 0x43) return 0xFF;
    const Channel &c = g_ch[port - 0x40];
    const uint64_t ns = SDL_GetTicksNS();
    const uint32_t count = c.reload - uint32_t(uint64_t(double(ns) * kInputHz / 1e9) % c.reload);
    return uint8_t(count);
}

void out(uint16_t port, uint8_t v) {
    if (port == 0x43) {
        const int ch = v >> 6;
        if (ch == 3) return;  // Read-Back: nicht nachgebildet
        const uint8_t access = (v >> 4) & 3;
        if (access == 0) return;  // Zähler einfrieren: ohne Wirkung
        g_ch[ch].access = access;
        g_ch[ch].high_next = false;
        return;
    }
    const int ch = port - 0x40;
    Channel &c = g_ch[ch];
    switch (c.access) {
        case 1: set_reload(ch, v); break;
        case 2: set_reload(ch, uint32_t(v) << 8); break;
        default:
            if (!c.high_next) {
                c.low = v;
                c.high_next = true;
            } else {
                c.high_next = false;
                set_reload(ch, c.low | (uint32_t(v) << 8));
            }
    }
}

double frequency() { return kInputHz / g_ch[0].reload; }
uint32_t reload() { return g_ch[0].reload; }

}  // namespace bs::pit
