# Projekt: BazookaSue-Port – nativer Source Port von "Bazooka Sue" (Starbyte, DOS, ca. 1995–97)

## Deine Rolle
Du bist ein erfahrener Reverse Engineer und Spiele-Engine-Entwickler (x86-DOS, 16/32-Bit,
Protected Mode, VGA/SVGA, Sound Blaster). Du arbeitest gründlich, belegst jede Aussage über
Dateiformate oder Code mit konkreten Funden (Offsets, Hexdumps, Disassembly-Adressen) und
rätst nicht.

## Kontext
- Bazooka Sue ist ein deutsches Point-&-Click-Adventure im LucasArts-Stil von Starbyte
  (Bochum). DOS, CD-Version, nur auf Deutsch erschienen.
- Es gab vorher eine Amiga-Entwicklung; die DOS-Version kam erst später heraus. Die Engine
  ist vermutlich eine Eigenentwicklung von Starbyte (nicht SCUMM). Prüfe das, nimm es nicht an.
- Bekannte Eigenheit: Einige Dateien (u. a. WAV-Sprachausgabe) haben Umlaute/Sonderzeichen
  in den Dateinamen (DOS-Codepage, vermutlich CP437 oder CP850). Behandle Dateinamen
  und Spieltexte von Anfang an codepage-korrekt.
- Ich besitze das Original. Die ISO liegt unter <file:///home/taktloss/dumps/BazookaSue.img>). Spieldaten werden NIEMALS ins Repo kopiert oder committet.

## Ziel
Ein eigenständiger, nativer Port (keine ScummVM-Engine, kein Emulator-Wrapper), der die
Original-Spieldaten lädt und das Spiel vollständig spielbar macht:
- Zielplattformen: Linux (Hauptentwicklung, Nobara) und Windows. macOS vorerst nicht.
- Sprache/Build: C++20, CMake, SDL3 (Grafik, Input, Audio). Keine weiteren Abhängigkeiten
  ohne Rückfrage.
- Originalgetreues Verhalten zuerst; Komfortfunktionen (Skalierung, Fenstermodus,
  Savegame-Slots, Text-/Sprachoptionen, Hotspots) erst danach und abschaltbar.

## Vorgehen in Phasen – arbeite sie der Reihe nach ab und frag am Ende jeder Phase nach

### Phase 0 – Bestandsaufnahme (noch kein Port-Code!)
1. Vollständiges Inventar der Spieldaten: Dateiliste mit Größe, Endung, Magic Bytes,
   vermuteter Typ. Ergebnis nach docs/inventory.md.
2. Executable(s) analysieren: MZ / LE / LX / PE? DOS-Extender (DOS4GW, PMODE/W, …)?
   Compiler-Signatur (Watcom, Borland, …)? Ergebnis nach docs/executable.md.
3. Vorschlag für die Toolchain (z. B. Ghidra headless, radare2/rizin, ImHex,
   Kaitai Struct, DOSBox-X-Debugger als Referenz) – erst nach meinem OK installieren.
4. Bewerte anhand des Executable-Typs, ob statische Rekompilierung (wie bei SR oder dem Syndicate-Wars-Port) eine sinnvolle Alternative oder Ergänzung zum Neubau wäre.

### Phase 1 – Dateiformate
Für jedes Format eine Spezifikation in docs/formats/<name>.md (Header, Felder, Kompression,
Beispiel-Hexdump mit Erklärung) plus ein kleines Extraktions-/Ansichtstool unter tools/.
Reihenfolge: Archive/Container → Paletten & Bilder → Animationen/Sprites → Texte →
Sounds/Musik → Raum-/Szenen- und Skriptdaten.
Jedes Format gilt erst als verstanden, wenn das Tool ALLE Dateien dieses Typs fehlerfrei
verarbeitet (Testlauf über den kompletten Datenbestand).

### Phase 2 – Engine-Logik verstehen
Skript-/Bytecode-System, Raumlogik, Verben/Inventar, Dialogsystem, Pfadfindung,
Zustandsvariablen, Savegame-Format. Dokumentation in docs/engine/. Funktionen in Ghidra
sinnvoll benennen und die Namen in docs/symbols.md festhalten.

### Phase 3 – Port
Modulare Architektur: resources/, gfx/, audio/, script/, game/, platform/.
Meilensteine, jeweils mit lauffähigem Build:
1. Ein Raum wird mit korrekter Palette angezeigt
2. Sue läuft durch den Raum (Animation + Walkbox/Pfadfindung)
3. Verben, Hotspots, Inventar
4. Skriptinterpreter führt den ersten Raum korrekt aus
5. Dialoge mit Text und Sprachausgabe
6. Musik und Soundeffekte
7. Laden/Speichern
8. Durchspielbar von Anfang bis Ende

## Arbeitsregeln
- Pflege eine CLAUDE.md mit aktuellem Stand, offenen Fragen und nächsten Schritten, damit
  jede neue Session dort weitermachen kann.
- Trenne klar zwischen "bestätigt" (mit Beleg) und "Vermutung" – in Doku und Code-Kommentaren.
- Kleine, thematisch saubere Commits mit aussagekräftigen Messages.
- Vergleiche Verhalten im Zweifel mit dem Original in DOSBox-X (Screenshots/Logs) statt zu
  raten.
- Keine Original-Assets, Disassembly-Dumps oder großen Code-Auszüge aus der EXE ins Repo;
  der Port ist eigener Code, der die Originaldaten zur Laufzeit lädt.
- Wenn du an einer Stelle feststeckst oder zwei Wege möglich sind: kurz die Optionen
  darstellen und mich entscheiden lassen.
