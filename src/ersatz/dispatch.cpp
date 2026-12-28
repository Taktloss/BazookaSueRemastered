// Verteiler für die Haken aus bridge.asm, Betriebsarten an/aus/pruefen (docs/ersatz.md).
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "ersatz/ersatz.h"
#include "gfx/vesa.h"
#include "gfx/vga.h"
#include "game/start_room.h"
#include "platform/log.h"
#include "runtime/game_state.h"
#include "runtime/memory.h"

extern "C" {
void bs_call_guest_regs(uint32_t *esp_slot, uint32_t address, bs::ersatz::Regs *r);
extern bs::ersatz::Regs bs_call_guest_result;  // Register nach dem Aufruf (bridge.asm)
extern uint32_t bs_timer_pending;
extern uint32_t bs_timer_hold;
void bs_run_timer();
uint32_t bs_sound_sample_play(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_music_volume(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_music_start(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_music_stop(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_sample_stop(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_sample_free(uint32_t, uint32_t, uint32_t, uint32_t);
extern uint8_t bs_orig_13170[], bs_orig_1DF30[], bs_orig_28EE0[], bs_orig_27710[], bs_orig_27AA0[], bs_orig_284A0[], bs_orig_27310[], bs_orig_26660[], bs_orig_202E0[], bs_orig_224C0[], bs_orig_22820[], bs_orig_23A40[], bs_orig_23CF0[], bs_orig_27540[], bs_orig_269F0[], bs_orig_21C30[], bs_orig_136E0[], bs_orig_13720[], bs_orig_13840[], bs_orig_14BD0[], bs_orig_14C50[], bs_orig_14C80[], bs_orig_14D20[], bs_orig_14DA0[], bs_orig_15720[], bs_orig_16E50[], bs_orig_16EF0[], bs_orig_16F20[], bs_orig_17C10[], bs_orig_17CA0[], bs_orig_17D00[], bs_orig_17D50[], bs_orig_186C0[], bs_orig_13760[], bs_orig_137D0[], bs_orig_15D30[], bs_orig_168B0[], bs_orig_16A60[], bs_orig_16AD0[], bs_orig_18720[], bs_orig_18750[], bs_orig_18AF0[], bs_orig_18B20[], bs_orig_17310[], bs_orig_17350[], bs_orig_17C60[], bs_orig_28E80[], bs_orig_1BFA0[], bs_orig_15CC0[], bs_orig_135F0[], bs_orig_14DC0[], bs_orig_271B0[], bs_orig_166F0[], bs_orig_16920[], bs_orig_173B0[], bs_orig_16CD0[], bs_orig_158F0[], bs_orig_154E0[], bs_orig_163D0[], bs_orig_16C10[], bs_orig_15FF0[], bs_orig_138A0[], bs_orig_18B50[], bs_orig_1BC20[], bs_orig_15180[], bs_orig_15130[], bs_orig_1DC70[], bs_orig_15DA0[], bs_orig_16180[], bs_orig_1DE10[], bs_orig_1BFD0[], bs_orig_16400[], bs_orig_16E80[], bs_orig_139A0[], bs_orig_23AF0[], bs_orig_157B0[], bs_orig_13BD0[], bs_orig_23820[], bs_orig_23850[], bs_orig_1BAE0[], bs_orig_1BB70[], bs_orig_17DB0[], bs_orig_17E50[], bs_orig_16F50[], bs_orig_17ED0[], bs_orig_18270[], bs_orig_182D0[], bs_orig_17E90[], bs_orig_15860[], bs_orig_17EF0[], bs_orig_17FC0[], bs_orig_183E0[], bs_orig_18090[], bs_orig_18180[], bs_orig_184B0[], bs_orig_18680[], bs_orig_16F60[], bs_orig_130C0[], bs_orig_15320[], bs_orig_15390[], bs_orig_15400[], bs_orig_15470[], bs_orig_16B50[];
}

namespace bs::ersatz {
namespace {

enum class Mode { On, Off, Check };

struct Var {
    uint32_t orig, size;  // Original-Adresse in obj3, Größe in Byte
};
struct Range {
    uint32_t lin, size;  // lineare Adresse, Größe in Byte
};

struct Entry {
    uint32_t id;
    const char *name;
    void (*impl)(Regs &);
    uint8_t *orig;
    std::vector<Var> outputs;  // Speicherwirkung, die verglichen wird
    bool compare_regs;         // false: Aufrufer lesen die Register nicht [B]
    uint32_t stack_args = 0;   // Anzahl Stack-Argumente (der Aufgerufene räumt sie ab)
    void (*dynamic)(const Regs &, std::vector<Range> &) = nullptr;  // weitere Speicherwirkung
    void (*host)(const Regs &, uint8_t *&, size_t &) = nullptr;     // Host-Speicher (Bildspeicher)
    bool (*covers)(uint32_t) = nullptr;  // false: diesen Fall übernimmt das Original (ohne Vergleich)
    // Ergebnis hängt von Spielzeit oder Maus ab: Im Prüfmodus bleiben Timer-Ticks (und damit die
    // Eingabe) stehen, bis Original und Ersatz gelaufen sind; sie laufen gleich danach.
    bool hold_timer = false;
    uint64_t calls = 0, diffs = 0, passed = 0;
};

// Zeilen des Bildpuffers, die ein Sprite-Kopieren berühren kann (eine Zeile Rand je Seite).
void blit_rows(const Regs &r, std::vector<Range> &out) {
    const uint32_t buf = mem::obj3<uint32_t>(0x868BC);
    const int32_t stride = *static_cast<const int16_t *>(mem::ptr(buf));
    const uint32_t h = stack_arg(2);
    if (stride <= 0 || h > 4096) return;
    int64_t lo = int64_t(buf) + 6 + (int64_t(int32_t(r.ebx)) - 1) * stride, hi = lo + int64_t(h + 2) * stride;
    // auf den Pufferblock begrenzen, damit der Vergleich nicht über das Ende des Speichers liest
    uint32_t bstart, bsize;
    if (!mem::containing_block(buf, &bstart, &bsize)) return;  // unbekannter Puffer: nicht vergleichen
    lo = std::max<int64_t>(lo, bstart), hi = std::min<int64_t>(hi, int64_t(bstart) + bsize);
    if (hi > lo) out.push_back({uint32_t(lo), uint32_t(hi - lo)});
}

// Bereich auf den Heap-Block begrenzen, in dem start liegt.
void clamped(uint32_t start, int64_t size, std::vector<Range> &out) {
    uint32_t bstart, bsize;
    if (size <= 0 || !mem::containing_block(start, &bstart, &bsize)) return;
    const int64_t hi = std::min<int64_t>(int64_t(start) + size, int64_t(bstart) + bsize);
    if (hi > start) out.push_back({start, uint32_t(hi - start)});
}
int32_t s16(uint32_t lin) { return *static_cast<const int16_t *>(mem::ptr(lin)); }
// Zielbild von 0x284A0 bis zur letzten berührten Zeile
void copy_rows(const Regs &r, std::vector<Range> &out) {
    clamped(r.eax, 6 + int64_t(s16(r.eax)) * (int64_t(int32_t(stack_arg(0))) + int32_t(stack_arg(2))), out);
}
// Bild von 0x27310 (Stack-Argument)
void image_pixels(const Regs &, std::vector<Range> &out) {
    const uint32_t img = stack_arg(0);
    clamped(img, 6 + int64_t(s16(img)) * s16(img + 2), out);
}
// Zwischenspeicher von 0x26660
void staging(const Regs &, std::vector<Range> &out) {
    const uint32_t a = mem::obj3<uint32_t>(0x868C0), e = mem::obj3<uint32_t>(0x868C4);
    if (a && e > a) clamped(a, e - a, out);
}

// FLC-Bild (0x202E0): Lesezeiger und Änderungsrechteck im Datensatz, Palette, Zielbild
uint32_t u32at(uint32_t lin) {
    uint32_t v;
    std::memcpy(&v, mem::ptr(lin), 4);
    return v;
}
void flc_outputs(const Regs &r, std::vector<Range> &out) {
    out.push_back({r.eax + 0x02, 4});
    out.push_back({r.eax + 0x43, 16});
    // Palette ab dem Farbversatz, so viele Farben wie erlaubt (liegt nicht unbedingt im Heap)
    if (const uint32_t pal = u32at(r.eax + 0x5B)) {
        const uint8_t c = *static_cast<const uint8_t *>(mem::ptr(r.eax + 0x3B));
        const int32_t n = std::min<int32_t>(int32_t(u32at(r.eax + 0x3F)), 256 - c);
        if (n > 0) out.push_back({pal + c * 3u, uint32_t(n) * 3});
    }
    const uint32_t img = u32at(r.eax + 0x53);
    clamped(img, 6 + int64_t(s16(img)) * s16(img + 2), out);
}

// Ganzes Zielbild [0x868BC] (Text zeichnen, zugeschnittenes Sprite). Den Zwischenspeicher der
// Ausgabe nicht: Die Ausgabe (0x26660) hat im Prüfmodus schon das Original erledigt, der Ersatz
// lässt sie dann aus.
void target_image(const Regs &, std::vector<Range> &out) {
    const uint32_t tgt = mem::obj3<uint32_t>(0x868BC);
    clamped(tgt, 6 + int64_t(s16(tgt)) * s16(tgt + 2), out);
}

// Helligkeit (0x23A40): Zielfarben
void brightness_out(const Regs &r, std::vector<Range> &out) {
    const uint32_t n = uint16_t(r.eax * 3);
    if (n) out.push_back({r.ebx, n});
}

// Tönung (0x23AF0): Zielfarben; Stufe über 64 läse hinter die Tabelle des Originals
void tint_out(const Regs &r, std::vector<Range> &out) {
    if (uint16_t(r.eax)) out.push_back({r.ebx, 3u * uint16_t(r.eax)});
}
bool tint_covers(const Regs &r) { return uint16_t(r.ecx) <= 64; }

// Skriptbefehle: Prozessdatensatz und genannte Variablen (script.cpp)
template <uint32_t Id>
void script_out(const Regs &, std::vector<Range> &out) {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    script_ranges(Id, v);
    for (auto [a, n] : v) out.push_back({a, n});
}

void sprite_list_out(const Regs &r, std::vector<Range> &out) {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    sprite_list_ranges(r, v);
    for (auto [a, n] : v) out.push_back({a, n});
}

// Externe Aufrufe (Wirkung außerhalb des Vergleichbaren: Soundausgabe des Ports). Sie laufen über
// glue.cpp, das jeden Aufruf an glue_call gibt. Im Lauf des Originals werden sie mit Eingabe-EAX und
// dem Speicher ab EAX vorher/nachher aufgezeichnet und ausgeführt (im Selbsttest nur aufgezeichnet). Im Lauf des Ersatzes vergleicht external_call mit der
// Aufzeichnung und spielt die Speicherwirkung nach, statt die Funktion ein zweites Mal auszuführen.
struct ExtDef {
    uint32_t id;
    GlueFn fn;      // Einstieg in glue.cpp (dort führt glue_call aus oder zeichnet auf)
    uint32_t size;  // Speicher ab EAX, den die Funktion verändert
};
const ExtDef *external(uint32_t id) {
    static const ExtDef defs[] = {{0x11840, bs_sound_sample_play, 0x1D}, {0x118B0, bs_sound_sample_stop, 0x1D},
                                  {0x117F0, bs_sound_sample_free, 0x1D}, {0x11560, bs_sound_music_volume, 0},
                                  {0x11590, bs_sound_music_start, 0}, {0x11610, bs_sound_music_stop, 0}};
    for (const ExtDef &d : defs)
        if (d.id == id) return &d;
    return nullptr;
}
struct ExtCall {
    uint32_t id;
    Regs in, out;
    std::vector<uint8_t> before, after;
};
std::vector<ExtCall> *g_ext_orig = nullptr;  // Lauf des Originals: hier aufzeichnen
std::vector<ExtCall> *g_ext_mine = nullptr;  // Lauf des Ersatzes: hiergegen vergleichen
size_t g_ext_pos = 0;
bool g_ext_bad = false;
std::vector<uint8_t> bytes_at(uint32_t lin, uint32_t n) {
    const auto *p = static_cast<const uint8_t *>(mem::ptr(lin));
    return {p, p + n};
}

// Register des Aufrufs, für den gerade covers gefragt wird (Funktionen mit Registerargumenten)
const Regs *g_covers_regs = nullptr;
template <bool (*F)(const Regs &)>
bool regs_covers(uint32_t) {
    return !g_covers_regs || F(*g_covers_regs);
}
template <void (*F)(const Regs &, std::vector<std::pair<uint32_t, uint32_t>> &)>
void pair_out(const Regs &r, std::vector<Range> &out) {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    F(r, v);
    for (auto [a, n] : v) out.push_back({a, n});
}

std::vector<Entry> &table() {
    static std::vector<Entry> t = {
        // 0x13170: Aufrufer (0x13760, 0x137D0, 0x17240) lesen nur kHitKind/kHitId, nicht EAX/EDX [B]
        {0x13170, "Treffertest", hit_test, bs_orig_13170, {{0xA6F64, 4}, {0xA6F68, 4}, {0xA6870, 4}, {0xABA2A, 2}, {0xABA2C, 2}}, false},
        {0x1DF30, "Maskenzeile", mask_row_value, bs_orig_1DF30, {}, true},
        {0x28EE0, "CRC-32", crc32, bs_orig_28EE0, {}, true},
        // 0x27710/0x27AA0: Aufrufer 0x27310/0x27540 laden danach alle Register neu [B]
        {0x27710, "Sprite deckend", blit_opaque, bs_orig_27710, {}, false, 3, blit_rows},
        {0x27AA0, "Sprite durchsichtig", blit_transparent, bs_orig_27AA0, {}, false, 3, blit_rows},
        // Aufrufer laden danach alle Register neu bzw. nutzen nur gesicherte (ESI/EDI/EBP) [B]
        {0x284A0, "Rechteck kopieren", copy_rect, bs_orig_284A0, {}, false, 3, copy_rows},
        {0x27310, "Ausschnitt zusammensetzen", compose, bs_orig_27310, {}, false, 1, image_pixels},
        {0x26660, "Bereich ausgeben", update_rect, bs_orig_26660, {{0xABCC4, 4}}, false, 1, staging},
        {0x202E0, "FLC-Bild", flc_frame, bs_orig_202E0, {}, true, 0, flc_outputs},
        // 0x224C0: Aufrufer lesen EAX; EDX wird geändert und mitverglichen
        {0x224C0, "Textbreite", text_width, bs_orig_224C0, {}, true},
        // 0x22820: Aufrufer (0x22760, 0x227C0 und deren Aufrufer) lesen EAX–EDX nicht [B]
        {0x23A40, "Helligkeit", palette_brightness, bs_orig_23A40, {}, true, 0, brightness_out},
        {0x23AF0, "Tönung", palette_tint, bs_orig_23AF0, {}, true, 0, tint_out, nullptr, regs_covers<tint_covers>},
        {0x23CF0, "Palette in DAC", palette_upload, bs_orig_23CF0, {}, true},
        // 0x269F0: Aufrufer (0x2403B, 0x268BC, 0x2690A, 0x26974) lesen danach nur ECX [B]. Die Bank
        // bleibt beim Ersatz unverändert, [0xABC78] deshalb nicht vergleichen.
        // Skriptbefehle (script.cpp): beide Aufrufstellen (0x13026, 0x1305A) laden EAX danach neu,
        // die Handler sichern die übrigen Register [B]. VM-Zustand 0xA6830–0xA686B und Blendstufe.
        {0x136E0, "ADD_VAR", op_add_var, bs_orig_136E0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x136E0>, nullptr, script_covers},
        {0x13720, "MOVE_POINT", op_move_point, bs_orig_13720, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x13720>, nullptr, script_covers},
        {0x13840, "IF_VAR_EQ", op_if_var_eq, bs_orig_13840, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x13840>, nullptr, script_covers},
        {0x14BD0, "RETURN", op_return, bs_orig_14BD0, {{0xA6830, 0x3C}, {0xABC52, 1}, {0x9273C, 30 * 0x128}}, false, 0, script_out<0x14BD0>, nullptr, script_covers, true},
        {0x14C50, "SET_FADE_LEVEL", op_set_fade_level, bs_orig_14C50, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x14C50>, nullptr, script_covers},
        {0x14C80, "FOR", op_for, bs_orig_14C80, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x14C80>, nullptr, script_covers},
        {0x14D20, "GOSUB", op_gosub, bs_orig_14D20, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x14D20>, nullptr, script_covers},
        {0x14DA0, "GOTO", op_goto, bs_orig_14DA0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x14DA0>, nullptr, script_covers},
        {0x15720, "NEXT", op_next, bs_orig_15720, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x15720>, nullptr, script_covers},
        {0x16E50, "SET_VAR", op_set_var, bs_orig_16E50, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x16E50>, nullptr, script_covers},
        {0x16EF0, "SET_POINT", op_set_point, bs_orig_16EF0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x16EF0>, nullptr, script_covers},
        {0x16F20, "SET_POINT2", op_set_point, bs_orig_16F20, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x16F20>, nullptr, script_covers},
        {0x17C10, "COPY_VAR", op_copy_var, bs_orig_17C10, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x17C10>, nullptr, script_covers},
        {0x17CA0, "IF_VAR_GT", op_if_var_gt, bs_orig_17CA0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x17CA0>, nullptr, script_covers},
        {0x17D00, "BREAK", op_break, bs_orig_17D00, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x17D00>, nullptr, script_covers},
        {0x17D50, "IF_VAR_LT", op_if_var_lt, bs_orig_17D50, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x17D50>, nullptr, script_covers},
        {0x186C0, "GET_POINT", op_get_point, bs_orig_186C0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x186C0>, nullptr, script_covers},
        // Zweiter Block: Sprite-Zustand, Warten, Zufall (Startwert 0x90F14), Treffertest am Punkt
        {0x13760, "IF_AREA", op_if_area, bs_orig_13760, {{0xA6830, 0x3C}, {0xABC52, 1}, {0xA6F64, 4}, {0xA6F68, 4}, {0xA6870, 4}, {0xABA2A, 2}, {0xABA2C, 2}}, false, 0, script_out<0x13760>, nullptr, script_covers},
        {0x137D0, "IF_OBJECT", op_if_object, bs_orig_137D0, {{0xA6830, 0x3C}, {0xABC52, 1}, {0xA6F64, 4}, {0xA6F68, 4}, {0xA6870, 4}, {0xABA2A, 2}, {0xABA2C, 2}}, false, 0, script_out<0x137D0>, nullptr, script_covers},
        {0x15D30, "SET_ACTUAL_SPRITE", op_set_actual_sprite, bs_orig_15D30, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x15D30>, nullptr, script_covers},
        {0x168B0, "SET_SPRITE_EBENE", op_set_sprite_ebene, bs_orig_168B0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x168B0>, nullptr, script_covers},
        {0x16A60, "POINT_FROM_SPRITE", op_point_from_sprite, bs_orig_16A60, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x16A60>, nullptr, script_covers},
        {0x16AD0, "SET_SPRITE_TEXT", op_set_sprite_text, bs_orig_16AD0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x16AD0>, nullptr, script_covers},
        {0x18720, "SPRITE_FLAG1_ON", op_sprite_flag1_on, bs_orig_18720, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x18720>, nullptr, script_covers},
        {0x18750, "SPRITE_FLAG1_OFF", op_sprite_flag1_off, bs_orig_18750, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x18750>, nullptr, script_covers},
        {0x18AF0, "SPRITE_FULLRECT_ON", op_sprite_fullrect_on, bs_orig_18AF0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x18AF0>, nullptr, script_covers},
        {0x18B20, "SPRITE_FULLRECT_OFF", op_sprite_fullrect_off, bs_orig_18B20, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x18B20>, nullptr, script_covers},
        {0x17310, "WAIT", op_wait, bs_orig_17310, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x17310>, nullptr, script_covers},
        {0x17350, "WAIT_RANDOM", op_wait_random, bs_orig_17350, {{0xA6830, 0x3C}, {0xABC52, 1}, {0x90F14, 4}}, false, 0, script_out<0x17350>, nullptr, script_covers},
        {0x17C60, "RANDOM", op_random, bs_orig_17C60, {{0xA6830, 0x3C}, {0xABC52, 1}, {0x90F14, 4}}, false, 0, script_out<0x17C60>, nullptr, script_covers},
        // 0x28E80: Maus lesen. EAX wird verglichen (endet mit y/8), die übrigen Register auch [B]
        {0x28E80, "Maus lesen", mouse_read, bs_orig_28E80, {{0x86944, 12}}, true},
        {0x1BFA0, "POINT_FROM_MOUSE", op_point_from_mouse, bs_orig_1BFA0, {{0xA6830, 0x3C}, {0xABC52, 1}, {0x86944, 12}}, false, 0, script_out<0x1BFA0>, nullptr, script_covers},
        {0x15CC0, "DEL_SPRITE", op_del_sprite, bs_orig_15CC0, {{0xA6830, 0x3C}, {0xABC52, 1}, {0xA6870, 4}}, false, 0, script_out<0x15CC0>, nullptr, script_covers},
        // Prozessbefehle: ganzes Prozessfeld (30 × 0x128 ab 0x9273C) [B]
        {0x135F0, "START_PROCESS", op_start_process, bs_orig_135F0, {{0xA6830, 0x3C}, {0xABC52, 1}, {0x9273C, 30 * 0x128}}, false, 0, nullptr, nullptr, script_covers},
        {0x14DC0, "KILL_PROCESS", op_kill_process, bs_orig_14DC0, {{0xA6830, 0x3C}, {0xABC52, 1}, {0x9273C, 30 * 0x128}}, false, 0, nullptr, nullptr, script_covers, true},
        // 0x271B0: Aufrufer überschreiben EAX oder kehren ohne Ergebnis zurück (0x18B50 Skriptbefehl,
        // 0x23900 Aufrufer liest EAX nicht) [B]. Vergleich: Liste, Ausgaben über die Aufzeichnung.
        {0x271B0, "Sprite einordnen", place_sprite, bs_orig_271B0, {}, false, 0, sprite_list_out},
        {0x166F0, "SET_SPRITE", op_set_sprite, bs_orig_166F0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x166F0>, nullptr, script_covers},
        {0x16920, "SET_SPRITE_HANDLE", op_set_sprite_handle, bs_orig_16920, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x16920>, nullptr, script_covers},
        {0x173B0, "UPDATE_SPRITE", op_update_sprite, bs_orig_173B0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x173B0>, nullptr, script_covers},
        {0x16CD0, "SET_TEXT", op_set_text, bs_orig_16CD0, {{0xA6830, 0x3C}, {0xABC52, 1}, {0xA0DD4, 600}}, false, 0, nullptr, nullptr, script_covers},
        {0x158F0, "REMAP_PIC", op_remap_pic, bs_orig_158F0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x158F0>, nullptr, script_covers},
        {0x154E0, "MOV_SPRITE", op_mov_sprite, bs_orig_154E0, {{0xA6830, 0x3C}, {0xABC52, 1}}, false, 0, script_out<0x154E0>, nullptr, script_covers},
        {0x163D0, "APPLY_FADE_LEVEL", op_apply_fade_level, bs_orig_163D0, {{0xA6830, 0x3C}}, false, 0, nullptr, nullptr, script_covers},
        {0x16C10, "ADD_SUEANIM", op_add_sueanim, bs_orig_16C10, {{0xA6830, 0x3C}, {0xA6F58, 4}, {0xA0A5C, 120}}, false, 0, nullptr, nullptr, script_covers},
        {0x15FF0, "SET_EXAMINE", op_set_examine, bs_orig_15FF0, {{0xA6830, 0x3C}, {0xABA28, 2}, {0xA0A44, 24}}, false, 0, nullptr, nullptr, script_covers},
        {0x138A0, "COPY_PAL", op_copy_pal, bs_orig_138A0, {{0xA6830, 0x3C}, {0x94A44, 0x300}}, false, 0, nullptr, nullptr, script_covers},
        {0x18B50, "SUE_ANIM_STEP", op_sue_anim_step, bs_orig_18B50, {{0xA6830, 0x3C}}, false, 0, script_out<0x18B50>, nullptr, script_covers},
        {0x1BC20, "MAKE_MASK", op_make_mask, bs_orig_1BC20, {{0xA6830, 0x3C}}, false, 0, script_out<0x1BC20>, nullptr, script_covers},
        {0x15180, "Sprites im Block austragen", free_sprites_in, bs_orig_15180, {}, true, 0, pair_out<free_sprites_ranges>, nullptr, regs_covers<free_sprites_covers>},
        {0x15130, "Handles im Block löschen", free_handles_in, bs_orig_15130, {}, true, 0, pair_out<free_handles_ranges>},
        {0x17EF0, "SAMPLE_PLAY", op_sample_play, bs_orig_17EF0, {{0xA6830, 0x3C}}, false, 0, script_out<0x17EF0>, nullptr, script_covers},
        {0x17FC0, "SAMPLE_LOOP", op_sample_loop, bs_orig_17FC0, {{0xA6830, 0x3C}}, false, 0, script_out<0x17FC0>, nullptr, script_covers},
        {0x183E0, "SPEECH_PLAY", op_speech_play, bs_orig_183E0, {{0xA6830, 0x3C}}, false, 0, script_out<0x183E0>, nullptr, script_covers},
        {0x18090, "SAMPLE_PLAY_PV", op_sample_play_pv, bs_orig_18090, {{0xA6830, 0x3C}}, false, 0, script_out<0x18090>, nullptr, script_covers},
        {0x18180, "SAMPLE_LOOP_PV", op_sample_loop_pv, bs_orig_18180, {{0xA6830, 0x3C}}, false, 0, script_out<0x18180>, nullptr, script_covers},
        {0x184B0, "SAMPLE_STOP", op_sample_stop, bs_orig_184B0, {{0xA6830, 0x3C}}, false, 0, script_out<0x184B0>, nullptr, script_covers},
        {0x18680, "SAMPLE_FREE", op_sample_free, bs_orig_18680, {{0xA6830, 0x3C}}, false, 0, script_out<0x18680>, nullptr, script_covers},
        {0x1DC70, "PCX-Zeilen", pcx_rows, bs_orig_1DC70, {}, true, 0, pair_out<pcx_rows_ranges>},
        {0x15DA0, "SET_EBENE", op_set_ebene, bs_orig_15DA0, {{0xA6830, 0x3C}}, false, 0, script_out<0x15DA0>, nullptr, script_covers},
        {0x16180, "SET_MAUS_AREA", op_set_maus_area, bs_orig_16180, {{0xA6830, 0x3C}}, false, 0, script_out<0x16180>, nullptr, script_covers},
        {0x1DE10, "Größenspanne", size_range, bs_orig_1DE10, {{0xABC5B, 7}}, true},
        {0x1BFD0, "Laufwege", walk_build, bs_orig_1BFD0, {}, false, 0, pair_out<walk_build_ranges>, nullptr, walk_build_covers},
        {0x16400, "SET_SIZE", op_set_size, bs_orig_16400, {{0xA6830, 0x3C}}, false, 0, script_out<0x16400>, nullptr, script_covers},
        {0x16E80, "SET_WALKPOINTS", op_set_walkpoints, bs_orig_16E80, {{0xA6830, 0x3C}}, false, 0, script_out<0x16E80>, nullptr, script_covers},
        {0x139A0, "COPY_VIRTUAL", op_copy_virtual, bs_orig_139A0, {{0xA6830, 0x3C}}, false, 0, script_out<0x139A0>, nullptr, script_covers},
        {0x157B0, "FADE_PAL", op_fade_pal, bs_orig_157B0, {{0xA6830, 0x3C}}, false, 0, script_out<0x157B0>, nullptr, script_covers},
        // Prozesswechsel ohne Warten (script.cpp). EAX endet mit dem FOR-Zähler, EBX–EDX gesichert [B]
        {0x130C0, "Prozesswechsel", process_switch, bs_orig_130C0, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}}, true, 0, nullptr, nullptr, script_covers, true},
        {0x16F60, "YIELD", op_yield, bs_orig_16F60, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}}, true, 0, nullptr, nullptr, script_covers, true},
        {0x15320, "WAIT_LBUTTON_DOWN", op_wait_lbutton_down, bs_orig_15320, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}, {0x86944, 12}}, true, 0, nullptr, nullptr, script_covers, true},
        {0x15390, "WAIT_LBUTTON_UP", op_wait_lbutton_up, bs_orig_15390, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}, {0x86944, 12}}, true, 0, nullptr, nullptr, script_covers, true},
        {0x15400, "WAIT_RBUTTON_DOWN", op_wait_rbutton_down, bs_orig_15400, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}, {0x86944, 12}}, true, 0, nullptr, nullptr, script_covers, true},
        {0x15470, "WAIT_RBUTTON_UP", op_wait_rbutton_up, bs_orig_15470, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}, {0x86944, 12}}, true, 0, nullptr, nullptr, script_covers, true},
        {0x16B50, "WAIT_SAMPLE", op_wait_sample, bs_orig_16B50, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}, {0x86944, 12}}, true, 0, nullptr, nullptr, script_covers, true},
        {0x13BD0, "DEBUG", op_debug, bs_orig_13BD0, {{0xA6830, 0x3C}}, false, 0, script_out<0x13BD0>, nullptr, script_covers, true},
        {0x1BAE0, "SCROLL_TO", op_scroll_to, bs_orig_1BAE0, {{0xA6830, 0x3C}}, false, 0, script_out<0x1BAE0>, nullptr, script_covers, true},
        {0x1BB70, "SCROLL_BY", op_scroll_by, bs_orig_1BB70, {{0xA6830, 0x3C}}, false, 0, script_out<0x1BB70>, nullptr, script_covers, true},
        {0x18270, "SAMPLE_SET_PAN", op_sample_set_pan, bs_orig_18270, {{0xA6830, 0x3C}}, false, 0, script_out<0x18270>, nullptr, script_covers},
        {0x182D0, "SAMPLE_SET_VOL", op_sample_set_vol, bs_orig_182D0, {{0xA6830, 0x3C}}, false, 0, script_out<0x182D0>, nullptr, script_covers},
        {0x17E90, "MUSIC_DUCK", op_music_duck, bs_orig_17E90, {{0xA6830, 0x3C}}, false, 0, script_out<0x17E90>, nullptr, script_covers},
        {0x15860, "FADE_PAL_OPT", op_fade_pal_opt, bs_orig_15860, {{0xA6830, 0x3C}}, false, 0, script_out<0x15860>, nullptr, script_covers},
        {0x17DB0, "MUSIC_START", op_music_start, bs_orig_17DB0, {{0xA6830, 0x3C}}, false, 0, script_out<0x17DB0>, nullptr, script_covers},
        {0x17E50, "MUSIC_STOP", op_music_stop, bs_orig_17E50, {{0xA6830, 0x3C}}, false, 0, script_out<0x17E50>, nullptr, script_covers},
        {0x17ED0, "MUSIC_RESTORE", op_music_restore, bs_orig_17ED0, {{0xA6830, 0x3C}}, false, 0, script_out<0x17ED0>, nullptr, script_covers},
        {0x16F50, "EXAMINE_MENU", op_examine_menu, bs_orig_16F50, {{0xA6830, 0x3C}, {0x9273C, 30 * 0x128}}, true, 0, nullptr, nullptr, script_covers, true},
        // Warten auf den Strahlrücklauf: nur gehakt, damit der Prüfmodus es im zweiten Lauf auslässt;
        // sonst immer Original
        {0x23820, "Rücklauf abwarten", nullptr, bs_orig_23820, {}, false, 0, nullptr, nullptr, [](uint32_t) { return false; }},
        {0x23850, "Rücklauf abwarten 2", nullptr, bs_orig_23850, {}, false, 0, nullptr, nullptr, [](uint32_t) { return false; }},
        // 0x21C30: einziger Aufrufer 0x21B20 sichert alle Register selbst [B]
        {0x21C30, "Füllen", screen_fill, bs_orig_21C30, {}, false, 1, nullptr, screen_fill_range},
        {0x269F0, "Bildschirmausgabe", screen_output, bs_orig_269F0, {}, false, 0, nullptr, screen_output_range},
        {0x22820, "Text zeichnen", draw_text, bs_orig_22820, {}, false, 2, target_image},
        // 0x27540: Aufrufer (0x1A32F, 0x1A818, 0x1B29A, 0x1B428, 0x1B4D0) lesen EAX–EDX nicht [B]
        {0x27540, "Sprite zugeschnitten", blit_opaque_clipped, bs_orig_27540, {}, false, 3, target_image},
    };
    return t;
}

