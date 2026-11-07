// DOS-Dienste (int 21h) und DPMI (int 31h) für das Rekompilat.
#pragma once

#include "runtime/cpu.h"

namespace bs::dos {

void int21(CpuRegs &r);
void int31(CpuRegs &r);

}  // namespace bs::dos
