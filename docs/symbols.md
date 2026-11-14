# Symbole in `DEMO.EXE`

Kennzeichnung: **[B]** = bestätigt (Beleg angegeben), **[V]** = Vermutung.
Adressen im ELF-Abbild (obj1 ab 0x10000, obj3 ab 0x80000). Namen ohne Original-Symbole: Die EXE hat
keine. Die Namen aus §2 stammen aus den Fehlermeldungen des Spiels, alle übrigen sind eigene Vergabe.
Wird ein Name in `recomp/x64/global_aliases.sci` übernommen, steht das in der Spalte „SR“.

## 1. Engine: Kern

| Adresse | Name | SR | Stufe | Beleg |
|---|---|---|---|---|
| 0x10010 | `main_` | ✓ | **[B]** | Watcom-Startcode ruft es bei 0x57480 mit `argc`/`argv` (`[0xAD414]`/`[0xAD418]`) |
| 0x119A0 | `register_all_commands` | | **[B]** | 91 Aufrufe von 0x12200 (Befehle 0–90), danach Schleife 91–255 auf 0x135A0 |
| 0x12200 | `register_command` | | **[B]** | `(nr = EAX, handler = EDX)`, schreibt nach `[0x920FC + 4·nr]`, Meldungen „Kommandonummer schon belegt“ / „zu hoch : %d“ |
| 0x920FC | `command_table` (256 × Zeiger) | | **[B]** | siehe 0x12200 |
| 0x135A0 | `cmd_unknown` | | **[B]** | „Unbekannter Befehl 0x%02x in Script "%s" !“ |
| 0x13550 | `cmd_breakpoint` (Befehl 0) | | **[B]** | „Breakpoint in Script "%s" an 0x%08x !“ |
| 0x28610 | `fatal_error` | | **[V]** | Wird nach `sprintf` in einen Puffer mit Fehlermeldungen aufgerufen (z. B. 0x12229) |
| 0x123A0 | `engine_init` | | **[V]** | 2,6 KB; „Out of XMS during SFX Init.“, `flc\`, ruft 34 Engine-Funktionen auf; liest `sue.cfg` (ab 0x125D0) **[B]** |
| 0x1B9C0 | `cfg_get` | | **[V]** | `(Datei = EAX, Schlüssel = EDX, Ziel = EBX)`, sucht `FLC=`, `INV=` … in `sue.cfg` (0x125F6–0x12712) |
| 0x12270 | `sound_memory_init` | | **[V]** | „MaxMemUsage : %s Bytes“, „ACHTUNG : wavs/midis und sonstige SFX …“ |
| 0x110A0–0x118F0 | Sound-Glue (15 Funktionen) | | **[B]** | einziger Aufrufer der Soundbibliothek aus der Engine, siehe `engine/interfaces.md` §2 |
| 0x295B0 | `sound_setup_dialog` | | **[B]** | „Select music card type“, `blaster=`, `mpuio=`; einziger Aufrufer 0x11140 |
| 0x29020 | `isr_engine_timer` | | **[B]** | Timer-Handler der Engine (`docs/timer.md`), leitet weiter an `[0xABF6C]` (alter Vektor) |
| 0x291B0 / 0x29130 | `timer_install` / `timer_remove` | | **[B]** | `docs/timer.md` §1 |
| 0x29270–0x29390 | Engine-Timer-API | | **[B]** | `docs/timer.md` §1 |
| 0x12E90 | Rückruf Spielzeit | | **[B]** | `add [0x8774C], 0x1F12` |
| 0x130C0, 0x16FD3 | Scheduler | | **[B]** | warten auf `Zeit − Start ≥ Periode` |
| 0x1DF70 | `delay` | | **[V]** | n × 0x3A42 Takte |
| 0x110A0 | `sound_init` (Glue) | | **[B]** | `jv_init` 0x4019C mit `<PATCH>jvsound.cfg`, 1 = Erfolg; sonst Meldung 0x80AE0 |
| 0x2E853 | `isr_jv_timer` | | **[B]** | Timer-Handler der Soundbibliothek, addiert den Teiler auf [0x8774C] |
| 0x210B0 | `vesa_init` | | **[B]** | `docs/gfx.md` §1 |
| 0x1F980 / 0x1FFC0 | `flc_open` / `flc_close` | | **[V]** | Aufrufe aus `PLAY_ANIM_FILE` (0x17590); öffnet die Datei (0x55519) bzw. schließt sie (0x5578B) und gibt Speicher frei |
| 0x200D0 | `flc_step` | | **[B]** | `(Bild = EAX, −1 = nächstes; Datensatz = EDX)`, ruft 0x202E0 je Bild, Rückgabe Bildnummer, Bits 30/31 = Flags des Dekoders |
| 0x202E0 | `flc_frame` | ✓ | **[B]** | FLC-Bild dekodieren, `docs/ersatz.md` |
| 0x224C0 | `text_width` | ✓ | **[B]** | `(Text = EAX, Schrift = EDX)` → Breite in Pixeln, `docs/ersatz.md` |
| 0x22820 | `draw_text` | ✓ | **[B]** | `(x, y, Text, Schrift; Stack: Farbe, Schlüsselfarbe)`, `RET 8` |
| 0x22760 / 0x227C0 | Text in Bild / Text mit Schlüsselfarbe −1 | | **[B]** | rufen 0x22820; 0x22760 setzt dafür kurz das Zielbild [0x868BC] um |
| 0x23A40 | `palette_brightness` | ✓ | **[B]** | `(Anzahl = EAX, Quelle = EDX, Ziel = EBX, Stufe = CX)`, `docs/ersatz.md` |
| 0x23CF0 | `palette_upload` | ✓ | **[B]** | `(Quelle = EAX, Index = DX, Anzahl = BX)` → DAC 3C8h/3C9h |
| 0x239F0 | Palette mit Helligkeit setzen | | **[B]** | ruft 0x23A40 (Puffer [0xABCBC] → [0xABCCC]) und 0x23CF0 |
| 0x5658B / 0x56583 | `outp` / `inp` | | **[B]** | `(Port = EAX, Wert = DL)` bzw. `(Port = EAX)` |
| 0x269F0 | `screen_output` | ✓ | **[B]** | `(Bild = EAX, x = EDX, y = EBX)` → Bildspeicher über Fenster A, `docs/ersatz.md` |
| 0x27540 | `blit_opaque_clipped` | ✓ | **[B]** | zuschneiden, dann 0x27710 |
| 0x28E80 | `mouse_read` | ✓ | **[B]** | int 33h 03h → [0x86944] Tasten, [0x86948]/[0x8694C] x/8, y/8 |
| 0x271B0 | `place_sprite` | ✓ | **[B]** | `(Sprite = EAX)` nach Priorität einordnen, Bereich ausgeben |
| 0x27120 | neues Sprite einsortieren | | **[B]** | ab Kopf 0x8682C, Teil von 0x271B0 im Ersatz |
| 0x1E970 | Tiefe aus der Ebenen-Datei | | **[B]** | Fußpunkt des Sprites → +0x36, wenn +0x42 Bit 0 |
| 0x23980 | Sprite aus Liste, Bereich ausgeben | | **[B]** | `(Sprite = EAX)`, ruft 0x26660 |
| 0x130C0 | Prozesswechsel | | **[B]** | nächster Prozess mit abgelaufener Wartezeit; hat er eine Wartefunktion (+0x124), wird sie aufgerufen und weitergesucht |
| 0x13140 | Zufall(n) | | **[B]** | `rand() % n`, 0 bei n = 0 |
| 0x21C30 | `screen_fill` | ✓ | **[B]** | `(x = EAX, y = EDX, w = EBX, h = ECX, Farbe)` RET 4, `docs/ersatz.md` |

## 2. Skriptbefehle **[B]**

Nummer = Index in `command_table`. Belegt nur, wenn eine Meldung des Handlers den Namen ausdrücklich
nennt („bei NAME“, „mit NAME“, „NAME hat …“). Ermittelt mit einer Auswertung der Registrierung in
0x119A0 und der Strings der Handler.

| Nr. | Handler | Name | | Nr. | Handler | Name |
|---:|---|---|---|---:|---|---|
| 8 | 0x139A0 | `COPY_VIRTUAL` | | 35 | 0x166F0 | `SET_SPRITE` |
| 16 | 0x14E70 | `LOADRAW` | | 36 | 0x168B0 | `SET_SPRITE_EBENE` |
| 17 | 0x15200 | `FREE` | | 37 | 0x16920 | `SET_SPRITE_HANDLE` |
| 22 | 0x154E0 | `MOV_SPRITE` | | 40 | 0x16CD0 | `SET_TEXT` |
| 24 | 0x15720 | `NEXT` | | 49 | 0x173B0 | `UPDATE_SPRITE` |
| 26 | 0x158F0 | `REMAP_PIC` | | 50 | 0x17590 | `PLAY_ANIM_FILE` |
| 28 | 0x15D30 | `SET_ACTUAL_SPRITE` | | 53 | 0x17D00 | `BREAK` |
| 29 | 0x15DA0 | `SET_EBENE` | | 63 | 0x1BC20 | `MAKE_MASK` |
| 30 | 0x15FF0 | `SET_EXAMINE` | | 71 | 0x18780 | `SET_ANIM_HANDLE` |
| 31 | 0x160A0 | `SET_FONT` | | 72 | 0x18990 | `STEP_ANIM` |
| 32 | 0x16180 | `SET_MAUS_AREA` | | 77 | 0x16AD0 | `SET_SPRITE_TEXT` |
| 34 | 0x16400 | `SET_SIZE` | | | | |

Vermutungen **[V]** (Meldung ohne Befehlsnamen):
- 12 (0x14C80) `FOR`: „Stack Overflow durch FOR..NEXT“, der Befehl legt also einen Rücksprung ab.
- 13 (0x14D20) `GOSUB`: „Stack Overflow durch GOSUB“.
- 39 (0x16C10): legt eine „SueAnim“ an („Zu Viele SueAnims“).
- 42 (0x16E80): legt einen Laufpunkt an („Zu viele Walkpoints“).
- 80 (0x18560): spielt ein WAV ab (Strings `A.WAV`, `B.WAV`, `.WAV`).
- 85 (0x18340): CD-Audio-Titel starten („Fehler bei start_cd_track Track %d CDDRIVE %c:“).

Handler ohne Namen (68): Nummern 1–7, 9–11, 14, 15, 18–21, 23, 25, 27, 33, 38, 41, 43–48, 51, 52,
54–62, 64–70, 73–76, 78, 79, 81–84, 86–90.

## 3. Watcom-Runtime (von der Engine aufgerufen)

| Adresse | Name | Stufe | Beleg |
|---|---|---|---|
| 0x5535F | `sprintf` | **[B]** | cdecl (Aufrufer räumt ab), Argumente Puffer, Format, Werte (z. B. 0x12211–0x12221) |
| 0x54ED2 | `printf` | **[V]** | cdecl, Formattexte als Argument (Sound-Menü „A. 300 B. 310 …“), ruft 0x56FE1 mit `0x90FC2` (stdout **[V]**) |
| 0x54F23 | `kbhit` | **[B]** | `int 21h`, AH=0Bh |
| 0x54F3A | `getch` | **[B]** | `int 21h`, AH=08h |
| 0x55040 | `memset` | **[B]** | `(EAX = Ziel, DL = Wert, EBX = Anzahl)`, vervielfacht DL auf 32 Bit und ruft 0x557B0 |
| 0x557E7 | Füllschleife (DWORDs) | **[V]** | `(EAX = Ziel, EDX = Wert, ECX = Anzahl)` |
| 0x55519 | `open` | **[V]** | variadisch (cdecl), ruft 0x5553D `(Pfad, Modus, 0, Rechte)`, Argument z. B. `TEST.DAT` |
| 0x5578B | `close` | **[V]** | prüft das Handle gegen die Höchstzahl `[0x91218]`, sonst Fehler 4 (EBADF) |
| 0x55BA5 | `read` | **[V]** | `int 21h`, AH=3Fh |
| 0x55CDD | `write` | **[V]** | `int 21h`, AH=40h und 42h |
| 0x55EB2 | `lseek` | **[V]** | `int 21h`, AH=42h |
| 0x565B2 | `_dos_setvect` | **[V]** | `int 21h`, AH=25h |
| 0x55497 | `free` | **[V]** | 1 Parameter, prüft NULL und Heap-Grenzen |
| 0x553B4 | `malloc` | **[V]** | führt in die Heap-Erweiterung mit `lsl` (0x5887C) |
| 0x59446 | `fpu_emulator_install` | **[B]** | `smsw`/`sidt`, wird nur ohne FPU aufgerufen (0x59416) → `SR_fpu_emulator_install` |
| 0x57440 | `watcom_call_main` (SR-Alias) | **[B]** | Stackreserve aus `[0x911D8]`, ruft 0x59EBD, `main_(argc, argv)`, dann `exit` 0x54EF5 |
| 0x57490 | `__InitRtns` → `watcom_init_rtns` | **[B]** | durchläuft die Tabelle 0x9180A–0x9184C (6 Byte: Flag, Priorität, Adresse) bis Priorität EAX |
| 0x574DB | `__FiniRtns` | **[B]** | dasselbe für 0x9184C–0x9185E, aufgerufen aus `exit` (0x55333) |
| 0x59416 | FPU-Prüfung | **[B]** | `fninit`/`fnstcw`; Emulator nur, wenn EBP (NO87) ≠ 0 oder keine FPU |
| 0x5DA4D | Umgebung einlesen | **[B]** | Init-Routine, liest den Umgebungsblock über `fs:[0x911F1]` |
| 0x5709A | `int386x`-Kern | **[B]** | springt in die Stub-Tabelle 0x57140 (`docs/recomp.md` §3.3) |
| 0x5710C | `int386`-Kern | **[B]** | ebenso |
| 0x57140 | Stub-Tabelle `int n; ret` | **[B]** | 256 × 3 Byte, im Port `bs_int_stubs` |

Init-Routinen in 0x9180A (Priorität, Adresse) **[B]**: 32 0x5752A (`argv` anlegen), 32 0x593FB,
1 0x56372, 2 0x596B5, 32 0x5975A, 32 0x58FEA, 32 0x592D2, 32 0x5DA4D, 32 0x5DB91, 10 0x5A1B5,
3 0x603F0. Fini-Routinen in 0x9184C: 1 0x56377, 32 0x5DC08, 10 0x5A2A9. Zweck der einzelnen
Routinen außer 0x5752A und 0x5DA4D: offen.

Die übrigen 33 Runtime-Ziele der Engine (Liste in `engine/interfaces.md` §4) sind noch nicht
bestimmt. Abgleich in Phase 2: Die Watcom-10.x-Quellen der C-Bibliothek sind nicht frei verfügbar.
Deshalb wird jede Funktion gegen das Verhalten im DOSBox-X-Orakel geprüft, bevor sie ersetzt wird.

## 4. Daten

| Adresse | Name | Stufe | Beleg |
|---|---|---|---|
| 0x920FC | `command_table` | **[B]** | §1 |
| 0x9251C | `error_buffer` | **[V]** | Ziel von `sprintf` vor `fatal_error` |
| 0x8774C | Spielzeit in PIT-Takten | **[B]** | `docs/timer.md` |
| 0xABCC0 / 0xABCE4 / 0xABEFA | VESA: Fensterbasis / Granularität / Fensternummer | **[B]** | 0x21C30 |
| 0xABCF0 | VESA-Modusliste (Kopie) | **[B]** | 0x210B0 |
| 0x80F4C | `"%svideo.cfg"` | **[B]** | Detailstufe aus der Leistungsmessung |
| 0xAD414 / 0xAD418 | `_argc` / `_argv` | **[V]** | Argumente für `main_` |
| 0x911C0 | Größe des Datensegments | **[V]** | Ergebnis von `lsl` + 1 (0x586E4); vom Startcode mit ESP vorbelegt **[B]** |
| 0x911BC–0x911F8 | Variablen des Watcom-Startcodes | **[B]** | Liste mit Belegung im Port: `docs/runtime.md` §3 |
| 0x80000 | Anfang obj3 → `bs_obj3_base` | **[B]** | SR-Alias |
| 0x3579A–0x357A5 | Variablen der Soundbibliothek **in obj1** | **[B]** | geschrieben bei 0x1116F, gelesen ab 0x3586E (`docs/recomp.md` §4.2) |
| 0x80D0C | `"sue.cfg"` | **[B]** | Schlüssel ab 0x80D14 |
