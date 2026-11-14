// Ersatz einfacher Skriptbefehle der VM (docs/formats/code.md §2/§3, docs/ersatz.md).
//
// Die Hauptschleife (0x13045, 0x1300E) hat den PC schon hinter den Opcode gesetzt; jeder Befehl
// liest seine Operanden und schiebt [0xA6848] selbst weiter. Beide Aufrufstellen laden danach EAX
// neu, die übrigen Register sichern die Handler [B]; der Ersatz lässt die Register unverändert.
// Fehlerpfade (Stapelüberlauf, NEXT ohne FOR) und das Prozessende bei RETURN ohne GOSUB
// übernimmt das Original (`script_covers`).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ersatz/ersatz.h"
#include "input/mouse.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

// VM-Zustand [B]
constexpr uint32_t kPointX = 0xA6830, kPointY = 0xA6834;
constexpr uint32_t kForReturn = 0xA683C, kForCount = 0xA6840;  // innerste FOR-Schleife
constexpr uint32_t kVars = 0xA6844, kPc = 0xA6848, kBase = 0xA6860, kProcess = 0xA6868;
constexpr uint32_t kFadeLevel = 0xABC52;
constexpr uint32_t kCurSprite = 0xA6864, kSprites = 0xA7310, kSpriteSize = 0x46;  // Sprite-Datensätze
constexpr uint32_t kTicks = 0x8774C;      // Spielzeit in PIT-Takten
constexpr uint32_t kRandSeed = 0x90F14;   // Startwert von rand() (Watcom, 0x55EFB)
constexpr uint32_t kHitKind = 0xABA2A, kHitId = 0xABA2C;  // Ergebnis des Treffertests 0x13170
// Prozessdatensatz [B]
constexpr uint32_t kGosubDepth = 0x20, kGosubStack = 0x24, kForDepth = 0x74, kForReturns = 0x78, kForCounts = 0xCC;
constexpr uint32_t kStackMax = 20;

template <class T>
T rd(uint32_t lin) {
    T v;
    std::memcpy(&v, mem::ptr(lin), sizeof v);
    return v;
}
template <class T>
void wr(uint32_t lin, T v) {
    std::memcpy(mem::ptr(lin), &v, sizeof v);
}
uint32_t &g(uint32_t a) { return mem::obj3<uint32_t>(a); }
int32_t &point_x() { return mem::obj3<int32_t>(kPointX); }
int32_t &point_y() { return mem::obj3<int32_t>(kPointY); }

// Operanden am PC lesen und weiterrücken
template <class T>
T take() {
    const T v = rd<T>(g(kPc));
    g(kPc) += sizeof(T);
    return v;
}
uint32_t var_addr(uint16_t n) { return g(kVars) + 4u * n; }
uint32_t proc() { return g(kProcess); }
uint32_t pfield(uint32_t off) { return rd<uint32_t>(proc() + off); }

uint32_t sprite(uint8_t n) { return mem::obj3_lin(kSprites) + kSpriteSize * n; }
uint32_t cur_sprite() { return g(kCurSprite); }

// 0x13140: Zufall(n) = rand() % n (vorzeichenbehaftet), 0 bei n = 0. rand(): lineare Kongruenz,
// Ergebnis Bits 16–30 [B].
int32_t script_random(int32_t n) {
    if (n == 0) return 0;
    uint32_t &seed = g(kRandSeed);
    seed = seed * 0x41C64E6Du + 0x3039u;
    const int32_t v = int32_t(seed >> 16 & 0x7FFF);
    return n == -1 ? 0 : v % n;
}

// Bedingter Sprung: Bedingung erfüllt → PC = Basis + Ziel, sonst Ziel überspringen
void branch(bool taken) {
    if (taken) g(kPc) = g(kBase) + rd<uint32_t>(g(kPc));
    else g(kPc) += 4;
}

// Prozesswechsel [B] (0x130C0, Schleife in YIELD 0x16FD3): Vom Prozess p0 an die Ringliste entlang;
// der erste, dessen Wartezeit abgelaufen ist (Zeit − Wartebeginn ≥ Dauer, vorzeichenlos), läuft
// weiter. Hat er eine Wartefunktion (+0x124, Code der Engine), ruft das Original sie auf und sucht
// weiter; ist nach einer Runde keiner bereit, wartet es aktiv. Beides bleibt beim Original:
// Rückgabe 0. `unlinked` gilt als schon ausgehängt, `ready` als bereit (Wartezeit 0 ab jetzt).
constexpr uint32_t kWaitStart = 0x0C, kWaitTicks = 0x10, kSavedX = 0x14, kSavedY = 0x18, kSavedPc = 0x1C;
constexpr uint32_t kSavedSprite = 0x120, kWaitFn = 0x124;
uint32_t ready_process(uint32_t p0, uint32_t unlinked = 0, uint32_t ready = 0) {
    const uint32_t now = g(kTicks);
    uint32_t p = p0;
    for (int i = 0; i < 64; ++i) {  // höchstens 30 Prozesse
        if (p == ready || now - rd<uint32_t>(p + kWaitStart) >= rd<uint32_t>(p + kWaitTicks))
            return rd<uint32_t>(p + kWaitFn) ? 0 : p;
        p = rd<uint32_t>(p + 4);
        if (p == unlinked) p = rd<uint32_t>(p + 4);
        if (p == p0) return 0;
    }
    return 0;
}
// Zustand des laufenden Prozesses in seinen Datensatz sichern (Anfang von YIELD)
void suspend_process() {
    const uint32_t p = proc();
    wr<uint32_t>(p + kSavedSprite, cur_sprite());
    wr<int32_t>(p + kSavedX, point_x());
    wr<int32_t>(p + kSavedY, point_y());
    wr<uint32_t>(p + kSavedPc, g(kPc));
    wr<uint32_t>(p + kForReturns + 4 * pfield(kForDepth), g(kForReturn));
    wr<uint32_t>(p + kForCounts + 4 * pfield(kForDepth), g(kForCount));
}
// Prozess p wird der laufende: Zustand aus dem Datensatz laden (0x130F8). EAX endet mit dem
// FOR-Zähler.
void resume_process(uint32_t p, Regs &r) {
    g(kProcess) = p;
    g(kCurSprite) = rd<uint32_t>(p + kSavedSprite);
    point_x() = rd<int32_t>(p + kSavedX);
    point_y() = rd<int32_t>(p + kSavedY);
    g(kPc) = rd<uint32_t>(p + kSavedPc);
    const uint32_t d = rd<uint32_t>(p + kForDepth);
    g(kForReturn) = rd<uint32_t>(p + kForReturns + 4 * d);
    r.eax = g(kForCount) = rd<uint32_t>(p + kForCounts + 4 * d);
}
// Laufenden Prozess aushängen und freigeben; der nächste wird der laufende (Prozessende)
void unlink_current() {
    const uint32_t cur = proc(), prev = rd<uint32_t>(cur), next = rd<uint32_t>(cur + 4);
    wr<uint32_t>(prev + 4, next);
    wr<uint32_t>(next, prev);
    g(kProcess) = next;
    wr<uint32_t>(cur + 4, g(0xA684C));
    g(0xA684C) = cur;
}
uint32_t next_process() { return rd<uint32_t>(proc() + 4); }
uint32_t mouse_buttons() {
    uint32_t buttons;
    int x, y;
    input::mouse::state(buttons, x, y);
    return buttons & 7;
}

}  // namespace

// 0x02 ADD_VAR v d
void op_add_var(Regs &) {
    const uint32_t a = var_addr(take<uint16_t>());
    wr<uint32_t>(a, rd<uint32_t>(a) + take<uint32_t>());
}
// 0x03 MOVE_POINT d d
void op_move_point(Regs &) {
    point_x() += take<int32_t>();
    point_y() += take<int32_t>();
}
// 0x06/0x34/0x36 IF_VAR_EQ/GT/LT v d j (GT/LT vorzeichenbehaftet)
void op_if_var_eq(Regs &) {
    const int32_t v = rd<int32_t>(var_addr(take<uint16_t>()));
    branch(v == take<int32_t>());
}
void op_if_var_gt(Regs &) {
    const int32_t v = rd<int32_t>(var_addr(take<uint16_t>()));
    branch(v > take<int32_t>());
}
void op_if_var_lt(Regs &) {
    const int32_t v = rd<int32_t>(var_addr(take<uint16_t>()));
    branch(v < take<int32_t>());
}
// 0x0A RETURN: aus GOSUB zurück. Ohne GOSUB endet der Prozess: der einzige → Skript endet
// (PC = Endmarke), sonst aushängen und zum nächsten bereiten wechseln (script_covers).
void op_return(Regs &r) {
    const uint32_t cur = proc();
    if (pfield(kGosubDepth) == 0) {
        if (rd<uint32_t>(cur) == cur) {
            wr<uint32_t>(cur + 4, g(0xA684C));
            g(0xA684C) = cur;
            g(kPc) = mem::obj3_lin(0x86824);
            return;
        }
        unlink_current();
        resume_process(ready_process(proc()), r);
        return;
    }
    const uint32_t d = pfield(kGosubDepth) - 1;
    wr<uint32_t>(proc() + kGosubDepth, d);
    g(kPc) = pfield(kGosubStack + 4 * d);
}
// 0x0B SET_FADE_LEVEL v
void op_set_fade_level(Regs &) {
    const int32_t v = rd<int32_t>(var_addr(take<uint16_t>()));
    mem::obj3<uint8_t>(kFadeLevel) = uint8_t((v >> 2) & 63);
}
// 0x0C FOR u: äußere Schleife auf den Prozessstapel, innere in die globalen Zellen
void op_for(Regs &) {
    const uint32_t d = pfield(kForDepth);
    wr<uint32_t>(proc() + kForReturns + 4 * d, g(kForReturn));
    wr<uint32_t>(proc() + kForDepth, d + 1);
    wr<uint32_t>(proc() + kForCounts + 4 * d, g(kForCount));
    g(kForCount) = take<uint32_t>();
    g(kForReturn) = g(kPc);
}
// 0x0D GOSUB j
void op_gosub(Regs &) {
    const uint32_t d = pfield(kGosubDepth);
    wr<uint32_t>(proc() + kGosubDepth, d + 1);
    wr<uint32_t>(proc() + kGosubStack + 4 * d, g(kPc) + 4);
    g(kPc) = g(kBase) + rd<uint32_t>(g(kPc));
}
// 0x0E GOTO j
void op_goto(Regs &) { g(kPc) = g(kBase) + rd<uint32_t>(g(kPc)); }
// 0x18 NEXT: Zähler − 1; ≠ 0 → zurück, sonst äußere Schleife wiederherstellen
void op_next(Regs &) {
    if (--g(kForCount) != 0) {
        g(kPc) = g(kForReturn);
        return;
    }
    const uint32_t d = pfield(kForDepth) - 1;
    wr<uint32_t>(proc() + kForDepth, d);
    g(kForReturn) = pfield(kForReturns + 4 * d);
    g(kForCount) = pfield(kForCounts + 4 * d);
}
// 0x35 BREAK: Zähler = 1, das nächste NEXT beendet die Schleife
void op_break(Regs &) { g(kForCount) = 1; }
// 0x29 SET_VAR d v (Wert zuerst)
void op_set_var(Regs &) {
    const uint32_t v = take<uint32_t>();
    wr<uint32_t>(var_addr(take<uint16_t>()), v);
}
// 0x2B/0x2C SET_POINT d d
void op_set_point(Regs &) {
    point_x() = take<int32_t>();
    point_y() = take<int32_t>();
}
// 0x33 COPY_VAR v v: var2 = var1
void op_copy_var(Regs &) {
    const uint32_t from = var_addr(take<uint16_t>());
    wr<uint32_t>(var_addr(take<uint16_t>()), rd<uint32_t>(from));
}
// 0x3B GET_POINT v v
void op_get_point(Regs &) {
    wr<int32_t>(var_addr(take<uint16_t>()), point_x());
    wr<int32_t>(var_addr(take<uint16_t>()), point_y());
}

