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
extern bs_hook_dispatch         ; uint32_t bs_hook_dispatch(uint32_t id, Regs *r): 1 = Original überspringen
extern bs_fatal_unreachable     ; [[noreturn]] void bs_fatal_unreachable(uint32_t id)

global bs_run_game
global bs_call_guest
global SR_CheckTimer
global bs_vm_hook
global bs_call_guest_eax
global bs_call_guest_regs
global bs_call_guest_result
global bs_hook_skip
global bs_hook_13170
global bs_hook_1DF30
global bs_hook_28EE0
global bs_hook_27710
global bs_hook_27AA0
global bs_hook_284A0
global bs_hook_27310
global bs_hook_26660
global bs_hook_202E0
global bs_hook_224C0
global bs_hook_22820
global bs_hook_23A40
global bs_hook_23CF0
global bs_hook_27540
global bs_hook_269F0
global bs_hook_21C30
global bs_hook_136E0
global bs_hook_13720
global bs_hook_13840
global bs_hook_14BD0
global bs_hook_14C50
global bs_hook_14C80
global bs_hook_14D20
global bs_hook_14DA0
global bs_hook_15720
global bs_hook_16E50
global bs_hook_16EF0
global bs_hook_16F20
global bs_hook_17C10
global bs_hook_17CA0
global bs_hook_17D00
global bs_hook_17D50
global bs_hook_186C0
global bs_hook_13760
global bs_hook_137D0
global bs_hook_15D30
global bs_hook_168B0
global bs_hook_16A60
global bs_hook_16AD0
global bs_hook_18720
global bs_hook_18750
global bs_hook_18AF0
global bs_hook_18B20
global bs_hook_17310
global bs_hook_17350
global bs_hook_17C60
global bs_hook_28E80
global bs_hook_1BFA0
global bs_hook_15CC0
global bs_hook_135F0
global bs_hook_14DC0
global bs_hook_271B0
global bs_hook_166F0
global bs_hook_16920
global bs_hook_173B0
global bs_hook_16CD0
global bs_hook_158F0
global bs_hook_154E0
global bs_hook_163D0
global bs_hook_16C10
global bs_hook_15FF0
global bs_hook_138A0
global bs_hook_18B50
global bs_hook_1BC20
global bs_hook_15180
global bs_hook_15130
global bs_hook_1DC70
global bs_hook_15DA0
global bs_hook_16180
global bs_hook_1DE10
global bs_hook_1BFD0
global bs_hook_16400
global bs_hook_16E80
global bs_hook_139A0
global bs_hook_23AF0
global bs_hook_157B0
global bs_hook_13BD0
global bs_hook_23820
global bs_hook_23850
global bs_hook_1BAE0
global bs_hook_1BB70
global bs_hook_17DB0
global bs_hook_17E50
global bs_hook_156E0
global bs_hook_16F50
global bs_hook_17ED0
global bs_hook_18270
global bs_hook_182D0
global bs_hook_17E90
global bs_hook_15860
global bs_hook_16B50
global bs_hook_15470
global bs_hook_15400
global bs_hook_15390
global bs_hook_15320
global bs_hook_130C0
global bs_hook_16F60
global bs_hook_17EF0
global bs_hook_17FC0
global bs_hook_183E0
global bs_hook_18090
global bs_hook_18180
global bs_hook_184B0
global bs_hook_18680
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

; void bs_call_guest_regs(uint32_t *esp_slot, uint32_t address, Regs *r)
;   Ruft eine übersetzte Funktion mit allen Registern aus r (eax, ebx, ecx, edx, esi, edi, ebp) auf
;   und legt sie danach in bs_call_guest_result ab. Für den Vergleich mit dem Original (src/ersatz/).
align 16
bs_call_guest_regs:
%ifidn __OUTPUT_FORMAT__, win64
        WIN_FRAME_ENTER
        mov r10d, edx
        mov r11d, [rcx]
        mov r9, r8
%else
        push rbp
        push rbx
        push r12
        push r13
        push r14
        push r15
        sub rsp, 8
        push rdx                        ; [rsp+8] = Regs *
        push rdi                        ; [rsp] = esp_slot
        mov r10d, esi
        mov r11d, [rdi]
        mov r9, rdx