Mode mode() {
    static const Mode m = [] {
        const char *e = std::getenv("BS_ERSATZ");
        const bool check = e && (!std::strcmp(e, "pruefen") || !std::strcmp(e, "selbsttest"));
        const Mode v = !e ? Mode::On : !std::strcmp(e, "aus") ? Mode::Off : check ? Mode::Check : Mode::On;
        log::info("Ersatzfunktionen: %s", v == Mode::On ? "an" : v == Mode::Off ? "aus" : "pruefen");
        if (v == Mode::Check) {
            table();  // vor atexit anlegen, sonst ist sie beim Bericht schon abgebaut
            std::atexit([] {
                for (const Entry &e : table())
                    log::info("Ersatz %s (0x%X): %llu Aufrufe, %llu Abweichungen, %llu dem Original überlassen", e.name,
                              e.id, (unsigned long long)e.calls, (unsigned long long)e.diffs, (unsigned long long)e.passed);
            });
        }
        return v;
    }();
    return m;
}

// BS_ERSATZ_OHNE=26660,27310: diese Funktionen laufen im Original (Fehlersuche).
bool disabled(uint32_t id) {
    static const std::vector<uint32_t> off = [] {
        std::vector<uint32_t> v;
        if (const char *e = std::getenv("BS_ERSATZ_OHNE"))
            for (const char *p = e; *p;) {
                char *end;
                v.push_back(uint32_t(std::strtoul(p, &end, 16)));
                p = *end ? end + 1 : end;
            }
        return v;
    }();
    return std::find(off.begin(), off.end(), id) != off.end();
}

