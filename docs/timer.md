# Timer und Interrupt-Handler

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Grundlage: statische Analyse von `DEMO.EXE` (Adressen im ELF-Abbild), ein DOSBox-X-Lauf und Läufe des
Ports vom 2026-11-08. Umsetzung: `src/platform/pit.cpp`, `src/runtime/timer.cpp`, `bridge.asm`.

## 1. Zwei Timer-Handler für int 08h

Welcher Handler läuft, entscheidet `engine_init` bei 0x12B5A–0x12B67 **[B]**:
- Meldet der Sound-Glue 0x110A0 Erfolg, installiert die Engine **keinen** eigenen Timer. Er ruft
  `jv_init` 0x4019C mit dem Pfad zu `jvsound.cfg` auf. Die Ticks liefert dann die Soundbibliothek.
- Andernfalls installiert `timer_install` 0x291B0 den Engine-Handler.

| | Engine-Handler 0x29020 | Bibliothekshandler 0x2E853 |
|---|---|---|
| Installation | 0x291B0, `_dos_setvect` 0x565B2 → int 21h/2508h | 0x2EA98, int 21h/2508h |
| PIT | 43h←30h (Kanal 0, Modus 0), bei jedem Tick neu programmiert (0x28F10) | 43h←B6h, dann Teiler nach 40h (siehe §2) |
| Frequenz | kleinster Rest der aktiven Zähler, Engine-Zähler mit Periode 0x2000 → 145,65 Hz **[V]** (nicht gemessen) | Teiler [0x2E81F]: zuerst 5950 = 200,5 Hz, später 2065 = 577,8 Hz **[B]** (Port) |
| Spielzeit [0x8774C] | über den Rückruf 0x12E90: `+0x1F12` je Ablauf | direkt: `+[0x2E81F]` je Tick |
| Weiterleitung an BIOS | alle 65536 Takte (`edi = 1`), im Rekompilat entfernt | bei Überlauf von [0x2E84B], im Rekompilat entfernt |
| eigener Stack | nein | für den Musik-Aufruf 0x33FF8: 0xADCD4 (`lss`), von SR übersetzt |

Seit der eigenen Sound-Glue (`docs/sound.md` §4) läuft im Port der **Engine-Handler** **[B]**: Der
Ersatz für `sound_init` gibt 0 zurück. Vorher lief mit „No music card“ der Bibliothekshandler, weil
`jv_init` Erfolg meldete. Im DOSBox-X-Lauf des Analyse-Agenten lief nach dessen Auswertung der
Engine-Handler **[V]**; ob dort `jvsound.cfg` gleich war, ist nicht gesichert. Beide Wege sind im
Original vorgesehen und erhöhen dieselbe Spielzeit [0x8774C].

Engine-Timer-API **[B]** (0x29270–0x29390): Eintrag holen 0x29270, freigeben 0x292C0, Rückruf 0x292E0,
Periode 0x292F0, BPM → Periode 0x29320, ein/aus 0x29350/0x29360, Flags 0x29370. Tabelle: 4 Einträge à
16 Byte ab 0xABF0C (aktiv, Periode, Rest, Rückruf bei +0Ch).

## 2. PIT **[B]**

- Die Soundbibliothek schreibt bei 0x2EB20 den Befehl **B6h (Kanal 2)** nach 43h und den Teiler dann nach
  **40h (Kanal 0)**. Auf echter Hardware wirkt der Teiler auf Kanal 0, weil dessen Zugriffsart
  (Low/High-Byte) vom BIOS stehen bleibt. `pit.cpp` führt die Zugriffsart deshalb je Kanal.
- 0x29170 misst mit cli die Bilddauer über 3DAh Bit 3 und PIT-Kanal 2 (Ports 61h, 42h). Das Ergebnis
  landet in [0xABF5C]/[0xABF64]; einen Leser gibt es nicht **[V]**.

## 3. Wer auf die Spielzeit wartet **[B]**

- Scheduler 0x130C0 (Schleife 0x130C3–0x130F6) und 0x16FD3–0x1700A: Aufgaben laufen, sobald
  `Zeit − Start ≥ Periode`. Hier steht das Spiel im Leerlauf (Stichproben im Port).
- `delay(n)` 0x1DF70: n × 0x3A42 Takte (≈ 12,5 ms).
- Pause/Menü 0x18D30 sichert und restauriert [0x8774C].

**Leistungsmessung** in `engine_init` (nur ohne `SAVE\video.cfg`): Zeit = 0, 51 Vollbilder über 0x21BD0,
dann `59 659 000 / [0x8774C]` (= 50 × 1 193 180 / Takte = Bilder pro Sekunde) mit `idiv` bei 0x12CAA.
Ab 12/20/40/70 fps wählt 0x19D20 die Detailstufen, 0x12E00 schreibt `video.cfg`. Auf schnellen
Rechnern vergeht während der 51 Bilder kein Tick, der Zähler bleibt 0 → **Division durch null im
Original** **[B]** (im Port so aufgetreten). Ersatzbefehl bei 0x12CA1: Zähler 0 wird 1 (= sehr
schnell, höchste Stufe). Ergebnis im Port: `video.cfg` = `00 00`, derselbe Wert wie im DOSBox-X-Lauf.

## 4. Umsetzung im Port

- `pit.cpp`: SDL-Timer-Thread im Takt von Kanal 0, zählt `bs_timer_pending` hoch (höchstens 8
  aufgestaut; die Spielzeit ist absolut, Nachholen schadet nicht).
- `SR_CheckTimer` (bridge.asm) wird vom Rekompilat an Rückwärtssprüngen und Aufrufen gerufen und
  ruft bei ausstehenden Ticks `bs_run_timer` auf. Die Handler laufen dadurch im Spiel-Thread
  zwischen zwei Befehlen.
- `bs_run_timer` (timer.cpp): nur bei `X86_InterruptFlag = 1` und nicht verschachtelt. Die Handler
  machen selbst `sti` und enthalten wieder `SR_CheckTimer`-Aufrufe. Je Tick wird pm_vector(08h) über
  `bs_call_guest` auf dem 32-Bit-Stack des Spiels aufgerufen. Die entfernte BIOS-Weiterleitung wird
  nachgebildet: alle 65536 PIT-Takte int 1Ch, falls gesetzt.
- Danach gibt `display::present_if_due` höchstens 60 Bilder pro Sekunde aus. Das Spiel wartet im
  Spielbetrieb nicht auf den Strahlrücklauf.

## 5. Weitere Vektoren (noch nicht im Port aufgerufen)

- **Soundbibliothek:** int 1Ch (0x37102/0x37539, 0x3DE32) und der IRQ der Karte [0x35795]
  (0x37139/0x37581). Mit „No music card“ ist das nicht aktiv **[V]**.
- **Runtime:** Strg+C/Strg+Break 23h/1Bh (0x5DE96, 0x5E04C), FPU-Emulator 2504h/2535h (nie aktiv),
  IRQ13/int 75h und NMI (0x60783–0x60943, kein bekannter Aufrufer).

## 6. Offene Punkte

- Ist der Engine-Timer mit 145,65 Hz richtig? Gegen DOSBox-X messen (eigenen Build mit Protokoll für
  Modus 0).
- Läuft das Spiel mit dem Bibliothekshandler gleich schnell wie mit dem Engine-Handler? Beide
  rechnen in PIT-Takten, das sollte passen **[V]**.
- Sobald Sound kommt (Glue-Funktionen ersetzen), prüfen, welcher Timer dann laufen soll.
