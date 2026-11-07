# Phase 0.3 – Toolchain-Vorschlag

Stand: 2026-11-07, System Nobara (Fedora-44-Basis). Bestand wurde per `command -v`, `rpm`, `flatpak`
und `dnf list --available` geprüft. **Installiert wird erst nach OK.**

## 1. Bereits vorhanden (keine Aktion nötig)

| Werkzeug | Version | Zweck |
|---|---|---|
| Ghidra (Flatpak `org.ghidra_sre.Ghidra`) | 12.1.3 | Haupt-Disassembler und Decompiler, auch headless (`/app/lib/ghidra/support/analyzeHeadless` im Flatpak) |
| ImHex | 1.37.4 | Hex-Editor; Formatbeschreibungen als `.hexpat` für Phase 1 |
| dosbox-staging | 0.82.2 | Referenz für das Verhalten (ohne Debugger) |
| GCC / Clang | 16.2.1 / 22.1.8 | Port-Build (C++20) |
| CMake / Ninja | 4.3.0 / vorhanden | Build-System |
| SDL3 (Entwicklerpaket) | 3.4.18 | Port: Grafik, Input, Audio |
| Python | 3.14.8 | Analyse- und Extraktionstools, **nur Standardbibliothek** |
| GNU objdump, isoinfo, 7z, ffmpeg | – | Hilfsmittel (ffmpeg nur zum Gegenprüfen von FLC/WAV, nicht im Port) |

## 2. Wichtige Einschränkung: Ghidra kann kein LE

Ghidra 12.1.3 bringt Loader für MZ, NE, PE, ELF, COFF, OMF u. a. mit, **aber keinen für LE/LX**
**[B]**: Klassenliste in `Ghidra/Features/Base/lib/Base.jar`. Möglichkeiten:

| Weg | Vorteile | Nachteile |
|---|---|---|
| **A. Eigener Konverter `tools/exe/le2elf.py`** (empfohlen) | LE-Header und Fixups parsen wir schon (`le_info.py`). Die Objekte kommen als ELF32-i386-Segmente an ihre Basisadressen, die Fixups werden vorab angewandt, zusätzlich wird eine Liste der Fixup-Ziele für ein Ghidra-Script erzeugt. Reproduzierbar und ohne Fremdcode | etwas Eigenaufwand (ca. 150 Zeilen) |
| B. Drittanbieter-Extension „ghidra-lx-loader“ | fertig | muss zu Ghidra 12.1 passen und meist selbst gebaut werden; Pflegezustand ungewiss |
| C. Rohbinary laden + Script für Fixups | ohne Konverter | fehleranfälliger, gleicher Aufwand wie A |

## 3. Vorschlag zur Installation

| # | Paket | Quelle | Version | Wozu | Priorität |
|---|---|---|---|---|---|
| 1 | `rizin` | dnf (Nobara) | 0.7.4 | lädt LE **nativ**; schneller Gegencheck zum ELF-Konverter, scriptbar | hoch |
| 2 | **DOSBox-X** | Flatpak `com.dosbox_x.DOSBox-X` (Flathub) | 2026.10.01 | Referenz mit **integriertem Debugger**: Breakpoints, Speicherdumps, Logging von `int 10h`/`int 2Fh`. Damit lassen sich VESA-Modus, CD-Track und Skriptablauf zur Laufzeit belegen. Ob der Debugger in diesem Build aktiv ist, prüfe ich nach der Installation | hoch |
| 3 | `gdb` | dnf | 17.2 | Debugging des Ports ab Phase 3 | mittel |

**Bewusst nicht vorgeschlagen bzw. später:**

- **Kaitai Struct**: nicht in den Paketquellen. Der Compiler wäre ein zusätzliches Java/Scala-Paket
  von außen. Vorschlag: Formate in Markdown (Phase-1-Vorgabe) + ImHex-`.hexpat` + Python-Tool
  beschreiben. Das reicht und vermeidet doppelte Pflege.
- **Cutter** (GUI für rizin): optional, nicht nötig.
- **Windows-Cross-Build** (`mingw64-gcc-c++`, `mingw64-SDL3`, beides per dnf, SDL3 3.4.18) und
  **MIDI-Synthese** (`fluidsynth` 2.6.1 + `fluid-soundfont-gm`): Das sind Entscheidungen über
  Port-Abhängigkeiten. Ich lege sie zu Beginn von Phase 3 bzw. bei Meilenstein 6 zur Entscheidung vor.
- **Watcom-Bibliothekssignaturen** (FID/FLIRT): Dafür bräuchte man die passenden Watcom-10.x-
  Bibliotheken. Klärung bei Bedarf in Phase 2. Bis dahin werden Runtime-Funktionen von Hand
  benannt.

## 4. Ablage im Repo

- `tools/exe/` – LE-Werkzeuge (`le_info.py`, geplant `le2elf.py`, Ghidra-Scripts)
- `tools/imhex/` – `.hexpat`-Dateien zu den Formaten
- `tools/<format>/` – Extraktions-/Ansichtstools aus Phase 1
- Ghidra-Projekt, Disassembly und Speicherabbilder **außerhalb des Repos**, z. B.
  `~/dumps/BazookaSue_re/`. Namen und Erkenntnisse gehen nach `docs/symbols.md`.

## 5. Installationsbefehle (nach Freigabe)

```sh
sudo dnf install rizin gdb
flatpak install --user flathub com.dosbox_x.DOSBox-X
```
