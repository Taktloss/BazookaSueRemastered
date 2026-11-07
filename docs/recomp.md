# Rekompilierung mit SR (Phase 1.2 und 1.3)

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Werkzeug: SR (M-HT) als Submodul `external/SR`, Commit `ac690dd`, Backend x64.

## 1. Ablauf

```sh
recomp/build-x64.sh <Pfad zu DEMO.EXE> [--nur-sr]
```

1. Baut `SR.exe` mit `OUTPUT_TYPE = OUT_X64` aus einer Kopie des Submoduls nach `build/sr-tool-x64/`.
   Das Submodul bleibt unverändert. Neu gebaut wird nur, wenn sich der Submodul-Commit ändert.
2. Kopiert `recomp/SR.cfg` und `recomp/x64/*.sci` nach `build/recomp/`. Dabei füllt
   `recomp/expand_sci.py` die Platzhalter `{DATA:loc_A-loc_B}` aus der EXE des Nutzers (§3.3).
3. Ruft SR auf. Das Ergebnis `DEMO.asm` + `seg01.inc` … `seg03.inc` bleibt unter `build/` und wird
   nie eingecheckt.
4. `recomp/compact_source.py` fasst gleiche `db`-Zeilen zusammen. Danach assembliert NASM
   (`-felf64 -O1`). Die Include-Reihenfolge ist: Ausgabe, `recomp/x64/` (eigene `misc.inc`, `macros.inc`,
   `extern.inc`), `external/SR/SR/x64-support/` (allgemeine SR-Makros). Zu weite kurze Sprünge
   wandelt `repair_short_jumps.py` aus `SR-games/Albion` um, bis NASM fehlerfrei durchläuft.
   Ergebnis: `build/recomp/DEMO.o`.

Prüfwerkzeuge (`tools/recomp/`):
- `sr_coverage.py` zählt, welche Ghidra-Funktionen SR als Code übersetzt hat.
- `classify_fixups.py` ordnet die von SR nicht eingeordneten Fixup-Ziele vor (§3.2).

## 2. Ergebnis **[B]**

SR läuft ohne Fehler und ohne Warnungen durch. Abdeckung nach `sr_coverage.py`:

| Bereich | übersetzt / Ghidra-Funktionen |
|---|---:|
| Engine | **264 / 264** |
| Setup (Sound-Dialog) | 14 / 14 |
| Bibliotheken | 474 / 537 |
| Watcom-Runtime | 339 / 358 |
| gesamt | 1091 / 1173 |

Die 82 nicht übersetzten Funktionen werden von übersetztem Code nie erreicht (Aufrufgraph aus Ghidra
plus Fixups):
- 50 ohne Aufrufer und ohne Fixup: ungenutzter Bibliothekscode **[V]**. Sie werden als `db` ausgegeben
  und bleiben so byte-gleich.
- 23 nur über Fixups erreicht, die bewusst als Daten eingeordnet sind: Adressbereiche zum Sperren von
  Speicher, Tabellen (§3.2).
- 10, die nur von toten Funktionen aufgerufen werden: Watcom-Startcode ab 0x57440 (entfällt, siehe
  §3.1), FPU-Emulator.
- 0x59446 (FPU-Emulator installieren) ist absichtlich extern (§3.4). 0x5FC30 ist nur über den
  ersetzten Tabellentrick erreichbar (§3.3).

## 3. Steuerdateien (`recomp/x64/`)

### 3.1 `global_aliases.sci`: Einstieg `main_`

Im x64-Modus wertet SR die Einsprungstelle der EXE nicht aus **[B]**: `SR_basic.c`, der EIP wird nur
für `OUT_ORIG`/`OUT_DOS` eingetragen. Wie bei Albion ruft die Laufzeitschicht direkt `main_`
(0x10010) auf. Der Watcom-Startcode entfällt, seine Aufgaben übernimmt die Laufzeitschicht
(Phase 2): Heap, Argumente, FPU-Init, Interrupt-Vektoren.
Beleg für `main`: Der Startcode ruft bei 0x57480 `call 0x10010` mit `argc`/`argv` aus
`[0xAD414]`/`[0xAD418]` auf **[B]**.

### 3.2 `fixup_interpret_as_code.sci` / `fixup_do_not_interpret_as_code.sci`

