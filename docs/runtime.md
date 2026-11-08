# Laufzeitschicht (Phase 2)

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Eigener Code in C++20 mit SDL3 unter `src/`, dazu zwei NASM-Dateien. Ideen stammen aus der
SR-Laufzeitschicht von Albion (MIT, Roman Pauer); Code ist nicht übernommen. Unverändert aus dem
Submodul eingebunden sind nur die allgemeinen SR-Brücken `asm_int.asm` und `asm_inout.asm`.

## 1. Bauen und starten

```sh
git submodule update --init
cmake -B build -DBS_DEMO_EXE=<eigene DEMO.EXE> -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
build/bazookasue <Spielverzeichnis> [--save <Verzeichnis>] [--keys <Tasten>] [-- <Argumente>]
```

- **Spielverzeichnis:** die Originaldaten (`CODE`, `DAT`, `FLC/`, `WAV/` …), z. B. die entpackte CD.
  Der Port schreibt dort nie hinein.
- **`--save`:** Verzeichnis für alles, was das Spiel schreibt. Standard ist der SDL-Pref-Pfad
  (unter Linux `~/.local/share/BazookaSueRemastered/BazookaSue/`).
- **`--keys`:** Tasten, die das Spiel zuerst bekommt. Das ist eine Übergangslösung, bis die
  SDL-Eingabe steht. Danach liest der Port blockierend von stdin.
- **Ohne Spielverzeichnis** erscheint das Startmenü (docs/launcher.md).
- **Windows (Cross-Build mit MinGW-w64):**
  `cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DBS_DEMO_EXE=<DEMO.EXE>`, danach
  `SDL3.dll` aus `/usr/x86_64-w64-mingw32/sys-root/mingw/bin/` neben `bazookasue.exe` legen. Test
  unter Wine: Pfade als `Z:/…`.
- **`BS_TRACE=int,dos,dpmi,port,mem`** (oder `all`): Protokoll auf stderr.
- Nicht umgesetzte Funktionen brechen mit Registern und Rücksprungadresse ab. Die Adresse liegt im
  Rekompilat; `gdb` und `nm -n build/bazookasue` zeigen sie als `loc_XXXXX` (= Original-Adresse).

## 2. Aufbau

| Pfad | Aufgabe |
|---|---|
| `src/main.cpp` | Kommandozeile, Reihenfolge der Initialisierung |
| `src/runtime/bridge.asm` | C++ → Rekompilat (`bs_run_game`), `SR_CheckTimer`, `SR_fpu_emulator_install` |
| `src/runtime/int_stubs.asm` | Ersatz der Watcom-Tabelle `int n; ret` (`docs/recomp.md` §3.3) |
| `src/runtime/game_state.*` | Variablen des Watcom-Startcodes, Start, `exit` |
| `src/runtime/memory.*` | Speicher unter 4 GiB, obj3-Zugriff, DOS-Speicher |
| `src/runtime/interrupts.*` | `X86_InterruptProcedure`: Verteilung der Software-Interrupts, `int 16h`, `int 2Fh` |
| `src/runtime/realmode.*` | Real-Mode-Interrupts über DPMI 0300h (VESA, DOS, Multiplex/MSCDEX) |
| `src/runtime/cpu.h` | Registersatz von `x86_int`, DPMI-Registerstruktur |
| `src/dos/int21.cpp` | DOS `int 21h` |
| `src/dos/dpmi.cpp` | DPMI `int 31h` |
| `src/dos/vfs.*` | DOS-Pfade → Host-Dateien |
| `src/dos/install.*` | Ersatz für `INSTALL.EXE`: `sue.cfg`, `jvsound.cfg` |
| `src/cdaudio/mscdex.*` | MSCDEX-Gerätebefehle (noch ohne Wiedergabe) |
| `src/input/keyboard.*` | Tastatur `int 16h` aus SDL-Ereignissen (`docs/input.md`) |
| `src/input/mouse.*` | Maus `int 33h` aus SDL-Ereignissen |
| `src/input/script.*` | Eingabe-Script zum Testen (`BS_INPUT`) |
| `src/cdaudio/player.*` | CD-Audio aus Rohabbild/WAV über SDL3 (`docs/cdaudio.md`) |
| `src/gfx/vesa.*`, `vga.*`, `display.*` | VESA, VGA-Ports, SDL3-Fenster (`docs/gfx.md`) |
| `src/runtime/timer.cpp`, `src/platform/pit.*` | PIT, Taktquelle, Aufruf der Timer-Handler (`docs/timer.md`) |
| `src/platform/ports.cpp` | Port-Ein-/Ausgabe (ohne Hardware, protokolliert) |
| `src/platform/log.*` | Protokoll |