// Prüfmodus: Aufrufe der Bereichsausgabe 0x26660 aus dem Original und aus dem Ersatz (update_area)
// aufzeichnen und vergleichen. Der Ersatz gibt im Prüfmodus nicht selbst aus; das hat das
// Original schon getan.
std::vector<AreaCall> *g_trace_orig = nullptr, *g_trace_mine = nullptr;
bool g_skip_self = false;
bool g_trace_only = false;  // Selbsttest: Ausgaben des Originals nur aufzeichnen, nicht ausführen  // wird 0x26660 selbst geprüft, ist sein erster Haken der eigene Einstieg
bool g_in_original = false;  // Original läuft gerade zum Vergleich: innere Haken nicht ersetzen
bool g_checking = false;     // Ersatz läuft im Prüfmodus nach dem Original

std::vector<Range> ranges(const Entry &e, const Regs &r) {
    std::vector<Range> out;
    for (const Var &v : e.outputs) out.push_back({mem::obj3_lin(v.orig), v.size});
    if (e.dynamic) e.dynamic(r, out);
    return out;
}
std::vector<uint8_t> snapshot(const std::vector<Range> &rs) {
    std::vector<uint8_t> s;
    for (const Range &v : rs) {
        const uint8_t *p = static_cast<const uint8_t *>(mem::ptr(v.lin));
        s.insert(s.end(), p, p + v.size);
    }
    return s;
}
void restore(const std::vector<Range> &rs, const std::vector<uint8_t> &s) {
    size_t i = 0;
    for (const Range &v : rs) std::memcpy(mem::ptr(v.lin), s.data() + i, v.size), i += v.size;
}

