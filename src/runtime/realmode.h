// Real-Mode-Interrupts, die das Spiel über DPMI 0300h aufruft (VESA int 10h, Maus int 33h,
// MSCDEX int 2Fh). Siehe docs/engine/interfaces.md §6.
#pragma once

#include <cstdint>

#include "runtime/cpu.h"

namespace bs::realmode {

// Vor dem ersten Programmlauf: Nullblock im DOS-Speicher anlegen.
void init();
void interrupt(uint8_t n, RealModeRegs &r);

}  // namespace bs::realmode