// 0x04/0x05 IF_AREA/IF_OBJECT b j: Treffertest am Punkt, Art 2 = Maskenbereich, 1 = Objekt.
// Ohne Treffer der richtigen Art 5 Byte weiter, sonst Nummer vergleichen und springen.
static void if_hit(uint16_t kind) {
    Regs h{};
    h.eax = uint32_t(point_x()), h.edx = uint32_t(point_y());
    hit_test(h);
    if (mem::obj3<uint16_t>(kHitKind) != kind) {
        g(kPc) += 5;
        return;
    }
    const uint8_t want = take<uint8_t>();
    branch(want == mem::obj3<uint16_t>(kHitId));
}
void op_if_area(Regs &) { if_hit(2); }
void op_if_object(Regs &) { if_hit(1); }
// 0x1C SET_ACTUAL_SPRITE S (nur belegte Sprites, +0x38 Bild ≠ 0)
void op_set_actual_sprite(Regs &) { g(kCurSprite) = sprite(take<uint8_t>()); }
// 0x24 SET_SPRITE_EBENE b: Priorität des aktuellen Sprites, Bit 1 von +0x42 löschen
void op_set_sprite_ebene(Regs &) {
    wr<uint16_t>(cur_sprite() + 0x36, take<uint8_t>());
    wr<uint8_t>(cur_sprite() + 0x42, rd<uint8_t>(cur_sprite() + 0x42) & 0xFD);
}
// 0x26 POINT_FROM_SPRITE S: Punkt = Lage + Bezugspunkt des Bildes (Bild-Kopf −8/−6); leer → (0, 0)
void op_point_from_sprite(Regs &) {
    const uint32_t s = sprite(take<uint8_t>());
    if (rd<uint32_t>(s) == 0) {
        point_x() = 0, point_y() = 0;
        return;
    }
    const uint32_t pic = rd<uint32_t>(s + 0x38);
    point_x() = rd<int32_t>(s + 0x0E) + rd<int16_t>(pic - 8);
    point_y() = rd<int32_t>(s + 0x12) + rd<int16_t>(pic - 6);
}
// 0x4D SET_SPRITE_TEXT: Punkt = (x + w/2, y + h − 32) des aktuellen Sprites
void op_set_sprite_text(Regs &) {
    const uint32_t s = cur_sprite();
    point_x() = rd<int32_t>(s + 0x26) / 2 + rd<int32_t>(s + 0x0E);
    point_y() = rd<int32_t>(s + 0x12) + rd<int32_t>(s + 0x2A) - 0x20;
}
// 0x45/0x46 SPRITE_FLAG1_ON/OFF S (+0x42 Bit 0), 0x49/0x4A SPRITE_FULLRECT_ON/OFF S (+0x0D Bit 6)
static void sprite_bit(uint32_t off, uint8_t set, uint8_t keep) {
    const uint32_t a = sprite(take<uint8_t>()) + off;
    wr<uint8_t>(a, uint8_t((rd<uint8_t>(a) & keep) | set));
}
void op_sprite_flag1_on(Regs &) { sprite_bit(0x42, 0x01, 0xFF); }
void op_sprite_flag1_off(Regs &) { sprite_bit(0x42, 0x00, 0xFE); }
void op_sprite_fullrect_on(Regs &) { sprite_bit(0x0D, 0x40, 0xFF); }
void op_sprite_fullrect_off(Regs &) { sprite_bit(0x0D, 0x00, 0xBF); }
// 0x2E WAIT u: Wartebeginn = jetzt, Dauer = u · 1193 Takte
void op_wait(Regs &) {
    wr<uint32_t>(proc() + 0x0C, g(kTicks));
    wr<uint32_t>(proc() + 0x10, take<uint32_t>() * 0x4A9u);
}
// 0x2F WAIT_RANDOM a b: Dauer = (Zufall(a − b) + b) · 1193
void op_wait_random(Regs &) {
    wr<uint32_t>(proc() + 0x0C, g(kTicks));
    const int32_t a = take<int32_t>(), b = take<int32_t>();
    wr<uint32_t>(proc() + 0x10, uint32_t(script_random(int32_t(uint32_t(a) - uint32_t(b))) + b) * 0x4A9u);
}
// 0x58 RANDOM u v: var = Zufall(u)
void op_random(Regs &) {
    const int32_t r = script_random(take<int32_t>());
    wr<int32_t>(var_addr(take<uint16_t>()), r);
}

// 0x28E80: Maus lesen (int 33h 03h). Tasten & 7 → [0x86944], x/8 → [0x86948], y/8 → [0x8694C];
// EAX endet mit y/8, EBX/EDX gesichert [B].
void mouse_read(Regs &r) {
    uint32_t buttons;
    int x, y;
    input::mouse::state(buttons, x, y);
    mem::obj3<uint32_t>(0x86944) = buttons & 7;
    mem::obj3<uint32_t>(0x86948) = uint32_t(uint16_t(x)) >> 3;
    mem::obj3<uint32_t>(0x8694C) = uint32_t(uint16_t(y)) >> 3;
    r.eax = uint32_t(uint16_t(y)) >> 3;
}
// 0x40 POINT_FROM_MOUSE: Punkt = Maus + Scroll
void op_point_from_mouse(Regs &) {
    Regs m{};
    mouse_read(m);
    point_x() = mem::obj3<int32_t>(0x86948) + mem::obj3<int32_t>(0xABCA8);
    point_y() = mem::obj3<int32_t>(0x8694C) + mem::obj3<int32_t>(0xABCA0);
}
// 0x1B DEL_SPRITE S: belegtes Sprite aus der Liste nehmen (+0 vorheriges, +4 nächstes), alten
// Bereich (+0x1E/+0x22, Größe +0x2E/+0x32) ausgeben (0x23980), Bild, Flags und Bit 6 von +0x0D
// löschen; war es das aktuelle, wird [0xA6F6C] aktuell. Im Prüfmodus hat das Original die
// Ausgabe schon erledigt.
void op_del_sprite(Regs &) {
    const uint32_t s = sprite(take<uint8_t>());
    if (rd<uint32_t>(s) == 0) return;
    g(0xA6870) = 1;
    const uint32_t prev = rd<uint32_t>(s), next = rd<uint32_t>(s + 4);
    wr<uint32_t>(prev + 4, next);
    wr<uint32_t>(next, prev);
    update_area(rd<int32_t>(s + 0x1E), rd<int32_t>(s + 0x22), rd<int32_t>(s + 0x2E), rd<int32_t>(s + 0x32), false);
    wr<uint32_t>(s, 0);
    wr<uint32_t>(s + 0x38, 0);
    wr<uint16_t>(s + 0x42, 0);
    wr<uint8_t>(s + 0x0D, rd<uint8_t>(s + 0x0D) & 0xBF);
    if (s == cur_sprite()) g(kCurSprite) = g(0xA6F6C);
}

// Prozesse: Ringliste (+0 vorheriger, +4 nächster), freie Datensätze einfach verkettet über +4 ab
// [0xA684C] [B].
constexpr uint32_t kFreeList = 0xA684C;

// 0x01 START_PROCESS j P: freien Datensatz hinter dem laufenden einhängen, Start bei j, übernimmt
// Punkt und aktuelles Sprite, Wartezeit 0
void op_start_process(Regs &) {
    const uint32_t p = g(kFreeList), cur = proc();
    g(kFreeList) = rd<uint32_t>(p + 4);
    wr<uint32_t>(p, cur);
    wr<uint32_t>(p + 4, rd<uint32_t>(cur + 4));
    wr<uint32_t>(cur + 4, p);
    wr<uint32_t>(rd<uint32_t>(p + 4), p);
    wr<uint32_t>(p + 0x1C, g(kBase) + take<uint32_t>());
    wr<uint32_t>(p + 0x08, take<uint8_t>());
    wr<uint32_t>(p + 0x10, 0);
    wr<uint32_t>(p + 0x0C, g(kTicks));
    wr<int32_t>(p + 0x14, point_x());
    wr<uint32_t>(p + 0x20, 0);
    wr<uint32_t>(p + 0x74, 0);
    wr<int32_t>(p + 0x18, point_y());
    wr<uint32_t>(p + 0x124, 0);
    wr<uint32_t>(p + 0x120, cur_sprite());
}

// 0x0F KILL_PROCESS P: einen anderen Prozess mit Nummer P aushängen und freigeben. Der eigene ist
// der einzige → Skript endet (PC = Endmarke); mit weiteren Prozessen aushängen und zum nächsten
// bereiten wechseln (script_covers).
void op_kill_process(Regs &r) {
    const uint32_t n = take<uint8_t>(), cur = proc();
    if (n == pfield(0x08)) {
        if (rd<uint32_t>(cur) != cur) {
            unlink_current();
            resume_process(ready_process(proc()), r);
            return;
        }
        wr<uint32_t>(cur + 4, g(kFreeList));
        g(kFreeList) = cur;
        g(kPc) = mem::obj3_lin(0x86824);
        return;
    }
    uint32_t p = rd<uint32_t>(cur + 4);
    while (rd<uint32_t>(p + 0x08) != n && p != cur) p = rd<uint32_t>(p + 4);
    if (p == cur) return;
    const uint32_t prev = rd<uint32_t>(p), next = rd<uint32_t>(p + 4);
    wr<uint32_t>(prev + 4, next);
    wr<uint32_t>(next, prev);
    wr<uint32_t>(p + 4, g(kFreeList));
    g(kFreeList) = p;
}

// 0x130C0 Prozesswechsel ab dem laufenden Prozess (nach dem Aushängen eines Prozesses)
void process_switch(Regs &r) {
    resume_process(ready_process(proc()), r);
    poll_timer();
}
// 0x30 YIELD: Zustand sichern, ab dem nächsten Prozess weiter. EXAMINE_MENU (0x16F50) setzt vorher
// nur die Wartefunktion 0x17020 und läuft in denselben Code.
void op_yield(Regs &r) {
    suspend_process();
    resume_process(ready_process(next_process()), r);
    poll_timer();
}
// 0x2D EXAMINE_MENU: Wartefunktion 0x17020 (Auswahlmenü) setzen, dann wie YIELD
extern "C" uint8_t bs_orig_17020[];
static uint32_t examine_fn() { return uint32_t(reinterpret_cast<uintptr_t>(bs_orig_17020)); }
void op_examine_menu(Regs &r) {
    wr<uint32_t>(proc() + kWaitFn, examine_fn());
    op_yield(r);
}
static bool examine_menu_ok() {
    const uint32_t old = rd<uint32_t>(proc() + kWaitFn);
    wr<uint32_t>(proc() + kWaitFn, examine_fn());
    const bool ok = ready_process(next_process()) != 0;
    wr<uint32_t>(proc() + kWaitFn, old);
    return ok;
}
// 0x09 DEBUG u: Unterbefehle (docs/formats/code.md §3.1). Ersetzt: 0x00/0x0C nichts, 0x02 WALK_TO
// (Wartefunktion 0x1C600 setzen und abgeben wie YIELD), 0x06 TEXT_CLEAR (Textsprite 0xAB958 aus
// der Liste nehmen und seinen Bereich ausgeben wie 0x23980, Zeilen 0xA0DD4 leeren, [0xAB990] = 0),
// 0x08 SCROLL_FOLLOW (Punkt näher als 200/300 bzw. 140/238 am Rand der Ansicht: Schritt ±256 bzw.
// ±128 in 1/256, Rest in [0xABA30]/[0xABA32], Merker [0xABC5F]/[0xABC57] für die weitere Grenze;
// scrollen über 0x23DA0, das beim Original bleibt),
// 0x1A SUE_POS_STORE (Sues Lage [0xA6F78]/[0xA6F84] >> 8 nach 0x949EC/0x949EE, [0xABA2E] = 0).
// Alles andere, WALK_TO ohne bereiten Prozess und Fehler übernimmt das Original.
// Wartefunktionen stehen als Adresse des rekompilierten Codes im Datensatz (Fixup), nicht als 0x1C600
extern "C" uint8_t bs_orig_23DA0[], bs_orig_1C600[];
constexpr uint32_t kTextSprite = 0xAB958;
static uint32_t walk_fn() { return uint32_t(reinterpret_cast<uintptr_t>(bs_orig_1C600)); }
static int32_t follow_step(int32_t d, int32_t lo, int32_t hi, int32_t size, int32_t step, uint8_t &held) {
    if (d < lo || (d < hi && held)) return held = 1, -step;
    if (d > size - lo || (d > size - hi && held)) return held = 1, step;
    return held = 0, 0;
}
// 0x07 TEXT_SHOW: Zeilen 0xA0DD4 (5 bis 0) mit der Schrift 0xA1054 auf die Ansichtsbreite kürzen
// (0x22210), ins Textbild [0xA6F8C] zeichnen (gelöscht, Breite = längste Zeile, Höhe = Zeilen ·
// Zeilenhöhe) und als Textsprite 0xAB958 (Priorität 0xFE) über dem Punkt einsortieren, im Bild
// gehalten. Jede Zeile mittig über dem Punkt, im Textbild gehalten.
constexpr uint32_t kTextFont = 0xA1054, kTextLines = 0xA0DD4;
static void text_remove() {
    const uint32_t s = mem::obj3_lin(kTextSprite), prev = rd<uint32_t>(s), next = rd<uint32_t>(s + 4);
    wr<uint32_t>(prev + 4, next);
    wr<uint32_t>(next, prev);
    update_area(rd<int32_t>(s + 0x1E), rd<int32_t>(s + 0x22), rd<int32_t>(s + 0x2E), rd<int32_t>(s + 0x32), false);
    wr<uint32_t>(s, 0);
}
static void text_show() {
    const uint32_t font = mem::obj3_lin(kTextFont);
    mem::obj3<uint8_t>(0xABC51) = 1;
    uint32_t w[6], maxw = 0;
    uint8_t lines = 0;
    for (int i = 5; i >= 0; --i) {
        w[i] = fit_text(mem::obj3_lin(kTextLines) + 0x64u * uint32_t(i), font,
                        int32_t(g(0xABCAC)) - int32_t(g(0xABCA4)), true);
        if (w[i] > maxw) maxw = w[i];
        if (w[i]) ++lines;
    }
    if (maxw == 0) return;
    if (g(0xAB990)) text_remove();
    const uint32_t bm = g(0xA6F8C), lh = g(0xA105C);
    std::memset(mem::ptr(bm + 6), 0, uint32_t(lines) * maxw * lh);
    wr<uint16_t>(bm, uint16_t(maxw));
    wr<uint16_t>(bm + 2, uint16_t(lines * lh));
    mem::obj3<uint16_t>(0xAB98E) = 0xFE, mem::obj3<uint16_t>(0xAB964) = 1;
    g(0xAB990) = bm;
    const int32_t bw = int16_t(rd<uint16_t>(bm)), bh = int16_t(rd<uint16_t>(bm + 2));
    g(0xAB97E) = uint32_t(bw), g(0xAB982) = uint32_t(bh);
    int32_t x = int32_t(g(0xA6830)) - int32_t(maxw >> 1), y = int32_t(g(0xA6834)) + 0x20;
    if (x < int32_t(g(0xABCA4))) x = int32_t(g(0xABCA4));
    if (y < int32_t(g(0xABC98))) y = int32_t(g(0xABC98));
    if (bw + x > int32_t(g(0xABCAC))) x = int32_t(g(0xABCAC)) - bw;
    if (bh + y > int32_t(g(0xABC9C))) y = int32_t(g(0xABC9C)) - bh;
    g(0xAB966) = uint32_t(x), g(0xAB96A) = uint32_t(y);
    uint32_t ty = g(0xA1064);
    for (int i = 5; i >= 0; --i) {
        const uint32_t str = mem::obj3_lin(kTextLines) + 0x64u * uint32_t(i);
        if (rd<uint8_t>(str) == 0) continue;
        int32_t tx = int32_t(g(0xA6830)) - int32_t(w[i] >> 1) - x;
        if (tx < 0) tx = 0;
        if (w[i] + uint32_t(tx) > uint32_t(bw)) tx = bw - int32_t(w[i]);
        // wie 0x22760: Ausgabe gesperrt, Ziel = Textbild
        uint8_t &out = mem::obj3<uint8_t>(0xABF02);
        const uint8_t old_out = out;
        const uint32_t old_target = g(0x868BC);
        out = 0, g(0x868BC) = bm;
        draw_text_at(tx, ty, str, font, 0, 0);
        g(0x868BC) = old_target, out = old_out;
        ty += g(0xA105C);
    }
    insert_sprite(mem::obj3_lin(kTextSprite));
}
static bool text_show_ok() {
    if (g(0xA6F8C) == 0 || rd<uint32_t>(mem::obj3_lin(kTextFont)) > 1) return false;
    return g(0xAB990) == 0 || rd<uint32_t>(mem::obj3_lin(kTextSprite)) != 0;
}

