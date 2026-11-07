# Phase 0.1 – Inventar der Spieldaten

Quelle: `~/dumps/BazookaSue.img` (Original-CD des Besitzers). Die vollständige Liste aller
2637 Dateien mit Größe, Datum, LBA, Endung, 8 Magic Bytes und vermutetem Typ steht in
[`inventory_files.md`](inventory_files.md). Sie wird von `tools/inventory/bs_inventory.py`
erzeugt (nur Python-Standardbibliothek, liest das Image direkt, kopiert nichts).

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.

## 1. Das Image

| Eigenschaft | Wert | Beleg |
|---|---|---|
| Format | Raw, 2352 Byte/Sektor, 269 837 Sektoren, keine CUE-Datei | **[B]** 634 656 624 / 2352 = 269 837 Rest 0; Sync-Muster `00 FF×10 00` am Sektoranfang |
| Datenspur | Sektoren 0–232 857, **Mode 2 / XA Form 1** (Nutzdaten ab Byte 24 des Sektors) | **[B]** Mode-Byte (Offset 15) = `02`, Subheader in Sektor 16 = `00 00 09 00`, `CD001` bei Rohoffset 0x9319 |
| | Die letzten 3 Sektoren (232 855–232 857) sind Form 2 (Subheader `00 00 20 00`), also Postgap | **[B]** |
| Dateisystem | ISO 9660, Volume-ID `SUE`, System-ID `CD-RTOS CD-BRIDGE`, 232 856 Blöcke à 2048, **kein Joliet, kein Rock Ridge** | **[B]** `isoinfo -d` |
| Audiospur(en) | Sektoren 232 858–269 836 ohne Sync-Muster → CD-DA, 36 979 Sektoren ≈ 8:13 min | **[B]** |
| | Innerhalb dieses Bereichs nur 153 Sektoren Stille am Anfang (Pregap) und 69 am Ende → **vermutlich genau eine Audiospur** | **[V]** Stille-Suche; ohne Subchannel/CUE nicht beweisbar |

Offene Frage: Wer spielt die CD-Audiospur ab, Bazooka Sue oder SeaFight? Das klärt Phase 0.2
(Suche nach MSCDEX-Audio-Aufrufen in den Programmen).

## 2. Wichtigster Fund: Das ist eine Compilation-CD

Auf der CD liegen **zwei Spiele** und ein Windows-Startmenü:

| Gruppe | Inhalt | Beleg |
|---|---|---|
| **Bazooka Sue** (Starbyte, Daten von 01/1997) | `CODE`, `DAT`, `DEMO.EXE`, `DOS4GW.EXE`, `ULTRAMID.*`, `INSTALL.*`, `FLC/`, `INV/`, `MIDI/`, `PATCH/`, `WAV/`, `INTRO/`, `ANLEITUN/SUE/` | **[B]** `INSTALL.CFG` (Titel „Bazooka Sue Installation“) schreibt `SUE.CFG` mit genau diesen Pfaden und kopiert genau diese Dateien |
| **SeaFight** (TriNodE Entertainment, 1997) | `SEAFGT.EXE`, `SEAFGTDB.EXE`, `SEA.BAT`, `DAM.INI`, `DESKTOP.INI`, `README.TXT`, `GFX32/`, `GFX65/`, `GUIGFX/`, `SFX/`, `MAP/`, `TXT/`, `MANUAL/`, `ANLEITUN/ASEAF/` | **[B]** `README.TXT` „SeaFight Version 1.1, german, 18-JUN-1997 … TriNodE“; `DAM.INI` beginnt mit `TriNodE = {`; `MAP/*.TXT` „SeaFight text file“ |
| **CD-Menü** (Windows, 1998) | `STARTW9.EXE`, `STARTW31.EXE`, `AUTORUN.INF`, `MEDIA1.ICO`, `DAT1/` (Medi8or-Runtime, OWL/Borland-DLLs, Video-for-Windows-Treiber), `READER_I/` (Acrobat Reader) | **[B]** `AUTORUN.INF` → `Startw9.exe`; `DAT1/MENU.MD8` |
| fremd | `TIPS.WRI` („Tips und Tricks zum Spiel Oldtimer“) | **[B]** Textinhalt |

