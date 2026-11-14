# Skript-Container `CODE` und Bytecode der Black Box Engine

Stand 2026-11-08 (Phase 4). Werkzeug: `tools/formats/bs_code.py` (`list`, `check`, `dis`, `stats`).
Belege sind Adressen in `DEMO.EXE` (Original-Adressen, wie die Labels in `build/recomp/seg01.inc`).
**[B]** = aus dem Handler-Code oder durch die vollständige Dekodierung belegt, **[V]** = Vermutung.

Prüfung `python3 tools/formats/bs_code.py check CODE INTRO/CODE` (Exit-Code 0) **[B]**:

| Datei | Records | Skripte | Byte | Befehle | Sprungziele | davon daneben | Laufpunkt-Tabellen |
|---|---:|---:|---:|---:|---:|---:|---:|
| `CODE` | 112 | 111 | 1 524 618 | 263 103 | 74 940 | 0 | 99 (2866 Byte) |
| `INTRO/CODE` | 2 | 1 | 2 185 | 372 | 110 | 0 | 0 |

Jedes Skript dekodiert linear exakt bis zu seinem Ende. Alle Sprungziele treffen einen Befehlsanfang,
alle `LOAD_SCRIPT`-Ziele einen Record-Anfang, alle CRCs stimmen. Das stützt die Operandenlängen
unabhängig von der Code-Lektüre.

## 1. Container

Die Datei ist eine Folge von Records ohne Verzeichnis. Jeder Record hat einen Kopf von 0x20 Byte,
direkt danach folgen `Länge` Byte Bytecode. Hinter dem letzten Record steht ein Abspann
`Compiled with Scr v1.83 (c) Axel Plinge` (`INTRO/CODE`: v1.80), ohne Nullbyte. Die Engine liest ihn nie.

### 1.1 Kopf (0x20 Byte, little endian) **[B]**

| Offset | Typ | Inhalt | Beleg |
|---|---|---|---|
| 0x00 | u32 | Länge des Bytecodes | Loader 0x1DFC0 liest den Kopf nach 0x9271C, `[0x9271C]` = Skriptlänge |
| 0x04 | u32 | DOS-Zeitstempel (Low-Word Uhrzeit, High-Word Datum), alle 23.01.1997 | Werte plausibel; die Engine liest das Feld nicht **[V]** für die Bedeutung |
| 0x08 | u8 | immer 1 | nicht ausgewertet |
| 0x09 | char | `S` (Spiel), `P` (Intro) | nicht ausgewertet |
| 0x0A | char[8] | Name, mit Leerzeichen aufgefüllt | 0x1E00B kopiert 8 Zeichen nach 0xABA34 und entfernt Leerzeichen am Ende |
| 0x12 | u32 | CRC-32 über den Bytecode | 0x1E0CF vergleicht mit 0x28EE0 (Tabelle 0x86958, Polynom 0xEDB88320, Start 0, kein Schluss-XOR); Fehler „Checksummen-Fehler“ |
| 0x16 | u16 | Anzahl Handles | s. 1.2 |
| 0x18 | u16 | Anzahl Variablen | s. 1.2 |
| 0x1A | u16 | Anzahl Sample-Slots | s. 1.2 |
| 0x1C | 4 Byte | immer 0 | |

Länge 0 → „Script hat keine Anweisungen“ (0x1E131).

### 1.2 Record 0 `rwap1996`: globaler Kopf **[B]**

Record 0 hat Länge 0 und dient als Dateikopf. Beim Start liest 0x12967 die ersten 0x20 Byte nach
0x924FC:
- +0x12 ist hier **keine CRC, sondern die Größe von `DAT`**: 0x12AA8 vergleicht sie mit der
  Dateilänge („Datenfilegrösse nicht korrekt“). Wert `CODE`: 137 430 236 = Größe `DAT`; `INTRO/CODE`:
  323 890 = Größe `INTRO/DAT`.
- +0x16 (0x92512) = Größe der Handle-Tabelle [0xA6838] (dwords); `LOADRAW`/`FREE` prüfen dagegen.
- +0x18 (0x92514) = Größe des Variablenfelds [0xA6844] (dwords), mindestens 0xCC.
- +0x1A (0x92516) = Sample-Slots, höchstens 200 („Zu viele wav-handles“).

