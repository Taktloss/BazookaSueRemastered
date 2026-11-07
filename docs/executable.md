# Phase 0.2 – Analyse der Executables

Gegenstand: `DEMO.EXE` (die Spiel-EXE, s. `inventory.md` §3.1) und zum Vergleich `INTRO/DEMO.EXE`.
Werkzeuge: `tools/exe/le_info.py` (Header, Objekte, Fixup-Statistik), GNU `objdump`
(Disassembly des 32-Bit-Objekts) und `strings`. Disassembly und Speicherabbilder liegen nur
lokal außerhalb des Repos.

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
„Datei 0x…“ meint einen Offset in `DEMO.EXE`, „obj3+0x…“ einen Offset im geladenen Objekt 3.
Umrechnung: Datei = 0x1B400 + (Seite − 1) · 0x1000 + Offset in der Seite. Objekt 1 beginnt bei
Seite 1, Objekt 3 bei Seite 83, also obj3+X = Datei 0x6D400 + X.

## 1. Ergebnis in Kürze

| Frage | Antwort | Beleg |
|---|---|---|
| Format | **MZ-Stub + LE** (Linear Executable), nicht LX/PE | **[B]** `e_lfanew` = 0x3178, dort `4C 45` „LE“ |
| DOS-Extender | **DOS/4GW 1.97** (Rational Systems, auf Basis DOS/16M 4.45), beiliegende `DOS4GW.EXE` | **[B]** Stub-Strings `DOS4GPATH`, `dos4gw.exe`, `DOS4G=QUIET`; in `DOS4GW.EXE` die Strings „DOS/4GW Protected Mode Run-time“, `1.97`, `4.45` |
| Stub | Watcom-Standardstub (wstub), 12 664 Byte | **[B]** Datei 0x607: „WATCOM C/C++16 Run-Time system … 1988-1994“, gefolgt von den exec-Fehlermeldungen des Stubs |
| Compiler | **Watcom C/C++32**, Runtime-Copyright „1988-1995“ → Version **10.x**, vermutlich 10.5 **[V]** | **[B]** Einsprungpunkt EIP = obj1+0x45074 (Datei 0x60474) beginnt mit `EB 76` (jmp short) über den String „WATCOM C/C++32 Run-Time system. (c) Copyright by WATCOM International Corp. 1988-1995“. Das ist das bekannte Muster von Watcoms `cstart` |
| Aufrufkonvention | Watcom-Registerkonvention (`watcall`: Argumente in EAX, EDX, EBX, ECX) | **[B]** z. B. obj1+0x11411: `mov ebx,0x32; mov eax,esp; xor edx,edx; call 0x55040` = `memset(buf, 0, 0x32)` |
| Engine | **„Black Box Engine v %d.%d (c) 1996 Ralf Wienand“**, eine Eigenentwicklung, **nicht SCUMM** | **[B]** obj3+0x54 (Datei 0x6D454). Kein einziger SCUMM-Bezeichner; eigene Skriptbefehle (§5) |
| Debug-Info / Symbole | **keine**: kein Watcom-Debug-Anhang, keine nichtresidenten Namen, residenter Name nur `demo` | **[B]** LE-Felder `debug_info_len` = 0, `nonresident_names_off` = 0; Datenseiten enden exakt am Dateiende (0x7ED7B) |
| Overlay/Packer | keiner | **[B]** s. o., kein Rest hinter den Seiten; Code ist im Klartext disassemblierbar |
| Imports | 0 Import-Module (bei DOS/4GW üblich) | **[B]** |

## 2. LE-Header und Objekte (`DEMO.EXE`)

```
cpu=2 (80386)  os=1  module_flags=0x200  pages=100 à 0x1000 (letzte 0x97B)
EIP = obj1:0x45074   ESP = obj3:0x3D740   auto_data_object = 3
fixup section 98 004 B, loader section 98 485 B, data pages ab Datei 0x1B400
```

| Obj | Basis | Größe | Flags | Seiten | Deutung |
|---|---|---:|---|---|---|
| 1 | 0x00010000 | 0x50947 (330 055) | R X PRELOAD BIG(32) | 1–81 | 32-Bit-Code (dazu Watcom-Konstanten) |
| 2 | 0x00070000 | 0x8A (138) | R X PRELOAD (16 Bit) | 82 | kleiner 16-Bit-Stub mit `int 1Fh`/`iret` und Far-Calls über eine Tabelle. Vermutlich Real-Mode- oder Interrupt-Callbacks des Sound-Treibers **[V]** |
| 3 | 0x00080000 | 0x3D740 (251 712) | R W PRELOAD BIG(32) | 83–100 | Daten + BSS + Stack (ESP am Objektende) |