static void scroll_follow(Regs &r) {
    if (mem::obj3<uint8_t>(0xABC51)) return;
    uint8_t &hx = mem::obj3<uint8_t>(0xABC5F), &hy = mem::obj3<uint8_t>(0xABC57);
    const int32_t vx = int32_t(g(0xABCC8)), vy = int32_t(g(0xABC84));
    const int32_t dx = follow_step(int32_t(g(0xA6830)) - vx, 200, 300, int32_t(g(0xABC90)), 256, hx);
    const int32_t dy = follow_step(int32_t(g(0xA6834)) - vy, 140, 238, int32_t(g(0xABC94)), 128, hy);
    auto advance = [](uint32_t a, int32_t d) {
        const int16_t v = int16_t(mem::obj3<uint16_t>(a) + d);
        mem::obj3<uint16_t>(a) = uint16_t(int16_t(v % 256));
        return int32_t(v) / 256;
    };
    const int32_t sx = advance(0xABA30, dx), sy = advance(0xABA32, dy);
    Regs v{};
    v.eax = uint32_t(vx + sx), v.edx = uint32_t(vy + sy), v.ecx = uint32_t(vx), v.ebx = uint32_t(vy);
    call_guest(uint32_t(reinterpret_cast<uintptr_t>(bs_orig_23DA0)), v);
    r.eax = v.eax;
    if (int32_t(g(0xABCC8)) == vx && sx != 0) hx = 0;
    if (int32_t(g(0xABC84)) == vy && sy != 0) hy = 0;
}
void op_debug(Regs &r) {
    const uint8_t sub = take<uint8_t>();
    if (sub == 0x02) {
        wr<uint32_t>(proc() + kWaitFn, walk_fn());
        return op_yield(r);
    }
    if (sub == 0x06) {
        if (g(0xAB990) == 0) return;
        mem::obj3<uint8_t>(0xABC51) = 0;
        const uint32_t s = mem::obj3_lin(kTextSprite), prev = rd<uint32_t>(s), next = rd<uint32_t>(s + 4);
        wr<uint32_t>(prev + 4, next);
        wr<uint32_t>(next, prev);
        update_area(rd<int32_t>(s + 0x1E), rd<int32_t>(s + 0x22), rd<int32_t>(s + 0x2E), rd<int32_t>(s + 0x32), false);
        wr<uint32_t>(s, 0);
        for (uint32_t k = 0; k < 6; ++k) mem::obj3<uint8_t>(0xA0DD4 + 0x64 * k) = 0;
        g(0xAB990) = 0;
        return;
    }
    if (sub == 0x07) return text_show();
    if (sub == 0x08) return scroll_follow(r);
    if (sub == 0x1A) {
        mem::obj3<uint16_t>(0x949EC) = uint16_t(int32_t(g(0xA6F78)) >> 8);
        mem::obj3<uint16_t>(0xABA2E) = 0;
        mem::obj3<uint16_t>(0x949EE) = uint16_t(int32_t(g(0xA6F84)) >> 8);
    }
}
// 0x6A SCROLL_TO x y / 0x6B SCROLL_BY dx dy (je s32): Merker und Rest des Mitscrollens löschen,
// an (x, y) bzw. um (dx, dy) scrollen (0x23DA0 als Original). Wird gerade Text angezeigt
// ([0xABC51]), den Befehl in 50 ms wiederholen (Wartezeit 50 · 1193180 / 1000 Takte) und abgeben.
constexpr uint32_t kScrollRetryTicks = 50u * 0x1234DCu / 1000u;
static void scroll_wait_fields(uint32_t p) {
    wr<uint32_t>(p + kWaitStart, g(kTicks));
    wr<uint32_t>(p + kWaitTicks, kScrollRetryTicks);
}
static void scroll_cmd(Regs &r, bool relative) {
    if (mem::obj3<uint8_t>(0xABC51)) {
        g(kPc) -= 1;
        scroll_wait_fields(proc());
        return op_yield(r);
    }
    mem::obj3<uint8_t>(0xABC5F) = 0, mem::obj3<uint8_t>(0xABC57) = 0;
    mem::obj3<uint16_t>(0xABA30) = 0, mem::obj3<uint16_t>(0xABA32) = 0;
    const uint32_t pc = g(kPc);
    Regs v{};
    v.eax = rd<uint32_t>(pc) + (relative ? g(0xABCC8) : 0);
    v.edx = rd<uint32_t>(pc + 4) + (relative ? g(0xABC84) : 0);
    call_guest(uint32_t(reinterpret_cast<uintptr_t>(bs_orig_23DA0)), v);
    r.eax = v.eax;
    g(kPc) += 8;
}
void op_scroll_to(Regs &r) { scroll_cmd(r, false); }
void op_scroll_by(Regs &r) { scroll_cmd(r, true); }
static bool scroll_cmd_ok() {
    if (mem::obj3<uint8_t>(0xABC51) == 0) return true;
    const uint32_t p = proc(), a = rd<uint32_t>(p + kWaitStart), b = rd<uint32_t>(p + kWaitTicks);
    scroll_wait_fields(p);
    const bool ok = ready_process(next_process()) != 0;
    wr<uint32_t>(p + kWaitStart, a), wr<uint32_t>(p + kWaitTicks, b);
    return ok;
}
// Was Scrollen über 0x23DA0 verändert: Rest und Merker, Ansicht (ohne 0xABCC4), [0xABC80] und die
// Sprite-Tabelle (0x23DA0 verschiebt dort relativ, z. B. Sprite 0 +0x0E/+0x1E). Ohne [0xABC80] und
// die Sprites lief es im Prüfmodus doppelt und verschob das Bild ein zweites Mal.
static void view_ranges(std::vector<std::pair<uint32_t, uint32_t>> &out) {
    for (auto [a, n] : {std::pair<uint32_t, uint32_t>{0xABA30, 4}, {0xABC57, 1}, {0xABC5F, 1}, {0x86918, 4},
                        {0xABC80, 4}, {0xABC84, 0x40}, {0xABCC8, 4}, {0xABEF6, 0xC}})
        out.push_back({mem::obj3_lin(a), n});
    out.push_back({mem::obj3_lin(kSprites), kSpriteSize * 256});
}
static void scroll_ranges(std::vector<std::pair<uint32_t, uint32_t>> &out) {
    view_ranges(out);
    out.push_back({mem::obj3_lin(0x9273C), 30 * 0x128});
}

static bool debug_ok() {
    switch (rd<uint8_t>(g(kPc))) {
        case 0x00: case 0x0C: case 0x08: case 0x1A: return true;
        case 0x02: {
            const uint32_t old = rd<uint32_t>(proc() + kWaitFn);
            wr<uint32_t>(proc() + kWaitFn, walk_fn());
            const bool ok = ready_process(next_process()) != 0;
            wr<uint32_t>(proc() + kWaitFn, old);
            return ok;
        }
        case 0x06:
            return g(0xA6F8C) != 0 && (g(0xAB990) == 0 || rd<uint32_t>(mem::obj3_lin(kTextSprite)) != 0);
        case 0x07: return text_show_ok();
        default: return false;
    }
}

// Befehl später wiederholen: PC zurück auf den Opcode, Wartezeit 0 ab jetzt, abgeben
static void retry_later(Regs &r) {
    g(kPc) -= 1;
    wr<uint32_t>(proc() + kWaitStart, g(kTicks));
    wr<uint32_t>(proc() + kWaitTicks, 0);
    op_yield(r);
}
// 0x12–0x15 WAIT_LBUTTON_DOWN/UP, WAIT_RBUTTON_DOWN/UP: Maus lesen; ist die Taste (Bit mask von
// [0x86944]) nicht im gewünschten Zustand oder [0xABC50] gesetzt, den Befehl später wiederholen
static void wait_button(Regs &r, uint32_t mask, bool down) {
    if (mem::obj3<uint8_t>(0xABC50) == 0) {
        mouse_read(r);
        if (((g(0x86944) & mask) != 0) == down) return;
    }
    retry_later(r);
}
void op_wait_lbutton_down(Regs &r) { wait_button(r, 1, true); }
void op_wait_lbutton_up(Regs &r) { wait_button(r, 1, false); }
void op_wait_rbutton_down(Regs &r) { wait_button(r, 2, true); }
void op_wait_rbutton_up(Regs &r) { wait_button(r, 2, false); }
static bool wait_button_ok(uint32_t mask, bool down) {
    if (mem::obj3<uint8_t>(0xABC50) == 0 && ((mouse_buttons() & mask) != 0) == down) return true;
    return ready_process(next_process(), 0, proc()) != 0;
}
// 0x4E WAIT_SAMPLE n: ohne Maustaste (mit Taste wartet das Original auf das Loslassen) weiter, wenn
// [0xA6F94] Bit 2 gesetzt, [0x85C89] = 0 oder die Spieldauer des Slots (+0x19 seit +0x15) um ist;
// sonst später wiederholen
static bool wait_sample_done(uint32_t &elapsed) {
    if ((mem::obj3<uint8_t>(0xA6F94) & 4) || mem::obj3<uint8_t>(0x85C89) == 0) return true;
    const uint32_t s = mem::obj3_lin(0xA447C) + 0x1Du * rd<uint16_t>(g(kPc));
    elapsed = g(kTicks) - rd<uint32_t>(s + 0x15);
    return elapsed >= rd<uint32_t>(s + 0x19);
}
void op_wait_sample(Regs &r) {
    mouse_read(r);
    if (wait_sample_done(r.eax)) g(kPc) += 2;
    else retry_later(r);
}
static bool wait_sample_ok() {
    uint32_t e;
    return mouse_buttons() == 0 && (wait_sample_done(e) || ready_process(next_process(), 0, proc()) != 0);
}

// Bild aus Handle h: Zeiger auf den Kopf (u16 Typ 0x0A/0x0B/0x5753 'SW', s16 Bezugspunkt +2/+4),
// Bild ab +0x0A (s16 Breite, s16 Höhe, ...). 0 bei leerem Handle oder anderem Typ.
static uint32_t handle_head(uint16_t h) {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * h);
    if (p == 0) return 0;
    const uint16_t t = rd<uint16_t>(p);
    return t == 0x0A || t == 0x0B || t == 0x5753 ? p : 0;
}

// 0x1E970: Tiefe aus der Ebenen-Datei [0xA686C] am Fußpunkt (x + w/2, y + h), wenn +0x42 Bit 0.
// Format [0xABC60]: 0 roh (Daten ab +0x10, Zeilen zu Raumbreite), 1 zeilenweise (0x1DF30 mit den
// Zeilenzeigern 0xA117C). Wert ≠ 0 → Priorität +0x36. Format ≥ 2 übernimmt das Original
// (script_covers), dort nimmt die Engine ein zufälliges Registerbyte.
static void sprite_depth(uint32_t s) {
    if (!(rd<uint8_t>(s + 0x42) & 1)) return;
    const int32_t fx = (rd<int32_t>(s + 0x26) >> 1) + rd<int32_t>(s + 0x0E);
    const int32_t fy = rd<int32_t>(s + 0x12) + rd<int32_t>(s + 0x2A);
    const uint32_t lvl = g(0xA686C);
    const int32_t rw = mem::obj3<uint16_t>(0xABA26), rh = mem::obj3<uint16_t>(0xABA24);
    if (lvl == 0 || fx >= rw || fy >= rh || fx < 0 || fy < 0) return;
    uint8_t v;
    if (mem::obj3<uint8_t>(0xABC60) == 0) {
        v = rd<uint8_t>(uint32_t(int32_t(lvl) + fy * rw + fx + 0x10));
    } else {
        Regs m{};
        m.eax = lvl, m.edx = mem::obj3_lin(0xA117C), m.ebx = uint32_t(fx), m.ecx = uint32_t(fy);
        mask_row_value(m);
        v = uint8_t(m.eax);
    }
    if (v) wr<uint16_t>(s + 0x36, v);
}
static bool depth_supported() { return g(0xA686C) == 0 || mem::obj3<uint8_t>(0xABC60) <= 1; }

