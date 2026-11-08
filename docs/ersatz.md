# Ersatz von Original-Funktionen (Phase 4)

Ziel: Funktionen des rekompilierten Originals Stück für Stück durch lesbaren C++-Code ersetzen.
Jede ersetzte Funktion wird im laufenden Spiel gegen das Original geprüft.

## Mechanismus

- `recomp/x64/instruction_replacements.sci` setzt an den Anfang der Original-Funktion:
  `call bs_hook_<adr>`, `cmp byte [bs_hook_skip], 0`, bei ≠ 0 `RET`, sonst weiter mit dem
  Original (der ersetzte erste Befehl wird wiederholt).
- `src/runtime/bridge.asm`: `bs_hook_<adr>` legt die Gastregister als `Regs` ab und ruft
  `bs_hook_dispatch(id, Regs*)` (`src/ersatz/dispatch.cpp`). Stacklage wie bei `SR_CheckTimer`.
- `bs_call_guest_regs` ruft eine übersetzte Funktion mit allen Registern auf (für den Vergleich).
- Das Original bleibt über einen Alias erreichbar (`global_aliases.sci`: `bs_orig_<adr>`).

## Betriebsarten (`BS_ERSATZ`)

| Wert | Wirkung |
|---|---|
| `an` (Standard) | nur der Ersatz läuft |
| `aus` | nur das Original läuft |
| `selbsttest` | wie `pruefen`, zusätzlich beim ersten Haken 4000 Zufallsfälle für das Sprite-Kopieren (alle Formate, gespiegelt/ungespiegelt; `src/ersatz/selftest.cpp`) |
| `pruefen` | beide laufen. Verglichen werden Register und die angegebene Speicherwirkung; Abweichungen kommen ins Log (die ersten 20 je Funktion), beim Beenden steht eine Zählung. Das Spiel läuft mit dem Ergebnis des Originals weiter. |

Im Prüfmodus läuft das Original ohne innere Ersatzhaken (z. B. 0x1DF30 innerhalb von 0x13170).

## Ersetzte Funktionen

| Original | Ersatz | Inhalt | Prüfung |
|---|---|---|---|
| 0x13170 | `hit_test` | Treffertest Maus → Objekt (pixelgenau, Formate 0x100–0x400, roh) bzw. Bereich der Mausmaske | Speicher: 0xA6F64, 0xA6F68, 0xA6870, 0xABA2A, 0xABA2C. Register nicht: die drei Aufrufer lesen danach nur 0xABA2A/0xABA2C **[B]** |
| 0x1DF30 | `mask_row_value` | Wert an x in einer RLE-Zeile der Mausmaske (Format 1) | alle Register |
| 0x27710 | `blit_opaque` | Sprite deckend in den Bildpuffer [0x868BC] (Formate 0–4, Spiegelung, Beschnitt links), meldet das Rechteck an 0x26660 | Zeilen des Zielpuffers; Register nicht (Aufrufer 0x27310/0x27540 laden neu) **[B]** |
| 0x27AA0 | `blit_transparent` | wie oben, Farbe 0 durchsichtig, außer in Zeilen ohne Löcher-Bit | wie oben |
| 0x284A0 | `copy_rect` | Rechteck aus dem Zielpuffer in ein Bild kopieren | Zielbild bis zur letzten Zeile |
| 0x27310 | `compose` | Weltausschnitt zusammensetzen: Hintergrund (0x284A0), dann Zeichenliste [0x86874] (über +0 verkettet, Endmarke 0x8682C) von hinten nach vorn; Spiegelbits des Objekts (+8) werden kurz ins Sprite übernommen; sichtbar wenn (+0x0C & 0xF) = 1; Quellversatz +0x16/+0x1A | Bildpuffer (Stack-Argument) |
| 0x26660 | `update_rect` | geänderten Bereich auf den Ausschnitt [0xABCA4…] beschneiden, auf 4 Pixel ausrichten, in Streifen über den Zwischenspeicher [0x868C0, 0x868C4) zusammensetzen und mit 0x269F0 (VESA, bleibt Original) ausgeben; Stack-Bit 0 = nur sammeln | Zeiger 0xABCC4 und Zwischenspeicher |
| 0x28EE0 | `crc32` | CRC-32 (Tabelle 0x86958, Startwert 0, ohne Endinvertierung), Prüfsumme der Skripte und Spielstände | alle Register |

