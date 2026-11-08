# Dateiformat `DAT` (Grafik-Container)

Kennzeichnung: **[B]** = bestätigt (Beleg: Code-Adresse in `DEMO.EXE`, beobachteter Wert, Dateioffset),
**[V]** = Vermutung. Adressen sind Original-Adressen (ELF-Abbild, obj1 ab 0x10000, obj3 ab 0x80000;
im Rekompilat `loc_XXXXX`). Aufrufkonvention Watcom-Register (EAX, EDX, EBX, ECX).

Werkzeug: `tools/formats/bs_dat.py` (`list`, `check`, `info`, `export`). Stand 2026-11-08, geprüft an
`DAT` der CD (137 430 236 Byte) und `INTRO/DAT` (323 890 Byte).

## 1. Überblick

- `DAT` ist **kein Chunk-Container mit Verzeichnis**. Die Datei ist eine lückenlose Folge von
  Rohdaten-Einträgen („Ressourcen“). Es gibt keinen Dateikopf, keine Längenfelder zwischen den
  Einträgen und keinen Index in `DAT` selbst **[B]** (siehe §2).
- Die **Adressierung steht in den Skripten** (`CODE`): Der Befehl `LOADRAW` (Opcode 0x10) enthält
  Dateioffset, Länge und Ziel-Handle. Die Engine liest den Eintrag unverändert in den Speicher
  **[B]** (§3).
- Was ein Eintrag ist, entscheidet der Befehl, der das Handle danach benutzt (`COPY_PAL`,
  `COPY_VIRTUAL`, `SET_SPRITE`, `SET_MAUS_AREA` …). Die Formate sind aber am Inhalt eindeutig
  erkennbar (§4).
- Die frühere Beobachtung „RW-Chunks Typ 0–4“ (`docs/inventory.md` §3.2) betrifft nur einen Teil:
  „RW“ ist der Kopf der gepackten Sprites (§5). Die Häufigkeiten dort enthielten Zufallstreffer.

Gesamtbild nach `bs_dat.py check` **[B]**:

| Typ | Einträge | Byte | verschieden | Inhalt |
|---|---:|---:|---:|---|
| `RW4` | 721 | 67 703 740 | 253 | Animationen: mehrere gepackte Einzelbilder (§5) |
| `RAW` | 1 931 | 45 876 149 | 639 | Rohbild mit 16-Byte-Kopf (Raumbilder, Mauszeiger, Sprites, Masken) (§6) |
| `RW0` | 3 537 | 11 260 678 | 2 557 | gepacktes Einzelbild, Zeilentabelle 4 Byte (§5) |
| `RW1` | 160 | 3 824 267 | 160 | gepacktes Einzelbild, Zeilentabelle 8 Byte (große Bilder) (§5) |
| `FNT` | 104 | 3 598 192 | 1 | Zeichensatz (§9), identisch mit `INV/F.FNT` |
| `PCX` | 284 | 3 243 906 | 241 | ZSoft-PCX für Raummasken MAU/SIZ/LEV (§7) |
| `FLC` | 17 | 1 831 422 | 17 | Autodesk-FLC-Animation (§10) |
| `PAL` | 386 | 91 882 | 146 | Palettenausschnitt (§8) |
| **Summe** | **7 140** | **137 430 236** | 4 014 | = Dateigröße, 0 Fehler |

3 126 Einträge (59 966 881 Byte, 44 %) sind byte-gleiche Kopien eines anderen Eintrags **[B]** (MD5).
Jeder Raum hat seine eigenen Kopien, z. B. von Sues Laufanimationen und vom Zeichensatz.

## 2. Aufbau der Datei

**[B]** Jeder Eintrag wird von genau einem `LOADRAW`-Befehl genau eines Skripts geladen (7 140
Einträge, 7 384 `LOADRAW`-Befehle; manche Skripte laden denselben Eintrag mehrfach). Die Einträge
liegen ohne Lücke und ohne Überlappung von Offset 0 bis Dateiende.

