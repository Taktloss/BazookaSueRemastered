# Ersatz von Original-Funktionen (Phase 4)

Ziel: Funktionen des rekompilierten Originals Stück für Stück durch lesbaren C++-Code ersetzen.
Jede ersetzte Funktion wird im laufenden Spiel gegen das Original geprüft.

## Mechanismus

- `recomp/x64/instruction_replacements.sci` setzt an den Anfang der Original-Funktion:
  `call bs_hook_<adr>`, `cmp byte [bs_hook_skip], 0`, bei ≠ 0 `RET`, sonst weiter mit dem
  Original (der ersetzte erste Befehl wird wiederholt).
- `src/runtime/bridge.asm`: `bs_hook_<adr>` legt die Gastregister als `Regs` ab und ruft
  `bs_hook_dispatch(id, Regs*)` (`src/ersatz/dispatch.cpp`). Stacklage wie bei `SR_CheckTimer`.
- `bs_call_guest_regs` ruft eine übersetzte Funktion mit allen Registern auf (für den Vergleich).
- Das Original bleibt über einen Alias erreichbar (`global_aliases.sci`: `bs_orig_<adr>`).

## Betriebsarten (`BS_ERSATZ`)

| Wert | Wirkung |
|---|---|
| `an` (Standard) | nur der Ersatz läuft |
| `aus` | nur das Original läuft |
| `selbsttest` | wie `pruefen`, zusätzlich Zufallsfälle (`src/ersatz/selftest.cpp`): beim ersten Haken 4000 für das Sprite-Kopieren (alle Formate, gespiegelt/ungespiegelt) und 3000 erzeugte FLC-Bilder (alle Chunk-Arten, mit Zuschnitt, Quellversatz und Farbversatz), 1000 für Helligkeit und DAC, sobald eine Schrift geladen ist 1000 für die Textausgabe (Zufallstexte mit Umlauten in CP437 und Latin-1, Steuerzeichen, Schlüsselfarbe) |
| `pruefen` | beide laufen. Verglichen werden Register und die angegebene Speicherwirkung; Abweichungen kommen ins Log (die ersten 20 je Funktion), beim Beenden steht eine Zählung. Das Spiel läuft mit dem Ergebnis des Originals weiter. |

Im Prüfmodus läuft das Original ohne innere Ersatzhaken (z. B. 0x1DF30 innerhalb von 0x13170).
Neben dem Gastspeicher wird bei jedem Aufruf auch der Zustand des nachgebildeten VGA-DAC (Palette,
Lese-/Schreibzeiger) gesichert, zurückgesetzt und verglichen; er liegt auf der Host-Seite.

Für den Bildspeicher (Host-Seite) gibt es eigene Bereiche (`host` im Tabelleneintrag). Unter Windows ist
das Fenster bei 0xA0000 eine Kopie der eingeblendeten Bank (`platform/vmem`). Direkte Schreibzugriffe
gehen deshalb über `vesa::vram_write`, das auch die Kopie nachführt. Sonst überschriebe das
Zurückkopieren beim nächsten Bankwechsel die Ausgabe. Der Prüfmodus gleicht Kopie und Bildspeicher
vor und nach jedem Lauf ab **[B]**: Ohne das meldete Wine 1274 von 3420 Ausgaben als abweichend.

**Ausgaben aufzeichnen** **[B]**: Im Prüfmodus gibt der Ersatz Bereiche nicht selbst aus
(`update_area` zeichnet nur auf). Die Aufrufe von 0x26660 im Original fängt der Haken ab. Beide
Listen werden verglichen, Bereich und Sammel-Bit eingeschlossen. Aufgezeichnet werden nur wirksame
Aufrufe (Zwischenspeicher [0x868C0] ≠ 0, Ausgabe [0xABF02] ≠ 0). Die Kopierroutinen melden beim
Zusammensetzen Bereiche bei gesperrter Ausgabe, und das Original ruft sie dort über den Haken auf,
der Ersatz direkt. Beim Prüfen von 0x26660 selbst zählt sein eigener Einstieg nicht. Für
Selbsttests mit erfundenen Daten führt `set_trace_only` die Ausgaben des Originals nicht aus. Sonst
zeichnete 0x26660 erfundene Sprites. Seit der Einführung werden auch die Ausgaben von Text
zeichnen, den Kopierroutinen und `DEL_SPRITE` verglichen, alle ohne Abweichung.

**Externe Aufrufe** **[B]**: Die Soundfunktionen (0x11840 abspielen, 0x118B0 anhalten, 0x117F0
freigeben) sind im Port C++ (`glue.cpp`, über `external_procedures.sci`). Ihre Wirkung (Stimmen,
Mixer) liegt außerhalb des Gastspeichers und lässt sich nicht zurücksetzen. `glue.cpp` gibt
jeden Aufruf an `glue_call`. Im Lauf des Originals wird er mit Registern und dem Slot vorher und
nachher aufgezeichnet und ausgeführt. Der Ersatz ruft `external_call`; im Prüfmodus vergleicht
das mit der Aufzeichnung (Funktion, EAX, Slot vorher) und spielt den Slot nachher nach, statt ein
zweites Mal abzuspielen. Außerhalb des Prüfmodus ruft es die Glue-Funktion direkt. Im Selbsttest
(`set_trace_only`) wird auch im Original nur aufgezeichnet, es erklingt nichts.

`bs_call_guest_regs` legt die Register nach dem Aufruf in der festen Ablage `bs_call_guest_result`
ab. Vorher stand der Zeiger auf die Register in einem Heimplatz des Stackrahmens. Unter Win64
benutzen die SR-Hilfsroutinen für Port-Ein-/Ausgabe genau diese Plätze als Zwischenspeicher, und der
erste Vergleich einer Originalfunktion mit `out` (0x23CF0) stürzte unter Wine ab **[B]**.

## Ersetzte Funktionen

