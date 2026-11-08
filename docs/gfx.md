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
  Dabei kann Tearing entstehen, wie auf echter Hardware ohne Synchronisation.
- **Maus** (`input/mouse.cpp`): Die Engine ruft int 33h direkt im Protected Mode auf **[B]**. Beim Start:
  00h, 07h/08h mit Bereich 0..0, 04h, 0Fh (1:1), danach laufend 03h. SDL-Mauskoordinaten werden in
  Spielpixel umgerechnet. Welche Werte die Engine wirklich nutzt (Position aus 03h oder Mickeys aus
  0Bh), ist offen **[V]**.

## 3. Testen ohne Fenster

```sh
SDL_VIDEO_DRIVER=offscreen BS_SHOTS=<Verzeichnis> BS_SHOT_EVERY=60 build/bazookasue <Spiel> --save <Verz.>
```
speichert jedes 60. Bild als BMP.

## 4. Meilenstein „Grafik“ **[B]** (2026-11-08)

Die erste Szene (Straße mit Hotel, Subway-Schild, Rathaus) erscheint in 640×480 mit richtiger Palette,
Figuren bewegen sich (Bildschirmfotos nach 10 s und 26 s). Das Spiel startet direkt in diese Szene,
das Intro ist eine eigene EXE (`INTRO/DEMO.EXE`).

## 5. Offene Punkte

- Maus mit echter Eingabe prüfen (Zeiger, Klicks); Tastatur über SDL statt Warteschlange.
- Echte Bildsynchronisation statt fester 60 Hz (Tearing beim Scrollen?).
- Rückkehr in den Textmodus am Ende (03h) ist umgesetzt, aber noch nicht erprobt.
