# Startmenü und Einrichten der Spieldaten

Startet der Port ohne Spielverzeichnis (`bazookasue`, unter Windows Doppelklick auf die EXE),
erscheint das Startmenü (`src/launcher/`, Dear ImGui, docs/decisions.md 14).

## Aufbau

Vorbild ist das Startmenü von MadWorld Recomp (eigenes Projekt des Nutzers), mit eigenem Aussehen: Farben und Blase aus dem Logo,
die Markierung ist links pixelig und rechts rund.

- **Immer im Fenster** (1280×720). „Im Vollbild spielen“ wirkt erst ab „Spielen“.
- Seiten: Start, Spieldaten, Einstellungen (Bild, Spiel, Tasten), Archiv, Einrichtung mit Fortschritt.
- `src/ui/menu.*` zeichnet die Zeilen, `src/ui/settings_page.*` die gemeinsamen Einstellungen; F11 im Spiel nutzt beides.
  Maus und Tasten teilen sich eine Markierung, eine ruhende Maus holt sie nicht zurück.
- Hintergrund: erstes Bild von `FLC/MOTNIGH0.FLC` aus den Daten des Nutzers, zur Laufzeit gelesen; ohne Daten ein Farbverlauf.
- Schrift: Noto Sans, verkleinert eingebettet (`tools/fonts/make_fonts.sh`, `src/ui/OFL.txt`).
- Bewusst weggelassen: Gamepad (das Spiel braucht eine Maus), eigener Dateidialog, Mods, Sprachwahl.
- Test: `BS_MENUE="runter enter bild:name maus:x,y klick …"` bedient das Menü, `BS_SHOTS=<dir>` nimmt die Bilder auf,
  `BS_FENSTER=<b>x<h>` setzt die Größe. Geprüft bei 854×480, 800×900, 1280×720 und 3440×1440 **[B]** (2026-12-28).

## Ablauf

1. **Spieldaten wählen:** CD-Abbild (`.img`/`.bin`/`.iso`) oder Ordner mit dem Inhalt der CD.
   Geprüft wird: ISO 9660 lesbar, `DEMO.EXE` vorhanden, Größe gleich der `DEMO.EXE`, aus der der
   Port gebaut wurde (`BS_DEMO_EXE_SIZE` aus CMake). Mehr prüft der Port nicht [V: reicht, um eine
   falsche CD oder Version zu erkennen].
2. **CD-Musik:** Bei einem Rohabbild (2352 Byte/Sektor) kommt sie aus dem Abbild selbst. Sonst
   optional ein Rohabbild oder ein Ordner mit `trackNN.wav`; ohne bleibt nur die CD-Musik stumm.
3. **Optionen:** Intro abspielen (wie `SUE.BAT`), im Vollbild starten (Alt+Enter schaltet im Spiel um).
   **Bild:** Filter, ganzzahlige Skalierung, Röhreneffekt (`anzeige.cfg`, docs/gfx.md §5); im Spiel auch
   über F11.
4. **Spielen:** Ein Abbild wird beim ersten Mal ausgelesen (siehe unten), danach startet das Spiel.

Die Auswahl steht in `launcher.cfg` im Spielstand-Ordner (`quelle=`, `cd=`, `intro=`, `vollbild=`,
UTF-8).

Vom Nutzer im Fenster ausprobiert (2026-11-14, Linux): Abbild- und Ordnerdialog, CD-Musik, Optionen
und Spielstart funktionieren **[B]** (Stand vor dem neuen Menü vom 2026-12-28).

## Einrichten aus dem Abbild

Der Port liest Dateien über das Host-Dateisystem (dos/vfs.h). Statt das ganze DOS-Dateisystem auf
ein Abbild umzustellen, wird die Datenspur einmalig nach `<Pref-Pfad>/BazookaSueRemastered/Spieldaten/`
ausgelesen – wie die Installation des Originals, nur vollständig (474 MB, 2638 Dateien).
- Leser: `launcher/iso9660.*` (Rohabbild Mode 1/Mode 2 Form 1 oder 2048 Byte/Sektor), Vorbild
  `tools/inventory/bs_inventory.py`. Namen auf der CD sind CP437 und werden wie in
  `tools/inventory/bs_extract.py` nach UTF-8 umgesetzt.
- Ergebnis gegen die Entpackung mit `bs_extract.py` verglichen: alle Dateien byte-gleich [B]
  (2026-11-08, `diff -r`).
- Die Datei `.bs_installiert` (Pfad und Größe des Abbilds) wird erst nach vollständigem Auslesen
  geschrieben; ein abgebrochenes Einrichten wird beim nächsten „Spielen“ wiederholt.
- Ohne Menü: `bazookasue --einrichten <Abbild>`.

## Kommandozeile

Mit Spielverzeichnis als Argument startet der Port wie bisher ohne Menü (docs/runtime.md §1).