| Original | Ersatz | Inhalt | Prüfung |
|---|---|---|---|
| 0x13170 | `hit_test` | Treffertest Maus → Objekt (pixelgenau, Formate 0x100–0x400, roh) bzw. Bereich der Mausmaske | Speicher: 0xA6F64, 0xA6F68, 0xA6870, 0xABA2A, 0xABA2C. Register nicht: die drei Aufrufer lesen danach nur 0xABA2A/0xABA2C **[B]** |
| 0x1DF30 | `mask_row_value` | Wert an x in einer RLE-Zeile der Mausmaske (Format 1) | alle Register |
| 0x27710 | `blit_opaque` | Sprite deckend in den Bildpuffer [0x868BC] (Formate 0–4, Spiegelung, Beschnitt links), meldet das Rechteck an 0x26660 | Zeilen des Zielpuffers; Register nicht (Aufrufer 0x27310/0x27540 laden neu) **[B]** |
| 0x27AA0 | `blit_transparent` | wie oben, Farbe 0 durchsichtig, außer in Zeilen ohne Löcher-Bit | wie oben |
| 0x284A0 | `copy_rect` | Rechteck aus dem Zielpuffer in ein Bild kopieren | Zielbild bis zur letzten Zeile |
| 0x27310 | `compose` | Weltausschnitt zusammensetzen: Hintergrund (0x284A0), dann Zeichenliste [0x86874] (über +0 verkettet, Endmarke 0x8682C) von hinten nach vorn; Spiegelbits des Objekts (+8) werden kurz ins Sprite übernommen; sichtbar wenn (+0x0C & 0xF) = 1; Quellversatz +0x16/+0x1A | Bildpuffer (Stack-Argument) |
| 0x26660 | `update_rect` | geänderten Bereich auf den Ausschnitt [0xABCA4…] beschneiden, auf 4 Pixel ausrichten, in Streifen über den Zwischenspeicher [0x868C0, 0x868C4) zusammensetzen und mit 0x269F0 ausgeben; Stack-Bit 0 = nur sammeln | Zeiger 0xABCC4 und Zwischenspeicher |
| 0x202E0 | `flc_frame` (`flc.cpp`) | nächstes FLC-Bild dekodieren (Chunks 4, 7, 11, 12, 13, 15, 16; 0xF100 übersprungen) direkt ins Zielbild des Film-Datensatzes, mit Zuschnitt, Quellversatz und Farbversatz; schneller Pfad bei genauer Passung merkt sich das geänderte Rechteck (+0x43…+0x4F). Rückgabe Bit 0 Pixel, Bit 1 Palette. Eigenheiten des Originals (zugeschnittenes DELTA_FLC nur erste Zeile, DELTA_FLI mit Spaltenversatz je Zeile, 16-Bit-Übertrag beim Farbversatz) sind nachgebildet, Liste im Dateikopf | alle Register; Lesezeiger, Änderungsrechteck, Palette ab dem Farbversatz, Zielbild |
| 0x224C0 | `text_width` (`text.cpp`) | Breite eines Textes: CP437-Umlaute → Latin-1, fehlende Umlaut-Glyphen als „ae“/„Ae“/„AE“/„ss“, Zeichen unter dem ersten Zeichen der Schrift übersprungen | alle Register (EDX endet mit DL = DH = 0) |
| 0x22820 | `draw_text` (`text.cpp`) | Text zeichnen: Schriftart 0 (1 Bit, Farbe aus dem Aufruf) oder 1 (8 Bit, optional Schlüsselfarbe → Farbe), x-Versatz- und Vorschubtabelle, danach Bereich ausgeben (0x26660). Schriftaufbau im Dateikopf | Zielbild und Zwischenspeicher; Register nicht (Aufrufer 0x22760/0x227C0 und deren Aufrufer lesen EAX–EDX nicht) **[B]** |
| 0x23A40 | `palette_brightness` (`palette.cpp`) | Helligkeitsstufe auf Farben anwenden: 64 = unverändert (& 0x3F), darunter c · s / 64, darüber c + (63 − c) · (s − 64) / 64 (arithmetisch geschoben), Ergebnis 6 Bit | alle Register, Zielfarben |
| 0x23AF0 | `palette_tint` (`palette.cpp`) | Getönte Stufe: L = cc·r + cd·g + ce·b ([0x868CC..CE], 16 Bit), je Kanal a = ck·L / 630 ([0x868C8..CA]), Mischung ((64 − T[s])·a + T[s]·Farbe) / 64 · s / 64 mit Tabelle T (Start 64·256, je Stufe −[0x868CB]·256 und −0x140, nicht unter 0, ÷ 256); Grün und Blau nach dem Schreiben neu gelesen. Stufe über 64 (Original liest hinter seine Tabelle) bleibt beim Original | alle Register, Zielfarben **[B]** |
| 0x23CF0 | `palette_upload` (`palette.cpp`) | Farben in den VGA-DAC schreiben (3C8h Index, 3C9h je Kanal), direkt an `gfx/vga` statt über die Ports | alle Register, DAC-Zustand |
| 0x27540 | `blit_opaque_clipped` | auf das Zielbild [0x868BC] zuschneiden (links/oben verschiebt Spalte und erste Zeile im Sprite), dann deckend kopieren wie 0x27710. Die Geschwister 0x275D0 (durchsichtig) und 0x27660 (Rechteck) sowie 0x274E0/0x27500/0x27520 sind toter Code **[B]** | ganzes Zielbild; Register nicht (Aufrufer 0x1A32F, 0x1A818, 0x1B29A, 0x1B428, 0x1B4D0 lesen EAX–EDX nicht) **[B]** |
| 0x269F0 | `screen_output` (`screen.cpp`) | Bild auf den Bildschirm: dieselben Bänke und Versätze wie das Original (auch der Wechsel mitten in der Zeile), aber direkt in den Bildspeicher statt über Fenster A und int 10h 4F05h. Eingeblendete Bank und [0xABC78] bleiben unverändert und damit stimmig. Andere Fenstergeometrie als die des Ports → Original | Bildspeicher (Host); Register nicht (Aufrufer lesen nur ECX) **[B]** |
| 0x21C30 | `screen_fill` (`screen.cpp`) | Rechteck füllen: zuschneiden (links/oben auf 0, rechts auf [0xABC7C], unten auf [0xABC74]), Bänke wie 0x269F0, aber nur [0xABC80] als Versatz. Zeilen im Fenster in 16-Byte-Blöcken mit dem Muster c·0x01010101 aus dem ganzen Doppelwort, Rest und Zeilen über das Fensterende mit dem unteren Byte (bei Farben > 255 verschieden) **[B]** | Bildspeicher; Register nicht (einziger Aufrufer 0x21B20 sichert alle) **[B]** |
| 0x135F0 … 0x1BFA0 | Skriptbefehle (`script.cpp`) | 76 Befehle. Erster Block, 17 VM-Befehle: `ADD_VAR`, `MOVE_POINT`, `IF_VAR_EQ/GT/LT`, `RETURN`, `SET_FADE_LEVEL`, `FOR`, `GOSUB`, `GOTO`, `NEXT`, `SET_VAR`, `SET_POINT`, `SET_POINT2`, `COPY_VAR`, `BREAK`, `GET_POINT` (`docs/formats/code.md` §3). Zweiter Block: `IF_AREA`/`IF_OBJECT` (Treffertest 0x13170 als Ersatz am Punkt), `SET_ACTUAL_SPRITE`, `SET_SPRITE_EBENE`, `POINT_FROM_SPRITE`, `SET_SPRITE_TEXT`, `SPRITE_FLAG1_ON/OFF`, `SPRITE_FULLRECT_ON/OFF`, `WAIT`, `WAIT_RANDOM`, `RANDOM` (Zufall 0x13140 = Watcom-`rand()` mit Startwert [0x90F14], `% n` vorzeichenbehaftet). Prozesse: `START_PROCESS` (freien Datensatz aus [0xA684C] hinter dem laufenden einhängen), `KILL_PROCESS` (anderen Prozess aushängen; der einzige Prozess beendet sich → Endmarke). Ohne freien Datensatz übernimmt das Original. Prozesswechsel: `YIELD` sichert den Zustand im Datensatz (Sprite, Punkt, PC, FOR-Rücksprung und -Zähler der aktuellen Tiefe) und lädt den des nächsten bereiten Prozesses; `EXAMINE_MENU` setzt davor nur die Wartefunktion 0x17020 und läuft in denselben Code (kein eigener Haken). `RETURN` ohne `GOSUB` und `KILL_PROCESS` auf sich selbst hängen den Prozess aus und wechseln ebenso (der einzige Prozess → Endmarke). `WAIT_LBUTTON_DOWN/UP`, `WAIT_RBUTTON_DOWN/UP`: Maus lesen; passt Bit 0 bzw. 1 von [0x86944] nicht oder ist [0xABC50] gesetzt, PC zurück auf den Opcode, Wartezeit 0 ab jetzt, abgeben. `WAIT_SAMPLE`: ohne Maustaste weiter (PC + 2), wenn [0xA6F94] Bit 2 gesetzt, [0x85C89] = 0 oder die Dauer des Slots (+0x19 seit +0x15) um ist, sonst wiederholen wie oben. Alle diese Befehle übernimmt der Ersatz nur, wenn sofort ein Prozess ohne Wartefunktion bereit ist (siehe 0x130C0); `WAIT_SAMPLE` mit gedrückter Taste (Schleife bis zum Loslassen) bleibt Original. Sprites setzen: `SET_SPRITE`, `SET_SPRITE_HANDLE`, `UPDATE_SPRITE`. Bild aus dem Handle (Typ 0x0A/0x0B/`SW`), Tiefe am Fußpunkt aus der Ebenen-Datei (0x1E970: Format 0 roh, 1 über 0x1DF30), einordnen über den Ersatz von 0x271B0. `UPDATE_SPRITE` gibt bei Animationen (Typ 0x0B) mit gleicher Lage und Priorität nur das Änderungsrechteck des nächsten Bildes aus (oder nichts, wenn das Bild gleich bleibt). Ungültiges Handle, leeres Sprite und Ebenenformat ≥ 2 (dort liest die Engine ein zufälliges Registerbyte) übernimmt das Original. `DEBUG` (Unterbefehle, `docs/formats/code.md` §3.1): 0x00/0x0C nichts; 0x02 `WALK_TO` setzt die Wartefunktion 0x1C600 (als Adresse des rekompilierten Codes, wie der Fixup im Original) und gibt ab wie `YIELD`, nur wenn sofort ein anderer Prozess ohne Wartefunktion bereit ist; 0x06 `TEXT_CLEAR` nimmt das Textsprite 0xAB958 aus der Liste, gibt seinen Bereich aus wie 0x23980 und leert die sechs Zeilen ab 0xA0DD4 und [0xAB990]; 0x07 `TEXT_SHOW`: Zeilen 5 bis 0 ab 0xA0DD4 mit der Schrift 0xA1054 auf die Ansichtsbreite [0xABCAC] − [0xABCA4] kürzen (0x22210, `fit_text` in `text.cpp`: passt das nächste Zeichen nicht, kommt dort eine 0 hin, bei ersetzten Umlauten an die Stelle des Umlauts), alten Text entfernen wie 0x23980, Textbild [0xA6F8C] löschen (Zeilen · längste Breite · Zeilenhöhe [0xA105C]), Kopf = Breite/Höhe, Textsprite 0xAB958 (Priorität 0xFE, Art 1) mittig 0x20 unter dem Punkt im Bild gehalten, jede Zeile mittig über dem Punkt und im Textbild gehalten mit Farbe 0 zeichnen wie 0x22760 (Ausgabe gesperrt, Ziel = Textbild), dann einsortieren und ausgeben wie 0x27120; [0xABC51] = 1 auch bei leerem Text. Ohne Textbild, mit Schriftart > 1 oder nicht eingehängtem alten Sprite übernimmt das Original. 0x08 `SCROLL_FOLLOW` (im Spiel fast alle Aufrufe): liegt der Punkt näher als 200 (bei gesetztem Merker [0xABC5F] 300) am linken oder rechten Rand der Ansicht, Schritt ∓/±256, sonst 0 und Merker aus; senkrecht ebenso mit 140/238, ±128 und [0xABC57]. Schritt zum Rest [0xABA30]/[0xABA32] (s16) addieren, Ganzteil (÷ 256 abgeschnitten) als Verschiebung, Rest (% 256 mit Vorzeichen) bleibt; scrollen über 0x23DA0 als Original; hat sich die Ansicht trotz Schritt nicht bewegt, Merker aus. 0x1A `SUE_POS_STORE`: [0xA6F78] >> 8 und [0xA6F84] >> 8 nach 0x949EC/0x949EE, [0xABA2E] = 0. Andere Unterbefehle, `TEXT_CLEAR` ohne Zeichensatz ([0xA6F8C] = 0, Fehler) oder mit nicht eingehängtem Sprite übernimmt das Original. `SCROLL_TO x y` und `SCROLL_BY dx dy` (je s32): Merker [0xABC5F]/[0xABC57] und Rest [0xABA30]/[0xABA32] löschen, an (x, y) bzw. um (dx, dy) ab [0xABCC8]/[0xABC84] scrollen (0x23DA0 als Original); wird Text angezeigt ([0xABC51]), PC zurück auf den Opcode, Wartezeit 50 · 1193180 / 1000 Takte ab jetzt, abgeben wie `YIELD` (nur wenn sofort ein anderer Prozess bereit ist). `FADE_PAL` berechnet die 63 Überblendstufen der Palette 0x94A44 (Stufe s nach +(63 − s)·0x300): bei [0xA6F95] Bit 0 getönt (0x23AF0), sonst Helligkeit (0x23A40), davor bei [0xA6F94] Bit 7 die Farben 0–0xDF selbst auf Tönung 0x3A. `COPY_VIRTUAL` setzt das Hintergrundbild: Rohdaten (u16 0) werden zum Bild mit Kopf ab +0xA umgeschrieben (+0 = 0xA, +2/+4 = alte +8/+0xA, +0xA/+0xC = Breite/Höhe, +0xE = 0), Typ 0xA/0xB hat ihn schon; Raumgröße setzen, Scroll-Lage [0xABA30], [0xABA32], [0xABC57], [0xABC5F] auf 0, dann die Ansicht 0x24310 als Original (EAX bleibt aus ihr stehen). Im Prüfmodus laufen Haken, die solcher Originalcode innerhalb des Ersatzes erreicht, als Original, und 0x26660 wird nur aufgezeichnet, weil der Originallauf schon ausgegeben hat. Ebenso werden dort Füllen 0x21C30 und Streifenausgabe 0x269F0 (nur Bildschirm und VESA-Bank) und das Warten auf den Strahlrücklauf 0x23820/0x23850 ausgelassen: Sonst löschte der zweite Lauf den Bildschirm ohne Neuzeichnen (Raumwechsel schwarz, nur Sprites „wischen“ ihn frei) und wartete beim Scrollen doppelt (Ruckeln). Die Rücklauf-Funktionen sind nur dafür gehakt und laufen sonst immer als Original. Was solcher Originalcode relativ verändert, muss in den Bereichen des Ersatzes liegen, sonst wirkt es doppelt: 0x23DA0 verschiebt [0xABC80] und Sprite-Felder (Sprite 0 +0x0E/+0x1E) um die Scrollweite; ohne sie in den Bereichen von `SCROLL_TO`/`SCROLL_BY` und `DEBUG` 0x08 stand das Bild im Prüfmodus nach dem Spielstart verschoben und größtenteils schwarz. Zum Eingrenzen schaltet `BS_ERSATZ_OHNE=1BAE0,13BD0` (Adressen hex) einzelne Ersetzungen ab. Verglichen wird ohne die VESA-Bank [0xABC78], die zur Ausgabe gehört. `SET_WALKPOINTS` setzt die Laufpunkt-Tabelle (Basis + j) und berechnet die Wege; `SET_SIZE` setzt die Größenkarte wie `SET_EBENE` (Tabelle 0xA347C, [0xA6F5C], [0xABC5D], ohne [0xA6870] im PCX-Fall), dann Wege und Spanne; eine leere Karte (Fehler) erkennt `covers` vorab. `SET_EBENE` und `SET_MAUS_AREA` (gemeinsam `set_map`, Maus: Tabelle 0xA237C, [0xA6F60], [0xABC5C]): Karte als PCX (Format 1, Zeilen nach 0xA117C) oder Rohdaten (u16 0, Breite/Höhe +4/+6, Format 0) setzen; Fehler übernimmt das Original, `covers` rechnet 0x1DC70 dafür ohne zu schreiben vor. Sound: `SAMPLE_PLAY`, `SAMPLE_LOOP`, `SPEECH_PLAY` (Lautstärke [0xABC38] bzw. [0xABC37], roh 0x7F, Mitte 0x40), `SAMPLE_PLAY_PV`, `SAMPLE_LOOP_PV` (Panorama p, Lautstärke [0xABC38] · v / 127, roh v) stellen den Slot (0x1D Byte ab 0xA447C) ein, spielen über `glue.cpp` ab und tragen die Startzeit [0x8774C] an +0x15 ein; `SAMPLE_STOP` und `SAMPLE_FREE` rufen nur die Glue-Funktion. `MAKE_MASK` baut die Bilder der Handles h1..h2 ins Sprite-Format um: Typ 0 → 0x0A (Kopf umstellen, Pixel 0 ↔ 0xFF), `RW` Art < 4 → `SW` (0x1BF00), Art ≥ 4 → `SW` Art 5, die Unterbilder werden als neue Handles ab h2 + 1 eingetragen. Andere Typen (Fehler), doppelt eingetragene Bilder (beim zweiten Mal schon umgebaut, also Fehler), Debug-Ausgabe und h2 = 0xFFFF übernimmt das Original. Verglichen werden die ganze Handle-Tabelle und die Blöcke aller Bilder. `COPY_PAL` kopiert n Farben aus dem Handle ab Farbe b nach 0x94A44 (gekürzt auf 256 − b) und Farbe 0 zusätzlich an 0x94D41; leeres Handle und n = 0 übernimmt das Original. `SUE_ANIM_STEP` schaltet Sue (Sprite 1) weiter: Fußpunkt = Lage + Bezugspunkt; im Raum Größenstufe [0xABC55] aus der Größenkarte [0xA6F5C] (Wert − [0xABC61]) · [0xA6F58] / [0xABC5B] und Priorität aus der Ebene; neues Bild aus Tabelle 0xA0A5C[Stufe] + [0x86823] + (b & 3), einordnen. Kartenformat ≥ 2, Teiler 0 und leeres Handle übernimmt das Original. `MOV_SPRITE` wie `SET_SPRITE` für das aktuelle Sprite. `APPLY_FADE_LEVEL` lädt Palette [0xABC52] aus 0x94A44 über den Ersatz von 0x23CF0. `ADD_SUEANIM` und `SET_EXAMINE` hängen Einträge an (0xA0A5C, höchstens 20; 0xA0A44, höchstens 4, Ziel = Basis + j); volle Tabellen (Fehler) übernimmt das Original. `REMAP_PIC`: Farben eines Bildes um d verschieben. Die Pixel liegen je nach Typ (0, 0x0A, `RW`, `SW` mit Arten und Unterköpfen) an anderer Stelle, bei `RW`/`SW` bis zum Blockende (Blockgröße wie 0x28A60: Speicherliste [0x86940], sonst [p−8]). Typ 0: 0xFF bleibt, sonst + d. Sonst: 0 bleibt, 0xFF wird d, Ergebnis 0 wird 0xFF. Leeres Handle, unbekannter Typ, Arten mit zufälligem EAX als Länge und Längen über 4 MiB (negativ gerechnet) übernimmt das Original. Verglichen wird der ganze Heap-Block des Bildes, nicht nur der berechnete Bereich. `SET_TEXT`: Zeilen des Textpuffers 0xA0DD4 (6 × 100) schieben, neue Zeile 0 (höchstens 99 Zeichen). Ist sie mit der Schrift 0xA1054 breiter als [0x86950] + 1 oder fehlen Schrift oder Zielbild, übernimmt das Original. `script_covers` misst dafür die künftige Zeile in einem eigenen Puffer mit dem Ersatz der Textbreite. Dritter Block: `POINT_FROM_MOUSE` (Maus + Scroll), `DEL_SPRITE` (aus der Liste nehmen, alten Bereich über 0x26660 ausgeben, im Prüfmodus nur durch das Original). Leeres Sprite bei `SET_ACTUAL_SPRITE`/`SET_SPRITE_EBENE`/`SET_SPRITE_TEXT` ist ein Fehlerpfad → Original. Fehlerpfade (Stapelüberlauf, `NEXT`/`BREAK` ohne `FOR`) übernimmt das Original (`covers` im Tabelleneintrag) | VM-Zustand 0xA6830–0xA686B, Blendstufe 0xABC52, Prozessdatensatz, genannte Variablen, genanntes oder aktuelles Sprite, rand()-Startwert, Ergebnis des Treffertests; Register nicht (beide Aufrufstellen laden EAX neu, Handler sichern den Rest) **[B]** |
| 0x130C0 | `process_switch` (`script.cpp`) | Prozesswechsel ab dem laufenden Prozess: die Ringliste entlang, der erste mit abgelaufener Wartezeit (Zeit − Beginn ≥ Dauer, vorzeichenlos) läuft weiter, sein Zustand wird geladen (0x130F8). `YIELD` hat dieselbe Schleife noch einmal ab dem nächsten Prozess (0x16FD3) **[B]**. Ersetzt ist nur der Fall ohne Nebenwirkung: Der erste bereite Prozess hat keine Wartefunktion (+0x124). Hat er eine (Code der Engine: Laufen, Menü, Film), oder ist nach einer Runde keiner bereit (aktives Warten), übernimmt das Original | VM-Zustand 0xA6830–0xA686B, alle 30 Prozessdatensätze, EAX (endet mit dem FOR-Zähler), EBX–EDX **[B]** |
| 0x28E80 | `mouse_read` (`script.cpp`) | Maus lesen: Zustand direkt aus der Mausnachbildung (`input::mouse::state`) statt über int 33h 03h; Tasten & 7 → [0x86944], x/8 → [0x86948], y/8 → [0x8694C]. Die Engine fragt in Warteschleifen ab, etwa 1,2 Mio. Aufrufe je Sekunde | [0x86944–0x8694F] und alle Register (EAX endet mit y/8) **[B]** |
| 0x15180 | `free_sprites_in` (`script.cpp`) | Vor dem Freigeben (FREE, LOADRAW): jedes der 256 Sprites, dessen Bild in [p, p + Größe) liegt, aus der Liste nehmen, Bereich ausgeben, leeren; EAX wie im Original. Ein passendes, nicht eingehängtes Sprite (Original schriebe an Adresse 4) übernimmt das Original; `covers` sieht dafür die Register über `g_covers_regs` | Sprite-Tabelle, Liste, [0xA6870], Ausgaben über die Aufzeichnung, Register **[B]** |
| 0x15130 | `free_handles_in` (`script.cpp`) | Handles 0..[0x92512]−1 echt innerhalb (p, p + Größe) auf 0; EAX = −4 | Handle-Tabelle, Register **[B]** |
| 0x1DC70 | `pcx_rows` (`script.cpp`) | Raumkarte als PCX erkennen (0x0A, Version ≥ 5, 8 Bit, 1 Ebene), Größe aus dem Fenster mit der Raumgröße [0xABA26/24] abgleichen oder übernehmen, Zeilenzeiger der RLE-Daten (ab +0x80) in die Tabelle EDX. EAX 0 kein PCX, 1 gut, −1 über 0x3FF Zeilen, −2 Größe, −3 nicht RLE; EDX Zeilenzahl | Raumgröße, Tabelle (0x400 Einträge), Register **[B]** |
| 0x1DE10 | `size_range` (`script.cpp`) | Größenkarte [0xA6F5C] (roh oder PCX-RLE nach [0xABC5D]) durchsuchen: [0xABC61] = kleinster Wert ≠ 0, [0xABC5B] = Spanne + 1; EAX 0, wenn alles 0 | [0xABC5B..61], Register **[B]** |
| 0x1BFD0 | `walk_build` (`script.cpp`) | Laufwege: Punkte der Tabelle [0xA682C] außerhalb des Raums oder auf Größe 0 entfernen (der nachgerückte wird wie im Original übersprungen), Abstände aller Paare über 0x1C380 (Bresenham über die Größenkarte; bis zum ersten Feld ≠ 0 sieben Felder mit 0 erlaubt, danach keins → −1; Länge trunc(√(dx² + dy²)), FPU mit Abschneiden), dann Floyd-Warshall in D (u32, 0xA6874, Zeile 0x54) und N (u16, 0xA6F9C, Zeile 0x2A), Index ab 1. D[n][n] des letzten Punkts bleibt wie im Original. Kartenformat ≥ 2 und über 20 Punkte übernimmt das Original | Tabelle, D, N **[B]** |
| 0x271B0 | `place_sprite` (`sprites.cpp`) | Sprite nach Priorität (u16 +0x36) in die Objektliste einordnen (nach vorn hinter den letzten mit Priorität ≥ eigener, nach hinten hinter den letzten mit größerer); nicht eingehängtes Sprite wie 0x27120 ab dem Kopf 0x8682C einsortieren. Dann alten und neuen Bereich ausgeben: als ein Rechteck, wenn es nicht größer ist als beide zusammen, sonst den alten nur gesammelt und den neuen einzeln | Sprite und alle Datensätze der Liste, Ausgaben über die Aufzeichnung; Register nicht (Aufrufer überschreiben EAX oder kehren ohne Ergebnis zurück) **[B]** |
| 0x28EE0 | `crc32` | CRC-32 (Tabelle 0x86958, Startwert 0, ohne Endinvertierung), Prüfsumme der Skripte und Spielstände | alle Register |

