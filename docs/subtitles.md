# Untertitel zur Sprachausgabe (Port, nicht im Original)

Das Original zeigt bei Sprachausgabe keinen Text. Die Skripte enthalten aber zu jeder Sprachzeile
denselben Satz für den versteckten Modus „Sprache aus“ (docs/formats/code.md, Abschnitt Sprache) **[B]**.
Der Port liest diese Texte beim Start aus `CODE` und blendet sie ein, während die Aufnahme läuft.

## Zuordnung (src/game/subtitles.cpp)

Muster des Skript-Compilers, gesucht in jedem Skript-Record:

```
IF_VAR_EQ var[6], 1, @Sprache      ; 06 06 00 01 00 00 00 <j>
GOTO @Text                         ; 0E <j>
Sprache: … SAMPLE_LOAD n, "<wav>" … SPEECH_PLAY … GOTO @Ende
Text:    SET_TEXT "…" … GOSUB (zeigt eine Seite) … SET_TEXT … GOSUB … bis @Ende
```

- Ein Befehlsdecoder (Operandenlängen aus docs/formats/code.md) liest den Sprachzweig bis `@Text` und
  den Textzweig bis `@Ende`. Jedes `GOSUB` schließt eine Seite ab.
- Ergebnis 2026-11-08: 2959 Sprachzeilen, 1715 verschiedene Aufnahmen mit Text **[B]** (manche
  Aufnahmen stehen an mehreren Stellen).
- Texte sind CP437 und werden nach UTF-8 umgesetzt. Die Texte stehen nur im Speicher, nie im Repo.

## Anzeige

- `sample_load` (src/audio/glue.cpp) merkt sich Name und Dauer je Slot; `sample_play` startet den
  Untertitel, `sample_stop`/`sample_free` beenden ihn.
- Die Seiten werden anteilig nach Textlänge über die Dauer der Aufnahme verteilt **[V]** (die
  Sprachaufnahme hat keine Zeitmarken).
- Gezeichnet mit ImGui im schwarzen Balken unter dem Spielfeld (Bildzeilen 420–480), mit dunklem Rand.
  Sues Zeilen rosa (Aufnahmen `S…`), andere hell (`P…`) **[V: Namensschema]**.
- Schalter „Untertitel zur Sprachausgabe“ im Startmenü und im Overlay (F11), `untertitel=` in
  `anzeige.cfg`, Standard an.

## Geprüft (2026-11-08) [B]

Gespräch mit dem Mann auf der Bank (Hauptplatz): alle vier Sätze erscheinen passend zur Aufnahme,
Umlaute und „ß“ richtig, Sues Satz rosa.

Offen: ob Text und Aufnahme überall wortgleich sind **[V]**.
