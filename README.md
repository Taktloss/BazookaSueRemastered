<div align="center">

<img src="docs/logo/logo.svg" alt="Bazooka Sue Remastered" width="720">

**Das Adventure Bazooka Sue (Starbyte, 1996) läuft nativ auf Linux und Windows.**<br>
Kein DOSBox, kein Emulator: Der Code deiner Original-CD wird in ein echtes PC-Programm übersetzt.

![Linux](https://img.shields.io/badge/Linux-x86--64-e23d8f)
![Windows](https://img.shields.io/badge/Windows-nur_unter_Wine_getestet-e23d8f)
![Lizenz](https://img.shields.io/badge/Lizenz-GPL--3.0-2b1d4a)

### [Herunterladen](../../releases/latest)

[Loslegen](#loslegen) · [Stand](#stand) · [Steuerung](#steuerung) · [Selbst bauen](#selbst-bauen) · [Wie es funktioniert](#wie-es-funktioniert)

<img src="docs/bilder/startmenue.png" alt="Startmenü des Ports vor der Auswahl der Spieldaten" width="720">

</div>

> [!IMPORTANT]
> **Vom Spiel ist nichts enthalten**, weder Spieldaten noch Programmcode. Du brauchst deine eigene
> Original-CD von Bazooka Sue, als Abbild oder als kopierten Ordner.

## Was der Port kann

| | |
|---|---|
| **Einfacher Start** | CD-Abbild oder Ordner wählen oder aufs Fenster ziehen, „Spielen“, fertig |
| **Schärferes Bild** | Fenster beliebig groß oder Vollbild, Bildfilter (aus, Scharf-Weich, xBRZ), Röhrenmonitor |
| **Ton wie 1996** | Sprache, Geräusche, Musik als OPL3-FM-Klang, CD-Musik direkt aus dem Abbild |
| **Untertitel** | zur Sprachausgabe, aus den Texten im Spiel |
| **Klickbare Stellen** | F12 hebt hervor, worauf das Spiel reagiert |
| **Schnellspeichern** | F5 speichert, F9 lädt, dazu die 100 Plätze des Originals |
| **Archiv** | gestrichene Filme (auch ein unveröffentlichter Trailer), Musik, Sprache und Geräusche von deiner CD |

## Loslegen

1. **Paket holen:** die [neueste Version](../../releases/latest) herunterladen und entpacken.
2. **Starten:** `bazookasue` unter Linux (ab glibc 2.27, zum Beispiel Ubuntu 18.04 oder Debian 10),
   `bazookasue.exe` unter Windows. Das Startmenü öffnet sich im Fenster.
3. **Spieldaten wählen:** CD-Abbild (`.img`, `.bin`, `.iso`) oder Ordner mit dem Inhalt der CD. Die
   CD-Musik kommt bei einem Rohabbild (`.img`, `.bin`) von allein mit.
4. **Spielen:** Beim ersten Mal werden die Daten kopiert (rund 470 MB) und die `DEMO.EXE` deiner CD in
   wenigen Sekunden übersetzt, ohne Internet. Danach geht es sofort los.

## Stand

**In Arbeit.** Was geprüft ist und was nicht:

| Bereich | Stand |
|---|---|
| Intro und Anfang von Tag 1 | durchgespielt, ohne Fehler |
| 109 Räume und Szenen | starten, speichern und laden im automatischen Test ohne Absturz |
| Durchspielen bis zum Abspann | **noch offen** |
| Grafik und Zwischensequenzen | gegen das Original beziehungsweise eine unabhängige Dekodierung verglichen |
| Musik und Geräusche | gegen DOSBox-X mit Sound Blaster 16 verglichen |
| Linux-Paket | geprüft auf Ubuntu 18.04 und Debian 10 |
| Windows-Paket | läuft unter Wine, **auf echtem Windows noch nicht getestet** |

Fehler gern als [Issue](../../issues) melden, am besten mit Bild und der Stelle im Spiel.

## Steuerung

| Eingabe | Wirkung |
|---|---|
| Linksklick | gehen, benutzen, Gespräch weiter |
| Rechtsklick auf Person oder Gegenstand | Aktionen (ansehen, nehmen, reden, …) |
| Rechtsklick auf Sue | Inventar |
| F5 / F9 | schnell speichern / schnell laden (Platz 99) |
| F11 | Einstellungen (Bild, Musiklautstärke, Hilfen), Spiel beenden (auf Wunsch mit Speichern) |
| F12 | klickbare Stellen: gedrückt halten zeigt sie kurz, antippen schaltet sie an oder aus |
| Alt+Enter | Vollbild an oder aus |

Das Menü geht mit Maus oder Tasten: Pfeiltasten, Enter, Esc, Q und E für die Seiten.

### Spielstände

| System | Ort |
|---|---|
| Linux | `~/.local/share/BazookaSueRemastered/BazookaSue/` |
| Windows | `%APPDATA%\BazookaSueRemastered\BazookaSue\` |

Im Startmenü öffnet „Spieldaten“ → „Spielstände öffnen“ den Ordner. Deine Originaldaten ändert der Port nie.

<details>
<summary><b>Kommandozeile</b></summary>

```sh
bazookasue [<Spielverzeichnis>] [--cd <Abbild oder Ordner mit trackNN.wav>] [--intro] [--vollbild]
           [--save <Verzeichnis>] [--einrichten <Abbild>]
```

Mit Spielverzeichnis startet das Spiel direkt ohne Menü. `--einrichten` liest ein CD-Abbild aus, ohne
das Menü zu öffnen.

</details>

## Selbst bauen

### Voraussetzungen

- x86-64-System, CMake ≥ 3.25, C++20-Compiler (GCC oder Clang)
- [SDL3](https://libsdl.org/)
- NASM, Python 3, gcc (für das SR-Werkzeug)
- die `DEMO.EXE` aus dem Hauptverzeichnis deiner CD (519 547 Byte)

Unter Fedora/Nobara zum Beispiel:

```sh
sudo dnf install cmake gcc-c++ nasm python3 SDL3-devel
```

### Linux

```sh
git clone --recursive https://github.com/Taktloss/BazookaSueRemastered.git
cd BazookaSueRemastered
cmake -B build -DBS_DEMO_EXE=/pfad/zur/DEMO.EXE -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
build/bazookasue
```

Wer ohne `--recursive` geklont hat: `git submodule update --init`.

### Windows (Cross-Build unter Linux)

```sh
sudo dnf install mingw64-gcc-c++ mingw64-SDL3
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DBS_DEMO_EXE=/pfad/zur/DEMO.EXE
cmake --build build-win -j
cp /usr/x86_64-w64-mingw32/sys-root/mingw/bin/SDL3.dll build-win/
```

Dann `bazookasue.exe` zusammen mit `SDL3.dll` weitergeben.

## Wie es funktioniert

```
DEMO.EXE (vom Nutzer) ──SR──► x86-64-Assembler ──NASM──► Rekompilat (DEMO.o)
                                                                      │ beim Start geladen
eigener C++-Code: DOS, DPMI, VESA, Sound, MIDI, CD-Audio, Eingabe ──► bazookasue
```

- Der rekompilierte Code entsteht aus deiner EXE und steckt nicht im Programm: Der Port lädt ihn
  beim Start an eine feste Adresse (`src/platform/game_code.h`). Im Entwicklungs-Build entsteht er
  beim Bauen, im fertigen Paket beim ersten Start. Er wird nie eingecheckt oder ausgeliefert.
- Die Laufzeitschicht bildet nach, was das Spiel von DOS/4GW, BIOS und Hardware erwartet:
  `int 21h`, DPMI, VESA, PIT-Timer, MSCDEX und Maus. Die Soundbibliothek des Originals ist durch
  einen eigenen Mixer ersetzt.
- Ausführliche Doku in [`docs/`](docs/), zum Beispiel [Laufzeit](docs/runtime.md),
  [Rekompilierung](docs/recomp.md), [Grafik](docs/gfx.md), [Sound](docs/sound.md) und
  [CD-Audio](docs/cdaudio.md). Entscheidungen stehen in [docs/decisions.md](docs/decisions.md).

## Danksagungen

- **Starbyte Software** und **Ralf Wienand** (Black Box Engine) für das Original
- [SR](https://github.com/M-HT/SR) von Roman Pauer (M-HT): statische Rekompilierung
- [SDL3](https://libsdl.org/): Fenster, Eingabe, Audio
- [ymfm](https://github.com/aaronsgiles/ymfm) von Aaron Giles: OPL3-Emulation (BSD-3)
- [Dear ImGui](https://github.com/ocornut/imgui) von Omar Cornut: Startmenü und Overlay (MIT)
- [Noto Sans](https://github.com/notofonts/latin-greek-cyrillic): Schrift im Menü (OFL 1.1)
- [xBRZ](https://sourceforge.net/projects/xbrz/) von Zenju: Bildfilter (GPL-3.0)

## Lizenz

Der Code dieses Projekts steht unter der **GNU General Public License v3.0** ([LICENSE](LICENSE)).
Die eingebundenen Fremdprojekte behalten ihre eigenen Lizenzen: SR (MIT), Dear ImGui (MIT),
ymfm (BSD-3), xBRZ (GPL-3.0), SDL3 (zlib), Noto Sans (OFL 1.1).

Die Lizenz gilt nicht für das Spiel selbst. Der beim Bauen aus deiner `DEMO.EXE` erzeugte Code und
die Spieldaten bleiben Eigentum der Rechteinhaber und dürfen nicht weitergegeben werden.

## Rechtliches

Bazooka Sue ist © 1996 Starbyte Software. Dieses Projekt ist eine inoffizielle Fan-Portierung und
steht in keiner Verbindung zu den Rechteinhabern. Es enthält weder Spieldaten noch Code aus dem
Original. Zum Spielen ist eine eigene, legal erworbene Kopie nötig.
