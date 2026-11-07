// Port-Ein-/Ausgabe des Rekompilats (asm_inout.asm). Es gibt keine Hardware dahinter: Lesen
// liefert 0xFF bzw. 0xFFFF, Schreiben wird verworfen. Jeder Port wird beim ersten Zugriff
// gemeldet, damit sich die Liste aus docs/engine/interfaces.md §6 vervollständigen lässt.
#include <bitset>
#include <cstdint>

#include "platform/log.h"

namespace {

std::bitset<65536> g_seen_in, g_seen_out;

}  // namespace

extern "C" uint32_t X86_InPortProcedure(uint16_t port, uint32_t size) {
    if (!g_seen_in[port]) {
        g_seen_in[port] = true;
        bs::log::trace(bs::log::Channel::Port, "in  Port %04Xh (%u Byte), erster Zugriff", port,
                       size);
    }
    return size == 1 ? 0xFF : size == 2 ? 0xFFFF : 0xFFFFFFFF;
}

extern "C" void X86_OutPortProcedure(uint16_t port, uint32_t size, uint32_t value) {
    if (!g_seen_out[port]) {
        g_seen_out[port] = true;
        bs::log::trace(bs::log::Channel::Port, "out Port %04Xh (%u Byte) = %X, erster Zugriff",
                       port, size, value);
    }
}