- Ermittlung: `LOADRAW`-Muster in allen Skripten von `CODE`, dann Kette ab Offset 0, bei der jedes
  Eintragsende auf den Anfang eines anderen Eintrags fällt. An keiner Stelle gibt es zwei mögliche
  Fortsetzungen. Gegenprobe mit dem linearen Disassembler `tools/formats/bs_code.py`: dieselben
  7 140 (Offset, Länge)-Paare, keine Abweichung **[B]**.
- **Reihenfolge:** `DAT` ist nach Skripten geordnet. Die 110 Skripte mit `LOADRAW` belegen je einen
  zusammenhängenden Block, in der Reihenfolge der Records in `CODE` (`TOWN1` ab 0, dann `RADIO`,
  `FIGARO`, `HOTEL` …). Innerhalb eines Skripts stehen die Einträge in der Reihenfolge der
  `LOADRAW`-Befehle, außer in `SUMPF` und `HüTTE` **[B]**. `rwap1996` (Kopf) und `CHEAT` laden nichts.
- **Größe:** Der erste Record von `CODE` (`rwap1996`, Länge 0) trägt bei +0x12 die erwartete Größe
  von `DAT` (u32). Die Engine liest diese 0x20 Byte nach 0x924FC und vergleicht in 0x12AA8
  `filelength(DAT)` (0x55CA0) mit `[0x9250E]`; bei Abweichung Fehlermeldung „Datenfilegrösse nicht
  korrekt !“ (0x80EC4) über 0x28610 und Rückkehr mit 0 **[B]**. Werte: `CODE` 0x083104DC = 137 430 236, `INTRO/CODE` 0x0004F132 =
  323 890 **[B]**.
- **Anzahl Handles:** dieselbe Kopfzeile, +0x16 (u16) → `[0x92512]`, `LOADRAW` bricht bei Handle ≥
  diesem Wert ab (0x14EB4, Meldung 0x81450) **[B]**. `CODE`: 1 230, `INTRO/CODE`: 2. Alle Handles im
  Spiel liegen darunter **[B]**.

`INTRO/DAT` ist genauso aufgebaut: 2 Einträge (Bild 639×479 bei 0, Palette 256 Farben bei 323 120)
**[B]**.

## 3. Wie die Engine Einträge lädt

`LOADRAW` = Skriptbefehl 16, Handler 0x14E70 **[B]**:

```
10  <u32 Offset in DAT>  <u32 Länge>  <u16 Handle>
```

1. `lseek(DAT, Offset, SEEK_SET)` (0x14E96 → 0x55EB2), Handle der Datei in `[0xA685C]`.
2. Länge 0 → Fehler 0x81554. Handle ≥ `[0x92512]` → Fehler 0x81450.
3. Speicher der Länge holen (0x28980), Zeiger nach `[0xA6838 + 4·Handle]`, dann
   `read(DAT, Zeiger, Länge)` (0x15041 → 0x55BA5). Keine Umwandlung beim Laden.
4. Mit Debug-Bit `[0xA6F94] & 0x10` schreibt die Engine „LOADRAW Handle … DateiOffset … DATA“ mit den
   ersten 8 Byte ins Protokoll (0x814D0).

Laufzeitbeleg **[B]** (Port, Spielstart in `TOWN1`, Protokoll der Host-`lseek`/`read` über eine
LD_PRELOAD-Bibliothek im Scratchpad): `lseek 0 / read 24022`, `lseek 24022 / read 32065`,
`lseek 56087 / read 41868` … bis `lseek 1810089 / read 87525`. Das sind genau die Einträge Nr. 0–61
(Block `TOWN1`); einzelne Einträge werden übersprungen (bedingte `LOADRAW`), der Mauszeiger
0x5D6E7 (1 040 Byte) wird zweimal geladen.