%endif
        mov eax, [r9]
        mov ebx, [r9+4]
        mov ecx, [r9+8]
        mov edx, [r9+12]
        mov esi, [r9+16]
        mov edi, [r9+20]
        mov ebp, [r9+24]
        CALL r10
        ; Ergebnis in die feste Ablage, nicht über einen gesicherten Zeiger: Unter Win64 benutzen
        ; die SR-Hilfsroutinen (z. B. x86_out_dx_al) die Heimplätze [rsp+FIRST_PARAMETER_OFFSET+8…31]
        ; als Zwischenspeicher. Der Aufrufer übernimmt die Ablage sofort nach der Rückkehr.
        lea r9, [rel bs_call_guest_result]
        mov [r9], eax
        mov [r9+4], ebx
        mov [r9+8], ecx
        mov [r9+12], edx
        mov [r9+16], esi
        mov [r9+20], edi
        mov [r9+24], ebp
%ifidn __OUTPUT_FORMAT__, win64
        WIN_FRAME_LEAVE
%else
        pop rdi
        mov [rdi], r11d
        pop rdx
        add rsp, 8
        pop r15
        pop r14
        pop r13
        pop r12
        pop rbx
        pop rbp
        ret
%endif

; Ersatzfunktionen (src/ersatz/, docs/ersatz.md): instruction_replacements.sci setzt an den Anfang der
; Original-Funktion  „call bs_hook_<adr>“, danach „cmp byte [bs_hook_skip], 0“ und bei ≠ 0 ein RET.
; Stacklage beim Eintritt wie bei SR_CheckTimer. Register gehen als Regs an C++ und kommen von dort
; zurück (der Ersatz setzt Ergebnisse direkt in Regs).
%ifidn __OUTPUT_FORMAT__, win64
  %define HOOK_SLOT (8+FIRST_PARAMETER_OFFSET)    ; Abstand des esp_slot-Zeigers zu rsp beim Eintritt
%else
  %define HOOK_SLOT 8
%endif
%macro HOOK 2
align 16
%1:
        push qword %2
        jmp bs_hook_common