**Für den Port ist nur die Gruppe „Bazooka Sue“ relevant.** SeaFight und das Menü werden
ab hier ignoriert.

## 3. Bazooka-Sue-Dateien im Überblick

| Pfad | Dateien | Bytes | Typ | Status |
|---|---:|---:|---|---|
| `DEMO.EXE` | 1 | 519 547 | MZ, wird mit `DOS4GW.EXE` gestartet → vermutlich LE (DOS/4GW) | **das Spielprogramm** [B]: `SUE.BAT` ruft `demo` auf; Analyse in Phase 0.2 |
| `DOS4GW.EXE` | 1 | 265 420 | DOS/4GW-Extender (Datum 1994-09-01) | Fremdsoftware |
| `CODE` | 1 | 1 528 241 | eigenes Format: Skript-/Raumcontainer | Phase 1 |
| `DAT` | 1 | 137 430 236 | eigenes Format: Grafikcontainer aus „RW“-Chunks | Phase 1 |
| `FLC/*.FLC` | 38 | 51 209 488 | Autodesk FLC (`0xAF12`), 8 bpp, bis 640×480 | Standardformat |
| `INV/*.PCX` | 4 | 341 994 | ZSoft PCX v5, RLE, 8 bpp, 256-Farben-Palette am Ende | Standardformat |
| `INV/F.FNT` | 1 | 34 598 | eigenes Fontformat | Phase 1 |
| `MIDI/*.MID` | 27 | – | Standard-MIDI Typ 1 | Standardformat |
| `MIDI/*.TXT` | 27 | – | Patch-Zuordnung für Junglevision/UltraMID (`d27 l s v32 p64 27highq.wav`) | Standard (UltraMID) |
| `PATCH/` | 74 | 3 082 302 | 66 WAV-Drumsamples, 4 `*.OP3` „Junglevision Patch File“ (OPL-Bänke), `ULTRAMID.INI`, `JVVBE.CFG` | Treiberdaten |
| `ULTRAMID.EXE/.INI` | 2 | – | HMI/Junglevision UltraMID-Treiber [V] | Fremdsoftware |
| `WAV/` (+80 Unterordner) | 2046 + 1 TXT | 198 363 163 | RIFF WAVE PCM (Sprache + Effekte) | Standardformat mit Eigenheiten, s. u. |
| `INTRO/` | 48 | – | eigene Intro-Installation: `CODE` (2288 B), `DAT` (323 890 B), `DEMO.EXE` (504 335 B, ältere Version), `DOS4GW.EXE`, `FLC/SUE.FLC` (2227 Frames 640×480), `WAV/` (43) | s. u. |
| `INSTALL.EXE/.CFG/.13H` | 3 | – | Installer, Skript in Klartext, Hintergrundbild | Nebensache |
| `ANLEITUN/SUE/` | 4 | 151 791 | Handbuch als DOC/PDF/RTF/TXT | Referenz für Bedienung |

### 3.1 Wie das Spiel startet ([B], aus `INSTALL.CFG`)

Der Installer schreibt eine `SUE.CFG` mit den Schlüsseln `CDROM=`, `SAVE=`, `INV=`, `PATCH=`,
`WAV=`, `MIDI=`, `FLC=`, `DAT=`, `CODE=`. In der Variante „Minimal“ zeigen `WAV`, `FLC` und `DAT` auf
die CD. Das erzeugte `SUE.BAT` macht:

```
cd intro
demo %1 %2 %3 %4 %5      ← dieselbe Engine mit intro\SUE.CFG (CODE=intro\CODE, DAT=intro\DAT)
cd ..
demo %1 %2 %3 %4 %5      ← das eigentliche Spiel
```

Nicht zu verwechseln mit `DAT1/SUE.BAT` (32 Byte, 1998-05-18). Sie gehört zum Windows-Menü
und enthält nur `cd ..` und `\install.exe`, startet also den Installer **[B]**. Das `SUE.BAT`,
mit dem das Spiel gestartet wird, erzeugt erst der Installer (s. o.), und es ruft `demo` auf.