Weitere Zugriffe auf `DAT`: `PLAY_ANIM_FILE` (Befehl 50, 0x175F0) kann ein FLC direkt aus `DAT`
abspielen (Flags-Byte ohne Bit 0x02/0x10 → u32 Offset, `lseek` bei 0x1769E, Spieler 0x1F980 mit dem
Dateihandle) **[B]** im Code. Kein Skript benutzt diese Form; alle 17 FLCs werden mit `LOADRAW`
geladen und über ein Handle abgespielt (Bit 0x02) **[B]** (Disassembly aller Skripte).

## 4. Typerkennung am Inhalt

Die Engine prüft das erste Wort des Speicherblocks (z. B. `REMAP_PIC` 0x158F0, `MAKE_MASK`
0x1BC20). Das Werkzeug unterscheidet in dieser Reihenfolge, eindeutig für alle 7 140 Einträge
**[B]**:

| Erkennung | Typ |
|---|---|
| Byte 0–1 = `52 57` („RW“) | gepacktes Sprite, §5 |
| Byte 4–5 = `12 AF` und u32 bei 0 = Länge | FLC, §10 |
| Byte 0–3 = `0A 05 01 08` | PCX, §7 |
| u32 bei 0 = Länge und u32 bei 4 = 1 | Zeichensatz, §9 |
| Byte 0–3 = 0 | Rohbild, §6 |
| sonst: u16 Anzahl, 2 + 3·n ≤ Länge | Palette, §8 |

Im Speicher erzeugt die Engine zusätzlich die Formate `0A 00` (Rohbild nach Umbau) und „SW“
(0x5753, Sprite nach Umbau), siehe §5.4 und §6. In `DAT` kommen sie nicht vor **[B]**.

## 5. Gepackte Sprites „RW“

### 5.1 Kopf (16 Byte) **[B]**

| Off | Typ | Inhalt | Beleg |
|---|---|---|---|
| 0 | char[2] | `RW` | 0x159FF, 0x1BD84 |
| 2 | u16 | Typ 0–3 = Einzelbild mit Zeilentabelle; 4 = Container | Sprungtabellen 0x158CC (Typ 0–4), 0x158E0 (Teilbilder 0–3) |
| 4 | u16 | Breite (Typ 0–3) bzw. Anzahl Teilbilder (Typ 4) | 0x1BF19 → SW+0x0A |
| 6 | u16 | Höhe = Zeilen der Tabelle (Typ 4: 0) | 0x1BF24 → SW+0x0C |
| 8 | i16 | Ankerpunkt x (Typ 4: 0) | 0x1BF09 → SW+2 |
| 0x0A | i16 | Ankerpunkt y (Typ 4: 0) | 0x1BF15 → SW+4 |
| 0x0C | u32 | 0 (in allen 30 852 Bildköpfen) | Beobachtung |

Die Bedeutung von +8/+0x0A als **Ankerpunkt** (Fußpunkt der Figur) ist **[V]**: Werte wie (12, 59)
bei einem 21×60-Bild von Sue passen zum Fußpunkt; die Engine kopiert sie nur um.

### 5.2 Zeilentabelle und Pixeldaten

Nach dem Kopf folgt je Bildzeile ein Eintrag (Größe nach Typ), danach die Pixeldaten. Jeder Eintrag
beschreibt **genau einen sichtbaren Abschnitt** der Zeile: Anfangsspalte x, Länge, Verweis auf die
Bytes und ein Bit „Zeile enthält durchsichtige Pixel“. Die Pixel des Abschnitts sind unkomprimierte
Farbindizes, **0 = durchsichtig**. Links und rechts des Abschnitts ist die Zeile leer.

Der Verweis ist **relativ zur Adresse des Zeileneintrags** (Typ 3: relativ zum Eintrag + 2). Gelesen
in der Treffertest-Routine 0x13170 und den Blittern 0x27710 (deckend) und ab 0x27AA0
(durchsichtig) **[B]**:

| Typ | SW-Format | Eintrag | Felder | Grenzen | Beleg |
|---|---|---|---|---|---|
| 0 | 0x100 | 4 Byte | u16 Verweis (Bit 15 = durchsichtig), u8 x, u8 Länge | Verweis < 32 KiB, x/Länge ≤ 255 | 0x13299, 0x27853 |
| 1 | 0x200 | 8 Byte | u32 Verweis (Bit 31 = durchsichtig), u16 x, u16 Länge | — | 0x132E0, 0x2789A, 0x27C56 |
| 2 | 0x300 | 4 Byte | u32: Bit 0–16 Verweis, 17–24 Länge, 25–30 x, 31 durchsichtig | Verweis < 128 KiB, x ≤ 63, Länge ≤ 255 | 0x1333F, 0x278E2, 0x27CB0 |
| 3 | 0x400 | 6 Byte | u16: Bit 0–11 x, Bit 15 durchsichtig; u32: Bit 0–19 Verweis (ab Eintrag+2), 20–31 Länge | x, Länge ≤ 4095, Verweis < 1 MiB | 0x13388, 0x2792A, 0x27D14 |

- **Durchsichtig-Bit:** Ist es gesetzt, kopiert der Blitter Byte für Byte und lässt 0 aus (0x27DD8 →
  Schleife ab 0x27DFC, prüft auch ganze DWORDs auf 0); sonst `rep movsd` **[B]**. Beobachtet für Typ
  0–2: Bit gesetzt ⇔ Abschnitt enthält eine 0 (in allen 2 325 020 Zeilen) **[B]**. Bei Typ 3 ist das
  Bit in allen 306 669 Zeilen gesetzt, auch ohne 0 **[B]** (Grund offen **[V]**: einfach immer gesetzt).
- **Gemeinsame Pixeldaten:** Zeilen verschiedener Bilder desselben Eintrags zeigen oft auf dieselben
  Bytes (gleiche Abschnitte werden nur einmal gespeichert). In jedem Eintrag deckt die Vereinigung
  aller Abschnitte die Pixeldaten **lückenlos bis genau zum Eintragsende** ab **[B]** (`check`).
- Zeilen mit Länge 0 sind leer. x + Länge ≤ Breite gilt überall **[B]**.

### 5.3 Typ 4: Container (Animation)

```
RW 04 00 <u16 n> 00 … 00           16 Byte, Bytes 6–15 = 0
n × (RW-Kopf Typ 0–3 + Zeilentabelle)   direkt hintereinander
Pixeldaten aller Teilbilder
```

Die Teilbildköpfe stehen ohne Pixeldaten hintereinander; der nächste beginnt bei Kopf + 16 +
Höhe · Eintragsgröße (0x1BF00 liefert genau diesen Zeiger zurück, 0x15AA9 läuft so über alle
Teilbilder) **[B]**. In `DAT` kommen als Teilbilder nur Typ 2 (24 538) und Typ 3 (2 617) vor; einzelne
Bilder (nicht im Container) nur als Typ 0 (3 537) und Typ 1 (160) **[B]**. Größte Maße: Typ 0
1000×504, Typ 1 1000×626, Typ 2 570×360, Typ 3 690×356 **[B]**.

### 5.4 Umbau im Speicher („SW“)

`MAKE_MASK` (Befehl 63, 0x1BC20; Name aus Meldung 0x82754) baut die geladenen Blöcke **an Ort und
Stelle** um, jeder Block nur einmal (sonst Meldung 0x82704) **[B]**:

- RW Typ 0–3 → „SW“ (0x1BF00): `+0 'SW'`, `+2/+4` ← Anker (alt +8/+0x0A), `+0x0A` Breite,
  `+0x0C` Höhe, `+0x0E` Format = (Typ + 1)·0x100. Die Zeilentabelle bleibt, die Verweise bleiben
  gültig (relativ).
- RW Typ 4 → Kopf `SW`, `+0x0A` = Anzahl, `+0x0E` = 0x500; jedes Teilbild wird einzeln umgebaut und
  bekommt ein eigenes Handle (aufeinanderfolgende Handles, 0x1BEAF–0x1BED4).