SR legt bei Fixups von Code nach Code nur dann eine Einsprungstelle an, wenn sie aus einer
Sprungtabelle stammen **[B]** (`SR_basic.c`). 366 Ziele blieben offen. Vorsortiert hat sie
`classify_fixups.py`: Ein Speicheroperand bedeutet Daten. Ein Direktwert mit einem Ziel, das laut Ghidra
ein Befehlsanfang ist, bedeutet Code. Danach habe ich von Hand korrigiert, Beleg jeweils Disassembly:

| Ziel(e) | Einordnung | Grund |
|---|---|---|
| 0x5DCF5, 0x5DD8A | Code | DOS/4GW-Handler (Strg+C, kritischer Fehler), gesetzt per `int 21h`/`AX=2502`. Ghidra hatte sie nicht als Code erkannt |
| 0x604A3 | Code | Funktion, deren Adresse verglichen wird |
| 0x5A9FC, 0x5ABC4, 0x5AC00 | Code | per `lea` gebildete Funktionszeiger (Handler bzw. gespeicherte Rückrufe) |
| 0x44B9C, 0x4519C | Daten | Zeiger auf eine Tabelle, die byteweise gelesen wird. Ghidra hatte sie als Code zerlegt |
| 0x550E8 | Daten | Watcom-Copyright-Text |
| 0x5CBD6, 0x5CFD2, 0x5CFF0, 0x5D246 | Daten | `long double`-Koeffiziententabellen der Mathe-Runtime (per `lea` adressiert) |
| 0x34399, 0x39860, 0x3E7C4, 0x44761, 0x44B70, 0x46DAE, 0x46E0D, 0x4938C, 0x4A180, 0x4AE14, 0x4B358, 0x4B510, 0x4B874, 0x5493E, 0x55340 | Daten | Grenzen von Adressbereichen: `mov edi, Ende / sub edi, Anfang` bzw. `mov edx, Anfang / mov eax, Ende / sub eax, edx`, danach Speicher sperren (DPMI) |
| 0x70000 … 0x70087 (10 Ziele) | Daten | obj2: 16-Bit-Real-Mode-Helfer (`int 1Fh`/`iret`), im Port nie ausgeführt |

Stand: 142 Code, 224 Daten (366 Ziele).

### 3.3 `instruction_replacements.sci`

Im x64-Modus gibt SR Ersatzbefehle unverändert als x64-Assembler aus **[B]** (Vergleich der Albion-
Dateien `x86/` ↔ `x64/`). Die Flags sind echte x64-Flags. Stack und Aufrufe laufen über SR-Makros
(`PUSH32`/`POP32`, `CALL`, `RET`, Stackzeiger `r11d`). `r8`/`r9` nutzt SR nur innerhalb seiner Makros als
Hilfsregister **[B]** (`asm_call.inc`, `asm_pushx.inc` von Albion).

| Gruppe | Anzahl | Ersatz | Grund |
|---|---:|---|---|
| `test ax, 0CF89h` als Sprungtrick | 3 | `jmp` hinter den Befehl | Sprungziel mitten im Befehl (Watcom-Runtime, `strstr`-artige Routinen) |
| `jecxz` | 3 | `jecxz` nativ | SR-x64 kennt `jecxz` nicht |
| `jno` | 18 | `jno` nativ | Soundmischer: Begrenzung bei 16-Bit-Überlauf. SR-x64 kennt `jno` nicht |
| `popfw` | 20 | Makro `POPFW` | SR-x64 kennt nur `popfd` |
| `mov ax, SEL` (sel16-Fixup) | 13 | `mov ax, ds` | Selektor des Datensegments, im flachen Modell ohne Bedeutung |
| ISR: `pushfd` + `call far [alt]` | 4 | entfällt | Weiterleitung an den alten Handler übernimmt die Laufzeitschicht **[V]** |
| ISR: `iretd` | 11 | `RET` | Die Laufzeitschicht ruft Handler als normale Funktionen auf **[V]**. Drei Handler haben dahinter Daten (Zähler, DMA-Port-Tabelle), die per Platzhalter mit ausgegeben werden |
| `lsl eax, eax` | 2 | `mov eax, 0FFFFFFFEh` | Limit des Datensegments; flaches Modell ergibt 4 GiB **[V]**, prüfen, wenn die Runtime-Speicherverwaltung ersetzt wird |
| `ftst` | 2 | `ftst` nativ | SR-x64 kennt `ftst` nicht |
| `aam 0Ah` | 2 | Division über `r8`/`r9` | gibt es im 64-Bit-Modus nicht (Zahl → Text in der Runtime) |
| `call` + Tabelle (0x5FB7B) | 1 | `mov edi, Tabelle` + `RET` | Der Aufgerufene (`pop edi; ret`) liefert die Adresse der Tabelle hinter dem `call` |

