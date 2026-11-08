// Port-Ein-/Ausgabe des Rekompilats (asm_inout.asm).
// VGA-Ports (DAC, Status) gehen an gfx/vga. Die Portnummer wird dafür wie auf dem ISA-Bus auf
// 10 Bit maskiert: Die Engine schreibt bei 0x23D30 auf 0xC3C8, gemeint ist 3C8h [B].
// Alle übrigen Ports haben keine Hardware dahinter: Lesen liefert 0xFF bzw. 0xFFFF, Schreiben wird
// verworfen. Jeder Port wird beim ersten Zugriff gemeldet (BS_TRACE=port).
#include <bitset>
#include <cstdint>

#include "gfx/vga.h"
#include "platform/pit.h"
#include "platform/log.h"

namespace {

std::bitset<65536> g_seen_in, g_seen_out;

}  // namespace

extern "C" uint32_t X86_InPortProcedure(uint16_t port, uint32_t size) {
    const uint16_t isa = port & 0x3FF;
    if (bs::gfx::vga::handles_port(isa)) {
        uint32_t v = 0;
        for (uint32_t i = 0; i < size; ++i) v |= uint32_t(bs::gfx::vga::in(uint16_t(isa + i))) << (8 * i);
        return v;
    }
    if (bs::pit::handles_port(isa)) return bs::pit::in(isa);
    if (!g_seen_in[port]) {
        g_seen_in[port] = true;
        bs::log::trace(bs::log::Channel::Port, "in  Port %04Xh (%u Byte), erster Zugriff", port,
                       size);
    }
    return size == 1 ? 0xFF : size == 2 ? 0xFFFF : 0xFFFFFFFF;
}

extern "C" void X86_OutPortProcedure(uint16_t port, uint32_t size, uint32_t value) {
    const uint16_t isa = port & 0x3FF;
    if (bs::gfx::vga::handles_port(isa)) {
        for (uint32_t i = 0; i < size; ++i) bs::gfx::vga::out(uint16_t(isa + i), uint8_t(value >> (8 * i)));
        return;
    }
    if (bs::pit::handles_port(isa)) return bs::pit::out(isa, uint8_t(value));
    if (isa == 0x20 || isa == 0xA0) return;  // PIC: EOI u. Ä., keine Wirkung im Port
    if (!g_seen_out[port]) {
        g_seen_out[port] = true;
        bs::log::trace(bs::log::Channel::Port, "out Port %04Xh (%u Byte) = %X, erster Zugriff",
                       port, size, value);
    }
}