Fixups (nur interne, keine Imports) **[B]**: 11 993 Einträge in der Tabelle, davon 11 980 × 32-Bit-Offset
und 13 × 16-Bit-Selektor. Zwei 32-Bit-Fixups reichen über eine Seitengrenze und stehen deshalb in beiden
Seiten (obj1+0x3AFFF und obj1+0x3BFFD, einmal mit Source-Offset 0xFFF bzw. 0xFFD, einmal mit −1 bzw. −3).
Es bleiben also **11 978 verschiedene 32-Bit-Stellen**. Source-Listen (Flag 0x20) kommen nicht vor.
Gezählt nach Einträgen ist das Ziel in 9771 Fällen Objekt 3, in 2211 Fällen Objekt 1 und in 11 Fällen
Objekt 2. An allen 11 978 Stellen steht in der Datei bereits der Zieloffset relativ zum Zielobjekt.
Der Loader addiert also nur die Objektbasis (`tools/exe/le2elf_verify.py`). rizin 0.7.4 (nativer
LE-Loader) liefert dieselben 11 991 Stellen und Ziele. Es gibt
2872 verschiedene Ziele, davon 1016 im Code. Das sind Sprungtabellen, Funktionszeiger und
Callbacks, wichtig für die statische Analyse (§7).

**`INTRO/DEMO.EXE`** ist ein **älterer Build derselben Engine**: gleicher Engine-String, LE mit
gleichem Aufbau, Objekt 1 mit 0x4E427 Byte, aber Runtime-Copyright „1988-1994“, also ältere
Watcom-Version **[B]**. Es fehlen u. a. Breakpoint- und Savegame-Meldungen. Der Installer
benutzt diesen Build nicht (§3.1 in `inventory.md`). **Maßgeblich für den Port ist nur `DEMO.EXE`.**

## 3. Hardware-Schnittstellen

Fast alle BIOS/DOS-Aufrufe laufen über **DPMI** (`int 31h`, 116 Stellen in der linearen
Disassembly), meist mit Funktion 0300h („Simulate Real Mode Interrupt“) und einer
Registerstruktur auf dem Stack **[B]**. Daneben gibt es direkte `int 21h` (111), `int 16h`
(54, Tastatur) und `int 2Fh` **[B]**. Die Zahlen stammen aus einer linearen Disassembly, in der
Daten mit enthalten sind, und sind deshalb nur Größenordnungen.

### 3.1 Grafik: VESA/VBE

- Strings obj3+0x2D38…0x2E5C: `VBE2`, „No VESA Support“, „VESA Function 00/01 not successful“,
  „Geforderter VideoMode nicht vorhanden!“, „Can't allocate VirtVidMem“ **[B]**.
- Im Code werden die VBE-Funktionen **4F00, 4F01, 4F02, 4F03, 4F05, 4F06, 4F07** als
  Immediate in die DPMI-Registerstruktur geladen. Beispiel obj1+0x1142A: `mov ecx,0x4F02` →
  Struktur-EAX, dann `int 10h` per DPMI 0300h **[B]**.
  - 4F05 (Bankumschaltung): Das Spiel unterstützt Banked-Modi **[B]**. Ob es zusätzlich einen
    Linear Framebuffer nutzt, ist noch offen.
  - 4F06/4F07 (Zeilenlänge und Display-Start) passen zu den Schaltern `-s` „kein
    HardwareScrolling“ und `-d` „kein Pageflipping“ **[B]** (Hilfetext obj3+0x83).
- Die Modusnummer bei 4F02 kommt aus einer Variablen, nicht aus einer Konstanten. Der Wert ist
  noch nicht bestimmt. Aus den Daten folgt 640×480×8 (`inventory.md` §3.2) **[V]**. Bestätigung
  über Ghidra oder ein DOSBox-X-Log in Phase 2. Es gibt außerdem eine `video.cfg` (obj3+0xF4C).

### 3.2 Sound und Musik: Junglevision „Sound Drive“ + UltraMID

