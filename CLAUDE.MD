Lies zuerst PLAN.md (Datei heißt `PLAN.MD`), dort stehen Ziel, Phasen und Arbeitsregeln.

# Aktueller Stand

- **Phase 0, Schritt 1 (Inventar): erledigt** → `docs/inventory.md` (Auswertung),
  `docs/inventory_files.md` (generierte Liste aller 2637 Dateien).
  Generator: `python3 tools/inventory/bs_inventory.py ~/dumps/BazookaSue.img > docs/inventory_files.md`
- **Phase 0, Schritt 2 (Executable): erledigt** → `docs/executable.md`.
  Tool: `python3 tools/exe/le_info.py ~/dumps/BazookaSue_extracted/DEMO.EXE`
- **Phase 0, Schritt 3 (Toolchain): erledigt** → `docs/toolchain.md` §6 (Installationsstand).
  Die Flatpak-Version von DOSBox-X hat keinen Debugger; ein eigener Build mit Debugger liegt unter `~/src/dosbox-x`.
- **Phase 0, Schritt 4 (statische Rekompilierung): Bewertung erledigt** → `docs/static_recompilation.md`.
  (Die damalige Empfehlung „Neubau“ ist überholt, siehe `docs/decisions.md`.)
- LE → ELF für Ghidra: `sh tools/exe/ghidra/import_demo.sh` (Ghidra-Projekt und ELF liegen in
  `~/dumps/BazookaSue_re/`, nicht im Repo). Ghidra findet 1173 Funktionen, `__watcall` wird automatisch eingerichtet.
- Nebenaufgabe auf Wunsch des Nutzers: gestrichene Inhalte → `docs/cut_content.md`
  (Tool: `python3 tools/cutcontent/find_unreferenced.py ~/dumps/BazookaSue_extracted`).
  Nach Phase 1 und 2 nachziehen: DAT-Grafiken, toter Skriptcode, CHEAT-Skript, ITEMS.PCX.
- **Phase 0 ist abgeschlossen.** Entscheidungen des Nutzers: `docs/decisions.md`. `PLAN.MD` ist
  entsprechend angepasst (neue Phasen 1–4).
  **Weg: vollständige statische Rekompilierung mit SR, danach schrittweise durch eigenen Code ersetzen.**
  Der Nutzer bringt seine Originaldateien einschließlich `DEMO.EXE` selbst mit. Das Rekompilat entsteht
  beim Nutzer und kommt nie ins Repo.
- SR-Test (`docs/static_recompilation.md` §6): SR lädt `DEMO.EXE` fehlerfrei. Die x64-Übersetzung bricht
  ohne `.sci`-Dateien bei obj1+0x46049 ab (erwartet). SR liegt unter `~/src/SR` (Commit ac690dd),
  Builds unter `~/src/SR-build-{ORIG,X64,LLASM}`, Ausgaben unter `~/dumps/BazookaSue_re/sr/`.
- Entschieden: Backend **x64** (NASM 3.02 vorhanden), SR als **Submodul** `external/SR` (ac690dd).
  Nach dem Klonen: `git submodule update --init`.
- **Phase 1 ist abgeschlossen (2026-11-07).**
  - 1.1 `__watcall` in Ghidra (`docs/engine/calling_convention.md`), Bereiche Engine 0x10000 | Setup 0x293C0 |
    Bibl 0x2E397 | Runtime 0x54ED2 (`docs/engine/regions.md`).
  - 1.2/1.3 SR übersetzt vollständig, NASM assembliert: `recomp/build-x64.sh <DEMO.EXE>` → `build/recomp/DEMO.o`.
    Steuerdateien `recomp/x64/*.sci`, Doku `docs/recomp.md`.
  - 1.4 `docs/engine/interfaces.md`, `docs/symbols.md` (23 Skriptbefehle mit Namen, Sound-Glue 0x110A0–0x118F0).