uint32_t guest_u32(uint32_t lin) {
    uint32_t v;
    std::memcpy(&v, mem::ptr(lin), 4);
    return v;
}

std::string describe(const Regs &r) {
    char buf[128];
    std::snprintf(buf, sizeof buf, "eax=%08X ebx=%08X ecx=%08X edx=%08X esi=%08X edi=%08X ebp=%08X", r.eax, r.ebx,
                  r.ecx, r.edx, r.esi, r.edi, r.ebp);
    return buf;
}

void check(Entry &e, Regs &r) {
    const auto rs = ranges(e, r);
    const auto before = snapshot(rs);
    const gfx::vga::DacState dac_before = gfx::vga::dac_state();  // Palette liegt auf der Host-Seite
    uint8_t *host = nullptr;
    size_t host_size = 0;
    if (e.host) e.host(r, host, host_size), gfx::vesa::vram_flush();  // Windows: Fensterkopie zuerst
    const std::vector<uint8_t> host_before(host, host + host_size);
    Regs orig = r;
    std::vector<uint32_t> args;
    for (uint32_t i = 0; i < e.stack_args; ++i) args.push_back(stack_arg(int(i)));
    std::vector<AreaCall> trace_orig, trace_mine;
    std::vector<ExtCall> ext;
    g_ext_orig = &ext;
    g_trace_orig = &trace_orig;
    g_skip_self = e.id == 0x26660;
    if (e.hold_timer) bs_timer_hold = 1;
    g_in_original = true;
    call_guest(uint32_t(reinterpret_cast<uintptr_t>(e.orig)), orig, args);
    g_in_original = false;
    g_trace_orig = nullptr;
    g_ext_orig = nullptr;
    const auto after_orig = snapshot(rs);
    const gfx::vga::DacState dac_orig = gfx::vga::dac_state();
    if (host_size) gfx::vesa::vram_flush();
    const std::vector<uint8_t> host_orig(host, host + host_size);
    if (host_size) std::memcpy(host, host_before.data(), host_size), gfx::vesa::vram_reload();
    restore(rs, before);
    if (!(dac_orig == dac_before)) gfx::vga::set_dac_state(dac_before);
    Regs mine = r;
    g_checking = true;
    g_trace_mine = &trace_mine;
    g_ext_mine = &ext, g_ext_pos = 0, g_ext_bad = false;
    e.impl(mine);
    g_ext_mine = nullptr;
    g_trace_mine = nullptr;
    g_checking = false;
    bs_timer_hold = 0;
    const bool ext_differs = g_ext_bad || g_ext_pos != ext.size();
    const bool trace_differs = trace_orig != trace_mine || ext_differs;
    const auto after_mine = snapshot(rs);
    const bool dac_differs = !(gfx::vga::dac_state() == dac_orig);
    if (host_size) gfx::vesa::vram_flush();
    const bool host_differs = host_size && std::memcmp(host, host_orig.data(), host_size) != 0;
    ++e.calls;
    const bool regs_differ = e.compare_regs && std::memcmp(&orig, &mine, sizeof orig) != 0;
    if (regs_differ || dac_differs || host_differs || trace_differs || after_orig != after_mine) {
        if (++e.diffs <= 20) {
            log::warn("Ersatz %s weicht ab, Eingabe %s", e.name, describe(r).c_str());
            log::warn("  Original %s", describe(orig).c_str());
            log::warn("  Ersatz   %s", describe(mine).c_str());
            if (dac_differs) log::warn("  VGA-DAC (Palette) weicht ab");
            if (ext_differs) {
                std::string o;
                char buf[48];
                for (const ExtCall &c : ext) std::snprintf(buf, sizeof buf, " %X(%08X)", c.id, c.in.eax), o += buf;
                log::warn("  externe Aufrufe: Original%s; Ersatz %zu davon passend%s", o.empty() ? " keine" : o.c_str(), g_ext_pos,
                          g_ext_bad ? ", dann abweichend" : "");
            }
            if (trace_differs) {
                auto list = [](const std::vector<AreaCall> &t) {
                    std::string out;
                    char buf[64];
                    for (const AreaCall &c : t)
                        std::snprintf(buf, sizeof buf, " (%d,%d %dx%d%s)", c.x, c.y, c.w, c.h, c.defer ? " sammeln" : ""),
                            out += buf;
                    return out.empty() ? std::string(" keine") : out;
                };
                log::warn("  Ausgaben 0x26660: Original%s", list(trace_orig).c_str());
                log::warn("  Ausgaben 0x26660: Ersatz  %s", list(trace_mine).c_str());
            }
            for (size_t k = 0; host_differs && k < host_size; ++k)
                if (host[k] != host_orig[k]) {
                    log::warn("  Bildspeicher +%zu: Original %02X, Ersatz %02X", k, host_orig[k], host[k]);
                    break;
                }
            size_t i = 0;
            for (const Range &v : rs) {
                for (uint32_t k = 0; k < v.size; ++k)
                    if (after_orig[i + k] != after_mine[i + k]) {
                        log::warn("  [lin %08X +%u] Original %02X, Ersatz %02X (erste Abweichung im Bereich)", v.lin, k,
                                  after_orig[i + k], after_mine[i + k]);
                        break;
                    }
                i += v.size;
            }
        }
    }
    restore(rs, after_orig);  // weiter mit dem Ergebnis des Originals
    if (dac_differs) gfx::vga::set_dac_state(dac_orig);
    if (host_differs) std::memcpy(host, host_orig.data(), host_size), gfx::vesa::vram_reload();
    r = orig;
}

}  // namespace