`object_pixel` (Teil des Treffertests) nutzt auch die Hotspot-Anzeige (docs/hotspots.md).

## Ergebnis (2026-11-08) [B]

Testlauf: Mausraster über drei Räume, Rechtsklickmenü, Raumwechsel.

- Linux: Treffertest 19 807 Aufrufe, Maskenzeile 11 799, CRC 4, keine Abweichung.
- Windows (Wine): 21 864 / 11 721 / 4, keine Abweichung.
- Sprite-Kopieren: Intro komplett geprüft, 59 736 durchsichtige und 4 deckende Aufrufe, keine
  Abweichung. Im Spiel kommen nur die Formate 0x100, 0x300, 0x400 ungespiegelt vor; der Selbsttest
  deckt den Rest ab: 4000 Fälle, keine Abweichung (Linux und Wine). Gegenprobe mit falscher
  Spiegelung: 1693 Abweichungen.
- Bildausgabe (0x26660 mit Zusammensetzen): Intro komplett 5096 Aufrufe, Testlauf 4551, unter Wine
  3951, keine Abweichung. Gegenprobe (deckend/durchsichtig vertauscht): 3552 Abweichungen.
- FLC-Bild: Intro (Prüfmodus) 1365 Aufrufe, keine Abweichung, unter Wine im Selbsttest ebenso. Das
  Intro nutzt nur den schnellen Pfad (Chunks 4, 7, 15 und Briefmarke 18), der Selbsttest deckt den
  Rest ab: 3000 Fälle, keine Abweichung (Linux und Wine). Gegenproben: falsche Palettenverschiebung
  275, kein Bytetausch bei zugeschnittenen Wortpaaren 4, DELTA_FLI ohne Spaltenversatz 93, falscher
  Lauf im zugeschnittenen BYTE_RUN 87 Abweichungen. Dabei fiel auf, dass die Palette vorher gar nicht
  verglichen wurde (liegt nicht im Heap); der Vergleich nimmt jetzt den Bereich ab dem Farbversatz.
