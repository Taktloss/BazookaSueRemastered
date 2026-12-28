# Archiv der gestrichenen Inhalte (Port, nicht im Original)

Im Startmenü öffnet **„Archiv…“** eine Liste aller Dateien auf der CD, die kein Skript benutzt:
Filme, Musik, Sprachzeilen und Geräusche. Alles lässt sich direkt abspielen. Hintergrund und
Fundliste: docs/cut_content.md.

## Umsetzung

- `src/launcher/archive.*`: Ein Dateiname gilt als benutzt, wenn er in `CODE` oder `INTRO/CODE` steht
  (Suche im Großbuchstaben-Text; vor dem Namen steht oft ein druckbares Befehlsbyte, z. B. MUSIC_LOAD
  0x43 = „C“). Sprachzeilen erkennt das Namensschema `<Sprecher><Raum 3><Dialog 2><Zeile 2>.WAV`.
- Eigene Kurzbeschreibungen zu den Funden stehen im Code; Spieldaten oder Texte aus dem Spiel nicht.
- `src/launcher/archive_view.*`: Abspielen im Startmenü. Musik über die OPL3-Musik des Ports
  (`audio::music`, Pfade `C:\MIDI\`, `C:\PATCH\` wie in `SUE.CFG`, dafür wird `vfs` mit dem
  Spielverzeichnis eingerichtet), Ton über den Mixer, Filme über den eigenen FLC-Decoder.
- `src/gfx/flc.*`: Autodesk FLC/FLI (Chunks COLOR_256, COLOR_64, DELTA_FLC, DELTA_FLI, BLACK,
  BYTE_RUN, FLI_COPY). Gegen ffmpeg geprüft: TRAILER2, ULAB1, TILT, 00KERZE, TANKEN2, SUMPFSUE
  dekodieren über alle Bilder gleich **[B]** (2026-11-08; ffmpeg liefert zusätzlich das Ringbild).
- Das Archiv braucht lesbare Spieldaten: einen Ordner oder ein bereits eingerichtetes Abbild.

## Ergebnis (2026-11-08) [B]

14 Filme, 14 Musikstücke, 30 Sprachzeilen, 94 Geräusche (152 Dateien). Bis 0.3.1 waren es 100: Sechs benutzte Dateien
mit Umlaut (z. B. `TÜR.WAV`) galten als unbenutzt, weil UTF-8 mit CP437 verglichen wurde.

## Testen

`BS_ARCHIV=<Name>` öffnet das Archiv beim Start und spielt den Eintrag ab; mit `BS_SHOTS=<Verz.>`
und `BS_SHOT_FRAME=<n>` speichert das Startmenü sein n-tes Bild als `launcher.bmp`.