// Sprite an den Punkt setzen (Bezugspunkt abziehen), Tiefe holen, einordnen und ausgeben
static void place_at_point(uint32_t s, uint32_t head) {
    wr<int32_t>(s + 0x0E, point_x() - rd<int16_t>(head + 2));
    wr<int32_t>(s + 0x12, point_y() - rd<int16_t>(head + 4));
    wr<uint32_t>(s + 0x08, 0);
}
static void finish_place(uint32_t s) {
    g(0xA6870) = 1;
    sprite_depth(s);
    Regs p{};
    p.eax = s;
    place_sprite(p);
    wr<uint8_t>(s + 0x42, rd<uint8_t>(s + 0x42) | 2);
}
static uint32_t anim_tail(uint32_t pic) {  // Typ 0x0B: Animationsdaten hinter den Pixeln
    return pic + 6 + uint32_t(int32_t(rd<int16_t>(pic)) * rd<int16_t>(pic + 2));
}

// 0x23 SET_SPRITE S h b: Sprite S wird aktuell, Bild aus h, Priorität b, an den Punkt
void op_set_sprite(Regs &) {
    const uint32_t s = sprite(take<uint8_t>());
    g(kCurSprite) = s;
    const uint32_t head = handle_head(take<uint16_t>());
    const uint32_t pic = head + 0x0A;
    wr<uint32_t>(s + 0x38, pic);
    wr<uint16_t>(s + 0x36, take<uint8_t>());
    place_at_point(s, head);
    wr<int32_t>(s + 0x26, rd<int16_t>(pic));
    wr<int32_t>(s + 0x2A, rd<int16_t>(pic + 2));
    finish_place(s);
    if (rd<uint16_t>(head) == 0x0B) wr<uint16_t>(s + 0x44, rd<uint16_t>(anim_tail(pic)));
}

// 0x25 SET_SPRITE_HANDLE h: Bild des aktuellen Sprites wechseln, Größe übernehmen, Bit 1 löschen
void op_set_sprite_handle(Regs &) {
    const uint32_t s = cur_sprite(), pic = handle_head(take<uint16_t>()) + 0x0A;
    wr<uint32_t>(s + 0x38, pic);
    wr<int32_t>(s + 0x26, rd<int16_t>(pic));
    wr<int32_t>(s + 0x2A, rd<int16_t>(pic + 2));
    wr<uint8_t>(s + 0x42, rd<uint8_t>(s + 0x42) & 0xFD);
}

// 0x31 UPDATE_SPRITE: aktuelles Sprite an den Punkt setzen und neu ausgeben. Animationen (Typ 0x0B)
// mit unveränderter Lage und Priorität geben nur das Änderungsrechteck des nächsten Bildes aus
// (Bildnummer +0x44 = vorige + 1, oder Rücksprung auf Bild 1 vom letzten) oder gar nichts, wenn
// das Bild gleich bleibt.
void op_update_sprite(Regs &) {
    const uint32_t s = cur_sprite(), pic = rd<uint32_t>(s + 0x38), head = pic - 0x0A;
    bool done = false;
    if (rd<uint16_t>(head) == 0x0B) {
        const uint32_t tail = anim_tail(pic);
        if (rd<uint8_t>(s + 0x42) & 2) {
            const int32_t nx = point_x() - rd<int16_t>(head + 2);
            const uint8_t old_prio = rd<uint8_t>(s + 0x36);
            sprite_depth(s);
            const int32_t ny = point_y() - rd<int16_t>(head + 4);
            if (nx == rd<int32_t>(s + 0x0E) && ny == rd<int32_t>(s + 0x12) && rd<uint16_t>(s + 0x36) == old_prio) {
                const uint32_t frame = rd<uint16_t>(tail), shown = rd<uint16_t>(s + 0x44);
                if (frame - 1 == shown || (rd<uint16_t>(s + 0x44) == rd<uint16_t>(tail + 0x69) && rd<uint16_t>(tail) == 1)) {
                    wr<uint32_t>(s + 0x08, 0);
                    g(0xA6870) = 1;
                    update_area(rd<int32_t>(tail + 0x43) + nx, rd<int32_t>(tail + 0x47) + ny, rd<int32_t>(tail + 0x4B),
                                rd<int32_t>(tail + 0x4F), false);
                    wr<uint8_t>(s + 0x42, rd<uint8_t>(s + 0x42) | 2);
                    done = true;
                } else if (frame == shown) {
                    done = true;
                }
            }
        }
        wr<uint16_t>(s + 0x44, rd<uint16_t>(tail));
    }
    if (done) return;
    place_at_point(s, head);
    finish_place(s);
}

// 0x28 SET_TEXT z: Zeilen 0–4 des Textpuffers (6 × 100 Byte ab 0xA0DD4) eine nach unten schieben,
// z (höchstens 99 Zeichen) als Zeile 0, PC hinter die Null. Fehlerpfade (keine Schrift
// [0xA6F8C], kein Zielbild [0x868BC], Zeile breiter als [0x86950] + 1) übernimmt das Original.
constexpr uint32_t kTextBuf = 0xA0DD4, kTextLine = 100;
void op_set_text(Regs &) {
    const uint32_t buf = mem::obj3_lin(kTextBuf);
    std::memmove(mem::ptr(buf + kTextLine), mem::ptr(buf), 5 * kTextLine);
    uint32_t n = 0;
    while (n < kTextLine - 1 && rd<uint8_t>(g(kPc)) != 0) wr<uint8_t>(buf + n++, take<uint8_t>());
    wr<uint8_t>(buf + n, 0);
    while (take<uint8_t>() != 0) {
    }
}
static bool set_text_fits() {
    if (g(0xA6F8C) == 0 || g(0x868BC) == 0) return false;
    // Breite der künftigen Zeile 0 wie das Original prüfen, in einem eigenen Puffer
    static const uint32_t scratch = mem::alloc_block(kTextLine);
    uint32_t n = 0;
    for (uint32_t pc = g(kPc); n < kTextLine - 1 && rd<uint8_t>(pc) != 0; ++pc) wr<uint8_t>(scratch + n++, rd<uint8_t>(pc));
    wr<uint8_t>(scratch + n, 0);
    Regs t{};
    t.eax = scratch, t.edx = mem::obj3_lin(kTextFont);
    text_width(t);
    return int32_t(t.eax) <= int32_t(g(0x86950)) + 1;
}

static uint32_t engine_block_size(uint32_t p) {  // 0x28A60
    if (p == 0) return 0;
    const uint32_t e = p - 0x14;
    for (uint32_t n = g(0x86940); n; n = rd<uint32_t>(n + 4))
        if (n == e) return rd<uint32_t>(e + 0x0C);
    return rd<uint32_t>(p - 8);
}

// 0x1DC70: Raumkarte als PCX erkennen (0x0A, Version ≥ 5, 8 Bit, 1 Ebene) und Zeilenzeiger auf die
// RLE-Daten (ab +0x80) in die Tabelle EDX schreiben. Größe aus dem Fenster (+4..+0xA) muss zur
// Raumgröße [0xABA26/24] passen oder diese 0 sein; dann wird sie übernommen. Rückgabe EAX:
// 0 kein PCX, 1 gut, −1 mehr als 0x3FF Zeilen, −2 Größe passt nicht, −3 nicht RLE. EDX danach:
// Zeilenzahl (bzw. 0, 1, 0x3FF wie im Original). Mit write = false nur rechnen (für covers).
static void pcx_rows_impl(Regs &r, bool write) {
    const uint32_t p = r.eax, rows = r.edx;
    r.edx = 0;
    if (rd<uint8_t>(p) != 0x0A || rd<uint8_t>(p + 1) < 5 || rd<uint8_t>(p + 3) != 8 || rd<uint8_t>(p + 0x41) != 1)
        return void(r.eax = 0);
    const uint32_t w = uint32_t(rd<uint16_t>(p + 8)) - rd<uint16_t>(p + 4) + 1;
    const uint32_t h = uint32_t(rd<uint16_t>(p + 0x0A)) - rd<uint16_t>(p + 6) + 1;
    const uint16_t rw = mem::obj3<uint16_t>(0xABA26), rh = mem::obj3<uint16_t>(0xABA24);
    if ((rw != w || rh != h) && (rw != 0 || rh != 0)) return void(r.eax = 0xFFFFFFFE);
    if (write) mem::obj3<uint16_t>(0xABA26) = uint16_t(w), mem::obj3<uint16_t>(0xABA24) = uint16_t(h);
    const uint32_t line = rd<uint16_t>(p + 0x42);
    uint32_t left = line * h, src = p + 0x80, n = 0;
    if (write) wr<uint32_t>(rows, src);
    n = 1;
    if (rd<uint8_t>(p + 2) != 1) return void((r.eax = 0xFFFFFFFD, r.edx = n));
    uint32_t col = line;
    while (left != 0) {
        const uint8_t c = rd<uint8_t>(src++);
        if ((c & 0xC0) == 0xC0) {
            ++src;
            left -= c & 0x3Fu, col -= c & 0x3Fu;
        } else {
            --left, --col;
        }
        if (col != 0) continue;
        if (n == 0x3FF) return void((r.eax = 0xFFFFFFFF, r.edx = n));
        if (write) wr<uint32_t>(rows + 4 * n, src);
        ++n, col = line;
    }
    r.eax = 1, r.edx = n;
}
void pcx_rows(Regs &r) { pcx_rows_impl(r, true); }
void pcx_rows_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    out.push_back({mem::obj3_lin(0xABA24), 4});
    out.push_back({r.edx, 4 * 0x400});
}
static uint32_t pcx_probe(uint32_t p, uint32_t rows) {
    Regs t{};
    t.eax = p, t.edx = rows;
    pcx_rows_impl(t, false);
    return t.eax;
}

// Raumkarte aus Handle h setzen (SET_EBENE, SET_MAUS_AREA): PCX (0x1DC70 ergibt 1, Zeilen in die
// Tabelle rows) → Format 1; sonst Rohdaten (u16 0, Breite +4, Höhe +6, die zur Raumgröße passen
// oder sie festlegen) → Format 0. [data] = Daten, [0xA6870] = 1, [fmt] = Format. Fehler (PCX
// −1/−2/−3, kein Rohformat, falsche Größe, leeres Handle) übernimmt das Original.
struct MapVars {
    uint32_t rows, data, fmt;
};
constexpr MapVars kEbene{0xA117C, 0xA686C, 0xABC60}, kMausArea{0xA237C, 0xA6F60, 0xABC5C};
static void set_map(const MapVars &v) {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * take<uint16_t>());
    Regs t{};
    t.eax = p, t.edx = mem::obj3_lin(v.rows);
    pcx_rows(t);
    if (t.eax == 0) mem::obj3<uint16_t>(0xABA26) = rd<uint16_t>(p + 4), mem::obj3<uint16_t>(0xABA24) = rd<uint16_t>(p + 6);
    g(v.data) = p, g(0xA6870) = 1;
    mem::obj3<uint8_t>(v.fmt) = t.eax == 1 ? 1 : 0;
}
static bool set_map_ok(const MapVars &v) {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * rd<uint16_t>(g(kPc)));
    if (p == 0) return false;
    const uint32_t res = pcx_probe(p, mem::obj3_lin(v.rows));
    if (res == 1) return true;
    if (res != 0 || rd<uint16_t>(p) != 0) return false;
    const uint16_t rw = mem::obj3<uint16_t>(0xABA26), rh = mem::obj3<uint16_t>(0xABA24);
    return (rd<uint16_t>(p + 4) == rw && rd<uint16_t>(p + 6) == rh) || (rw == 0 && rh == 0);
}
static void set_map_ranges(const MapVars &v, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    out.push_back({mem::obj3_lin(0xABA24), 4}), out.push_back({mem::obj3_lin(v.rows), 4 * 0x400});
    out.push_back({mem::obj3_lin(v.data), 4}), out.push_back({mem::obj3_lin(0xA6870), 4});
    out.push_back({mem::obj3_lin(v.fmt), 1});
}
// 0x1D SET_EBENE h, 0x20 SET_MAUS_AREA h
void op_set_ebene(Regs &) { set_map(kEbene); }
void op_set_maus_area(Regs &) { set_map(kMausArea); }

// 0x1DE10: Größenkarte [0xA6F5C] (Format [0xABC5D]: 0 roh Raumbreite × Raumhöhe ab +0x10, 1 PCX-RLE)
// durchsuchen: [0xABC61] = kleinster Wert ≠ 0, [0xABC5B] = größter − kleinster + 1. Kein Wert ≠ 0:
// EAX 0 ([0xABC61] = 0xFF, [0xABC5B] = 0), sonst 1. Format ≥ 2: wie leer.
static void size_scan(uint32_t d, uint8_t fmt, uint32_t w, uint32_t h, uint8_t &lo, uint8_t &hi) {
    lo = 0xFF, hi = 0;
    auto see = [&](uint8_t v) {
        if (!v) return;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    };
    if (fmt == 0) {
        const auto *q = static_cast<const uint8_t *>(mem::ptr(d + 0x10));
        for (uint32_t i = 0, n = w * h; i < n; ++i) see(q[i]);
    } else if (fmt == 1) {
        uint32_t left = (uint32_t(rd<uint16_t>(d + 0x0A)) - rd<uint16_t>(d + 6) + 1) * rd<uint16_t>(d + 0x42);
        uint32_t q = d + 0x80;
        while (left != 0) {
            const uint8_t c = rd<uint8_t>(q++);
            if ((c & 0xC0) == 0xC0) {
                see(rd<uint8_t>(q++));
                left -= c & 0x3Fu;
            } else {
                --left;
                see(c);
            }
        }
    }
}
void size_range(Regs &r) {
    uint8_t lo, hi;
    size_scan(g(0xA6F5C), mem::obj3<uint8_t>(0xABC5D), mem::obj3<uint16_t>(0xABA26), mem::obj3<uint16_t>(0xABA24), lo, hi);
    mem::obj3<uint8_t>(0xABC61) = lo;
    mem::obj3<uint8_t>(0xABC5B) = hi ? uint8_t(hi - lo + 1) : 0;
    r.eax = hi ? 1 : 0;
}