- Textausgabe: im Testlauf ohne Aufruf (Text erscheint vor allem in Dialogauswahlen), Selbsttest mit
  der Systemschrift 0x867E0 (Art 0): 1000 Fälle, keine Abweichung (Linux und Wine). Gegenprobe mit
  falschem Bit: 465 Abweichungen. Schriftart 1 und die zweite Schrift 0xA102C sind noch ungeprüft.
- Palette: Testlauf 64 Helligkeits- und 34 DAC-Aufrufe, Selbsttest 1000 Fälle, keine Abweichung
  (Linux und Wine). Gegenproben: falscher DAC-Wert 525 (Spiel) bzw. 491 (Selbsttest), falsche
  Abdunklung 278 bzw. 216 Abweichungen.
- Sprite zugeschnitten (0x27540): Selbsttest 2000 Fälle mit Lage teils/ganz außerhalb, keine
  Abweichung; Gegenprobe (Zeilenversatz oben vergessen) 66.
- Bildschirmausgabe (0x269F0): Testlauf Linux 3490, Wine 3463 Aufrufe, keine Abweichung. Gegenproben:
  Versatz im normalen Pfad 3490, im Bankwechsel mitten in der Zeile 1411 Abweichungen (der Fall ist
  also häufig). Bildschirmfotos mit und ohne Ersatz byte-gleich (Linux 6 Läufe, Wine). Ein
  einzelner Linux-Lauf zeigte nach einem Klick eine Figur in anderer Animationsphase (30 × 60
  Pixel). Drei Wiederholungen waren wieder gleich, das ist Echtzeit-Schwankung beim Laufen.
