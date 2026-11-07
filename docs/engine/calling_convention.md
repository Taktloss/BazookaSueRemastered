# Aufrufkonvention in `DEMO.EXE` (Phase 1.1)

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Grundlage: alle 1173 Funktionen im 32-Bit-Codeblock (Ghidra-Import über `tools/exe/le2elf.py`). Die
Auswertung lief per `objdump` über die Funktionsrümpfe: Register, die vor dem ersten Schreiben gelesen
werden, Pushes im Prolog und `ret`/`ret n`. Bereiche nach `static_recompilation.md` §1.3.

## 1. Befund

### 1.1 Parameterregister: EAX, EDX, EBX, ECX **[B]**

Funktionen, die ein Register vor dem ersten Schreiben lesen:

| Bereich | Funktionen | EAX | EDX | EBX | ECX |
|---|---:|---:|---:|---:|---:|
| Engine | 278 | 121 | 56 | 36 | 30 |
| Bibliotheken (Sound u. a.) | 528 | 268 | 169 | 87 | 62 |
| Watcom-Runtime | 364 | 175 | 90 | 44 | 19 |

In allen drei Bereichen fällt die Häufigkeit streng in der Reihenfolge EAX > EDX > EBX > ECX. Das ist die
Reihenfolge der Watcom-Registerparameter.

### 1.2 Gesicherte Register: alle außer EAX und den eigenen Parameterregistern **[B]**

Pushes im Prolog (Engine): EBX 166, ECX 140, EDX 185, ESI 138, EDI 116, EBP 88, **EAX 1**.
Gegenprobe im Engine-Bereich, ob ein Register Parameter ist und ob es gesichert wird:

| Register | Parameter, gesichert | Parameter, nicht gesichert | kein Parameter, gesichert | kein Parameter, nicht gesichert |
|---|---:|---:|---:|---:|
| EDX | 0 | 56 | 185 | 37 |
| EBX | 1 | 35 | 165 | 77 |
| ECX | 1 | 29 | 139 | 109 |

Ein Register, das als Parameter dient, darf der Aufgerufene also zerstören. Alle anderen Register sichert
er, sobald er sie benutzt. Die Fälle „kein Parameter, nicht gesichert“ sind überwiegend Funktionen, die
das Register gar nicht verwenden **[V]**, das ist nicht einzeln geprüft. Ein Beispiel aus der Praxis:
Bei obj1+0x1142A setzt ein Aufrufer ECX vor einem `memset(EAX, EDX, EBX)` und nutzt den Wert danach weiter.

### 1.3 Stackparameter und Stackbereinigung **[B]**

- Weitere Parameter liegen auf dem Stack. Der **Aufgerufene** räumt ab (`ret n`).
- Variadische Funktionen übergeben dagegen alles auf dem Stack und schließen mit normalem `ret` ab, der
  Aufrufer räumt ab (`__cdecl`). Gefunden wurden 5 solche Funktionen.
- Teile der Soundbibliothek übergeben **16-Bit-Werte in 32-Bit-Stackslots**. Der Aufrufer setzt nur die
  unteren 16 Bit eines Registers und pusht das ganze Register (z. B. bei Aufrufen von obj1+0x37A18).

### 1.4 Rückgabe **[B]** für EAX, **[V]** für EDX:EAX und ST0

EAX ist das einzige Register, das praktisch nie gesichert wird. 64-Bit-Werte in EDX:EAX und Gleitkomma
in ST0 sind aus der Watcom-Dokumentation übernommen und hier noch nicht einzeln belegt.

## 2. Umsetzung in Ghidra

`tools/exe/ghidra/WatcallSetup.java` (läuft in `import_demo.sh` mit):

1. installiert den Prototyp `__watcall` als Spezifikationserweiterung: Eingabe EAX, EDX, EBX, ECX und
   Stack; Ausgabe ST0, EAX, EDX:EAX (nur genau 8 Byte, siehe unten); unaffected ESP, EBP, ESI, EDI, EBX,
   ECX, EDX; `extrapop="unknown"`, damit Ghidra die Stackbereinigung je Funktion ermittelt.
   Die Parameterregister gelten bewusst als „unaffected“. Aufrufer verlassen sich nie auf sie, aber
   Aufrufer, die *andere* Register über den Aufruf hinweg behalten, werden so richtig dekompiliert.
2. setzt `__watcall` für alle Funktionen in `.text` und lässt die Parameter neu bestimmen
   (`DecompilerParameterIdCmd`).
3. gleicht danach mit den `ret`-Befehlen ab: nur `ret` plus Stackparameter → `__cdecl`; einheitliches
   `ret n` mit zu wenigen Stackslots → fehlende Slots als `undefined4` ergänzen.

Ergebnis (`DecompStats.java`):

| | vorher (Ghidra-Standard `__cdecl`) | mit `__watcall` | mit `__watcall` + ret-Abgleich |
|---|---:|---:|---:|
| dekompilierbar | 1173 / 1173 | 1169 / 1173 ¹ | **1173 / 1173** |
| Funktionen mit `unaff_` | 222 | 59 | 78 ² |
| `unaff_`-Vorkommen | 1397 | 495 | 557 |
| Funktionen mit Parametern | 0 | 874 | 915 |
| Funktionen mit Stackparametern | 0 | 84 | 134 |
| Engine-Funktionen mit `unaff_` | 38 | 9 | 9 |

¹ Vier Funktionen scheiterten mit „Cannot specify logical size for multiple piece join“, weil der
EDX:EAX-Eintrag mit 5–8 Byte zugelassen war. Behoben durch Beschränkung auf genau 8 Byte.
² Die 19 zusätzlichen Funktionen liegen alle in der Soundbibliothek (0x47CA4–0x4B640). Sie sind die Folge
von §1.3, letzter Punkt: Die nun richtig erkannten 16-Bit-Stackparameter zeigen die zufälligen oberen
Registerhälften als `unaff_`. Das ist kein Fehler der Konvention.

Abgleich Stackparameter gegen `ret n` vor Schritt 3: 1004 von 1059 Funktionen mit genau einer
`ret`-Variante stimmten bereits (95 %). Bei 114 Funktionen ohne `ret` (Endlosschleifen, Tail-Jumps,
`noret`) war kein Abgleich möglich.

## 3. Offene Punkte

- Die verbleibenden 9 Engine-Funktionen mit `unaff_` einzeln prüfen, Kandidaten für eigene Konventionen
  (Assembler-Routinen).
- Die Soundbibliothek nutzt teils abweichende Konventionen (16-Bit-Parameter). Klären, sobald ihre
  API-Grenze untersucht wird (Phase 1.4).
- Für SR ist die Ghidra-Konvention nicht nötig, weil SR auf Befehlsebene übersetzt. Sie dient der Analyse
  der Ersatzfunktionen: Welche Parameter bekommt eine Runtime- oder Soundfunktion, die per
  `external_procedures.sci` ersetzt wird?
