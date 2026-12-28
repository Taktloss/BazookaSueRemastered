# Grafik

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Umsetzung: `src/gfx/vesa.*` (int 10h), `src/gfx/vga.*` (Ports), `src/gfx/display.*` (SDL3).

## 1. Wie die Engine VESA nutzt **[B]**

Alle Aufrufe gehen über DPMI 0300h (Real-Mode-int 10h), es gibt keine Far-Calls auf die
Fensterfunktion.

| Funktion | Stelle | Nutzung |
|---|---|---|
| 4F00h | 0x210B0 | DOS-Puffer 512 Byte (0x28750), prüft AL=4Fh, AH=0 und „VESA“. Speichert Version → [0xABEFE], Speichergröße, Fähigkeiten und kopiert die Modusliste (Far-Zeiger +0Eh) nach 0xABCF0 |
| 4F03h | 0x21282 | aktueller Modus → [0xABCE0] (zum Zurückschalten) |
| 4F01h | 0x21A60 | Modusinfo für 100h und 101h; Bit 0 der Attribute muss gesetzt sein |
| 4F02h | 0x213B0/0x21490 | Modus setzen; Modi < 14h setzt 0x213B0 per AH=00h |
| 4F05h | 0x21C30 u. a. | Bankwechsel: BX = Fenster [0xABEFA], DX = Offset / Granularität [0xABCE4]; Fensterbasis [0xABCC0] |
| 4F06h | 0x2187A, 0x24539 | logische Zeilenlänge |
| 4F07h | 0x21905, 0x23F86 … | Anzeigestart (Scrolling/Seitenwechsel) |

Gewählter Modus: **101h, 640×480, 8 Bit** **[B]** (Lauf des Ports: 4F01h für 100h und 101h, dann 4F02h
mit 101h), Zeilenlänge 640.

VGA-Ports (über die Runtime-Helfer `inp` 0x56583 / `outp` 0x5658B) **[B]**:
- Palette: 3C8h (Index) + 3 × 3C9h (6 Bit je Kanal), z. B. 0x23CE0. Bei 0x23D30 schreibt die Engine auf
  Port **0xC3C8**. Der ISA-Bus dekodiert nur 10 Bit, gemeint ist 3C8h. Der Port maskiert deshalb alle
  Portnummern für VGA und PIT auf 10 Bit.
- Strahlrücklauf: 3DAh Bit 3, Warteschleifen bei 0x23810, 0x23820, 0x28FB0, 0x29170.

## 2. Umsetzung

- **Bildspeicher:** 4 MiB als `memfd`. Das Fenster A (64 KiB bei linear 0xA0000, Granularität 64 KiB)
  ist eine gemeinsame Abbildung dieses memfd. Ein Bankwechsel blendet nur um (`mmap MAP_FIXED`). Das
  Spiel schreibt also direkt in den Bildspeicher, ohne Kopieren.
- **Angebotene Modi:** 100h, 101h, 103h, 105h (8 Bit, gepackt), dazu VGA 13h und Textmodus 03h. Nur 101h ist
  bisher erprobt.
- **4F06h:** BL = 0/2 setzen, 1 lesen, 3 Höchstwert (8 KiB je Zeile **[V]**, frei gewählt).
- **Strahlrücklauf:** 60 Hz **[V]**, Bit 3 gesetzt in den ersten 45/525 jeder Periode. Außerhalb des
  Rücklaufs schläft der Port bis kurz vor dessen Beginn, statt die Warteschleife durchdrehen zu lassen.
  Beim ersten Blick in einen neuen Rücklauf wird ein Bild ausgegeben.
- **Ausgabe:** SDL3-Fenster (anfangs 1280×960), Textur im Modusformat, Palette 6 → 8 Bit, Skalierung
  „nearest“ mit Letterbox. Der Anzeigestart (4F07h) wird berücksichtigt, der Bildspeicher läuft am
  Ende um.
- **Bildtakt:** Im Spielbetrieb fragt die Engine den Rücklauf nicht ab. Darum gibt der Timer
  (`timer.cpp`) zusätzlich höchstens 60 Bilder pro Sekunde aus, wie ein Monitor, der laufend ausliest.
  Dabei kann Tearing entstehen, wie auf echter Hardware ohne Synchronisation. Hat die Engine in den
  letzten 100 ms den Rücklauf abgefragt (FLC-Wiedergabe, Intro), gibt nur der Rücklauf Bilder aus.
- **Maus und Tastatur:** siehe `docs/input.md`.

## 3. Testen ohne Fenster

```sh
SDL_VIDEO_DRIVER=offscreen BS_SHOTS=<Verzeichnis> BS_SHOT_EVERY=60 build/bazookasue <Spiel> --save <Verz.>
```
speichert jedes 60. Bild als BMP.