- Die Bildstruktur der Objekte (`[Objekt+0x38]`) zeigt auf SW+0x0A: Breite, Höhe, Format (Low-Byte
  Bit 0 = gespiegelt), ab +6 die Zeilentabelle (`docs/hotspots.md`) **[B]**.

`REMAP_PIC` (Befehl 26, 0x158F0) addiert einen Wert zu allen Pixeln außer 0 und 0xFF; Ergebnis 0 wird
0xFF. So verschiebt die Engine Sprites in einen anderen Palettenbereich **[B]**. Exportierte Bilder
zeigen deshalb nicht immer die Farben im Spiel.

## 6. Rohbild („RAW“)

```
+0  u16 0          +2  u16 0
+4  u16 Breite     +6  u16 Höhe
+8  i16 Anker x    +0A i16 Anker y      (wie RW, oft negativ, z. B. −399)
+0C u32 ?          (meist 0; 339 Einträge ≠ 0, z. B. 55 704 beim Hauptplatz)
+10 Breite × Höhe Byte, Zeile für Zeile
```

**[B]** für Breite/Höhe/Pixel: `COPY_VIRTUAL` (Befehl 8, 0x139A0) nimmt +4/+6 als Größe des
virtuellen Bildschirms und stellt auf Format 0x0A um (0x13A5D); `MAKE_MASK` macht dasselbe
(0x1BE22) und tauscht dabei die Pixelwerte **0 ↔ 0xFF** (0x1BE59–0x1BE7B). Danach gilt 0 =
durchsichtig wie bei RW. Im Rohbild auf der Platte ist also **0xFF** der durchsichtige Wert **[V]**
(die Umwandlung ist **[B]**). Das Feld +0x0C wird bei beiden Umbauten überschrieben, die Engine liest
es dort nicht **[B]**; Bedeutung offen **[V]**.

Verwendung: Raumbilder (z. B. Nr 54 bei 0x1377CC, 1247×360, `TOWN1`), 1 199 Bilder 32×32 (darunter
der beim Start geladene Mauszeiger 0x5D6E7 **[B]**; dass alle 32×32-Bilder Zeiger sind, ist **[V]**),
Sprites, gelegentlich Masken (siehe §7). Die Rolle steht nur im Skript (`list -v`, Spalte
„Rolle“, Bytesuche **[V]**).

**Überhang [B]:** 17 Rohbilder sind länger als 16 + w·h. Der Rest ist immer genau 0x4000 + w Byte
(16 Einträge, Breiten 639 und 534) oder 0x4000 Byte (1 Eintrag, 832×626 bei 0x32CB273). Die Bilder
mit Breite 639 (statt 640) sind trotzdem mit 639 Byte je Zeile gespeichert (Bild ergibt sich
geometrisch richtig, Autokorrelation maximal bei 639) **[B]**. Der Überhang enthält Bytes, die nach
16-Bit-x86-Code aussehen (`FF 76 06 8D 46 C0 50 6A 40 E8 …`), also vermutlich Speicherreste des
Erzeugerprogramms **[V]**. Die Engine liest nur w·h Byte. `INTRO/DAT` hat dasselbe Muster (639×479,
17 023 Byte Rest) **[B]**.

## 7. Raummasken: PCX

284 Einträge sind vollständige PCX-Dateien: 128 Byte ZSoft-Kopf (`0A 05 01 08`, 1 Ebene),
RLE-Daten, dann `0C` + 768 Byte Palette **[B]** (alle 284 enden genau so). Bytes je Zeile = Breite
oder Breite + 1 (gerade aufgerundet, 65 Einträge).

