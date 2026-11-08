#include "runtime/interrupts.h"

#include "dos/dos.h"
#include "input/keyboard.h"
#include "input/mouse.h"
#include "platform/log.h"

namespace bs::interrupts {
namespace {

uint32_t g_pm_vector[256] = {};

void int16(CpuRegs &r) {
    switch (r.eax.b.h) {
        case 0x00:  // Taste lesen (blockiert): AH Scancode, AL ASCII
        case 0x10:
            r.eax.w.x = input::read_key();
            return;
        case 0x01:  // Taste vorhanden? ZF = 0: ja, AX = Taste (bleibt im Puffer)
        case 0x11: {
            uint16_t k = 0;
            const bool have = input::peek_key(&k);
            r.set_zero(!have);
            if (have) r.eax.w.x = k;
            return;
        }
        default: unimplemented("int 16h", r);
    }
}

void int2f(CpuRegs &r) {
    switch (r.eax.w.x) {
        case 0x1686:  // Läuft das Programm im Protected Mode? AX = 0: ja
            r.eax.w.x = 0;
            return;
        default: unimplemented("int 2Fh", r);
    }
}

}  // namespace

uint32_t pm_vector(uint8_t n) { return g_pm_vector[n]; }

void reset() {
    for (auto &v : g_pm_vector) v = 0;
}

void set_pm_vector(uint8_t n, uint32_t handler) {
    log::trace(log::Channel::Int, "Vektor %02Xh = 0x%08X", n, handler);
    g_pm_vector[n] = handler;
}

void unimplemented(const char *what, const CpuRegs &r) {
    log::fatal("%s nicht umgesetzt: EAX=%08X EBX=%08X ECX=%08X EDX=%08X ESI=%08X EDI=%08X "
               "Rücksprung=0x%08X (Rekompilat, mit nm -n auflösen)",
               what, r.eax.e, r.ebx.e, r.ecx.e, r.edx.e, r.esi.e, r.edi.e, r.eip.e);
}

}  // namespace bs::interrupts

// Einsprung aus external/SR/SR/x64-support/asm_int.asm (Prototyp dort: Nummer, Registersatz).
extern "C" void X86_InterruptProcedure(uint8_t n, bs::CpuRegs *regs) {
    using namespace bs;
    CpuRegs &r = *regs;
    log::trace(log::Channel::Int, "int %02Xh EAX=%08X EBX=%08X ECX=%08X EDX=%08X", n, r.eax.e,
               r.ebx.e, r.ecx.e, r.edx.e);
    switch (n) {
        case 0x16: return interrupts::int16(r);
        case 0x21: return dos::int21(r);
        case 0x2F: return interrupts::int2f(r);
        case 0x31: return dos::int31(r);
        case 0x33: return input::mouse::int33(r);
        default: interrupts::unimplemented("Software-Interrupt", r);
    }
}
