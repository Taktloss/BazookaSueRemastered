# Phase 0.4 – Statische Rekompilierung: Alternative oder Ergänzung zum Neubau?

Stand: 2026-11-07. Grundlage sind `docs/executable.md` und der Import von `DEMO.EXE` nach Ghidra über
`tools/exe/le2elf.py` (Ablauf: `sh tools/exe/ghidra/import_demo.sh`). Alle Adressen sind lineare
Adressen im ELF (obj1 = 0x10000, obj2 = 0x70000, obj3 = 0x80000). Kennzeichnung: **[B]** = bestätigt
(mit Beleg), **[V]** = Vermutung. Disassembly und Ghidra-Projekt liegen nur lokal unter
`~/dumps/BazookaSue_re/`.

**Kurz:** Statische Rekompilierung ist bei dieser EXE *technisch machbar*: LE, vollständige Fixup-Tabelle,
kein Packer, kein selbstmodifizierender Code gefunden. Als *Ersatz* für den Neubau lohnt sie sich aber
nicht. Knapp zwei Drittel des Codes sind Sound-Bibliothek und Watcom-Runtime. Genau diese Teile müsste man
auch bei einer Rekompilierung von Hand ersetzen. Die eigentliche Engine ist mit ca. 124 KB und 278
Funktionen überschaubar. **Empfehlung: Neubau als Hauptweg, dazu gezielt eine „Orakel“-Ergänzung:
einzelne Original-Funktionen lokal rekompilieren und als Testreferenz nutzen (Option C).** Die
Entscheidung liegt beim Nutzer.

## 1. Befunde aus dem Ghidra-Import (Schritt 2)

### 1.1 Konvertierung und Fixups

| Prüfung | Ergebnis | Beleg |
|---|---|---|
| ELF gegen LE-Rohdaten | 390 274 Byte identisch, 11 978 Byte-Abweichungen, alle an Fixup-Stellen. **0** Abweichungen ohne Fixup | `le2elf_verify.py` |
| Werte an den off32-Stellen | 11 978 von 11 978 = Basis des Zielobjekts + Rohwert. Der Rohwert in der Datei ist immer schon der Zieloffset | `le2elf_verify.py` **[B]** |
| Gegencheck mit rizin 0.7.4 (nativer LE-Loader) | gleiche 11 991 Stellen und gleiche Ziele. Byteweise gleich bis auf die 13 sel16-Stellen: rizin schreibt dort die Objektnummer 3 als Pseudo-Selektor, le2elf lässt 0 stehen | `rizin -c irj`, `p8` je Objekt **[B]** |
| Einsprungpunkt | 0x55074 `JMP 0x550EC` springt 120 Byte über den WATCOM-String. Ziel ist `STI; AND ESP,-4; MOV EBX,ESP; …` (Funktion `entry`) | `LEReport.java` **[B]** |
| Engine-String obj3+0x54 („Black Box Engine v %d.%d“) | 4 Referenzen (0x10021, 0x10039, 0x100C5, 0x100F5), alle in `FUN_00010010` | `LEReport.java` **[B]** |

### 1.2 Code/Daten-Trennung im Codeobjekt (obj1, 330 055 Byte)

| | Byte | Anteil |
|---|---:|---:|
| als Befehle erkannt | 301 150 | 91,2 % |
| als Daten angelegt (Sprungtabellen, Zeiger) | 3 235 | 1,0 % |
| undefiniert | 25 670 | 7,8 % |

- **1173 Funktionen** im Codeobjekt. 70 davon kommen aus Funktionszeigern in obj3, 152 aus
  Immediate-Operanden (`mov reg, offset f`, in 2 Runden). Den Rest findet die Auto-Analyse über Aufrufe **[B]**.
- **Sprungtabellen:** 39 Läufe mit zusammen 691 Einträgen liegen im Code, 520 Codeziele werden nur von dort referenziert
  (Watcom-typisch). Sie werden aus den Fixups erkannt (Heuristik: mindestens 3 off32-Stellen im Abstand 4).
  Der Decompiler meldet nur 4× „Could not recover jumptable“ **[B]**.
- **Fixup-Abdeckung:** 11 625 von 11 978 off32-Stellen (97,1 %) haben in Ghidra eine Referenz aufs Ziel.
  Die restlichen 352 liegen in undefinierten Bereichen **[B]**.
