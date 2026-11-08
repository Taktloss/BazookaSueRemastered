// Selbsttest der Ersatzfunktionen mit Zufallsfällen (BS_ERSATZ=selbsttest, docs/ersatz.md).
// Läuft beim ersten Haken im Spiel; Original und Ersatz bekommen dieselben Eingaben.
#include <cstring>
#include <random>
#include <vector>

#include "ersatz/ersatz.h"
#include "platform/log.h"
#include "runtime/memory.h"

namespace bs::ersatz {
namespace {

constexpr uint32_t kTarget = 0x868BC, kDirtyList = 0x868C0;
constexpr int kStride = 220, kRows = 90;

struct Row {
    int start, len;
    bool holes;
    std::vector<uint8_t> px;
};

// Sprite im Format fmt (0 = ungepackt, 1–4 zeilenweise) in Gastspeicher schreiben.
uint32_t make_sprite(std::mt19937 &rng, int fmt, bool mirrored, int sw, int sh) {
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    std::vector<Row> rows(static_cast<size_t>(sh));
    const int max_start = fmt == 3 ? 63 : sw - 1;
    for (Row &r : rows) {
        r.start = rnd(0, std::min(max_start, sw - 1));
        r.len = rnd(0, sw - r.start);
        if (fmt == 1 || fmt == 3) r.len = std::min(r.len, 255);
        r.holes = rnd(0, 1);
        for (int i = 0; i < r.len; ++i) r.px.push_back(uint8_t(rnd(0, 3) ? rnd(1, 255) : 0));
    }
    static constexpr int kEntry[] = {0, 4, 8, 4, 6};
    std::vector<uint8_t> out(6);
    const uint16_t head[3] = {uint16_t(sw), uint16_t(sh), uint16_t(fmt << 8 | (mirrored ? 1 : 0))};
    std::memcpy(out.data(), head, 6);
    if (fmt == 0) {
        for (int i = 0; i < sw * sh; ++i) out.push_back(uint8_t(rnd(0, 2) ? rnd(1, 255) : 0));
    } else {
        const size_t table = out.size();
        out.resize(table + size_t(sh) * kEntry[fmt]);
        for (int y = 0; y < sh; ++y) {
            const Row &r = rows[size_t(y)];
            const size_t e = table + size_t(y) * kEntry[fmt];
            const uint32_t off = uint32_t(out.size() - e);
            uint8_t *p = &out[e];
            auto put16 = [](uint8_t *d, uint32_t v) { d[0] = uint8_t(v), d[1] = uint8_t(v >> 8); };
            auto put32 = [&](uint8_t *d, uint32_t v) { put16(d, v), put16(d + 2, v >> 16); };
            switch (fmt) {
                case 1: put16(p, off | (r.holes ? 0x8000 : 0)), p[2] = uint8_t(r.start), p[3] = uint8_t(r.len); break;
                case 2: put32(p, off | (r.holes ? 0x80000000u : 0)), put16(p + 4, uint32_t(r.start)), put16(p + 6, uint32_t(r.len)); break;
                case 3: put32(p, off | uint32_t(r.len) << 17 | uint32_t(r.start) << 25 | (r.holes ? 0x80000000u : 0)); break;
                default: put16(p, uint32_t(r.start) | (r.holes ? 0x8000 : 0)), put32(p + 2, (off - 2) | uint32_t(r.len) << 20); break;
            }
            out.insert(out.end(), r.px.begin(), r.px.end());
        }
    }
    const uint32_t lin = mem::alloc_block(uint32_t(out.size()));
    std::memcpy(mem::ptr(lin), out.data(), out.size());
    return lin;
}

}  // namespace

void run_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    // eigener Zielpuffer; die Bereichsliste (0x26660) bleibt währenddessen aus
    const uint32_t buf = mem::alloc_block(6 + kStride * kRows);
    const uint16_t stride = kStride;
    std::memcpy(mem::ptr(buf), &stride, 2);
    const uint32_t old_target = mem::obj3<uint32_t>(kTarget), old_list = mem::obj3<uint32_t>(kDirtyList);
    mem::obj3<uint32_t>(kTarget) = buf;
    mem::obj3<uint32_t>(kDirtyList) = 0;
    int cases = 0, bad = 0;
    for (uint32_t id : {0x27710u, 0x27AA0u})
        for (int fmt = 0; fmt <= 4; ++fmt)
            for (int mir = 0; mir <= 1; ++mir)
                for (int n = 0; n < 200; ++n) {
                    for (int i = 0; i < kStride * kRows; ++i) static_cast<uint8_t *>(mem::ptr(buf + 6))[i] = uint8_t(rnd(0, 255));
                    const int sw = rnd(1, 120), sh = rnd(1, 40);
                    const uint32_t spr = make_sprite(rng, fmt, mir, sw, sh);
                    const int skip = rnd(0, sw - 1), w = rnd(1, sw - skip), row0 = rnd(0, sh - 1), h = rnd(1, sh - row0);
                    const int x = rnd(0, kStride - w), y = rnd(0, kRows - h);
                    const Regs r{spr, uint32_t(y), uint32_t(skip), uint32_t(x), 0x11111111, 0x22222222, 0x33333333};
                    ++cases;
                    if (!check_call(id, r, {uint32_t(row0), uint32_t(w), uint32_t(h)})) ++bad;
                    mem::free_block(spr);
                }
    mem::obj3<uint32_t>(kTarget) = old_target;
    mem::obj3<uint32_t>(kDirtyList) = old_list;
    mem::free_block(buf);
    log::info("Selbsttest Sprite-Kopieren: %d Fälle, %d Abweichungen", cases, bad);
}

}  // namespace bs::ersatz