In Record 0 stehen jeweils die Maxima über alle Skripte. In den Skript-Records stehen dieselben Felder
für das einzelne Skript (Handles = höchstes benutztes Handle + 1, Samples = höchster Slot + 1,
Variablen = höchste Variable + 2; nachgezählt mit dem Disassembler). Die Engine wertet sie dort nicht
aus **[B]** (der Loader liest nur Länge, Name, CRC).

### 1.3 Wie ein Skript gefunden wird **[B]**

Es gibt keine Namenssuche. Skripte werden über ihren **Datei-Offset in `CODE`** geladen:
- Start: 0x12D7B ruft `load_script(0x20)` (0x1DFC0), also Record 1 `CHEAT` (Intro: `INTRO`).
  `CHEAT` lädt Musik und springt mit `LOAD_SCRIPT` zum ersten Raum.
- Raumwechsel: Befehl 0x17 `LOAD_SCRIPT <u32 Offset>`. Offset 0 beendet das Spiel (0x156E0: `test edx, edx`
  → PC = Endmarke). Vor dem Laden gibt 0x18DC0 alle Samples frei.
- Laden aus Spielstand: 0x18D30 lädt erneut den Offset aus [0xABB32] (merkt sich 0x1DFC0).
- Ein Raum = ein Record. Die 110 Records nach `CHEAT` sind alle Ziel mindestens eines `LOAD_SCRIPT`;
  `CHEAT` wird nur beim Start geladen.

## 2. Virtuelle Maschine

| Zustand | Ort | Beleg |
|---|---|---|
| Skriptbasis, Länge | [0xA6860], [0x9271C] | Hauptschleife 0x13045 |
| PC (absolute Adresse) | [0xA6848] | Endmarke 0x86824 = Prozess/Skript beendet ohne Fehler |
| Variablen (int32) | [0xA6844] + 4·Nr | Befehle 0x02, 0x06, 0x29, 0x33, 0x34, 0x36, 0x3B, 0x58 |
| Handles (Zeiger auf geladene Daten) | [0xA6838] + 4·Nr | `LOADRAW`, `FREE` |
| „Punkt“ X/Y (int32, Weltkoordinaten) | [0xA6830], [0xA6834] | Positionsregister für Sprites, Text und Treffertest |
| aktuelles Sprite | [0xA6864] | `SET_ACTUAL_SPRITE` |
| Sprites/Objekte | 0xA7310 + 0x46·Nr | wie `docs/hotspots.md` |
| Sample-Slots | 0xA447C + 0x1D·Nr | `docs/sound.md` |

**Sprünge** sind u32 relativ zur Skriptbasis (`PC = [0xA6860] + rel`) **[B]**.

**Prozesse** **[B]**: kooperatives Multitasking, bis zu 30 Prozesse (0x135F0, Meldung mit 0x1E), je
0x128 Byte ab 0x9273C in einer Ringliste. Felder: +0x08 Nummer, +0x0C/+0x10 Wartebeginn/-dauer (PIT-Takte),
+0x14/+0x18 gesicherter Punkt, +0x1C gesicherter PC, +0x20 GOSUB-Tiefe, +0x24 GOSUB-Stapel (20),
+0x74 FOR-Tiefe, +0x78/+0xCC FOR-Rücksprung/Zähler (20), +0x120 aktuelles Sprite, +0x124 Wartefunktion.
`YIELD` (0x30, 0x16F60) sichert den Zustand und geht die Ringliste ab dem nächsten Prozess durch
(eigene Schleife 0x16FD3, dieselbe wie 0x130C0, das beim laufenden Prozess beginnt). Ein Prozess ist
bereit, wenn `Zeit − Wartebeginn ≥ Wartedauer` (vorzeichenlos, Zeit [0x8774C]). Der erste bereite
Prozess ohne Wartefunktion läuft mit seinem Bytecode weiter. Hat ein bereiter Prozess eine
Wartefunktion, wird sie aufgerufen, und die Suche geht beim nächsten weiter; der Bytecode dieses
Prozesses läuft erst wieder, wenn die Wartefunktion ihren Zeiger gelöscht hat **[V]** (Löschen nicht
einzeln belegt). Ist keiner bereit, kreist die Schleife, bis die Zeit reicht (aktives Warten).