Daraus folgt: **Das Intro läuft über dieselbe Engine mit eigenem `CODE`/`DAT`-Paar.** Es ist der
kleinste vollständige Testfall für Phase 1 und 2. Der Installer kopiert für das Intro die
`DEMO.EXE` aus dem Hauptverzeichnis, nicht `INTRO/DEMO.EXE`. Der Schalter `-fa` wird gesondert
behandelt (Bedeutung noch offen).

### 3.2 Erste Beobachtungen an den eigenen Formaten (nur Ansatzpunkte für Phase 1)

- **`CODE`**: 110 Records mit dem Muster `?? ?? ?? 22 01 'S' <8-Zeichen-Name>`. Namen sind
  Raum- und Szenennamen wie `TOWN1`, `RADIO`, `FIGARO`, `HOTEL`, `RATHAUS`, `EXTRO`, `UBAHN`,
  `CAFE`, `BOOK`, `TOWN2`, dazu `CHEAT` und ein erster Record `rwap1996`. **[B]** (Regex-Treffer;
  erster bei Offset 7.) Die 4 Byte davor sehen nach einem DOS-Zeitstempel aus. **[V]** Im
  Klartext stehen Ressourcennamen wie `CTOWNS2.MID`, `MYTBG1.WAV`, `001\AUTOTU_2.WAV`, also
  verweisen Skripte über relative Pfade auf `WAV/` und `MIDI/`. **[B]** In `INTRO/CODE` haben
  die Records Typ `'P'` (`Prwap1996`, `PINTRO`). **[B]**
- **`DAT`**: beginnt mit `52 57 04 00 28 00 00 00` („RW“, Typ 4), bei 0x10 folgt `52 57 02 00 …`.
  Ein Typ-2-Chunk ist 0x100 Byte lang: 16 Byte Kopf plus 60 Einträge à 4 Byte (`u16`, `u8`,
  `u8`). **[B]** für den ersten Chunk. Häufigkeit von `RW xx 00` in der Datei: Typ 2 ≈ 24 500,
  Typ 0 ≈ 3500, Typ 3 ≈ 2600, Typ 4 ≈ 720, Typ 1 ≈ 160. Darunter sind sicher Zufallstreffer. **[V]**
- **`INTRO/DAT`**: beginnt mit `00 00 00 00 7F 02 DF 01` = (0,0)–(639,479), also vermutlich ein
  Bild-Rechteck für 640×480. **[V]**
- **Auflösung**: FLCs, PCX-Inventarbild und `INTRO/DAT` sind 640×480 bei 8 bpp. Das deckt sich
  mit „SVGA-Grafikkarte (ggf. VESA-Treiber)“ in `ANLEITUN/SUE/MANUAL.TXT`. **[B]** Das Spiel
  läuft also in **640×480×256 (VESA)**, nicht in Mode 13h. Das ist eine Folgerung aus den
  Daten; die Bestätigung über VESA-Aufrufe im Executable folgt in Phase 0.2.
- **`INSTALL.13H`**: 64 768 = 64 000 + 768 → 320×200-Rohbild plus Palette. **[V]**

### 3.3 WAV-Dateien: Eigenheiten, die der Port beachten muss

Alle 2155 WAVs (Sue-Gruppe) sind RIFF/WAVE mit PCM-Tag 1. **[B]** Statistik über `WAV/`:

| Format | Anzahl |
|---|---:|
| 22 050 Hz, 8 Bit, mono | 1829 |
| 22 050 Hz, 16 Bit, mono | 93 |
| 22 050 Hz, 16 Bit, stereo | 44 |
| 11 025 Hz, 16 Bit, mono | 39 |
| 11 025 Hz, 8 Bit, mono | 25 |
| 44 100 Hz, 16 Bit, mono / stereo | 7 / 7 |
| 44 100 Hz, 8 Bit, mono / 11 025 Hz, 16 Bit, stereo | 1 / 1 |