- **Was undefiniert bleibt** (600 Bereiche) **[B]** für die Beispiele, die Zuordnung ist **[V]**:
  - echte Daten im Code, z. B. eine 7-KB-Tabelle ab 0x451AC, eine Tabelle mit `int n; ret`-Stubs ab
    0x57140 (`CD 00 C3 CD 01 C3 …`, vermutlich für Watcoms `int386`) und Gleitkommakonstanten bei 0x5D250;
  - nicht erreichter Code, vor allem Interrupt-Handler, die erst zur Laufzeit eingehängt werden: 0x5DCF5
    beginnt mit `pushad; push ds; push es; push fs; push gs`, 0x2E8F1 lädt per sel16-Fixup DS.
- **Selbstmodifizierender Code:** nicht gefunden. 113 verschiedene Adressen in obj1 werden beschrieben
  (0x2E361–0x55349, 288 Schreibzugriffe auf angelegte Daten, 46 auf undefinierte Bytes). Das sind Variablen
  im Codesegment, keine Befehle. Der einzige Treffer „in einem Befehl“ (0x357A6, `ADD [EAX],AL` = `00 00`)
  ist falsch disassemblierte Datenbytes **[B]**.
- **Decompiler:** alle 1173 Funktionen lassen sich dekompilieren. 236 zeigen Auffälligkeiten, davon
  222 mit `unaff_`-Registern, weil Ghidra keine Watcom-Aufrufkonvention kennt (`docs/toolchain.md` §6.2) **[B]**.

### 1.3 Aufteilung des Codes: Engine, Bibliotheken, Runtime

Die Grenzen folgen aus zwei unabhängigen Merkmalen **[B]**. Die Zuordnung der Bereiche zu Herkünften ist
**[V]**, aber gut gestützt:

1. **Ausrichtung:** Bis 0x2E396 beginnen alle 278 Funktionen auf einer 16-Byte-Grenze, mit Füllbefehlen
   wie `8D 80 00 00 00 00`. Ab 0x2E397 sind es nur noch 92 von 895.
2. **Datenbezüge:** Ab 0x54970 greifen die Funktionen nur noch auf obj3 ≥ 0x90ED8 zu. Davor liegt der
   höchste Bezug bei 0x9032D. Bei Watcom folgen Code- und Datenbeiträge derselben Link-Reihenfolge.

| Bereich | Adressen | Byte | Anteil | Funktionen | Indizien |
|---|---|---:|---:|---:|---|
| **Black Box Engine** (Starbyte) | 0x10000–0x2E396 | 123 799 | 37,5 % | 278 | Skript-Fehlermeldungen (`LOADRAW`, `SET_EXAMINE`, `PLAY_ANIM`, `start_cd_track` …), FLC, IMG. Am Ende das Sound-Setup-Menü (`trxpro.ini`, `\SNDSCAPE.INI`, „ISP 16 emulation type“) |
| **Bibliotheken, überwiegend Sound** (Junglevision Sound Drive, UltraMID) | 0x2E397–0x5496F | 157 145 | 47,6 % | 530 | „FM off“, „Invalid note“, „overflow (Voice stolen)“, `MThd/MTrk`, `SFBANK`, Kartennamen der Konfiguration, `ULTRAMID.INI`, `GF1PATCH110`, `.pat` |
| **Watcom-C-Runtime** (+ DOS/4G-Anbindung) | 0x54970–0x60946 | 49 111 | 14,9 % | 365 | `printf` 0x54ED2 (176 Aufrufer), `exit` 0x54EF5, `memset` 0x55040, `cstart` 0x55074; Strings „Stack Overflow!“, „Floating-point support not loaded“, „RATIONAL DOS/4G“, „ABNORMAL TERMINATION“ |

Hardware- und Systemzugriffe je Bereich (Befehlszählung über alle erkannten Befehle) **[B]**:

| | Engine | Sound/Bibl. | CRT |
|---|---:|---:|---:|
| Port-I/O (`in`/`out`) | 19 | **706** | 3 |
| `int 31h` (DPMI) | 0 | 84 | 16 |
| `int 21h` (DOS) | 0 | 18 | 64 |
| `int 16h` (Tastatur) | 53 | 0 | 0 |
| `cli`/`sti` | 3 | 73 | 5 |
| Segmentregister laden | 4 | 49 | 90 |
| x87-FPU-Befehle | 2 | 20 | 400 |
| indirekte `call`/`jmp` | 5 / 37 | 26 / 9 | 24 / 53 |

Die VESA- und DPMI-Aufrufe aus `executable.md` §3.1 (z. B. 0x2142A) liegen zwar im Engine-Bereich, gehen
aber über Hilfsfunktionen mit `int 31h` aus dem zweiten Bereich. Dieser Bereich enthält also neben dem
Sound auch allgemeine DOS/DPMI-Helfer **[V]**.