`BS_RAUM=<Skript>` (Entwicklerhilfe, nicht im Original) leitet den ersten Raumwechsel aus `CHEAT`
(`LOAD_SCRIPT 0x9A`, `TOWN1`) auf das genannte Skript um, z. B. `CUT3` oder `EXTRO`
(`src/game/start_room.cpp`). Damit lassen sich Zwischensequenzen ohne Spielstand ansteuern.

### 3.1 Zwischensequenzen **[B]** (2026-11-14)

Filme (`PLAY_ANIM_FILE`, docs/formats/code.md §3.2) gegen eine unabhängige Dekodierung geprüft:
Start über `BS_RAUM`, Foto alle 6 Bilder, jedes Foto gegen alle Bilder von
`ffmpeg -i <FLC> -vsync 0` (bestes Bild, Pixel mit mehr als 12 Abweichung in einem Kanal).

| Skript | Film | Bilder (verschieden) | gesehen | Abweichung im Film |
|---|---|---|---|---|
| `CUT3` | `MOTNIGH0.FLC` | 73 | alle Wechsel | ≤ 0,15 % (Mauszeiger) |
| `CUT1` | `BIB_DOWN.FLC` (320×240, mittig) | 143 (80) | 65 | 0 % |
| `CUT4` | `TIRED1.FLC` | 21 (19) | 17 | ≤ 0,08 % |
| `CUT5` | `INI1.FLC` | 168 (25) | 25 | ≤ 0,13 % |
| `EXTRO` | `THEEXTRO.FLC` (150 ms je Bild) | 289 (107) | 106 | ≤ 0,36 % |

Bildinhalt, Palette und Lage stimmen; fehlende Bilder fallen zwischen zwei Fotos. Danach geht es wie
im Original weiter (Raumszene bzw. nach `EXTRO` Textmodus und Ende). `EXTRO` vom Nutzer im Fenster
angesehen: Tempo und Ablauf passen (2026-11-14). Nicht gemessen: die genaue Dauer (ohne Fenster
laufen die Bilder nicht im festen Anzeigetakt), Filme in Räumen, die erst eine
Handlung auslöst (gleicher Befehl), und `TOWN2` mit Film aus einem Handle (Bit 0x02).

## 4. Meilenstein „Grafik“ **[B]** (2026-11-08)

Die erste Szene (Straße mit Hotel, Subway-Schild, Rathaus) erscheint in 640×480 mit richtiger Palette,
Figuren bewegen sich (Bildschirmfotos nach 10 s und 26 s). Das Spiel startet direkt in diese Szene,
das Intro ist eine eigene EXE (`INTRO/DEMO.EXE`).

## 5. Bildausgabe und Einstellungen (Port, nicht im Original)

Einstellbar im Startmenü und im Spiel über **F11** (Overlay, `src/ui/overlay.*`), gespeichert in
`anzeige.cfg` im Benutzerordner (`filter=pixel|scharf|xbrz`, `ganzzahlig=0|1`, `roehre=0|1`,
`untertitel=0|1`, `musik=0–3`; Musik siehe docs/sound.md).

| Filter | Umsetzung |
|---|---|
| Aus | kein Filter: Nearest auf die Fenstergröße (bis 2026-11-08 der einzige Modus) |
| Scharf-Weich (Standard) | Nearest auf das größte ganzzahlige Vielfache k (Render-Target k·640×k·480), dann linear auf die Endgröße. Bei k < 2 nur linear, bei ganzzahligem Faktor nur Nearest |
| xBRZ | `external/xbrz` (1.9, GPL-3.0) auf der CPU, Faktor 2–4 nach Fenstergröße, Streifen auf bis zu 8 Threads, nur bei geändertem Bild; dann linear. Gemessen 3,1 ms je Bild bei 3× (8 Kerne) **[B]** |

- **Ganzzahlig:** `SDL_LOGICAL_PRESENTATION_INTEGER_SCALE` statt Letterbox.
- **Röhreneffekt:** Maske 1×1920 (4 Zeilen je Bildzeile: 255, 255, 225, 150), linear gestreckt und
  multiplikativ (`SDL_BLENDMODE_MOD`) über das Bild gelegt; erst ab Faktor 1,5.
- Das Overlay wird ohne logische Darstellung in Fensterpixeln gezeichnet. Solange es offen ist,
  bekommt das Spiel weder Maus noch Tastatur; Esc oder F11 schließt es.
- Test: `BS_SHOTS_FENSTER=1` speichert bei `shot` zusätzlich das fertige Fensterbild; `XDG_DATA_HOME`
  auf ein Testverzeichnis setzen, damit `anzeige.cfg` des Nutzers unberührt bleibt. Geprüft
  2026-11-08 bei 1024×768 und 1440×1080 (Faktor 1,6 und 2,25) **[B]**.

## 6. Offene Punkte

- Echte Bildsynchronisation statt fester 60 Hz (Tearing beim Scrollen?).
- Rückkehr in den Textmodus am Ende (03h) ist umgesetzt, aber noch nicht erprobt.
