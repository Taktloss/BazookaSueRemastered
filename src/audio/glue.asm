; Stubs für die ersetzten Sound-Glue-Funktionen (src/audio/glue.cpp).
;
; Das Rekompilat ruft sie mit dem Gast-CALL auf (Rücksprungadresse auf dem 32-Bit-Stack in r11d).
; Watcom-Registerkonvention: Argumente in eax, edx, ebx, ecx; Rückgabe in eax; alle anderen
; Register bleiben erhalten. Die Stubs sichern die Gastregister, rufen die C++-Funktion nach SysV
; (rdi, rsi, rdx, rcx) bzw. Windows x64 (rcx, rdx, r8, r9) mit ausgerichtetem Stack auf und springen über den Gaststack zurück.

%macro GLUE 1
global bs_glue_%1
extern bs_sound_%1
align 16
bs_glue_%1:
        push rbx
        push rcx
        push rdx
        push rsi
        push rdi
        push rbp
        push r11
        mov rbp, rsp
        and rsp, -16
%ifidn __OUTPUT_FORMAT__, win64
        ; Windows: rcx, rdx, r8, r9 und 32 Byte Schattenbereich
        sub rsp, 4*8
        mov r9d, ecx
        mov r8d, ebx
        ; edx ist schon das zweite Argument
        mov ecx, eax
%else
        mov edi, eax
        mov esi, edx
        mov edx, ebx
        ; ecx ist schon das vierte Argument
%endif
        call bs_sound_%1
        mov rsp, rbp
        pop r11
        pop rbp
        pop rdi
        pop rsi
        pop rdx
        pop rcx
        pop rbx
        mov r8d, [r11d]         ; RET des Gasts
        lea r11d, [r11d+4]
        jmp r8
%endmacro

%ifidn __OUTPUT_FORMAT__, elf64
section .note.GNU-stack noalloc noexec nowrite progbits
section .text progbits alloc exec nowrite align=16
%else
section .text code align=16
%endif

GLUE init
GLUE exit
GLUE music_load
GLUE music_volume
GLUE music_start
GLUE music_stop
GLUE music_ended
GLUE music_unload
GLUE stop_everything
GLUE stop_samples
GLUE sample_free
GLUE sample_load
GLUE sample_play
GLUE sample_stop
