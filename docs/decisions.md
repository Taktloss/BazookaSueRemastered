# Entscheidungen des Nutzers

## 2026-11-07 – nach Phase 0

1. **Vollständige statische Rekompilierung statt Neubau** (Option B aus `static_recompilation.md`).
   Bedingung des Nutzers: Jeder bringt seine **eigenen Originaldateien** mit.
   Umsetzung nach dem Modell von SR **[B]** (README von M-HT/SR: „The generated … assembler version of the
   executable is not part of the project“):
   - Im Repo liegen nur **eigener Code**: Rekompilierer bzw. dessen Konfiguration (Code/Daten-Klassifikation,
     Ersetzungslisten), die Laufzeitschicht (DOS/DPMI/VESA/Sound/MSCDEX/Maus/Tastatur → SDL3) und
     Build-Scripts.
   - Der rekompilierte Code wird **beim Nutzer aus seiner eigenen `DEMO.EXE` erzeugt** (Build-Schritt
     oder erster Start). Er landet nie im Repo und wird nicht verteilt. Damit bleibt die PLAN-Regel
     „keine Disassembly-Dumps oder großen Code-Auszüge aus der EXE ins Repo“ gewahrt.
   - Zur Laufzeit lädt der Port die Spieldaten (`CODE`, `DAT`, `WAV/`, `FLC/` …) wie gehabt aus dem
     Verzeichnis des Nutzers.
   - Offen: Rekompilierer **SR (M-HT) als externes Build-Werkzeug** benutzen oder **einen eigenen**
     schreiben. SR steht unter MIT-Lizenz (alternativ GPLv2+/LGPLv2.1+) **[B]** (README) und
     unterstützt Watcom-LE (Albion) **[B]**. Die Nutzung wäre eine neue Abhängigkeit, braucht also
     eine Rückfrage.
2. **Orakel (Option C) ja**, sofern es noch Sinn ergibt. In der neuen Rolle dient es zum
   **Absichern des Rekompilats**: einzelne Funktionen gegen Laufzeitwerte aus DOSBox-X prüfen und
   die Ersatzfunktionen (z. B. CRT-/Sound-API) gegen das Original testen. Voraussetzung ist eine
   `__watcall`-Konvention in Ghidra (wird ohnehin für die Analyse der API-Grenzen gebraucht).
3. **DOSBox-X mit Debugger selbst bauen: ja.** Quelle: Tag `dosbox-x-v2026.10.01` nach
   `~/src/dosbox-x`, `--enable-debug=heavy`, Installation nach `~/src/dosbox-x-install`. Es waren keine
   neuen Pakete nötig (`ncurses-devel`, `sdl2-compat-devel`, `zlib-ng-compat-devel` waren vorhanden).

## 2026-11-07 – Rekompilierer-Details

4. **Rekompilierung mit späterem schrittweisem Ersetzen** bestätigt. Rekompilierer: **SR** (kein eigener).
5. **Backend: `x64`** (SR `OUT_X64`, NASM). Installiert ist NASM 3.02, nicht von dem Fehler in 2.15.03–2.15.05
   betroffen. 32 Bit (`OUT_X86`) wurde verworfen: Dafür fehlten die i686-Entwicklerpakete, `gcc -m32` linkt
   nicht.
6. **SR als Git-Submodul** unter `external/SR`, fest auf Commit `ac690dd` (2026-08-27).

## 2026-11-07 – Phase 2

7. **Phase 2 freigegeben** in der vorgeschlagenen Reihenfolge: CMake-Gerüst, Speicherabbild, DOS-
   Dateifunktionen in `x86_int`, `main_` bis zur ersten VESA-Anfrage (Meilenstein „Start“).
8. **Laufzeitschicht in C++20** (wie PLAN), nicht in C wie bei Albion. Von Albion werden nur Ideen
   übernommen, kein Code. Unverändert aus dem Submodul eingebunden sind nur die allgemeinen SR-Brücken
   `asm_int.asm` und `asm_inout.asm` (MIT).

## 2026-11-08 – Sound

9. **Sound über Ersatz der Glue-Funktionen** 0x110A0–0x118F0 (`docs/sound.md` §3, Weg B), nicht über
   Hardware-Emulation. WAV, Sprache und Effekte über SDL3.
10. **Musik als OPL3-FM mit den Originalbänken** (`jv_2op.op3`, `fat4.op3`): OPL3-Emulator (Vorschlag
    ymfm, BSD-3) plus eigener Parser für das Bankformat und eigene MIDI→OPL-Stimmenverteilung. Keine
    SoundFont.
11. **ymfm als Git-Submodul** unter `external/ymfm`, fest auf Commit `81aec25` (2026-07-27), BSD-3. Gebaut wird
    nur der OPL-Teil (`ymfm_opl/adpcm/pcm/misc.cpp`), ohne Warnungen (Fremdcode).

## 2026-11-08 – Windows

12. **Windows als MinGW-w64-Cross-Build** (GCC 16.2.1, binutils 2.46, SDL3 3.4.18, Fedora-Pakete), Test unter Wine 11.21 Staging.
    Statisch gegen libgcc/libstdc++/winpthread, nur `SDL3.dll` liegt daneben. NASM erzeugt `win64`
    (seit Entscheidung 19 nur noch für die Brücken, das Rekompilat ist überall ELF64);
    die Assembler-Brücken bauen den Rahmen wie `SECTION_PROLOG` von SR.
