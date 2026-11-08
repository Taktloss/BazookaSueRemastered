# CD-Audio

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Umsetzung: `src/cdaudio/mscdex.cpp` (int 2Fh/15xxh, Gerätebefehle), `src/cdaudio/player.cpp`.

## 1. Die CD **[B]** (docs/inventory.md §1)

- Rohabbild, 2352 Byte je Sektor, ohne CUE. Spur 1 (Daten) LBA 0–232 857.
- Spur 2 (Audio) ab LBA 232 858. Die ersten 150 Sektoren sind still (Pregap), der Index 1 liegt bei
  LBA 233 008. Musik ab 233 010, Lead-out 269 837.
- Es gibt nur eine Audiospur von 8:10 min, ohne Pausen dazwischen (Suche nach Stille im Port).

## 2. Wie die Engine die CD nutzt **[B]**

- Skriptbefehl **0x55**, registriert bei 0x12154, Handler 0x18340. Er läuft nur bei `[0x85C84] > 1`
  (Laufwerk) und ruft mit dem Spurbyte aus dem Skript `cd_play_track` 0x10640 auf.
- `cd_play_track`:
  1. IOCTL 0Ah: erste und letzte Spur, Lead-out.
  2. IOCTL 0Bh über 0x109E0: Anfang der Spur und der folgenden Spur bzw. das Lead-out.
  3. 85h (Stopp, 0x10750).
  4. 84h (0x10780) im LBA-Modus ab Spuranfang − 150 über die ganze Spurlänge.
- Gerätebefehle sendet 0x107E0, über int 2Fh/1510h per DPMI 0300h.
- Lautstärke: Beim Start setzt die Engine per IOCTL-Ausgabe 03h alle vier Kanäle auf FFh (0x10F00).
- Weitere 85h-Aufrufe: 0x12DBF/0x12DD7 (Start und Ende), 0x183D9 (Skript).

## 3. Umsetzung

- Quelle über `--cd`: das Rohabbild der eigenen CD, oder ein Verzeichnis mit `trackNN.wav`. Die WAVs
  werden auf 44,1 kHz/16 Bit/Stereo umgerechnet. Ohne `--cd` bleibt die Wiedergabe stumm, die Position
  läuft aber nach der Uhr weiter, damit die Engine ein Ende sieht.
- Die Wiedergabe läuft über einen SDL3-Audiostream, und der Callback liest Sektor für Sektor. Der
  Zustand ist durch die Sperre des Streams geschützt. Eine eigene Mutex verklemmte sich mit
  `SDL_ClearAudioStream`, weil SDL den Callback mit gesperrtem Stream aufruft.
- MSCDEX-Verhalten:
  - 85h pausiert eine laufende Wiedergabe, im Pausezustand beendet es sie. 88h setzt fort.
  - Das Bit „beschäftigt“ ist im Status jeder Anfrage gesetzt, solange gespielt wird.
  - IOCTL 0Ch liefert den Q-Kanal binär wie in DOSBox **[V]**, 0Fh den Audiostatus.
- Geprüft (2026-11-08): `play(233008, 375)` über gdb mit dem SDL-Treiber `disk`. Es kommen 5 s, die
  bitgleich mit dem Abbild sind, danach Stille.

## 4. Offen

- In welcher Szene das Skript 0x55 ausführt, ist noch nicht gefunden. Im Spiel selbst ist die
  CD-Wiedergabe deshalb noch nicht gehört.