**Engine-Variablen** **[B]** (Zugriffe der Engine auf [0xA6844]):
- var[5] (+0x14): `WAIT_SAMPLE` setzt sie bei Rechtsklick auf 1 (Satz überspringen).
- var[6] (+0x18): beim Start 1, wenn Sound aktiv ist (0x12DA1); das Optionsmenü schaltet sie per Klick um
  (0x1B254, `xor 1`). Die Skripte spielen Sprache nur bei var[6] = 1, sonst zeigen sie Text (§4). Bedeutung
  „Sprachausgabe an/aus“ **[V]** (Verhalten [B], Beschriftung im Menü nicht geprüft).
- var[2]/var[3] (+0x08/+0x0C): Bildnummer/Status nach `PLAY_ANIM_FILE` und `STEP_ANIM`.
- var[0] Bits 0/1 und var[4] Bit 0 werden im Menü bzw. von 0x4C abgefragt (Zweck offen).

## 3. Befehle

Operanden direkt hinter dem Opcode, little endian. Kürzel: `b` u8, `w` u16, `v` u16 Variable, `h` u16
Handle, `n` u16 Sample-Slot, `S` u8 Sprite, `P` u8 Prozess, `d` i32, `u` u32, `j` u32 Sprungziel
(relativ), `o` u32 Offset in `CODE`, `f` u32 Offset in `DAT`, `z` nullterminierte Zeichenkette
(DOS-Codepage). Die Länge stammt aus dem Handler; Fehlerpfade (PC → Endmarke) sind nicht mitgezählt.
Name: **B** = Name steht in einer Fehlermeldung des Handlers (`docs/symbols.md` §2), sonst eigener
Name **[V]**. Die Operandenlänge ist für alle 91 Befehle **[B]**. Die Spalte „Anzahl“ zählt die
Vorkommen in `CODE` und `INTRO/CODE` zusammen.

