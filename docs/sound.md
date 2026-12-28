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
| 0x11560 | al Lautstärke 0–16 (16 = unverändert, Standard 8) | Musiklautstärke für alle 16 Kanäle |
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
  - Lautstärke und Pan wie die Bibliothek (`audio/lib_volume.h`, §4.1) **[B]**.
- **Musik:** Der Name kommt mit Endung (`band3.mid`), die Patchliste heißt gleich mit `.TXT`. Ein
  fehlender Song führt nicht zum Abbruch, das Original bräche mit einer Meldung ab. Wiedergabe: §6.
- Geprüft: In 25 s Spiel werden 12 WAVs geladen und gespielt, mit Hintergrundschleife und Effekten
  (SDL-Treiber `disk`).

## 4.1 Vergleich mit dem Original (DOSBox-X) **[B]** (2026-11-14)

- Original: DOSBox-X mit SB16 (A220 I5 D1 H5, OPL3), `jvsound.cfg` vom Setup-Dialog des Spiels
  selbst geschrieben (per `AUTOTYPE`): `blaster=A220 I5 D1 H5 T6`, `midi=blaster`, `wave=blaster`.
  Ton über SDLs Treiber `disk` in eine Datei, ebenso der Port.
- Musik allein (Port, Effekte stumm): RMS 0,012–0,017, Original gesamt 0,0125 – gleiche Größenordnung.
- **Gleichanteil behoben:** Viele WAVs haben einen Gleichanteil (MYTBG1 +0,13, MYAUTO1 +0,17,
  sanda +0,17). Im Original fällt er auf 0 (Ausgang einer Soundkarte über Kondensatoren), im Port
  summierte er sich auf 0,15–0,3 und schnitt die Spitzen ab. Jetzt Hochpass 5 Hz im Mixer.
- **Musik und Schlagzeug wie im Original:** Gemessen mit bekannten Hintergrundschleifen (Matched Filter
  gegen die WAV, je 1 s, Median über 50 s) und getrennten Kanälen (`MIXER SB 0` bzw. `MIXER FM 0` in
  DOSBox-X, im Port die jeweils andere Quelle stumm), in zwei Szenen mit verschiedenen Songs:
  - FM allein: Port ungedämpft das 1/0,726-Fache des Originals, in TOWN1 (TOWNS2) und SUMPF
    (SUMPFLA2) gleich. Jetzt Faktor 0,726 nur auf den ymfm-Ausgang.
  - Schlagzeug-Samples (TOWNS2: 1841 Noten auf Kanal 10, Lautstärkebyte 11–14; SUMPFLA2 hat keins):
    im Original 0,102-mal so laut wie linear gerechnet. Erklärt durch die Lautstärkeumsetzung der
    Bibliothek (nächster Punkt), die Effekte und Schlagzeug teilen (beide über 0x38AF3).
  - **Lautstärke und Pan der Bibliothek (2026-12-13) [B]:** `sample_play` (0x11840) gibt Slot +0x0C
    (& 0x7F) an 0x38AF3. 0x381AF setzt um: u = v ≥ 64 ? (v − 64)/2 + 96 : 3v/2 (Zweig für
    [0x35779] ≠ 0, durch die Messung bestätigt; der andere Zweig, 3v/2 − 64 bzw. v/2, gilt dort
    nicht). Der Mischer multipliziert nicht, er schiebt: 16 Bit `sar` um (127 − u) >> 4 (0x36926,
    mit Pan 0x369B2), 8 Bit `shl` um u >> 4 nach `cbw` (0x3665F, mit Pan 0x366E7). 8-Bit-Samples
    (1948 von 2157 WAVs, auch die Sprache) kommen damit höchstens halb so laut wie 16-Bit-Samples.
    Pan nur bei Mono: p < 60 setzt rechts auf (p·u) >> 6, p > 68 links auf ((127 − p)·u) >> 6,
    60–68 beide voll; ganz außen bleibt die andere Seite leise hörbar (Schub 7), nicht stumm.
    Messung: Stadtschleife MYTBG1 (16 Bit) mit Lautstärke 32/48/64/80/96/112/127 (Byte im
    Stadtskript einer DOSBox-Arbeitskopie geändert): Gewinn 0,060/0,112/0,491/0,491/0,987/0,983/0,980,
    Modell 1/16, 1/8, ½, ½, 1, 1, 1. Schulhof (BACK.WAV, v = 75): Original 0,499, Port 0,498.
    Schlagzeug allein (FM stumm) in TOWN1: Rest 0,0012 gegen 0,0013.
  - Ergebnis TOWN1: gesamt 0,0124 gegen 0,0124, Rest nach Abzug der Schleife 0,0066 gegen 0,0067.
    SUMPF: gesamt 0,0491 gegen 0,0473, Rest 0,0084 gegen 0,0102 (Zufallseffekte; die
    11-kHz-Schleife SUMPF1 lässt sich im Original schlechter abziehen, Gewinn 0,917 gegen 0,986).
  - Alles gegen DOSBox-X gemessen **[B]**, für echte Hardware **[V]**.