13. **Speicher unter 1 MiB im Programmabbild** (Abschnitt `.dosmem`, Abbild bei 0x10000) statt
    Umschreiben der Segment-Adressen: Das Spiel rechnet DOS-Segmente selbst in lineare Adressen um
    und erwartet das VGA-Fenster bei 0xA0000 (docs/runtime.md §3).

## 2026-11-08 – Startmenü

14. **Startmenü mit Dear ImGui** (Freigabe des Nutzers): Submodul `external/imgui`, Tag v1.93.0
    (Commit c1aaac65e, 2026-10-14), MIT. Gebaut werden Kern sowie die Backends SDL3 und
    SDL_Renderer3, ohne Warnungen (Fremdcode).
15. **Spieldaten direkt aus dem CD-Abbild** (Freigabe des Nutzers): eigener ISO-9660-Leser, Datenspur
    wird einmalig in den Benutzerordner ausgelesen (docs/launcher.md). Ordner gehen weiterhin.

## 2026-11-08 – Bildfilter

17. **xBRZ 1.9** (Wahl des Nutzers) als Quellcode in `external/xbrz/` (kein Git-Repo upstream; Herkunft
    und SHA-256 in `HERKUNFT.md`), GPL-3.0. Dazu eigene Filter Scharf-Weich, Röhreneffekt und
    ganzzahlige Skalierung über SDL_Renderer (docs/gfx.md §5).

## 2026-11-08 – Lizenz

16. **GPL-3.0** für den eigenen Code (Wahl des Nutzers), Text in `LICENSE` (von GitHub,
    `gh api licenses/gpl-3.0`). Verträglich mit SR (MIT), Dear ImGui (MIT), ymfm (BSD-3) und SDL3 (zlib).
    Gilt nicht für das Rekompilat aus der Nutzer-EXE und nicht für Spieldaten.

## 2026-11-08 – Ersatz von Original-Funktionen

18. **Haken am Funktionsanfang statt Änderung im Rekompilat.** Der Ersatz hängt sich per
    `instruction_replacements.sci` vor den ersten Befehl; das Original bleibt vollständig erhalten.
    So kann jede Funktion zur Laufzeit zwischen Ersatz, Original und Vergleich umgeschaltet werden
    (`BS_ERSATZ`, docs/ersatz.md). Der Ersatz bildet auch Register nach, die Aufrufer lesen könnten;
    wo das nachweislich keiner tut, wird nur die Speicherwirkung verglichen.

## 2026-11-14 – Auslieferung ohne Spielcode

19. **Rekompilat zur Laufzeit laden statt einlinken.** Ein fertiges Programm mit eingelinktem Rekompilat
    würde abgeleiteten Code des Originals verteilen. Deshalb übersetzt die Einrichtung beim Nutzer die
    `DEMO.EXE` von dessen CD (`src/platform/game_code_build.cpp`: dieselben Schritte wie
    `recomp/build-x64.sh`, die Python-Hilfen in C++), und `game_code.cpp` lädt das ELF64-Objekt an die
    feste Adresse 0x20000000 und löst seine Relokationen auf. Weil SR und NASM 3.02 bei derselben EXE
    dasselbe Objekt erzeugen, stehen die Symboladressen schon beim Bauen fest (`recomp/symbols.py`,
    `--defsym`); der Lader prüft sie. Ein eigener Lader statt mitgeliefertem Linker: ein Objektformat
    (ELF64 auf beiden Systemen), drei Relokationstypen, kein weiteres Werkzeug. Geprüft: Übersetzung
    beim Nutzer Byte für Byte gleich dem Build (Linux und Windows/Wine), Selbsttest 0 Abweichungen.
    Pakete: `tools/release/paket.sh`, Prüfung auf Spielcode/EXE-Stücke: `pruefe_paket.py`.
    Das Linux-Paket baut `paket.sh` in einem Podman-Container mit AlmaLinux 8 und gcc-toolset-13
    (`tools/release/linux.Containerfile`, SDL3 und NASM aus den Quellen): Es braucht dann nur glibc 2.27
    und libstdc++ von GCC 6. Geprüft in Ubuntu 18.04 und Debian 10 (Übersetzung gleich dem Build).
    Dafür startet die Einrichtung SR und NASM mit `fork`/`exec` statt `posix_spawn` (das Setzen des
    Arbeitsverzeichnisses gibt es dort erst ab glibc 2.29).
20. **Platz für den Spielcode im Programmabbild (Linux).** Der Abschnitt `.spielcode` liegt beim Linken
    fest auf 0x20000000 (4 MiB). Vorher wurde der Bereich erst zur Laufzeit angefordert, und der Kernel
    legte dort ab und zu den Heap hin: 5 von 1200 Starts brachen ab. Jetzt 0 von 2400 **[B]**.
21. **Prüfsumme für den Spielcode.** Neben `DEMO.o` liegt `DEMO.o.pruefsumme` (FNV-1a, 64 Bit). Fehlt sie
    oder passt sie nicht, übersetzt der Port neu; nach dem Update von 0.3.x also einmal beim ersten Start.
