// x86-Registersatz, wie ihn die SR-Brücke x86_int übergibt.
//
// x86_int (external/SR/SR/x64-support/asm_int.asm) legt PUSHFD und PUSHAD auf den 32-Bit-Stack
// des Spiels und übergibt dessen Adresse. Reihenfolge im Speicher (aufsteigend) damit [B]:
// edi, esi, ebp, esp, ebx, edx, ecx, eax, eflags, Rücksprungadresse. Änderungen an den Feldern
// übernimmt x86_int beim POPAD/POPFD in die Register (esp und eip ausgenommen).
#pragma once

#include <cstdint>

namespace bs {

union Reg {
    uint32_t e;
    struct {
        uint16_t x, xh;
    } w;
    struct {
        uint8_t l, h, l2, h2;
    } b;
};
static_assert(sizeof(Reg) == 4);

struct CpuRegs {
    Reg edi, esi, ebp, esp, ebx, edx, ecx, eax, eflags, eip;

    static constexpr uint32_t kCarry = 1u << 0;
    static constexpr uint32_t kZero = 1u << 6;

    void set_carry(bool on) { eflags.e = on ? (eflags.e | kCarry) : (eflags.e & ~kCarry); }
    void set_zero(bool on) { eflags.e = on ? (eflags.e | kZero) : (eflags.e & ~kZero); }
};
static_assert(sizeof(CpuRegs) == 40);

// Registersatz für DPMI 0300h (Real-Mode-Interrupt simulieren), Aufbau nach DPMI 0.9.
#pragma pack(push, 1)
struct RealModeRegs {
    uint32_t edi, esi, ebp, reserved, ebx, edx, ecx, eax;
    uint16_t flags, es, ds, fs, gs, ip, cs, sp, ss;
};
#pragma pack(pop)
static_assert(sizeof(RealModeRegs) == 0x32);

}  // namespace bs
