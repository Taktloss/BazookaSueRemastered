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

extern watcom_init_rtns         ; 0x57490: Watcom __InitRtns (EAX = höchste Priorität)
extern watcom_call_main         ; 0x57440: Stackreserve, ruft main_(argc, argv), danach exit
extern bs_timer_pending         ; uint32_t, != 0: Timer-Interrupt steht aus
extern bs_run_timer             ; void bs_run_timer(void)
extern bs_fatal_unreachable     ; [[noreturn]] void bs_fatal_unreachable(uint32_t id)

global bs_run_game
global bs_call_guest
global SR_CheckTimer
global SR_fpu_emulator_install

section .note.GNU-stack noalloc noexec nowrite progbits
section .text progbits alloc exec nowrite align=16

; void bs_run_game(uint32_t *esp_slot)
;   Ablauf wie am Ende des Watcom-Startcodes (0x552F2–0x552FE): __InitRtns(0xFF), EBP = 0,
;   dann 0x57440. Schon beim Aufruf von __InitRtns gilt EBP = NO87-Flag (0x55262, inc ebp bei
;   „no87=“): Die FPU-Prüfung 0x59416 installiert sonst den Emulator.
;   Kehrt nur zurück, wenn main_ zurückkehrt, ohne exit aufzurufen; das kommt im Original nicht vor, weil 0x57440 danach exit aufruft (int 21h/4Ch beendet über C++).
align 16
bs_run_game:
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

; void bs_call_guest(uint32_t *esp_slot, uint32_t address)
;   Ruft eine übersetzte Funktion (Original-Adresse = Host-Adresse, z. B. ein Interrupt-Handler
;   aus pm_vector) mit SR-CALL auf dem 32-Bit-Stack des Spiels auf. Darf nur aus C++ gerufen
;   werden, das selbst aus dem Rekompilat kommt (SR_CheckTimer -> bs_run_timer), weil der
;   32-Bit-Stackzeiger aus *esp_slot stammt. x86-Register haben danach beliebige Werte; der
;   Aufrufer (SR_CheckTimer) sichert eax/ecx/edx/esi/edi, ebx/ebp sichert dieser Code.
align 16
bs_call_guest:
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
        mov r10, [rsp+2*8]              ; esp_slot
        mov [r10], r11d
        call bs_run_timer               ; rsp ist hier 16-Byte-ausgerichtet
        mov r10, [rsp+2*8]
        mov r11d, [r10]
        POP32 eax, ecx, edx, esi, edi
        popfq
        ret

; 0x59446 (FPU-Emulator der Runtime) wird nur ohne FPU aufgerufen (Prüfung bei 0x59416). Im Port
;   gibt es immer eine FPU; ein Aufruf ist ein Fehler.
align 16
SR_fpu_emulator_install:
        mov edi, 1
        call bs_fatal_unreachable
