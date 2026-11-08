# Gestrichene und ungenutzte Inhalte (erster Durchgang)

> Im Port anseh- und anhörbar: Startmenü → „Archiv…“ (docs/archive.md).

Stand: Phase 0. Methode: Textabgleich der Dateinamen in `CODE`, `INTRO/CODE` und `DEMO.EXE` mit
den Dateien auf der CD, Werkzeug `tools/cutcontent/find_unreferenced.py`. Dazu kommen Lücken in
den Nummerierungen und eine Sichtung von Einzelbildern der Animationen.

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.

**Was die Methode zeigt und was nicht:**
- „Unreferenziert“ heißt: Der Dateiname steht nirgends in Skripten oder EXE **[B]**. Das ist ein
  starkes Indiz für ungenutzten Inhalt, aber kein Beweis.
- Berücksichtigt ist, dass die Engine Schrittgeräusche dynamisch zusammensetzt (`P<NAME>` im
  Skript + `A.WAV`/`B.WAV` aus der EXE) und dass vor MIDI-Namen ein Typbyte steht (`CTOWNS2.MID`).
- Umgekehrt ist ein *referenzierter* Name nicht zwingend im Spiel erreichbar. Toter Skriptcode,
  unerreichbare Texte und ungenutzte Grafiken in `DAT` lassen sich erst in Phase 1/2 finden
  (Bytecode, `DAT`-Format).

Ergebnis: **141 von 2160** Mediendateien sind unreferenziert **[B]**.

## 1. Die interessantesten Funde

### 1.1 Ein komplett ungenutzter Trailer: `FLC/TRAILER2.FLC`

- 1939 Frames, 640×480, 71 ms/Frame → **ca. 2:18 min**, 3,35 MB, ohne eigenen Ton (FLC) **[B]**.
- Inhalt (gesichtete Einzelbilder bei 5, 30, 60, 90 und 120 s) **[B]**: Dr. Dr. Bruth stellt das
  Spiel vor („Bazooka Sue, die arme Sau, Heldin dieser Geschichte? Dass ich nicht lache.“, „Das
  Schlafzimmer – reizend: ein Portrait meiner Grossartigkeit an der Wand“, „Sie entschuldigen,
  werde Sie jetzt rauswerfen …“). Er stellt seine Monster vor („Oder meine Fressus Allus, diese lieben Fratze …“), und
  am Ende kommt ein Abspann im Kinostil:
  > starring: Bazooka Sue als Kampfschwein mit dem butterweichen Herz · Buzz Meyer als Tankwart
  > mit dem butterweichen Keks · Dr.Dr. Bruth als vollkommen gaga Westentaschen-Fu Manchu ohne
  > Butter auf dem Brot … „Also ab und los zum Fachhandel. Es gibt keine faule Ausrede, es zu verpassen.“
- Weder `CODE` noch `INTRO/CODE` noch die EXE nennen die Datei **[B]**. Das war offenbar ein
  Werbetrailer, etwa für Demo-CDs **[V]**. Eine `TRAILER1` gibt es nicht.

### 1.2 Zwei Räume ohne Skript: Sprachordner `WAV/037` und `WAV/039`

- Beide Ordner enthalten nur je 5 einzelne Sue-Sätze (`S0370100`–`S0370500`, 19,0 s;
  `S0390100`–`S0390500`, 15,1 s). **Kein Skript verweist auf diese Ordner** **[B]**.
- Alle anderen Ordner gehören jeweils zu einem Skript (Tabelle in der Werkzeugausgabe). Die
  Nachbarn sind `036` = `MOTREZ` (Motel-Rezeption), `038` = `VILLA`, `040` = `HALLE` **[B]**.
  Vermutlich waren 037 und 039 Räume im Motel- und Villa-Abschnitt, die gestrichen wurden. Übrig
  sind nur die Untersuch-Kommentare von Sue (Dialognummern 01–05, jeweils Zeile 00) **[V]**.
- Was Sue darin sagt, ist noch nicht ausgewertet. Anhören:
  `~/dumps/BazookaSue_extracted/WAV/037/` und `~/dumps/BazookaSue_extracted/WAV/039/`.

### 1.3 Ein gestrichener Dialog: Raum 015, Dialog 07

- Raum 015 ist das Skript `TOWN3`. Dialog 07 besteht aus 5 Zeilen im Wechsel Sue und
  Sprecher „K“: `S0150700`, `K0150701`, `S0150702`, `K0150703`, `S0150704`, zusammen 10,5 s.
  **Keine davon ist referenziert, alle anderen Dialoge des Raums schon** **[B]**.
- Im selben Ordner liegen `KIRCH.WAV` und `GLOCKE_1/2.WAV`, „K“ ist also vielleicht eine
  Kirchenfigur **[V]**.