- Füllen (0x21C30): im Spiel nur 3 Aufrufe. Deshalb läuft ein Selbsttest auf dem echten Bildspeicher,
  sobald ein VESA-Modus läuft: 1000 Rechtecke (auch außerhalb, Farben > 255) und 1000 Ausgaben mit
  zufälligen Versätzen, Linux und Wine ohne Abweichung. Gegenproben: Blockmuster 100,
  Zuschnitt unten 2, Bankwechsel 27.
- Skriptbefehle: Testlauf Linux 14 344, Wine 13 922 Aufrufe, keine Abweichung. Seltene Befehle
  (`FOR`, `BREAK`, `COPY_VAR`, `IF_VAR_GT/LT`, `GET_POINT`, `SET_POINT2`) kommen dort kaum oder gar
  nicht vor. Deshalb gibt es einen Selbsttest mit erzeugtem Bytecode, eigenem Prozessdatensatz und
  zufälligen Stapeltiefen: 5756 Fälle, keine Abweichung (244 Fehlerfälle gehen ans Original).
  Gegenproben: `>` statt `>=` 54, FOR-Stapel verschoben 309, NEXT ohne Wiederherstellen 64, RETURN
  +1 300. Logisches statt arithmetisches Schieben bei `SET_FADE_LEVEL` ist nach der Maske auf
  6 Bit gleichwertig (0).
- Skriptbefehle, zweiter Block: Testlauf Linux 45080, Wine 44 641 Skriptaufrufe (beide Blöcke) ohne
  Abweichung. Selbsttest jetzt 11 534 Fälle mit zufälligen Sprite-Datensätzen und rand()-Startwerten.
  Dazu kommen 3000 Treffer-Befehle auf dem geladenen Raum: Der Punkt liegt zufällig im Raum oder
  gezielt in einem Objekt-Rechteck, weil der kurze Lauf nie ein Objekt trifft. Die Gegenprobe
  `IF_OBJECT` mit falscher Trefferart fand im Spiel deshalb 0, im Selbsttest 747. Weitere
  Gegenproben: rand-Rest vorzeichenlos 66, halbe Breite per `>>` 106, Bezugspunkt 363, ohne Treffer
  +4 statt +5 1550, Nummernvergleich umgedreht 1450.
- Dritter Block: Maus lesen Linux 52 Mio., Wine 60 Mio. Aufrufe ohne Abweichung (Register
  eingeschlossen). Gegenproben: x/4 statt x/8 55 Mio., EAX 0 55 Mio. `DEL_SPRITE` kommt im Spiel
  6-mal vor, im Selbsttest 410-mal, ohne Abweichung. Gegenproben: Rückzeiger des Nachbarn vergessen
  362 (vorher 4, weil der Test den Nachbarblock nicht neu füllte), aktuelles Sprite nicht
  umgesetzt 322. Bildschirmfotos mit und ohne Ersatz byte-gleich.
