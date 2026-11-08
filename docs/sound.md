# Sound (Junglevision „Sound Drive“)

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Grundlage: statische Analyse vom 2026-11-08 (Analyse-Agent, Notizen außerhalb des Repos).
Entschieden: Weg B mit OPL3-FM für die Musik (`docs/decisions.md` 9/10). Umsetzung: §4.

## 1. Glue-Funktionen der Engine **[B]**

Die Bibliothek liegt bei 0x2E397–0x54ED1. Die Engine ruft sie nur aus 0x110A0–0x118F0 auf. Alle
Glue-Funktionen prüfen zuerst `[0x85C89]` (Sound aktiv).

| Glue | Argumente | Zweck |
|---|---|---|
| 0x110A0 | – | `jv_init` 0x4019C mit `<PATCH>jvsound.cfg`, setzt das Flag, gibt 1 zurück |
| 0x11140 | eax WAV-, edx MIDI-, ebx PATCH-Verzeichnis, cl | Pfade nach 0x91D6C/0x91E6C/0x91FEC, Speichertest, sonst Setup-Dialog 0x295B0 |
| 0x112F0 | – | Ende: Stimmen aus, `jv_exit`, Patches freigeben |
| 0x11330 | eax MIDI-Name | Song (`MIDI\X.MID`) und Patchliste (`X.TXT`, sonst `PATCH\WAV.TXT`) laden |
| 0x11560 | al Lautstärke 0–127 | Musiklautstärke für alle 16 Kanäle |
| 0x11590 | – | Musik starten (installiert den Timer der Bibliothek), Handle → 0x85C94 |
| 0x11610 | – | Musik stoppen, MIDI-Reset |
| 0x11650 | – | 1, wenn der Song zu Ende ist |
| 0x11690 | – | Song freigeben |
| 0x115F0 / 0x118F0 | – | (Musik und) alle Samples stoppen |
| 0x116D0 | eax Slot, edx Name | WAV laden; Dauer in PIT-Takten, fest mit 22 050 Hz gerechnet |
| 0x117F0 | eax Slot | Slot freigeben |
| 0x11840 | eax Slot | Sample abspielen (Lautstärke, Pan, Loop aus dem Slot) |
| 0x118B0 | eax Slot | Sample stoppen |

- **Slots:** 0x1D Byte, 200 Stück ab 0xA447C, dazu 2 für Schritte (0xAB9E8/0xABA05).
  Belegung: +0 Puffer, +4 Länge, +8 Rate, +A Kanäle, +B Bits, +C Lautstärke, +F Pan (64 = Mitte),
  +10 Loop, +11 Stimme, +15 Startzeit (Spielzeit), +19 Dauer.
- **Lautstärken:** Musik 0x85C88, Effekte 0xABC38, Sprache 0xABC37 (Optionsmenü).
- **Kein Rückruf** von der Bibliothek in die Engine. Ein Sample-Ende rechnet die Engine selbst über die
  Spielzeit aus. Das Song-Ende fragt die Aufgabe 0x1E680 über 0x11650 ab und startet den Song dann neu.
- **Gemeinsamer Zustand:** Die ISRs der Bibliothek erhöhen die Spielzeit [0x8774C] (`docs/timer.md`).

## 2. Daten **[B]**

- `WAV/`: 2046 PCM-Dateien, meist 22 050 Hz/8 Bit/Mono. Die Sprache liegt in `WAV/NNN/`.
- `MIDI/`: 27 SMF Typ 1, 384 PPQ, je eine `.TXT` mit Bänken (`jv_2op.op3`, `fat4.op3`: OPL-FM) und
  Drum-Samples aus `PATCH/*.WAV`.
- Kein Streaming, jede Datei wird ganz geladen.

## 3. Wege

- **A Hardware emulieren** (SB16-DSP, DMA, IRQ, OPL3 oder MPU-401): Das ist am originalgetreuesten,
  braucht aber asynchrone IRQs im Rekompilat, viel DPMI und trotzdem einen Synthesizer.
- **B Glue ersetzen** (15 Funktionen über `external_procedures.sci`): Die Schnittstelle ist schmal und
  ganz bekannt. WAV geht direkt mit SDL3. Für MIDI braucht es einen Synthesizer. Dabei muss die
  Spielzeit weiterlaufen: Der Port-Timer übernimmt das, oder `sound_init` gibt 0 zurück, damit der
  Engine-Timer greift. Die Slots muss die neue Glue weiter füllen.

## 4. Umsetzung (Weg B)

- `recomp/x64/external_procedures.sci` leitet die 14 Glue-Funktionen auf `bs_glue_*` um (0x118E0 ist nur
  `ret` und bleibt). Die Stubs in `src/audio/glue.asm` sichern die Gastregister und rufen
  `bs_sound_*` (glue.cpp) mit eax, edx, ebx, ecx auf. Der Rücksprung läuft über den Gaststack.
- **Zeitbasis:** `sound_init` setzt das Flag [0x85C89], gibt aber 0 zurück. Damit installiert die
  Engine ihren eigenen Timer 0x291B0, und die Spielzeit läuft ohne die Bibliothek weiter **[B]** (Lauf
  vom 2026-11-08). Die Bibliothek wird nicht mehr aufgerufen.
- **Samples:** eigener toleranter WAV-Parser (`audio/wav.cpp`), Umrechnung auf Float/Stereo/44,1 kHz.
  Gemischt wird in `audio/mixer.cpp` über einen SDL3-Stream.
  - Im Slot steht unter +0 eine Kennung statt eines Zeigers.
  - Länge, Rate, Kanäle und Bits werden so eingetragen (22 050 Hz, 8 Bit, Mono), dass die
    Dauerformel der Engine die echte Dauer ergibt **[V]**.
  - Lautstärke und Pan sind linear umgesetzt, mit voller Lautstärke in der Mitte **[V]**.
- **Musik:** Der Name kommt mit Endung (`band3.mid`), die Patchliste heißt gleich mit `.TXT`. Das
  Musikmodul (`audio/music.cpp`) ist noch stumm. Ein fehlender Song führt nicht zum Abbruch, das
  Original bräche mit einer Meldung ab.
- Geprüft: In 25 s Spiel werden 12 WAVs geladen und gespielt, mit Hintergrundschleife und Effekten
  (SDL-Treiber `disk`).

## 5. Offen

- OPL3-Musik: Bankformat `.op3`, MIDI-Abspieler, Stimmenverteilung, Drums aus `PATCH/*.WAV`.
- Fallback `PATCH\WAV.TXT`, wenn `X.TXT` fehlt.
- Pegel: Spitzen erreichen 1,0. Prüfen, ob die Bibliothek die Stimmen absenkt.
- Lautstärkekurve und Pan der Bibliothek nachmessen (DOSBox-X).