// Beim Eintritt in die gehakte Funktion liegt die Rücksprungadresse auf dem Gaststack, darüber
// die Stack-Argumente.
uint32_t stack_arg(int n) { return guest_u32(*game::esp_slot() + 4 + 4 * uint32_t(n)); }

bool checking() { return g_checking; }

void set_trace_only(bool on) { g_trace_only = on; }

bool area_effective() { return mem::obj3<uint32_t>(0x868C0) != 0 && mem::obj3<uint8_t>(0xABF02) != 0; }

void record_area(const AreaCall &c) {
    if (g_trace_mine && area_effective()) g_trace_mine->push_back(c);
}

void call_original(uint32_t id, Regs &r) {
    for (Entry &e : table())
        if (e.id == id) {
            const bool was = g_in_original;
            g_in_original = true;  // Haken lassen das Original durch
            call_guest(uint32_t(reinterpret_cast<uintptr_t>(e.orig)), r);
            g_in_original = was;
            return;
        }
}

void external_call(uint32_t id, Regs &r) {
    const ExtDef *x = external(id);
    if (!x) log::fatal("Ersatz: 0x%X ist kein externer Aufruf", id);
    if (g_ext_mine) {
        if (g_ext_pos >= g_ext_mine->size()) return void(g_ext_bad = true);
        const ExtCall &c = (*g_ext_mine)[g_ext_pos++];
        if (c.id != id || c.in.eax != r.eax || c.before != bytes_at(r.eax, x->size)) return void(g_ext_bad = true);
        std::memcpy(mem::ptr(r.eax), c.after.data(), x->size);
        r = c.out;
        return;
    }
    r.eax = x->fn(r.eax, r.edx, r.ebx, r.ecx);
}

