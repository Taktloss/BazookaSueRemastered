# Schnittstellen in `DEMO.EXE` (Phase 1.4)

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Bereiche nach `regions.md`, Aufrufkonvention nach `calling_convention.md`. Namen stehen in
`docs/symbols.md`. Grundlage sind Ghidra-Aufrufgraph und -Parameter (`xrefs.tsv`, `decomp.tsv`) sowie
die Disassembly einzelner Stellen. Es gibt keine Code-Auszüge, nur Adressen und Kennzahlen.

## 1. Überblick

```
             main_ (0x10010)
                  │
   ┌──────────────┴──────────────────────────────┐
   │ Engine 0x10000–0x293BF                      │
   │  ├ Skript-VM, 91 Befehle (Tabelle 0x920FC)  │──235 Aufrufe / 48 Fkt.──┐
   │  └ Sound-Glue 0x110A0–0x118F0 ──────────────┼──23 Aufrufe / 17 Fkt.─┐ │
   └──────────────┬──────────────────────────────┘                       │ │
                  │ 1 Aufruf (0x11140 → 0x295B0)                         ▼ │
   ┌──────────────▼───────────┐  13 / 9   ┌──────────────────────────┐   │
   │ Setup 0x293C0–0x2E396    │──────────▶│ Bibliotheken (Sound)      │   │
   │ (Sound-Drive-Dialog)     │           │ 0x2E397–0x54ED1           │   │
   └──────────────┬───────────┘           └────────────┬─────────────┘   │
                  │ 37                                 │ 77 / 27 Fkt.    │
                  ▼                                    ▼                 ▼
   ┌─────────────────────────────────────────────────────────────────────┐
   │ Watcom-Runtime 0x54ED2–0x60946                                     │
   └───────────────┬─────────────────────────────────────────────────────┘
                   ▼  x86_int / x86_in / x86_out / cli,sti   (Laufzeitschicht, Phase 2)
```

## 2. Engine → Soundbibliothek **[B]**

Alle 23 Aufrufe stammen aus dem **Sound-Glue-Modul der Engine** (0x110A0–0x118F0, 15 Funktionen).
Der Rest der Engine ruft die Soundbibliothek nie direkt auf. Dieses Modul ist deshalb der richtige
Ansatzpunkt, um Sound zu ersetzen: dessen 15 Funktionen per `external_procedures.sci` umleiten statt
der 17 Bibliotheksfunktionen dahinter.

Glue-Funktionen (Parameter laut Ghidra mit `__watcall`):

| Adresse | Param. | Engine-Aufrufer | ruft Bibl. | Merkmale |
|---|---:|---:|---:|---|
| 0x110A0 | 3 | 1 | 1 | liest `jvsound.cfg` |
| 0x11140 | 4 | 1 | – | liest `jvsound.cfg`, ruft den Setup-Dialog 0x295B0 auf |
| 0x112F0 | 4 | 1 | 4 | |
| 0x11330 | 4 | 3 | 3 | lädt Patches/WAV („Cannot read patches (%s)“, `.txt`, `wav`) |
| 0x11560 | 4 | 5 | 1 | |
| 0x11590 | 4 | 6 | 1 | |
| 0x115F0 | 4 | 1 | 1 | |
| 0x11610 | 4 | 5 | 3 | |
| 0x11650 | 2 | 3 | 1 | |
| 0x11690 | 4 | 4 | 1 | |
| 0x116D0 | 4 | 3 | 1 | lädt eine Datei („Kann %s nicht laden“) |
| 0x117F0 | 4 | 3 | 2 | |
| 0x11840 | 1 | 6 | 2 | |
| 0x118B0 | 2 | 1 | 1 | |
| 0x118F0 | 2 | 2 | 1 | |

Was die einzelnen Funktionen tun (WAV abspielen, MIDI starten, Lautstärke …), ist offen. Das lässt
sich im DOSBox-X-Debugger klären: Haltepunkt setzen, im Spiel einen Sound auslösen.

Bibliotheksfunktionen hinter dem Glue (Ziel, Parameter, Aufrufer aus der Engine):
0x2EBFB (4, auch intern 12×; enthält DPMI `0601` = Speicher entsperren), 0x343AE (0), 0x345EB (4),
0x352E7 (2), 0x353CC (4), 0x3543A (4), 0x38AF3 (8, davon 4 Stack), 0x3A18C (4), 0x3BB7A (1),
0x3BC9C (2), 0x3C913 (6, 2 Stack), 0x3D037 (4), 0x3D132 (4), 0x40129 (4), 0x4019C (4, 7 KB),
0x41D5B (5, 1 Stack), 0x41F16 (4).

## 3. Engine → Setup-Dialog **[B]**

Eine einzige Kante: 0x11140 → 0x295B0 (3 Parameter, 13 KB). Der Dialog liest die Tastatur über
`int 16h` und schreibt die Soundkonfiguration. Im Port ersetzt ihn ein Stub, sobald klar ist, was er
zurückgibt **[V]**.

## 4. Engine → Watcom-Runtime **[B]** (Zahlen) / **[V]** (Namen)

48 Funktionen, 235 Aufrufe. Am häufigsten: 0x5535F `sprintf` (64), 0x55040 `memset` (19),
0x55519 `open` (15), 0x5578B `close` (15), 0x55BA5 `read` (16), 0x55058 (13), 0x55497 `free` (10),
0x55CDD `write` (10), 0x55EB2 `lseek` (10). Die vollständige Liste mit Belegen steht in `symbols.md` §3.
Diese Funktionen ersetzt Phase 2/3 durch C-Funktionen der Laufzeitschicht. Bei Albion geschieht dasselbe
(`SR_memset`, `SR_fopen` …).

