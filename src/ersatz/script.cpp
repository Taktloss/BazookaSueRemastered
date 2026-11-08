// Ersatz einfacher Skriptbefehle der VM (docs/formats/code.md §2/§3, docs/ersatz.md).
//
// Die Hauptschleife (0x13045, 0x1300E) hat den PC schon hinter den Opcode gesetzt; jeder Befehl
// liest seine Operanden und schiebt [0xA6848] selbst weiter. Beide Aufrufstellen laden danach EAX
// neu, die übrigen Register sichern die Handler [B]; der Ersatz lässt die Register unverändert.
// Fehlerpfade (Stapelüberlauf, NEXT ohne FOR) und das Prozessende bei RETURN ohne GOSUB
// übernimmt das Original (`script_covers`).
#include <cstring>

#include "ersatz/ersatz.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

// VM-Zustand [B]
constexpr uint32_t kPointX = 0xA6830, kPointY = 0xA6834;
constexpr uint32_t kForReturn = 0xA683C, kForCount = 0xA6840;  // innerste FOR-Schleife
constexpr uint32_t kVars = 0xA6844, kPc = 0xA6848, kBase = 0xA6860, kProcess = 0xA6868;
constexpr uint32_t kFadeLevel = 0xABC52;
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

// Bedingter Sprung: Bedingung erfüllt → PC = Basis + Ziel, sonst Ziel überspringen
void branch(bool taken) {
    if (taken) g(kPc) = g(kBase) + rd<uint32_t>(g(kPc));
    else g(kPc) += 4;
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
// 0x0A RETURN (nur mit GOSUB-Tiefe > 0)
void op_return(Regs &) {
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

// Fälle, die das Original übernimmt: Fehlerpfade und RETURN ohne GOSUB (Prozess endet).
bool script_covers(uint32_t id) {
    switch (id) {
        case 0x14BD0: return pfield(kGosubDepth) != 0;            // RETURN
        case 0x14D20: return pfield(kGosubDepth) < kStackMax;     // GOSUB
        case 0x14C80: return pfield(kForDepth) < kStackMax;       // FOR
        case 0x15720: case 0x17D00: return pfield(kForDepth) != 0;  // NEXT, BREAK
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
        default: break;
    }
}

}  // namespace bs::ersatz
