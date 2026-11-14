loc_56047,2,jmp loc_5604B ; Watcom-Runtime: "test ax, 0CF89h" (4 Byte) überspringt im Durchfall "mov edi, ecx" (ab loc_56049, Sprungziel mitten im Befehl); Flags werden danach nicht gelesen
loc_56049,2,mov edi, ecx|loc_5604B: ; Gegenstück: Marke hinter dem übersprungenen Befehl (SR legt sie ohne Verweis nicht an)
loc_5607C,2,jmp loc_56080 ; wie oben, zweite Stelle derselben Funktion
loc_5607E,2,mov edi, ecx|loc_56080: ; wie oben
loc_5A18E,2,jmp loc_5A192 ; wie oben, andere Funktion
loc_5A190,2,mov edi, ecx|loc_5A192: ; wie oben
loc_5603C,2,jecxz loc_56049 ; SR-x64 kennt jecxz nicht; nativ übernommen
loc_56071,2,jecxz loc_5607E ; wie oben
loc_5A183,2,jecxz loc_5A190 ; wie oben
loc_3651C,2,jno loc_36534 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_365C4,2,jno loc_365DC ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_365E7,2,jno loc_365FF ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_3661A,2,jno loc_36632 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36636,2,jno loc_36650 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36692,2,jno loc_366AA ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_366BD,2,jno loc_366D5 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36759,2,jno loc_36771 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36781,2,jno loc_36799 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_367DF,2,jno loc_367F7 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36891,2,jno loc_368A9 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_368B4,2,jno loc_368CC ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_368E1,2,jno loc_368F9 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_368FF,2,jno loc_36917 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_3695E,2,jno loc_36976 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36988,2,jno loc_369A0 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36A29,2,jno loc_36A41 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_36A51,2,jno loc_36A69 ; Soundmischer: Sättigung bei 16-Bit-Überlauf, SR-x64 kennt jno nicht; Flags stammen nativ vom vorangehenden add
loc_4BA1D,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BB36,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BB6B,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BB92,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BBB5,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BBF4,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BEAB,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BF14,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4BF2E,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4C066,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4C219,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4C502,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4DC02,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4E1CF,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_4F7DB,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_528FC,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_52EB8,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_54611,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_5476E,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_547B7,2,POPFW ; popfw (16 Bit), SR-x64 kennt nur popfd; Makro aus der x64-Hilfsdatei
loc_290F2,7,; ISR: Weiterleitung an den alten Interrupt-Handler (pushfd + call far) entfällt, das übernimmt die Laufzeitschicht [V]
loc_2E881,7,; ISR: Weiterleitung an den alten Interrupt-Handler (pushfd + call far) entfällt, das übernimmt die Laufzeitschicht [V]
loc_36CA9,7,; ISR: Weiterleitung an den alten Interrupt-Handler (pushfd + call far) entfällt, das übernimmt die Laufzeitschicht [V]
loc_3DD3B,7,; ISR: Weiterleitung an den alten Interrupt-Handler (pushfd + call far) entfällt, das übernimmt die Laufzeitschicht [V]
loc_2912D,1,RET ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]
loc_2E8EC,5,RET|{DATA:loc_2E8ED-loc_2E8F1} ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]; dahinter 4 Byte Daten (Zähler), danach folgt der nächste Handler
loc_3598B,9,RET|{DATA:loc_3598C-loc_35994} ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]; dahinter 8 Byte Tabelle (DMA-Seitenregister-Ports [V])
loc_36CB3,5,RET|{DATA:loc_36CB4-loc_36CB8} ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]; dahinter 4 Byte Daten (Zähler), danach folgt der nächste Handler
loc_3DD45,1,RET ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]
loc_46E0C,1,RET ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]
loc_4F883,1,RET ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]
loc_5AA1C,1,RET ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]
loc_5AA8E,1,RET ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V]
loc_586E0,3,mov eax, 0FFFFFFFEh ; Runtime: lsl eax, ds (Limit des Datensegments); flaches Speichermodell -> 4 GiB [V]
loc_588F7,3,mov eax, 0FFFFFFFEh ; wie oben
loc_5615D,2,ftst ; x87 nativ (SR-x64 kennt ftst nicht)
loc_5F4E6,2,ftst ; x87 nativ (SR-x64 kennt ftst nicht)
loc_2E855,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_2E8C4,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_2E8F3,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_2E972,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_35827,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_36AF2,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_36BF9,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_36C5E,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_36CBA,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_3DCD6,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_3DD49,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_3DE01,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_46DC8,4,mov ax, ds ; Selektor des Datensegments (sel16-Fixup); im flachen Modell ohne Bedeutung
loc_5AA69,1,RET ; ISR: iretd -> RET, die Laufzeitschicht ruft den Handler als normale Funktion auf [V] (von Ghidra nicht als Code erkannt)
loc_5FB7B,181,mov edi, loc_5FB80|RET|{DATA:loc_5FB80-loc_5FC30} ; Runtime: "call loc_5FC30" (pop edi; ret) liefert die Adresse der dahinter stehenden Tabelle (Zehnerpotenzen); ersetzt durch direktes Laden
loc_5DD89,1,RET ; ISR (DOS/4GW Strg+C/kritischer Fehler): iretd -> RET [V]
loc_5FB4A,2,movzx r8d, al|imul r8d, r8d, 205|shr r8d, 11|imul r9d, r8d, 10|sub al, r9b|shl r8d, 8|and eax, 0FFFF00FFh|or eax, r8d ; Runtime (Zahl -> Text): aam 0Ah gibt es im 64-Bit-Modus nicht; AH = AL / 10, AL = AL % 10 (x*205>>11 exakt für x <= 255); Flags danach ungenutzt
loc_5FB4F,2,movzx r8d, al|imul r8d, r8d, 205|shr r8d, 11|imul r9d, r8d, 10|sub al, r9b|shl r8d, 8|and eax, 0FFFF00FFh|or eax, r8d ; Runtime (Zahl -> Text): aam 0Ah gibt es im 64-Bit-Modus nicht; AH = AL / 10, AL = AL % 10 (x*205>>11 exakt für x <= 255); Flags danach ungenutzt
loc_2517B,7,movzx r8d, byte [r11d+0x248]|shl r8d, 8|add ax, r8w ; Engine: "add ah, [esp+248h]" – ah ist mit REX-Adressierung (r11d) nicht kodierbar; Addition im oberen Byte von ax (al bleibt, Übertrag aus Bit 15 entfällt wie beim 8-Bit-add); Flags danach ungenutzt (dec al, cmp)
loc_5963C,3,xor ecx, ecx ; Runtime: "mov ecx, cr0" (FPU-Bits EM/MP) – im Port ohne Bedeutung, Flags werden vom folgenden and gesetzt
loc_5964C,3,; Runtime: "mov cr0, ecx" entfällt
loc_5D9C5,3,xor eax, eax ; Runtime: "mov eax, cr0" (FPU-Bit EM) – im Port ohne Bedeutung, Flags werden vom folgenden and gesetzt
loc_5D9CA,3,; Runtime: "mov cr0, eax" entfällt
loc_5709A,10,mov eax, [esi*4+bs_int_stubs]
loc_57111,10,mov eax, [eax*4+bs_int_stubs]
loc_12CA1,6,mov ebx, [loc_8774C]|cmp ebx, 1|adc ebx, 0 ; Engine: Leistungsmessung teilt durch die gezählten PIT-Takte; auf schnellen Rechnern 0 -> Division durch null. 0 wird 1 (= sehr schnell)
loc_288AF,5,mov eax, [loc_86940]|test eax, eax|jnz loc_288AF_pool|POP32 edx|RET|loc_288AF_pool: ; Speicherpool beim Beenden: loc_28960 gibt den Pool frei und setzt [loc_86940]=0, danach schreibt diese Routine den Pool-Kopf über den Nullzeiger (unter DOS4GW in die Real-Mode-IVT, folgenlos). Hier ohne Pool sofort zurück.
loc_1300E,5,call bs_vm_hook|mov eax, [loc_A6848] ; Port: Schnellspeichern/-laden zwischen zwei Skriptbefehlen (src/runtime/quicksave.cpp)
loc_13045,5,call bs_vm_hook|mov eax, [loc_A6848] ; wie oben, Hauptschleife der Skript-VM
loc_13170,1,call bs_hook_13170|cmp byte [bs_hook_skip], 0|je loc_13170_orig|RET|loc_13170_orig:|PUSH32 ebx ; Port: Ersatz Treffertest (src/ersatz/, docs/ersatz.md)
loc_1DF30,1,call bs_hook_1DF30|cmp byte [bs_hook_skip], 0|je loc_1DF30_orig|RET|loc_1DF30_orig:|PUSH32 esi ; Port: Ersatz Zeilendecoder der Mausmaske
loc_28EE0,1,call bs_hook_28EE0|cmp byte [bs_hook_skip], 0|je loc_28EE0_orig|RET|loc_28EE0_orig:|PUSH32 ebx ; Port: Ersatz CRC-32
loc_27710,1,call bs_hook_27710|cmp byte [bs_hook_skip], 0|je loc_27710_orig|RET 12|loc_27710_orig:|PUSH32 esi ; Port: Ersatz Sprite deckend kopieren
loc_27AA0,1,call bs_hook_27AA0|cmp byte [bs_hook_skip], 0|je loc_27AA0_orig|RET 12|loc_27AA0_orig:|PUSH32 esi ; Port: Ersatz Sprite durchsichtig kopieren
loc_284A0,1,call bs_hook_284A0|cmp byte [bs_hook_skip], 0|je loc_284A0_orig|RET 12|loc_284A0_orig:|PUSH32 esi ; Port: Ersatz Rechteck kopieren
loc_27310,1,call bs_hook_27310|cmp byte [bs_hook_skip], 0|je loc_27310_orig|RET 4|loc_27310_orig:|PUSH32 esi ; Port: Ersatz Ausschnitt zusammensetzen
loc_26660,1,call bs_hook_26660|cmp byte [bs_hook_skip], 0|je loc_26660_orig|RET 4|loc_26660_orig:|PUSH32 esi ; Port: Ersatz geänderten Bereich ausgeben
loc_202E0,1,call bs_hook_202E0|cmp byte [bs_hook_skip], 0|je loc_202E0_orig|RET|loc_202E0_orig:|PUSH32 ebx ; Port: Ersatz FLC-Bilddekoder
loc_224C0,1,call bs_hook_224C0|cmp byte [bs_hook_skip], 0|je loc_224C0_orig|RET|loc_224C0_orig:|PUSH32 ebx ; Port: Ersatz Textbreite
loc_22820,1,call bs_hook_22820|cmp byte [bs_hook_skip], 0|je loc_22820_orig|RET 8|loc_22820_orig:|PUSH32 esi ; Port: Ersatz Text zeichnen
loc_23A40,1,call bs_hook_23A40|cmp byte [bs_hook_skip], 0|je loc_23A40_orig|RET|loc_23A40_orig:|PUSH32 esi ; Port: Ersatz Helligkeit
loc_23CF0,1,call bs_hook_23CF0|cmp byte [bs_hook_skip], 0|je loc_23CF0_orig|RET|loc_23CF0_orig:|PUSH32 ecx ; Port: Ersatz Palette in den DAC
loc_27540,1,call bs_hook_27540|cmp byte [bs_hook_skip], 0|je loc_27540_orig|RET 12|loc_27540_orig:|PUSH32 esi ; Port: Ersatz Sprite zugeschnitten
loc_269F0,1,call bs_hook_269F0|cmp byte [bs_hook_skip], 0|je loc_269F0_orig|RET|loc_269F0_orig:|PUSH32 ecx ; Port: Ersatz Bildschirmausgabe
loc_21C30,1,call bs_hook_21C30|cmp byte [bs_hook_skip], 0|je loc_21C30_orig|RET 4|loc_21C30_orig:|PUSH32 esi ; Port: Ersatz Füllen
loc_136E0,1,call bs_hook_136E0|cmp byte [bs_hook_skip], 0|je loc_136E0_orig|RET|loc_136E0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl ADD_VAR
loc_13720,1,call bs_hook_13720|cmp byte [bs_hook_skip], 0|je loc_13720_orig|RET|loc_13720_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl MOVE_POINT
loc_13840,1,call bs_hook_13840|cmp byte [bs_hook_skip], 0|je loc_13840_orig|RET|loc_13840_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl IF_VAR_EQ
loc_14BD0,1,call bs_hook_14BD0|cmp byte [bs_hook_skip], 0|je loc_14BD0_orig|RET|loc_14BD0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl RETURN
loc_14C50,1,call bs_hook_14C50|cmp byte [bs_hook_skip], 0|je loc_14C50_orig|RET|loc_14C50_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl SET_FADE_LEVEL
loc_14C80,1,call bs_hook_14C80|cmp byte [bs_hook_skip], 0|je loc_14C80_orig|RET|loc_14C80_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl FOR
loc_14D20,1,call bs_hook_14D20|cmp byte [bs_hook_skip], 0|je loc_14D20_orig|RET|loc_14D20_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl GOSUB
loc_14DA0,1,call bs_hook_14DA0|cmp byte [bs_hook_skip], 0|je loc_14DA0_orig|RET|loc_14DA0_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl GOTO
loc_15720,1,call bs_hook_15720|cmp byte [bs_hook_skip], 0|je loc_15720_orig|RET|loc_15720_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl NEXT
loc_16E50,1,call bs_hook_16E50|cmp byte [bs_hook_skip], 0|je loc_16E50_orig|RET|loc_16E50_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_VAR
loc_16EF0,1,call bs_hook_16EF0|cmp byte [bs_hook_skip], 0|je loc_16EF0_orig|RET|loc_16EF0_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl SET_POINT
loc_16F20,1,call bs_hook_16F20|cmp byte [bs_hook_skip], 0|je loc_16F20_orig|RET|loc_16F20_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl SET_POINT2
loc_17C10,1,call bs_hook_17C10|cmp byte [bs_hook_skip], 0|je loc_17C10_orig|RET|loc_17C10_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl COPY_VAR
loc_17CA0,1,call bs_hook_17CA0|cmp byte [bs_hook_skip], 0|je loc_17CA0_orig|RET|loc_17CA0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl IF_VAR_GT
loc_17D00,1,call bs_hook_17D00|cmp byte [bs_hook_skip], 0|je loc_17D00_orig|RET|loc_17D00_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl BREAK
loc_17D50,1,call bs_hook_17D50|cmp byte [bs_hook_skip], 0|je loc_17D50_orig|RET|loc_17D50_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl IF_VAR_LT
loc_186C0,1,call bs_hook_186C0|cmp byte [bs_hook_skip], 0|je loc_186C0_orig|RET|loc_186C0_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl GET_POINT
loc_13760,1,call bs_hook_13760|cmp byte [bs_hook_skip], 0|je loc_13760_orig|RET|loc_13760_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl IF_AREA
loc_137D0,1,call bs_hook_137D0|cmp byte [bs_hook_skip], 0|je loc_137D0_orig|RET|loc_137D0_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl IF_OBJECT
loc_15D30,1,call bs_hook_15D30|cmp byte [bs_hook_skip], 0|je loc_15D30_orig|RET|loc_15D30_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_ACTUAL_SPRITE
loc_168B0,1,call bs_hook_168B0|cmp byte [bs_hook_skip], 0|je loc_168B0_orig|RET|loc_168B0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_SPRITE_EBENE
loc_16A60,1,call bs_hook_16A60|cmp byte [bs_hook_skip], 0|je loc_16A60_orig|RET|loc_16A60_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl POINT_FROM_SPRITE
loc_16AD0,1,call bs_hook_16AD0|cmp byte [bs_hook_skip], 0|je loc_16AD0_orig|RET|loc_16AD0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_SPRITE_TEXT
loc_18720,1,call bs_hook_18720|cmp byte [bs_hook_skip], 0|je loc_18720_orig|RET|loc_18720_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl SPRITE_FLAG1_ON
loc_18750,1,call bs_hook_18750|cmp byte [bs_hook_skip], 0|je loc_18750_orig|RET|loc_18750_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl SPRITE_FLAG1_OFF
loc_18AF0,1,call bs_hook_18AF0|cmp byte [bs_hook_skip], 0|je loc_18AF0_orig|RET|loc_18AF0_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl SPRITE_FULLRECT_ON
loc_18B20,1,call bs_hook_18B20|cmp byte [bs_hook_skip], 0|je loc_18B20_orig|RET|loc_18B20_orig:|PUSH32 edx ; Port: Ersatz Skriptbefehl SPRITE_FULLRECT_OFF
loc_17310,1,call bs_hook_17310|cmp byte [bs_hook_skip], 0|je loc_17310_orig|RET|loc_17310_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl WAIT
loc_17350,1,call bs_hook_17350|cmp byte [bs_hook_skip], 0|je loc_17350_orig|RET|loc_17350_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl WAIT_RANDOM
loc_17C60,1,call bs_hook_17C60|cmp byte [bs_hook_skip], 0|je loc_17C60_orig|RET|loc_17C60_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl RANDOM
loc_28E80,1,call bs_hook_28E80|cmp byte [bs_hook_skip], 0|je loc_28E80_orig|RET|loc_28E80_orig:|PUSH32 ebx ; Port: Ersatz Maus lesen
loc_1BFA0,1,call bs_hook_1BFA0|cmp byte [bs_hook_skip], 0|je loc_1BFA0_orig|RET|loc_1BFA0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl POINT_FROM_MOUSE
loc_15CC0,1,call bs_hook_15CC0|cmp byte [bs_hook_skip], 0|je loc_15CC0_orig|RET|loc_15CC0_orig:|PUSH32 ecx ; Port: Ersatz Skriptbefehl DEL_SPRITE
loc_135F0,1,call bs_hook_135F0|cmp byte [bs_hook_skip], 0|je loc_135F0_orig|RET|loc_135F0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl START_PROCESS
loc_14DC0,1,call bs_hook_14DC0|cmp byte [bs_hook_skip], 0|je loc_14DC0_orig|RET|loc_14DC0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl KILL_PROCESS
loc_271B0,1,call bs_hook_271B0|cmp byte [bs_hook_skip], 0|je loc_271B0_orig|RET|loc_271B0_orig:|PUSH32 ebx ; Port: Ersatz Sprite einordnen
loc_166F0,1,call bs_hook_166F0|cmp byte [bs_hook_skip], 0|je loc_166F0_orig|RET|loc_166F0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_SPRITE
loc_16920,1,call bs_hook_16920|cmp byte [bs_hook_skip], 0|je loc_16920_orig|RET|loc_16920_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_SPRITE_HANDLE
loc_173B0,1,call bs_hook_173B0|cmp byte [bs_hook_skip], 0|je loc_173B0_orig|RET|loc_173B0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl UPDATE_SPRITE
loc_16CD0,1,call bs_hook_16CD0|cmp byte [bs_hook_skip], 0|je loc_16CD0_orig|RET|loc_16CD0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_TEXT
loc_158F0,1,call bs_hook_158F0|cmp byte [bs_hook_skip], 0|je loc_158F0_orig|RET|loc_158F0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl REMAP_PIC
loc_154E0,1,call bs_hook_154E0|cmp byte [bs_hook_skip], 0|je loc_154E0_orig|RET|loc_154E0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl MOV_SPRITE
loc_163D0,1,call bs_hook_163D0|cmp byte [bs_hook_skip], 0|je loc_163D0_orig|RET|loc_163D0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl APPLY_FADE_LEVEL
loc_16C10,1,call bs_hook_16C10|cmp byte [bs_hook_skip], 0|je loc_16C10_orig|RET|loc_16C10_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl ADD_SUEANIM
loc_15FF0,1,call bs_hook_15FF0|cmp byte [bs_hook_skip], 0|je loc_15FF0_orig|RET|loc_15FF0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SET_EXAMINE
loc_138A0,1,call bs_hook_138A0|cmp byte [bs_hook_skip], 0|je loc_138A0_orig|RET|loc_138A0_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl COPY_PAL
loc_18B50,1,call bs_hook_18B50|cmp byte [bs_hook_skip], 0|je loc_18B50_orig|RET|loc_18B50_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl SUE_ANIM_STEP
loc_1BC20,1,call bs_hook_1BC20|cmp byte [bs_hook_skip], 0|je loc_1BC20_orig|RET|loc_1BC20_orig:|PUSH32 ebx ; Port: Ersatz Skriptbefehl MAKE_MASK
loc_15180,1,call bs_hook_15180|cmp byte [bs_hook_skip], 0|je loc_15180_orig|RET|loc_15180_orig:|PUSH32 ebx ; Port: Ersatz Sprites im Block austragen
loc_15130,1,call bs_hook_15130|cmp byte [bs_hook_skip], 0|je loc_15130_orig|RET|loc_15130_orig:|PUSH32 ebx ; Port: Ersatz Handles im Block löschen
loc_17EF0,1,call bs_hook_17EF0|cmp byte [bs_hook_skip], 0|je loc_17EF0_orig|RET|loc_17EF0_orig:|PUSH32 ebx ; Port: Ersatz/Aufzeichnung 0x17EF0
loc_17FC0,1,call bs_hook_17FC0|cmp byte [bs_hook_skip], 0|je loc_17FC0_orig|RET|loc_17FC0_orig:|PUSH32 ebx ; Port: Ersatz/Aufzeichnung 0x17FC0
loc_183E0,1,call bs_hook_183E0|cmp byte [bs_hook_skip], 0|je loc_183E0_orig|RET|loc_183E0_orig:|PUSH32 ebx ; Port: Ersatz/Aufzeichnung 0x183E0
loc_18090,1,call bs_hook_18090|cmp byte [bs_hook_skip], 0|je loc_18090_orig|RET|loc_18090_orig:|PUSH32 ebx ; Port: Ersatz/Aufzeichnung 0x18090
loc_18180,1,call bs_hook_18180|cmp byte [bs_hook_skip], 0|je loc_18180_orig|RET|loc_18180_orig:|PUSH32 ebx ; Port: Ersatz/Aufzeichnung 0x18180
loc_184B0,1,call bs_hook_184B0|cmp byte [bs_hook_skip], 0|je loc_184B0_orig|RET|loc_184B0_orig:|PUSH32 edx ; Port: Ersatz/Aufzeichnung 0x184B0
loc_18680,1,call bs_hook_18680|cmp byte [bs_hook_skip], 0|je loc_18680_orig|RET|loc_18680_orig:|PUSH32 edx ; Port: Ersatz/Aufzeichnung 0x18680
loc_1DC70,1,call bs_hook_1DC70|cmp byte [bs_hook_skip], 0|je loc_1DC70_orig|RET|loc_1DC70_orig:|PUSH32 ebx ; Port: Ersatz PCX-Zeilen
loc_15DA0,1,call bs_hook_15DA0|cmp byte [bs_hook_skip], 0|je loc_15DA0_orig|RET|loc_15DA0_orig:|PUSH32 ebx ; Port: Ersatz SET_EBENE
loc_16180,1,call bs_hook_16180|cmp byte [bs_hook_skip], 0|je loc_16180_orig|RET|loc_16180_orig:|PUSH32 ebx ; Port: Ersatz SET_MAUS_AREA
loc_1DE10,1,call bs_hook_1DE10|cmp byte [bs_hook_skip], 0|je loc_1DE10_orig|RET|loc_1DE10_orig:|PUSH32 ebx ; Port: Ersatz Größenspanne
loc_1BFD0,1,call bs_hook_1BFD0|cmp byte [bs_hook_skip], 0|je loc_1BFD0_orig|RET|loc_1BFD0_orig:|PUSH32 ebx ; Port: Ersatz Laufwege
loc_16400,1,call bs_hook_16400|cmp byte [bs_hook_skip], 0|je loc_16400_orig|RET|loc_16400_orig:|PUSH32 ebx ; Port: Ersatz SET_SIZE
loc_16E80,1,call bs_hook_16E80|cmp byte [bs_hook_skip], 0|je loc_16E80_orig|RET|loc_16E80_orig:|PUSH32 ebx ; Port: Ersatz SET_WALKPOINTS
loc_139A0,1,call bs_hook_139A0|cmp byte [bs_hook_skip], 0|je loc_139A0_orig|RET|loc_139A0_orig:|PUSH32 ebx ; Port: Ersatz COPY_VIRTUAL
loc_23AF0,1,call bs_hook_23AF0|cmp byte [bs_hook_skip], 0|je loc_23AF0_orig|RET|loc_23AF0_orig:|PUSH32 esi ; Port: Ersatz Tönung
loc_157B0,1,call bs_hook_157B0|cmp byte [bs_hook_skip], 0|je loc_157B0_orig|RET|loc_157B0_orig:|PUSH32 ebx ; Port: Ersatz FADE_PAL
loc_16F60,1,call bs_hook_16F60|cmp byte [bs_hook_skip], 0|je loc_16F60_orig|RET|loc_16F60_orig:|PUSH32 ebx ; Port: Ersatz YIELD
loc_130C0,1,call bs_hook_130C0|cmp byte [bs_hook_skip], 0|je loc_130C0_orig|RET|loc_130C0_orig:|PUSH32 ebx ; Port: Ersatz Prozesswechsel
loc_15320,1,call bs_hook_15320|cmp byte [bs_hook_skip], 0|je loc_15320_orig|RET|loc_15320_orig:|PUSH32 ebx ; Port: Ersatz WAIT_LBUTTON_DOWN
loc_15390,1,call bs_hook_15390|cmp byte [bs_hook_skip], 0|je loc_15390_orig|RET|loc_15390_orig:|PUSH32 ebx ; Port: Ersatz WAIT_LBUTTON_UP
loc_15400,1,call bs_hook_15400|cmp byte [bs_hook_skip], 0|je loc_15400_orig|RET|loc_15400_orig:|PUSH32 ebx ; Port: Ersatz WAIT_RBUTTON_DOWN
loc_15470,1,call bs_hook_15470|cmp byte [bs_hook_skip], 0|je loc_15470_orig|RET|loc_15470_orig:|PUSH32 ebx ; Port: Ersatz WAIT_RBUTTON_UP
loc_16B50,1,call bs_hook_16B50|cmp byte [bs_hook_skip], 0|je loc_16B50_orig|RET|loc_16B50_orig:|PUSH32 ebx ; Port: Ersatz WAIT_SAMPLE
loc_13BD0,1,call bs_hook_13BD0|cmp byte [bs_hook_skip], 0|je loc_13BD0_orig|RET|loc_13BD0_orig:|PUSH32 ebx ; Port: Ersatz DEBUG
loc_23820,1,call bs_hook_23820|cmp byte [bs_hook_skip], 0|je loc_23820_orig|RET|loc_23820_orig:|PUSH32 ebx ; Port: im Prüfmodus doppelt nicht warten
loc_23850,1,call bs_hook_23850|cmp byte [bs_hook_skip], 0|je loc_23850_orig|RET|loc_23850_orig:|PUSH32 ebx ; Port: im Prüfmodus doppelt nicht warten
loc_1BAE0,1,call bs_hook_1BAE0|cmp byte [bs_hook_skip], 0|je loc_1BAE0_orig|RET|loc_1BAE0_orig:|PUSH32 ebx ; Port: Ersatz SCROLL_TO
loc_1BB70,1,call bs_hook_1BB70|cmp byte [bs_hook_skip], 0|je loc_1BB70_orig|RET|loc_1BB70_orig:|PUSH32 ebx ; Port: Ersatz SCROLL_BY
loc_18270,1,call bs_hook_18270|cmp byte [bs_hook_skip], 0|je loc_18270_orig|RET|loc_18270_orig:|PUSH32 ebx ; Port: Ersatz SAMPLE_SET_PAN
loc_182D0,1,call bs_hook_182D0|cmp byte [bs_hook_skip], 0|je loc_182D0_orig|RET|loc_182D0_orig:|PUSH32 ebx ; Port: Ersatz SAMPLE_SET_VOL
loc_17E90,1,call bs_hook_17E90|cmp byte [bs_hook_skip], 0|je loc_17E90_orig|RET|loc_17E90_orig:|PUSH32 edx ; Port: Ersatz MUSIC_DUCK
loc_15860,1,call bs_hook_15860|cmp byte [bs_hook_skip], 0|je loc_15860_orig|RET|loc_15860_orig:|PUSH32 ebx ; Port: Ersatz FADE_PAL_OPT
loc_17DB0,1,call bs_hook_17DB0|cmp byte [bs_hook_skip], 0|je loc_17DB0_orig|RET|loc_17DB0_orig:|PUSH32 edx ; Port: Ersatz MUSIC_START
loc_17E50,2,call bs_hook_17E50|cmp byte [bs_hook_skip], 0|je loc_17E50_orig|RET|loc_17E50_orig:|BS_FIRST_17E50 ; Port: Ersatz MUSIC_STOP
loc_16F50,5,call bs_hook_16F50|cmp byte [bs_hook_skip], 0|je loc_16F50_orig|RET|loc_16F50_orig:|BS_FIRST_16F50 ; Port: Ersatz EXAMINE_MENU
loc_17ED0,5,call bs_hook_17ED0|cmp byte [bs_hook_skip], 0|je loc_17ED0_orig|RET|loc_17ED0_orig:|BS_FIRST_17ED0 ; Port: Ersatz MUSIC_RESTORE
loc_156E0,1,call bs_hook_156E0|cmp byte [bs_hook_skip], 0|je loc_156E0_orig|RET|loc_156E0_orig:|PUSH32 edx ; Port: BS_RAUM (Startraum umleiten)
