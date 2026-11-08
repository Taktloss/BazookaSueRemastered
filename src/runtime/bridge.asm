; Brücke zwischen der Laufzeitschicht (C++, System-V-ABI) und dem Rekompilat (SR x64).
;
; Registermodell des Rekompilats (SR x64, belegt aus external/SR/SR/x64-support/asm_call.inc):
;   eax..edi = x86-Register, r11d = 32-Bit-Stackzeiger (Stack liegt im Datenbereich des Spiels),
;   r8..r10 = Hilfsregister der SR-Makros. Der native Stack (rsp) bleibt im Rekompilat unverändert:
;   CALL/RET arbeiten nur auf [r11d]. Die SR-Brücken (x86_int, x86_in/out) erwarten bei [rsp]
;   einen Zeiger auf die Speicherstelle des 32-Bit-Stackzeigers (Typ uint32_t *).
;
; Idee nach der SR-Laufzeitschicht von Albion (games/Albion/SR-Main/x64/functions-asm.asm und
; SR-asm.asm, MIT-Lizenz, (c) Roman Pauer); der Code hier ist eigenständig geschrieben.

%include "asm_call.inc"
%include "asm_pushx.inc"
%include "asm_unwind.inc"

; Windows (win64): Argumente in rcx/rdx, 32 Byte Schattenbereich, rsi/rdi gehören dem Aufgerufenen.
; Die SR-Brücken (asm_int.asm, asm_inout.asm) erwarten dort den Rahmen aus SECTION_PROLOG
; (asm_unwind.inc): rsi, rdi, rbp, rbx, r13 gesichert, 4*8 Byte reserviert, r13 = rsp, und den Zeiger
; auf den 32-Bit-Stackzeiger bei [rsp+FIRST_PARAMETER_OFFSET] (Heimplatz des ersten Arguments).
; bs_run_game und bs_call_guest bauen genau diesen Rahmen.
%ifidn __OUTPUT_FORMAT__, win64
%macro WIN_FRAME_ENTER 0
        push rsi
        push rdi
        push rbp
        push rbx
        push r13
        sub rsp, 4*8
        mov r13, rsp
        mov [rsp+FIRST_PARAMETER_OFFSET], rcx
%endm
%macro WIN_FRAME_LEAVE 0
        mov rcx, [rsp+FIRST_PARAMETER_OFFSET]
        mov [rcx], r11d
        add rsp, 4*8
        pop r13
        pop rbx
        pop rbp
        pop rdi
        pop rsi
        ret
%endm
%endif

extern watcom_init_rtns         ; 0x57490: Watcom __InitRtns (EAX = höchste Priorität)
extern watcom_call_main         ; 0x57440: Stackreserve, ruft main_(argc, argv), danach exit
extern bs_timer_pending         ; uint32_t, != 0: Timer-Interrupt steht aus
extern bs_run_timer             ; void bs_run_timer(void)
extern bs_vm_pending            ; uint32_t, != 0: Port-Aktion zwischen zwei Skriptbefehlen (Schnellspeichern)
extern bs_run_vm_hook           ; void bs_run_vm_hook(void)
extern bs_fatal_unreachable     ; [[noreturn]] void bs_fatal_unreachable(uint32_t id)

global bs_run_game
global bs_call_guest
global SR_CheckTimer
global bs_vm_hook
global bs_call_guest_eax
global SR_fpu_emulator_install

%ifidn __OUTPUT_FORMAT__, elf64
section .note.GNU-stack noalloc noexec nowrite progbits
section .text progbits alloc exec nowrite align=16
%else
section .text code align=16
%endif

; void bs_run_game(uint32_t *esp_slot)
;   Ablauf wie am Ende des Watcom-Startcodes (0x552F2–0x552FE): __InitRtns(0xFF), EBP = 0,
;   dann 0x57440. Schon beim Aufruf von __InitRtns gilt EBP = NO87-Flag (0x55262, inc ebp bei
;   „no87=“): Die FPU-Prüfung 0x59416 installiert sonst den Emulator.
;   Kehrt nur zurück, wenn main_ zurückkehrt, ohne exit aufzurufen; das kommt im Original nicht vor, weil 0x57440 danach exit aufruft (int 21h/4Ch beendet über C++).
align 16
bs_run_game:
%ifidn __OUTPUT_FORMAT__, win64
        WIN_FRAME_ENTER
        mov r11d, [rcx]
        xor ebp, ebp
        mov eax, 0FFh
        CALL watcom_init_rtns
        xor ebp, ebp
        CALL watcom_call_main
        WIN_FRAME_LEAVE
%else
        push rbp
        push rbx
        push r12
        push r13
        push r14
        push r15
        push rdi                        ; [rsp] = esp_slot, rsp ist jetzt 16-Byte-ausgerichtet
        mov r11d, [rdi]

        xor ebp, ebp                    ; NO87-Flag = 0
        mov eax, 0FFh
        CALL watcom_init_rtns
        xor ebp, ebp
        CALL watcom_call_main

        pop rdi
        mov [rdi], r11d
        pop r15
        pop r14
        pop r13
        pop r12
        pop rbx
        pop rbp
        ret
%endif