Noch leer, laut PLAN folgt: `audio/`.

## 3. Speicher und Start

**Speicher.** Das Spiel rechnet mit flachen 32-Bit-Adressen (DS-Basis 0). Im Port ist eine lineare
Adresse gleich der Host-Adresse. Deshalb liegt alles, was das Spiel sieht, unter 4 GiB:
- Code und Daten des Rekompilats: Link ohne PIE bzw. ohne ASLR (Linux ab 0x400000, Windows ab 0x10000).
- Heap (DPMI 0501h): je Block ein `mmap(MAP_32BIT)`, unter Windows `VirtualAlloc` in einer freien
  Lücke unter 4 GiB (`platform/vmem.cpp`).
- DOS-Speicher (DPMI 0100h, Puffer für 0300h): fester Bereich 0x20000–0x9FFFF. Das Spiel braucht
  dort nur wenige hundert Byte [B] (Trace `mem`, Intro + Spiel).
- VGA-Fenster 0xA0000–0xAFFFF: Linux blendet die jeweilige Bank des Bildspeichers ein (memfd).

**Windows.** Den Bereich unter 1 MiB belegt Windows/Wine vor `main` mit Stack, Heaps und
NLS-Tabellen [B] (VirtualQuery unter Wine 11.21 Staging). Deshalb reserviert das Programmabbild ihn selbst:
Abschnitt `.dosmem` fest bei 0x11000–0x110FFF (`--section-start`), Programmkopf bei 0x10000, Code ab
0x111000. Das VGA-Fenster liegt damit im Abbild und lässt sich nicht als Ansicht einblenden; der
Bankwechsel kopiert stattdessen 64 KiB hin und zurück, vor dem Anzeigen wird das Fenster
zurückgeschrieben (`vmem::Shared::sync`). Ob echtes Windows ein Abbild bei 0x10000 lädt, ist **[V]**
(unter Wine ja).

**Register und Stack.** Das Rekompilat führt EAX…EDI in den gleichnamigen Registern und den
32-Bit-Stackzeiger in `r11d`. Der Stack ist der Original-Stack in obj3 (`stack_start` = 0xBD740).
`rsp` bleibt im Rekompilat unverändert; bei `[rsp]` liegt der Zeiger auf die Speicherstelle von
`r11d`, die `x86_int` und `SR_CheckTimer` brauchen **[B]** (`asm_int.asm`).

**Start.** `bs_run_game` bildet das Ende des Watcom-Startcodes nach (0x552F2–0x552FE) **[B]**:
1. `EBP = 0`. Das ist das NO87-Flag, das die FPU-Prüfung 0x59416 auswertet. Mit EBP ≠ 0 installiert
   sie den FPU-Emulator.
2. `__InitRtns(0xFF)` (0x57490): Heap, Umgebung, `argv`, FPU, stdio.
3. `EBP = 0`, dann 0x57440, das `main_(argc, argv)` aufruft und danach `exit`.

Vorher setzt `game_state.cpp` die Variablen, die der Assembler-Teil des Startcodes füllt
(0x550EC–0x552FE) **[B]**:

| Adresse | Inhalt | Port |
|---|---|---|
| 0x911BC, 0x911D4 | ESP beim Start | `stack_start` |
| 0x911C0 | anfangs ESP, später Segmentgrenze | `stack_start` |
| 0x911C4 | Zeiger auf die Befehlszeile (Kopie an 0xAD8E0) | wie Original |
| 0x911C8 | Zeiger auf den Programmpfad (`argv[0]`) | `C:\DEMO.EXE` |
| 0x911D0 | untere Stackgrenze = Ende der kopierten Texte | wie Original |
| 0x911EC | NO87-Flag | 0 |
| 0x911EE / 0x911EF | System: 1 = DOS/4G (int 21h/FF00h) / Zusatzflag | 1 / 0 |
| 0x911F1 / 0x911F5 | Umgebungsblock Offset/Selektor; 0x5DA4D liest ihn über `fs:` | lineare Adresse eines Blocks mit `PATH`, `COMSPEC`, Programmpfad / 0 |
| 0x911F7 / 0x911F8 | DOS-Version | 6 / 22 |

SR übersetzt Zugriffe mit Segmentpräfix ohne Segment **[B]** (0x5DA4D: `mov edi, [0x911F1]` nach
`mov fs, [0x911F5]`). Deshalb muss der Offset in 0x911F1 eine flache Adresse sein.

