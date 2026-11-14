;; Bazooka Sue – Makros, die SR an Sprüngen und Aufrufen einsetzt (x64).
;; Wie bei den SR-Spielen (Albion, Warcraft): An Rückwärtssprüngen und Aufrufen ruft der Code
;; SR_CheckTimer auf. Dort gibt die Laufzeitschicht anstehende Timer-Interrupts an die Handler weiter
;; (Ersatz für echte IRQs) [V: Umsetzung folgt in Phase 2].
%macro ACTION_UNCONDITIONAL_SHORT_JUMP_BACKWARD 0
    call SR_CheckTimer
%endmacro
%macro ACTION_UNCONDITIONAL_SHORT_JUMP_FORWARD 0
%endmacro
%macro ACTION_UNCONDITIONAL_JUMP 0
    call SR_CheckTimer
%endmacro
%macro ACTION_LOOP_BACKWARD 0
    call SR_CheckTimer
%endmacro
%macro ACTION_LOOP_FORWARD 0
%endmacro
%macro ACTION_CONDITIONAL_JUMP_BACKWARD 0
    call SR_CheckTimer
%endmacro
%macro ACTION_CONDITIONAL_JUMP_FORWARD 0
%endmacro
%macro ACTION_CALL 0
    call SR_CheckTimer
%endmacro

;; Port: erste Anweisung einer gehakten Funktion, die ein Komma enthält (das .sci-Format trennt mit Komma)
%macro BS_FIRST_17E50 0
    xor ah, ah
%endmacro
%macro BS_FIRST_16F50 0
    mov eax, [loc_A6868]
%endmacro
%macro BS_FIRST_17ED0 0
    mov al, [loc_8681D]
%endmacro