- Prozessbefehle: im Spiel 21/2 Aufrufe, im Selbsttest auf dem echten Prozessfeld (zufälliger
  Ring aus 1–8 Prozessen, Freiliste manchmal leer, Nummern 0–10 auch doppelt) 3337 Fälle, keine
  Abweichung, Linux und Wine. Gegenproben: Rückzeiger des Nachfolgers 1473, Sprite nicht
  übernommen 1473, Endmarke ohne Verschiebung 19. Byte- statt Doppelwortvergleich der Nummer ist
  gleichwertig, weil `START_PROCESS` sie als Byte schreibt (0).
- Sprite einordnen (0x271B0): Testlauf Linux 3726, Wine 3683 Aufrufe, Selbsttest 4000 Fälle
  (eigene Liste aus 1–12 Sprites, oft gleiche Prioritäten, neu oder eingehängt, Grenzfälle
  leerer/gleicher/angrenzender alter Bereich), keine Abweichung. Im kurzen Lauf schlugen die
  Gegenproben kaum an (0, 5, 1). Mit dem Selbsttest: Grenze `<` statt `<=` 1006 (erst mit den
  Grenzfällen, vorher 0), alter Bereich nicht gesammelt 2966, Suche nach vorn `>=` 108, nach
  hinten `<=` 258 und Absturz, neues Sprite ohne Schritt zurück Absturz, alte Höhe nicht
  gespeichert 3008. Bildschirmfotos schwanken jetzt auch ohne Ersatz zwischen Läufen
  (Animationsphase, Echtzeit). Je drei Läufe ergaben dieselben Bildvarianten mit und ohne Ersatz.
- Sprite-Befehle: Testlauf Linux 47/2410/2410, Wine 47/2385/2385 Aufrufe (`SET_SPRITE`,
  `SET_SPRITE_HANDLE`, `UPDATE_SPRITE`), keine Abweichung. Der kurze Lauf nutzt weder Animationen
  noch das rohe Ebenenformat (Gegenproben dort 0). Deshalb gibt es einen Selbsttest mit eigenen
  Handles, Bildern, Animationsdaten, roher Ebene und Liste: 4094 Fälle, keine Abweichung (1906
  Fehlerfälle gehen ans Original). Gegenproben: nächstes Bild 35, gleiches Bild 39, Rücksprung 54,
  Änderungsrechteck 98, Ebene roh 250, Bildnummer bei `SET_SPRITE` 566. Gleichwertig, weil
  Breiten nie negativ und Prioritäten Bytes sind: `>>1` statt `/2` am Fußpunkt (0),
  Wort- statt Bytevergleich der Priorität (0).
- `SET_TEXT`: im kurzen Lauf 0 Aufrufe (Text nur ohne Sprachausgabe [V]). Selbsttest mit
  echtem Puffer und echter Schrift, sobald beide geladen sind: 1003 Fälle, keine Abweichung, Linux
  und Wine (1997 zu breite Zeilen gehen ans Original). Gegenproben: 4 statt 5 Zeilen schieben
  2234, Breitengrenze +30 statt +1 42. Die 99-Zeichen-Grenze lässt sich nicht beobachten: Die
  Schrift ist fest 14 Pixel breit, 99 Zeichen ergeben 1386 > 640. Solche Zeilen enden immer im
  Fehlerpfad.
- `REMAP_PIC`: Testlauf Linux und Wine 38 Aufrufe, keine Abweichung. Selbsttest mit Bildern aller
  Typen und Arten: 3041 Fälle, keine Abweichung, Linux und Wine (959 Fehlerfälle gehen ans
  Original). Gegenproben: 0 bleibt nicht 0xFF 1637, 0xFF wird nicht d 2071, Typ 0 ohne 0xFF-Regel
  870, `RW`-Schritt 13, `RW`-Unterart 36, Blockgröße −1 1094 (vorher 0, weil der Vergleich nur
  den berechneten Bereich nahm). `SW`-Schritt, `SW`-Unterkopf und 0x0A-Länge stürzen ab.
- `MOV_SPRITE`, `APPLY_FADE_LEVEL`, `ADD_SUEANIM`, `SET_EXAMINE`: Testlauf Linux 1241/33/7/0, Wine
  1094/33/7/0 Aufrufe, keine Abweichung. `MOV_SPRITE` läuft im Selbsttest der Sprite-Befehle mit
  (jetzt 5121 Fälle), die drei anderen in einem eigenen mit zufälligen Tabellen und Füllständen
  bis über die Grenze: 2554 Fälle, keine Abweichung, Linux und Wine. Gegenproben: Priorität 989,
  Animationstyp 439, Palettenstufe +3 Byte 18 (wenige, Palettenpuffer vermutlich gleichförmig
  [V]), Wort als Byte 907, Grenze 21 statt 20 44, Ziel ohne Basis 645.
- `COPY_PAL`, `SUE_ANIM_STEP`: Testlauf 4/0 Aufrufe (Sue läuft im kurzen Lauf nicht), keine
  Abweichung. `COPY_PAL` im Tabellentest (jetzt 3444 Fälle), `SUE_ANIM_STEP` in einem eigenen mit
  echtem Sprite 1, eigener Liste, Handles, Tabelle, Größenkarte und Ebene: 3741 Fälle, keine
  Abweichung, Linux und Wine. Gegenproben: letzte Farbe 494, Ebene 0 übernommen 419, Feld +0x0C
  3157, PC ohne Tabelle 584, Bezugspunkt y 3099; Stufengrenze, Stufenformel und Raumgrenze
  weichen ab und stürzen dann ab (falsches Handle). Gleichwertig: Kürzung bei n + b > 255 statt
  > 256 (0).
- `MAKE_MASK`: Testlauf Linux und Wine 32 Aufrufe, keine Abweichung. Selbsttest mit 12 Bildern
  (Typ 0, `RW` Art 0–5 mit Unterköpfen, andere Typen, leer, doppelt): 1935 Fälle, keine
  Abweichung, Linux und Wine (1065 Fehlerfälle gehen ans Original). Gegenproben: 0xFF nicht zu 0
  1149, `SW`-Art 1237, neue Handles versetzt 551, Typ-0-Feld +0xE 1154; `SW`-Schritt und fehlende
  Doppelprüfung stürzen ab.
- FREE-Hilfen 0x15180/0x15130: Testlauf Linux und Wine je 120 Aufrufe, keine Abweichung.
  Selbsttest mit eigenem Block, Bildern und Handles an den Grenzen (Anfang, Ende, knapp
  davor/dahinter): 3917 Fälle, keine Abweichung, Linux und Wine. Gegenproben: Sprite am Anfang 618,
  EAX 1142, Bit 6 811, Handle am Anfang 1462, am Ende 1490, EAX 2000; Sprite am Ende stürzt ab
  (nicht eingehängtes Sprite). Das eigentliche Freigeben (0x28AA0), Laden und Sound bleiben beim
  Original, weil ihre Wirkung (DPMI-Speicher, Soundtreiber) sich für den Vergleich nicht
  zurücksetzen lässt.
- Sound-Befehle: Testlauf Linux und Wine `SAMPLE_PLAY_PV` 5, `SAMPLE_LOOP_PV` 2, `SAMPLE_STOP` 1,
  die anderen 0 Aufrufe, keine Abweichung. Selbsttest mit zufälligen Slots, Lautstärken und
  Operanden für alle sieben: 3500 Fälle, keine Abweichung, Linux und Wine. Gegenproben:
  Sprachlautstärke 499, PV-Formel /128 616, Startzeit 1500, Abspielen fehlt 1500, Anhalten statt
  Freigeben 500. Gleichwertig: PC vor statt nach dem Abspielen weitersetzen (0, die Glue-Funktion
  liest den PC nicht).