**Ende.** `int 21h/4Ch` springt per `longjmp` zurück nach `game::run`.

**Timer.** `SR_CheckTimer` prüft `bs_timer_pending` und ruft dann `bs_run_timer` auf, das die
Handler über `bs_call_guest` auf dem Spielstack ausführt. Einzelheiten: `docs/timer.md`.

## 4. Dateien

`vfs` bildet DOS-Pfade auf zwei Verzeichnisse ab:
- Laufwerksbuchstaben werden ignoriert, jedes Laufwerk zeigt auf die Wurzel.
- Namen werden ohne Rücksicht auf Groß- und Kleinschreibung verglichen, nach den
  DOS-Großschreibregeln für CP437 (ü→Ü usw.). Host-Namen (UTF-8) werden dafür nach CP437
  umgesetzt, passend zu `tools/inventory/bs_extract.py`.
- Lesen: zuerst im Speicherverzeichnis, dann im Spielverzeichnis.
- Schreiben und Anlegen: nur im Speicherverzeichnis. Wird eine Originaldatei zum Schreiben geöffnet,
  wird sie vorher dorthin kopiert. Löschen wirkt nur im Speicherverzeichnis.

**`sue.cfg`** **[B]**: Die Engine liest im Programmverzeichnis `sue.cfg` mit den Schlüsseln `FLC=`,
`INV=`, `PATCH=`, `MIDI=`, `WAV=`, `CDROM=`, `SAVE=`, `CODE=`, `DAT=`. Sie werden in
`engine_init` 0x123A0 über 0x1B9C0 gelesen. Angelegt wird die Datei vom Installationsprogramm; der
Aufbau steht im Skript `INSTALL.CFG` der CD. Fehlt sie, startet das Spiel jedes Mal den
Sound-Setup-Dialog. `install.cpp` legt sie beim ersten Start wie eine „Maximal“-Installation mit
Pfad `C:\` an, außerdem `PATCH\jvsound.cfg` mit „No music card“. Diesen Inhalt hat das Spiel selbst
geschrieben, als im Dialog L gewählt wurde. Zeilenende CRLF **[V]**.

## 5. Umgesetzte Funktionen (Stand Meilenstein „Start“)

| Interrupt | Funktionen |
|---|---|
| `int 21h` | 0Bh, 25h, 2Ah, 2Ch, 30h, 35h, 3Ch–42h, 44h/00h, 4Ch, 57h |
| `int 31h` | 0000h, 0001h, 0006h–0008h, 0100h, 0101h, 0200h, 0201h, 0204h, 0205h, 0300h, 0400h, 0500h–0503h, 0600h, 0601h |
| `int 16h` | 00h/10h (Warteschlange, sonst stdin), 01h/11h |
| `int 2Fh` (PM) | 1686h |
| `int 21h` | zusätzlich 34h (InDOS-Flag, zeigt auf 0) |
| `int 33h` (PM) | 00h–08h, 0Bh, 0Fh, 1Ah |
| über 0300h: `int 21h` | 6300h (leere DBCS-Tabelle) |
| über 0300h: `int 2Fh` | 1600h, 160Ah (kein Windows), 1500h (ein CD-Laufwerk D:), 150Bh, 150Ch (MSCDEX 2.23), 1510h (Gerätebefehle 03h, 0Ch, 0Dh, 0Eh, 84h, 85h, 88h) |
| über 0300h: `int 21h` | 3400h (InDOS-Flag) |
| über 0300h: `int 10h` | 00h (Modus 03h/13h), 4F00h–4F03h, 4F05h–4F07h (`docs/gfx.md`) |

Ports (Nummer auf 10 Bit maskiert wie am ISA-Bus): VGA 3C6h–3C9h/3DAh (`gfx/vga.cpp`), PIT 40h–43h
(`platform/pit.cpp`), PIC 20h/A0h werden ignoriert. Alle übrigen liefern 0xFF bzw. 0xFFFF, Schreiben
wird verworfen; jeder Port wird beim ersten Zugriff protokolliert (`BS_TRACE=port`). Bis zur ersten
VESA-Anfrage greift das Spiel auf keinen Port zu **[B]**.

Dateien, die das Spiel mit Schreibrecht öffnet, bleiben bis zum ersten Schreiben die Originale (nur
lesend). Erst dann kopiert `int21.cpp` sie ins Speicherverzeichnis. Die Soundbibliothek öffnet WAV- und
MIDI-Dateien mit Schreibrecht, schreibt aber nicht **[B]**.

CD-Inhaltsverzeichnis für MSCDEX (`docs/inventory.md` §1): Spur 1 Daten ab LBA 0 **[B]**, Spur 2 Audio
ab LBA 233 008, Lead-out 269 837. Die Spur-2-Adresse setzt voraus, dass es genau eine Audiospur mit
150 Sektoren Pregap gibt **[V]**.

## 6. Meilenstein „Start“ **[B]** (2026-11-07)

Ablauf vom Programmstart bis zur ersten VESA-Anfrage:
1. Init-Routinen: Heap (DPMI 0501h, 4 KiB), Umgebung, DBCS-Tabelle (6300h), Uhrzeit, DPMI-Version,
   Speicher sperren, Windows-Prüfung (160Ah).
2. `main_`: Heap 16 MB (0501h), `sue.cfg` lesen.
3. MSCDEX: 1500h, 150Ch, 150Bh, dann Gerätebefehle 0Dh (öffnen) und 03h (IOCTL-Eingabe).
4. `PATCH\jvsound.cfg` öffnen und schließen.
5. `CODE` und `DAT` öffnen, 32 Byte Kopf aus `CODE` lesen, Größe von `DAT` bestimmen.
6. `int 10h/4F00h` (VESA-Info) → Ende mit Code 0.

Ohne `sue.cfg` (vor `install.cpp`) zeigte das Spiel den Sound-Setup-Dialog („Select music card type“)
auf stdout und wartete per `int 16h/00h` auf eine Taste. In diesem Pfad kommt zusätzlich 1600h vor.

## 7. Offene Punkte

- **Meilenstein „Grafik“ erreicht** (2026-11-08, `docs/gfx.md` §4): erste Szene mit Animation.
- **Eingabe über SDL** steht (2026-11-08, `docs/input.md`): Zeiger, Klick, Funktionstasten geprüft.
- **Timer:** offene Punkte in `docs/timer.md` §6.
- **CD-Audio:** Wiedergabe der Audiospur (Datei oder Image); Spur-2-Adresse gegen DOSBox-X prüfen.
- **`int 21h/41h`** löscht nur im Speicherverzeichnis. Die Engine ruft es nur an einer Stelle auf
  (0x12270 → 0x55B61 → 0x592B0), und zwar für die Auslagerungsdatei (`swap.dat` aus `sue.cfg`)
  **[B]** (2026-11-08). Originaldateien löscht das Spiel nicht.
- Spielstand laden und sofort neu speichern ergibt eine byte-gleiche Datei bis auf den Namen
  **[B]** (2026-11-08, Tag 1, Hotel).
- Einziger DOS-Fehlerfall in einem Lauf mit Intro, Laden und Speichern: `open` → Fehler 2 bei der
  Suche nach freien Spielstand-Plätzen (wie DOS) **[B]**.
- Die Fehlercodes und Rückgabewerte von `int 21h`/`int 31h` sind nach Referenz umgesetzt. Ein
  Vergleich mit DOSBox-X/DOS/4GW steht aus.

## 8. Zwei Programmläufe in einem Prozess (Intro, dann Spiel)

`SUE.BAT` der CD startet zweimal `demo`: erst in `INTRO\` (Intro), dann im Spielverzeichnis. Der Port
macht das in einem Prozess, damit das Fenster offen bleibt. `game::run` lässt sich dazu mehrfach
aufrufen. Vor dem ersten Lauf hält er fest:
- den Inhalt von `cseg01` (beschreibbar wegen eingebetteter Daten) und `dseg03` (Daten, BSS, Stack),
  Grenzen über `__start_`/`__stop_` des Linkers,
- die belegten Heap- und DOS-Blöcke (`mem::checkpoint`). Dazu gehören die Blöcke, die der Port vor dem
  Lauf anlegt (VESA-Infoblock, Nullblock für Real-Mode-Zeiger).

Vor jedem weiteren Lauf, in dieser Reihenfolge:
1. Interrupt-Vektoren leeren, damit der Timer keinen Gastcode mehr aufruft.
2. Ton schließen (`sound_exit`, falls nötig). Dieser Schritt liest noch das alte Datensegment.
3. CD-Audio anhalten, PIT auf Teiler 65536, offene Dateien schließen, DPMI-Selektoren und Real-Mode-Vektoren
   leeren, Maustreiber und Tastaturpuffer zurücksetzen.
4. Code- und Datensegment zurückkopieren, Heap und DOS-Speicher auf den festgehaltenen Stand bringen.

Geprüft am 2026-11-08: Intro per Klick beendet, danach Spielstart und Laufen wie bei einem frischen
Start (Bildvergleich).
