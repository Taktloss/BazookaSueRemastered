Lies zuerst PLAN.md (Datei heißt `PLAN.MD`), dort stehen Ziel, Phasen und Arbeitsregeln.

# Aktueller Stand

- **Phase 0, Schritt 1 (Inventar): erledigt** → `docs/inventory.md` (Auswertung),
  `docs/inventory_files.md` (generierte Liste aller 2637 Dateien).
  Generator: `python3 tools/inventory/bs_inventory.py ~/dumps/BazookaSue.img > docs/inventory_files.md`
- **Phase 0, Schritt 2 (Executable): erledigt** → `docs/executable.md`.
  Tool: `python3 tools/exe/le_info.py ~/dumps/BazookaSue_extracted/DEMO.EXE`
- **Phase 0, Schritt 3 (Toolchain): erledigt** → `docs/toolchain.md` §6 (Installationsstand).
  DOSBox-X (Flatpak) hat **keinen** Debugger; rizin 0.7.4 und gdb 17.2 sind vorhanden.
- **Phase 0, Schritt 4 (statische Rekompilierung): Bewertung erledigt** → `docs/static_recompilation.md`.
  Empfehlung: Neubau als Hauptweg, einzelne Original-Funktionen als Testorakel (Option C).
- LE → ELF für Ghidra: `sh tools/exe/ghidra/import_demo.sh` (Ghidra-Projekt und ELF liegen in
  `~/dumps/BazookaSue_re/`, nicht im Repo). Ghidra findet 1173 Funktionen; eine Watcom-Aufrufkonvention fehlt noch.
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
- **Phase 1, Schritt 1: erledigt.** `__watcall` in Ghidra (`docs/engine/calling_convention.md`, `unaff_`-Funktionen
  222 → 78, Engine 38 → 9) und Bereichsgrenzen Engine 0x10000 | Setup 0x293C0 | Bibl 0x2E397 | Runtime 0x54ED2
  (`docs/engine/regions.md`). `import_demo.sh` richtet die Konvention automatisch ein.
- **Nächster Schritt: Phase 1, Schritt 2** – SR-.sci-Dateien. Beginn mit dem SR-x64-Abbruch bei obj1+0x46049
  (Runtime) und den 1375 nicht eingeordneten Fixup-Zielen.
  Danach die `.sci`-Dateien (Arbeitsverzeichnis für SR-Läufe: `~/dumps/BazookaSue_re/sr/x64`).
- DOSBox-X mit Debugger: `~/src/dosbox-x/src/dosbox-x` (aus einem Terminal starten), siehe `docs/toolchain.md` §6.3.

# Wichtige Fakten (Details und Belege in docs/inventory.md)

- Das Image ist Raw 2352/Mode 2 XA (Nutzdaten ab Byte 24 jedes Sektors) und hat keine CUE-Datei.
  Danach folgt vermutlich eine CD-DA-Spur (≈ 8 min).
- Es ist eine **Compilation-CD**: Bazooka Sue + SeaFight (TriNodE) + Windows-Menü.
  Relevant sind nur `CODE`, `DAT`, `DEMO.EXE`, `FLC/`, `INV/`, `MIDI/`, `PATCH/`, `WAV/`, `INTRO/`.
- Die Spiel-EXE heißt `DEMO.EXE`. Das Intro läuft über dieselbe Engine mit `INTRO/CODE` + `INTRO/DAT`.
- `DEMO.EXE` = LE + DOS/4GW 1.97, Watcom C/C++32 10.x, ohne Symbole und Debug-Info.
  Engine: „Black Box Engine (c) 1996 Ralf Wienand“ (eigene Skript-VM, kein SCUMM).
- Hardware: VESA per DPMI (4F00–4F07, Modusnummer noch offen), Junglevision Sound Drive +
  UltraMID, CD-Audio über MSCDEX (Skriptbefehl `start_cd_track`).
- Grafik 640×480×8 bpp folgt aus den Daten; im Code noch nicht bestätigt.
- Dateinamen in DOS-Codepage (Ü=0x9A, Ö=0x99). CP437 vs. CP850 ist noch nicht entschieden.
- Bei den meisten WAVs ist das RIFF-Längenfeld falsch (Dateigröße statt Größe − 8).

# Offene Fragen

Siehe `docs/inventory.md` §5 und `docs/executable.md` §8.

# Arbeitsumgebung

- Entpackte CD-Daten: `~/dumps/BazookaSue_extracted/` (Namen CP437 → UTF-8, z. B. `WAV/067/TÜR.WAV`;
  die rohen Namensbytes stehen in `_names_cp437.tsv`). Neu erzeugen mit
  `python3 tools/inventory/bs_extract.py ~/dumps/BazookaSue.img ~/dumps/BazookaSue_extracted`
  (bricht ab, wenn das Ziel nicht leer ist).
- Niemals Spieldaten ins Repo legen; `.gitignore` deckt die üblichen Pfade ab.
- Werkzeuge: Python 3 (nur Standardbibliothek), Ghidra 12.1.3 (Flatpak, headless; Scripts in Java), rizin, ImHex,
  DOSBox-X/dosbox-staging (ohne Debugger), objdump, isoinfo, ffmpeg (nur zum Gegenprüfen).