uint32_t glue_call(uint32_t id, GlueFn impl, uint32_t a, uint32_t d, uint32_t b, uint32_t c) {
    const ExtDef *x = external(id);
    if (!x || !g_in_original || !g_ext_orig) return impl(a, d, b, c);
    ExtCall call{id, {}, {}, bytes_at(a, x->size), {}};
    call.in.eax = a, call.in.edx = d, call.in.ebx = b, call.in.ecx = c;
    call.out = call.in;
    call.out.eax = g_trace_only ? 0 : impl(a, d, b, c);
    call.after = bytes_at(a, x->size);
    const uint32_t ret = call.out.eax;
    g_ext_orig->push_back(std::move(call));
    return ret;
}

void poll_timer() {
    if (bs_timer_pending) bs_run_timer();
}

bool check_call(uint32_t id, const Regs &r, const std::vector<uint32_t> &stack) {
    for (Entry &e : table()) {
        if (e.id != id) continue;
        // Aufruf nachstellen: Argumente und eine Schein-Rücksprungadresse auf den Gaststack
        uint32_t *slot = game::esp_slot();
        const uint32_t esp0 = *slot;
        uint32_t esp = esp0;
        for (size_t i = stack.size(); i-- > 0;) esp -= 4, std::memcpy(mem::ptr(esp), &stack[i], 4);
        esp -= 4;
        std::memset(mem::ptr(esp), 0, 4);
        *slot = esp;
        const uint64_t diffs = e.diffs;
        Regs copy = r;
        check(e, copy);
        *slot = esp0;
        return e.diffs == diffs;
    }
    return false;
}