- Eingebaute Setup-Menüs für Sound Blaster 1.5/Pro/2.0/16/AWE32, PAS16, MPU-401, Gravis
  Ultrasound, Audiotrix, Ensoniq Soundscape, Roland RAP-10, Turtle Beach Monterey, ISP-16 und
  WSS, mit Konfigurationsdatei `jvsound.cfg` (obj3+0xAD4) **[B]**.
- Produktname „Sound Drive“ (obj3+0x5121) **[B]**. Hersteller **Junglevision** **[V]**, belegt
  über `jvsound.cfg`, die `PATCH/*.OP3` („Junglevision Patch File“) und `MIDI/*.TXT`
  („(c) Junglevision Software, 1994“).
- MIDI wird je nach Karte per OPL2/OPL3-FM (Fat-Man-Timbres, `*.OP3`), General MIDI über
  MPU-401 (MT-32/Sound Canvas wählbar), GUS-Patches (`GF1PATCH110`, `ultramid.ini`) oder AWE32
  (`\SFBANK\`) wiedergegeben **[B]**.
- Digitale Effekte und Sprache sind WAV-Dateien, Puffer liegen im XMS („Out of XMS during SFX
  Init.“) **[B]**.
- Für den Port heißt das: MIDI braucht einen eigenen Synthesizer oder Player (GM). Die
  OPL-Bänke sind nur für originalgetreuen FM-Klang nötig. Die Entscheidung fällt in Phase 3.6.

### 3.3 CD-Audio: ja, über MSCDEX

- Schalter `-cDRIVE: AUDIOCDRom (-cb->No CD-Access)` **[B]**.
- MSCDEX-Fehlertexte („No MSCDEX/CD-ROM installed !“, „Zu alter MSCDEX …“) und der
  Skriptfehler „Fehler bei start_cd_track Track %d CDDRIVE %c: in Script %s“ (obj3+0x21F0) **[B]**.
- **Damit ist die offene Frage aus Schritt 1 beantwortet:** Bazooka Sue spielt
  die CD-DA-Spur aus Skripten heraus ab **[B]**. Welche Tracknummer dabei verwendet wird, ist
  noch offen. Auf der CD gibt es vermutlich nur eine Audiospur (Track 2).

### 3.4 Sonstiges

- Maus über `int 33h` („Maustreiber nicht installiert!“) **[B]**.
- Windows-Erkennung über `int 2Fh` mit AX = 1600h (obj1+0x4D8B3) und AX = 1686h, dazu die
  Warnung „Unter Windows kann die aktuelle Version vom Sound System keine Wavs/Midis
  vernünftig abspielen“ **[B]**.

## 4. Kommandozeile, Konfiguration und Dateien

Hilfetext (obj3+0x83, Original-Schreibweise) **[B]**:

```
demo -s       kein HardwareScrolling         -x…  kleinster X-Scrollschritt
     -d       kein Pageflipping              -y…  kleinster Y-Scrollschritt
     -e       print exit messages            -m…  MaxMemorySize (def=8000000)
     -cDRIVE  AUDIOCDRom (-cb → No CD-Access)
     -l       demo.log / trace.log schreiben
     -fa/v    auf jeden Fall SFXtest/GFXTest  ← klärt den „-fa“ aus SUE.BAT
     -k       Keyboardabfrage: ESC Exit, F1 WalkArea, F2 Koordinaten, F3/⇧F3 Fade, F4 Snapshot
     -pn, -pr/-pg/-pb, -pp, -phr/-phg/-phb, -pf   Parameter der „blauen Nachtpalette“
     -n       No Sound
```

Daneben gibt es den undokumentierten Schalter **`-rwap`** (obj3+0x660) **[B]**. „rwap“ steht
auch im ersten `CODE`-Record (`rwap1996`). Wahrscheinlich ist es ein Entwickler- oder
Debugmodus mit den Initialen des Autors **[V]**.

- `sue.cfg` mit den Schlüsseln `FLC= INV= PATCH= MIDI= WAV= CDROM= SAVE= CODE= DAT=` (obj3+0xD0C ff.).
  Das passt genau zu `INSTALL.CFG` **[B]**.
- Laufzeitdateien: `swap.dat`, `demo.log`, `trace.log`, `video.cfg`, `jvsound.cfg`,
  Savegames `%ssave%02d.sav`, Screenshots `SCRN%03d.HSI` **[B]**.
- Fest verdrahtete Ressourcennamen: `items.pcx`, `inventor.pcx`, `options.pcx`,
  `opticons.pcx`, `f.fnt`, `band3.mid` (Dummy-MIDI), `sanda.wav`/`sandb.wav`, `A.WAV`/`B.WAV` **[B]**.

## 5. Erste Einblicke in die Engine (Ansatzpunkte für Phase 1/2)

Alle Belege sind Fehlermeldungen in obj3 **[B]**. Deutungen sind **[V]**.

- **Skript-VM:** „Unbekannter Befehl 0x%02x in Script "%s"“ (1-Byte-Opcodes), „PC ausserhalb von
  script“, „Breakpoint in Script … an 0x%08x“, „Checksummen-Fehler in Script“, „Scriptheader zu
  klein“. Mehrere **Prozesse** pro Skript („Zu viele Processe“), `FOR…NEXT`, `BREAK`, `GOSUB`
  mit Stack, „Kommandonummer schon belegt/zu hoch“.
- **Befehlsnamen** (aus Meldungen): `COPY_PAL`, `COPY_VIRTUAL`, `LOADRAW`, `FREE`, `MOV_SPRITE`,
  `REMAP_PIC`, `SET_ACTUAL_SPRITE`, `SET_EBENE`, `SET_EXAMINE`, `SET_FONT`, `SET_MAUS_AREA`,
  `SET_SIZE`, `SET_SPRITE`, `SET_SPRITE_EBENE`, `SET_SPRITE_HANDLE`, `SET_SPRITE_TEXT`,
  `SET_TEXT`, `UPDATE_SPRITE`, `PLAY_ANIM_FILE`, `PLAY_ANIM`, `SET_ANIM_HANDLE`, `STEP_ANIM`,
  `MAKE_MASK`, `start_cd_track`, `DEBUG`.
- **Raumebenen** als Bilder gleicher Größe: **PIC** (Hintergrund), **LEV** (Tiefen-/Ebenenmaske,
  `SET_EBENE`), **MAU** (Maus-/Hotspotflächen, `SET_MAUS_AREA`), **SIZ** (Skalierungsflächen,
  `SET_SIZE`, „hat keine Areas“). LEV/MAU/SIZ können „PCX-…-Files“ sein und müssen dann
  komprimiert sein. Dazu kommen Walkpoints und „SueAnims“.
- **Bildformate** des Loaders: `.PCX`, `.HSI`/`.RAW` (Image Alchemy, Magic `mhwanh`, „nur Version
  4“, „keine komprimierten“), `.PIC` und ein internes „IMG“-Format. Debug-Overlay:
  `X:%d Y:%d siz:%d lev:%d mau:%d spr:%d`.
- **Daten:** `LOADRAW` lädt über Handle und Dateioffset aus `DAT` („DateiOffset : 0x%08x“). Die
  Prüfung „Datenfilegröße nicht korrekt“ deutet auf eine Gesamtgrößenprüfung von `DAT` hin.
- **Savegames:** Versionsnummer, Bindung an das aktuelle Skript, CRC; Name `save%02d.sav`.
- **FLC-Player** ist eingebaut (FLC/FLI).

## 6. Easter Egg

obj3+0x4: „Ja... wir werden Windows 95 oder NT instalieren und nur noch in C programieren“ **[B]**.

## 7. Konsequenzen für Phase 0.3/0.4

- 32-Bit-Flat-Code, Watcom-Konventionen, keine Kompression und eine vollständige Fixup-Tabelle:
  **sehr gute Voraussetzungen für statische Analyse**. Ghidra lädt LE nur über ein Plugin oder
  einen eigenen Loader; radare2/rizin können LE nativ. Die Watcom-Bibliothek lässt sich per
  FLIRT/FID-Signaturen erkennen, wenn passende Signaturdateien verfügbar sind.
- Ohne Symbole müssen die Funktionsnamen über die zahlreichen Fehlermeldungen mit Befehlsnamen
  (§5) erschlossen werden. Das ist hier ungewöhnlich ergiebig.
- Hardwarezugriffe (VESA per DPMI, Sound Drive, MSCDEX, Maus) sind klar abgegrenzt und lassen sich
  bei einem Neubau oder einer Rekompilierung gut ersetzen.

## 8. Offene Punkte

1. Konkrete VESA-Modusnummer(n) und ob LFB genutzt wird.
2. Engine-Versionsnummer (Werte für „v %d.%d“).
3. Bedeutung von `-rwap`.
4. Rolle des 16-Bit-Objekts 2.
5. Genaue Watcom-Version (wichtig für Bibliothekssignaturen).