// Laufpunkte (Tabelle [0xA682C]: u16 Anzahl, dann je u16 x, u16 y; Punkt j (ab 1) bei +4j−2):
// Abstandsmatrix D (u32, 21 × 21 ab 0xA6874, Zeile 0x54) und Zwischenpunkte N (u16, ab 0xA6F9C,
// Zeile 0x2A), Index ab 1.
constexpr uint32_t kWalkD = 0xA6874, kWalkN = 0xA6F9C;
static uint8_t size_at(uint32_t map, uint32_t x, uint32_t y) {
    if (mem::obj3<uint8_t>(0xABC5D) == 0) return rd<uint8_t>(map + x + y * mem::obj3<uint16_t>(0xABA26) + 0x10);
    Regs m{};
    m.eax = map, m.edx = mem::obj3_lin(0xA347C), m.ebx = x, m.ecx = y;
    mask_row_value(m);
    return uint8_t(m.eax);
}
// 0x1C380: Linie von (x0, y0) nach (x1, y1) (auf den Raum begrenzt) mit Bresenham über die
// Größenkarte. Bis zum ersten Feld ≠ 0 sind 7 Felder mit 0 erlaubt, danach keins: dann −1. Sonst
// die Länge trunc(sqrt(dx² + dy²)). Ohne Karte 0.
static uint32_t walk_line(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    const uint32_t map = g(0xA6F5C);
    if (map == 0) return 0;
    const uint16_t w = mem::obj3<uint16_t>(0xABA26), h = mem::obj3<uint16_t>(0xABA24);
    if (x0 >= w) x0 = uint16_t(w - 1);
    if (x1 >= w) x1 = uint16_t(w - 1);
    if (y0 >= h) y0 = uint16_t(h - 1);
    if (y1 >= h) y1 = uint16_t(h - 1);
    const int32_t adx = std::abs(int32_t(x1) - x0), ady = std::abs(int32_t(y1) - y0);
    int32_t steps, e1, e2, err, sx1, sy1, sx2 = 1, sy2 = 1;
    if (adx >= ady) steps = adx + 1, e1 = 2 * ady, e2 = 2 * (ady - adx), err = 2 * ady - adx, sx1 = 1, sy1 = 0;
    else steps = ady + 1, e1 = 2 * adx, e2 = 2 * (adx - ady), err = 2 * adx - ady, sx1 = 0, sy1 = 1;
    if (x0 > x1) sx1 = -sx1, sx2 = -sx2;
    if (y0 > y1) sy1 = -sy1, sy2 = -sy2;
    const uint8_t fmt = mem::obj3<uint8_t>(0xABC5D);
    uint32_t x = x0, y = y0, ptr = map + 0x10 + x0 + uint32_t(w) * y0;
    const uint32_t d1 = uint32_t(sy1 * int32_t(w) + sx1), d2 = uint32_t(sy2 * int32_t(w) + sx2);
    uint8_t tol = 6;
    for (int32_t k = 0; k < steps; ++k) {
        uint8_t v;
        if (fmt == 0) v = rd<uint8_t>(ptr);
        else {
            Regs m{};
            m.eax = map, m.edx = mem::obj3_lin(0xA347C), m.ebx = x, m.ecx = y;
            mask_row_value(m);
            v = uint8_t(m.eax);
        }
        if (v == 0) {
            if (--tol == 0xFF) return 0xFFFFFFFF;
        } else {
            tol = 0;
        }
        if (err < 0) err += e1, x += uint32_t(sx1), y += uint32_t(sy1), ptr += d1;
        else err += e2, x += uint32_t(sx2), y += uint32_t(sy2), ptr += d2;
    }
    return uint32_t(int64_t(std::trunc(std::sqrt(double(adx * adx + ady * ady)))));
}
// 0x1BFD0: Laufpunkte außerhalb des Raums oder auf Größe 0 entfernen (nach dem Entfernen wird der
// nachgerückte Punkt wie im Original übersprungen), Abstände aller Paare (0x1C380) eintragen,
// kürzeste Wege nach Floyd-Warshall. Ohne Größenkarte oder Tabelle nichts. D[n][n] des letzten
// Punkts bleibt wie im Original unberührt.
void walk_build(Regs &) {
    const uint32_t map = g(0xA6F5C), t = g(0xA682C);
    if (map == 0 || t == 0) return;
    const uint16_t w = mem::obj3<uint16_t>(0xABA26), h = mem::obj3<uint16_t>(0xABA24);
    for (uint32_t i = 0; int32_t(rd<uint16_t>(t)) > int32_t(i); ++i) {
        const uint32_t pt = t + 2 + 4 * i;
        const uint16_t x = rd<uint16_t>(pt), y = rd<uint16_t>(pt + 2);
        if (w > x && h > y && size_at(map, x, y) != 0) continue;
        std::memmove(mem::ptr(pt), mem::ptr(pt + 4), 4 * (uint32_t(rd<uint16_t>(t)) - i - 1));
        wr<uint16_t>(t, uint16_t(rd<uint16_t>(t) - 1));
    }
    auto D = [](uint32_t i, uint32_t j) { return mem::obj3_lin(kWalkD) + 0x54 * i + 4 * j; };
    auto N = [](uint32_t i, uint32_t j) { return mem::obj3_lin(kWalkN) + 0x2A * i + 2 * j; };
    const uint32_t n = rd<uint16_t>(t);
    for (uint32_t i = 1; n > i; ++i)
        for (uint32_t j = i; j <= n; ++j) {
            wr<uint16_t>(N(i, j), 0), wr<uint16_t>(N(j, i), 0);
            if (j == i) {
                wr<uint32_t>(D(i, i), 0);
                continue;
            }
            const uint32_t d = walk_line(rd<uint16_t>(t + 4 * i - 2), rd<uint16_t>(t + 4 * i), rd<uint16_t>(t + 4 * j - 2),
                                         rd<uint16_t>(t + 4 * j));
            wr<uint32_t>(D(i, j), d), wr<uint32_t>(D(j, i), d);
        }
    for (uint32_t k = 1; k <= n; ++k)
        for (uint32_t i = 1; i <= n; ++i)
            for (uint32_t j = 1; j <= n; ++j) {
                const uint32_t ik = rd<uint32_t>(D(i, k)), kj = rd<uint32_t>(D(k, j));
                if (ik == 0xFFFFFFFF || kj == 0xFFFFFFFF) continue;
                if (ik + kj < rd<uint32_t>(D(i, j))) wr<uint32_t>(D(i, j), ik + kj), wr<uint16_t>(N(i, j), uint16_t(k));
            }
}
// Fälle fürs Original: Kartenformat ≥ 2 (die Engine läse ein zufälliges Byte), über 20 Punkte
static bool walk_ok(uint32_t t) {
    if (g(0xA6F5C) == 0 || t == 0) return true;
    return rd<uint16_t>(t) <= 20 && (rd<uint16_t>(t) == 0 || mem::obj3<uint8_t>(0xABC5D) <= 1);
}
bool walk_build_covers(uint32_t) { return walk_ok(g(0xA682C)); }
static void walk_ranges(uint32_t t, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    out.push_back({mem::obj3_lin(kWalkD), 0x54 * 21}), out.push_back({mem::obj3_lin(kWalkN), 0x2A * 21});
    if (t) out.push_back({t, 2 + 4u * rd<uint16_t>(t)});
}
void walk_build_ranges(const Regs &, std::vector<std::pair<uint32_t, uint32_t>> &out) { walk_ranges(g(0xA682C), out); }

// 0x2A SET_WALKPOINTS j: Laufpunkt-Tabelle bei Basis + j, Wege berechnen. Über 20 Punkte (Fehler)
// übernimmt das Original.
void op_set_walkpoints(Regs &r) {
    g(0xA682C) = take<uint32_t>() + g(kBase);
    walk_build(r);
}
static uint32_t walkpoints_target() { return rd<uint32_t>(g(kPc)) + g(kBase); }

// 0x22 SET_SIZE h: Größenkarte setzen wie SET_EBENE (Tabelle 0xA347C, [0xA6F5C], [0xABC5D]), nur
// ohne [0xA6870] im PCX-Fall; dann Wege berechnen (0x1BFD0) und Spanne (0x1DE10). Leere Karte,
// Fehler von 0x1DC70 und falsche Größe übernimmt das Original.
void op_set_size(Regs &r) {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * take<uint16_t>());
    Regs t{};
    t.eax = p, t.edx = mem::obj3_lin(0xA347C);
    pcx_rows(t);
    if (t.eax == 0) mem::obj3<uint16_t>(0xABA26) = rd<uint16_t>(p + 4), mem::obj3<uint16_t>(0xABA24) = rd<uint16_t>(p + 6);
    g(0xA6F5C) = p;
    mem::obj3<uint8_t>(0xABC5D) = t.eax == 1 ? 1 : 0;
    walk_build(r);
    size_range(r);
}
static bool set_size_ok() {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * rd<uint16_t>(g(kPc)));
    if (p == 0) return false;
    const uint32_t res = pcx_probe(p, mem::obj3_lin(0xA347C));
    uint32_t w, h;
    if (res == 1) {
        w = uint32_t(rd<uint16_t>(p + 8)) - rd<uint16_t>(p + 4) + 1, h = uint32_t(rd<uint16_t>(p + 0x0A)) - rd<uint16_t>(p + 6) + 1;
    } else {
        if (res != 0 || rd<uint16_t>(p) != 0) return false;
        const uint16_t rw = mem::obj3<uint16_t>(0xABA26), rh = mem::obj3<uint16_t>(0xABA24);
        w = rd<uint16_t>(p + 4), h = rd<uint16_t>(p + 6);
        if (!((w == rw && h == rh) || (rw == 0 && rh == 0))) return false;
    }
    const uint32_t t = g(0xA682C);
    if (t && (rd<uint16_t>(t) > 20)) return false;
    uint8_t lo, hi;
    size_scan(p, res == 1 ? 1 : 0, w, h, lo, hi);
    return hi != 0;
}

// 0x1F COPY_VIRTUAL h: Hintergrundbild setzen. Rohdaten (u16 0, Breite +4, Höhe +6) werden zum
// Bild mit Kopf ab +0xA umgeschrieben (+0 = 0xA, +2/+4 = alte +8/+0xA, +0xA/+0xC = Breite/Höhe, +0xE
// = 0); Typ 0xA/0xB hat ihn schon. Größe muss zum Raum passen oder ihn festlegen. Scroll-Lage
// [0xABA30], [0xABA32], [0xABC57], [0xABC5F] auf 0, dann Ansicht einrichten (0x24310, bleibt
// Original). Fehler (anderer Typ, falsche Größe) übernimmt das Original.
extern "C" uint8_t bs_orig_24310[];
static bool copy_virtual_fits(uint32_t p) {
    if (p == 0) return false;
    const uint16_t t = rd<uint16_t>(p);
    uint16_t w, h;
    if (t == 0) w = rd<uint16_t>(p + 4), h = rd<uint16_t>(p + 6);
    else if (t == 0xA || t == 0xB) w = rd<uint16_t>(p + 0xA), h = rd<uint16_t>(p + 0xC);
    else return false;
    const uint16_t rw = mem::obj3<uint16_t>(0xABA26), rh = mem::obj3<uint16_t>(0xABA24);
    return (w == rw && h == rh) || (rw == 0 && rh == 0);
}
static uint32_t copy_virtual_pic() { return rd<uint32_t>(g(0xA6838) + 4u * rd<uint16_t>(g(kPc))); }
void op_copy_virtual(Regs &r) {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * take<uint16_t>());
    if (rd<uint16_t>(p) == 0) {
        const uint16_t w = rd<uint16_t>(p + 4), h = rd<uint16_t>(p + 6), a = rd<uint16_t>(p + 8), b = rd<uint16_t>(p + 0xA);
        wr<uint16_t>(p, 0xA), wr<uint16_t>(p + 2, a), wr<uint16_t>(p + 4, b), wr<uint16_t>(p + 0xE, 0);
        wr<uint16_t>(p + 0xA, w), wr<uint16_t>(p + 0xC, h);
    }
    mem::obj3<uint16_t>(0xABA26) = rd<uint16_t>(p + 0xA), mem::obj3<uint16_t>(0xABA24) = rd<uint16_t>(p + 0xC);
    mem::obj3<uint16_t>(0xABA30) = 0, mem::obj3<uint16_t>(0xABA32) = 0;
    mem::obj3<uint8_t>(0xABC57) = 0, mem::obj3<uint8_t>(0xABC5F) = 0;
    Regs v{};
    v.eax = p + 0xA;
    call_guest(uint32_t(reinterpret_cast<uintptr_t>(bs_orig_24310)), v);
    r.eax = v.eax;  // EAX bleibt aus 0x24310 stehen
}
static void copy_virtual_ranges(std::vector<std::pair<uint32_t, uint32_t>> &out) {
    const uint32_t p = copy_virtual_pic();
    out.push_back({p, 0x10}), out.push_back({mem::obj3_lin(0xABA24), 0x10});
    out.push_back({mem::obj3_lin(0xABC57), 1}), out.push_back({mem::obj3_lin(0xABC5F), 1});
    // Zustand der Ansicht (0x24310 und was es aufruft)
    out.push_back({mem::obj3_lin(0x868BC), 8}), out.push_back({mem::obj3_lin(0x86918), 4});
    out.push_back({mem::obj3_lin(0x86948), 0x10}), out.push_back({mem::obj3_lin(0xABC6C), 0xC});
    out.push_back({mem::obj3_lin(0xABC7C), 0x6C});  // ohne 0xABC78: VESA-Bank, setzt die Ausgabe 0x26660
    out.push_back({mem::obj3_lin(0xABEF6), 0xD});
}

