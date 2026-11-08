# Hotspot-Anzeige (Port, nicht im Original)

**F12** schaltet die Anzeige der Klickziele durch: alles → nur Objekte → nur Bereiche → aus
(`src/gfx/hotspots.*`).
Die Taste geht nicht ans Spiel. Gezeichnet wird ins Bild vor der Ausgabe, also auch in
Bildschirmfotos. Im Testskript: `key F12`.

- **Bereiche der Mausmaske:** halb durchsichtig eingefärbt, Rand in voller Farbe; jede Bereichsnummer
  hat eine eigene Farbe. Der größte Bereich gilt als Lauffläche und bleibt frei (Hauptplatz: 128 mit
  70 527 Pixeln) [V].
- **Objekte** (Figuren, Gegenstände, aber auch Dekoration): gelber Umriss genau dort, wo der
  Treffertest des Originals greift. Nachgebaut aus 0x13170: Bildformate 0x100–0x400 zeilenweise
  gepackt (Anfang, Länge, Versatz je Zeile), sonst roh; Bit 0 von Bild+4 = gespiegelt; Bit 0x40 von
  Objekt+0x0D = ganzes Rechteck [B].

## Daten der Engine [B] (2026-11-08, Speicherauszug Hauptplatz)

| Was | Ort |
|---|---|
| Scroll X / Y (int32, Weltpixel) | 0xABCA8 / 0xABCA0 |
| Mausmaske (lineare Adresse) | [0xA6F60]; Breite word 0xABA26, Höhe word 0xABA24, Format byte 0xABC5C |
| Format 0 | Rohbytes ab Maske+0x10, Zeile für Zeile |
| Format 1 | Zeilenzeiger dword 0xA237C+4·y, PCX-artige Lauflänge (Dekoder 0x1DF30) |
| Objektliste | Kopf [0x86830], weiter über +4, Ende = Adresse 0x86874; Einträge 0x46 Byte ab 0xA7310, Eintrag 0 = Mauszeiger |
| Objektfelder (int32) | x +0x0E, y +0x12, w +0x26, h +0x2A, Priorität word +0x36, Bild +0x38, ID word +0x40 |
| Treffertest | 0x13170(EAX=X, EDX=Y) → Art word 0xABA2A (1 Objekt, 2 Bereich), ID word 0xABA2C |

Bildschirm = Welt − Scroll, Spielfeld ab Zeile 60. Zeiger im Engine-Speicher sind lineare Adressen
des Ports (`mem::ptr`).

## Grenzen

- Ob ein Ziel wirklich reagiert, steht nur im Raumskript (Opcode 4 fragt Bereichsnummern ab,
  Opcode 5 Objekt-IDs). Die Anzeige markiert daher auch Dekoration **[V]**.
- Mögliche Stufe 2: das Raumskript nach Opcode 4/5 durchsuchen und nur abgefragte Nummern zeigen.
  Offen ist, wo das Skript eines Raums beginnt und endet (Basis [0xA6860], PC [0xA6848]).
