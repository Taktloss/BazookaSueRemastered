Lies zuerst PLAN.md (Datei heißt `PLAN.MD`), dort stehen Ziel, Phasen und Arbeitsregeln.

# Aktueller Stand

- **Phase 0, Schritt 1 (Inventar): erledigt** → `docs/inventory.md` (Auswertung),
  `docs/inventory_files.md` (generierte Liste aller 2637 Dateien).
  Generator: `python3 tools/inventory/bs_inventory.py ~/dumps/BazookaSue.img > docs/inventory_files.md`
- Nächster Schritt: **Phase 0, Schritt 2** – `DEMO.EXE` analysieren (MZ/LE?, DOS/4GW,
  Compiler-Signatur) → `docs/executable.md`.

# Wichtige Fakten (Details und Belege in docs/inventory.md)

- Das Image ist Raw 2352/Mode 2 XA (Nutzdaten ab Byte 24 jedes Sektors) und hat keine CUE-Datei.
  Danach folgt vermutlich eine CD-DA-Spur (≈ 8 min).
- Es ist eine **Compilation-CD**: Bazooka Sue + SeaFight (TriNodE) + Windows-Menü.
  Relevant sind nur `CODE`, `DAT`, `DEMO.EXE`, `FLC/`, `INV/`, `MIDI/`, `PATCH/`, `WAV/`, `INTRO/`.
- Die Spiel-EXE heißt `DEMO.EXE`. Das Intro läuft über dieselbe Engine mit `INTRO/CODE` + `INTRO/DAT`.
- Grafik 640×480×8 bpp (VESA), noch nicht im Code bestätigt.
- Dateinamen in DOS-Codepage (Ü=0x9A, Ö=0x99). CP437 vs. CP850 ist noch nicht entschieden.
- Bei den meisten WAVs ist das RIFF-Längenfeld falsch (Dateigröße statt Größe − 8).

# Offene Fragen

Siehe `docs/inventory.md`, Abschnitt 5.

# Arbeitsumgebung

- Entpackte CD-Daten: `~/dumps/BazookaSue_extracted/` (Namen CP437 → UTF-8, z. B. `WAV/067/TÜR.WAV`;
  die rohen Namensbytes stehen in `_names_cp437.tsv`). Neu erzeugen mit
  `python3 tools/inventory/bs_extract.py ~/dumps/BazookaSue.img ~/dumps/BazookaSue_extracted`
  (bricht ab, wenn das Ziel nicht leer ist).
- Niemals Spieldaten ins Repo legen; `.gitignore` deckt die üblichen Pfade ab.
- Bisher verwendet: Python 3 (nur Standardbibliothek), `isoinfo`. Die Toolchain wird in Phase 0.3
  festgelegt.