// Hilfen von FREE und LOADRAW vor dem Freigeben eines Blocks p (Größe wie 0x28A60):
// 0x15180: jedes der 256 Sprites, dessen Bild +0x38 in [p, p + Größe) liegt, aus der Liste nehmen,
// Bereich ausgeben (0x23980) und leeren (+0x38, +0x42, +0x0D Bit 6). EAX danach wie im Original:
// Größe, wenn keins passt, sonst (neues +0x0D) << 8 des letzten. Ein passendes Sprite, das nicht in
// der Liste hängt, ließe das Original an Adresse 4 schreiben; das übernimmt es selbst.
constexpr uint32_t kSpriteTab = 0xA7310, kSpriteSlots = 256;
void free_sprites_in(Regs &r) {
    const uint32_t p = r.eax, size = engine_block_size(p);
    r.eax = size;
    if (size == 0) return;
    for (uint32_t i = 0; i < kSpriteSlots; ++i) {
        const uint32_t s = mem::obj3_lin(kSpriteTab) + kSpriteSize * i, pic = rd<uint32_t>(s + 0x38);
        if (p > pic || p + size <= pic) continue;
        g(0xA6870) = 1;
        const uint32_t prev = rd<uint32_t>(s), next = rd<uint32_t>(s + 4);
        wr<uint32_t>(prev + 4, next);
        wr<uint32_t>(next, prev);
        update_area(rd<int32_t>(s + 0x1E), rd<int32_t>(s + 0x22), rd<int32_t>(s + 0x2E), rd<int32_t>(s + 0x32), false);
        wr<uint32_t>(s, 0);
        wr<uint32_t>(s + 0x38, 0);
        wr<uint16_t>(s + 0x42, 0);
        wr<uint8_t>(s + 0x0D, rd<uint8_t>(s + 0x0D) & 0xBF);
        r.eax = uint32_t(rd<uint8_t>(s + 0x0D)) << 8;
    }
}
bool free_sprites_covers(const Regs &r) {
    const uint32_t p = r.eax, size = engine_block_size(p);
    for (uint32_t i = 0; size && i < kSpriteSlots; ++i) {
        const uint32_t s = mem::obj3_lin(kSpriteTab) + kSpriteSize * i, pic = rd<uint32_t>(s + 0x38);
        if (p <= pic && pic < p + size && rd<uint32_t>(s) == 0) return false;
    }
    return true;
}
void free_sprites_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    out.push_back({mem::obj3_lin(kSpriteTab), kSpriteSize * kSpriteSlots});
    out.push_back({mem::obj3_lin(0xA6870), 4});
    Regs t{};
    t.eax = mem::obj3_lin(0x8682C);
    sprite_list_ranges(t, out);
    (void)r;
}

// 0x15130: Handles 0..[0x92512]−1, die echt innerhalb (p, p + Größe) liegen, auf 0 setzen. Der
// Anfang p selbst bleibt (den löscht FREE). EAX danach −4.
void free_handles_in(Regs &r) {
    const uint32_t p = r.eax, end = p + engine_block_size(p), table = g(0xA6838);
    for (uint32_t i = mem::obj3<uint16_t>(0x92512); i-- > 0;) {
        const uint32_t h = rd<uint32_t>(table + 4 * i);
        if (p < h && h < end) wr<uint32_t>(table + 4 * i, 0);
    }
    r.eax = 0xFFFFFFFC;
}
void free_handles_ranges(const Regs &, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    out.push_back({g(0xA6838), 4u * mem::obj3<uint16_t>(0x92512)});
}

// Sound-Befehle: Sample-Slot n (0x1D Byte ab 0xA447C) einstellen, dann abspielen (0x11840),
// anhalten (0x118B0) oder freigeben (0x117F0); diese drei bleiben Original (external_call).
// Slot: +0x0C Lautstärke, +0x0D Lautstärke roh, +0x0F Panorama, +0x10 Schleife, +0x15 Startzeit
// ([0x8774C]) [B] für die Schreibstellen, Bedeutung der Felder aus docs/sound.md.
constexpr uint32_t kSlots = 0xA447C, kSlotSize = 0x1D;
static uint32_t sample_slot(uint16_t n) { return mem::obj3_lin(kSlots) + kSlotSize * n; }
static void play_slot(uint32_t s) {
    Regs c{};
    c.eax = s;
    external_call(0x11840, c);
}
// SAMPLE_PLAY, SAMPLE_LOOP, SPEECH_PLAY n: Lautstärke aus [vol], roh 0x7F, Mitte 0x40
static void play_fixed(uint8_t loop, uint32_t vol) {
    const uint32_t s = sample_slot(rd<uint16_t>(g(kPc)));
    wr<uint8_t>(s + 0x10, loop), wr<uint8_t>(s + 0x0C, mem::obj3<uint8_t>(vol));
    wr<uint8_t>(s + 0x0D, 0x7F), wr<uint8_t>(s + 0x0F, 0x40);
    play_slot(s);
    g(kPc) += 2;
    wr<uint32_t>(s + 0x15, g(0x8774C));
}
void op_sample_play(Regs &) { play_fixed(0, 0xABC38); }
void op_sample_loop(Regs &) { play_fixed(1, 0xABC38); }
void op_speech_play(Regs &) { play_fixed(0, 0xABC37); }
// SAMPLE_PLAY_PV, SAMPLE_LOOP_PV n p v: Panorama p, Lautstärke [0xABC38] · v / 127, roh v
static void play_pv(uint8_t loop) {
    const uint32_t pc = g(kPc), s = sample_slot(rd<uint16_t>(pc));
    const uint8_t pan = rd<uint8_t>(pc + 2), v = rd<uint8_t>(pc + 3);
    wr<uint8_t>(s + 0x10, loop), wr<uint8_t>(s + 0x0F, pan);
    wr<uint8_t>(s + 0x0C, uint8_t(int32_t(mem::obj3<uint8_t>(0xABC38)) * v / 0x7F));
    wr<uint8_t>(s + 0x0D, v);
    play_slot(s);
    g(kPc) += 4;
    wr<uint32_t>(s + 0x15, g(0x8774C));
}
void op_sample_play_pv(Regs &) { play_pv(0); }
void op_sample_loop_pv(Regs &) { play_pv(1); }
// SAMPLE_STOP n, SAMPLE_FREE n
static void slot_call(uint32_t fn) {
    Regs c{};
    c.eax = sample_slot(take<uint16_t>());
    external_call(fn, c);
}
void op_sample_stop(Regs &) { slot_call(0x118B0); }
void op_sample_free(Regs &) { slot_call(0x117F0); }

// SAMPLE_SET_PAN n p: Panorama +0x0F; SAMPLE_SET_VOL n v: Lautstärke +0x0C = [0xABC38] · v / 127.
// Danach ruft das Original 0x118E0 (nur RET) mit EAX = Slot.
static void slot_set(Regs &r, bool pan) {
    const uint32_t pc = g(kPc), s = sample_slot(rd<uint16_t>(pc));
    const uint8_t v = rd<uint8_t>(pc + 2);
    if (pan) wr<uint8_t>(s + 0x0F, v);
    else wr<uint8_t>(s + 0x0C, uint8_t(int32_t(mem::obj3<uint8_t>(0xABC38)) * v / 0x7F));
    r.eax = s;
    g(kPc) += 3;
}
void op_sample_set_pan(Regs &r) { slot_set(r, true); }
void op_sample_set_vol(Regs &r) { slot_set(r, false); }
// MUSIC_DUCK: Musiklautstärke [0x85C88] und Effektlautstärke [0xABC38] nach 0x8681D/0x8681E sichern,
// auf 0x10 (unverändert) und 0x7F setzen; MUSIC_RESTORE: zurück. Beide stellen die Musik über
// 0x11560 ein (external_call), EAX ist dessen Rückgabe.
static void music_volume(Regs &r, uint8_t v) {
    Regs c{};
    c.eax = v;
    external_call(0x11560, c);
    r.eax = c.eax;
}
void op_music_restore(Regs &r) {
    mem::obj3<uint8_t>(0x85C88) = mem::obj3<uint8_t>(0x8681D);
    mem::obj3<uint8_t>(0xABC38) = mem::obj3<uint8_t>(0x8681E);
    music_volume(r, mem::obj3<uint8_t>(0x85C88));
}
// MUSIC_START: [0xABC62] = 0, [0xABC36] = 1 (Musik an), Song über 0x11590 von vorn;
// MUSIC_STOP: beide 0, anhalten über 0x11610. Beide als external_call, EAX ist dessen Rückgabe.
// Was die Musikfunktionen selbst schreiben (Song-Handle), liegt außerhalb des Vergleichs.
static void music_call(Regs &r, uint32_t fn, uint8_t on) {
    mem::obj3<uint8_t>(0xABC62) = 0, mem::obj3<uint8_t>(0xABC36) = on;
    Regs c{};
    c.eax = r.eax & 0xFFFF00FFu;  // das Original löscht nur AH
    external_call(fn, c);
    r.eax = c.eax;
}
void op_music_start(Regs &r) { music_call(r, 0x11590, 1); }
void op_music_stop(Regs &r) { music_call(r, 0x11610, 0); }
void op_music_duck(Regs &r) {
    mem::obj3<uint8_t>(0x8681D) = mem::obj3<uint8_t>(0x85C88);
    mem::obj3<uint8_t>(0x8681E) = mem::obj3<uint8_t>(0xABC38);
    mem::obj3<uint8_t>(0x85C88) = 0x10, mem::obj3<uint8_t>(0xABC38) = 0x7F;
    music_volume(r, 0x10);
}

// 0x16 MOV_SPRITE h b: aktuelles Sprite bekommt Bild h und Priorität b, an den Punkt; wie SET_SPRITE
// ohne Sprite-Nummer
void op_mov_sprite(Regs &) {
    const uint32_t s = cur_sprite();
    const uint32_t head = handle_head(take<uint16_t>());
    const uint32_t pic = head + 0x0A;
    place_at_point(s, head);
    wr<uint32_t>(s + 0x38, pic);
    wr<int32_t>(s + 0x26, rd<int16_t>(pic));
    wr<int32_t>(s + 0x2A, rd<int16_t>(pic + 2));
    wr<uint16_t>(s + 0x36, take<uint8_t>());
    finish_place(s);
    if (rd<uint16_t>(head) == 0x0B) wr<uint16_t>(s + 0x44, rd<uint16_t>(anim_tail(pic)));
}

// 0x21 APPLY_FADE_LEVEL: Palette Nr. [0xABC52] (je 0x300 Byte ab 0x94A44) in den DAC
void op_apply_fade_level(Regs &) {
    Regs p{};
    p.eax = mem::obj3_lin(0x94A44) + 0x300u * mem::obj3<uint8_t>(0xABC52);
    p.ebx = 0x100, p.edx = 0;
    palette_upload(p);
}

// 0x19 FADE_PAL: 63 Überblendstufen der Palette 0x94A44 berechnen, Stufe s (0–62) nach 0x94A44 +
// (63 − s)·0x300. [0xA6F95] Bit 0: getönt (0x23AF0); sonst Helligkeit (0x23A40), vorher bei
// [0xA6F94] Bit 7 die Farben 0–0xDF selbst auf Tönung 0x3A. EAX bleibt aus dem letzten Aufruf.
void op_fade_pal(Regs &r) {
    const uint32_t pal = mem::obj3_lin(0x94A44);
    const bool tint = mem::obj3<uint8_t>(0xA6F95) & 1;
    if (!tint && (mem::obj3<uint8_t>(0xA6F94) & 0x80)) {
        Regs t{0xE0, pal, 0x3A, pal, 0, 0, 0};
        palette_tint(t);
    }
    for (uint32_t s = 0; s < 63; ++s) {
        Regs t{0x100, pal + (63 - s) * 0x300, s, pal, 0, 0, 0};
        if (tint) palette_tint(t);
        else palette_brightness(t);
        r.eax = t.eax;
    }
}

// 0x4C FADE_PAL_OPT: var[4] Bit 0 gesetzt: Farben 0–0xDF auf Tönung 0x3A, dann die 63 Stufen nur
// über Helligkeit (0x23A40); sonst FADE_PAL.
void op_fade_pal_opt(Regs &r) {
    if (!(rd<uint8_t>(g(0xA6844) + 0x10) & 1)) return op_fade_pal(r);
    const uint32_t pal = mem::obj3_lin(0x94A44);
    Regs t{0xE0, pal, 0x3A, pal, 0, 0, 0};
    palette_tint(t);
    for (uint32_t s = 0; s < 63; ++s) {
        Regs b{0x100, pal + (63 - s) * 0x300, s, pal, 0, 0, 0};
        palette_brightness(b);
        r.eax = b.eax;
    }
}