Die Engine prüft in 0x1DC70: Byte 0 = 0x0A, Version ≥ 5, 8 Bit, 1 Ebene (+0x41), Kodierung 1
(sonst „PCX-…-File ist nich komprimiert“), Größe gleich der Raumgröße (`[0xABA26]`/`[0xABA24]`)
**[B]**. Sie baut eine Zeilenzeigertabelle (höchstens 0x3FF Zeilen) und liest Pixel mit 0x1DF30
direkt aus den RLE-Daten **[B]**. Die Palette am Ende wird nicht benutzt **[V]**.

Drei Befehle nehmen PCX (Typ 0x0A) oder Rohbild (Typ 0, Pixel ab +0x10) **[B]** (Meldungen
0x81820–0x81CF0):

| Befehl | Handler | Maske | Bedeutung |
|---|---|---|---|
| `SET_MAUS_AREA` (32) | 0x16180 | MAU | Klickbereiche, Pixelwert = Bereichsnummer (`docs/hotspots.md`) **[B]** |
| `SET_SIZE` (34) | 0x16400 | SIZ | Bereiche für die Größe der Figur („hat keine Areas“) **[V]** |
| `SET_EBENE` (29) | 0x15DA0 | LEV | Ebenen (vor/hinter) **[V]** |

Alle Masken müssen gleich groß sein wie das Raumbild („mit den Grössen von pic/mau/siz/lev“).
Beispiel `TOWN1`: Bild 0x1377CC, MAU 0x1A5174, SIZ 0x1A97F8, LEV 0x1AD894, alle 1247×360 **[B]**
(Folgebefehle `1D F3 03`, `22 F2 03`, `20 F1 03` im Skript). Zuordnung im Werkzeug über die Bytesuche
nach `<Opcode> <Handle>`: 112 MAU, 99 SIZ, 73 LEV bei PCX **[V]**.

## 8. Palette

```
+0  u16 n          Anzahl Farben (≠ 0)
+2  n × (R, G, B)  je 0–63 (VGA-DAC, 6 Bit)
```

`COPY_PAL` (Befehl 7, 0x138A0; Operanden `u16 Handle, u8 Startindex`) kopiert n·3 Byte nach
0x94A44 + 3·Start, gekürzt auf 256 − Start; n = 0 → Fehler „Palette hat keine Einträge“ (0x810D8)
**[B]**. Alle Werte ≤ 63 **[B]**. Ein Raum setzt seine Palette aus mehreren Stücken zusammen, z. B.
`TOWN1`: 192 Farben ab 0 (0x13758A), 16 ab 192 (0x137558), 16 ab 208 (0x54F30), 31 ab 224
(0x54F62) **[B]** (Disassembly `TOWN1` +0x119CF…).

Zwei Einträge (0x61B4B12, 0x6D1DF54, je 50 Byte) haben n = 15, enthalten aber 16 Farben. Die Engine
kopiert nur 15 **[B]**; die 3 Byte am Ende sind ungenutzt.

## 9. Zeichensatz (FNT)

Alle 104 Einträge sind byte-gleich mit `INV/F.FNT` (34 598 Byte) **[B]** (`cmp`). Aufbau aus
`SET_FONT` (Befehl 31, 0x160A0) und 0x22120 **[B]**:

| Off | Typ | Inhalt |
|---|---|---|
| 0 | u32 | Gesamtlänge (34 598) |
| 4 | u32 | 1 (0x221DC prüft auf 1) |
| 8 | u32 | erstes Zeichen f (0) |
| 0x0C | u32 | Höhe h (23) |
| 0x10 | u32 | Vorschub, wenn keine Breitentabelle (14) — 0x224A4 **[B]** |
| 0x14 | u32 | ? (18) **[V]** |
| 0x18 | u32 | Zeilenlänge der Bitmap s (1414) |
| 0x1C | (256−f) × (u16, u16) | je Zeichen; Wert 0 = Zeichen fehlt (0x2231D ersetzt dann ä/ö/ü durch „ae/oe/ue“) |
| | (256−f) × u16 | Vorschub je Zeichen (0x22476) |
| | (256−f) × u16 | ? **[V]** |
| | h × s Byte | Bitmap, 8 Bit je Pixel |