`object_pixel` (Teil des Treffertests) nutzt auch die Hotspot-Anzeige (docs/hotspots.md).

## Ergebnis (2026-11-08) [B]

Testlauf: Mausraster über drei Räume, Rechtsklickmenü, Raumwechsel.

- Linux: Treffertest 19 807 Aufrufe, Maskenzeile 11 799, CRC 4, keine Abweichung.
- Windows (Wine): 21 864 / 11 721 / 4, keine Abweichung.
- Sprite-Kopieren: Intro komplett geprüft, 59 736 durchsichtige und 4 deckende Aufrufe, keine
  Abweichung. Im Spiel kommen nur die Formate 0x100, 0x300, 0x400 ungespiegelt vor; der Selbsttest
  deckt den Rest ab: 4000 Fälle, keine Abweichung (Linux und Wine). Gegenprobe mit falscher
  Spiegelung: 1693 Abweichungen.
- Bildausgabe (0x26660 mit Zusammensetzen): Intro komplett 5096 Aufrufe, Testlauf 4551, unter Wine
  3951, keine Abweichung. Gegenprobe (deckend/durchsichtig vertauscht): 3552 Abweichungen.
- Gegenprobe: Mit absichtlich eingebauten Fehlern meldet der Prüfmodus 901 bzw. 11 798
  Abweichungen; das Orakel greift also.

Innerhalb von `update_rect` ruft der Ersatz `compose`, `copy_rect` und die Kopierroutinen direkt
in C++ auf; deren Zähler bleiben dann bei 0, geprüft wird über die Ausgabe von 0x26660.

## Timer-Abfragen

Das Rekompilat fragt bei Rücksprüngen, unbedingten Sprüngen und Aufrufen den Timer ab
(`SR_CheckTimer`, `recomp/x64/macros.inc`). Läuft ein Tick mitten in einer Funktion, rücken
Animationen weiter, und das ändert z. B. das Ergebnis des Treffertests. Ersatzfunktionen rufen
deshalb `poll_timer()` an den entsprechenden Stellen auf; beim Treffertest exakt an denselben
Stellen wie das Original. Ergebnis **[B]**: Bildschirmfotos mit Ersatz und ohne sind byte-gleich,
wo das Original selbst reproduzierbar ist (beim Laufen ist es das wegen der Echtzeit nicht: zwei
Läufe ohne Ersatz unterscheiden sich dort auch). Ohne die Abfragen im Treffertest wich eine
Animationsphase ab.

`BS_ERSATZ_OHNE=26660,13170` schaltet einzelne Ersatzfunktionen ab (Fehlersuche).

## Funktionen mit Stack-Argumenten

Watcom übergibt ab dem 5. Parameter auf dem Stack, der Aufgerufene räumt ab (`RET n`). Der Haken
endet dann mit `RET n` (siehe `instruction_replacements.sci`), der Ersatz liest die Argumente mit
`stack_arg(i)`. Im Prüfmodus legt `call_guest` sie für das Original neu ab. Aufrufe mit Nebenwirkung,
die das Original schon gemacht hat (0x26660), lässt der Ersatz im Prüfmodus aus (`checking()`).
Der verglichene Pufferbereich wird auf den Heap-Block begrenzt (`mem::containing_block`).

## Neue Funktion ersetzen

1. Funktion lesen (`build/recomp/seg01.inc`), Aufrufer prüfen: Welche Register und Speicherstellen
   lesen sie danach?
2. Ersatz in `src/ersatz/functions.cpp`, Eintrag in `table()` (`dispatch.cpp`) mit Speicherwirkung.
3. Haken: Zeile in `instruction_replacements.sci`, `extern` in `extern.inc`, `HOOK`-Zeile und
   `global` in `bridge.asm`, Alias in `global_aliases.sci`.
4. Mit `BS_ERSATZ=pruefen` spielen, Gegenprobe mit einem absichtlichen Fehler.