- **Phase 2 ist abgeschlossen (2026-11-08, vom Nutzer bestätigt).** Freigegeben 2026-11-07 (`docs/decisions.md` Nr. 7/8). Doku: `docs/runtime.md`.
  - Bauen: `cmake -B build -DBS_DEMO_EXE=~/dumps/BazookaSue_extracted/DEMO.EXE && cmake --build build -j`
  - Starten: `build/bazookasue ~/dumps/BazookaSue_extracted --save <Verzeichnis>` (`BS_TRACE=all` für Protokoll).
    Für Tests ein Speicherverzeichnis im Scratchpad nehmen, nicht den SDL-Pref-Pfad.
  - **Meilenstein „Start“ erreicht:** Init-Routinen, `sue.cfg`, MSCDEX, `CODE`/`DAT` öffnen, dann erste
    VESA-Anfrage `4F00h` → sauberes Ende. Nicht umgesetzte Interrupts brechen mit Rücksprungadresse ab
    (`gdb` zeigt `loc_XXXXX` = Original-Adresse).
  - **Meilenstein „Grafik“ erreicht (2026-11-08):** VESA 101h (640×480×8) → SDL3, Palette über 3C8h/3C9h,
    PIT + Timer-Handler (`docs/gfx.md`, `docs/timer.md`). Die erste Szene läuft animiert.
    Tests ohne Fenster: `SDL_VIDEO_DRIVER=offscreen BS_SHOTS=<dir>` speichert Bilder.
  - **Eingabe über SDL** (2026-11-08): Tastatur → BIOS-Codes, Maus mit eigenem Zeiger der Engine,
    Klick lässt die Figur laufen (`docs/input.md`). Tests per Eingabe-Script `BS_INPUT=<datei>`.
  - **CD-Audio** (2026-11-08): MSCDEX 84h/85h/88h spielen aus dem Rohabbild (`--cd`), geprüft bitgleich
    (`docs/cdaudio.md`). Offen: welche Szene Skriptbefehl 0x55 auslöst.
  - **Sound (Weg B, entschieden 2026-11-08):** Glue 0x110A0–0x118F0 durch eigenen Code ersetzt, WAV-Effekte
    und Sprache laufen über den eigenen Mixer (`docs/sound.md`). Der Engine-Timer liefert jetzt die Spielzeit.
  - **Musik als OPL3-FM** (2026-11-08): ymfm (Submodul `external/ymfm`, Commit 81aec25, BSD-3), `.op3`-Bänke,
    MIDI-Treiber nach der Bibliothek (`docs/sound.md` §6). Noch nicht mit dem Original verglichen.
  - Speichern/Laden geht (DOS-Tastatur über int 21h). Zufallsklick-Läufe (3 × 3 min) ohne Absturz,
    Raumwechsel Straße ↔ Radiosender ↔ Diner geprüft.
  - **Intro** (`--intro`, 2026-11-08): dieselbe EXE mit `INTRO\SUE.CFG` nach dem Installer spielt `SUE.FLC`
    mit CD-Audio und WAVs **[B]**; ein Mausklick beendet es (Tasten fragt es nicht ab). Danach startet das
    Spiel im selben Prozess neu wie bei `SUE.BAT` (`docs/runtime.md` §8); `--intro-only` spielt nur das Intro.
  - Nächste Schritte: Klang gegen DOSBox-X prüfen, weiter ins Spiel testen. Offene Punkte: `docs/runtime.md` §7, `docs/timer.md` §6.
- **Neu entdeckt:** `INTRO/DEMO.EXE` ist eine **andere** EXE (504 335 statt 519 547 Byte). Die Haupt-EXE
  spielt das Intro mit den Intro-Daten vollständig ab **[B]**; ob sich die Intro-EXE anders verhält, ist offen **[V]**. Sie ist ein älterer
  Beta-Build derselben Engine (Text „Testen der BETA Version“, ohne Inventar); für das Intro unnötig.
- **Phase 4 begonnen (2026-11-08).** Format `CODE` vollständig (docs/formats/code.md,
  tools/formats/bs_code.py `check`: 111 Skripte, 263 103 Befehle, 0 Fehler). Sprachzeilen haben Text
  im Skript (Zweig ohne Sprache, `SET_TEXT`) → Untertitel möglich. Format `DAT` vollständig
  (docs/formats/dat.md, tools/formats/bs_dat.py `check`: 7140 Einträge decken alle 137 430 236 Byte,
  0 Fehler); kein Verzeichnis, adressiert über LOADRAW in CODE; Hauptplatz als Bild exportiert und geprüft.
