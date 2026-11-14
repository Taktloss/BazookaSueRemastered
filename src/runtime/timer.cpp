// Timer-Interrupt: führt die vom Spiel gesetzten Handler für int 08h (IRQ 0) und int 1Ch aus.
//
// Ablauf: platform/pit.cpp zählt bs_timer_pending im Takt von PIT-Kanal 0 hoch. Das Rekompilat
// ruft an Rückwärtssprüngen und Aufrufen SR_CheckTimer (bridge.asm), das bei ausstehenden Ticks
// bs_run_timer aufruft. Die Handler laufen damit im Spiel-Thread zwischen zwei Befehlen, wie ein
// echter Interrupt, nur nicht mitten in einem Befehl.
// Die Handler sind als normale Funktionen übersetzt (iretd -> RET, docs/recomp.md §3.3); die
// Weiterleitung an den alten Vektor (BIOS) ist entfernt. Beide Handler (Engine 0x29020,
// Soundbibliothek 0x2E853) leiten nur alle 65536 PIT-Takte weiter, also mit 18,2 Hz [B]
// (docs/timer.md). Der BIOS-Handler ruft int 1Ch auf; das bildet die Schleife mit bios_acc nach.
#include <atomic>
#include <cstdint>

#include "gfx/display.h"
#include "platform/log.h"
#include "platform/pit.h"
#include "runtime/game_state.h"
#include "runtime/interrupts.h"

extern "C" {
extern uint32_t bs_timer_pending;
extern uint32_t X86_InterruptFlag;
void bs_call_guest(uint32_t *esp_slot, uint32_t address);

uint32_t bs_timer_pending = 0;
// != 0: Ticks bleiben stehen (Prüfmodus des Ersatzes vergleicht zeitabhängige Funktionen)
uint32_t bs_timer_hold = 0;

void bs_run_timer() {
    using namespace bs;
    static bool in_handler = false;
    if (in_handler || bs_timer_hold || X86_InterruptFlag == 0) return;  // später erneut versuchen
    static uint32_t bios_acc = 0;  // PIT-Takte seit dem letzten BIOS-Tick
    std::atomic_ref<uint32_t> pending(bs_timer_pending);
    in_handler = true;
    while (pending.load(std::memory_order_acquire) != 0) {
        pending.fetch_sub(1, std::memory_order_acq_rel);
        const uint32_t period = pit::reload();  // Teiler, mit dem dieser Tick ablief
        if (const uint32_t h8 = interrupts::pm_vector(0x08)) bs_call_guest(game::esp_slot(), h8);
        bios_acc += period;
        while (bios_acc >= 65536) {
            bios_acc -= 65536;
            if (const uint32_t h1c = interrupts::pm_vector(0x1C))
                bs_call_guest(game::esp_slot(), h1c);
        }
    }
    in_handler = false;
    gfx::display::present_if_due();
}
}