- PCX-Zeilen 0x1DC70 und `SET_EBENE`: Testlauf Linux und Wine 2/1 Aufrufe, keine Abweichung.
  Selbsttest mit erfundenen PCX (Kopffelder gültig/ungültig, Läufe an und über Zeilengrenzen, über
  0x3FF Zeilen), Rohdaten und anderen Typen, Raumgröße 0/fremd/passend/halb: 2483 Fälle, keine
  Abweichung, Linux und Wine. Gegenproben: Zeilengrenze 0x400 24, Version ≥ 4 36, Format 300,
  nur eine Seite 0 510 und Rohhöhe 86 (beide erst mit den halben Raumgrößen, vorher 0); Lauf ohne
  Wertbyte stürzt ab.
- `SET_MAUS_AREA` und Größenspanne 0x1DE10: Testlauf Linux und Wine je 1 Aufruf, keine
  Abweichung. Im Selbsttest der Raumkarten (jetzt 2883 Fälle, auch leere Karten und Format 2),
  keine Abweichung, Linux und Wine. Gegenproben: Maus-Formatvariable 72, Spanne 1128, kleinster
  Wert 366, RLE-Laufwert 893, Wert 0 mitgezählt 392.
- Laufwege 0x1BFD0, `SET_SIZE`, `SET_WALKPOINTS`: Testlauf Linux und Wine je 1 Befehl, keine
  Abweichung. Selbsttest mit eigenen Räumen (Größenkarte mit Lücken, roh und als PCX, manchmal
  leer), 0–21 Laufpunkte innen und außen: 2514 Fälle, keine Abweichung, Linux und Wine.
  Gegenproben: Anfangstoleranz 182, Toleranz danach 1166, Runden statt Abschneiden 1697,
  Begrenzung 621, Bresenham-Schritt 107, Floyd `<=` 2234, nachgerückten Punkt prüfen 1557.
  Gleichwertig: Diagonale über die Linie statt 0 (0, Punkte liegen immer auf Feldern ≠ 0).
- `COPY_VIRTUAL`: Testlauf Linux und Wine 1 Aufruf, keine Abweichung. Selbsttest mit eigenen
  Bildern (roh, 0xA, 0xB, fremde Typen, Raumgröße 0/0, passend, fremd, eine Seite 0): 142 Fälle,
  keine Abweichung, Linux und Wine. Gegenproben: Kopf vertauscht 67, +0xE nicht gelöscht 67, Typ
  0xB anders 19, Scroll-Lage x/y nicht gelöscht je 142. Strengere Vorabprüfung zeigt nur weniger
  Fälle (97), wie zu erwarten.
- `FADE_PAL` und Tönung 0x23AF0: Testlauf Linux und Wine 1 Aufruf, keine Abweichung. Selbsttest
  Palette jetzt 2540 Fälle (1500 Tönung mit zufälligen Gewichten, an Ort und Stelle und versetzt,
  40 FADE_PAL mit beiden Schaltern), keine Abweichung, Linux und Wine. Gegenproben: Tabellenschritt
  107, Teiler 1435, Grün nicht neu gelesen 10, Gewichte vertauscht 1485, Vorstufe 12, Stufe 40.
- `YIELD`, Prozesswechsel 0x130C0, `WAIT_*BUTTON_*`, `WAIT_SAMPLE`: Testlauf Linux `YIELD` 4430 Aufrufe (683 dem
  Original überlassen), `WAIT_LBUTTON_DOWN`/`WAIT_RBUTTON_DOWN` je rund 1,9 Mio. (37/22 überlassen),
  `WAIT_LBUTTON_UP`/`WAIT_RBUTTON_UP` 6806/6886, `RETURN` 1155 (1 überlassen); Wine `YIELD` 4427
  (684), die Tastenbefehle je rund 5,9 Mio. bzw. 21 000; keine Abweichung. `WAIT_SAMPLE` kam im
  Testlauf nicht vor und ist nur per Selbsttest geprüft. Selbsttest mit zufälligen Prozessringen
  (1–30 Prozesse, Wartezeiten an den Grenzen, Wartefunktionen, Maustasten, Sperre [0xABC50],
  Sample-Slots) für `YIELD`, 0x130C0, Prozessende in `RETURN`/`KILL_PROCESS`, die vier
  Tastenbefehle und `WAIT_SAMPLE`: 13 079 Fälle, keine Abweichung, Linux und Wine (4921 dem
  Original überlassen). Welche Fälle laufen, sagt dort ein eigenes Modell voraus, nicht
  `script_covers`; ein Widerspruch zählt als Abweichung. Gegenproben: Wartezeit einen Takt zu
  früh 3525, Wartefunktion ignoriert 1919, ausgehängten Prozess nicht übersprungen 98, PC nicht
  gesichert 4965, FOR-Zähler an falscher Stelle 4965, Sprite nicht geladen 5405, FOR-Tiefe 0
  beim Laden 6959, EAX nicht gesetzt 5977, Aushängen ohne Rückzeiger 1327, Freiliste nicht
  verkettet 1327, Wiederholen ohne PC − 1 3915, Sperre ignoriert 892, `WAIT_SAMPLE` Bit 2 statt
  Bit 4 517, `>` statt `≥` 160, PC + 3 1108. Absturz statt Zahl (der Ersatz findet keinen
  Prozess): Wartezeit `>` statt `≥`, `YIELD` ab dem laufenden Prozess, Wiederholen mit Dauer 1,
  Tastenmaske ignoriert. Gleichwertig: ohne `poll_timer` am Ende (0).
- Beim Original bleiben vom Prozesswechsel das aktive Warten und der Aufruf der Wartefunktionen
  (+0x124). Beides hat Nebenwirkungen (Zeit vergeht, die Wartefunktionen zeichnen, lesen die Maus,
  spielen Filme), liefe im Prüfmodus doppelt und ließe sich nicht vergleichen. Ebenso `WAIT_SAMPLE`
  mit gedrückter Maustaste, die Scroll-Befehle 0x1BAE0/0x1BB70 (rufen 0x23DA0) und `WALK_TO`.
- Filmverwaltung (0x1F980 öffnen, 0x200D0 weiterschalten, 0x1FFC0 schließen) bleibt vorerst
  Original: Sie liest Dateien und reserviert Speicher, im Prüfmodus liefe das doppelt.
- Gegenprobe: Mit absichtlich eingebauten Fehlern meldet der Prüfmodus 901 bzw. 11 798
  Abweichungen; das Orakel greift also.

Innerhalb von `update_rect` ruft der Ersatz `compose`, `copy_rect` und die Kopierroutinen direkt
in C++ auf; deren Zähler bleiben dann bei 0, geprüft wird über die Ausgabe von 0x26660.

- `DEBUG`: Testlauf Linux 1403, Wine 1399 Aufrufe, keine Abweichung, nichts dem Original
  überlassen (fast alle `SCROLL_FOLLOW`). Selbsttest „DEBUG“ (NOPs, `TEXT_CLEAR`,
  `SCROLL_FOLLOW` mit Punkten an den Schwellen, `SUE_POS_STORE`, nicht ersetzte Unterbefehle):
  747 Fälle, `WALK_TO` im Selbsttest „Prozesswechsel“ (jetzt 13 979 Fälle), keine Abweichung,
  Linux und Wine. Gegenproben: linke Grenze `<=` 12, untere Grenze 240 statt 238 13, Rest mit
  `& 255` 158, Merker nicht gelöscht 120, nur 5 Zeilen geleert 75, Sprite +0 nicht gelöscht 118,
  [0xABA2E] nicht gelöscht 100, falsche Wartefunktion 900. Ohne Treffer: rechte Grenze `>=` (im
  Selbsttest ist die Ansicht so groß wie der Raum, ein Schritt nach rechts wird abgeschnitten und
  Rest und Merker sind danach gleich; im Spiel deckt der Testlauf echtes Scrollen ab), `WALK_TO`
  ohne `poll_timer` (gleichwertig wie bei `YIELD`).