Platzhalter `{DATA:loc_A-loc_B}`: SR legt hinter jedem Ersatz eine neue Einsprungstelle an **[B]**
(`SR_full.c`, `SR_disassemble_replace_instructions`). Folgen Daten, muss der Ersatz sie mit abdecken.
Die Bytes stammen aus der EXE und werden erst beim Build eingesetzt. So bleiben sie aus dem Repo.

### 3.4 `external_procedures.sci`

Bisher nur `0x59446 → SR_fpu_emulator_install`: FPU-Emulator der Runtime (`smsw`, `sidt`). Er wird nur
ohne FPU aufgerufen und ist im Port nie nötig. Die Liste wächst in Phase 2/3, wenn Runtime und
Sound-API durch eigene Funktionen ersetzt werden.

## 4. Assemblieren (Phase 1.3) **[B]**

Durchlauf am 2026-11-07: SR ohne Fehler und Warnungen, NASM fehlerfrei im 3. Durchlauf (zwei Runden
Sprungreparatur, 745 kurze Sprünge im ersten Durchlauf). Gesamtzeit unter 1 s ohne SR-Neubau.

| Abschnitt | Größe | entspricht |
|---|---:|---|
| `cseg01` | 584 536 Byte | obj1 (Code, x64 übersetzt, original 330 055 Byte) |
| `cseg02` | 138 Byte | obj2 (16-Bit-Helfer, als Daten) |
| `dseg03` | 251 712 Byte | obj3 (Daten, = vsize 0x3D740) |

Exportiert: `main_` (Einstieg), `stack_start`. Probeweise gelinkt mit Platzhaltern
(`gcc -no-pie`): keine Fehler, keine Relocation-Überläufe.

### 4.1 Schnittstelle zur Laufzeitschicht

Der übersetzte Code braucht nur diese externen Symbole (`nm -u DEMO.o`):

| Symbol | Herkunft | Aufgabe in Phase 2 |
|---|---|---|
| `x86_int` | SR (`asm_int.inc`) | alle Software-Interrupts: DOS `int 21h`, DPMI `int 31h`, Maus `int 33h`, `int 2Fh` (MSCDEX) … |
| `x86_in_al_dx`, `x86_in_al_imm`, `x86_in_ax_dx` | SR (`asm_inout.inc`) | Port-Eingabe (Soundkarte, PIC, VGA-Status) |
| `x86_out_dx_al`, `x86_out_dx_ax`, `x86_out_imm_al` | SR (`asm_inout.inc`) | Port-Ausgabe |
| `X86_InterruptFlag` | SR (`asm_xti.inc`) | `cli`/`sti` |
| `SR_CheckTimer` | `recomp/x64/macros.inc` | an Rückwärtssprüngen und Aufrufen: Timer-Ereignisse weitergeben |
| `SR_fpu_emulator_install` | `external_procedures.sci` | nie aufgerufen (FPU vorhanden), Stub |

Ersatzbefehle für NASM (zusätzlich zu §3.3):
- `test ax`-Trick in je zwei Zeilen: Sprung + übersprungener Befehl mit Marke dahinter, weil SR für
  Adressen ohne Verweis keine Marke anlegt und Sprungziele auch in ersetzte Bereiche verfolgt **[B]**
  (Fehler `output not found` beim 4-Byte-Ersatz).
- 0x2517B (Engine): `add ah, [esp+248h]`. `ah` ist zusammen mit der `r11d`-Adressierung (REX) nicht
  kodierbar, deshalb Addition über `r8w`.
- 4 × `mov cr0` in der FPU-Initialisierung der Runtime: Lesen ergibt 0, Schreiben entfällt.

## 5. Offene Punkte

- **Interrupt-Handler:** Welche Handler die Laufzeitschicht wann aufruft (Timer, Tastatur, Sound-IRQ, DMA),
  und ob die Stackumschaltung in den Handlern (`lss esp`) unter SR korrekt läuft. Gehört zu Phase 2.
- **Speicherverwaltung der Runtime** (`lsl`, Heap-Wachstum): ersetzen oder mit festem Heap betreiben.
- `INTRO/DEMO.EXE` ist eine **andere** EXE (504 335 statt 519 547 Byte). Sie braucht eigene Steuerdateien
  (Meilenstein „Intro“).
