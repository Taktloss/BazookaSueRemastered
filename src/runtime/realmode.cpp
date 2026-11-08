#include "runtime/realmode.h"

#include "cdaudio/mscdex.h"
#include "gfx/vesa.h"
#include "platform/log.h"
#include "runtime/game_state.h"
#include "runtime/memory.h"

namespace bs::realmode {
namespace {

constexpr uint16_t kCarry = 1;

// Ein Paragraph mit Nullen für Zeiger, die auf „nichts“ zeigen sollen (DBCS-Tabelle, InDOS-Flag).
uint16_t g_zero_seg = 0;

uint16_t zero_segment() {
    if (g_zero_seg == 0) log::fatal("realmode::init fehlt");
    return g_zero_seg;
}

bool dos(RealModeRegs &r) {
    switch ((r.eax >> 8) & 0xFF) {
        case 0x34:  // InDOS-Flag: ES:BX. Im Port ist DOS nie beschäftigt -> zeigt auf 0.
            r.es = zero_segment();
            r.ebx &= 0xFFFF0000;
            return true;
        default: break;
    }
    switch (r.eax & 0xFFFF) {
        case 0x6300:  // DBCS-Tabelle: DS:SI, AL = 0. Leer = keine Doppelbyte-Zeichen.
            r.ds = zero_segment();
            r.esi = (r.esi & 0xFFFF0000) | 0;
            r.eax &= 0xFFFFFF00;
            r.flags &= ~kCarry;
            return true;
        default: return false;
    }
}

bool multiplex(RealModeRegs &r) {
    switch (r.eax & 0xFFFF) {
        case 0x1600:  // Windows Enhanced Mode? AL = 0: nein
            r.eax &= 0xFFFFFF00;
            return true;
        case 0x160A:  // Windows-Version: AX bleibt unverändert = kein Windows
            return true;
        case 0x1500:  // MSCDEX: BX Anzahl CD-Laufwerke, CX erstes Laufwerk (0 = A:)
            r.ebx = (r.ebx & 0xFFFF0000) | 1;
            r.ecx = (r.ecx & 0xFFFF0000) | cdaudio::kDrive;
            return true;
        case 0x150B:  // Laufwerk CX ein CD-Laufwerk? AX != 0: ja; BX = ADADh: MSCDEX vorhanden
            r.eax = (r.eax & 0xFFFF0000) | ((r.ecx & 0xFFFF) == cdaudio::kDrive ? 1 : 0);
            r.ebx = (r.ebx & 0xFFFF0000) | 0xADAD;
            return true;
        case 0x1510:  // Gerätetreiber-Anfrage ES:BX
            cdaudio::device_request(
                static_cast<uint8_t *>(mem::ptr((uint32_t(r.es) << 4) + (r.ebx & 0xFFFF))));
            return true;
        case 0x150C:  // MSCDEX-Version: BH.BL = 2.23
            r.ebx = (r.ebx & 0xFFFF0000) | 0x0217;
            return true;
        default: return false;
    }
}

}  // namespace

void interrupt(uint8_t n, RealModeRegs &r) {
    log::trace(log::Channel::Int, "RM int %02Xh AX=%04X BX=%04X CX=%04X DX=%04X ES=%04X DI=%04X",
               n, uint16_t(r.eax), uint16_t(r.ebx), uint16_t(r.ecx), uint16_t(r.edx), r.es,
               uint16_t(r.edi));
    if (n == 0x10) return gfx::vesa::int10(r);
    if (n == 0x21 && dos(r)) return;
    if (n == 0x2F && multiplex(r)) return;
    log::fatal("Real-Mode-int %02Xh, AX=%04X nicht umgesetzt", n, uint16_t(r.eax));
}

void init() {
    g_zero_seg = mem::dos_alloc(1, nullptr);
    if (g_zero_seg == 0) log::fatal("Kein DOS-Speicher für den Nullblock");
}

}  // namespace bs::realmode
