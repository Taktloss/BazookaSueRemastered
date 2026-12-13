<p align="center"><img src="docs/logo/logo.svg" alt="Bazooka Sue Remastered" width="720"></p>

# Bazooka Sue Remastered

Native Portierung des Adventures **Bazooka Sue** (Starbyte, 1996) für Linux und Windows, ohne
DOSBox.

Das Original ist ein DOS-Spiel (Watcom C, DOS/4GW). Dieser Port übersetzt die `DEMO.EXE` des
Originals beim Bauen statisch in x86-64-Code ([SR](https://github.com/M-HT/SR) von M-HT) und ersetzt
DOS, VESA-Grafik, Soundkarte, Maus und CD-Laufwerk durch eine eigene Laufzeitschicht auf Basis von
SDL3.

> **Keine Spieldaten enthalten.** Zum Bauen und Spielen brauchst du die Original-CD von
> Bazooka Sue, als CD-Abbild oder kopierten Ordner. Das Repository enthält nur eigenen Code,
> Steuerdateien für die Rekompilierung und Build-Scripts.

## Was geht

- Grafik in 640×480, Fenster frei skalierbar, Vollbild mit **Alt+Enter**
- Sprachausgabe und Soundeffekte, MIDI-Musik als OPL3-FM-Klang ([ymfm](https://github.com/aaronsgiles/ymfm))
- CD-Musik direkt aus dem CD-Abbild
- Intro wie beim Original (`SUE.BAT`)
- Laden und Speichern (100 Plätze)
- **Startmenü:** CD-Abbild oder Ordner auswählen, fertig
- **Hotspot-Anzeige (F12):** zeigt, wo man klicken kann (siehe unten)
- **Bildfilter:** Scharf-Weich, xBRZ (abgerundete Kanten), Röhreneffekt, ganzzahlige Skalierung
- **Einstellungen im Spiel (F11)** als Overlay
- **Schnellspeichern (F5) und Schnellladen (F9)**
- **Untertitel** zur Sprachausgabe (aus den Texten im Spiel)
- **Archiv** im Startmenü: gestrichene Filme (u. a. ein unveröffentlichter Trailer), frühere
  Musikfassungen, ungenutzte Sprachzeilen und Geräusche
- Linux nativ, Windows als MinGW-Cross-Build (unter Wine getestet)

**Stand (v0.1.0, Vorabversion):** Intro und der Anfang von Tag 1 sind durchgespielt und laufen
fehlerfrei. Die ersetzten Engine-Teile sind im Prüfmodus gegen das Original verglichen, die
Zwischensequenzen Bild für Bild gegen eine unabhängige Dekodierung, Musik und Effekte im Pegel gegen
DOSBox-X (Sound Blaster 16). Komplett durchgespielt ist das Spiel noch nicht, auf echtem Windows
ist der Port ungetestet. Fehler gern als Issue melden.

## Fertiges Paket

Unter [Releases](../../releases) gibt es Pakete für Linux und Windows. Sie enthalten keinen Code und
keine Daten des Originals. Programm starten, im Startmenü CD-Abbild oder Ordner der CD wählen,
„Spielen“: Beim ersten Mal richtet der Port die Spieldaten ein und übersetzt die `DEMO.EXE` deiner CD
in wenigen Sekunden zum Spielcode (mitgelieferte Werkzeuge SR und NASM, kein Internet nötig).
Das Linux-Paket läuft ab glibc 2.27 (Ubuntu 18.04, Debian 10 und neuer).
Mehr in der `LIESMICH.txt` im Paket.

## Bauen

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

## Spielen

Startest du `bazookasue` ohne Argumente, öffnet sich das **Startmenü**:

1. **CD-Abbild wählen…** (`.img`/`.bin`/`.iso`) oder **Ordner wählen…** (Inhalt der CD)
2. Ein Abbild wird beim ersten Mal einmalig ausgelesen (rund 470 MB). Die CD-Musik kommt bei einem
   Rohabbild (`.img`/`.bin`) direkt aus dem Abbild.
3. Optionen setzen (Intro, Vollbild) und **Spielen** klicken

Das Menü merkt sich deine Auswahl. Mehr dazu in [docs/launcher.md](docs/launcher.md).

### Steuerung

| Eingabe | Wirkung |
|---|---|
| Linksklick | gehen, benutzen, Dialog weiter |
| Rechtsklick auf Person/Gegenstand | Aktionssymbole (ansehen, nehmen, reden, …) |
| Rechtsklick auf Sue | Inventar |
| Alt+Enter | Vollbild an/aus |
| F5 / F9 | Schnellspeichern / Schnellladen (Platz 99) |
| F11 | Einstellungen (Bildfilter, Röhreneffekt, Vollbild, Hotspots) |
| F12 | Hotspot-Anzeige: alles → nur Objekte → nur Bereiche → aus |

Die Hotspot-Anzeige ist eine Ergänzung des Ports. Sie umrandet Figuren und Gegenstände pixelgenau
und färbt Türen und Ausgänge ein. Angezeigt wird nur, worauf das Spielskript tatsächlich reagiert
([docs/hotspots.md](docs/hotspots.md)).

### Kommandozeile

```sh
bazookasue [<Spielverzeichnis>] [--cd <Abbild oder Ordner mit trackNN.wav>] [--intro] [--vollbild]
           [--save <Verzeichnis>] [--einrichten <Abbild>]
```

Mit Spielverzeichnis startet das Spiel direkt ohne Menü. `--einrichten` liest ein CD-Abbild aus, ohne
das Menü zu öffnen.

### Spielstände

| System | Ort |
|---|---|
| Linux | `~/.local/share/BazookaSueRemastered/BazookaSue/` |
| Windows | `%APPDATA%\BazookaSueRemastered\BazookaSue\` |

Das Startmenü öffnet den Ordner auf Knopfdruck. Die Originaldaten werden nie verändert.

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
- [xBRZ](https://sourceforge.net/projects/xbrz/) von Zenju: Bildfilter (GPL-3.0)

## Lizenz

Der Code dieses Projekts steht unter der **GNU General Public License v3.0** ([LICENSE](LICENSE)).
Die eingebundenen Fremdprojekte behalten ihre eigenen Lizenzen: SR (MIT), Dear ImGui (MIT),
ymfm (BSD-3), xBRZ (GPL-3.0), SDL3 (zlib).

Die Lizenz gilt nicht für das Spiel selbst. Der beim Bauen aus deiner `DEMO.EXE` erzeugte Code und
die Spieldaten bleiben Eigentum der Rechteinhaber und dürfen nicht weitergegeben werden.

## Rechtliches

Bazooka Sue ist © 1996 Starbyte Software. Dieses Projekt ist eine inoffizielle Fan-Portierung und
steht in keiner Verbindung zu den Rechteinhabern. Es enthält weder Spieldaten noch Code aus dem
Original. Zum Spielen ist eine eigene, legal erworbene Kopie nötig.