Länge = 0x1C + 8·(256−f) + h·s **[B]**. Die Zeichen sind nach Latin-1 angeordnet; Text in CP437 wird
vorher umgesetzt (0x84 → 0xE4 ä, 0x94 → 0xF6 ö, 0x81 → 0xFC ü, 0x8E/0x99/0x9A → Ä/Ö/Ü, 0xE1 → 0xDF ß;
0x2224A ff.) **[B]**. Erstes u16 der Zeichentabelle als Breite, zweites als x in der Bitmap: **[V]**
(Werte 14 / 0, 14, 28 … passen).

## 10. FLC

17 Einträge sind unveränderte Autodesk-FLC-Dateien (u32 Länge = Eintragslänge, Magic 0xAF12,
8 Bit) **[B]**. Jede hat einen Präfix-Chunk 0xF100, Frames + 1 Frame-Chunks 0xF1FA (Ringbild);
Teilchunks COLOR_256 (4), DELTA_FLC (7), BYTE_RUN (15), PSTAMP (18) **[B]**. Abgespielt über
`PLAY_ANIM_FILE` mit Handle (0x176E8 → 0x1F980) bzw. `SET_ANIM_HANDLE`/`STEP_ANIM` (Befehle 71/72)
**[B]** (Meldungen 0x82278, 0x822FC). Beispiel 0x906099: 220×185, 2 Frames.

## 11. Werkzeug

```sh
python3 tools/formats/bs_dat.py check  ~/dumps/BazookaSue_extracted/DAT      # Exit 0 = alles dekodiert
python3 tools/formats/bs_dat.py list   ~/dumps/BazookaSue_extracted/DAT -v   # jeder Eintrag
python3 tools/formats/bs_dat.py info   ~/dumps/BazookaSue_extracted/DAT 0x1377CC
python3 tools/formats/bs_dat.py export ~/dumps/BazookaSue_extracted/DAT 54 /tmp/x.ppm --pal-auto
```

- `CODE` wird neben `DAT` gesucht, sonst `--code`.
- `check` prüft: Kette über die ganze Datei, Größe gegen den CODE-Kopf, Handles < Anzahl, und je
  Eintrag das Format vollständig (RW: Köpfe, jede Zeile im Bild und in den Daten, Daten lückenlos
  bis zum Ende; RAW: Größe, Überhang nur 0 / 0x4000 / 0x4000 + w; PCX: RLE genau bis zur Palette;
  PAL: Länge 2 + 3·k, Werte ≤ 63; FNT: Längenformel; FLC: alle Chunks bis zum Ende). Jeder Fehler →
  Exit 1. Getestet auch mit absichtlich beschädigter Kopie (falsche Zeilenadresse, falsche Breite,
  gekürzte Datei → jeweils Exit 1).
- `export` schreibt PPM (P6) an den angegebenen Pfad, nie ins Repo. RW4 als Streifen aller Teilbilder
  (`--frame N` für eines), FLC: erstes Bild mit eigener Palette. Palette: `--pal Nr[@Start]`
  (mehrfach), `--pal-auto` (die `COPY_PAL` des ladenden Skripts, Bytesuche **[V]**), sonst Graustufen.

## 12. Offen

- Bedeutung von RAW +0x0C, FNT +0x14 und der dritten FNT-Tabelle.
- Ankerpunkt RW/RAW +8/+0x0A: Verwendung beim Zeichnen nicht verfolgt (nur Umbau 0x1BF00 belegt).
- SIZ/LEV: genaue Auswertung der Pixelwerte (Skalierung, Ebenen) nicht untersucht.
- Rolle eines Eintrags (Bild/Maske/Sprite) steht nur im Skript; das Werkzeug rät sie per Bytesuche.
  Mit dem CODE-Disassembler (`tools/formats/bs_code.py`) ließe sie sich exakt bestimmen.
- Typ 3: warum das Durchsichtig-Bit immer gesetzt ist.