Daraus folgt: **Die Engine selbst ist fast hardwarefrei.** Ihre einzigen direkten Zugriffe sind 19 Port-I/O
(vermutlich VGA-Palette/Retrace **[V]**) und 53 × `int 16h`. Hardware, Interrupts und Echtzeitverhalten
stecken in der Sound-Bibliothek und der Runtime.

## 2. Vorbilder

- **M-HT/SR** (Albion, X-Com UFO/TFTD, Warcraft u. a.; geprüft am 2026-11-07 über die GitHub-API).
  Der Rekompilierer „takes an original DOS executable and information about the original executable as an
  input and produces x86 / arm / llasm / x64 assembler version“ (`SR/README.md`). `SR_loader.c` liest
  LE-Header. Für Albion, ebenfalls Watcom + LE, braucht das Projekt **handgepflegte Steuerdateien**:
  `external_procedures.sci` (145 Zeilen, z. B. `__CHK`, `exit`, `fprintf`, Sound durch eigene Funktionen
  ersetzt), `instruction_replacements.sci` (259), `fixup_interpret_as_code.sci` (202),
  `fixup_do_not_interpret_as_code.sci` (16). Dazu kommt eine eigene Laufzeitschicht in C
  (`games/Albion/SR-Main`: DOS, Interrupts, Port-I/O, AIL-Sound, Musik, Timer, Speicher, Konfiguration;
  mindestens 60 Dateien). Der erzeugte Assembler wird nicht verteilt. Jeder Nutzer erzeugt ihn aus seiner
  eigenen EXE.
- **Syndicate Wars Port** (swfans/swars): „created by disassembling the original DOS executable and
  replacing the DOS-specific parts with platform-independent code“. Er „uses original code for parts which
  are not remade yet“. Der Port enthält heute noch Assembler, der C-Neuimplementierungen aufruft, und
  wird schrittweise nach C überführt.

Beide Projekte zeigen: Der Rekompilierer selbst ist der kleinere Teil. Der Aufwand steckt in der
Code/Daten-Klassifikation pro Spiel und vor allem im **Ersatz von Sound, DOS, DPMI und Interrupts**.

## 3. Optionen

### A. Neubau (aktueller Plan)

- **Nutzen:** eigener, lesbarer C++20-Code. Passt zu allen Vorgaben im PLAN: SDL3, Linux/Windows,
  keine EXE-Auszüge im Repo, Komfortfunktionen. Das Verständnis entsteht in Phase 1/2 ohnehin.
- **Aufwand:** Nachzubauen ist im Kern nur der Engine-Bereich: 278 Funktionen, ca. 116 KB
  Funktionskörper, darin Skript-VM, Grafik/Sprites/Ebenen, FLC, Pfade, Dialoge und Savegames. Sound
  wird über SDL3 und einen MIDI-Synth neu gemacht (Entscheidung in Phase 3.6), die CRT entfällt.
- **Risiken:** kleine Verhaltensabweichungen (Timing, Skript-Randfälle, Pfadfindung) fallen erst beim
  Durchspielen auf. Es gibt keinen automatischen Vergleich mit dem Original. Ohne DOSBox-X-Debugger
  (§6.1 in `toolchain.md`) sind Laufzeitbelege schwerer zu bekommen.

### B. Vollständige statische Rekompilierung (SR- bzw. swars-Ansatz)

- **Nutzen:** schnell ein Build, der sich *exakt* wie das Original verhält, solange die Laufzeitschicht
  stimmt. Spiellogik und Skript-VM muss man dafür nicht verstehen.
- **Aufwand:**
  1. Code/Daten-Klassifikation: Die Fixups lösen das größtenteils (97 % Abdeckung). Offen sind ca. 26 KB
     undefinierte Bytes in obj1 und 352 Fixup-Stellen darin. Die Größenordnung entspricht den
     ~220 Einträgen bei Albion.
  2. Ersatz des Sound-Bereichs (157 KB, 706 Port-I/O, 73 `cli`/`sti`, IRQ-Handler). Entweder emuliert man
     Sound-Blaster/OPL/GUS auf Portebene (das wäre ein Emulator im Port, ausgeschlossen) oder man ersetzt die
     Bibliothek an ihrer API-Grenze zur Engine. Dafür muss man diese Grenze erst finden und verstehen.
  3. Ersatz der Runtime-Teile mit Systembezug (Datei-I/O über `int 21h`, DPMI, VESA, Maus `int 33h`,
     Tastatur `int 16h`, MSCDEX/CD-Audio, `int 2Fh`) und der 13 Selektor-Ladestellen, dazu des 16-Bit-
     Objekts 2 (`int 1Fh`/`iret`-Stubs).
  4. Eigener Rekompilierer oder Anpassung von SR (Konfigurationsformat, Watcom-Eigenheiten). Für
     Windows/64 Bit über SRs llasm/x64-Ausgabe oder einen x86-32-Build.
