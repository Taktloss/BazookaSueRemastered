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

## 6. Installationsstand (2026-11-07, nach Freigabe)

| Werkzeug | Stand | Beleg |
|---|---|---|
| DOSBox-X | **installiert**: Flatpak `com.dosbox_x.DOSBox-X` 2026.10.01 (user, Flathub, Commit f1c4414) | `flatpak install --user -y flathub com.dosbox_x.DOSBox-X` → „Installation abgeschlossen“; Log: `DOSBox-X version 2026.10.01 Commit f1c4414 (Linux SDL2 64-bit)` |
| rizin | **war schon installiert**: 0.7.4 (`rizin-0.7.4-9.fc43`) | `rpm -q rizin` |
| gdb | **war schon installiert**: 17.2 (`gdb-17.2-4.fc44`) | `rpm -q gdb` |

`sudo` braucht ein Passwort (`sudo -n true` → „Ein Passwort ist notwendig“). Ein dnf-Aufruf war aber
nicht nötig, weil rizin und gdb zum Zeitpunkt der Installation schon vorhanden waren.

### 6.1 DOSBox-X: Der integrierte Debugger fehlt im Flathub-Build **[B]**

- Das Binary (`files/bin/dosbox-x` im Flatpak) linkt **kein (n)curses** (`objdump -p`: NEEDED u. a. SDL2,
  libavcodec, fluidsynth, aber keine curses-Bibliothek). Es enthält auch keine curses-Symbole
  (`initscr`, `wrefresh`, `newwin`: 0 Treffer in `strings`). Der DOSBox-X-Debugger benötigt curses.
- Die Debugger-Befehle (`BPINT`, `BPLM`, `MEMDUMPBIN`, „Breakpoint list“) kommen im Binary nicht vor.
  Vorhanden sind nur die Hilfetexte der Kommandozeile/Konfiguration (`-break-start`, „The run mode when the
  DOSBox-X Debugger starts“). Diese Texte werden unabhängig von der Build-Option eingebaut.
- Gegenprobe: `flatpak run --env=SDL_VIDEODRIVER=dummy com.dosbox_x.DOSBox-X -break-start -c exit`
  läuft ohne Halt durch (Rückgabewert 0) und erzeugt dasselbe Log wie ohne `-break-start`. Ein Build mit
  Debugger würde beim Start im Debugger anhalten.

Folgen und Optionen (Entscheidung beim Nutzer, sobald Laufzeitbelege gebraucht werden, spätestens in Phase 2):

1. DOSBox-X selbst aus den Quellen mit `--enable-debug` (bzw. `=heavy`) bauen. Dafür braucht es
   zusätzlich `ncurses-devel` und die SDL2-/Build-Abhängigkeiten, also **neue Pakete → Rückfrage**.
2. Ohne Debugger arbeiten: die Logging-Optionen von DOSBox-X (`[log]`, z. B. `logfile`, `int21`,
   `fileio`; die Strings `debug_logint21`/`debug_logfileio` sind im Binary vorhanden) und gezielte
   Speicherabbilder. Ob diese Optionen in diesem Build ohne Debugger wirklich Ausgaben erzeugen, ist
   **[V]** und noch nicht geprüft.

### 6.2 Ghidra headless (Flatpak)

- Vor dem ersten Headless-Lauf muss `/var/config/ghidra.properties` in der Sandbox existieren. Sonst
  bricht `analyzeHeadless` mit „Cannot launch from repo because Ghidra has not been compiled …“ ab, weil
  `support/launch.properties` ein Symlink dorthin ist. Normalerweise legt der GUI-Starter die Datei an.
  Einmalig von Hand:
  `flatpak run --command=sh org.ghidra_sre.Ghidra -c '[ -f /var/config/ghidra.properties ] || cp /app/lib/ghidra/support/launch.properties.orig /var/config/ghidra.properties'`
- Jython ist in Ghidra 12.1.3 nicht enthalten (kein `Ghidra/Features/Jython`). Die Scripts unter
  `tools/exe/ghidra/` sind deshalb in Java geschrieben. JSON wird mit dem mitgelieferten Gson 2.13.2 gelesen.
- Ghidra sieht in der Sandbox nur `$HOME` (`filesystems=home`). Scripts unter `/tmp` werden nicht
  gefunden.
- Kompletter Ablauf (LE → ELF → Prüfung → Ghidra-Projekt `~/dumps/BazookaSue_re/ghidra/BazookaSue`):
  `sh tools/exe/ghidra/import_demo.sh`. Laufzeit ca. 20 s.
- Ghidra 12.1.3 hat für x86-32 keine Watcom-Aufrufkonvention (Compiler-IDs in `x86.ldefs`: windows,
  clangwindows, gcc, borlandcpp, borlanddelphi, golang) **[B]**. Das Projekt läuft vorerst mit `gcc`.
  Für brauchbare Parameter im Decompiler muss man in Phase 2 eine `__watcall`-Prototyp-Erweiterung
  (Specification Extension) anlegen.

### 6.3 DOSBox-X mit Debugger, selbst gebaut (Freigabe des Nutzers vom 2026-11-07)

- Quelle: Tag `dosbox-x-v2026.10.01` (Commit b6abbd5), flach geklont nach `~/src/dosbox-x`.
- Build: `./autogen.sh && ./configure --enable-debug=heavy --enable-sdl2 --prefix=$HOME/src/dosbox-x-install && make -j14`
  (Logs: `~/src/dbx_configure.log`, `~/src/dbx_make.log`). **Es waren keine neuen Pakete nötig**:
  `ncurses-devel` 6.6, `sdl2-compat-devel` 2.32.74, `zlib-ng-compat-devel`, `libpng-devel`, `freetype-devel`
  waren vorhanden. Ohne ALSA-MIDI, pcap, slirp, FluidSynth und NASM – für die Analyse nicht nötig.
- Ergebnis: `~/src/dosbox-x/src/dosbox-x`, „DOSBox-X version 2026.10.01 SDL2“. In `config.h` sind
  `C_DEBUG 1` und `C_HEAVY_DEBUG 1` gesetzt, das Binary ist gegen `libncurses.so.6` gelinkt, und die
  Debugger-Befehle (`BPINT`, `MEMDUMPBIN`) sind enthalten **[B]**.
- Funktionstest: Start im Pseudo-Terminal mit `-break-start` zeigt die Debugger-Oberfläche (Register,
  „Data view (segmented)“, „Code Overview“, „TYPE HELP (+ENTER) TO GET AN OVERVIEW OF ALL COMMANDS“) **[B]**.
  Der Debugger braucht ein echtes Terminal (curses). Start also aus einer Konsole heraus, nicht aus der
  GUI-Verknüpfung.
