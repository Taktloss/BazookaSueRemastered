// int 31h: DPMI 0.9, so weit DOS/4GW es dem Spiel bietet.
//
// Selektoren spielen im flachen Port keine Rolle: Das Rekompilat rechnet nur mit linearen Adressen
// (Basis 0). Deskriptor-Funktionen führen deshalb nur Buch, damit Lesen und Schreiben
// zusammenpassen.
#include <cstring>
#include <map>

#include "dos/dos.h"
#include "platform/log.h"
#include "runtime/interrupts.h"
#include "runtime/memory.h"
#include "runtime/realmode.h"

namespace bs::dos {
namespace {

using log::Channel;

struct Descriptor {
    uint32_t base = 0, limit = 0xFFFFFFFF;
};
std::map<uint16_t, Descriptor> g_desc;
uint16_t g_next_sel = 0x100;

uint32_t g_rm_vector[256] = {};  // Real-Mode-Vektoren (Segment:Offset)

void ok(CpuRegs &r) { r.set_carry(false); }
void fail(CpuRegs &r, uint16_t code) {
    r.eax.w.x = code;
    r.set_carry(true);
}

}  // namespace

void int31(CpuRegs &r) {
    const uint16_t fn = r.eax.w.x;
    log::trace(Channel::Dpmi, "int 31h/%04Xh BX=%04X CX=%04X DX=%04X", fn, r.ebx.w.x, r.ecx.w.x,
               r.edx.w.x);
    switch (fn) {
        case 0x0000: {  // LDT-Deskriptoren anlegen: CX Anzahl -> AX erster Selektor
            const uint16_t first = g_next_sel;
            for (unsigned i = 0; i < r.ecx.w.x; ++i) g_desc[g_next_sel] = {}, g_next_sel += 8;
            r.eax.w.x = first;
            return ok(r);
        }
        case 0x0001:  // Deskriptor freigeben
            g_desc.erase(r.ebx.w.x);
            return ok(r);
        case 0x0006: {  // Basis lesen -> CX:DX
            const uint32_t b = g_desc[r.ebx.w.x].base;
            r.ecx.w.x = uint16_t(b >> 16);
            r.edx.w.x = uint16_t(b);
            return ok(r);
        }
        case 0x0007:  // Basis setzen: CX:DX
            g_desc[r.ebx.w.x].base = (uint32_t(r.ecx.w.x) << 16) | r.edx.w.x;
            return ok(r);
        case 0x0008:  // Grenze setzen: CX:DX
            g_desc[r.ebx.w.x].limit = (uint32_t(r.ecx.w.x) << 16) | r.edx.w.x;
            return ok(r);
        case 0x0100: {  // DOS-Speicher: BX Paragraphen -> AX Segment, DX Selektor
            uint16_t largest = 0;
            const uint16_t seg = mem::dos_alloc(r.ebx.w.x, &largest);
            if (seg == 0) {
                r.ebx.w.x = largest;
                return fail(r, 8);
            }
            r.eax.w.x = seg;
            r.edx.w.x = seg;  // Selektor = Segment; Basis seg·16 (0006h liefert sie)
            g_desc[seg] = {uint32_t(seg) << 4, (uint32_t(r.ebx.w.x) << 4) - 1};
            return ok(r);
        }
        case 0x0101:  // DOS-Speicher freigeben: DX Selektor
            if (!mem::dos_free(r.edx.w.x)) return fail(r, 9);
            g_desc.erase(r.edx.w.x);
            return ok(r);
        case 0x0200: {  // Real-Mode-Vektor lesen: BL -> CX:DX
            const uint32_t v = g_rm_vector[r.ebx.b.l];
            r.ecx.w.x = uint16_t(v >> 16);
            r.edx.w.x = uint16_t(v);
            return ok(r);
        }
        case 0x0201:  // Real-Mode-Vektor setzen
            g_rm_vector[r.ebx.b.l] = (uint32_t(r.ecx.w.x) << 16) | r.edx.w.x;
            return ok(r);
        case 0x0204:  // PM-Vektor lesen: BL -> CX:EDX
            r.ecx.w.x = 0;
            r.edx.e = interrupts::pm_vector(r.ebx.b.l);
            return ok(r);
        case 0x0205:  // PM-Vektor setzen
            interrupts::set_pm_vector(r.ebx.b.l, r.edx.e);
            return ok(r);
        case 0x0300:  // Real-Mode-Interrupt simulieren: BL Nummer, ES:EDI Registersatz
            realmode::interrupt(r.ebx.b.l, *static_cast<RealModeRegs *>(mem::ptr(r.edi.e)));
            return ok(r);
        case 0x0400:  // Version 0.9, 32-Bit-Programme, Prozessor 586, PIC-Basis 08h/70h
            r.eax.w.x = 0x0009;
            r.ebx.w.x = 0x0001;
            r.ecx.b.l = 5;
            r.edx.w.x = 0x0870;
            return ok(r);
        case 0x0500: {  // Freier Speicher: ES:EDI -> 48 Byte
            uint32_t *info = static_cast<uint32_t *>(mem::ptr(r.edi.e));
            std::memset(info, 0xFF, 0x30);
            info[0] = 64u << 20;  // größter freier Block: 64 MiB [V] genügt dem Spiel
            return ok(r);
        }
        case 0x0501: {  // Speicherblock: BX:CX Größe -> BX:CX Adresse, SI:DI Handle
            const uint32_t size = (uint32_t(r.ebx.w.x) << 16) | r.ecx.w.x;
            const uint32_t a = mem::alloc_block(size);
            if (a == 0) return fail(r, 0x8013);
            r.ebx.w.x = uint16_t(a >> 16);
            r.ecx.w.x = uint16_t(a);
            r.esi.w.x = uint16_t(a >> 16);  // Handle = Adresse
            r.edi.w.x = uint16_t(a);
            return ok(r);
        }
        case 0x0502:  // Block freigeben: SI:DI Handle
            if (!mem::free_block((uint32_t(r.esi.w.x) << 16) | r.edi.w.x)) return fail(r, 0x8023);
            return ok(r);
        case 0x0503: {  // Größe ändern: BX:CX neue Größe, SI:DI Handle
            const uint32_t h = (uint32_t(r.esi.w.x) << 16) | r.edi.w.x;
            const uint32_t a = mem::resize_block(h, (uint32_t(r.ebx.w.x) << 16) | r.ecx.w.x);
            if (a == 0) return fail(r, 0x8013);
            r.ebx.w.x = r.esi.w.x = uint16_t(a >> 16);
            r.ecx.w.x = r.edi.w.x = uint16_t(a);
            return ok(r);
        }
        case 0x0600:  // Speicher sperren/entsperren: im Port nicht nötig
        case 0x0601:
            return ok(r);
        default: interrupts::unimplemented("int 31h", r);
    }
}

void reset_dpmi() {
    g_desc.clear();
    g_next_sel = 0x100;
    for (auto &v : g_rm_vector) v = 0;
}

}  // namespace bs::dos