| Nr | Handler | Name | Operanden | Len | Bedeutung | Anzahl |
|---|---|---|---|---:|---|---:|
| 0x00 | 0x13550 | BREAKPOINT | – | 1 | Meldung „Breakpoint in Script“ und Ende **[B]** | 0 |
| 0x01 | 0x135F0 | START_PROCESS | j P | 6 | neuen Prozess mit Nummer P bei j anlegen, übernimmt den Punkt **[B]** | 4221 |
| 0x02 | 0x136E0 | ADD_VAR | v d | 7 | var += d **[B]** | 540 |
| 0x03 | 0x13720 | MOVE_POINT | d d | 9 | Punkt += (dx, dy) **[B]** | 14819 |
| 0x04 | 0x13760 | IF_AREA | b j | 6 | Treffertest 0x13170 am Punkt; ist es Maskenbereich b → springen **[B]** | 1192 |
| 0x05 | 0x137D0 | IF_OBJECT | b j | 6 | dasselbe für Objekt-ID b **[B]** | 1655 |
| 0x06 | 0x13840 | IF_VAR_EQ | v d j | 11 | var == d → springen **[B]** | 21780 |
| 0x07 | 0x138A0 | COPY_PAL | h b | 4 | Palette aus Handle ab Farbe b übernehmen **[B]** | 389 |
| 0x08 | 0x139A0 | COPY_VIRTUAL | h | 3 | Hintergrundbild setzen (Größe muss zu Maske/Ebenen passen) **[B]** | 125 |
| 0x09 | 0x13BD0 | DEBUG | b [+8] | 2/10 | Unterbefehle, s. 3.1 | 1414 |
| 0x0A | 0x14BD0 | RETURN | – | 1 | aus GOSUB zurück; ohne GOSUB Prozess beenden **[B]** | 7718 |
| 0x0B | 0x14C50 | SET_FADE_LEVEL | v | 3 | [0xABC52] = (var >> 2) & 63 **[B]**, Helligkeitsstufe **[V]** | 786 |
| 0x0C | 0x14C80 | FOR | u | 5 | Schleifenzähler = u, Rücksprung hinter den Befehl **[B]** | 414 |
| 0x0D | 0x14D20 | GOSUB | j | 5 | Unterprogramm (Stapel 20) **[B]** | 14099 |
| 0x0E | 0x14DA0 | GOTO | j | 5 | Sprung **[B]** | 31210 |
| 0x0F | 0x14DC0 | KILL_PROCESS | P | 2 | Prozess P beenden (auch sich selbst) **[B]** | 3368 |
| 0x10 | 0x14E70 | LOADRAW | f u h | 11 | u Byte ab Offset f aus `DAT` in Handle h laden **[B]** | 7386 |
| 0x11 | 0x15200 | FREE | h | 3 | Handle freigeben **[B]** | 817 |
| 0x12 | 0x15320 | WAIT_LBUTTON_DOWN | – | 1 | wiederholt sich (PC−1, YIELD), bis [0x86944] Bit 0 gesetzt ist **[B]**; linke Taste **[V]** | 231 |
| 0x13 | 0x15390 | WAIT_LBUTTON_UP | – | 1 | dasselbe, bis Bit 0 frei **[B]** | 225 |
| 0x14 | 0x15400 | WAIT_RBUTTON_DOWN | – | 1 | Bit 1 gesetzt **[B]** | 218 |
| 0x15 | 0x15470 | WAIT_RBUTTON_UP | – | 1 | Bit 1 frei **[B]** | 218 |
| 0x16 | 0x154E0 | MOV_SPRITE | h b | 4 | aktuelles Sprite: Bild h, Priorität b, an den Punkt **[B]** | 1097 |
| 0x17 | 0x156E0 | LOAD_SCRIPT | o | 5 | Raumwechsel: Skript bei Offset o laden; 0 = Spielende **[B]** | 253 |
| 0x18 | 0x15720 | NEXT | – | 1 | Zähler−1, ≠ 0 → zurück zum FOR **[B]** | 414 |
| 0x19 | 0x157B0 | FADE_PAL | – | 1 | 63 Überblendstufen der Palette 0x94A44 berechnen (Stufe s nach +(63 − s)·0x300), Helligkeit oder getönt ([0xA6F95] Bit 0); setzt nichts in den DAC **[B]** | 108 |
| 0x1A | 0x158F0 | REMAP_PIC | h b | 4 | Farbindizes des Bildes um b verschieben **[B]** | 3777 |
| 0x1B | 0x15CC0 | DEL_SPRITE | S | 2 | Sprite entfernen **[B]** | 473 |
| 0x1C | 0x15D30 | SET_ACTUAL_SPRITE | S | 2 | aktuelles Sprite wählen **[B]** | 512 |
| 0x1D | 0x15DA0 | SET_EBENE | h | 3 | Ebenen-Datei (LEV) setzen **[B]** | 100 |
| 0x1E | 0x15FF0 | SET_EXAMINE | h j | 7 | Auswahlpunkt (Bild h, Ziel j) anhängen, max. 4 **[B]** | 429 |
| 0x1F | 0x160A0 | SET_FONT | h | 3 | Zeichensatz setzen **[B]** | 104 |
| 0x20 | 0x16180 | SET_MAUS_AREA | h | 3 | Mausmaske (MAU) setzen → [0xA6F60] **[B]** | 116 |
| 0x21 | 0x163D0 | APPLY_FADE_LEVEL | – | 1 | Palette Nr. [0xABC52] aus 0x94A44 setzen **[B]** | 787 |
| 0x22 | 0x16400 | SET_SIZE | h | 3 | Größen-/Tiefenkarte (SIZ) setzen **[B]** | 110 |
| 0x23 | 0x166F0 | SET_SPRITE | S h b | 5 | Sprite S anlegen: Bild h, Priorität b, am Punkt; wird aktuelles Sprite **[B]** | 1877 |
| 0x24 | 0x168B0 | SET_SPRITE_EBENE | b | 2 | Priorität des aktuellen Sprites **[B]** | 4 |
| 0x25 | 0x16920 | SET_SPRITE_HANDLE | h | 3 | Bild des aktuellen Sprites wechseln **[B]** | 17642 |
| 0x26 | 0x16A60 | POINT_FROM_SPRITE | S | 2 | Punkt = Bezugspunkt von Sprite S **[B]** | 33 |
| 0x27 | 0x16C10 | ADD_SUEANIM | h b b | 5 | Eintrag in Sues Animationstabelle (max. 20) **[B]** | 527 |
| 0x28 | 0x16CD0 | SET_TEXT | z | var | Textzeile anhängen (6-Zeilen-Puffer 0xA0DD4, max. 99 Zeichen) **[B]** | 8746 |
| 0x29 | 0x16E50 | SET_VAR | d v | 7 | var = d (Reihenfolge Wert, Variable!) **[B]** | 15279 |
| 0x2A | 0x16E80 | SET_WALKPOINTS | j | 5 | Laufpunkt-Tabelle bei j (Daten, §3.3) **[B]** | 99 |
| 0x2B | 0x16EF0 | SET_POINT | d d | 9 | Punkt = (x, y) **[B]** | 6096 |
| 0x2C | 0x16F20 | SET_POINT2 | d d | 9 | identischer Code wie 0x2B **[B]** | 0 |
| 0x2D | 0x16F50 | EXAMINE_MENU | – | 1 | Auswahlpunkte als Sprites 50.. zeigen, auf Klick warten, Prozess springt zum Ziel des gewählten Punkts **[B]**; Dialog-/Themenwahl **[V]** | 395 |
| 0x2E | 0x17310 | WAIT | u | 5 | Prozess wartet u·1193 PIT-Takte (= u ms) und gibt ab **[B]** | 24144 |
| 0x2F | 0x17350 | WAIT_RANDOM | u u | 9 | Wartezeit = Zufall(a−b) + b **[B]** | 51 |
| 0x30 | 0x16F60 | YIELD | – | 1 | an den nächsten Prozess abgeben **[B]** | 24302 |
| 0x31 | 0x173B0 | UPDATE_SPRITE | – | 1 | aktuelles Sprite neu einordnen/zeichnen **[B]** | 17959 |
| 0x32 | 0x17590 | PLAY_ANIM_FILE | X | var | FLC abspielen, s. 3.2 **[B]** | 26 |
| 0x33 | 0x17C10 | COPY_VAR | v v | 5 | var2 = var1 **[B]** | 20 |
| 0x34 | 0x17CA0 | IF_VAR_GT | v d j | 11 | var > d (vorzeichenbehaftet) → springen **[B]** | 7 |
| 0x35 | 0x17D00 | BREAK | – | 1 | Schleifenzähler = 1 **[B]** | 0 |
| 0x36 | 0x17D50 | IF_VAR_LT | v d j | 11 | var < d → springen **[B]** | 358 |
| 0x37 | 0x17DB0 | MUSIC_START | – | 1 | geladene Musik starten **[B]** | 33 |
| 0x38 | 0x17E50 | MUSIC_STOP | – | 1 | **[B]** | 34 |
| 0x39 | 0x17EF0 | SAMPLE_PLAY | n | 3 | Effekt-Sample einmal, Lautstärke Effekte [0xABC38], Mitte **[B]** | 3088 |
| 0x3A | 0x184B0 | SAMPLE_STOP | n | 3 | **[B]** | 39 |
| 0x3B | 0x186C0 | GET_POINT | v v | 5 | varX = Punkt X, varY = Punkt Y **[B]** | 0 |
| 0x3C | 0x18D30 | GAME_MENU | – | 1 | Inventar-/Optionsmenü (Speichern/Laden, Inventar-Grafiken) **[B]** | 199 |
| 0x3D | 0x1BAE0 | SCROLL_TO | d d | 9 | Bildausschnitt nach (x, y); bei laufender Textanzeige ([0xABC51]) 50 ms warten und wiederholen **[B]** | 28 |
| 0x3E | 0x1BB70 | SCROLL_BY | d d | 9 | Bildausschnitt um (dx, dy) **[B]** | 1 |
| 0x3F | 0x1BC20 | MAKE_MASK | h h | 5 | Bilder von Handle 1 bis 2 ins Sprite-Format umbauen (Typ 0 → 0x0A mit Pixeltausch 0 ↔ 0xFF, `RW` → `SW`, Unterbilder als neue Handles); der Name täuscht **[B]** | 1252 |
| 0x40 | 0x1BFA0 | POINT_FROM_MOUSE | – | 1 | Punkt = Mausposition + Scroll **[B]** | 320 |
| 0x41 | 0x184F0 | SAMPLE_LOAD | n z | var | WAV-Datei (relativ zu `WAV/`) in Slot n laden **[B]** | 5505 |
| 0x42 | 0x18680 | SAMPLE_FREE | n | 3 | **[B]** | 5379 |
| 0x43 | 0x17DD0 | MUSIC_LOAD | z | var | MIDI laden (Zeichenkette geht ganz an `bs_glue_music_load`) **[B]**; erstes Zeichen ein Typbuchstabe (`C…MID`) **[V]** | 34 |
| 0x44 | 0x17E70 | MUSIC_UNLOAD | – | 1 | **[B]** | 0 |
| 0x45 | 0x18720 | SPRITE_FLAG1_ON | S | 2 | Sprite+0x42 Bit 0 setzen **[B]**, Zweck offen | 39 |
| 0x46 | 0x18750 | SPRITE_FLAG1_OFF | S | 2 | Bit 0 löschen **[B]** | 3 |
| 0x47 | 0x18780 | SET_ANIM_HANDLE | h h | 5 | FLC aus Handle 1 als Einzelbild-Animation in Handle 2 **[B]** | 16 |
| 0x48 | 0x18990 | STEP_ANIM | h w | 5 | Animation auf Bild w setzen/weiterschalten **[B]** | 22 |
| 0x49 | 0x18AF0 | SPRITE_FULLRECT_ON | S | 2 | Objekt+0x0D Bit 0x40: ganzes Rechteck anklickbar **[B]** | 2 |
| 0x4A | 0x18B20 | SPRITE_FULLRECT_OFF | S | 2 | **[B]** | 0 |
| 0x4B | 0x18B50 | SUE_ANIM_STEP | b | 2 | nächstes Bild von Sue, Richtung b & 3, Größe aus SIZ **[B]** | 435 |
| 0x4C | 0x15860 | FADE_PAL_OPT | – | 1 | var[4] Bit 0: Farben 0–0xDF auf Tönung 0x3A, dann 63 Helligkeitsstufen; sonst wie 0x19 **[B]** | 0 |
| 0x4D | 0x16AD0 | SET_SPRITE_TEXT | – | 1 | Punkt = (x + w/2, y + h − 32) des aktuellen Sprites **[B]**, Textposition des Sprechers **[V]** | 163 |
| 0x4E | 0x16B50 | WAIT_SAMPLE | n | 3 | warten, bis Sample n ausgespielt ist oder geklickt wird; Rechtsklick → var[5] = 1 **[B]** | 5267 |
| 0x4F | 0x17FC0 | SAMPLE_LOOP | n | 3 | wie 0x39, Schleife (Slot+0x10 = 1) **[B]** | 37 |
| 0x50 | 0x18560 | LOAD_STEP_SOUNDS | z | var | Schrittgeräusche `<z>A.WAV`/`<z>B.WAV` in die zwei Sonder-Slots **[B]** | 90 |
| 0x51 | 0x18090 | SAMPLE_PLAY_PV | n b b | 5 | einmal, Panorama b1, Lautstärke b2 (skaliert mit [0xABC38]) **[B]** | 122 |
| 0x52 | 0x18180 | SAMPLE_LOOP_PV | n b b | 5 | dasselbe als Schleife **[B]** | 53 |
| 0x53 | 0x18270 | SAMPLE_SET_PAN | n b | 4 | Panorama Slot +0x0F **[B]** | 0 |
| 0x54 | 0x182D0 | SAMPLE_SET_VOL | n b | 4 | Lautstärke Slot +0x0C = [0xABC38] · b / 127 **[B]** | 0 |
| 0x55 | 0x18340 | CD_PLAY | b | 2 | CD-Titel b (nur mit CD-Laufwerk) **[B]** | 1 |
| 0x56 | 0x183D0 | CD_STOP | – | 1 | **[V]** (springt nach 0x10750) | 1 |
| 0x57 | 0x183E0 | SPEECH_PLAY | n | 3 | wie 0x39, aber Lautstärke **Sprache** [0xABC37] **[B]** | 2305 |
| 0x58 | 0x17C60 | RANDOM | u v | 7 | var = Zufall(u) (0x13140) **[B]** | 334 |
| 0x59 | 0x17E90 | MUSIC_DUCK | – | 1 | Musiklautstärke sichern, auf 0x10 setzen **[B]** | 2 |
| 0x5A | 0x17ED0 | MUSIC_RESTORE | – | 1 | gesicherte Lautstärke zurück **[B]** | 1 |
| 0x5B–0xFF | 0x135A0 | – | – | – | „Unbekannter Befehl“, Abbruch **[B]** | 0 |