### 1.4 Lücken in der Nummerierung

Hier ist **nichts mehr vorhanden**. Die Lücken deuten nur darauf hin, dass etwas entfernt wurde **[V]**:

| Lücke | Beleg |
|---|---|
| Skript `CUT2` fehlt (es gibt `CUT1`, `CUT3`–`CUT6`) | Recordnamen in `CODE` **[B]** |
| Skripte `LABY27`–`LABY29` fehlen (es gibt `LABY01`–`LABY26` und `LABY30`–`LABY34`) | **[B]** |
| Sprachordner `017`, `058`, `076`–`079` gibt es nicht | `inventory.md` §3.3 **[B]** |

## 2. Ungenutzte Animationen (FLC)

14 FLCs sind unreferenziert **[B]**. Das Einzelbild stammt jeweils aus der Mitte der Datei.

| Datei | Größe/Länge | Zu sehen | Bezug zu benutzten Dateien |
|---|---|---|---|
| `00KERZE` | 640×480, 49 Fr., 5,6 s | Sue mit Kerze in einer Bibliothek mit Klavier | `BIB*.FLC` werden in `BIBLIO` benutzt |
| `BANKRAUS` | 640×360, 51 Fr., 3,6 s | Straße mit „Lola's Body Shop“, Police und Bank, kleine Figur vor der Bank | Bankraub? Benutzt wird `BANKFILM.FLC` in `BANKBACK` |
| `BIBSPK` | 112×142, 4 Fr. | Nahaufnahme Sue sitzend (Sprechanimation?) | – |
| `CAFESTRI` | 607×320, 83 Fr., 5,9 s | Sue tanzt | „Strip im Café“? Benutzt wird `STRIP.FLC` in `HALLE` |
| `HOG_SUE` | 640×480, 137 Fr., 19,5 s | Sue in einem Raum mit Figur am Tisch | Vollbild-Variante; benutzt wird `HOG.FLC` (201×377) in `HOOGY` |
| `MOTNIGH1` | 640×480, 86 Fr., 6,1 s | Motel bei Nacht | benutzt wird `MOTNIGH0.FLC` in `CUT3` |
| `POSU4` | 97×155, 55 Fr. | Sue-Pose (Sprite) | – |
| `SUMPFSUE` | 213×92, 7 Fr. | Sue im Schlauchboot | Skripte `SUMPF`, `BOOT` existieren |
| `TANKEN`, `TANKEN1`, `TANKEN2` | 208×172, 7/7/29 Fr. | Zapfpistole wird eingesteckt | Skript `TANKE` existiert, nutzt aber kein FLC. `TANKEN` und `TANKEN1` sind fast identisch |
| `TILT` | 640×480, 87 Fr., 6,2 s | Sue liegt in einer Eingangshalle mit Treppe | benutzt wird `TILT2.FLC` in `HALLE` |
| `ULAB1` | 198×191, 67 Fr., 4,8 s | Dr. Bruth im Labor | benutzt wird `ULAB2.FLC` in `ULAB` |
| `TRAILER2` | s. §1.1 | | |

Viele davon sehen nach **früheren Fassungen** von Szenen aus, die im Spiel als
`…2`/`…0`-Version vorkommen (`TILT`→`TILT2`, `MOTNIGH1`↔`MOTNIGH0`, `ULAB1`→`ULAB2`) **[V]**.

## 3. Ungenutzte Musik (MIDI)

14 von 27 MIDI-Dateien sind unreferenziert **[B]** (bis 2026-11-08 stand hier versehentlich 13):

- **Ältere Fassungen**: `TOWNS`, `MOTEL`, `MAP`, `BIBLIO`, `FRIEDHOF`, `LABOR`, `SUMPFLAB`,
  `VILLAA`, `VILLAI`. Das Spiel benutzt jeweils die Datei mit „2“ (`TOWNS2.MID` usw.) **[B]**.
  Es handelt sich also wohl um frühere Arrangements **[V]**.
- **Ohne Gegenstück**: `BAND`, `BAND2`, `BAND4` (benutzt wird nur `BAND3`) sowie `RADIO` und
  `RADIO2`. Das Skript `RADIO` benutzt `BAND3` und `WESTERN3` **[B]**.
- Ein Hörvergleich steht aus.

## 4. Ungenutzte Sprachzeilen (außer §1.2/§1.3)

Einzelne Zeilen in sonst benutzten Dialogen, oder einzeilige Kommentare von Sue **[B]**:

