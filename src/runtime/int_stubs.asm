; Ersatz für die Watcom-Tabelle „int n; ret“ bei 0x57140 (256 Stubs zu je 3 Byte, int 3 als
; „int3; nop; ret“). Die Runtime ruft sie mit berechneter Adresse 0x57140 + 3·n an (0x5709D in
; int386x, 0x57114 in int386) [B]. Im Rekompilat sind das nur Datenbytes; recomp/x64/
; instruction_replacements.sci ersetzt die Berechnung durch einen Zugriff auf bs_int_stubs.
; Jeder Stub verhält sich wie das Original: int n (über die SR-Brücke x86_int), dann ret.

%include "asm_call.inc"
%include "asm_pushx.inc"

extern x86_int
global bs_int_stubs

%ifidn __OUTPUT_FORMAT__, elf64
section .note.GNU-stack noalloc noexec nowrite progbits
section .text progbits alloc exec nowrite align=16
%else
section .text code align=16
%endif

%assign n 0
%rep 256
bs_int_stub_ %+ n:
        mov r9d, n
        CALL x86_int
        RET
%assign n n+1
%endrep

%ifidn __OUTPUT_FORMAT__, elf64
section .rodata progbits alloc noexec nowrite align=4
%else
section .rdata rdata align=4
%endif
bs_int_stubs:
%assign n 0
%rep 256
        dd bs_int_stub_ %+ n
%assign n n+1
%endrep
