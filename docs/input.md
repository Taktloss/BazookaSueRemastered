# Eingabe

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Umsetzung: `src/input/keyboard.*`, `src/input/mouse.*`, `src/input/script.*`, Ereignisse in
`src/gfx/display.cpp` (`pump`).

## 1. Tastatur **[B]**

Die Engine liest Tasten nur in 0x1E730 über `int 16h` (AH=01h prüfen, AH=00h lesen), direkt im
Protected Mode. Es gibt keinen eigenen int-09h-Handler und keinen Zugriff auf Port 60h.

Ausgewertete Codes in 0x1E730:

| Code | Taste | Wirkung |
|---|---|---|
| 011Bh | Esc | `[[0xA6868]+0x124] = 0` |
| 3B00h | F1 | Aufruf 0x148C0 |
| 3C00h | F2 | Flag `[0xA6F98]` Bit 0 (danach 0x144C0) |
| 3D00h | F3 | Helligkeit + (Stufe `[0xABC52]`, 0–63, Palette über 0x23CF0) |
| 5600h | Shift+F3 | Helligkeit − |
| 3E00h | F4 | 0x1E8B0, danach ggf. Spielende-Zustand **[V]** |

Im Port getestet: F3 und Shift+F3 ändern die Helligkeit (Lauf vom 2026-11-08).

Umsetzung: SDL-Tastenereignisse (auch Wiederholungen) werden in BIOS-Codes umgesetzt: AH = Scancode
Satz 1 nach der Lage der Taste, AL = Zeichen in CP437 nach der Tastaturbelegung des Systems. Strg und Alt
ergeben die BIOS-Sondercodes, F1–F10 54h/5Eh/68h + n mit Shift/Strg/Alt. Der Puffer fasst 15 Tasten wie
der des BIOS. AH=00h wartet und hält dabei das Fenster bedienbar.

Texteingabe (Name des Spielstands) liest dagegen über DOS: `int 21h/0Bh` (Taste da?) und 07h/08h
(`getch`) **[B]** (Lauf vom 2026-11-08). Diese Funktionen nutzen denselben Puffer, erweiterte Tasten
kommen wie bei DOS als 0 und danach als Scancode. Getestet: Spielstand speichern (Name eintippen, Enter)
schreibt `SAVE00.SAV`, und das Laden läuft ohne Fehler.

Port-eigene Taste: **Alt+Enter** schaltet das Vollbild um und geht nicht an das Spiel.

## 2. Maus **[B]**

Die Engine ruft `int 33h` im Protected Mode über `int386` (0x56595) auf:
- 0x28CE0: 00h (Reset, erwartet AX = FFFFh), dann 0x28D30.
- 0x28D30: Bereich 07h/08h = 0 … Breite·8 bzw. Höhe·8, 04h Position, 0Fh Verhältnis 1:1. Beim
  ersten Aufruf sind Breite/Höhe noch 0. 0x24466 setzt den Bereich nach dem Moduswechsel neu.
- 0x28E80: 03h, Tasten `& 7` → [0x86944], X/8 → [0x86948], Y/8 → [0x8694C].
- 0x28E00: Position setzen (04h, Pixel·8).

Den Mauszeiger zeichnet die Engine selbst (Schweinekopf, am Ausgang eine Hand), deshalb blendet der
Port den Systemzeiger aus. Die Fensterposition wird in Spielpixel umgerechnet und dann in den
eingestellten Bereich. Getestet: Der Zeiger folgt, ein Linksklick am rechten Rand lässt die Figur
zum Ausgang laufen.

## 3. Eingabe-Script (Testen ohne Fenster)

`BS_INPUT=<Datei>`, eine Zeile je Ereignis, Zeit in ms ab Programmstart, `#` = Kommentar:

```
6000 move 320 240        # Maus auf Spielpixel
8000 click 600 400 [l|r]  # bewegen, drücken, nach 100 ms loslassen
8000 down l / up l
9000 key F3               # SDL-Tastenname, Modifikatoren: shift+ ctrl+ alt+
9000 text hallo           # Zeichen wie --keys
9500 shot name            # Bild als <BS_SHOTS>/name.bmp
9600 quit
```

Zusammen mit `SDL_VIDEO_DRIVER=offscreen BS_SHOTS=<dir> BS_SHOT_EVERY=0` entstehen nur die Bilder aus
dem Script.

## 4. Offene Punkte

- F1, F2, F4 und Esc noch nicht einzeln geprüft (Wirkung in der Spielszene nicht sichtbar).
- Inventar und Verben über die rechte Maustaste: noch nicht geprüft.