| Raum (Skript) | Datei(en) | Länge |
|---|---|---|
| 008 (`UBAHN`) | `S0080100`, `S0080800` | 3,1 s, 1,6 s |
| 015 (`TOWN3`) | `K0150804` (letzte Zeile von Dialog 08) | 3,6 s |
| 016 (`KINO`) | `S0160100` | 2,1 s |
| 019 (`MUSIC`) | `S0191200` | 2,4 s |
| 021 (`TOWN4`) | `M0210804` | 3,9 s |
| 022 (`AVERY`) | `S0220300` | 4,8 s |
| 027 (`WASCH`) | `C0270900` | 0,1 s (leer?) |
| 028 (`TRESOR`) | `S0280400` | 3,4 s |
| 031 (`LABY*`) | `S0310100` | 3,6 s |
| 032 (`TANKE`) | `B0320800` | 2,9 s |
| 036 (`MOTREZ`) | `S0360900`, `S0361400` | 3,1 s, 0,1 s |
| 071 (`KERKER`) | `S0710701` | 8,2 s |
| 074 (`ULAB`) | `P0740201` | 6,7 s |
| allgemein | `WAV/S9900.WAV` (`S9700`/`S9800` sind benutzt) | – |

Sonderfall `WAV/001/S00121~1.WAV`: Das ist ein **verkürzter Windows-8.3-Name** eines langen
Dateinamens, einsortiert zwischen `S0012100` und `S0012102` **[B]**. Vermutlich wurde er beim
Mastern versehentlich mitkopiert, und es handelt sich um die Zeile `…01` dieses Dialogs **[V]**.

## 5. Ungenutzte Geräusche

Etwa 85 Effektdateien in den Raumordnern sind unreferenziert. Die vollständige Liste liefert das
Werkzeug. Zwei Gruppen **[V]**:

- **Alternativ- oder Vorversionen** neben einer benutzten Datei, z. B. `001/AUTO1` (benutzt:
  `MYAUTO1`), `001/UNFALL` (benutzt: `UNFALL2`; `UNFALL.WAV` aus `INTRO/WAV` benutzt das Intro),
  `012/SWING1`, `024/VOGSCHL2`, `052/LISCHRA*`, `057/BOOT1`, `074`/`075/LABOR1`.
- **Ohne Gegenstück**, also vielleicht gestrichene Aktionen: `001/HUNDPISS`, `001/AUTOORAL`,
  `001/AUTOROLL`, `001/LKW`, `001/PKW1`, `008/MUENZE*`, `008/DRAISINE`, `015/KIRCH`,
  `024/FLGSCHUL`, `024/KAEFIGV`, `026/BOHRMSCH`, `040/DRUCKER`, `040/TIPP1/2`,
  `040/MONSTER1/MONST2`, `056/HUND3`, `056/AUTSCH`, `059/S1`–`S8`, `066/067/069/UNHEIMAT`,
  `072/HAFEN1/2`, `075/KETTEN` u. a.

## 6. Entwickler- und Debug-Reste

| Fund | Beleg |
|---|---|
| Skript **`CHEAT`** in `CODE` (122 Byte, spielt `TOWNS2.MID`) | `CODE` ab Offset 0x20 **[B]**. Inhalt erst nach Phase 2 lesbar |
| Record **`rwap1996`** (32 Byte), dazu der undokumentierte EXE-Schalter **`-rwap`** | `CODE` Offset 0x4, DEMO.EXE obj3+0x660 **[B]** |
| Debugtasten mit `-k`: F1 WalkArea, F2 Koordinaten, F3 Fade, F4 Snapshot (`SCRN%03d.HSI`) | Hilfetext obj3+0x232 **[B]** |
| Skript-Debugger: Breakpoints, `trace.log`, Befehl `DEBUG` | `executable.md` §5 **[B]** |
| `WAV/016/WICHTIG.TXT` („s016 … sagt ROBIN!!“) | `inventory.md` §3.3 **[B]** |
| Easter Egg „Ja... wir werden Windows 95 oder NT instalieren …“ | `executable.md` §6 **[B]** |
| `TIPS.WRI` ist von einem anderen Spiel („Oldtimer“) | `inventory.md` §2 **[B]** |

## 7. Noch nicht prüfbar (später)

- **Grafiken in `DAT`**, die kein Skript lädt → nach dem `DAT`-Format (Phase 1).
- **Toter Skriptcode und unerreichbare Texte** (Bildschirmtexte stehen im Klartext in `CODE`) →
  Bytecode-Analyse (Phase 2). Das `CHEAT`-Skript gehört auch dazu.
- **Inventargegenstände** in `INV/ITEMS.PCX` (720×1525) ohne Verwendung → Phase 1/2.
- **Unterschiede zwischen `INTRO/DEMO.EXE` und `DEMO.EXE`** (älterer Build) → Phase 2.
- Inhalt der ungenutzten Sprachzeilen. Eine automatische Transkription ist ohne zusätzliche
  Werkzeuge nicht möglich, die Dateien müssten also angehört werden.