- **Risiken und Konflikte mit dem PLAN:**
  - Das Rekompilat *ist* der Original-Code in anderer Form. Es darf nicht ins Repo
    („keine Disassembly-Dumps“) und müsste wie bei SR beim Nutzer aus seiner EXE erzeugt werden.
    „Der Port ist eigener Code“ wäre damit nicht erfüllt.
  - Komfortfunktionen (Skalierung, Savegame-Slots, Hotspots) und Fehlerbehebungen müssten in
    Maschinencode-Semantik eingebaut werden. Das ist mühsam und fehleranfällig.
  - Der Wartungsaufwand bleibt hoch, solange nicht alles nach C überführt ist. Das Beispiel swars zeigt,
    wie lange diese Übergangsphase dauern kann.
  - Der Aufwand wird nicht kleiner, er verschiebt sich nur: Gerade die Punkte 2 und 3, also die Teile
    außerhalb der Engine, sind der schwierige Teil. Sie müssen in jedem Fall neu geschrieben werden.

### C. Hybrid: Rekompilat bzw. Decompilat als Referenz- und Testorakel

Nicht das ganze Spiel rekompilieren, sondern **einzelne, möglichst hardwarefreie Original-Funktionen**
lokal (außerhalb des Repos) übersetzen und gegen den Port testen:

- Kandidaten: Dekompressoren und Bildlader (Phase 1, z. B. IMG/PIC/LEV/MAU/SIZ), die Prüfsumme von
  Skripten und Savegames, der Befehls-Dispatcher bzw. Einzelbefehle der Skript-VM, die Pfadfindung
  (Phase 2). Diese Funktionen liegen im Engine-Bereich, der kaum Hardwarezugriffe hat (§1.3).
- Technik: Aus dem Ghidra-Decompilat (nach Einrichten von `__watcall`) oder mit einer kleinen
  Übersetzung der Befehle pro Funktion entsteht ein lokales Test-Harness. Es ruft die Original-Funktion
  und die Port-Funktion mit denselben Eingaben auf, und zwar über *alle* Spieldaten (passt zur Vorgabe
  aus Phase 1, jedes Tool gegen den kompletten Datenbestand zu testen). Im Repo liegen nur das
  Harness-Gerüst und Scripts, keine Original-Code-Auszüge.
- **Nutzen:** automatischer Gleichheitsnachweis genau dort, wo Neubau-Fehler schwer zu sehen sind.
  Ersetzt teilweise den fehlenden DOSBox-X-Debugger.
- **Aufwand:** klein bis mittel, pro Funktion. Keine Laufzeitschicht für Sound, DOS oder IRQ nötig.
- **Risiko:** Decompilat-Fehler (falsche Konvention, Jump-Tables) können zu falschen „Orakeln“ führen.
  Jedes Orakel muss deshalb erst an bekannten Ausgaben geprüft werden, etwa an einem Screenshot aus
  DOSBox-X.

## 4. Empfehlung

**Neubau (A) als Hauptweg, ergänzt um Option C nach Bedarf. Keine vollständige Rekompilierung (B).**

Begründung mit Zahlen: Die Engine macht nur 37,5 % des Codes aus (278 Funktionen) und ist fast
hardwarefrei. 62,5 % entfallen auf Sound-Bibliothek und Runtime mit 706 Port-I/O, 100 × `int 31h` und
82 × `int 21h`. Diese Teile müssten auch bei einer Rekompilierung ersetzt werden, und ihre Schnittstellen
zur Engine müsste man ebenfalls verstehen. Gegenüber dem Neubau spart B also vor allem das Verstehen
der Engine-Logik ein. Dieses Verständnis braucht Phase 2 aber ohnehin (Skript-VM, Savegames, Dialoge).
Gleichzeitig verstößt B gegen die Vorgabe „eigener Code“.

Zur Entscheidung durch den Nutzer:

1. Bestätigung: Neubau bleibt Hauptweg, B wird nicht verfolgt.
2. Soll Option C eingeplant werden, zuerst für die Bildformate in Phase 1? Dafür ist vorher eine
   `__watcall`-Konvention in Ghidra nötig.