- **Ersatz von Original-Funktionen** (2026-11-08, docs/ersatz.md): Haken + `BS_ERSATZ=an|aus|pruefen`,
  ersetzt: 0x13170 Treffertest, 0x1DF30 Maskenzeile, 0x28EE0 CRC, 0x27710/0x27AA0 Sprite-Kopieren,
  0x284A0/0x27310/0x26660 Bild zusammensetzen und ausgeben, 0x27540 Sprite zugeschnitten, 0x269F0
  Bildschirmausgabe und 0x21C30 Füllen (direkt in den Bildspeicher, kohärent mit der
  Windows-Fensterkopie), 76 Skriptbefehle, 0x130C0 Prozesswechsel (nur ohne Warten und ohne Wartefunktion, sonst Original), 0x28E80 Maus lesen, 0x1DC70 PCX-Zeilen, 0x1DE10 Größenspanne, 0x1BFD0 Laufwege, 0x23AF0 Tönung, 0x271B0 Sprite einordnen (script.cpp, Fehlerpfade bleiben Original),
  0x202E0 FLC-Bilddekoder, 0x224C0/0x22820 Textbreite und Text zeichnen, 0x23A40/0x23CF0
  Helligkeit und Palette in den DAC (Prüfmodus vergleicht auch den DAC);
  im Spiel und per Selbsttest (`BS_ERSATZ=selbsttest`) ohne Abweichung geprüft.
- **Archiv gestrichener Inhalte** (2026-11-08, docs/archive.md): im Startmenü, 158 ungenutzte Dateien,
  eigener FLC-Decoder (gegen ffmpeg geprüft), Musik/Ton über den Port.
- **Untertitel** (2026-11-08, docs/subtitles.md): Texte aus dem Zweig „Sprache aus“ der Skripte, beim
  Start aus CODE gelesen, Anzeige im Balken unter dem Spielfeld; im Spiel geprüft.
- **Schnellspeichern F5 / Schnellladen F9** (2026-11-08, docs/quicksave.md): Engine-Routinen über einen
  Haken zwischen zwei Skriptbefehlen (bs_vm_hook); Linux und Wine geprüft.
- **Bildfilter und Overlay** (2026-11-08, docs/gfx.md §5): F11 öffnet Einstellungen im Spiel (ImGui);
  Pixelig/Scharf-Weich/xBRZ (external/xbrz 1.9), Röhreneffekt, ganzzahlig; `anzeige.cfg`. Geprüft per
  Fensterbild (`BS_SHOTS_FENSTER`), im echten Fenster vom Nutzer noch nicht.
- **Hotspot-Anzeige auf F12** (2026-11-08, docs/hotspots.md): Stufen alles/Objekte/Bereiche/aus,
  Objekte pixelgenau umrissen (Treffertest nachgebaut), Lauffläche ausgeblendet, nur vom Skript
  abgefragte Nummern (Befehl 4/5, Stufe 2 erledigt);
  Lage geprüft (Lauffläche, Rathaustür).
- **Hotspot-Daten [B]:** Objektliste ab [0x86830] (Einträge 0x46 Byte
  in 0xA7310, x +0x0E, y +0x12, w +0x26, h +0x2A, Priorität +0x36), Mausmaske des Raums [0xA6F60]
  (Breite 0xABA26, Höhe 0xABA24, Format 0xABC5C), Scroll 0xABCA8/0xABCA0, Treffertest 0x13170.
  Ob ein Ziel wirklich anklickbar ist, steht nur im Raumskript (Opcodes 4/5) **[V]**.
- DOSBox-X mit Debugger: `~/src/dosbox-x/src/dosbox-x` (aus einem Terminal starten), siehe `docs/toolchain.md` §6.3.

# Wichtige Fakten (Details und Belege in docs/inventory.md)

- Das Image ist Raw 2352/Mode 2 XA (Nutzdaten ab Byte 24 jedes Sektors) und hat keine CUE-Datei.
  Danach folgt vermutlich eine CD-DA-Spur (≈ 8 min).
- Es ist eine **Compilation-CD**: Bazooka Sue + SeaFight (TriNodE) + Windows-Menü.
  Relevant sind nur `CODE`, `DAT`, `DEMO.EXE`, `FLC/`, `INV/`, `MIDI/`, `PATCH/`, `WAV/`, `INTRO/`.
- Die Spiel-EXE heißt `DEMO.EXE`. Das Intro hat eine eigene `INTRO/DEMO.EXE` (andere Größe) mit `INTRO/CODE` + `INTRO/DAT`.
- `DEMO.EXE` = LE + DOS/4GW 1.97, Watcom C/C++32 10.x, ohne Symbole und Debug-Info.
  Engine: „Black Box Engine (c) 1996 Ralf Wienand“ (eigene Skript-VM, kein SCUMM).