%endmacro
HOOK bs_hook_13170, 0x13170
HOOK bs_hook_1DF30, 0x1DF30
HOOK bs_hook_28EE0, 0x28EE0
HOOK bs_hook_27710, 0x27710
HOOK bs_hook_27AA0, 0x27AA0
HOOK bs_hook_284A0, 0x284A0
HOOK bs_hook_27310, 0x27310
HOOK bs_hook_26660, 0x26660
HOOK bs_hook_202E0, 0x202E0
HOOK bs_hook_224C0, 0x224C0
HOOK bs_hook_22820, 0x22820
HOOK bs_hook_23A40, 0x23A40
HOOK bs_hook_23CF0, 0x23CF0
HOOK bs_hook_27540, 0x27540
HOOK bs_hook_269F0, 0x269F0
HOOK bs_hook_21C30, 0x21C30
HOOK bs_hook_136E0, 0x136E0
HOOK bs_hook_13720, 0x13720
HOOK bs_hook_13840, 0x13840
HOOK bs_hook_14BD0, 0x14BD0
HOOK bs_hook_14C50, 0x14C50
HOOK bs_hook_14C80, 0x14C80
HOOK bs_hook_14D20, 0x14D20
HOOK bs_hook_14DA0, 0x14DA0
HOOK bs_hook_15720, 0x15720
HOOK bs_hook_16E50, 0x16E50
HOOK bs_hook_16EF0, 0x16EF0
HOOK bs_hook_16F20, 0x16F20
HOOK bs_hook_17C10, 0x17C10
HOOK bs_hook_17CA0, 0x17CA0
HOOK bs_hook_17D00, 0x17D00
HOOK bs_hook_17D50, 0x17D50
HOOK bs_hook_186C0, 0x186C0
HOOK bs_hook_13760, 0x13760
HOOK bs_hook_137D0, 0x137D0
HOOK bs_hook_15D30, 0x15D30
HOOK bs_hook_168B0, 0x168B0
HOOK bs_hook_16A60, 0x16A60
HOOK bs_hook_16AD0, 0x16AD0
HOOK bs_hook_18720, 0x18720
HOOK bs_hook_18750, 0x18750
HOOK bs_hook_18AF0, 0x18AF0
HOOK bs_hook_18B20, 0x18B20
HOOK bs_hook_17310, 0x17310
HOOK bs_hook_17350, 0x17350
HOOK bs_hook_17C60, 0x17C60
HOOK bs_hook_28E80, 0x28E80
HOOK bs_hook_1BFA0, 0x1BFA0
HOOK bs_hook_15CC0, 0x15CC0
HOOK bs_hook_135F0, 0x135F0
HOOK bs_hook_14DC0, 0x14DC0
HOOK bs_hook_271B0, 0x271B0
HOOK bs_hook_166F0, 0x166F0
HOOK bs_hook_16920, 0x16920
HOOK bs_hook_173B0, 0x173B0
HOOK bs_hook_16CD0, 0x16CD0
HOOK bs_hook_158F0, 0x158F0
HOOK bs_hook_154E0, 0x154E0
HOOK bs_hook_163D0, 0x163D0
HOOK bs_hook_16C10, 0x16C10
HOOK bs_hook_15FF0, 0x15FF0
HOOK bs_hook_138A0, 0x138A0
HOOK bs_hook_18B50, 0x18B50
HOOK bs_hook_1BC20, 0x1BC20
HOOK bs_hook_15180, 0x15180
HOOK bs_hook_15130, 0x15130
HOOK bs_hook_1DC70, 0x1DC70
HOOK bs_hook_15DA0, 0x15DA0
HOOK bs_hook_16180, 0x16180
HOOK bs_hook_1DE10, 0x1DE10
HOOK bs_hook_1BFD0, 0x1BFD0
HOOK bs_hook_16400, 0x16400
HOOK bs_hook_16E80, 0x16E80
HOOK bs_hook_139A0, 0x139A0
HOOK bs_hook_23AF0, 0x23AF0
HOOK bs_hook_157B0, 0x157B0
HOOK bs_hook_13BD0, 0x13BD0
HOOK bs_hook_23820, 0x23820
HOOK bs_hook_23850, 0x23850
HOOK bs_hook_1BAE0, 0x1BAE0
HOOK bs_hook_1BB70, 0x1BB70
HOOK bs_hook_17DB0, 0x17DB0
HOOK bs_hook_17E50, 0x17E50
HOOK bs_hook_156E0, 0x156E0
HOOK bs_hook_16F50, 0x16F50
HOOK bs_hook_17ED0, 0x17ED0
HOOK bs_hook_18270, 0x18270
HOOK bs_hook_182D0, 0x182D0
HOOK bs_hook_17E90, 0x17E90
HOOK bs_hook_15860, 0x15860
HOOK bs_hook_16B50, 0x16B50
HOOK bs_hook_15470, 0x15470
HOOK bs_hook_15400, 0x15400
HOOK bs_hook_15390, 0x15390
HOOK bs_hook_15320, 0x15320
HOOK bs_hook_130C0, 0x130C0
HOOK bs_hook_16F60, 0x16F60
HOOK bs_hook_17EF0, 0x17EF0
HOOK bs_hook_17FC0, 0x17FC0
HOOK bs_hook_183E0, 0x183E0
HOOK bs_hook_18090, 0x18090
HOOK bs_hook_18180, 0x18180
HOOK bs_hook_184B0, 0x184B0
HOOK bs_hook_18680, 0x18680

; Lage: [rsp] = id, [rsp+8] = Rücksprung. Rahmen: 112 Byte (32 Schattenbereich, Regs ab +32).
align 16
bs_hook_common:
        pushfq
        sub rsp, 104
        mov [rsp+32], eax
        mov [rsp+36], ebx
        mov [rsp+40], ecx
        mov [rsp+44], edx
        mov [rsp+48], esi
        mov [rsp+52], edi
        mov [rsp+56], ebp
        mov r10, [rsp+104+16+HOOK_SLOT]   ; esp_slot
        mov [r10], r11d
%ifidn __OUTPUT_FORMAT__, win64
        mov ecx, [rsp+104+8]
        lea rdx, [rsp+32]
%else
        mov edi, [rsp+104+8]
        lea rsi, [rsp+32]
%endif
        call bs_hook_dispatch
        mov [rel bs_hook_skip], al
        mov r10, [rsp+104+16+HOOK_SLOT]
        mov r11d, [r10]
        mov eax, [rsp+32]
        mov ebx, [rsp+36]
        mov ecx, [rsp+40]
        mov edx, [rsp+44]
        mov esi, [rsp+48]
        mov edi, [rsp+52]
        mov ebp, [rsp+56]
        add rsp, 104
        popfq
        add rsp, 8                       ; id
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

section .data
bs_hook_skip: db 0
align 4
bs_call_guest_result: times 7 dd 0       ; Regs nach bs_call_guest_regs