3. Ob DOSBox-X mit Debugger selbst gebaut werden soll (neue Build-Abhängigkeiten, `toolchain.md` §6.1).
   Das wäre die zweite Orakelquelle neben C.

## 5. Offene Punkte

- Die Grenzen in §1.3 beruhen auf Ausrichtung und Datenbezügen. Mit FLIRT/FID-Signaturen der passenden
  Watcom-10.x-Bibliothek ließen sie sich genau bestimmen (auch die Watcom-Version, `executable.md` §8.5).
- Die API-Grenze zwischen Engine und Sound-Bibliothek ist noch nicht ermittelt. Für jeden Weg wichtig
  (Phase 2/3.6).
- 352 Fixup-Stellen bzw. ca. 26 KB in obj1 sind noch nicht klassifiziert. Ghidras „Aggressive Instruction
  Finder“ wurde nicht eingesetzt.

## 6. Entscheidung und Machbarkeitstest mit SR (2026-11-07)

**Entscheidung des Nutzers:** vollständige statische Rekompilierung, später Funktionen schrittweise durch
eigenen Code ersetzen (swars-Modell). Der Nutzer bringt seine Originaldateien einschließlich `DEMO.EXE`
selbst mit (siehe `decisions.md`).

**Test mit SR** (M-HT/SR, Commit ac690dd vom 2026-08-27, MIT-Lizenz laut README; geklont nach `~/src/SR`,
gebaut mit gcc 16 ohne scons, je eine Variante pro Ausgabetyp unter `~/src/SR-build-{ORIG,X64,LLASM}`;
alle Ausgaben unter `~/dumps/BazookaSue_re/sr/`, nicht im Repo):

| Lauf | Ergebnis | Beleg |
|---|---|---|
| `OUT_ORIG` (nur Laden + Disassembly + Fixups) | **läuft durch**: „Sections in file: 3“, Exit 0, in 0,13 s | `orig/err.log` **[B]** |
| `OUT_X64` ohne spielspezifische `.sci`-Dateien | Abbruch in „Full disassembly“: `Error: output not found - 0 - 0x46049` (Objekt 1 + 0x46049, im Watcom-Runtime-Bereich laut §1.3), Exit 6 | `x64/err.log` **[B]** |
| `--list_invalid_code_fixups` | 1375 Fixup-Ziele, die SR noch nicht als Code einordnen kann | `x64/invalid_fixups.txt` **[B]** |

Bewertung:

- **SR kann `DEMO.EXE` laden und verarbeiten** (LE-Loader, Fixups) **[B]**. Für eine vollständige
  Übersetzung fehlen, wie erwartet, die spielspezifischen Steuerdateien. Bei Albion sind das 861 Zeilen
  in 8 `.sci`-Dateien: Code/Daten-Klassifikation der Fixups, externe Prozeduren (Runtime- und
  Sound-Funktionen, die durch eigene ersetzt werden), Befehlsersetzungen (z. B. VESA-Aufrufe), `noret`-
  und 16-Bit-Bereiche **[B]**. Diese Dateien sind eigene Arbeit und gehören ins Repo.
- **Ausgabe-Backends:** `x64` (NASM-Assembler → ELF64/Win64; braucht **NASM**, das nicht installiert
  ist) oder `llasm` (eigenes Zwischenformat → LLVM-IR → mit dem vorhandenen Clang 22 übersetzbar). Beide
  laufen auf Linux und Windows x64 **[B]** (README).
- **Laufzeitschicht:** Bei Albion schreibt SR sie in C mit SDL2 + SDL_mixer (`games/Albion/SR-Main`,
  ca. 80 Dateien) **[B]**. Für uns wird sie eigenständig in C++20 mit SDL3 geschrieben (PLAN-Vorgabe). Die
  MIT-lizenzierte Albion-Schicht dient dabei als Vorlage für bewährte Lösungen (32-Bit-Zeiger im
  x64-Prozess, DOS/DPMI-Emulation auf Funktionsebene), mit Quellenangabe.
- **Fazit: SR ist als Rekompilierer geeignet.** Ein eigener Rekompilierer ist nicht nötig. Nächster Schritt
  ist das Erstellen der `.sci`-Dateien, angefangen bei der Watcom-Runtime (Ersatz per
  `external_procedures.sci`).

Offene Entscheidungen: Backend `x64` (NASM nachinstallieren) oder `llasm` (keine neuen Pakete). Und SR als
Git-Submodul im Repo oder nur als dokumentierte externe Build-Abhängigkeit.