- Hardware: VESA per DPMI (4F00–4F07, Modusnummer noch offen), Junglevision Sound Drive +
  UltraMID, CD-Audio über MSCDEX (Skriptbefehl `start_cd_track`).
- Grafik 640×480×8 bpp folgt aus den Daten; im Code noch nicht bestätigt.
- Dateinamen in DOS-Codepage (Ü=0x9A, Ö=0x99). CP437 vs. CP850 ist noch nicht entschieden.
- Bei den meisten WAVs ist das RIFF-Längenfeld falsch (Dateigröße statt Größe − 8).

# Offene Fragen

Siehe `docs/inventory.md` §5, `docs/executable.md` §8, `docs/recomp.md` §5, `docs/engine/interfaces.md` §8.
Siehe auch `docs/runtime.md` §7.

# Arbeitsumgebung

- Entpackte CD-Daten: `~/dumps/BazookaSue_extracted/` (Namen CP437 → UTF-8, z. B. `WAV/067/TÜR.WAV`;
  die rohen Namensbytes stehen in `_names_cp437.tsv`). Neu erzeugen mit
  `python3 tools/inventory/bs_extract.py ~/dumps/BazookaSue.img ~/dumps/BazookaSue_extracted`
  (bricht ab, wenn das Ziel nicht leer ist).
- Niemals Spieldaten ins Repo legen; `.gitignore` deckt die üblichen Pfade ab.
- Werkzeuge: Python 3 (nur Standardbibliothek), Ghidra 12.1.3 (Flatpak, headless; Scripts in Java), rizin, ImHex,
  DOSBox-X/dosbox-staging (ohne Debugger), objdump, isoinfo, ffmpeg (nur zum Gegenprüfen).

## Phase 3 – Stand der Meilensteine (2026-11-08, Linux)

1. Start, `sue.cfg`: erledigt.
2. Erster Raum mit korrekter Palette: erledigt.
3. Maus/Tastatur, Sue läuft, Verben/Inventar: erledigt (Rechtsklick-Aktionen, Inventar, Optionen).
4. Datei-I/O, FLC: erledigt (Intro-FLC vollständig); Zwischensequenzen im Spiel noch nicht gezielt gesehen.
5. Sprache/Effekte: erledigt. 6. Musik/CD-Audio: erledigt. Vom Nutzer im Fenster gespielt (2026-11-08): „Ton klingt gut, Spiel läuft sauber“;
   ein genauer Vergleich mit DOSBox-X steht noch aus.
7. Laden/Speichern: erledigt (Wiederherstellung nicht im Detail geprüft).
8. Durchspielbar inkl. Intro: Intro + Spielstart erledigt. Durchspielen nach Lösung (xeen.de, kerstins-spieleloesungen.de)
   über `BS_CONTROL` begonnen (2026-11-08): Tag 1 bis „mit dem Wagen wegfahren“ ohne Fehler (Friseur, Kofferraum,
   Hotel mit Zwischenszene, Speichern, Gespräche). Gefunden und behoben: Mauskoordinaten (`docs/input.md`).
   Mit Longplay-Video als Vorlage (Video außerhalb des Repos, `~/dumps/BazookaSue_re/`) weiter bis ~18:50 des
   Videos: Café, Billard, Limousine/Kühlerfigur, Gespräch in der Lola-Straße – alles wie im Original [B].
   Danach pausiert: Der Nutzer spielt selbst weiter, automatisches Durchspielen kostet zu viele Tokens.
- Startmenü (Dear ImGui, docs/launcher.md): Spieldaten aus CD-Abbild oder Ordner, CD-Musik, Intro,
  Vollbild; Einrichten aus dem Abbild byte-gleich zur Python-Entpackung [B]. Vom Nutzer im Fenster
  ausprobiert (2026-11-14): Dateidialoge, Optionen und Spielstart funktionieren [B].
- Windows-Build: baut als MinGW-Cross-Build (`cmake/mingw-w64.cmake`, docs/runtime.md §1/§3) und läuft
  unter Wine: Intro → Spiel, Neustart im Prozess, Beenden [B]. Auf echtem Windows **nicht getestet**
  (Abbild bei 0x10000 [V]). Speichern unter Windows ungetestet. Plattformcode: `platform/vmem.*`.
