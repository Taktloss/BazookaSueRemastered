# Schnellspeichern und Schnellladen (Port, nicht im Original)

**F5** speichert, **F9** lädt – Platz 99 mit dem Namen „Schnellspeicher“. Die Datei (`SAVE99.SAV`) ist ein
normaler Spielstand und erscheint auch im Optionsmenü. Die Engine fragt nur F1–F4 ab, F5 und F9 sind
frei **[B]** (keine Vergleiche auf die BIOS-Codes 3F00h/4300h im Rekompilat).

## Ablauf

- Die Taste setzt einen Auftrag (`bs_vm_pending`). Ausgeführt wird er im Spiel-Thread **zwischen zwei
  Skriptbefehlen**: `recomp/x64/instruction_replacements.sci` setzt vor das Holen des Befehlsbytes in
  der Skript-VM (0x1300E und 0x13045) einen nativen Aufruf `bs_vm_hook` (src/runtime/bridge.asm, wie
  `SR_CheckTimer`). Ohne Auftrag kostet das einen Vergleich.
- Gleicher Zustand wie im Optionsmenü, das selbst ein Skriptbefehl ist (Handler 0x18D30).
- Engine-Funktionen, über `global_aliases.sci` als Symbole sichtbar, aufgerufen mit
  `bs_call_guest_eax` (EAX = 1. Argument) **[B]**:

| Funktion | Original | Aufruf |
|---|---|---|
| Spielstand schreiben | 0x1F0A0 | EAX = Dateiname; ≠ 0 = Erfolg |
| Spielstand lesen | 0x1EDA0 | EAX = Dateiname; ≠ 0 = Erfolg |
| nach dem Laden | 0x18DC0 | wie im Optionsmenü (0x18D8C) |
| Raum laden | 0x1DFC0 | EAX = [0xABB32]; 0 = Fehler → Skript-PC auf 0x86824 |

- Dateiname wie im Menü: `"%ssave%02d.sav"` mit dem Präfix bei 0xA5F24, abgelegt unterhalb des
  Gaststacks. Speichern trägt vorher den Namen in die Platztabelle (0xA6124, 100 × 18 Byte: belegt,
  Name) und nach 0xABC3A (Name des aktuellen Spielstands) ein.
- Laden ohne vorhandene Datei: nur Meldung im Protokoll.

## Geprüft (2026-11-08) [B]

- Hauptplatz: Sue laufen lassen, F5, woandershin laufen, F9 → Sue steht wieder an der gespeicherten
  Stelle (Ansicht neu auf sie zentriert). `SAVE99.SAV` 2247 Byte wie andere Spielstände, Name darin.
- Dasselbe unter Wine (Windows-Build).
- Offen: Laden über Raumgrenzen hinweg und mitten in Zwischensequenzen nicht gezielt getestet **[V]**.

## Schutz des Spielstands (2026-12-28)

- **Im Intro sind F5 und F9 aus.** Das Intro ist dieselbe Engine mit eigenen Skripten und demselben
  Speicherpfad; F5 überschrieb dort Platz 99 des Spiels **[B]**.
- Die Engine liest Kopf (0x12B Byte) und Variablen direkt an ihren Platz und prüft erst danach. Lehnt sie
  den Spielstand ab, stellt der Port den alten Stand wieder her. Geprüft mit einem Spielstand aus dem
  Intro: danach keine abweichende Variable **[B]**.

## Speichern und beenden (2026-12-28)

F11 → „Spiel beenden“ → „Speichern und beenden“ gibt denselben Auftrag wie F5. Erst wenn die Engine den Erfolg
meldet, schließt sich das Spiel. Das Spiel läuft unter dem Menü weiter, sonst käme die Skript-VM nicht dazu.
Kommt der Auftrag 3 s lang nicht dran oder schlägt er fehl, steht das im Menü und nichts wird beendet. Im Intro
ist nur „Ohne Speichern beenden“ möglich. Geprüft: Spielstand geschrieben, nach dem Neustart mit F9 geladen **[B]**.
