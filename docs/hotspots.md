# Hotspot-Anzeige (Port, nicht im Original)

**F12** zeigt die Klickziele, solange die Taste gedrückt ist; kurzes Antippen (unter 0,4 s) schaltet
sie dauerhaft an oder aus (`src/gfx/hotspots.*`). Was gezeigt wird (alles, nur Objekte, nur Bereiche),
bestimmt die Einstellung unter F11 → HILFEN.
Die Taste geht nicht ans Spiel. Gezeichnet wird als Ebene über dem fertigen Bild, nach Filter und
Skalierung; auf Bildschirmfotos ist sie nur mit `BS_SHOTS_FENSTER=1` zu sehen. Im Testskript: `key F12`.

Aussehen: Das Spielfeld wird abgedunkelt, die Ziele behalten ihre Farben und leuchten am Rand weich,
ohne Linien. Das Ziel unter dem Mauszeiger leuchtet stärker. Jeder Bildpunkt gehört wie beim
Treffertest zu höchstens einem Ziel (vorderstes Objekt, sonst Bereich), deshalb überschneidet sich
nichts. Neu gerechnet wird nur, wenn sich die Ziele oder das Ziel unter der Maus ändern.

- **Bereiche der Mausmaske:** ein Hauch Türkis. Der größte Bereich gilt als Lauffläche und bleibt frei (Hauptplatz: 128 mit
  70 527 Pixeln) [V].
- **Objekte** (Figuren, Gegenstände): gelbes Leuchten um genau die Fläche, auf der der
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

Bildschirm = Welt − Scroll + Feldlage wie in der Ausgabe 0x269F0: Zentrierung kleiner Räume [0xABC6C]/[0xABC70], Feldversatz [0xABC80] (meist 60 Zeilen), Hardware-Scroll [0xABC88]/[0xABC8C], abzüglich Anzeigestart **[B]**. Zeiger im Engine-Speicher sind lineare Adressen
des Ports (`mem::ptr`).

## Nur echte Ziele (Stufe 2)

Angezeigt werden nur Nummern, die das geladene Skript abfragt:
- Befehl 4 fragt den Bereich unter dem Klick ab, Befehl 5 das Objekt. Aufbau:
  `[Befehl][Nummer][Sprungziel dword relativ zum Skriptanfang]` (Handler 0x13760/0x137D0) **[B]**.
- Skript ab [0xA6860], Länge [0x9271C] (geladen in 0x1E000ff.) **[B]**. Die Anzeige durchsucht es
  nach diesem Muster; das Sprungziel muss im Skript liegen. Neue Suche, sobald Adresse oder Länge
  sich ändern.
- Fehltreffer sind möglich (Bytefolge zufällig passend), stören aber nur, wenn die Nummer im Raum
  vorkommt. Auf dem Hauptplatz (Skript 79 002 Byte) bleiben 17 Bereichs- und 39 Objektnummern; von
  den Bereichen im Raum fallen 160, 170 und 190 weg.
- Gegenprobe 2026-11-08: Rechtsklick auf Bereich 160/170 (Friseurladen) → keine Aktion, normaler
  Zeiger; Bereich 180 (Rathaustür, abgefragt) → Ausgangspfeil **[B]**. Laternen, Poller, Baum und
  Subway-Schild verschwinden aus der Anzeige.

## Grenzen

- Befehl 4/5 sind die Abfragen per Klick. Fragt ein Raum Ziele auf anderem Weg ab (andere Befehle),
  fehlen diese in der Anzeige **[V]**. Bisher nicht beobachtet.