- `TEXT_SHOW` (im automatischen Lauf nicht benutzt): im Selbsttest „DEBUG“ (jetzt 1292 Fälle) mit
  eigener 8-Bit-Schrift (zufällige Glyphen, fehlende Umlaute, Vorschub- und Versatztabelle oder
  feste Breite), zufälligen Zeilen mit Umlauten, Ansichtsgrenzen, eigener Sprite-Liste und
  zufällig gefülltem Textbild; keine Abweichung, Linux und Wine. Gegenproben: Kürzen bei `>=` 33,
  0 an der falschen Stelle 244, Abstand 0x1F 178, Zeile nicht im Textbild gehalten 305, unten
  nicht gehalten 287, Priorität 0xFD 556, nur halb gelöscht 545, Zeilenabstand + 1 542, Merker bei
  leerem Text gelöscht 1; Zeile links nicht gehalten stürzt ab (schreibt vor das Textbild).

- `SCROLL_TO`/`SCROLL_BY`: Testlauf Linux und Wine 1/0 Aufrufe, keine Abweichung. Selbsttest
  „DEBUG“ (jetzt 1678 Fälle, Scrollen mit zufälligem Ziel und Ansichtslage) und
  „Prozesswechsel“ (jetzt 15 718 Fälle, Wiederholen bei angezeigtem Text), keine Abweichung,
  Linux und Wine. Gegenproben: Rest y nicht gelöscht 400, PC + 4 400, Wartezeit ÷ 1001 1747, PC
  nicht zurück 1747. Ohne Treffer: y-Lage als Basis für x bei `SCROLL_BY` (im Selbsttest ist der
  Raum so groß wie der Bildschirm, 0x23DA0 begrenzt jedes Ziel auf 0).
- `SAMPLE_SET_PAN`/`SAMPLE_SET_VOL` (Slot +0x0F bzw. +0x0C = [0xABC38] · v / 127, danach 0x118E0,
  das nur RET ist) und `MUSIC_DUCK` (Lautstärken nach 0x8681D/E sichern, 0x10/0x7F setzen, Musik
  über 0x11560 als external_call): Selbsttest „Sound-Befehle“ jetzt 5000 Fälle, keine Abweichung,
  Linux und Wine. `FADE_PAL_OPT` (var[4] Bit 0: Tönung 0x3A auf Farben 0–0xDF, dann 63 Stufen
  Helligkeit; sonst `FADE_PAL`): Selbsttest „Palette“ mit eigenem Variablenblock, keine
  Abweichung. Gegenproben: Panorama-Feld 500, Teiler 0x80 313, PC + 2 1000, Effektlautstärke nicht
  gesichert 496, Musiklautstärke 0x0F 500, Tönung 0x3B 18, Bit 1 statt 0 8.
- `MUSIC_RESTORE` (Lautstärken aus 0x8681D/E zurück, Musik über 0x11560), `MUSIC_START`
  ([0xABC62] = 0, [0xABC36] = 1, 0x11590) und `MUSIC_STOP` (beide 0, 0x11610), alle drei als
  external_call; was die Musikfunktionen selbst schreiben (Song-Handle), liegt außerhalb des
  Vergleichs. `EXAMINE_MENU` setzt die Wartefunktion 0x17020 und gibt ab wie `YIELD`. Selbsttests
  „Sound-Befehle“ (6500 Fälle) und „Prozesswechsel“ (16 743 Fälle), keine Abweichung. Gegenproben:
  `MUSIC_START` mit 2 statt 1 500, [0xABC62] nicht gelöscht 1000, AH nicht gelöscht 995,
  Restore-Quelle vertauscht 497, Wartefunktion + 1 861.
- `STEP_ANIM` (0x18990) bleibt Original: Die Arbeit macht `flc_step` 0x200D0, das das nächste Bild
  aus der Datei liest (`lseek`/`read`); im Prüfmodus würde es doppelt lesen.
- Haken in `instruction_replacements.sci`: Die Zahl nach der Adresse ist die Länge der ersetzten
  Bytes, nicht die Zahl der Anweisungen. Bei einer falschen Länge dekodiert SR mitten in einer
  Anweisung weiter (oder stürzt ab). Erste Anweisungen mit Komma stehen als Makro in `macros.inc`.
- `GAME_MENU` (0x18D30) bleibt Original: Es lädt Menügrafiken und Spielstände aus Dateien, belegt
  und gibt Speicher frei und läuft in der interaktiven Menüschleife 0x1BA60; der Verteiler selbst
  ruft nur diese Teile auf.

## Zeitabhängige Funktionen im Prüfmodus

Der Prozesswechsel hängt von der Spielzeit [0x8774C] ab, die Wartebefehle auch von der Maus. Die
Schleife des Originals fragt den Timer in jeder Runde ab **[B]**; ein Tick zwischen dem Lauf des
Originals und dem des Ersatzes könnte einen wartenden Prozess gerade bereit machen und eine
Abweichung vortäuschen. Einträge mit `hold_timer` halten deshalb im Prüfmodus die Ticks an
(`bs_timer_hold`, `runtime/timer.cpp`), bis beide gelaufen sind; die Ticks laufen gleich danach,
und mit ihnen die Eingabe (die Maus ändert sich nur bei der Bildausgabe im Tick). Weil `covers`
vorher feststellt, dass ein Prozess sofort bereit ist, kann das Original dabei nicht hängen. Im
Modus `an` ändert sich nichts: Der Ersatz fragt den Timer am Ende einmal ab (`poll_timer`).

## Timer-Abfragen

Das Rekompilat fragt bei Rücksprüngen, unbedingten Sprüngen und Aufrufen den Timer ab
(`SR_CheckTimer`, `recomp/x64/macros.inc`). Läuft ein Tick mitten in einer Funktion, rücken
Animationen weiter, und das ändert z. B. das Ergebnis des Treffertests. Ersatzfunktionen rufen
deshalb `poll_timer()` an den entsprechenden Stellen auf; beim Treffertest exakt an denselben
Stellen wie das Original. Ergebnis **[B]**: Bildschirmfotos mit Ersatz und ohne sind byte-gleich,
wo das Original selbst reproduzierbar ist (beim Laufen ist es das wegen der Echtzeit nicht: zwei
Läufe ohne Ersatz unterscheiden sich dort auch). Ohne die Abfragen im Treffertest wich eine
Animationsphase ab.

`BS_ERSATZ_OHNE=26660,13170` schaltet einzelne Ersatzfunktionen ab (Fehlersuche).

## Funktionen mit Stack-Argumenten

Watcom übergibt ab dem 5. Parameter auf dem Stack, der Aufgerufene räumt ab (`RET n`). Der Haken
endet dann mit `RET n` (siehe `instruction_replacements.sci`), der Ersatz liest die Argumente mit
`stack_arg(i)`. Im Prüfmodus legt `call_guest` sie für das Original neu ab. Aufrufe mit Nebenwirkung,
die das Original schon gemacht hat (0x26660), lässt der Ersatz im Prüfmodus aus (`checking()`).
Der verglichene Pufferbereich wird auf den Heap-Block begrenzt (`mem::containing_block`).

## Neue Funktion ersetzen

1. Funktion lesen (`build/recomp/seg01.inc`), Aufrufer prüfen: Welche Register und Speicherstellen
   lesen sie danach?
2. Ersatz in `src/ersatz/functions.cpp` (oder eigene Datei wie `flc.cpp`, `text.cpp`), Eintrag in `table()` (`dispatch.cpp`) mit Speicherwirkung.
3. Haken: Zeile in `instruction_replacements.sci`, `extern` in `extern.inc`, `HOOK`-Zeile und
   `global` in `bridge.asm`, Alias in `global_aliases.sci`.
4. Mit `BS_ERSATZ=pruefen` spielen, Gegenprobe mit einem absichtlichen Fehler.
