Lies zuerst PLAN.md (Datei heißt `PLAN.MD`), dort stehen Ziel, Phasen und Arbeitsregeln.

# Aktueller Stand

- **Phase 0, Schritt 1 (Inventar): erledigt** → `docs/inventory.md` (Auswertung),
  `docs/inventory_files.md` (generierte Liste aller 2637 Dateien).
  Generator: `python3 tools/inventory/bs_inventory.py ~/dumps/BazookaSue.img > docs/inventory_files.md`
- **Phase 0, Schritt 2 (Executable): erledigt** → `docs/executable.md`.
  Tool: `python3 tools/exe/le_info.py ~/dumps/BazookaSue_extracted/DEMO.EXE`
- **Phase 0, Schritt 3 (Toolchain): Vorschlag in `docs/toolchain.md` vom Nutzer freigegeben.**
  Installation, `le2elf.py` und Schritt 4 laufen gerade (Ergebnis in `docs/toolchain.md`,
  `docs/static_recompilation.md`).
- Nebenaufgabe auf Wunsch des Nutzers: gestrichene Inhalte → `docs/cut_content.md`
  (Tool: `python3 tools/cutcontent/find_unreferenced.py ~/dumps/BazookaSue_extracted`).
  Nach Phase 1 und 2 nachziehen: DAT-Grafiken, toter Skriptcode, CHEAT-Skript, ITEMS.PCX.
- Danach: Installation, `tools/exe/le2elf.py` (Ghidra hat keinen LE-Loader),
  danach Schritt 4: Bewertung statische Rekompilierung.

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
- Bisher verwendet: Python 3 (nur Standardbibliothek), `isoinfo`, GNU `objdump`, `strings`. Die Toolchain wird in Phase 0.3
  festgelegt.