Kein Befehl liest Operanden über eine Hilfsfunktion; alle Handler verschieben [0xA6848] selbst.
Sonderfälle der Länge **[B]**: `IF_AREA`/`IF_OBJECT` überspringen 5 Byte auf beiden Wegen (0x137BD:
+5 ohne Treffer; mit Treffer +1, dann +4 oder Sprung). `FREE` und `SET_ANIM_HANDLE` lesen das Handle,
bevor `FREE` es weiterschaltet. `LOADRAW` ruft `FREE` mit dem PC auf dem Handle und setzt selbst
+2. `CD_PLAY` überspringt das Byte auch ohne CD (0x183BD).

### 3.1 `DEBUG` (0x09), Unterbefehle **[B]** für die Länge

Unterbefehl u8; nur 0x5D und 0x5E lesen danach 4 × u16. Andere Werte → „DEBUG %d … nicht unterstützt“.

| Unter | Ziel | Name | Bedeutung |
|---|---|---|---|
| 0x00, 0x0C | 0x144B6 | NOP | nichts **[B]** |
| 0x02 | Wartefunktion 0x1C600 | WALK_TO | Sue läuft zum Punkt (Wegsuche 0x1D7F0), Prozess wartet **[B]**; 1005 Mal benutzt |
| 0x06 | 0x13ED0 | TEXT_CLEAR | Textanzeige entfernen, Zeilenpuffer leeren **[B]** |
| 0x07 | 0x13C7E | TEXT_SHOW | Zeilenpuffer mit der Schrift 0xA1054 ins Textbild [0xA6F8C] zeichnen (Zeilen auf die Ansichtsbreite gekürzt, je Zeile zentriert), als Sprite 0xAB958 0x20 unter dem Punkt, im Bild gehalten **[B]** |
| 0x08 | 0x13F59 | SCROLL_FOLLOW | Punkt näher als 200 (mit Merker 300) bzw. 140 (238) am Rand der Ansicht: je Aufruf 1 Pixel waagerecht bzw. ½ Pixel senkrecht dorthin scrollen (Festkomma mit Rest, 0x23DA0) **[B]** |
| 0x1A | 0x1410B | SUE_POS_STORE | Sues Lage ([0xA6F78], [0xA6F84] Festkomma ÷ 256) nach 0x949EC/0x949EE, [0xABA2E] = 0 **[B]** |
| 0x5D | 0x1413A | CLEAR_RECT | `x y w h` mit Farbe 0 füllen **[B]** |
| 0x5E | 0x141C9 | SET_VIEW | `w w w w` an 0x1E8B0 **[V]** |
| 0x5F | 0x14229 | RESET_VIEW | 0x1E8B0(0,0,0,0) **[V]** |
| 0x60 | 0x14257 | TESTDUMP | Bildschirm nach `TEST.DAT` **[B]**, Entwicklerhilfe |
| 0x61–0x63 | 0x144C0 ff. | INFO, SHOW_MASK, SHOW_SIZE | Debug-Anzeigen (`X:%d Y:%d siz:%d …`) **[V]** |

