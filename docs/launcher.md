# Startmenü und Einrichten der Spieldaten

Startet der Port ohne Spielverzeichnis (`bazookasue`, unter Windows Doppelklick auf die EXE),
erscheint das Startmenü (`src/launcher/`, Dear ImGui, docs/decisions.md 14).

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
und Spielstart funktionieren **[B]**.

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