void call_guest(uint32_t addr, Regs &r, const std::vector<uint32_t> &args) {
    uint32_t *slot = game::esp_slot();
    const uint32_t esp0 = *slot;
    uint32_t esp = esp0;
    for (size_t i = args.size(); i-- > 0;) {
        esp -= 4;
        std::memcpy(mem::ptr(esp), &args[i], 4);
    }
    *slot = esp;
    bs_call_guest_regs(slot, addr, &r);
    r = bs_call_guest_result;
    if (*slot != esp0) log::fatal("Ersatz: Gaststack nach Aufruf von %08X verschoben (%08X statt %08X)", addr, *slot, esp0);
}

}  // namespace bs::ersatz

// Rückgabe 1: Original überspringen (Register stehen in *r), 0: Original ausführen.
extern "C" uint32_t bs_hook_dispatch(uint32_t id, bs::ersatz::Regs *r) {
    using namespace bs::ersatz;
    if (id == 0x156E0) return bs::start_room::before_load_script(bs::mem::obj3<uint32_t>(0xA6848)), 0;  // BS_RAUM, auch bei BS_ERSATZ=aus
    const Mode m = mode();
    if (m == Mode::Off) return 0;
    // BS_ERSATZ_OHNE=139A0,13BD0: diese Funktionen immer als Original (zum Eingrenzen)
    static const std::vector<uint32_t> without = [] {
        std::vector<uint32_t> v;
        if (const char *e = std::getenv("BS_ERSATZ_OHNE"))
            for (char *p = const_cast<char *>(e); *p;) {
                v.push_back(uint32_t(std::strtoul(p, &p, 16)));
                while (*p == ',' || *p == ' ') ++p;
            }
        return v;
    }();
    if (!without.empty() && std::find(without.begin(), without.end(), id) != without.end()) return 0;
    if (g_in_original) {
        // nur wirksame Aufrufe: ohne Zwischenspeicher oder bei gesperrter Ausgabe (z. B. aus den
        // Kopierroutinen während des Zusammensetzens) kehrt 0x26660 sofort zurück [B]
        if (g_trace_orig && id == 0x26660 && !std::exchange(g_skip_self, false) && area_effective())
        {
            g_trace_orig->push_back({int32_t(r->eax), int32_t(r->edx), int32_t(r->ebx), int32_t(r->ecx), (stack_arg(0) & 1) != 0});
            if (g_trace_only) return 1;  // Register bleiben, RET 4 räumt das Argument ab
        }
        return 0;
    }
    // Ersatz ruft im Prüfmodus Originalcode auf (z. B. COPY_VIRTUAL → 0x24310): innere Haken laufen
    // als Original (gleicher Zustand wie im Originallauf), die Ausgabe 0x26660 hat das Original
    // schon gemacht und wird nur für den Vergleich aufgezeichnet.
    //
    // Füllen 0x21C30 und Streifenausgabe 0x269F0 schreiben nur den Bildschirm (und die VESA-Bank
    // [0xABC78]); der Originallauf hat das schon getan, ein zweites Löschen ohne das ausgelassene
    // Neuzeichnen ließe den Bildschirm schwarz.
    if (g_checking) {
        if (id == 0x21C30 || id == 0x269F0) return 1;
        // Warten auf den Strahlrücklauf (nur Portlesen): einmal genügt, sonst ruckelt das Scrollen
        if (id == 0x23820 || id == 0x23850) return 1;
        if (id != 0x26660) return 0;
        record_area({int32_t(r->eax), int32_t(r->edx), int32_t(r->ebx), int32_t(r->ecx), (stack_arg(0) & 1) != 0});
        return 1;
    }
    static const bool selftest = [] {
        const char *e = std::getenv("BS_ERSATZ");
        return e && !std::strcmp(e, "selbsttest");
    }();
    static bool selftest_done = false, text_done = false, screen_done = false, hit_done = false, set_text_done = false;
    if (selftest && !selftest_done) selftest_done = true, run_selftest();
    if (selftest && !text_done && !g_in_original) text_done = run_text_selftest();
    if (selftest && !screen_done && !g_in_original) screen_done = run_screen_selftest();
    if (selftest && !hit_done && !g_in_original) hit_done = run_hit_selftest();
    if (selftest && !set_text_done && !g_in_original) set_text_done = run_set_text_selftest();
    for (Entry &e : table()) {
        if (e.id != id) continue;
        g_covers_regs = r;
        if (disabled(id) || (e.covers && !e.covers(id))) return ++e.passed, 0;
        if (m == Mode::Check) check(e, *r);
        else e.impl(*r);
        return 1;
    }
    bs::log::fatal("Ersatz: unbekannter Haken 0x%X", id);
}
