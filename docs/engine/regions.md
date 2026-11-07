# Codebereiche in `DEMO.EXE` (Phase 1.1)

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Adressen sind obj1-Adressen im ELF-Abbild (obj1 beginnt bei 0x10000).
Prüfwerkzeug: `tools/exe/region_check.py`. Es braucht `xrefs.tsv` aus `tools/exe/ghidra/ExportXrefs.java`.

## 1. Ergebnis

| Bereich | von | bis (exkl.) | Inhalt |
|---|---|---|---|
| Engine | 0x10000 | 0x293C0 | Black Box Engine: Skript-VM, Grafik, Räume, Inventar, Glue-Code für Sound und CD **[B]** |
| Setup | 0x293C0 | 0x2E397 | Einrichtungsdialog des Sound Drive („Select music card type“, `blaster=`, `mpuio=`, `IRQ2`, `DMADAC`) **[B]** |
| Bibliotheken | 0x2E397 | 0x54ED2 | Junglevision Sound Drive / UltraMID, eigene Speicherverwaltung **[B]** |
| Watcom-Runtime | 0x54ED2 | 0x60947 | C-Runtime, Startup, DOS/4GW-Anbindung **[B]** |

Damit verschieben sich zwei Grenzen gegenüber `static_recompilation.md` §1.3 (Engine-Ende vorher 0x2E397,
Runtime-Beginn vorher 0x54970).

## 2. Belege

### 2.1 Aufrufgraph **[B]**

Kanten zwischen den Bereichen (Ghidra, 1173 Funktionen):

| von \ nach | Engine | Setup | Bibl | Runtime |
|---|---:|---:|---:|---:|
| Engine | 514 | 1 | 23 | 234 |
| Setup | 0 | 29 | 13 | 37 |
| Bibl | 0 | 0 | 932 | 77 |
| Runtime | 1 | 0 | 0 | 413 |

- Aufrufe gehen nur „abwärts“. Die einzige Rückwärtskante ist der Startup-Code 0x57440 → 0x10010
  (Aufruf von `main`).
- Das Setup wird von genau einer Stelle der Engine gerufen (0x11140 → 0x295B0, die Funktion liest
  `jvsound.cfg`). Setup ruft keine Engine-Funktion. Die Helfer 0x293C0–0x29450 werden nur vom Setup gerufen.
- 0x54970–0x54ED1 (4 Hilfsfunktionen und 3 Weichen) wird nur von Bibliothek und Setup gerufen. Die
  Weichen prüfen das Flag `[0x90EE8]` und springen dann entweder in die Hilfsfunktionen oder in die
  Runtime-Allokation (0x553B4 u. a.). Das gehört also zur Bibliothek, nicht zur Runtime.
  Dass es sich um Speicherverwaltung handelt, ist **[V]**.

### 2.2 Strings **[B]**

Funktionen nach den Kategorien der Strings, auf die sie verweisen:

| Bereich | Engine-Texte | Sound-Texte | Runtime-Texte |
|---|---:|---:|---:|
| Engine | 50 | 5 | 2 |
| Setup | 0 | 8 | 0 |
| Bibl | 0 | 10 | 0 |
| Runtime | 0 | 0 | 6 |

Die Abweichungen in der Engine sind erklärbar:
- 5 × Sound: Die Engine lädt `jvsound.cfg` und die Patches und initialisiert die SFX
  (0x110A0, 0x11140, 0x11330, 0x12270, 0x123A0). Das ist Glue-Code auf Engine-Seite. Die Meldungen sind
  teils deutsch („ACHTUNG : wavs/midis …“), stammen also aus dem Engine-Quelltext.
- 2 × Runtime: Ein Treffer der Suchregel „Stack Overflow“, gemeint sind aber Skriptfehler der Engine
  („… durch GOSUB in Script“).

## 3. Folgen für SR und den Port

- Engine: wird rekompiliert und später schrittweise durch eigenen Code ersetzt.
- Setup: wird im Port nicht gebraucht (Sounddialog). Ersatz durch einen Stub, sobald klar ist, was
  0x295B0 an die Engine zurückgibt **[V]**.
- Bibliotheken: Kandidat zum Ersatz der Sound-API als Ganzes über `external_procedures.sci`. Die
  API-Grenze sind die 23 Kanten Engine → Bibl plus 1 Kante Engine → Setup. Die werden in Phase 1.4
  dokumentiert.
- Runtime: wird über `external_procedures.sci` durch Funktionen der Laufzeitschicht ersetzt (wie bei Albion).