- **Falsches RIFF-Längenfeld**: Bei 1904 Dateien in `WAV/` und allen 43 in `INTRO/WAV/` steht im
  RIFF-Feld die *Dateigröße* statt Dateigröße − 8. **[B]** Der `data`-Chunk stimmt dagegen. Der
  Loader darf sich deshalb **nicht auf die RIFF-Länge verlassen**, sondern nur auf
  `data`-Chunk und Dateiende.
- Rund 85 Dateien in `WAV/` haben hinter `data` noch Chunks (z. B. `LIST/INFO` mit „Sound Forge“) oder ein
  Füllbyte. Einzelfall `WAV/062/STRAHL.WAV`: RIFF-Länge 96 Byte kürzer als die Datei. Chunks
  also tolerant ablaufen.
- In `INFO`-Texten tauchen Windows-1252-Zeichen auf (`Kettens\xe4ge` = „Kettensäge“). **[B]**
  Für das Spiel ist das egal.
- `WAV/016/WICHTIG.TXT` ist eine 44-Byte-Entwicklernotiz („s016 … sagt ROBIN!!“) mit Binärresten.
- Die Ordnernummern `001`–`081` (es fehlen `017`, `058`, `076`–`079`) und Dateinamen wie
  `A0011901.WAV` / `S0011302.WAV` ordnen die Sprachausgabe vermutlich Raum- oder Szenennummern
  zu. **[V]**

## 4. Codepages – Belege

| Stelle | Bytes | Deutung | Ergebnis |
|---|---|---|---|
| Dateinamen (ISO 9660, 6 Stück) | `9A` = Ü, `99` = Ö (z. B. `TÜR.WAV` = `54 9A 52 …`, `LÖWE.WAV` = `4C 99 57 45 …`) | DOS-Codepage | **[B]** DOS-Codepage. Ä/Ö/Ü liegen in **CP437 und CP850 auf denselben Codes**, die Wahl ist mit diesen Daten nicht zu entscheiden |
| `INSTALL.CFG` | `84` = ä („Wählen“) | DOS-Codepage | **[B]** |
| `ANLEITUN/SUE/MANUAL.TXT` | `94` = ö, `84` = ä | DOS-Codepage | **[B]** |
| `README.TXT` (SeaFight) | `F6` = ö | Windows-1252 | ohne Bedeutung für Sue |

Für den Port heißt das: Dateinamen und Spieltexte als **rohe Bytes** behandeln. Die Umwandlung
in UTF-8 erfolgt nur für die Anzeige, und das Nachschlagen auf dem Host-Dateisystem muss mit
diesen Bytes funktionieren (Mapping-Tabelle CP437 → Unicode). Ob es Zeichen gibt, die
CP437 und CP850 *unterscheiden* (z. B. `9B`–`9F`, `D0`–`DF`), wird bei den Spieltexten in
Phase 1 geprüft.

**Achtung beim Entpacken:** Weil weder Joliet noch Rock Ridge vorhanden sind, liefern Linux-Tools
(`mount`, `7z`, `bsdtar`) die Namen je nach Einstellung verschieden (`iocharset`, `?`, Latin-1).
Für die Entwicklung daher entweder `tools/inventory`-artig direkt aus dem Image lesen oder beim
Entpacken explizit CP437 → UTF-8 abbilden.

## 5. Offene Fragen aus Schritt 1

1. ~~Welches Programm nutzt die CD-Audiospur?~~ → **Bazooka Sue** (MSCDEX, Skriptbefehl
   `start_cd_track`), siehe `executable.md` §3.3.
2. ~~Ist `DEMO.EXE` LE/DOS4GW, welcher Compiler?~~ → LE, DOS/4GW 1.97, Watcom C/C++32 10.x,
   siehe `executable.md` §1.
3. ~~Unterschied der beiden `DEMO.EXE`~~ → `INTRO/DEMO.EXE` ist ein älterer Build derselben
   Engine, siehe `executable.md` §2.
4. ~~Schalter `-fa`~~ → „-fa/v: Auf jeden Fall SFXtest/GFXTest“, siehe `executable.md` §4.
5. Container-Struktur von `CODE` und `DAT` → Phase 1.
