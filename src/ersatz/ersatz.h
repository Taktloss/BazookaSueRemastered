// Ersatz von Original-Funktionen durch lesbaren C++-Code (Phase 4, docs/ersatz.md).
//
// Am Anfang der Original-Funktion steht per instruction_replacements.sci ein Haken (bridge.asm,
// bs_hook_<adr>), der bs_hook_dispatch aufruft. Je nach BS_ERSATZ:
//   an (Standard)  nur der Ersatz läuft
//   aus            nur das Original läuft
//   pruefen        beide laufen; Register und Speicherwirkung werden verglichen, Abweichungen
//                  protokolliert. Weiter geht es mit dem Ergebnis des Originals.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace bs::ersatz {

// Gastregister in der Reihenfolge, die bridge.asm ablegt.
struct Regs {
    uint32_t eax, ebx, ecx, edx, esi, edi, ebp;
};

// Für Ersatzfunktionen: n-tes Stack-Argument (Watcom: ab dem 5. Parameter, rechts nach links).
uint32_t stack_arg(int n);
// Original-Funktion aufrufen (Register in r, Stack-Argumente in Aufrufreihenfolge; der Aufgerufene
// räumt sie ab wie im Original).
void call_guest(uint32_t orig_addr, Regs &r, const std::vector<uint32_t> &stack = {});
// true, während im Prüfmodus der Ersatz nach dem Original läuft: Aufrufe mit Nebenwirkung, die das
// Original schon gemacht hat (z. B. 0x26660), dann auslassen.
bool checking();
// Original-Funktion id statt des Ersatzes ausführen (für Fälle, die der Ersatz nicht abdeckt).
void call_original(uint32_t id, Regs &r);
// Anstehende Timer-Interrupts ausführen, wie es das Rekompilat bei Rücksprüngen und Aufrufen tut
// (SR_CheckTimer). Ersatzfunktionen rufen das in ihren Schleifen auf, damit Animationen im selben
// Takt weiterlaufen wie mit dem Original.
void poll_timer();

// Selbsttest (BS_ERSATZ=selbsttest): ruft Original und Ersatz mit den Registern r und den
// Stack-Argumenten auf und vergleicht; true bei Gleichheit.
bool check_call(uint32_t id, const Regs &r, const std::vector<uint32_t> &stack);
// Zufallsfälle für Funktionen, deren Varianten im normalen Spiel selten vorkommen (selftest.cpp).
void run_selftest();
void run_flc_selftest();
// Selbsttest der Textausgabe; false, solange die Schriften noch nicht geladen sind.
bool run_text_selftest();
bool run_screen_selftest();
bool run_hit_selftest();
bool run_set_text_selftest();