### 3.2 `PLAY_ANIM_FILE` (0x32) **[B]**

Der Handler setzt die Wartefunktion 0x175F0 und gibt ab; diese liest die Operanden über den
gesicherten PC (Prozess+0x1C): Flags u8; Bit 0x20 → u32 Bildzeit in ms (sonst 100); dann
Bit 0x10 → Dateiname `z` (FLC-Pfad aus der Konfiguration + Name), sonst Bit 0x02 → u16 Handle,
sonst u32 Offset in `DAT`. Bits 0x04/0x08 wählen eine eigene Palette (0xA0AD4), Bit 0x01 wird beim
Abspielen ausgewertet.

### 3.3 Eingebettete Daten: Laufpunkte **[B]**

Der Compiler legt die Laufpunkt-Tabellen in den Code und springt darüber: `GOTO E`, danach eine oder
mehrere Tabellen, `E:` geht der Code weiter. Aufbau (ausgewertet in 0x1BFD0): u16 Anzahl, dann je
`u16 x, u16 y`. Die Engine streicht beim Laden Punkte, die nicht auf begehbarer Fläche liegen, und
verändert dabei die Tabelle im geladenen Skript. Das Werkzeug findet die Tabellen über die Ziele aller
erreichbaren `SET_WALKPOINTS` (Ablaufverfolgung) und gibt sie als Daten aus; der Verweis steht oft erst
hinter der Tabelle. In 3 von 99 Tabellen passt die Anzahl nicht zur Länge (`POLICE`, `BIBLIO`:
ein Punkt mehr gezählt; `GUEST1`: einer weniger). Andere eingebettete Daten gibt es nicht.

