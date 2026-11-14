// Ersatz der Sprite-Verwaltung der Engine (docs/ersatz.md).
//
// Objektliste [B]: doppelt verkettet über +0 (vorheriges) und +4 (nächstes), absteigend nach
// Priorität (u16 +0x36). Kopf ist der Datensatz bei 0x8682C, das Ende der bei 0x86874. Ein
// Sprite ist in der Liste, wenn +0 ≠ 0.
// Lage: +0x0E/+0x12 x/y, +0x26/+0x2A Breite/Höhe; zuletzt ausgegeben: +0x1E/+0x22 und +0x2E/+0x32.
#include <algorithm>
#include <cstring>

#include "ersatz/ersatz.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

constexpr uint32_t kHead = 0x8682C;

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
uint32_t prev(uint32_t s) { return rd<uint32_t>(s); }
uint32_t next(uint32_t s) { return rd<uint32_t>(s + 4); }
uint16_t prio(uint32_t s) { return rd<uint16_t>(s + 0x36); }
int32_t i32(uint32_t s, uint32_t off) { return rd<int32_t>(s + off); }

// s hinter a einhängen
void link_after(uint32_t s, uint32_t a) {
    wr<uint32_t>(s, a);
    wr<uint32_t>(s + 4, next(a));
    wr<uint32_t>(a + 4, s);
    wr<uint32_t>(next(s), s);
}

// 0x27120: neues Sprite einsortieren und seinen Bereich ausgeben. Suche ab dem Kopf, solange die
// eigene Priorität kleiner ist; dann eins zurück, falls der gefundene nicht größer ist.
void insert_new(uint32_t s) {
    uint32_t a = mem::obj3_lin(kHead);
    if (prio(a) > prio(s))
        do a = next(a);
        while (prio(s) < prio(a));
    if (prio(a) <= prio(s) && prev(a) != 0) a = prev(a);
    link_after(s, a);
    wr<uint32_t>(s + 0x08, 0);
    wr<int32_t>(s + 0x1E, i32(s, 0x0E));
    wr<int32_t>(s + 0x22, i32(s, 0x12));
    wr<int32_t>(s + 0x2E, i32(s, 0x26));
    wr<int32_t>(s + 0x32, i32(s, 0x2A));
    update_area(i32(s, 0x0E), i32(s, 0x12), i32(s, 0x26), i32(s, 0x2A), false);
}

}  // namespace

void insert_sprite(uint32_t s) { insert_new(s); }

// 0x271B0: Sprite (EAX) nach Priorität neu einordnen und ausgeben. Alter und neuer Bereich gehen
// als ein Rechteck hinaus, wenn es nicht größer ist als beide zusammen, sonst einzeln (der alte
// nur gesammelt).
void place_sprite(Regs &r) {
    const uint32_t s = r.eax;
    if (prev(s) == 0) return insert_new(s);
    uint32_t to = 0;
    if (prio(prev(s)) < prio(s)) {  // nach vorn: hinter den letzten mit Priorität ≥ eigener
        to = s;
        do to = prev(to);
        while (prio(s) > prio(to));
    } else if (prio(s) < prio(next(s))) {  // nach hinten: hinter den letzten mit größerer Priorität
        to = s;
        while (prio(s) < prio(next(to))) to = next(to);
    }
    if (to) {
        wr<uint32_t>(prev(s) + 4, next(s));
        wr<uint32_t>(next(s), prev(s));
        link_after(s, to);
    }
    const int32_t x = i32(s, 0x0E), y = i32(s, 0x12), w = i32(s, 0x26), h = i32(s, 0x2A);
    const int32_t ox = i32(s, 0x1E), oy = i32(s, 0x22), ow = i32(s, 0x2E), oh = i32(s, 0x32);
    wr<int32_t>(s + 0x1E, x);
    wr<int32_t>(s + 0x22, y);
    const int32_t ux = ox < x ? ox : x, uy = oy < y ? oy : y;
    const int32_t uw = std::max(ox + ow, x + w) - ux, uh = std::max(oy + oh, y + h) - uy;
    const int32_t both = int32_t(uint32_t(w) * uint32_t(h) + uint32_t(ow) * uint32_t(oh));
    if (int32_t(uint32_t(uh) * uint32_t(uw)) <= both) {
        update_area(ux, uy, uw, uh, false);
    } else {
        update_area(ox, oy, ow, oh, true);
        update_area(x, y, w, h, false);
    }
    wr<int32_t>(s + 0x2E, w);
    wr<int32_t>(s + 0x32, h);
}

// Für den Prüfmodus: das Sprite und alle Datensätze der Liste (Kopf bis Ende).
void sprite_list_ranges(const Regs &r, std::vector<std::pair<uint32_t, uint32_t>> &out) {
    out.push_back({r.eax, 0x46});
    const uint32_t head = mem::obj3_lin(kHead), end = mem::obj3_lin(0x86874);
    out.push_back({head, 0x46});
    out.push_back({end, 0x46});
    uint32_t p = next(head);
    for (int guard = 0; p && p != end && guard < 1024; ++guard, p = next(p))
        if (p != r.eax) out.push_back({p, 0x46});
}

}  // namespace bs::ersatz
