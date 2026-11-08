// DOS-Dienste (int 21h) und DPMI (int 31h) für das Rekompilat.
#pragma once

#include "runtime/cpu.h"

namespace bs::dos {

void int21(CpuRegs &r);
void int31(CpuRegs &r);

// Zwischen zwei Programmläufen: offene Dateien schließen, DPMI-Selektoren und -Vektoren leeren.
void reset_files();
void reset_dpmi();

}  // namespace bs::dos