## 4. Sprache, Text, Hotspots

- **Sprache:** `SAMPLE_LOAD n "<Ordner>\<Name>.WAV"`, `SPEECH_PLAY n`, `WAIT_SAMPLE n`, `SAMPLE_FREE n` **[B]**.
  Die Datei steht im Klartext im Skript, das Verzeichnis `WAV/` kommt aus der Konfiguration.
- **Text zu jeder Sprachzeile ist vorhanden [B]:** Alle 2305 `SPEECH_PLAY` stehen hinter
  `IF_VAR_EQ var[6], 1`; der andere Zweig enthält dieselbe Äußerung als `SET_TEXT`-Zeilen und ruft eine
  Textroutine auf (`SET_SPRITE_TEXT` über dem Sprecher, `DEBUG.TEXT_SHOW`, Wartezeit, `TEXT_CLEAR`).
  Nachgezählt über alle Skripte, keine Ausnahme. Dass der Text wörtlich dem WAV entspricht, ist
  **[V]** (nicht abgehört). Für Untertitel genügt es, beim Abspielen eines Sprach-WAVs die `SET_TEXT`-
  Zeilen des Nachbarzweigs anzuzeigen. Der Sprecher ergibt sich aus dem Sprite vor `SET_SPRITE_TEXT`
  bzw. dem ersten Buchstaben des WAV-Namens.
- **Hotspots:** `IF_AREA`/`IF_OBJECT` testen den **Punkt** [0xA6830/0xA6834], nicht direkt die Maus.
  Vorher steht meist `POINT_FROM_MOUSE`. Mit dem Disassembler lassen sich die abgefragten Nummern
  exakt bestimmen (statt der Byte-Suche in `docs/hotspots.md`). Weitere Klickziele entstehen durch
  `EXAMINE_MENU` (Sprites 50 ff.).
- **Raumwechsel:** `LOAD_SCRIPT` mit Record-Offset (§1.3).

## 5. Offene Punkte

- Bedeutung von var[0], var[4] und der vielen Skript-Variablen (Spielzustand).
- DEBUG 0x08/0x1A/0x5E/0x5F genauer; Flags-Bits von `PLAY_ANIM_FILE` außer 0x02/0x10/0x20.
- Nie benutzte Befehle in `CODE`: 0x00, 0x2C, 0x35, 0x3B, 0x44, 0x4A, 0x4C, 0x53, 0x54.
- Toter Code: Mit der Ablaufverfolgung aus `bs_code.py` lässt sich unerreichbarer Bytecode finden
  (`docs/cut_content.md`).