- **Musikvergleich (FM allein, 2026-12-13)**, Original in DOSBox-X (SB16, OPL3) gegen Port, TOWNS2 und
  SUMPFLA2 (`~/bs-analyse/musikvergleich.py`):
  - Stimmung gleich: Spitzen im Spektrum −2,5 bzw. +0,6 Cent auseinander (Median) **[B]**.
  - Klangfarbe: Energie je Terzband höchstens 1–3 dB anders, ohne gemeinsame Richtung (TOWNS2 im Port
    über 500 Hz etwa 1 dB leiser, SUMPFLA2 über 5 kHz 1–3 dB lauter). Passt zu den Unterschieden der
    OPL3-Nachbildungen (ymfm gegen DOSBox-X), nicht zu einem Fehler im Treiber **[V]**.
  - Tempo: siehe §5.

## 5. Offen

- Musik mit dem Original vergleichen (DOSBox-X mit Sound Blaster 16): Klangfarben, Lautstärkeverhältnis
  zu den Effekten, Tempo.
- Nicht nachgebaut: zweistimmiges Pan 17–47, das Aufräumen nach 330 ms, 4-Op-Bänke (werden nie
  benutzt), Tonhöhe bei Programmsamples (`i`-Einträge, kommen nicht vor).
- Tempo: Das Original spielt in DOSBox-X 0,3–0,6 % langsamer als das Tempo der MIDI-Datei (TOWNS2
  0,33 %, SUMPFLA2 0,45–0,58 %), der Port genau nach Datei. Ungeklärt: Der Code (0x322A5) setzt den
  PIT-Teiler auf Tempo · 119 / (X · 100) mit X aus [0x8750C + Spur·4], vermutlich PPQ (384). Das ergäbe
  0,27 % *schneller*. Entweder ist X nicht PPQ, oder DOSBox-X taktet IRQ0 anders **[V]**. Hörbar ist
  das nicht (ein Takt von 2,8 s weicht um rund 16 ms ab); der Port bleibt beim Tempo der Datei.
- Sprache (8 Bit, halbe Amplitude) nicht eigens gemessen, folgt aus dem Code; Pan-Grenzwerte nur
  aus dem Code, nicht gemessen.

## 6. Musik als OPL3-FM **[B]** (Analyse vom 2026-11-08, statisch)

**Bänke `.op3`** (`PATCH/`):
- Kopf `"Junglevision Patch File\x1A"` + 8 Nullbytes.
- 0x20: u16 Zahl der Melodie-Instrumente, 0x22: u16 Zahl der Drums (der Lader nimmt nur die Low-Bytes),
  0x26: erste Drum-Note.
