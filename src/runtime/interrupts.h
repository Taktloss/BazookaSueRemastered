// Software-Interrupts des Rekompilats (Einsprung X86_InterruptProcedure aus asm_int.asm).
#pragma once

#include <cstdint>

#include "runtime/cpu.h"

namespace bs::interrupts {

// Vom Spiel gesetzte Interrupt-Vektoren (Protected Mode, int 21h/25h bzw. DPMI 0205h).
// 0 = nicht gesetzt.
uint32_t pm_vector(uint8_t n);
void set_pm_vector(uint8_t n, uint32_t handler);
void reset();  // alle Vektoren leeren (zwischen zwei Programmläufen)

// Meldung für nicht umgesetzte Funktionen: Abbruch mit Registern und Rücksprungadresse.
[[noreturn]] void unimplemented(const char *what, const CpuRegs &r);

}  // namespace bs::interrupts