; void bs_call_guest(uint32_t *esp_slot, uint32_t address)
;   Ruft eine übersetzte Funktion (Original-Adresse = Host-Adresse, z. B. ein Interrupt-Handler
;   aus pm_vector) mit SR-CALL auf dem 32-Bit-Stack des Spiels auf. Darf nur aus C++ gerufen
;   werden, das selbst aus dem Rekompilat kommt (SR_CheckTimer -> bs_run_timer), weil der
;   32-Bit-Stackzeiger aus *esp_slot stammt. x86-Register haben danach beliebige Werte; der
;   Aufrufer (SR_CheckTimer) sichert eax/ecx/edx/esi/edi, ebx/ebp sichert dieser Code.
align 16
bs_call_guest:
%ifidn __OUTPUT_FORMAT__, win64
        WIN_FRAME_ENTER
        mov r11d, [rcx]
        mov r10d, edx
        CALL r10
        WIN_FRAME_LEAVE
%else
        push rbp
        push rbx
        push r12
        push r13
        push r14
        push r15
        push rdi                        ; [rsp] = esp_slot (für x86_int im Handler), ausgerichtet
        mov r11d, [rdi]
        mov r10d, esi
        CALL r10
        pop rdi
        mov [rdi], r11d
        pop r15
        pop r14
        pop r13
        pop r12
        pop rbx
        pop rbp
        ret
%endif

; uint32_t bs_call_guest_eax(uint32_t *esp_slot, uint32_t address, uint32_t eax)
;   Wie bs_call_guest, übergibt EAX (Watcom-Registerkonvention, 1. Argument) und gibt EAX zurück.
align 16
bs_call_guest_eax:
%ifidn __OUTPUT_FORMAT__, win64
        WIN_FRAME_ENTER
        mov r11d, [rcx]
        mov r10d, edx
        mov eax, r8d
        CALL r10
        WIN_FRAME_LEAVE                 ; schreibt r11d zurück, EAX bleibt
%else
        push rbp
        push rbx
        push r12
        push r13
        push r14
        push r15
        push rdi
        mov r11d, [rdi]
        mov r10d, esi
        mov eax, edx
        CALL r10
        pop rdi
        mov [rdi], r11d
        pop r15
        pop r14
        pop r13
        pop r12
        pop rbx
        pop rbp
%endif
        ret

; bs_vm_hook: per instruction_replacements.sci vor dem Holen jedes Skriptbefehls (0x1300E, 0x13045)
;   nativ aufgerufen, Stacklage wie bei SR_CheckTimer. Kostet ohne Auftrag nur einen Vergleich.
align 16
bs_vm_hook:
        pushfq
        cmp dword [rel bs_vm_pending], 0
        jne .run
        popfq
        ret
    .run:
        PUSH32 eax, ecx, edx, esi, edi, ebx, ebp
%ifidn __OUTPUT_FORMAT__, win64
        mov r10, [rsp+2*8+FIRST_PARAMETER_OFFSET]
        mov [r10], r11d
        sub rsp, 4*8
        call bs_run_vm_hook
        add rsp, 4*8
        mov r10, [rsp+2*8+FIRST_PARAMETER_OFFSET]
%else
        mov r10, [rsp+2*8]
        mov [r10], r11d
        call bs_run_vm_hook
        mov r10, [rsp+2*8]
%endif
        mov r11d, [r10]
        POP32 eax, ecx, edx, esi, edi, ebx, ebp
        popfq
        ret

; SR_CheckTimer: von den ACTION-Makros (recomp/x64/macros.inc) mit nativem call aufgerufen,
;   bei Rückwärtssprüngen, Schleifen und Aufrufen. Muss alle x86-Register und Flags erhalten.
;   Native Stacklage beim Eintritt: [rsp] = Rücksprung, [rsp+8] = esp_slot.
;   C++ darf dort rsi/rdi verändern (System V), deshalb werden sie wie eax/ecx/edx gesichert;
;   rbx/rbp/r12–r15 sichert C++ selbst.
align 16
SR_CheckTimer:
        pushfq                          ; cmp verändert die Flags
        cmp dword [rel bs_timer_pending], 0
        jne .run
        popfq
        ret
    .run:
        ; [rsp] = Flags, [rsp+8] = Rücksprung, [rsp+16] = esp_slot
        PUSH32 eax, ecx, edx, esi, edi
%ifidn __OUTPUT_FORMAT__, win64
        ; esp_slot liegt im Rahmen bei [Rahmen+FIRST_PARAMETER_OFFSET]; Rahmen = rsp+16 hier.
        ; C darf rcx/rdx/r8–r11 verändern, rsi/rdi nicht; eax/ecx/edx liegen auf dem Gaststack.
        mov r10, [rsp+2*8+FIRST_PARAMETER_OFFSET]
        mov [r10], r11d
        sub rsp, 4*8                    ; Schattenbereich, rsp bleibt ausgerichtet
        call bs_run_timer
        add rsp, 4*8
        mov r10, [rsp+2*8+FIRST_PARAMETER_OFFSET]
%else
        mov r10, [rsp+2*8]              ; esp_slot
        mov [r10], r11d
        call bs_run_timer               ; rsp ist hier 16-Byte-ausgerichtet
        mov r10, [rsp+2*8]
%endif
        mov r11d, [r10]
        POP32 eax, ecx, edx, esi, edi
        popfq
        ret

; 0x59446 (FPU-Emulator der Runtime) wird nur ohne FPU aufgerufen (Prüfung bei 0x59416). Im Port
;   gibt es immer eine FPU; ein Aufruf ist ein Fehler.
align 16
SR_fpu_emulator_install:
%ifidn __OUTPUT_FORMAT__, win64
        mov ecx, 1                      ; Rahmen hat den Schattenbereich schon
%else
        mov edi, 1
%endif
        call bs_fatal_unreachable