Bibliotheken → Runtime: 27 Funktionen, 77 Aufrufe. Setup → Runtime: 37 Aufrufe.

## 5. Skript-VM **[B]**

- Befehlstabelle: 256 Zeiger bei **0x920FC** (obj3). Gefüllt von 0x119A0 über
  `register_command(nr = EAX, handler = EDX)` (0x12200). Doppelte Belegung und Nummern ≥ 256 werden
  mit Meldung abgelehnt.
- Belegt sind die Befehle **0–90**. 91–255 zeigen auf 0x135A0 („Unbekannter Befehl 0x%02x in
  Script“).
- 23 Befehlsnamen sind über die Fehlermeldungen ihrer Handler belegt (`symbols.md` §2). Die übrigen
  68 Handler haben keine Meldung mit Namen.

## 6. Hardware- und Betriebssystem-Schnittstelle **[B]**

Der übersetzte Code erreicht die Außenwelt nur über 10 Symbole (`docs/recomp.md` §4.1). Software-Interrupts im übersetzten Code (`int n` mit dem zuletzt gesetzten AH/AX;
E = Engine, S = Setup, B = Bibliotheken, R = Runtime):

| Interrupt | Funktionen | Bereich |
|---|---|---|
| `int 16h` (BIOS Tastatur) | AH=01 (Taste da?), weitere mit Register-Wert | E, S |
| `int 21h` (DOS) | 01, 08, 0B (Tastatur), 30 (Version), 3C/3D/3E/3F/40/41/42 (Dateien), 44 (IOCTL), 48/49/4A (Speicher), 4C (Ende), 57 (Datei-Datum), ED, F3 | R |
| `int 21h` | 25/35 (Vektoren 08, 1C), 34 (InDOS-Flag), 3000 | B |
| `int 21h` (DOS/4GW) | 2504, 2505, 2535 | R |
| `int 2Fh` | 1686 (DPMI-Modus?), FA | R |
| `int 31h` (DPMI) | 0000/0001 (Deskriptoren), 0008, 0100/0101 (DOS-Speicher), 0200/0201 (Real-Mode-Vektoren), 0205 (PM-Vektor), **0300 (Real-Mode-Interrupt simulieren)**, 0400 (Version), 0600/0601 (Speicher sperren/entsperren) | B, R |
| `int 6` | 16 Stellen in den Gleitkomma-Divisionsroutinen der Runtime (Pentium-FDIV-Fehler-Behandlung **[V]**) | R |

Beim Start beobachtet (Phase 2, `docs/runtime.md` §6) **[B]**: über DPMI 0300h auch `int 21h/6300h`
(DBCS-Tabelle) und `int 2Fh` 160Ah (Windows-Version), 1500h/150Bh/150Ch/1510h (MSCDEX). Gerätebefehle
über 1510h: 0Dh (öffnen), 03h (IOCTL-Eingabe). Dazu `int 21h` 2Ah/2Ch (Datum/Uhrzeit) in der Runtime.

Kein `int 10h` und kein `int 33h` direkt: VESA (4F00–4F07) und Maus laufen über
**DPMI 0300** (Real-Mode-Interrupt simulieren). Das muss `x86_int` in Phase 2 für `int 31h/0300` mit
Ziel `10h`, `33h` und `2Fh` (MSCDEX) nachbilden.

Port-Ein-/Ausgabe: `in al/ax, dx|imm`, `out dx|imm, al/ax`. Ziele sind Soundkarte, PIC (`out 20h`/`A0h`
in den Handlern) und DMA. Welche Ports genau, wird in Phase 2 per Protokoll in `x86_in`/`x86_out`
erfasst.

## 7. Interrupt-Handler (SR: als Funktionen übersetzt) **[B]** Adressen, **[V]** Zweck

| Adresse | Bereich | Hinweise |
|---|---|---|
| 0x29020 | Engine | ruft 0x55340 und über eine Tabelle bei 0xABF18 auf, leitet an den alten Handler weiter (Timer **[V]**) |
| 0x2E853, 0x2E8F1 | Bibl | Timer/Zähler, eigener Stack 0xADCD4 |
| Handler mit `iretd` bei 0x3598B | Bibl | PIC-EOI, dahinter die DMA-Seitenregister-Tabelle; Anfang nicht bestimmt |
| 0x36C5B, 0x36CB8 | Bibl | Sound-IRQ **[V]** |
| 0x3DCD2, 0x3DD46 | Bibl | eigener Stack 0xAE4D4 |
| 0x46DC5 | Bibl | eigener Stack 0xAECD4 |
| 0x4F7E6 | Bibl | |
| 0x5A9FC, 0x5AA6C | Runtime | gesetzt per `int 21h` im FPU-Emulator-Pfad (0x59555/0x59565), im Port nicht aktiv **[V]** |
| 0x5DCF5, 0x5DD8A | Runtime | Strg+C bzw. kritischer Fehler (`int 21h/2502`) |

## 8. Offene Punkte

- Zweck der 15 Sound-Glue-Funktionen (DOSBox-X-Haltepunkte).
- Zweck der 68 Skriptbefehle ohne Namen. Ansatz: Die Bytecodes in `CODE` den Befehlsnummern zuordnen
  und mit dem Spielverhalten vergleichen.
- Rückgabe des Setup-Dialogs 0x295B0.
- `int 6` in der Runtime: Wird das je erreicht? Ein Haltepunkt in DOSBox-X klärt das.