// 0x27 ADD_SUEANIM h b c: Eintrag (u16 h, u16 b, u16 c) in Sues Animationstabelle 0xA0A5C, Anzahl
// [0xA6F58], höchstens 20 (sonst Fehler, Original)
void op_add_sueanim(Regs &) {
    const uint32_t n = g(0xA6F58), e = mem::obj3_lin(0xA0A5C) + 6 * n;
    wr<uint16_t>(e, take<uint16_t>());
    wr<uint16_t>(e + 2, take<uint8_t>());
    wr<uint16_t>(e + 4, take<uint8_t>());
    g(0xA6F58) = n + 1;
}

// 0x1E SET_EXAMINE h j: Auswahlpunkt (u16 h, u32 Basis + j) an 0xA0A44 anhängen, Anzahl u16
// [0xABA28], höchstens 4 (sonst Fehler, Original)
void op_set_examine(Regs &) {
    const uint16_t n = mem::obj3<uint16_t>(0xABA28);
    const uint32_t e = mem::obj3_lin(0xA0A44) + 6u * n;
    wr<uint16_t>(e, take<uint16_t>());
    wr<uint32_t>(e + 2, take<uint32_t>() + g(kBase));
    mem::obj3<uint16_t>(0xABA28) = uint16_t(n + 1);
}

// 0x07 COPY_PAL h b: n Farben (u16 am Anfang von Handle h, dann 3 Byte je Farbe) ab Farbe b in die
// Palette 0x94A44; n wird auf 256 − b gekürzt. Danach Farbe 0 auch als letzte Farbe (0x94D41).
// Leeres Handle und n = 0 (Fehler) übernimmt das Original.
void op_copy_pal(Regs &) {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * take<uint16_t>());
    uint32_t n = rd<uint16_t>(p);
    const uint32_t b = take<uint8_t>();
    if (n + b > 0x100) n = 0x100 - b;
    const uint32_t pal = mem::obj3_lin(0x94A44);
    std::memmove(mem::ptr(pal + 3 * b), mem::ptr(p + 2), 3 * n);
    std::memmove(mem::ptr(pal + 0x2FD), mem::ptr(pal), 3);
}
static bool copy_pal_ok() {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * rd<uint16_t>(g(kPc)));
    return p != 0 && rd<uint16_t>(p) != 0;
}

// 0x4B SUE_ANIM_STEP b: nächstes Bild von Sue (Sprite 1). Fußpunkt = Lage + Bezugspunkt des Bildes.
// Liegt er im Raum: Größenstufe [0xABC55] = (Wert der Größenkarte [0xA6F5C] − [0xABC61]) ·
// Anzahl [0xA6F58] / [0xABC5B], wenn der Wert ≥ [0xABC61]; Priorität aus der Ebenen-Datei, wenn
// ≠ 0. Neues Bild: Handle Tabelle[Stufe] + [0x86823] + (b & 3), Bezugspunkt wieder am Fußpunkt,
// einordnen. Ohne Tabelle oder Bild nur PC + 1. Kartenformate ≥ 2 (zufälliges Registerbyte),
// Teiler 0 und leeres Handle übernimmt das Original.
constexpr uint32_t kSue = 0xA7310 + 0x46;
static uint8_t map_value(uint32_t data, uint8_t fmt, uint32_t rows, int32_t x, int32_t y) {
    if (fmt == 0) return rd<uint8_t>(uint32_t(int32_t(data) + y * mem::obj3<uint16_t>(0xABA26) + x + 0x10));
    Regs m{};
    m.eax = data, m.edx = rows, m.ebx = uint32_t(x), m.ecx = uint32_t(y);
    mask_row_value(m);
    return uint8_t(m.eax);
}
struct SueFoot {
    int32_t x, y;
    bool inside;
};
static SueFoot sue_foot() {
    const uint32_t s = mem::obj3_lin(kSue), head = rd<uint32_t>(s + 0x38) - 0x0A;
    const int32_t x = rd<int16_t>(head + 2) + rd<int32_t>(s + 0x0E), y = rd<int16_t>(head + 4) + rd<int32_t>(s + 0x12);
    const bool in = x < int32_t(mem::obj3<uint16_t>(0xABA26)) && y < int32_t(mem::obj3<uint16_t>(0xABA24)) && x >= 0 && y >= 0;
    return {x, y, in};
}
static uint32_t sue_handle_index(uint8_t b) {
    return uint32_t(mem::obj3<uint16_t>(0xA0A5C + 6u * mem::obj3<uint8_t>(0xABC55))) + mem::obj3<uint8_t>(0x86823) + (b & 3u);
}
void op_sue_anim_step(Regs &) {
    const uint32_t s = mem::obj3_lin(kSue);
    if (g(0xA6F58) == 0 || rd<uint32_t>(s + 0x38) == 0) {
        g(kPc) += 1;
        return;
    }
    wr<uint32_t>(s + 0x08, 0);
    const SueFoot f = sue_foot();
    if (f.inside) {
        if (const uint32_t map = g(0xA6F5C)) {
            const uint8_t v = map_value(map, mem::obj3<uint8_t>(0xABC5D), mem::obj3_lin(0xA347C), f.x, f.y);
            const uint8_t lo = mem::obj3<uint8_t>(0xABC61);
            if (v >= lo)
                mem::obj3<uint8_t>(0xABC55) =
                    uint8_t((int32_t(v - lo) * int32_t(g(0xA6F58))) / int32_t(mem::obj3<uint8_t>(0xABC5B)));
        }
        if (const uint32_t lvl = g(0xA686C)) {
            const uint8_t v = map_value(lvl, mem::obj3<uint8_t>(0xABC60), mem::obj3_lin(0xA117C), f.x, f.y);
            if (v) wr<uint16_t>(s + 0x36, v);
        }
    }
    const uint32_t pic = rd<uint32_t>(g(0xA6838) + 4u * sue_handle_index(take<uint8_t>())) + 0x0A, head = pic - 0x0A;
    wr<uint32_t>(s + 0x38, pic);
    wr<int32_t>(s + 0x0E, f.x - rd<int16_t>(head + 2));
    wr<int32_t>(s + 0x12, f.y - rd<int16_t>(head + 4));
    wr<int32_t>(s + 0x26, rd<int16_t>(pic));
    wr<int32_t>(s + 0x2A, rd<int16_t>(pic + 2));
    wr<uint16_t>(s + 0x0C, 1);
    Regs p{};
    p.eax = s;
    place_sprite(p);
}
static bool sue_step_ok() {
    const uint32_t s = mem::obj3_lin(kSue);
    if (g(0xA6F58) == 0 || rd<uint32_t>(s + 0x38) == 0) return true;
    const SueFoot f = sue_foot();
    if (f.inside && g(0xA6F5C) != 0 && (mem::obj3<uint8_t>(0xABC5D) > 1 || mem::obj3<uint8_t>(0xABC5B) == 0)) return false;
    if (f.inside && !depth_supported()) return false;
    // Größenstufe erst nach der Karte bekannt: hier nur prüfen, ob das Handle der heutigen und jeder
    // möglichen Stufe belegt ist, wäre zu teuer; das Original prüft gar nicht. Leeres Handle → Original.
    uint8_t stage = mem::obj3<uint8_t>(0xABC55);
    if (f.inside && g(0xA6F5C) != 0) {
        const uint8_t v = map_value(g(0xA6F5C), mem::obj3<uint8_t>(0xABC5D), mem::obj3_lin(0xA347C), f.x, f.y);
        const uint8_t lo = mem::obj3<uint8_t>(0xABC61);
        if (v >= lo) stage = uint8_t((int32_t(v - lo) * int32_t(g(0xA6F58))) / int32_t(mem::obj3<uint8_t>(0xABC5B)));
    }
    const uint32_t idx = uint32_t(mem::obj3<uint16_t>(0xA0A5C + 6u * stage)) + mem::obj3<uint8_t>(0x86823) + (rd<uint8_t>(g(kPc)) & 3u);
    return rd<uint32_t>(g(0xA6838) + 4u * idx) != 0;
}

// 0x1BF00: 'RW'-Kopf q (Art +2, a +4, n +6, b +8, c +0xA) in einen 'SW'-Kopf umbauen (b +2, c +4,
// a +0xA, n +0xC, (Art + 1) << 8 an +0xE) und hinter das Bild zeigen (n · 4/8/4/6 + 0x10). Art > 3:
// +0xE bleibt, Rückgabe q.
static uint32_t rw_to_sw(uint32_t q) {
    const uint16_t kind = rd<uint16_t>(q + 2), a = rd<uint16_t>(q + 4), n = rd<uint16_t>(q + 6);
    const uint16_t b = rd<uint16_t>(q + 8), c = rd<uint16_t>(q + 0x0A);
    wr<uint16_t>(q, 0x5753), wr<uint16_t>(q + 2, b), wr<uint16_t>(q + 4, c);
    wr<uint16_t>(q + 0x0A, a), wr<uint16_t>(q + 0x0C, n);
    if (kind > 3) return q;
    static constexpr uint32_t kStep[] = {4, 8, 4, 6};
    wr<uint16_t>(q + 0x0E, uint16_t((kind + 1) << 8));
    return q + n * kStep[kind] + 0x10;
}

// 0x3F MAKE_MASK h1 h2: Bilder der Handles h1..h2 ins Sprite-Format umbauen. Typ 0 → 0x0A (Kopf
// umstellen, Pixel 0 und 0xFF tauschen), 'RW' Art < 4 → 'SW' (0x1BF00), 'RW' Art ≥ 4 → 'SW' Art 5
// mit u16 +4 Unterbildern, die als neue Handles ab h2 + 1 eingetragen werden. Leere Handles werden
// übersprungen. Andere Typen (Fehler), Debug-Ausgabe ([0xA6F94] Bit 4) und h2 = 0xFFFF
// übernimmt das Original.
void op_make_mask(Regs &) {
    const uint16_t first = take<uint16_t>(), last = take<uint16_t>();
    uint16_t next = uint16_t(last + 1);
    const uint32_t table = g(0xA6838);
    for (uint32_t h = first; h <= last; ++h) {
        const uint32_t p = rd<uint32_t>(table + 4 * h);
        if (p == 0) continue;
        if (rd<uint16_t>(p) == 0) {
            const uint16_t w = rd<uint16_t>(p + 4), ht = rd<uint16_t>(p + 6);
            wr<uint16_t>(p, 0x0A), wr<uint16_t>(p + 2, rd<uint16_t>(p + 8)), wr<uint16_t>(p + 4, rd<uint16_t>(p + 0x0A));
            wr<uint16_t>(p + 0x0A, w), wr<uint16_t>(p + 0x0C, ht), wr<uint16_t>(p + 0x0E, 0);
            auto *d = static_cast<uint8_t *>(mem::ptr(p + 0x10));
            for (uint32_t i = 0, n = uint32_t(w) * ht; i < n; ++i) d[i] = d[i] == 0 ? 0xFF : d[i] == 0xFF ? 0 : d[i];
        } else if (rd<uint16_t>(p + 2) < 4) {
            rw_to_sw(p);
        } else {
            const uint16_t n = rd<uint16_t>(p + 4);
            wr<uint16_t>(p, 0x5753), wr<uint16_t>(p + 0x0E, 0x500), wr<uint16_t>(p + 0x0A, n);
            uint32_t q = p + 0x10;
            for (uint16_t i = n; i; --i) {
                wr<uint32_t>(table + 4u * next++, q);
                q = rw_to_sw(q);
            }
        }
    }
}
// Fehlerfrei nur, wenn jedes Bild im Bereich Typ 0 oder 'RW' hat, wenn es an die Reihe kommt; ein
// doppelt eingetragenes Bild ist dann schon umgebaut.
static bool make_mask_ok() {
    if (mem::obj3<uint8_t>(0xA6F94) & 0x10) return false;
    const uint32_t pc = g(kPc), table = g(0xA6838);
    const uint16_t first = rd<uint16_t>(pc), last = rd<uint16_t>(pc + 2);
    if (last == 0xFFFF) return false;
    std::vector<uint32_t> seen;
    for (uint32_t h = first; h <= last; ++h) {
        const uint32_t p = rd<uint32_t>(table + 4 * h);
        if (p == 0) continue;
        const uint16_t t = rd<uint16_t>(p);
        if ((t != 0 && t != 0x5752) || std::find(seen.begin(), seen.end(), p) != seen.end()) return false;
        seen.push_back(p);
    }
    return true;
}
static void make_mask_ranges(uint32_t pc, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    const uint32_t table = g(0xA6838);
    uint32_t start = 0, size = 0;
    if (mem::containing_block(table, &start, &size)) out.push_back({start, size});
    else out.push_back({table, 4u * 0x10000});
    for (uint32_t h = rd<uint16_t>(pc), last = rd<uint16_t>(pc + 2); h <= last && h < 0xFFFF; ++h) {
        const uint32_t p = rd<uint32_t>(table + 4 * h);
        if (p && mem::containing_block(p, &start, &size)) out.push_back({start, size});
        else if (p) out.push_back({p, 0x10});
    }
}