- Ab 0x28 je 24 Byte, erst alle Melodie-, dann alle Drum-Einträge:
  - +0: 4-Op-Flag
  - +1: Transponierung (Melodie) bzw. feste Note (Drum)
  - +2..6: Op1 in der Reihenfolge 20h/40h/60h/80h/E0h
  - +7: C0h
  - +8..12: Op2
  - +13..17: Op3, +18: C3h, +19..23: Op4
- Ein Eintrag ist leer, wenn die Dwords bei +2 und +8 beide 0 sind oder +0 = FFh ist.
- `jv_2op.op3`: 128 Melodie-Instrumente, alle 2-Op; die 128 Drums sind leer. `fat4.op3`: 4-Op.

**Patchlisten `MIDI\X.TXT`** (Parser 0x3A5A0):
- Zahl-Tokens: `fN` lädt eine Bank in Slot N, `dNN` ordnet einer Drum-Note ein Sample zu, `iNN`
  einem Programm, `vNN`/`pNN`/`oNN` sind Lautstärke, Pan und Grundton. Das letzte Token ist die Datei.
- Ersatz, wenn die Datei fehlt: `PATCH\WAV.TXT`.
- Den Bankslot eines Kanals wählt nur CC114, und den sendet kein Song. Es spielt also immer `f0` =
  `jv_2op.op3`.
- Drums auf Kanal 10 und Programme mit `i`-Eintrag spielen das Sample statt FM.

**Treiber:**
- Init: 105h=1, 104h=0, BDh=C0h, 08h=40h.
- 18 Stimmen, vergeben in der Reihenfolge 17,16,15,8,7,6,14,11,13,10,12,9,5,2,4,1,3,0. Ist keine frei,
  wird gestohlen: die Stimme mit der höchsten Kanalnummer, wenn diese ≥ dem neuen Kanal ist.
- Tonhöhe: Block = Note/12 − 1. Die F-Nummer kommt aus der Tabelle 0x2E37D, Zwischenwerte
  interpoliert über 0x2E365. Pitch-Bend ±2 Halbtöne.
- Pegel: S = min(255, (vel + CC7·3/2)·E/157) mit E = CC11·mvol/16. Daraus TL′ = 63 − min(63,
  ((63−TL)·S>>8)+1) für die Träger.
- Pan aus CC10 beim Anschlag über die C0h-Bits: ≤16 links, ≥111 rechts, sonst beide.
- Zeitbasis der Bibliothek: ein MIDI-Tick je Timer-Interrupt. Der PIT-Teiler wird aus dem Tempo
  berechnet. Am Songende kein Loop; die Engine startet den Song neu.

**Umsetzung:**
- `audio/opl.cpp`: ymfm `ymf262` mit 14,318 MHz, 49 716 Hz.
- `audio/opl_driver.cpp`: Bank, Patchliste, Stimmen, Pegel, Pan, Bend, Drum-Samples.
- `audio/music.cpp`: Sequenzer im Audio-Thread, samplegenau nach Tempo statt über PIT-Ticks.
  Zwischen Key-off und Key-on liegt ein Sample, damit ymfm die Flanke sieht.
- Geprüft: TOWNS2 und BAND3 offline gerendert (je 60 s Signal). Ob der Klang dem Original gleicht,
  ist **noch nicht gehört**.

## Musiklautstärke (Port, nicht im Original)

Einstellung „Musik“ (F11 → TON, Startmenü → SPIEL): aus, wie im Original (Standard, Faktor 1), lauter
(3, +9,5 dB), viel lauter (8, +18 dB). Der Faktor liegt am SDL-Stream der Musik und kommt zur Lautstärke
der Engine [0x85C88] dazu. CD-Musik (Vorspann), Sprache und Geräusche bleiben unverändert.
Anlass: Auf dem Hauptplatz liegt die Musik (TOWNS2) bei etwa −45 dB RMS, die Hintergrundgeräusche bei
−39 dB, der Vorspann bei −17 dB **[B]** (Aufnahmen des Ports mit Musik aus/an, 2026-12-28).