// Treffertest Maus → Objekt/Bereich (Original 0x13170).
void hit_test(Regs &r);
// Hat das Objekt (Datensatz, lineare Adresse) am Punkt (lx, ly) relativ zu seiner linken oberen
// Ecke einen deckenden Pixel? Teil des Treffertests, auch für die Hotspot-Anzeige.
bool object_pixel(uint32_t obj, int32_t lx, int32_t ly);
// Wert einer Zeile der Mausmaske im Format 1 (Original 0x1DF30).
void mask_row_value(Regs &r);
// Sprite in den Bildpuffer kopieren, deckend (0x27710) bzw. mit Farbe 0 durchsichtig (0x27AA0).
void blit_opaque(Regs &r);
void blit_transparent(Regs &r);
// dasselbe deckend, vorher auf das Zielbild zugeschnitten (0x27540).
void blit_opaque_clipped(Regs &r);
// Rechteck aus dem Zielpuffer in ein Bild kopieren (0x284A0).
void copy_rect(Regs &r);
// Weltausschnitt mit allen Objekten in ein Bild zusammensetzen (0x27310).
void compose(Regs &r);
// Geänderten Bereich neu zusammensetzen und auf den Bildschirm bringen (0x26660).
void update_rect(Regs &r);
// dasselbe aus C++ heraus (für Ersatzfunktionen, die 0x26660 aufrufen)
// Bereich ausgeben wie 0x26660. Im Prüfmodus nur aufzeichnen; der Vergleich prüft die Aufrufe
// gegen die des Originals.
void update_area(int32_t x, int32_t y, int32_t w, int32_t h, bool defer);
struct AreaCall {
    int32_t x, y, w, h;
    bool defer;
    bool operator==(const AreaCall &) const = default;
};
void record_area(const AreaCall &c);
bool area_effective();
// Selbsttest: Ausgaben (0x26660) des Originals nur aufzeichnen, nicht ausführen.
void set_trace_only(bool on);  // 0x26660 gibt aus (Zwischenspeicher da, Ausgabe nicht gesperrt)
// CRC-32 ohne Vor- und Nachbearbeitung (Original 0x28EE0).
void crc32(Regs &r);
// Nächstes Bild eines FLC-Films dekodieren (0x202E0, flc.cpp).
void flc_frame(Regs &r);
// Breite eines Textes in Pixeln (0x224C0) und Text zeichnen (0x22820, text.cpp).
void text_width(Regs &r);
uint32_t fit_text(uint32_t str, uint32_t font, int32_t limit, bool cut);  // 0x22210
void draw_text_at(int32_t x, uint32_t y, uint32_t str, uint32_t font, uint8_t color, uint32_t key);
void draw_text(Regs &r);
// Palette: Helligkeitsstufe anwenden (0x23A40), Farben in den DAC schreiben (0x23CF0), palette.cpp.
void palette_brightness(Regs &r);
void palette_upload(Regs &r);
void palette_tint(Regs &r);
// Bild auf den Bildschirm (0x269F0, screen.cpp); Bereich des Bildspeichers für den Prüfmodus.
void screen_output(Regs &r);
void screen_output_range(const Regs &r, uint8_t *&start, size_t &size);
// Rechteck füllen (0x21C30, screen.cpp)
void screen_fill(Regs &r);
// Einfache Skriptbefehle (script.cpp)
void op_add_var(Regs &r);
void op_break(Regs &r);
void op_copy_var(Regs &r);
void op_for(Regs &r);
void op_get_point(Regs &r);
void op_gosub(Regs &r);
void op_goto(Regs &r);
void op_if_var_eq(Regs &r);
void op_if_var_gt(Regs &r);
void op_if_var_lt(Regs &r);
void op_move_point(Regs &r);
void op_next(Regs &r);
void op_return(Regs &r);
void op_set_fade_level(Regs &r);
void op_set_point(Regs &r);
void op_set_var(Regs &r);
void op_if_area(Regs &r);
void op_if_object(Regs &r);
void op_set_actual_sprite(Regs &r);
void op_set_sprite_ebene(Regs &r);
void op_point_from_sprite(Regs &r);
void op_set_sprite_text(Regs &r);
void op_sprite_flag1_on(Regs &r);
void op_sprite_flag1_off(Regs &r);
void op_sprite_fullrect_on(Regs &r);
void op_sprite_fullrect_off(Regs &r);
void op_wait(Regs &r);
void op_wait_random(Regs &r);
void op_random(Regs &r);
void mouse_read(Regs &r);
void op_point_from_mouse(Regs &r);
void op_del_sprite(Regs &r);
void op_start_process(Regs &r);
void op_kill_process(Regs &r);
// Prozesswechsel ohne Warten (0x130C0), YIELD und die Wartebefehle darauf (script.cpp)
void process_switch(Regs &r);
void op_yield(Regs &r);
void op_wait_lbutton_down(Regs &r);
void op_wait_lbutton_up(Regs &r);
void op_wait_rbutton_down(Regs &r);
void op_wait_rbutton_up(Regs &r);
void op_wait_sample(Regs &r);
// Sprite nach Priorität einordnen und ausgeben (0x271B0, sprites.cpp)
void place_sprite(Regs &r);
void insert_sprite(uint32_t s);  // 0x27120
void op_set_sprite(Regs &r);
void op_set_text(Regs &r);
void op_remap_pic(Regs &r);
void op_mov_sprite(Regs &r);
void op_apply_fade_level(Regs &r);
void op_add_sueanim(Regs &r);
void op_set_examine(Regs &r);
void op_copy_pal(Regs &r);
void op_sue_anim_step(Regs &r);
void op_make_mask(Regs &r);
void external_call(uint32_t id, Regs &r);
void pcx_rows(Regs &r);
void pcx_rows_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out);
void op_set_ebene(Regs &r);
void op_set_maus_area(Regs &r);
void size_range(Regs &r);
void walk_build(Regs &r);
bool walk_build_covers(uint32_t id);
void walk_build_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out);
void op_set_walkpoints(Regs &r);
void op_set_size(Regs &r);
void op_copy_virtual(Regs &r);
void op_fade_pal(Regs &r);
void op_debug(Regs &r);
void op_scroll_to(Regs &r);
void op_scroll_by(Regs &r);
void op_sample_set_pan(Regs &r);
void op_sample_set_vol(Regs &r);
void op_music_duck(Regs &r);
void op_music_restore(Regs &r);
void op_examine_menu(Regs &r);
void op_music_start(Regs &r);
void op_music_stop(Regs &r);
void op_fade_pal_opt(Regs &r);
using GlueFn = uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t);
// Für glue.cpp: Aufruf ausführen, im Prüfmodus (Lauf des Originals) dabei aufzeichnen
uint32_t glue_call(uint32_t id, GlueFn impl, uint32_t a, uint32_t d, uint32_t b, uint32_t c);
void op_sample_play(Regs &r);
void op_sample_loop(Regs &r);
void op_speech_play(Regs &r);
void op_sample_play_pv(Regs &r);
void op_sample_loop_pv(Regs &r);
void op_sample_stop(Regs &r);
void op_sample_free(Regs &r);

void free_sprites_in(Regs &r);
bool free_sprites_covers(const Regs &r);
void free_sprites_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out);
void free_handles_in(Regs &r);
void free_handles_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out);
void op_set_sprite_handle(Regs &r);
void op_update_sprite(Regs &r);
void sprite_list_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out);
bool script_covers(uint32_t id);
void script_ranges(uint32_t id, std::vector<std::pair<uint32_t, uint32_t>> &out);
void screen_fill_range(const Regs &r, uint8_t *&start, size_t &size);

}  // namespace bs::ersatz