// 0x15 REMAP_PIC h d: Farben des Bildes h um d verschieben. Wo die Pixel liegen, hängt vom Typ ab:
//   0       Pixel ab +0x10, u16 +4 × u16 +6; 0xFF bleibt, sonst + d
//   0x0A    Pixel ab +0x10, s16 +0xC × s16 +0xA
//   'RW'    u16 +2 Art: 0–3 überspringt u16 +6 Einträge zu 4/8/4/6 Byte + 0x10; 4 eine Folge von
//           u16 +4 Unterköpfen (Art +2, Anzahl +6, gleiche Schritte, Art > 3 ohne Schritt)
//   'SW'    (u16 +0xE & 0xF00): 1/3 → 4, 2 → 8, 4 → 6 Byte je s16 +0xC, 5 eine Folge von s16 +0xA
//           Unterköpfen (Art +0xE, Anzahl s16 +0xC)
// Bei 'RW'/'SW' reicht der Bereich bis zum Ende des Speicherblocks (0x28A60). Außer bei Typ 0:
// 0 bleibt, 0xFF wird d, sonst + d, und ein Ergebnis 0 wird 0xFF.
// Leeres Handle, unbekannter Typ und Arten, bei denen die Engine ein zufälliges EAX als Länge nimmt,
// übernimmt das Original, ebenso unsinnige Längen.
struct Remap {
    uint32_t start = 0, count = 0;
    uint8_t delta = 0;
    bool keep_zero = true;
};
static bool remap_plan(uint32_t pc, Remap &m) {
    const uint32_t p = rd<uint32_t>(g(0xA6838) + 4u * rd<uint16_t>(pc));
    if (p == 0) return false;
    m.delta = rd<uint8_t>(pc + 2);
    const uint16_t t = rd<uint16_t>(p);
    auto skip_rest = [&](uint32_t skip) { m.start = p + skip, m.count = engine_block_size(p) - skip; };
    if (t == 0) {
        m.keep_zero = false, m.start = p + 0x10;
        m.count = uint32_t(rd<uint16_t>(p + 4)) * rd<uint16_t>(p + 6);
    } else if (t == 0x0A) {
        m.start = p + 0x10, m.count = uint32_t(int32_t(rd<int16_t>(p + 0x0C)) * rd<int16_t>(p + 0x0A));
    } else if (t == 0x5752) {
        static constexpr uint32_t kStep[] = {4, 8, 4, 6};
        const uint16_t kind = rd<uint16_t>(p + 2);
        if (kind > 4) return false;
        if (kind < 4) {
            skip_rest(rd<uint16_t>(p + 6) * kStep[kind] + 0x10);
        } else {
            skip_rest(0x10);
            for (uint32_t i = rd<uint16_t>(p + 4); i; --i) {
                const uint16_t k = rd<uint16_t>(m.start + 2);
                if (k > 3) continue;
                const uint32_t step = rd<uint16_t>(m.start + 6) * kStep[k] + 0x10;
                m.count -= step, m.start += step;
            }
        }
    } else if (t == 0x5753) {
        auto step_of = [](uint16_t f) -> int32_t {
            switch (f & 0x0F00) {
                case 0x100: case 0x300: return 4;
                case 0x200: return 8;
                case 0x400: return 6;
                default: return 0;
            }
        };
        const uint16_t f = rd<uint16_t>(p + 0x0E);
        if ((f & 0x0F00) == 0x500) {
            const int32_t n = rd<int16_t>(p + 0x0A);
            if (n < 0) return false;
            skip_rest(0x10);
            for (int32_t i = n; i; --i) {
                const int32_t k = step_of(rd<uint16_t>(m.start + 0x0E));
                if (!k) continue;
                const uint32_t step = uint32_t(int32_t(rd<int16_t>(m.start + 0x0C)) * k + 0x10);
                m.count -= step, m.start += step;
            }
        } else if (const int32_t k = step_of(f)) {
            skip_rest(uint32_t(int32_t(rd<int16_t>(p + 0x0C)) * k + 0x10));
        } else {
            return false;
        }
    } else {
        return false;
    }
    return m.count <= 0x400000;  // höchstens 4 MiB; negative Längen liefen im Original fast endlos
}
void op_remap_pic(Regs &) {
    Remap m;
    remap_plan(g(kPc), m);
    g(kPc) += 3;
    auto *d = static_cast<uint8_t *>(mem::ptr(m.start));
    for (uint32_t i = 0; i < m.count; ++i) {
        uint8_t &c = d[i];
        if (!m.keep_zero) {
            if (c != 0xFF) c = uint8_t(c + m.delta);
        } else if (c == 0xFF) {
            c = m.delta;
        } else if (c != 0) {
            c = uint8_t(c + m.delta);
            if (c == 0) c = 0xFF;
        }
    }
}

// Fälle, die das Original übernimmt: Fehlerpfade und RETURN ohne GOSUB (Prozess endet).
bool script_covers(uint32_t id) {
    switch (id) {
        case 0x14BD0:  // RETURN: Prozessende neben anderen nur, wenn ein Prozess sofort bereit ist
            return pfield(kGosubDepth) != 0 || rd<uint32_t>(proc()) == proc() || ready_process(next_process(), proc()) != 0;
        case 0x14D20: return pfield(kGosubDepth) < kStackMax;     // GOSUB
        case 0x14C80: return pfield(kForDepth) < kStackMax;       // FOR
        case 0x135F0: return g(kFreeList) != 0;                   // START_PROCESS: kein freier Datensatz
        case 0x14DC0:  // KILL_PROCESS: sich selbst neben anderen beenden wechselt den Prozess
            return rd<uint8_t>(g(kPc)) != pfield(0x08) || rd<uint32_t>(proc()) == proc() ||
                   ready_process(next_process(), proc()) != 0;
        // Prozesswechsel: nur wenn ohne Warten und ohne Wartefunktion ein Prozess bereit ist
        case 0x130C0: return ready_process(proc()) != 0;
        case 0x16F60: return ready_process(next_process()) != 0;
        case 0x13BD0: return debug_ok();
        case 0x1BAE0: case 0x1BB70: return scroll_cmd_ok();
        case 0x15320: return wait_button_ok(1, true);
        case 0x15390: return wait_button_ok(1, false);
        case 0x15400: return wait_button_ok(2, true);
        case 0x15470: return wait_button_ok(2, false);
        case 0x16B50: return wait_sample_ok();
        case 0x15720: case 0x17D00: return pfield(kForDepth) != 0;  // NEXT, BREAK
        case 0x15D30: return rd<uint32_t>(sprite(rd<uint8_t>(g(kPc))) + 0x38) != 0;  // SET_ACTUAL_SPRITE
        case 0x168B0: case 0x16AD0: return rd<uint32_t>(cur_sprite()) != 0;  // aktuelles Sprite leer
        case 0x16920: return rd<uint32_t>(cur_sprite()) != 0 && handle_head(rd<uint16_t>(g(kPc))) != 0;
        case 0x166F0: return handle_head(rd<uint16_t>(g(kPc) + 1)) != 0 && depth_supported();
        case 0x173B0: return rd<uint32_t>(cur_sprite()) != 0 && depth_supported();
        case 0x16CD0: return set_text_fits();
        case 0x154E0: return rd<uint32_t>(cur_sprite()) != 0 && handle_head(rd<uint16_t>(g(kPc))) != 0 && depth_supported();
        case 0x16C10: return int32_t(g(0xA6F58)) < 20;
        case 0x138A0: return copy_pal_ok();
        case 0x1BC20: return make_mask_ok();
        case 0x15DA0: return set_map_ok(kEbene);
        case 0x16180: return set_map_ok(kMausArea);
        case 0x16400: return set_size_ok();
        case 0x157B0: case 0x15860: return true;
        case 0x16F50: return examine_menu_ok();
        case 0x139A0: return copy_virtual_fits(copy_virtual_pic());
        case 0x16E80: return rd<uint16_t>(walkpoints_target()) <= 20 && walk_ok(walkpoints_target());
        case 0x18B50: return sue_step_ok();
        case 0x15FF0: return mem::obj3<uint16_t>(0xABA28) < 4;
        case 0x158F0: { Remap m; return remap_plan(g(kPc), m); }
        default: return true;
    }
}

// Für den Prüfmodus: Prozessdatensatz und die Variablen, die der Befehl am PC nennt.
void script_ranges(uint32_t id, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    if (proc()) out.push_back({proc(), 0x128});
    const uint32_t pc = g(kPc);
    auto var_at = [&](uint32_t off) { out.push_back({var_addr(rd<uint16_t>(pc + off)), 4}); };
    switch (id) {
        case 0x136E0: case 0x13840: case 0x17CA0: case 0x17D50: case 0x14C50: var_at(0); break;
        case 0x16E50: var_at(4); break;
        case 0x17C10: case 0x186C0: var_at(0), var_at(2); break;
        case 0x17C60: var_at(4); break;
        case 0x18720: case 0x18750: case 0x18AF0: case 0x18B20: case 0x16A60:
            out.push_back({sprite(rd<uint8_t>(pc)), kSpriteSize});
            break;
        case 0x168B0: case 0x16AD0: case 0x16920: out.push_back({cur_sprite(), kSpriteSize}); break;
        case 0x166F0: case 0x173B0: case 0x154E0: case 0x18B50: {
            Regs t{};
            t.eax = id == 0x166F0 ? sprite(rd<uint8_t>(pc)) : id == 0x18B50 ? mem::obj3_lin(kSue) : cur_sprite();
            if (id == 0x18B50) out.push_back({mem::obj3_lin(0xABC55), 1});
            sprite_list_ranges(t, out);
            out.push_back({mem::obj3_lin(0xA6870), 4});
            break;
        }
        case 0x1BC20: make_mask_ranges(pc, out); break;
        case 0x15DA0: set_map_ranges(kEbene, out); break;
        case 0x16180: set_map_ranges(kMausArea, out); break;
        case 0x16400:
            out.push_back({mem::obj3_lin(0xABA24), 4}), out.push_back({mem::obj3_lin(0xA347C), 4 * 0x400});
            out.push_back({mem::obj3_lin(0xA6F5C), 4}), out.push_back({mem::obj3_lin(0xABC5B), 7});
            walk_ranges(g(0xA682C), out);
            break;
        case 0x139A0: copy_virtual_ranges(out); break;
        case 0x157B0: case 0x15860: out.push_back({mem::obj3_lin(0x94A44), 0x40 * 0x300}); break;
        case 0x18270: case 0x182D0: out.push_back({sample_slot(rd<uint16_t>(pc)), kSlotSize}); break;
        case 0x17DB0: case 0x17E50:
            out.push_back({mem::obj3_lin(0xABC62), 1}), out.push_back({mem::obj3_lin(0xABC36), 1});
            break;
        case 0x17E90: case 0x17ED0:
            for (uint32_t a : {0x8681Du, 0x8681Eu, 0x85C88u, 0xABC38u}) out.push_back({mem::obj3_lin(a), 1});
            break;
        case 0x16E80: out.push_back({mem::obj3_lin(0xA682C), 4}), walk_ranges(walkpoints_target(), out); break;
        case 0x17EF0: case 0x17FC0: case 0x183E0: case 0x18090: case 0x18180: case 0x184B0: case 0x18680:
            out.push_back({sample_slot(rd<uint16_t>(pc)), kSlotSize});
            break;
        case 0x158F0: {
            Remap m;
            // ganzer Block, damit ein Fehler in der Längenrechnung nicht auch den Vergleich verkürzt
            uint32_t start = 0, size = 0;
            if (!remap_plan(pc, m)) break;
            if (mem::containing_block(m.start, &start, &size)) out.push_back({start, size});
            else if (m.count) out.push_back({m.start, m.count});
            break;
        }
        case 0x1BAE0: case 0x1BB70: scroll_ranges(out); break;
        case 0x13BD0: {
            const uint8_t sub = rd<uint8_t>(pc);
            if (sub == 0x02) out.push_back({mem::obj3_lin(0x9273C), 30 * 0x128});
            if (sub == 0x06) {
                const uint32_t s = mem::obj3_lin(kTextSprite);
                out.push_back({s, kSpriteSize}), out.push_back({mem::obj3_lin(0xABC51), 1});
                out.push_back({mem::obj3_lin(0xA0DD4), 600});
                if (const uint32_t prev = rd<uint32_t>(s)) out.push_back({prev + 4, 4}), out.push_back({rd<uint32_t>(s + 4), 4});
            }
            if (sub == 0x07) {  // Zeilen (gekürzt), Textbild-Block, Textvariablen, Sprite-Liste
                out.push_back({mem::obj3_lin(0xA0DD4), 600}), out.push_back({mem::obj3_lin(0xABC51), 1});
                out.push_back({mem::obj3_lin(0xAB958), 0x46});
                uint32_t start, size;
                if (g(0xA6F8C) && mem::containing_block(g(0xA6F8C), &start, &size)) out.push_back({start, size});
                Regs t{mem::obj3_lin(0xAB958), 0, 0, 0, 0, 0, 0};
                sprite_list_ranges(t, out);
                const uint32_t s = mem::obj3_lin(0xAB958);
                if (const uint32_t prev = rd<uint32_t>(s)) out.push_back({prev + 4, 4}), out.push_back({rd<uint32_t>(s + 4), 4});
            }
            if (sub == 0x08) view_ranges(out);  // 0x23DA0 und was es aufruft
            if (sub == 0x1A) out.push_back({mem::obj3_lin(0x949EC), 4}), out.push_back({mem::obj3_lin(0xABA2E), 2});
            break;
        }
        case 0x15CC0: {
            const uint32_t s = sprite(rd<uint8_t>(pc));
            out.push_back({s, kSpriteSize});
            if (const uint32_t prev = rd<uint32_t>(s)) out.push_back({prev + 4, 4}), out.push_back({rd<uint32_t>(s + 4), 4});
            break;
        }
        default: break;
    }
}

}  // namespace bs::ersatz
