// Selbsttest der Ersatzfunktionen mit Zufallsfällen (BS_ERSATZ=selbsttest, docs/ersatz.md).
// Läuft beim ersten Haken im Spiel; Original und Ersatz bekommen dieselben Eingaben.
#include <algorithm>
#include <cstring>
#include <functional>
#include <iterator>
#include <random>
#include <vector>

#include "ersatz/ersatz.h"
#include "gfx/vesa.h"
#include "input/mouse.h"
#include "platform/log.h"
#include "runtime/memory.h"

namespace bs::ersatz {
void run_script_selftest();
void run_process_selftest();
void run_place_selftest();
void run_sprite_cmd_selftest();
void run_remap_selftest();
void run_table_selftest();
void run_sue_step_selftest();
void run_make_mask_selftest();
void run_free_helpers_selftest();
void run_sound_selftest();
void run_pcx_selftest();
void run_walk_selftest();
void run_copy_virtual_selftest();
void run_debug_selftest();
void run_switch_selftest();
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


// ---- FLC-Bilder (0x202E0) ----

struct Bytes {
    std::vector<uint8_t> v;
    void b(int x) { v.push_back(uint8_t(x)); }
    void w(int x) { b(x), b(x >> 8); }
    void d(uint32_t x) { w(int(x)), w(int(x >> 16)); }
};

// Ein Unter-Chunk der Art type mit gültigen Daten für einen Film fw × fh.
std::vector<uint8_t> make_chunk(std::mt19937 &rng, int type, int fw, int fh) {
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    Bytes o;
    switch (type) {
        case 4:
        case 11: {  // Palette: Pakete aus Sprung, Anzahl (0 = 256), Farben
            const int packets = rnd(1, 3);
            o.w(packets);
            int idx = 0;
            for (int i = 0; i < packets; ++i) {
                const int skip = rnd(0, 20), n = idx + skip >= 256 ? 1 : rnd(1, std::min(60, 256 - idx - skip));
                const bool all = rnd(0, 15) == 0 && idx == 0 && i == 0;
                o.b(all ? 0 : skip), o.b(all ? 0 : n);
                for (int k = 0; k < (all ? 256 : n) * 3; ++k) o.b(rnd(0, 255));
                idx += all ? 256 : skip + n;
                if (idx >= 256) {
                    o.v[0] = uint8_t(i + 1);  // Paketanzahl kürzen
                    break;
                }
            }
            break;
        }
        case 7: {  // DELTA_FLC: Zeilen mit Wortpaketen
            const size_t at = o.v.size();
            o.w(0);
            int y = 0, lines = 0;
            while (y < fh && lines < rnd(1, fh)) {
                if (rnd(0, 2) == 0 && y + 1 < fh) {
                    const int k = rnd(1, std::min(8, fh - y - 1));
                    o.w(0x10000 - k);  // Zeilen überspringen
                    y += k;
                }
                if (rnd(0, 4) == 0) o.w(0x8000 | rnd(0, 255));  // letztes Pixel der Zeile
                const int packets = rnd(0, 4);
                o.w(packets);
                for (int x = 0, i = 0; i < packets; ++i) {
                    const int skip = std::min(rnd(0, 10), fw - x) & ~1;
                    x += skip;
                    const int room = (fw - x) / 2;
                    const int n = room ? rnd(1, std::min(room, 20)) : 0;
                    o.b(skip);
                    if (n > 0 && rnd(0, 1)) {  // Anzahl 0 liest die Engine als Wiederholung
                        o.b(n);
                        for (int k = 0; k < 2 * n; ++k) o.b(rnd(0, 255));
                    } else {
                        o.b(-n), o.w(rnd(0, 0xFFFF));
                    }
                    x += 2 * n;
                }
                ++y, ++lines;
            }
            o.v[at] = uint8_t(lines), o.v[at + 1] = uint8_t(lines >> 8);
            break;
        }
        case 12: {  // DELTA_FLI in der Lesart der Engine: Spaltenversatz, Paketanzahl, Pakete
            const int y0 = rnd(0, fh - 1), lines = rnd(1, fh - y0);
            o.w(y0), o.w(lines);
            for (int l = 0; l < lines; ++l) {
                int x = rnd(0, std::min(20, fw - 1));
                const int packets = rnd(0, 4);
                o.b(x), o.b(packets);
                for (int i = 0; i < packets; ++i) {
                    const int skip = rnd(0, std::min(10, fw - x));
                    x += skip;
                    const int n = fw - x ? rnd(1, std::min(fw - x, 40)) : 0;
                    o.b(skip);
                    if (n > 0 && rnd(0, 1)) {
                        o.b(n);
                        for (int k = 0; k < n; ++k) o.b(rnd(0, 255));
                    } else {
                        o.b(-n), o.b(rnd(0, 255));
                    }
                    x += n;
                }
            }
            break;
        }
        case 15:  // BYTE_RUN: je Zeile Läufe, die genau die Filmbreite füllen
            for (int y = 0; y < fh; ++y) {
                o.b(0);
                for (int x = 0; x < fw;) {
                    const int n = rnd(1, std::min(fw - x, 100));
                    if (rnd(0, 1)) {
                        o.b(n), o.b(rnd(0, 255));
                    } else {
                        o.b(-n);
                        for (int k = 0; k < n; ++k) o.b(rnd(0, 255));
                    }
                    x += n;
                }
            }
            break;
        case 16:
            for (int k = 0; k < fw * fh; ++k) o.b(rnd(0, 255));
            break;
        default: break;  // 13 (BLACK) und unbekannte Arten ohne Daten
    }
    return o.v;
}

void put32(uint32_t lin, uint32_t v) { std::memcpy(mem::ptr(lin), &v, 4); }
void put16(uint32_t lin, uint16_t v) { std::memcpy(mem::ptr(lin), &v, 2); }

}  // namespace

void run_flc_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    static constexpr int kTypes[] = {4, 11, 7, 12, 13, 15, 16, 18};
    int cases = 0, bad = 0;
    for (int n = 0; n < 3000; ++n) {
        const int fw = rnd(1, 60) * 2, fh = rnd(1, 50);
        const int iw = rnd(20, 160), ih = rnd(10, 100);
        const bool fast = rnd(0, 2) == 0 && fw <= iw && fh <= ih;
        // Bild: optional ein Präfix-Chunk 0xF100, dann 0xF1FA mit 1–3 Unter-Chunks
        Bytes f;
        if (rnd(0, 3) == 0) {
            f.d(8), f.w(0xF100), f.w(0);
        }
        const size_t head = f.v.size();
        const int chunks = rnd(1, 3);
        f.d(0), f.w(0xF1FA), f.w(chunks), f.d(0), f.d(0);
        for (int c = 0; c < chunks; ++c) {
            const int type = kTypes[rnd(0, int(sizeof kTypes / sizeof *kTypes) - 1)];
            const std::vector<uint8_t> data = make_chunk(rng, type, fw, fh);
            f.d(uint32_t(6 + data.size())), f.w(type);
            f.v.insert(f.v.end(), data.begin(), data.end());
        }
        const uint32_t size = uint32_t(f.v.size() - head);
        std::memcpy(&f.v[head], &size, 4);
        f.v.resize(f.v.size() + 64);  // Lesereserve wie in einer Datei

        const uint32_t data = mem::alloc_block(uint32_t(f.v.size()));
        std::memcpy(mem::ptr(data), f.v.data(), f.v.size());
        const uint32_t img = mem::alloc_block(uint32_t(6 + iw * ih));
        put16(img, uint16_t(iw)), put16(img + 2, uint16_t(ih));
        for (int i = 0; i < iw * ih; ++i) static_cast<uint8_t *>(mem::ptr(img + 6))[i] = uint8_t(rnd(0, 255));
        const uint32_t pal = mem::alloc_block(3 * 600);
        for (int i = 0; i < 3 * 600; ++i) static_cast<uint8_t *>(mem::ptr(pal))[i] = uint8_t(rnd(0, 255));
        const uint32_t rec = mem::alloc_block(0xC0);
        for (int i = 0; i < 0xC0; ++i) static_cast<uint8_t *>(mem::ptr(rec))[i] = uint8_t(rnd(0, 255));
        put32(rec + 0x02, data);
        put16(rec + 0x6B, uint16_t(fw)), put16(rec + 0x6D, uint16_t(fh));
        put32(rec + 0x53, img);
        put32(rec + 0x5B, rnd(0, 7) ? pal : 0);
        put32(rec + 0x3F, uint32_t(rnd(0, 7) ? rnd(1, 300) : rnd(-5, 0)));
        if (fast) {
            put32(rec + 0x23, uint32_t(rnd(0, iw - fw))), put32(rec + 0x27, uint32_t(rnd(0, ih - fh)));
            put32(rec + 0x2B, 0), put32(rec + 0x2F, 0), put32(rec + 0x33, uint32_t(fw)), put32(rec + 0x37, uint32_t(fh));
            *static_cast<uint8_t *>(mem::ptr(rec + 0x3B)) = 0;
        } else {
            const int sx = rnd(0, fw - 1), sy = rnd(0, fh - 1);
            put32(rec + 0x2B, uint32_t(sx)), put32(rec + 0x2F, uint32_t(sy));
            put32(rec + 0x33, uint32_t(rnd(1, fw - sx))), put32(rec + 0x37, uint32_t(rnd(1, fh - sy)));
            put32(rec + 0x23, uint32_t(rnd(-30, iw + 10))), put32(rec + 0x27, uint32_t(rnd(-30, ih + 10)));
            *static_cast<uint8_t *>(mem::ptr(rec + 0x3B)) = uint8_t(rnd(0, 1) ? 0 : rnd(0, 255));
        }
        ++cases;
        if (!check_call(0x202E0, Regs{rec, 0x11111111, 0x22222222, 0x33333333, 0x44444444, 0x55555555, 0x66666666}, {}))
            ++bad;
        for (uint32_t b : {rec, pal, img, data}) mem::free_block(b);
    }
    log::info("Selbsttest FLC: %d Fälle, %d Abweichungen", cases, bad);
}

void run_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    // eigener Zielpuffer; die Bereichsliste (0x26660) bleibt währenddessen aus
    const uint32_t buf = mem::alloc_block(6 + kStride * kRows);
    const uint16_t dims[2] = {kStride, kRows};  // Breite, Höhe (0x27540 schneidet darauf zu)
    std::memcpy(mem::ptr(buf), dims, 4);
    const uint32_t old_target = mem::obj3<uint32_t>(kTarget), old_list = mem::obj3<uint32_t>(kDirtyList);
    mem::obj3<uint32_t>(kTarget) = buf;
    mem::obj3<uint32_t>(kDirtyList) = 0;
    int cases = 0, bad = 0;
    for (uint32_t id : {0x27710u, 0x27AA0u, 0x27540u})
        for (int fmt = 0; fmt <= 4; ++fmt)
            for (int mir = 0; mir <= 1; ++mir)
                for (int n = 0; n < 200; ++n) {
                    for (int i = 0; i < kStride * kRows; ++i) static_cast<uint8_t *>(mem::ptr(buf + 6))[i] = uint8_t(rnd(0, 255));
                    const int sw = rnd(1, 120), sh = rnd(1, 40);
                    const uint32_t spr = make_sprite(rng, fmt, mir, sw, sh);
                    const int skip = rnd(0, sw - 1), w = rnd(1, sw - skip), row0 = rnd(0, sh - 1), h = rnd(1, sh - row0);
                    // 0x27540 schneidet selbst zu: Lage auch teils oder ganz außerhalb
                    const bool clip = id == 0x27540u;
                    const int x = clip ? rnd(-w - 5, kStride + 5) : rnd(0, kStride - w);
                    const int y = clip ? rnd(-h - 5, kRows + 5) : rnd(0, kRows - h);
                    const Regs r{spr, uint32_t(y), uint32_t(skip), uint32_t(x), 0x11111111, 0x22222222, 0x33333333};
                    ++cases;
                    if (!check_call(id, r, {uint32_t(row0), uint32_t(w), uint32_t(h)})) ++bad;
                    mem::free_block(spr);
                }
    mem::obj3<uint32_t>(kTarget) = old_target;
    mem::obj3<uint32_t>(kDirtyList) = old_list;
    mem::free_block(buf);
    log::info("Selbsttest Sprite-Kopieren: %d Fälle, %d Abweichungen", cases, bad);
    run_flc_selftest();
    // Helligkeit (0x23A40) und DAC (0x23CF0): beliebige Bytes, Stufen 0–130
    cases = bad = 0;
    const uint32_t src = mem::alloc_block(768), dst = mem::alloc_block(768);
    for (int n = 0; n < 500; ++n) {
        for (int i = 0; i < 768; ++i) static_cast<uint8_t *>(mem::ptr(src))[i] = uint8_t(rnd(0, 255));
        const uint32_t count = uint32_t(rnd(0, 256)), level = uint32_t(rnd(0, 7) ? rnd(0, 130) : 64);
        ++cases;
        if (!check_call(0x23A40, Regs{count, dst, 0xABCD0000u | level, src, 0x11111111, 0x22222222, 0x33333333}, {}))
            ++bad;
        const uint32_t first = uint32_t(rnd(0, 255));
        ++cases;
        if (!check_call(0x23CF0, Regs{src, uint32_t(rnd(0, 256 - int(first))) | 0x12340000u, 0x55555555, first | 0x77770000u,
                                      0x11111111, 0x22222222, 0x33333333},
                        {}))
            ++bad;
    }
    // Tönung (0x23AF0): zufällige Gewichte [0x868C8..CE], Stufen 0–64, auch an Ort und Stelle und
    // überlappend; FADE_PAL mit beiden Schaltern
    uint8_t saved_w[7];
    std::memcpy(saved_w, &mem::obj3<uint8_t>(0x868C8), 7);
    for (int n = 0; n < 1500; ++n) {
        for (int i = 0; i < 768; ++i) static_cast<uint8_t *>(mem::ptr(src))[i] = uint8_t(rnd(0, 255));
        for (int i = 0; i < 7; ++i) mem::obj3<uint8_t>(0x868C8 + uint32_t(i)) = uint8_t(rnd(0, 3) ? rnd(0, 40) : rnd(0, 255));
        const uint32_t count = uint32_t(rnd(0, 9) ? rnd(0, 250) : rnd(251, 256)), level = uint32_t(rnd(0, 64));
        const int where = rnd(0, 3);  // 0/1: eigenes Ziel, 2: an Ort und Stelle, 3: um 1–5 Byte versetzt
        const uint32_t to = where < 2 ? dst : src + (where == 3 ? uint32_t(rnd(1, 5)) : 0);
        ++cases;
        if (!check_call(0x23AF0, Regs{count | 0xABCD0000u, to, level | 0x55550000u, src, 0x11111111, 0x22222222, 0x33333333}, {}))
            ++bad;
    }
    {
        const uint32_t pal = mem::obj3_lin(0x94A44);
        std::vector<uint8_t> keep(0x40 * 0x300);
        std::memcpy(keep.data(), mem::ptr(pal), keep.size());
        const uint8_t f94 = mem::obj3<uint8_t>(0xA6F94), f95 = mem::obj3<uint8_t>(0xA6F95);
        // eigener Variablenblock: zur Zeit des Selbsttests ist [0xA6844] noch leer
        const uint32_t vars_saved = mem::obj3<uint32_t>(0xA6844), vars = mem::alloc_block(0x20);
        mem::obj3<uint32_t>(0xA6844) = vars;
        const uint32_t g_var4 = vars + 0x10;
        for (int n = 0; n < 80; ++n) {
            for (int i = 0; i < 768; ++i) static_cast<uint8_t *>(mem::ptr(pal))[i] = uint8_t(rnd(0, 63));
            for (int i = 0; i < 7; ++i) mem::obj3<uint8_t>(0x868C8 + uint32_t(i)) = uint8_t(rnd(0, 40));
            mem::obj3<uint8_t>(0xA6F94) = uint8_t(rnd(0, 255)), mem::obj3<uint8_t>(0xA6F95) = uint8_t(rnd(0, 255));
            // FADE_PAL_OPT (0x15860) mit var[4] Bit 0 zufällig
            const bool opt = n % 2;
            if (opt) *static_cast<uint8_t *>(mem::ptr(g_var4)) = uint8_t(rnd(0, 255));
            ++cases;
            if (!check_call(opt ? 0x15860 : 0x157B0, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
        }
        std::memcpy(mem::ptr(pal), keep.data(), keep.size());
        mem::obj3<uint8_t>(0xA6F94) = f94, mem::obj3<uint8_t>(0xA6F95) = f95;
        mem::obj3<uint32_t>(0xA6844) = vars_saved;
        mem::free_block(vars);
    }
    std::memcpy(&mem::obj3<uint8_t>(0x868C8), saved_w, 7);
    mem::free_block(src), mem::free_block(dst);
    log::info("Selbsttest Palette: %d Fälle, %d Abweichungen", cases, bad);
    run_script_selftest();
    run_process_selftest();
    run_place_selftest();
    run_sprite_cmd_selftest();
    run_remap_selftest();
    run_table_selftest();
    run_sue_step_selftest();
    run_make_mask_selftest();
    run_free_helpers_selftest();
    run_sound_selftest();
    run_pcx_selftest();
    run_walk_selftest();
    run_copy_virtual_selftest();
    run_debug_selftest();
    run_switch_selftest();
}

// Textausgabe mit den beiden Schriften der Engine (0x867E0 Systemschrift, 0xA102C) [B: Aufrufer
// 0x1452E, 0x1EAB5]. Erst möglich, wenn das Spiel sie geladen hat; false bis dahin.
bool run_text_selftest() {
    std::vector<uint32_t> fonts;
    for (uint32_t f : {0x867E0u, 0xA102Cu}) {
        const uint32_t *p = &mem::obj3<uint32_t>(f);
        if (p[0] <= 1 && p[1] <= 255 && p[2] != 0 && p[2] <= 64 && p[5] && p[7]) fonts.push_back(f);
    }
    if (fonts.empty()) return false;
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    constexpr int kW = 640, kH = 140;
    const uint32_t buf = mem::alloc_block(6 + kW * kH);
    const int16_t head[2] = {kW, kH};
    std::memcpy(mem::ptr(buf), head, 4);
    const uint32_t old_target = mem::obj3<uint32_t>(kTarget), old_list = mem::obj3<uint32_t>(kDirtyList);
    mem::obj3<uint32_t>(kTarget) = buf;
    mem::obj3<uint32_t>(kDirtyList) = 0;
    static constexpr uint8_t kSpecial[] = {0x84, 0x94, 0x81, 0x8E, 0x99, 0x9A, 0xE1, 0xE4, 0xF6, 0xFC,
                                           0xC4, 0xD6, 0xDC, 0xDF, 1, 9, 31, 200, 255};
    int cases = 0, bad = 0;
    const uint32_t str = mem::alloc_block(32);
    for (uint32_t f : fonts) {
        log::info("Selbsttest Text: Schrift 0x%X (Art %u)", f, mem::obj3<uint32_t>(f));
        const uint32_t font = mem::obj3_lin(f);
        const int32_t h = int32_t(mem::obj3<uint32_t>(f + 8)), base = int32_t(mem::obj3<uint32_t>(f + 0x10));
        for (int n = 0; n < 500; ++n) {
            uint8_t *s = static_cast<uint8_t *>(mem::ptr(str));
            const int len = rnd(0, 12);
            for (int i = 0; i < len; ++i)
                s[i] = rnd(0, 2) ? uint8_t(rnd(32, 126)) : kSpecial[rnd(0, int(sizeof kSpecial) - 1)];
            s[len] = 0;
            for (int i = 0; i < 6 + kW * kH - 6; ++i) static_cast<uint8_t *>(mem::ptr(buf + 6))[i] = uint8_t(rnd(0, 255));
            ++cases;
            if (!check_call(0x224C0, Regs{str, 0x11111111, 0x22222222, font, 0x33333333, 0x44444444, 0x55555555}, {}))
                ++bad;
            const int x = rnd(16, 200), y = base + rnd(0, std::max(0, kH - h - 1));
            const uint32_t key = rnd(0, 1) ? 0xFFFFFFFFu : uint32_t(rnd(1, 255));
            ++cases;
            if (!check_call(0x22820, Regs{uint32_t(x), str, font, uint32_t(y), 0x11111111, 0x22222222, 0x33333333},
                            {uint32_t(rnd(0, 255)), key}))
                ++bad;
        }
    }
    mem::free_block(str);
    mem::obj3<uint32_t>(kTarget) = old_target;
    mem::obj3<uint32_t>(kDirtyList) = old_list;
    mem::free_block(buf);
    log::info("Selbsttest Text: %d Fälle, %d Abweichungen", cases, bad);
    return true;
}

// Einfache Skriptbefehle (script.cpp) mit erzeugtem Bytecode, eigenem Prozessdatensatz und eigenen
// Variablen. Der VM-Zustand wird danach wiederhergestellt. Fälle, die das Original übernimmt
// (script_covers), werden nur gezählt.
void run_script_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto any = [&] { return uint32_t(rng()); };
    static constexpr uint32_t kOps[][2] = {
        {0x02, 0x136E0}, {0x03, 0x13720}, {0x06, 0x13840}, {0x0A, 0x14BD0}, {0x0B, 0x14C50}, {0x0C, 0x14C80},
        {0x0D, 0x14D20}, {0x0E, 0x14DA0}, {0x18, 0x15720}, {0x29, 0x16E50}, {0x2B, 0x16EF0}, {0x2C, 0x16F20},
        {0x33, 0x17C10}, {0x34, 0x17CA0}, {0x35, 0x17D00}, {0x36, 0x17D50}, {0x3B, 0x186C0},
        {0x1C, 0x15D30}, {0x24, 0x168B0}, {0x26, 0x16A60}, {0x4D, 0x16AD0}, {0x45, 0x18720}, {0x46, 0x18750},
        {0x49, 0x18AF0}, {0x4A, 0x18B20}, {0x2E, 0x17310}, {0x2F, 0x17350}, {0x58, 0x17C60}, {0x1B, 0x15CC0}};
    // Sprite-Datensätze (0xA7310 + 0x46·S) und rand()-Startwert werden verändert und zurückgesetzt
    constexpr uint32_t kSpr = 0xA7310, kSprSize = 0x46, kSprCount = 100;
    std::vector<uint8_t> saved_spr(&mem::obj3<uint8_t>(kSpr), &mem::obj3<uint8_t>(kSpr) + kSprSize * kSprCount);
    const uint32_t saved_seed = mem::obj3<uint32_t>(0x90F14), saved_ticks = mem::obj3<uint32_t>(0x8774C);
    const uint32_t pic = mem::alloc_block(16), nb = mem::alloc_block(16);  // nb: Nachbarn für DEL_SPRITE
    const uint32_t saved_cur = mem::obj3<uint32_t>(0xA6F6C), saved_force = mem::obj3<uint32_t>(0xA6870);
    constexpr int kNumVars = 64;
    uint8_t saved_vm[0x3C];
    std::memcpy(saved_vm, &mem::obj3<uint8_t>(0xA6830), sizeof saved_vm);
    const uint8_t saved_fade = mem::obj3<uint8_t>(0xABC52);
    const uint32_t proc = mem::alloc_block(0x128), vars = mem::alloc_block(4 * kNumVars), code = mem::alloc_block(64);
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 12000; ++n) {
        const auto &op = kOps[size_t(n) % std::size(kOps)];
        auto *pp = static_cast<uint32_t *>(mem::ptr(proc));
        for (int i = 0; i < 0x128 / 4; ++i) pp[i] = any();
        pp[0] = pp[1] = proc;  // einziger Prozess im Ring (RETURN ohne GOSUB beendet das Skript)
        pp[0x20 / 4] = uint32_t(rnd(0, 3) ? rnd(0, 19) : rnd(0, 1) ? 0 : 20);  // GOSUB-Tiefe
        pp[0x74 / 4] = uint32_t(rnd(0, 3) ? rnd(0, 19) : rnd(0, 1) ? 0 : 20);  // FOR-Tiefe
        auto *pv = static_cast<int32_t *>(mem::ptr(vars));
        for (int i = 0; i < kNumVars; ++i) pv[i] = rnd(0, 1) ? rnd(-5, 5) : int32_t(any());
        // Operanden: Variablennummern klein halten, Werte oft nah an den Variablen (Gleichheit, Grenzen)
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 64; ++i) pc[i] = uint8_t(any());
        pc[0] = uint8_t(op[0]);
        auto put16 = [&](int off, uint16_t v) { std::memcpy(pc + off, &v, 2); };
        auto put32 = [&](int off, int32_t v) { std::memcpy(pc + off, &v, 4); };
        const uint16_t v1 = uint16_t(rnd(0, kNumVars - 1)), v2 = uint16_t(rnd(0, kNumVars - 1));
        const int32_t near = pv[v1] + rnd(-1, 1);
        const uint8_t sn = uint8_t(rnd(0, int(kSprCount) - 1));
        const uint32_t spr = mem::obj3_lin(kSpr) + kSprSize * sn;
        for (uint32_t i = 0; i < kSprSize; ++i) static_cast<uint8_t *>(mem::ptr(spr))[i] = uint8_t(any());
        for (int i = 0; i < 16; ++i) static_cast<uint8_t *>(mem::ptr(pic))[i] = uint8_t(any());
        const uint32_t pic_ptr = op[0] == 0x1C && !rnd(0, 5) ? 0 : pic + 10, used = rnd(0, 5) ? any() | 1 : 0;
        std::memcpy(mem::ptr(spr + 0x38), &pic_ptr, 4);
        std::memcpy(mem::ptr(spr), &used, 4);
        mem::obj3<uint32_t>(0x90F14) = any(), mem::obj3<uint32_t>(0x8774C) = any();
        switch (op[0]) {
            case 0x1B: {
                // Nachbarn in eigenem Block, Bereich klein und auf dem Feld (die Ausgabe läuft echt)
                pc[1] = sn;
                const uint32_t prev = nb, next = nb + 8;
                for (int i = 0; i < 16; ++i) static_cast<uint8_t *>(mem::ptr(nb))[i] = uint8_t(any());
                if (used) std::memcpy(mem::ptr(spr), &prev, 4);
                std::memcpy(mem::ptr(spr + 4), &next, 4);
                const int32_t area[4] = {rnd(0, 600), rnd(60, 400), rnd(0, 40), rnd(0, 20)};
                std::memcpy(mem::ptr(spr + 0x1E), &area[0], 4), std::memcpy(mem::ptr(spr + 0x22), &area[1], 4);
                std::memcpy(mem::ptr(spr + 0x2E), &area[2], 4), std::memcpy(mem::ptr(spr + 0x32), &area[3], 4);
                mem::obj3<uint32_t>(0xA6F6C) = any();
                break;
            }
            case 0x1C: case 0x26: case 0x45: case 0x46: case 0x49: case 0x4A: case 0x24: pc[1] = sn; break;
            case 0x2E: put32(1, int32_t(any())); break;
            case 0x2F: put32(1, rnd(0, 1) ? rnd(0, 3000) : int32_t(any())), put32(5, rnd(0, 1) ? rnd(0, 3000) : int32_t(any())); break;
            case 0x58: put32(1, rnd(0, 3) ? rnd(-3, 100) : int32_t(any())), put16(5, v1); break;
            case 0x02: case 0x06: case 0x34: case 0x36: put16(1, v1), put32(3, rnd(0, 1) ? near : int32_t(any())); break;
            case 0x0B: put16(1, v1); break;
            case 0x0C: put32(1, rnd(0, 1) ? rnd(0, 3) : int32_t(any())); break;
            case 0x29: put16(5, v1); break;
            case 0x33: case 0x3B: put16(1, v1), put16(3, v2); break;
            default: break;
        }
        // VM-Zustand
        mem::obj3<uint32_t>(0xA6830) = any(), mem::obj3<uint32_t>(0xA6834) = any();
        mem::obj3<uint32_t>(0xA683C) = any();
        mem::obj3<uint32_t>(0xA6840) = uint32_t(rnd(0, 3) ? rnd(0, 3) : int32_t(any()));
        mem::obj3<uint32_t>(0xA6844) = vars;
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        mem::obj3<uint32_t>(0xA6860) = any();
        mem::obj3<uint32_t>(0xA6868) = proc;
        mem::obj3<uint32_t>(0xA6864) = rnd(0, 7) ? spr : any();
        if (op[0] == 0x24 || op[0] == 0x4D || (op[0] == 0x1B && rnd(0, 1))) mem::obj3<uint32_t>(0xA6864) = spr;
        if (!script_covers(op[1])) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(op[1], Regs{any(), any(), any(), any(), any(), any(), any()}, {})) ++bad;
    }
    mem::free_block(code), mem::free_block(vars), mem::free_block(proc), mem::free_block(pic), mem::free_block(nb);
    mem::obj3<uint32_t>(0xA6F6C) = saved_cur, mem::obj3<uint32_t>(0xA6870) = saved_force;
    std::memcpy(&mem::obj3<uint8_t>(kSpr), saved_spr.data(), saved_spr.size());
    mem::obj3<uint32_t>(0x90F14) = saved_seed, mem::obj3<uint32_t>(0x8774C) = saved_ticks;
    std::memcpy(&mem::obj3<uint8_t>(0xA6830), saved_vm, sizeof saved_vm);
    mem::obj3<uint8_t>(0xABC52) = saved_fade;
    log::info("Selbsttest Skriptbefehle: %d Fälle, %d Abweichungen (%d Fehlerfälle dem Original überlassen)", cases, bad,
              skipped);
}

// START_PROCESS/KILL_PROCESS auf dem echten Prozessfeld (30 × 0x128 ab 0x9273C): zufälliger Ring,
// Freiliste mit dem Rest (manchmal leer), Nummern aus kleinem Bereich (auch doppelt). Feld und
// VM-Zustand werden danach wiederhergestellt.
void run_process_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    constexpr uint32_t kProcs = 0x9273C, kSize = 0x128, kCount = 30;
    std::vector<uint8_t> saved(&mem::obj3<uint8_t>(kProcs), &mem::obj3<uint8_t>(kProcs) + kSize * kCount);
    uint8_t saved_vm[0x3C];
    std::memcpy(saved_vm, &mem::obj3<uint8_t>(0xA6830), sizeof saved_vm);
    const uint32_t base = mem::obj3_lin(kProcs), code = mem::alloc_block(16);
    auto rec = [&](int i) { return base + kSize * uint32_t(i); };
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 4000; ++n) {
        for (uint32_t i = 0; i < kSize * kCount; ++i) static_cast<uint8_t *>(mem::ptr(base))[i] = uint8_t(rng());
        std::vector<int> order(kCount);
        for (int i = 0; i < int(kCount); ++i) order[size_t(i)] = i;
        std::shuffle(order.begin(), order.end(), rng);
        const int ring = rnd(1, 8), free = rnd(0, 3) ? int(kCount) - ring : 0;
        for (int i = 0; i < ring; ++i) {
            const uint32_t p = rec(order[size_t(i)]);
            w32(p, rec(order[size_t((i + ring - 1) % ring)]));
            w32(p + 4, rec(order[size_t((i + 1) % ring)]));
            w32(p + 8, uint32_t(rnd(0, 10)));
        }
        for (int i = 0; i < free; ++i) w32(rec(order[size_t(ring + i)]) + 4, i + 1 < free ? rec(order[size_t(ring + i + 1)]) : 0);
        const bool start = n & 1;
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 16; ++i) pc[i] = uint8_t(rng());
        pc[0] = start ? 0x01 : 0x0F;
        if (!start) pc[1] = uint8_t(rnd(0, 11));
        for (uint32_t a = 0xA6830; a < 0xA686C; a += 4) mem::obj3<uint32_t>(a) = uint32_t(rng());
        mem::obj3<uint32_t>(0xA684C) = free ? rec(order[size_t(ring)]) : 0;
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        mem::obj3<uint32_t>(0xA6868) = rec(order[size_t(rnd(0, ring - 1))]);
        const uint32_t id = start ? 0x135F0 : 0x14DC0;
        // Sich selbst neben anderen beenden wechselt den Prozess: mit den zufälligen Wartezeiten und
        // Wartefunktionen hier nie ausführen (das prüft run_switch_selftest mit eigenem Modell)
        const uint32_t cur = mem::obj3<uint32_t>(0xA6868);
        uint32_t own;
        std::memcpy(&own, mem::ptr(cur + 8), 4);
        if (!script_covers(id) || (!start && ring > 1 && pc[1] == own)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(id, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code);
    std::memcpy(&mem::obj3<uint8_t>(kProcs), saved.data(), saved.size());
    std::memcpy(&mem::obj3<uint8_t>(0xA6830), saved_vm, sizeof saved_vm);
    log::info("Selbsttest Prozessbefehle: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// Prozesswechsel (0x130C0), YIELD, Prozessende in RETURN/KILL_PROCESS, WAIT_*BUTTON_*, WAIT_SAMPLE:
// zufällige Prozessringe mit Wartezeiten an den Grenzen (gerade abgelaufen, ein Takt fehlt, Beginn
// in der Zukunft) und Wartefunktionen, zufällige Maustasten und Sample-Slots. Ob der Fall ohne
// Warten und ohne Wartefunktion auskommt, sagt hier ein eigenes Modell aus dem Aufbau des Rings
// voraus (nicht `script_covers`, damit ein Fehler dort auffällt): Nur dann laufen Original und
// Ersatz; widerspricht `script_covers`, zählt das als Abweichung.
void run_switch_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    constexpr uint32_t kProcs = 0x9273C, kSize = 0x128, kCount = 30, kSlots = 0xA447C, kSlotBytes = 0x1D * 21;
    struct Save {
        uint32_t at, size;
        std::vector<uint8_t> data;
    };
    std::vector<Save> saved = {{kProcs, kSize * kCount, {}}, {0xA6830, 0x3C, {}}, {0x8774C, 4, {}}, {0x86944, 12, {}},
                               {0xABC50, 1, {}},             {0xA6F94, 1, {}},    {0x85C89, 1, {}}, {kSlots, kSlotBytes, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.at), &mem::obj3<uint8_t>(v.at) + v.size);
    uint32_t saved_buttons;
    int mx, my;
    input::mouse::state(saved_buttons, mx, my);
    const uint32_t base = mem::obj3_lin(kProcs), code = mem::alloc_block(16);
    auto rec = [&](int i) { return base + kSize * uint32_t(i); };
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    auto rd32 = [](uint32_t a) {
        uint32_t v;
        std::memcpy(&v, mem::ptr(a), 4);
        return v;
    };
    // Wartebeginn und -dauer zur Zeit now; Rückgabe: abgelaufen?
    auto make_wait = [&](uint32_t now, uint32_t at_start, uint32_t at_ticks, int ready_bias) {
        const uint32_t k = rnd(0, 3) ? uint32_t(rnd(1, 100000)) : uint32_t(rng()) | 1;
        const bool ready = rnd(0, 9) < ready_bias;
        uint32_t start, ticks;
        if (ready) switch (rnd(0, 4)) {
                case 0: start = now, ticks = 0; break;
                case 1: start = now - k, ticks = k; break;                             // gerade abgelaufen
                case 2: start = now - k, ticks = uint32_t(rnd(0, 1)) * (k / 2); break;
                case 3: start = now + k, ticks = uint32_t(0) - k; break;               // Beginn in der Zukunft
                default: start = now - k, ticks = k - 1; break;
            }
        else switch (rnd(0, 3)) {
                case 0: start = now - k, ticks = k + 1 ? k + 1 : k; break;             // ein Takt fehlt
                case 1: start = now, ticks = uint32_t(rnd(1, 1000000)); break;
                case 2: start = now - (k >> 1), ticks = 0xFFFFFFFFu; break;
                default: start = now - (k >> 1), ticks = (k >> 1) + uint32_t(rnd(1, 5000)); break;
            }
        w32(at_start, start), w32(at_ticks, ticks);
        return now - start >= ticks;  // (läuft k + 1 über, ist die Dauer doch erreicht)
    };
    // 0x13BD0: DEBUG mit Unterbefehl 0x02 WALK_TO (Wartefunktion setzen, abgeben)
    // 0x1BAE0/0x1BB70: SCROLL_TO/BY bei angezeigtem Text ([0xABC51]): in 50 ms wiederholen, abgeben
    static constexpr uint32_t kIds[] = {0x16F60, 0x130C0, 0x14BD0, 0x14DC0, 0x15320, 0x15390, 0x15400, 0x15470, 0x16B50, 0x13BD0,
                                        0x1BAE0, 0x1BB70, 0x16F50};
    const uint8_t saved_text = mem::obj3<uint8_t>(0xABC51);
    constexpr int kNumIds = int(sizeof kIds / sizeof kIds[0]);
    int cases = 0, bad = 0, skipped = 0, cover_bad = 0;
    for (int n = 0; n < 2000 * kNumIds; ++n) {
        const uint32_t id = kIds[n % kNumIds];
        for (uint32_t i = 0; i < kSize * kCount; ++i) static_cast<uint8_t *>(mem::ptr(base))[i] = uint8_t(rng());
        std::vector<int> order(kCount);
        for (int i = 0; i < int(kCount); ++i) order[size_t(i)] = i;
        std::shuffle(order.begin(), order.end(), rng);
        const int ring = rnd(0, 5) ? rnd(1, 8) : rnd(1, 30), free = rnd(0, 3) ? int(kCount) - ring : 0;
        const uint32_t now = rnd(0, 3) ? uint32_t(rng()) : uint32_t(rnd(0, 3000));
        const int ready_bias = rnd(0, 6);
        std::vector<char> ready(static_cast<size_t>(ring)), fn(static_cast<size_t>(ring));
        for (int i = 0; i < ring; ++i) {
            const uint32_t p = rec(order[size_t(i)]);
            w32(p, rec(order[size_t((i + ring - 1) % ring)]));
            w32(p + 4, rec(order[size_t((i + 1) % ring)]));
            w32(p + 8, uint32_t(rnd(0, 10)));
            ready[size_t(i)] = make_wait(now, p + 0x0C, p + 0x10, ready_bias);
            w32(p + 0x20, uint32_t(rnd(0, 20)));
            w32(p + 0x74, uint32_t(rnd(0, 20)));
            fn[size_t(i)] = rnd(0, 4) == 0;
            w32(p + 0x124, fn[size_t(i)] ? uint32_t(rng()) | 0x10000 : 0);
        }
        for (int i = 0; i < free; ++i) w32(rec(order[size_t(ring + i)]) + 4, i + 1 < free ? rec(order[size_t(ring + i + 1)]) : 0);
        for (uint32_t a = 0xA6830; a < 0xA686C; a += 4) mem::obj3<uint32_t>(a) = uint32_t(rng());
        const int cur = rnd(0, ring - 1);
        const uint32_t curp = rec(order[size_t(cur)]);
        mem::obj3<uint32_t>(0xA684C) = free ? rec(order[size_t(ring)]) : 0;
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        mem::obj3<uint32_t>(0xA6868) = curp;
        mem::obj3<uint32_t>(0x8774C) = now;
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 16; ++i) pc[i] = uint8_t(rng());
        // Maus, Sperre, Sample-Slots
        const uint32_t buttons = rnd(0, 2) ? 0 : uint32_t(rnd(1, 7));
        input::mouse::set_buttons_for_test(buttons);
        const bool locked = rnd(0, 4) == 0;
        mem::obj3<uint8_t>(0xABC50) = locked ? uint8_t(rnd(1, 255)) : 0;
        for (uint32_t i = 0; i < kSlotBytes; ++i) (&mem::obj3<uint8_t>(kSlots))[i] = uint8_t(rng());
        const int slot = rnd(0, 20);
        const bool played = make_wait(now, mem::obj3_lin(kSlots) + 0x1Du * uint32_t(slot) + 0x15,
                                      mem::obj3_lin(kSlots) + 0x1Du * uint32_t(slot) + 0x19, rnd(0, 10));
        const uint8_t flags = uint8_t(rng()), sound = rnd(0, 3) ? uint8_t(rnd(1, 255)) : 0;
        mem::obj3<uint8_t>(0xA6F94) = flags, mem::obj3<uint8_t>(0x85C89) = sound;
        // Modell: erster bereiter Prozess ab first (count Stück) hat keine Wartefunktion
        auto fast = [&](int first, int count, int forced) {
            for (int i = 0; i < count; ++i) {
                const int k = (first + i) % ring;
                if (k == forced || ready[size_t(k)]) return !fn[size_t(k)];
            }
            return false;
        };
        bool ok = true;
        switch (id) {
            case 0x16F60: ok = fast(cur + 1, ring, -1); break;
            case 0x1BAE0: case 0x1BB70: {  // der laufende Prozess wartet danach 50 ms
                mem::obj3<uint8_t>(0xABC51) = uint8_t(rnd(1, 255));
                const char own = ready[size_t(cur)];
                ready[size_t(cur)] = 0;
                ok = fast(cur + 1, ring, -1);
                ready[size_t(cur)] = own;
                break;
            }
            case 0x16F50: {  // EXAMINE_MENU: danach Wartefunktion 0x17020 wie WALK_TO beim DEBUG-Fall
                const char own = fn[size_t(cur)];
                fn[size_t(cur)] = 1;
                ok = fast(cur + 1, ring, -1);
                fn[size_t(cur)] = own;
                break;
            }
            case 0x13BD0: {  // der laufende Prozess hat danach die Wartefunktion von WALK_TO
                pc[1] = 0x02;
                const char own = fn[size_t(cur)];
                fn[size_t(cur)] = 1;
                ok = fast(cur + 1, ring, -1);
                fn[size_t(cur)] = own;
                break;
            }
            case 0x130C0: ok = fast(cur, ring, -1); break;
            case 0x14BD0:
                if (rnd(0, 2)) w32(curp + 0x20, 0);
                ok = rd32(curp + 0x20) != 0 || ring == 1 || fast(cur + 1, ring - 1, -1);
                break;
            case 0x14DC0: {
                const uint32_t own = rd32(curp + 8);
                if (rnd(0, 3)) pc[1] = uint8_t(own);
                ok = pc[1] != own || ring == 1 || fast(cur + 1, ring - 1, -1);
                break;
            }
            case 0x16B50:
                pc[1] = uint8_t(slot), pc[2] = 0;
                ok = buttons == 0 && ((flags & 4) || sound == 0 || played || fast(cur + 1, ring, cur));
                break;
            default: {
                const uint32_t mask = id == 0x15320 || id == 0x15390 ? 1 : 2;
                const bool down = id == 0x15320 || id == 0x15400;
                ok = (!locked && ((buttons & mask) != 0) == down) || fast(cur + 1, ring, cur);
                break;
            }
        }
        if (script_covers(id) != ok) {
            ++cover_bad;
            if (cover_bad <= 5) log::warn("Selbsttest Prozesswechsel: Abdeckung von 0x%X weicht vom Modell ab (Fall %d)", id, n);
            continue;
        }
        if (!ok) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(id, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.at), v.data.data(), v.size);
    input::mouse::set_buttons_for_test(saved_buttons);
    mem::obj3<uint8_t>(0xABC51) = saved_text;
    log::info("Selbsttest Prozesswechsel: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad + cover_bad, skipped);
}

// TEXT_SHOW (DEBUG 0x07): eigene 8-Bit-Schrift als Textschrift 0xA1054, zufällige Zeilen (auch mit
// Umlauten, leer, zu lang für die Ansicht), Ansichtsgrenzen und Punkt, Textsprite neu oder schon
// angezeigt; die echte Sprite-Liste wird nach jedem Fall zurückgesetzt.
static void debug_text_show_cases(std::mt19937 &rng, int &cases, int &bad, int &skipped) {
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> keep = {{0xA1054, 0x28, {}}, {0xA7310, 256 * 0x46, {}}, {0x8682C, 0x46, {}}, {0x86874, 0x46, {}}};
    for (Save &v : keep) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    // eigene 8-Bit-Schrift (Art 1) ab Zeichen 32: Glyphen mit zufälligen Pixeln (auch 0 = durchsichtig),
    // manche fehlen (Umlaut-Ersatz), Vorschub- und Versatztabelle oder feste Breite
    const uint32_t fdata = mem::alloc_block(0x10000), ftab = mem::alloc_block(224 * 4), fadv = mem::alloc_block(224 * 2),
                   fxo = mem::alloc_block(224 * 2);
    const uint32_t bm = mem::alloc_block(0x30000), code = mem::alloc_block(8);
    auto setup_font = [&]() {
        const uint32_t f = mem::obj3_lin(0xA1054);
        auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
        auto w16 = [](uint32_t a, uint16_t v) { std::memcpy(mem::ptr(a), &v, 2); };
        const uint32_t h = uint32_t(rnd(6, 16)), row = 16;
        for (uint32_t i = 0; i < 0x10000; ++i) *static_cast<uint8_t *>(mem::ptr(fdata + i)) = rnd(0, 2) ? uint8_t(rng()) : 0;
        for (uint32_t c = 0; c < 224; ++c) {
            const bool missing = rnd(0, 9) == 0 && (c + 32 == 0xE4 || c + 32 == 0xF6 || c + 32 == 0xFC || c + 32 == 0xDF ||
                                                     c + 32 == 0xC4 || c + 32 == 0xD6 || c + 32 == 0xDC || rnd(0, 3) == 0);
            w32(ftab + 4 * c, missing ? 0 : uint32_t(rnd(1, 12)) | uint32_t(rnd(0, 0x10000 - int(h * row) - 16)) << 16);
            w16(fadv + 2 * c, uint16_t(rnd(0, 14))), w16(fxo + 2 * c, uint16_t(rnd(-2, 2)));
        }
        w32(f, 1), w32(f + 4, 32), w32(f + 8, h), w32(f + 0x0C, uint32_t(rnd(4, 12))), w32(f + 0x10, uint32_t(rnd(0, int(h))));
        w32(f + 0x14, fdata), w32(f + 0x18, row), w32(f + 0x1C, ftab), w32(f + 0x20, rnd(0, 1) ? fadv : 0), w32(f + 0x24, rnd(0, 1) ? fxo : 0);
    };
    static constexpr uint8_t kChars[] = {0x84, 0x94, 0x81, 0x8E, 0x99, 0x9A, 0xE1, ' ', '!', '?', '.', 0x15, 0xF0};
    for (int n = 0; n < 600; ++n) {
        for (int i = 0; i < 6; ++i) {
            const uint32_t line = mem::obj3_lin(0xA0DD4) + 0x64u * uint32_t(i);
            const int len = rnd(0, 3) == 0 ? 0 : rnd(1, rnd(0, 4) ? 30 : 99);
            for (int k = 0; k < len; ++k)
                *static_cast<uint8_t *>(mem::ptr(line + uint32_t(k))) =
                    rnd(0, 5) ? uint8_t(rnd(0, 1) ? rnd('a', 'z') : rnd('A', 'Z')) : kChars[rnd(0, int(sizeof kChars) - 1)];
            *static_cast<uint8_t *>(mem::ptr(line + uint32_t(len))) = 0;
        }
        const int x0 = rnd(0, 100), y0 = rnd(0, 100);
        mem::obj3<int32_t>(0xABCA4) = x0, mem::obj3<int32_t>(0xABCAC) = x0 + rnd(rnd(0, 5) ? 100 : 0, 640);
        mem::obj3<int32_t>(0xABC98) = y0, mem::obj3<int32_t>(0xABC9C) = y0 + rnd(50, 480);
        mem::obj3<int32_t>(0xA6830) = rnd(-100, 800), mem::obj3<int32_t>(0xA6834) = rnd(-100, 600);
        mem::obj3<uint8_t>(0xABC51) = uint8_t(rnd(0, 1));
        mem::obj3<uint32_t>(0xA6F8C) = rnd(0, 9) ? bm : 0;
        // eigene Liste: Kopf (Priorität 0xFFFF), 0–4 Sprites aus der Tabelle mit fallender Priorität,
        // eventuell das Textsprite (schon angezeigt), Ende (0)
        const uint32_t ts = mem::obj3_lin(0xAB958), head = mem::obj3_lin(0x8682C), end = mem::obj3_lin(0x86874);
        auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
        auto w16 = [](uint32_t a, uint16_t v) { std::memcpy(mem::ptr(a), &v, 2); };
        std::memset(mem::ptr(ts), 0, 0x46);
        mem::obj3<uint32_t>(0xAB990) = 0;
        std::vector<std::pair<uint16_t, uint32_t>> list;
        for (int k = 0, m = rnd(0, 4); k < m; ++k) {
            const uint32_t sp = mem::obj3_lin(0xA7310) + 0x46u * uint32_t(rnd(2, 255));
            if (std::none_of(list.begin(), list.end(), [&](auto &e) { return e.second == sp; }))
                list.push_back({uint16_t(rnd(1, 0x1FF)), sp});
        }
        const bool shown = rnd(0, 1) && mem::obj3<uint32_t>(0xA6F8C);
        if (shown) {
            w32(ts + 0x1E, uint32_t(rnd(0, 400))), w32(ts + 0x22, uint32_t(rnd(0, 300)));
            w32(ts + 0x2E, uint32_t(rnd(0, 300))), w32(ts + 0x32, uint32_t(rnd(0, 100)));
            mem::obj3<uint16_t>(0xAB98E) = 0xFE, mem::obj3<uint32_t>(0xAB990) = bm;
            list.push_back({0xFE, ts});
        }
        std::sort(list.begin(), list.end(), [](auto &a, auto &b) { return a.first > b.first; });
        w16(head + 0x36, 0xFFFF), w16(end + 0x36, 0);
        uint32_t prev = head;
        w32(head, 0);
        for (auto [pr, sp] : list) {
            if (sp != ts) w16(sp + 0x36, pr);
            w32(prev + 4, sp), w32(sp, prev), prev = sp;
        }
        w32(prev + 4, end), w32(end, prev), w32(end + 4, 0);
        if (n % 20 == 0) setup_font();
        for (uint32_t i = 0; i < 0x30000; i += 4) {
            const uint32_t v = uint32_t(rng());
            std::memcpy(mem::ptr(bm + i), &v, 4);
        }
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        pc[0] = 0x07;
        mem::obj3<uint32_t>(0xA6848) = code;
        if (!script_covers(0x13BD0)) ++skipped;
        else {
            ++cases;
            if (!check_call(0x13BD0, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
        }
        for (size_t k = 1; k < keep.size(); ++k) std::memcpy(&mem::obj3<uint8_t>(keep[k].addr), keep[k].data.data(), keep[k].size);
    }
    mem::free_block(code), mem::free_block(bm), mem::free_block(fxo), mem::free_block(fadv), mem::free_block(ftab), mem::free_block(fdata);
    for (const Save &v : keep) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
}

// DEBUG (0x13BD0) ohne WALK_TO: NOPs, TEXT_CLEAR mit eingehängtem oder leerem Textsprite,
// SCROLL_FOLLOW mit zufälligem Punkt, Scroll-Rest und Merkern in der aktuellen Ansicht (0x23DA0
// läuft in beiden Läufen als Original), SUE_POS_STORE, nicht ersetzte Unterbefehle (Abdeckung).
void run_debug_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xAB958, 0x46, {}}, {0xABC51, 1, {}}, {0xA0DD4, 600, {}}, {0x949EC, 4, {}},
                               {0xABA2E, 6, {}}, {0xABC57, 1, {}}, {0xABC5F, 1, {}}, {0x86918, 4, {}}, {0xABC6C, 0x7C, {}},
                               {0xABEF6, 0xD, {}}, {0xA6F78, 0x10, {}}, {0xA6F8C, 4, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    const uint32_t code = mem::alloc_block(8), nb = mem::alloc_block(0x100);
    int cases = 0, bad = 0, skipped = 0;
    set_trace_only(true);
    static constexpr uint8_t kSubs[] = {0x00, 0x0C, 0x06, 0x06, 0x08, 0x08, 0x08, 0x1A, 0x5D, 0x5E, 0x5F, 0x60, 0x33, 0x09};
    for (int n = 0; n < 1800; ++n) {
        // ab 1400: SCROLL_TO/BY (0x1BAE0/0x1BB70) mit zufälligem Ziel, ohne angezeigten Text
        const uint32_t id = n < 1400 ? 0x13BD0 : (n % 2 ? 0x1BAE0 : 0x1BB70);
        const uint8_t sub = kSubs[size_t(n) % sizeof kSubs];
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        pc[0] = sub;
        for (int i = 1; i < 8; ++i) pc[i] = uint8_t(rng());
        mem::obj3<uint32_t>(0xA6848) = code;
        // Punkt oft genau an den Schwellen (200/300 bzw. 140/238 vom Rand der Ansicht)
        auto near = [&](uint32_t view, uint32_t size, int lo, int hi, int wide) {
            const int32_t v = int32_t(mem::obj3<uint32_t>(view)), sz = int32_t(mem::obj3<uint32_t>(size));
            const int edge[] = {lo, hi, sz - lo, sz - hi};
            const int32_t d = rnd(0, 2) ? edge[rnd(0, 3)] + rnd(-1, 1) : rnd(-200, wide);
            return uint32_t(v + d);
        };
        mem::obj3<uint32_t>(0xA6830) = near(0xABCC8, 0xABC90, 200, 300, 1600);
        mem::obj3<uint32_t>(0xA6834) = near(0xABC84, 0xABC94, 140, 238, 900);
        mem::obj3<uint16_t>(0xABA2E) = uint16_t(rng());
        mem::obj3<uint16_t>(0xABA30) = uint16_t(rnd(-300, 300)), mem::obj3<uint16_t>(0xABA32) = uint16_t(rnd(-300, 300));
        mem::obj3<uint8_t>(0xABC57) = uint8_t(rnd(0, 1)), mem::obj3<uint8_t>(0xABC5F) = uint8_t(rnd(0, 1));
        mem::obj3<uint8_t>(0xABC51) = uint8_t(rnd(0, 4) == 0);
        mem::obj3<uint32_t>(0xA6F78) = uint32_t(rng()), mem::obj3<uint32_t>(0xA6F84) = uint32_t(rng());
        for (int k = 0; k < 6; ++k) mem::obj3<uint8_t>(0xA0DD4 + 0x64 * uint32_t(k)) = uint8_t(rnd(0, 2) ? rnd(32, 120) : 0);
        // Textsprite zwischen zwei eigenen Nachbarn, Bereich im Bild
        const uint32_t s = mem::obj3_lin(0xAB958), prev = nb, next = nb + 0x80;
        const int linked = rnd(0, 5);
        auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
        w32(s, linked ? prev : 0), w32(s + 4, next), w32(prev + 4, s), w32(next, s);
        w32(s + 0x1E, uint32_t(rnd(-50, 600))), w32(s + 0x22, uint32_t(rnd(-50, 400)));
        w32(s + 0x2E, uint32_t(rnd(0, 300))), w32(s + 0x32, uint32_t(rnd(0, 200)));
        mem::obj3<uint32_t>(0xAB990) = rnd(0, 3) ? uint32_t(rng()) | 1 : 0;
        mem::obj3<uint32_t>(0xA6F8C) = rnd(0, 5) ? uint32_t(rng()) | 1 : 0;
        if (id != 0x13BD0) {
            mem::obj3<uint8_t>(0xABC51) = 0;
            mem::obj3<int32_t>(0xABCC8) = rnd(0, 300), mem::obj3<int32_t>(0xABC84) = rnd(0, 300);  // Ansichtslage
            const int32_t xy[2] = {rnd(-400, 1600), rnd(-300, 900)};
            std::memcpy(pc, xy, 8);
        }
        if (!script_covers(id)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(id, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    debug_text_show_cases(rng, cases, bad, skipped);
    set_trace_only(false);
    mem::free_block(nb), mem::free_block(code);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest DEBUG: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// Sprite einordnen (0x271B0): eigene Liste zwischen den echten Kopf- und Ende-Datensätzen
// (Priorität 0xFFFF/0 für den Test), zufällige Prioritäten und Rechtecke, Sprite eingehängt oder
// neu. Die Ausgaben des Originals werden nur aufgezeichnet (set_trace_only), sonst zeichnete
// 0x26660 die erfundenen Sprites.
void run_place_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    constexpr uint32_t kRec = 0x46, kMax = 12;
    const uint32_t head = mem::obj3_lin(0x8682C), end = mem::obj3_lin(0x86874);
    uint8_t saved_head[kRec], saved_end[kRec];
    std::memcpy(saved_head, mem::ptr(head), kRec), std::memcpy(saved_end, mem::ptr(end), kRec);
    const uint32_t saved_staging = mem::obj3<uint32_t>(0x868C0);
    const uint8_t saved_draw = mem::obj3<uint8_t>(0xABF02);
    mem::obj3<uint32_t>(0x868C0) = 1, mem::obj3<uint8_t>(0xABF02) = 1;  // Ausgaben gelten als wirksam
    set_trace_only(true);
    const uint32_t nodes = mem::alloc_block(kRec * (kMax + 1));
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    auto w16 = [](uint32_t a, uint16_t v) { std::memcpy(mem::ptr(a), &v, 2); };
    int cases = 0, bad = 0;
    for (int n = 0; n < 4000; ++n) {
        for (uint32_t i = 0; i < kRec * (kMax + 1); ++i) static_cast<uint8_t *>(mem::ptr(nodes))[i] = uint8_t(rng());
        w16(head + 0x36, 0xFFFF), w16(end + 0x36, 0);
        const int k = rnd(1, int(kMax));
        std::vector<uint16_t> pr(size_t(k) + 1);
        for (uint16_t &p : pr) p = uint16_t(rnd(0, 2) ? rnd(1, 8) : rnd(1, 0xFFFE));  // oft gleich
        std::sort(pr.begin(), pr.begin() + k, std::greater<>());
        // Liste: head → nodes[0..k-1] → end; nodes[k] ist das neue Sprite
        uint32_t last = head;
        for (int i = 0; i < k; ++i) {
            const uint32_t p = nodes + kRec * uint32_t(i);
            w16(p + 0x36, pr[size_t(i)]);
            w32(p, last), w32(last + 4, p), last = p;
        }
        w32(last + 4, end), w32(end, last);
        w32(head, 0);
        const bool fresh = rnd(0, 3) == 0;
        const uint32_t s = fresh ? nodes + kRec * uint32_t(k) : nodes + kRec * uint32_t(rnd(0, k - 1));
        if (fresh) w32(s, 0);
        w16(s + 0x36, uint16_t(rnd(0, 2) ? rnd(1, 9) : rnd(1, 0xFFFE)));  // neue Priorität
        for (uint32_t off : {0x0Eu, 0x12u, 0x1Eu, 0x22u}) w32(s + off, uint32_t(rnd(-50, 600)));
        for (uint32_t off : {0x26u, 0x2Au, 0x2Eu, 0x32u}) w32(s + off, uint32_t(rnd(0, 3) ? rnd(0, 120) : rnd(-5, 400)));
        // Grenzfälle der Entscheidung gemeinsam/einzeln: alter Bereich leer, gleich oder angrenzend
        auto r32 = [](uint32_t a) { int32_t v; std::memcpy(&v, mem::ptr(a), 4); return v; };
        switch (rnd(0, 5)) {
            case 0: w32(s + 0x2E, 0); break;
            case 1: w32(s + 0x32, 0); break;
            case 2: for (uint32_t off : {0x0Eu, 0x12u, 0x26u, 0x2Au}) w32(s + off + 0x10, uint32_t(r32(s + off))); break;
            case 3:  // links/rechts daneben, gleiche Höhe
                w32(s + 0x1E, uint32_t(r32(s + 0x0E) + r32(s + 0x26))), w32(s + 0x22, uint32_t(r32(s + 0x12)));
                w32(s + 0x32, uint32_t(r32(s + 0x2A)));
                break;
            case 4:  // darüber/darunter, gleiche Breite
                w32(s + 0x22, uint32_t(r32(s + 0x12) + r32(s + 0x2A))), w32(s + 0x1E, uint32_t(r32(s + 0x0E)));
                w32(s + 0x2E, uint32_t(r32(s + 0x26)));
                break;
            default: break;
        }
        ++cases;
        if (!check_call(0x271B0, Regs{s, 0x11111111, 0x22222222, 0x33333333, 0x44444444, 0x55555555, 0x66666666}, {}))
            ++bad;
    }
    mem::free_block(nodes);
    set_trace_only(false);
    std::memcpy(mem::ptr(head), saved_head, kRec), std::memcpy(mem::ptr(end), saved_end, kRec);
    mem::obj3<uint32_t>(0x868C0) = saved_staging, mem::obj3<uint8_t>(0xABF02) = saved_draw;
    log::info("Selbsttest Sprite einordnen: %d Fälle, %d Abweichungen", cases, bad);
}

// SET_SPRITE, SET_SPRITE_HANDLE, UPDATE_SPRITE: eigene Handles (Typ 0x0A/0x0B/'SW'/ungültig) mit
// kleinen Bildern und Animationsdaten, eigene Ebenen-Daten (roh, Format 0), eigene Sprite-Liste.
// Ausgaben des Originals werden nur aufgezeichnet. Alles wird danach zurückgesetzt.
void run_sprite_cmd_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto any = [&] { return uint32_t(rng()); };
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    auto w16 = [](uint32_t a, uint16_t v) { std::memcpy(mem::ptr(a), &v, 2); };
    auto r32 = [](uint32_t a) { int32_t v; std::memcpy(&v, mem::ptr(a), 4); return v; };
    auto r16 = [](uint32_t a) { int16_t v; std::memcpy(&v, mem::ptr(a), 2); return v; };
    constexpr uint32_t kRec = 0x46, kSprTab = 0xA7310, kSprCount = 100;
    // Sicherung
    std::vector<uint8_t> saved_spr(&mem::obj3<uint8_t>(kSprTab), &mem::obj3<uint8_t>(kSprTab) + kRec * kSprCount);
    uint8_t saved_vm[0x3C];
    std::memcpy(saved_vm, &mem::obj3<uint8_t>(0xA6830), sizeof saved_vm);
    const uint32_t head = mem::obj3_lin(0x8682C), end = mem::obj3_lin(0x86874);
    uint8_t saved_head[kRec], saved_end[kRec];
    std::memcpy(saved_head, mem::ptr(head), kRec), std::memcpy(saved_end, mem::ptr(end), kRec);
    struct Saved { uint32_t addr, size; uint32_t v; };
    std::vector<Saved> vars = {{0xA686C, 4, 0}, {0xABC60, 1, 0}, {0xABA24, 4, 0}, {0xA6870, 4, 0}, {0x868C0, 4, 0}, {0xABF02, 1, 0}};
    for (Saved &v : vars) std::memcpy(&v.v, &mem::obj3<uint8_t>(v.addr), v.size);
    mem::obj3<uint32_t>(0x868C0) = 1, mem::obj3<uint8_t>(0xABF02) = 1;
    set_trace_only(true);
    constexpr int kW = 64, kH = 48;
    const uint32_t handles = mem::alloc_block(4 * 8), heads = mem::alloc_block(8 * 0x200), nodes = mem::alloc_block(kRec * 8);
    const uint32_t level = mem::alloc_block(0x10 + kW * kH), code = mem::alloc_block(16);
    int cases = 0, bad = 0, skipped = 0;
    static constexpr uint32_t kOps[][2] = {{0x23, 0x166F0}, {0x25, 0x16920}, {0x31, 0x173B0}, {0x16, 0x154E0}};
    for (int n = 0; n < 8000; ++n) {
        const auto &op = kOps[size_t(n) % 4];
        // Handles 0–7: Kopf mit Typ, Bezugspunkt, Bild (w, h ≤ 8), Animationsdaten hinter den Pixeln
        for (uint32_t i = 0; i < 8 * 0x200; ++i) static_cast<uint8_t *>(mem::ptr(heads))[i] = uint8_t(any());
        static constexpr uint16_t kTypes[] = {0x0A, 0x0B, 0x0B, 0x5753, 0x0C};
        for (uint32_t h = 0; h < 8; ++h) {
            const uint32_t hd = heads + 0x200 * h;
            w32(handles + 4 * h, rnd(0, 9) ? hd : 0);
            w16(hd, kTypes[rnd(0, 4)]);
            w16(hd + 2, uint16_t(rnd(-20, 20))), w16(hd + 4, uint16_t(rnd(-20, 40)));
            const int pw = rnd(0, 8), ph = rnd(0, 8);
            w16(hd + 0x0A, uint16_t(pw)), w16(hd + 0x0C, uint16_t(ph));
            const uint32_t tail = hd + 0x0A + 6 + uint32_t(pw * ph);
            w16(tail, uint16_t(rnd(0, 4)));                    // aktuelles Bild
            w16(tail + 0x69, uint16_t(rnd(0, 4)));             // letztes Bild
            for (uint32_t off : {0x43u, 0x47u}) w32(tail + off, uint32_t(rnd(-10, 300)));
            for (uint32_t off : {0x4Bu, 0x4Fu}) w32(tail + off, uint32_t(rnd(0, 60)));
        }
        mem::obj3<uint32_t>(0xA6838) = handles;
        // Ebenen-Daten roh oder keine; Raum kW × kH
        for (int i = 0; i < kW * kH; ++i) static_cast<uint8_t *>(mem::ptr(level + 0x10))[i] = uint8_t(rnd(0, 3) ? 0 : rnd(1, 9));
        mem::obj3<uint32_t>(0xA686C) = rnd(0, 3) ? level : 0;
        mem::obj3<uint8_t>(0xABC60) = 0;
        mem::obj3<uint16_t>(0xABA26) = kW, mem::obj3<uint16_t>(0xABA24) = kH;
        // Sprite S im echten Feld, Liste head → nodes → end, S manchmal eingehängt
        const uint8_t sn = uint8_t(rnd(1, int(kSprCount) - 1));
        const uint32_t spr = mem::obj3_lin(kSprTab) + kRec * sn;
        for (uint32_t i = 0; i < kRec; ++i) static_cast<uint8_t *>(mem::ptr(spr))[i] = uint8_t(any());
        for (uint32_t i = 0; i < kRec * 8; ++i) static_cast<uint8_t *>(mem::ptr(nodes))[i] = uint8_t(any());
        w16(head + 0x36, 0xFFFF), w16(end + 0x36, 0), w32(head, 0);
        const int k = rnd(0, 6);
        std::vector<uint32_t> chain;
        std::vector<uint16_t> pr;
        for (int i = 0; i < k; ++i) pr.push_back(uint16_t(rnd(1, 9)));
        std::sort(pr.begin(), pr.end(), std::greater<>());
        for (int i = 0; i < k; ++i) w16(nodes + kRec * uint32_t(i) + 0x36, pr[size_t(i)]), chain.push_back(nodes + kRec * uint32_t(i));
        const bool linked = rnd(0, 3) != 0;
        if (linked) chain.insert(chain.begin() + rnd(0, k), spr);
        uint32_t last = head;
        for (uint32_t c : chain) w32(c, last), w32(last + 4, c), last = c;
        w32(last + 4, end), w32(end, last);
        if (!linked) w32(spr, 0);
        w16(spr + 0x36, uint16_t(rnd(1, 9)));
        const uint32_t sh = rnd(0, 7);  // Bild des Sprites aus Handle sh
        w32(spr + 0x38, heads + 0x200 * sh + 0x0A);
        w32(spr + 0x26, uint32_t(r16(heads + 0x200 * sh + 0x0A))), w32(spr + 0x2A, uint32_t(r16(heads + 0x200 * sh + 0x0C)));
        // Lage: oft genau dort, wohin UPDATE_SPRITE es setzen würde; Bild +0x44 nah am aktuellen
        const int32_t px = rnd(0, 60), py = rnd(0, 50);
        const uint32_t shd = heads + 0x200 * sh;
        if (rnd(0, 2)) w32(spr + 0x0E, uint32_t(px - r16(shd + 2))), w32(spr + 0x12, uint32_t(py - r16(shd + 4)));
        const uint32_t stail = shd + 0x0A + 6 + uint32_t(r16(shd + 0x0A) * r16(shd + 0x0C));
        w16(spr + 0x44, uint16_t(r16(stail) + rnd(-1, 1)));
        if (rnd(0, 3) == 0) w16(spr + 0x44, uint16_t(r16(stail + 0x69))), w16(stail, 1);
        w32(spr + 0x42 - 2, any());
        static_cast<uint8_t *>(mem::ptr(spr + 0x42))[0] = uint8_t(rnd(0, 3));
        for (uint32_t off : {0x1Eu, 0x22u}) w32(spr + off, uint32_t(rnd(0, 300)));
        for (uint32_t off : {0x2Eu, 0x32u}) w32(spr + off, uint32_t(rnd(0, 60)));
        // VM
        for (uint32_t a = 0xA6830; a < 0xA686C; a += 4)
            if (a != 0xA6838 && a != 0xA6844 && a != 0xA6868) mem::obj3<uint32_t>(a) = any();
        mem::obj3<int32_t>(0xA6830) = px, mem::obj3<int32_t>(0xA6834) = py;
        mem::obj3<uint32_t>(0xA6864) = spr;
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 16; ++i) pc[i] = uint8_t(any());
        pc[0] = uint8_t(op[0]);
        if (op[0] == 0x23) pc[1] = sn, w16(code + 2, uint16_t(rnd(0, 7))), pc[4] = uint8_t(rnd(1, 9));
        if (op[0] == 0x25) w16(code + 1, uint16_t(rnd(0, 7)));
        if (op[0] == 0x16) w16(code + 1, uint16_t(rnd(0, 7))), pc[3] = uint8_t(rnd(1, 9));
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        (void)r32;
        if (!script_covers(op[1])) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(op[1], Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code), mem::free_block(level), mem::free_block(nodes), mem::free_block(heads), mem::free_block(handles);
    set_trace_only(false);
    for (const Saved &v : vars) std::memcpy(&mem::obj3<uint8_t>(v.addr), &v.v, v.size);
    std::memcpy(mem::ptr(head), saved_head, kRec), std::memcpy(mem::ptr(end), saved_end, kRec);
    std::memcpy(&mem::obj3<uint8_t>(0xA6830), saved_vm, sizeof saved_vm);
    std::memcpy(&mem::obj3<uint8_t>(kSprTab), saved_spr.data(), saved_spr.size());
    log::info("Selbsttest Sprite-Befehle: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// SET_TEXT (0x16CD0): zufällige Zeichenketten (auch über 99 Zeichen und zu breit), echter
// Textpuffer und echte Schrift. Erst möglich, wenn Schrift [0xA6F8C] und Zielbild [0x868BC] da
// sind; false bis dahin. Puffer und VM werden danach zurückgesetzt.
bool run_set_text_selftest() {
    if (mem::obj3<uint32_t>(0xA6F8C) == 0 || mem::obj3<uint32_t>(0x868BC) == 0) return false;
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    std::vector<uint8_t> saved_buf(&mem::obj3<uint8_t>(0xA0DD4), &mem::obj3<uint8_t>(0xA0DD4) + 600);
    uint8_t saved_vm[0x3C];
    std::memcpy(saved_vm, &mem::obj3<uint8_t>(0xA6830), sizeof saved_vm);
    const uint32_t code = mem::alloc_block(256);
    static constexpr uint8_t kSpecial[] = {0x84, 0x94, 0x81, 0x8E, 0x99, 0x9A, 0xE1, ' ', '!', '?'};
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 3000; ++n) {
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 256; ++i) pc[i] = uint8_t(rng());
        for (int i = 0; i < 600; ++i) mem::obj3<uint8_t>(0xA0DD4 + uint32_t(i)) = uint8_t(rng());
        pc[0] = 0x28;
        // Längen gleich verteilt; schmale Zeichen, damit auch Zeilen über 99 Zeichen und Zeilen knapp
        // an der Breitengrenze vorkommen
        const int len = rnd(0, 140);
        const bool narrow = rnd(0, 1);
        static constexpr uint8_t kNarrow[] = {'i', 'l', '.', ' ', '!', '\'', ',', 'j'};
        for (int i = 0; i < len; ++i)
            pc[1 + i] = narrow ? kNarrow[rnd(0, int(sizeof kNarrow) - 1)]
                        : rnd(0, 4) ? uint8_t(rnd('a', 'z')) : kSpecial[rnd(0, int(sizeof kSpecial) - 1)];
        pc[1 + len] = 0;
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        if (!script_covers(0x16CD0)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(0x16CD0, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code);
    std::memcpy(&mem::obj3<uint8_t>(0xA0DD4), saved_buf.data(), saved_buf.size());
    std::memcpy(&mem::obj3<uint8_t>(0xA6830), saved_vm, sizeof saved_vm);
    log::info("Selbsttest SET_TEXT: %d Fälle, %d Abweichungen (%d zu breit, dem Original überlassen)", cases, bad, skipped);
    return true;
}

// REMAP_PIC (0x158F0): eigene Bilder aller Typen (0, 0x0A, 'RW' Art 0–5, 'SW' Art 0–6 mit
// Unterköpfen), Pixel oft 0 oder 0xFF, Blockgröße über [p-8] wie bei Blöcken außerhalb der
// Speicherliste der Engine.
void run_remap_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto w16 = [](uint32_t a, int v) { const uint16_t x = uint16_t(v); std::memcpy(mem::ptr(a), &x, 2); };
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    uint8_t saved_vm[0x3C];
    std::memcpy(saved_vm, &mem::obj3<uint8_t>(0xA6830), sizeof saved_vm);
    constexpr uint32_t kBlk = 0x3000;
    const uint32_t blk = mem::alloc_block(kBlk), handles = mem::alloc_block(16), code = mem::alloc_block(16);
    const uint32_t pic = blk + 0x20;
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 4000; ++n) {
        auto *b = static_cast<uint8_t *>(mem::ptr(blk));
        for (uint32_t i = 0; i < kBlk; ++i) {
            const int v = rnd(0, 5);
            b[i] = v == 0 ? 0 : v == 1 ? 0xFF : uint8_t(rng());
        }
        static constexpr int kTypes[] = {0, 0x0A, 0x5752, 0x5753, 0x1234};
        const int t = kTypes[rnd(0, 9) ? rnd(0, 3) : 4];
        w16(pic, t);
        w16(pic + 4, rnd(0, 40)), w16(pic + 6, rnd(0, 40));
        w16(pic + 0x0A, rnd(-2, 40)), w16(pic + 0x0C, rnd(-2, 40));
        w32(pic - 8, uint32_t(rnd(0, 0x1800)));
        if (t == 0x5752) {
            const int kind = rnd(0, 5);
            w16(pic + 2, kind), w16(pic + 6, rnd(0, 60));
            if (kind == 4) {
                const int cnt = rnd(0, 5);
                w16(pic + 4, cnt);
                uint32_t q = pic + 0x10;
                static constexpr uint32_t kStep[] = {4, 8, 4, 6};
                for (int i = 0; i < cnt; ++i) {
                    const int k = rnd(0, 4), m = rnd(0, 30);
                    w16(q + 2, k), w16(q + 6, m);
                    if (k > 3) break;  // ohne Schritt liest die Engine diesen Kopf bis zum Ende
                    q += uint32_t(m) * kStep[k] + 0x10;
                }
            }
        } else if (t == 0x5753) {
            const int kind = rnd(0, 6);
            w16(pic + 0x0E, (kind << 8) | (rnd(0, 0xFFFF) & 0xF0FF));
            if (kind == 5) {
                const int cnt = rnd(-1, 5);
                w16(pic + 0x0A, cnt);
                uint32_t q = pic + 0x10;
                for (int i = 0; i < cnt; ++i) {
                    const int k = rnd(0, 6), m = rnd(-1, 30);
                    w16(q + 0x0E, (k << 8) | (rnd(0, 0xFFFF) & 0xF0FF)), w16(q + 0x0C, m);
                    const int step = k == 2 ? 8 : k == 4 ? 6 : (k == 1 || k == 3) ? 4 : 0;
                    if (!step) break;
                    q += uint32_t(m * step + 0x10);
                }
            }
        }
        w32(handles, rnd(0, 15) ? pic : 0), w32(handles + 4, pic);
        w16(code, rnd(0, 1)), static_cast<uint8_t *>(mem::ptr(code))[2] = uint8_t(rng());
        mem::obj3<uint32_t>(0xA6838) = handles;
        mem::obj3<uint32_t>(0xA6848) = code;
        if (!script_covers(0x158F0)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(0x158F0, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code), mem::free_block(handles), mem::free_block(blk);
    std::memcpy(&mem::obj3<uint8_t>(0xA6830), saved_vm, sizeof saved_vm);
    log::info("Selbsttest REMAP_PIC: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// ADD_SUEANIM, SET_EXAMINE, APPLY_FADE_LEVEL: Tabellen mit zufälligem Inhalt und Füllstand bis
// über die Grenze, Helligkeitsstufen 0–63. Alles wird danach zurückgesetzt.
void run_table_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xA6F58, 4, {}}, {0xA0A5C, 120, {}}, {0xABA28, 2, {}},
                               {0xA0A44, 24, {}}, {0xABC52, 1, {}}, {0x94A44, 0x300, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    const uint32_t code = mem::alloc_block(16), pal = mem::alloc_block(2 + 3 * 300), handles = mem::alloc_block(8);
    static constexpr uint32_t kOps[][2] = {{0x27, 0x16C10}, {0x1E, 0x15FF0}, {0x21, 0x163D0}, {0x07, 0x138A0}};
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 4000; ++n) {
        const auto &op = kOps[size_t(n) % 4];
        for (uint32_t i = 0; i < 2 + 3 * 300; ++i) static_cast<uint8_t *>(mem::ptr(pal))[i] = uint8_t(rng());
        const uint16_t cnt = uint16_t(rnd(0, 9) ? rnd(1, 300) : 0);
        std::memcpy(mem::ptr(pal), &cnt, 2);
        const uint32_t hp[2] = {rnd(0, 9) ? pal : 0, pal};
        std::memcpy(mem::ptr(handles), hp, 8);
        for (uint32_t i = 0; i < 120; ++i) mem::obj3<uint8_t>(0xA0A5C + i) = uint8_t(rng());
        for (uint32_t i = 0; i < 24; ++i) mem::obj3<uint8_t>(0xA0A44 + i) = uint8_t(rng());
        mem::obj3<uint32_t>(0xA6F58) = uint32_t(rnd(0, 21));
        mem::obj3<uint16_t>(0xABA28) = uint16_t(rnd(0, 5));
        mem::obj3<uint8_t>(0xABC52) = uint8_t(rnd(0, 63));
        mem::obj3<uint32_t>(0xA6860) = uint32_t(rng());
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 16; ++i) pc[i] = uint8_t(rng());
        pc[0] = uint8_t(op[0]);
        if (op[0] == 0x07) pc[1] = uint8_t(rnd(0, 1)), pc[2] = 0;
        mem::obj3<uint32_t>(0xA6838) = handles;
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        if (!script_covers(op[1])) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(op[1], Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(handles), mem::free_block(pal), mem::free_block(code);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest Tabellenbefehle: %d Fälle, %d Abweichungen (%d Fehlerfälle dem Original überlassen)", cases, bad, skipped);
}

// SUE_ANIM_STEP (0x18B50): echtes Sprite 1 mit eigener Liste, eigenen Handles, Animationstabelle,
// Größenkarte und Ebene (Format 0, selten 2), Fußpunkt innen und außen. Ausgaben des Originals werden
// nur aufgezeichnet; alles wird danach zurückgesetzt.
void run_sue_step_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    auto w16 = [](uint32_t a, int v) { const uint16_t x = uint16_t(v); std::memcpy(mem::ptr(a), &x, 2); };
    constexpr uint32_t kRec = 0x46;
    const uint32_t sue = mem::obj3_lin(0xA7310 + kRec), head = mem::obj3_lin(0x8682C), end = mem::obj3_lin(0x86874);
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xA6F58, 8, {}}, {0xABC55, 1, {}}, {0xABC5B, 1, {}}, {0xABC5D, 1, {}},
                               {0xABC60, 2, {}}, {0xA686C, 4, {}}, {0xABA24, 4, {}}, {0xA0A5C, 120, {}}, {0x86823, 1, {}},
                               {0x868C0, 4, {}}, {0xABF02, 1, {}}, {0xA7310 + kRec, kRec, {}}, {0x8682C, kRec, {}},
                               {0x86874, kRec, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    mem::obj3<uint32_t>(0x868C0) = 1, mem::obj3<uint8_t>(0xABF02) = 1;
    set_trace_only(true);
    constexpr int kW = 64, kH = 48;
    const uint32_t handles = mem::alloc_block(4 * 16), heads = mem::alloc_block(16 * 0x100), nodes = mem::alloc_block(kRec * 6);
    const uint32_t level = mem::alloc_block(0x10 + kW * kH), size_map = mem::alloc_block(0x10 + kW * kH), code = mem::alloc_block(16);
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 4000; ++n) {
        for (uint32_t i = 0; i < 16 * 0x100; ++i) static_cast<uint8_t *>(mem::ptr(heads))[i] = uint8_t(rng());
        for (uint32_t h = 0; h < 16; ++h) {
            const uint32_t hd = heads + 0x100 * h;
            w32(handles + 4 * h, rnd(0, 19) ? hd : 0);
            w16(hd, 0x0A), w16(hd + 2, rnd(-10, 20)), w16(hd + 4, rnd(-10, 40));
            w16(hd + 0x0A, rnd(0, 12)), w16(hd + 0x0C, rnd(0, 12));
        }
        mem::obj3<uint32_t>(0xA6838) = handles;
        const int lo = rnd(0, 5);
        mem::obj3<uint8_t>(0xABC61) = uint8_t(lo);
        for (int i = 0; i < kW * kH; ++i) {
            static_cast<uint8_t *>(mem::ptr(size_map + 0x10))[i] = uint8_t(rnd(0, 3) ? lo + rnd(0, 3) : rnd(0, 255) % (lo + 1));
            static_cast<uint8_t *>(mem::ptr(level + 0x10))[i] = uint8_t(rnd(0, 3) ? 0 : rnd(1, 9));
        }
        const int count = rnd(0, 9) ? rnd(1, 6) : 0;
        mem::obj3<uint32_t>(0xA6F58) = uint32_t(count);
        mem::obj3<uint32_t>(0xA6F5C) = rnd(0, 4) ? size_map : 0;
        mem::obj3<uint8_t>(0xABC5D) = uint8_t(rnd(0, 19) ? 0 : 2);
        mem::obj3<uint8_t>(0xABC5B) = uint8_t(rnd(0, 29) ? count + rnd(0, 3) : 0);
        mem::obj3<uint8_t>(0xABC55) = uint8_t(rnd(0, 5));
        mem::obj3<uint32_t>(0xA686C) = rnd(0, 3) ? level : 0;
        mem::obj3<uint8_t>(0xABC60) = uint8_t(rnd(0, 19) ? 0 : 2);
        mem::obj3<uint16_t>(0xABA26) = kW, mem::obj3<uint16_t>(0xABA24) = kH;
        mem::obj3<uint8_t>(0x86823) = uint8_t(rnd(0, 3));
        for (uint32_t i = 0; i < 20; ++i) w16(mem::obj3_lin(0xA0A5C) + 6 * i, rnd(0, 8)), w32(mem::obj3_lin(0xA0A5C) + 6 * i + 2, uint32_t(rng()));
        // Sprite 1 mit zufälligem Inhalt, Liste head → nodes (mit Sue darin oder nicht) → end
        for (uint32_t i = 0; i < kRec; ++i) static_cast<uint8_t *>(mem::ptr(sue))[i] = uint8_t(rng());
        for (uint32_t i = 0; i < kRec * 6; ++i) static_cast<uint8_t *>(mem::ptr(nodes))[i] = uint8_t(rng());
        w16(head + 0x36, 0xFFFF), w16(end + 0x36, 0), w32(head, 0);
        const int k = rnd(0, 5);
        std::vector<uint16_t> pr;
        for (int i = 0; i < k; ++i) pr.push_back(uint16_t(rnd(1, 9)));
        std::sort(pr.begin(), pr.end(), std::greater<>());
        std::vector<uint32_t> chain;
        for (int i = 0; i < k; ++i) w16(nodes + kRec * uint32_t(i) + 0x36, pr[size_t(i)]), chain.push_back(nodes + kRec * uint32_t(i));
        const bool linked = rnd(0, 3) != 0;
        if (linked) chain.insert(chain.begin() + rnd(0, k), sue);
        uint32_t last = head;
        for (uint32_t c : chain) w32(c, last), w32(last + 4, c), last = c;
        w32(last + 4, end), w32(end, last);
        if (!linked) w32(sue, 0);
        w16(sue + 0x36, rnd(1, 9));
        const uint32_t sh = uint32_t(rnd(0, 15));
        w32(sue + 0x38, rnd(0, 19) ? heads + 0x100 * sh + 0x0A : 0);
        w32(sue + 0x0E, uint32_t(rnd(-30, kW + 20))), w32(sue + 0x12, uint32_t(rnd(-30, kH + 20)));
        for (uint32_t off : {0x1Eu, 0x22u}) w32(sue + off, uint32_t(rnd(0, 100)));
        for (uint32_t off : {0x26u, 0x2Au, 0x2Eu, 0x32u}) w32(sue + off, uint32_t(rnd(0, 20)));
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 16; ++i) pc[i] = uint8_t(rng());
        pc[0] = 0x4B;
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        if (!script_covers(0x18B50)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(0x18B50, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code), mem::free_block(size_map), mem::free_block(level), mem::free_block(nodes);
    mem::free_block(heads), mem::free_block(handles);
    set_trace_only(false);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest SUE_ANIM_STEP: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// MAKE_MASK (0x1BC20): eigene Handle-Tabelle mit 12 Bildern (Typ 0, 'RW' Art 0–5 samt Unterköpfen,
// andere Typen, leer, doppelt), Bereich h1..h2 zufällig.
void run_make_mask_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto w16 = [](uint32_t a, int v) { const uint16_t x = uint16_t(v); std::memcpy(mem::ptr(a), &x, 2); };
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    uint8_t saved_vm[0x3C];
    std::memcpy(saved_vm, &mem::obj3<uint8_t>(0xA6830), sizeof saved_vm);
    const uint8_t saved_dbg = mem::obj3<uint8_t>(0xA6F94);
    constexpr uint32_t kPics = 12, kPic = 0x800;
    const uint32_t handles = mem::alloc_block(4 * 80), code = mem::alloc_block(16);
    std::vector<uint32_t> pics;
    for (uint32_t i = 0; i < kPics; ++i) pics.push_back(mem::alloc_block(kPic));
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 3000; ++n) {
        for (uint32_t i = 0; i < 80; ++i) w32(handles + 4 * i, uint32_t(rng()));
        for (uint32_t i = 0; i < kPics; ++i) {
            const uint32_t pp = pics[i];
            auto *b = static_cast<uint8_t *>(mem::ptr(pp));
            for (uint32_t k = 0; k < kPic; ++k) { const int v = rnd(0, 4); b[k] = v == 0 ? 0 : v == 1 ? 0xFF : uint8_t(rng()); }
            const int kind = rnd(0, 19);
            if (kind < 8) {
                w16(pp, 0), w16(pp + 4, rnd(0, 40)), w16(pp + 6, rnd(0, 40));
            } else if (kind < 18) {
                const int art = rnd(0, 5);
                w16(pp, 0x5752), w16(pp + 2, art), w16(pp + 6, rnd(0, 60));
                if (art >= 4) {
                    const int cnt = rnd(0, 4);
                    w16(pp + 4, cnt);
                    uint32_t q = pp + 0x10;
                    for (int c = 0; c < cnt; ++c) {
                        const int k = rnd(0, 4), m = rnd(0, 20);
                        w16(q + 2, k), w16(q + 6, m);
                        // ohne Schritt baut die Engine denselben Kopf erneut um; +8 wird dabei die
                        // Art, also auch > 3, sonst ginge es hinter dem Kopf ins Ungewisse
                        if (k > 3) { w16(q + 8, rnd(4, 0xFFFF)); break; }
                        q += uint32_t(m) * (k == 1 ? 8u : k == 3 ? 6u : 4u) + 0x10;
                    }
                }
            } else {
                w16(pp, kind == 18 ? 0x0A : 0x5753);
            }
            const int slot = rnd(0, 11);
            w32(handles + 4 * i, slot == 0 ? 0 : slot == 1 ? pics[size_t(rnd(0, int(kPics) - 1))] : pp);
        }
        const int h1 = rnd(0, 11), h2 = rnd(0, 7) ? rnd(h1, 11) : rnd(0, 11);
        w16(code, h1), w16(code + 2, h2);
        mem::obj3<uint8_t>(0xA6F94) = uint8_t(rnd(0, 19) ? saved_dbg & ~0x10 : saved_dbg | 0x10);
        mem::obj3<uint32_t>(0xA6838) = handles;
        mem::obj3<uint32_t>(0xA6848) = code;
        if (!script_covers(0x1BC20)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(0x1BC20, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    for (uint32_t pp : pics) mem::free_block(pp);
    mem::free_block(code), mem::free_block(handles);
    mem::obj3<uint8_t>(0xA6F94) = saved_dbg;
    std::memcpy(&mem::obj3<uint8_t>(0xA6830), saved_vm, sizeof saved_vm);
    log::info("Selbsttest MAKE_MASK: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// 0x15180/0x15130 (Hilfen von FREE): eigener Block p mit Größe in [p-8], Sprite-Bilder und Handles
// am Anfang, am Ende, knapp davor/dahinter, innen und außen. Sprites in eigener Liste (oder nicht
// eingehängt → Original). Ausgaben des Originals werden nur aufgezeichnet.
void run_free_helpers_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto w32 = [](uint32_t a, uint32_t v) { std::memcpy(mem::ptr(a), &v, 4); };
    auto w16 = [](uint32_t a, int v) { const uint16_t x = uint16_t(v); std::memcpy(mem::ptr(a), &x, 2); };
    constexpr uint32_t kRec = 0x46;
    const uint32_t tab = mem::obj3_lin(0xA7310), head = mem::obj3_lin(0x8682C), end = mem::obj3_lin(0x86874);
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xA7310, kRec * 256, {}}, {0x8682C, kRec, {}}, {0x86874, kRec, {}},
                               {0xA6870, 4, {}}, {0x868C0, 4, {}}, {0xABF02, 1, {}}, {0x92512, 2, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    mem::obj3<uint32_t>(0x868C0) = 1, mem::obj3<uint8_t>(0xABF02) = 1;
    set_trace_only(true);
    const uint32_t blk = mem::alloc_block(0x400), handles = mem::alloc_block(4 * 40), p = blk + 0x20;
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 4000; ++n) {
        const uint32_t size = uint32_t(rnd(0, 9) ? rnd(1, 0x300) : 0);
        w32(p - 8, size);
        auto where = [&]() -> uint32_t {
            switch (rnd(0, 7)) {
                case 0: return p;
                case 1: return p - 1;
                case 2: return p + size;
                case 3: return p + size - 1;
                case 4: return p + uint32_t(rnd(0, int(size)));
                case 5: return 0;
                default: return uint32_t(rng());
            }
        };
        const bool sprites = n % 2 == 0;
        uint32_t id = 0x15130;
        if (sprites) {
            id = 0x15180;
            std::memcpy(mem::ptr(tab), saved[1].data.data(), kRec * 256);  // Reste früherer Fälle entfernen
            w16(head + 0x36, 0xFFFF), w16(end + 0x36, 0), w32(head, 0);
            std::vector<uint32_t> chain;
            for (int k = 0, cnt = rnd(0, 8); k < cnt; ++k) {
                const uint32_t sp = tab + kRec * uint32_t(rnd(0, 255));
                if (std::find(chain.begin(), chain.end(), sp) != chain.end()) continue;
                for (uint32_t i = 0; i < kRec; ++i) static_cast<uint8_t *>(mem::ptr(sp))[i] = uint8_t(rng());
                for (uint32_t off : {0x1Eu, 0x22u}) w32(sp + off, uint32_t(rnd(0, 300)));
                for (uint32_t off : {0x2Eu, 0x32u}) w32(sp + off, uint32_t(rnd(0, 60)));
                w32(sp + 0x38, where());
                chain.push_back(sp);
            }
            uint32_t last = head;
            for (uint32_t c : chain) {
                if (rnd(0, 29) == 0) { w32(c, 0); continue; }  // nicht eingehängt
                w32(c, last), w32(last + 4, c), last = c;
            }
            w32(last + 4, end), w32(end, last);
        } else {
            for (uint32_t i = 0; i < 40; ++i) w32(handles + 4 * i, where());
            mem::obj3<uint16_t>(0x92512) = uint16_t(rnd(0, 40));
            mem::obj3<uint32_t>(0xA6838) = handles;
        }
        Regs r{p, 2, 3, 4, 5, 6, 7};
        bs::ersatz::Regs probe = r;
        if (sprites && !free_sprites_covers(probe)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(id, r, {})) ++bad;
    }
    mem::free_block(handles), mem::free_block(blk);
    set_trace_only(false);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest FREE-Hilfen: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// Sound-Befehle: zufällige Slots 0–20, Lautstärken [0xABC37/38], Zeit [0x8774C], Operanden. Die
// Soundaufrufe des Originals werden nur aufgezeichnet (nichts erklingt), der Ersatz wird dagegen
// verglichen.
void run_sound_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xA447C, 0x1D * 21, {}}, {0xABC37, 2, {}}, {0x8774C, 4, {}},
                               {0x8681D, 2, {}}, {0x85C88, 1, {}}, {0xABC62, 1, {}}, {0xABC36, 1, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    set_trace_only(true);
    const uint32_t code = mem::alloc_block(16);
    static constexpr uint32_t kOps[][2] = {{0x39, 0x17EF0}, {0x4F, 0x17FC0}, {0x57, 0x183E0}, {0x51, 0x18090},
                                           {0x52, 0x18180}, {0x3A, 0x184B0}, {0x42, 0x18680}, {0x53, 0x18270},
                                           {0x54, 0x182D0}, {0x59, 0x17E90}, {0x37, 0x17DB0}, {0x38, 0x17E50},
                                           {0x5A, 0x17ED0}};
    constexpr size_t kN = sizeof kOps / sizeof kOps[0];
    int cases = 0, bad = 0;
    for (int n = 0; n < 6500; ++n) {
        const auto &op = kOps[size_t(n) % kN];
        mem::obj3<uint8_t>(0xABC62) = uint8_t(rng()), mem::obj3<uint8_t>(0xABC36) = uint8_t(rng());
        mem::obj3<uint16_t>(0x8681D) = uint16_t(rng()), mem::obj3<uint8_t>(0x85C88) = uint8_t(rng());
        for (uint32_t i = 0; i < 0x1D * 21; ++i) mem::obj3<uint8_t>(0xA447C + i) = uint8_t(rng());
        mem::obj3<uint8_t>(0xABC37) = uint8_t(rng()), mem::obj3<uint8_t>(0xABC38) = uint8_t(rng());
        mem::obj3<uint32_t>(0x8774C) = uint32_t(rng());
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 16; ++i) pc[i] = uint8_t(rng());
        pc[0] = uint8_t(op[0]);
        const uint16_t slot = uint16_t(rnd(0, 20));
        std::memcpy(pc + 1, &slot, 2);
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        ++cases;
        if (!check_call(op[1], Regs{uint32_t(rng()), 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code);
    set_trace_only(false);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest Sound-Befehle: %d Fälle, %d Abweichungen", cases, bad);
}

// 0x1DC70 (PCX-Zeilen) und SET_EBENE: erfundene PCX-Dateien (Kopffelder gültig/ungültig, Läufe an
// Zeilengrenzen oder quer darüber, Summe immer genau Breite · Höhe, auch über 0x3FF Zeilen),
// Rohdaten und andere Typen; Raumgröße 0, passend oder falsch.
void run_pcx_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto w16 = [](uint32_t a, int v) { const uint16_t x = uint16_t(v); std::memcpy(mem::ptr(a), &x, 2); };
    auto w8 = [](uint32_t a, int v) { *static_cast<uint8_t *>(mem::ptr(a)) = uint8_t(v); };
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xABA24, 4, {}}, {0xA117C, 0x1000, {}}, {0xA686C, 8, {}}, {0xABC5B, 7, {}},
                               {0xA237C, 0x1000, {}}, {0xA6F5C, 8, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    constexpr uint32_t kBlk = 0x4000;
    const uint32_t pcx = mem::alloc_block(kBlk), rows = mem::alloc_block(0x1000), handles = mem::alloc_block(8), code = mem::alloc_block(8);
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 4000; ++n) {
        for (uint32_t i = 0; i < kBlk; ++i) w8(pcx + i, int(rng()));
        for (uint32_t i = 0; i < 0x1000; ++i) w8(rows + i, int(rng()));
        const int kind = rnd(0, 9);
        int bw = 0, bh = 0;
        if (kind < 7) {  // PCX
            w8(pcx, rnd(0, 19) ? 0x0A : 0x0B), w8(pcx + 1, rnd(0, 9) ? 5 : rnd(0, 4));
            w8(pcx + 2, rnd(0, 14) ? 1 : 0), w8(pcx + 3, rnd(0, 14) ? 8 : 4), w8(pcx + 0x41, rnd(0, 14) ? 1 : 3);
            const bool tall = rnd(0, 14) == 0;
            const int line = tall ? 1 : rnd(1, 40), h = tall ? rnd(0x3F0, 0x420) : rnd(1, 30);
            const int x0 = rnd(0, 20), y0 = rnd(0, 20);
            bw = line, bh = h;
            w16(pcx + 4, x0), w16(pcx + 6, y0), w16(pcx + 8, x0 + line - 1), w16(pcx + 0x0A, y0 + h - 1);
            w16(pcx + 0x42, line);
            const bool aligned = rnd(0, 2) != 0;
            uint32_t q = pcx + 0x80;
            int total = line * h, col = line;
            while (total > 0) {
                int k = aligned ? rnd(1, std::min(63, col)) : rnd(1, 63);
                k = std::min(k, total);
                if (k == 1 && rnd(0, 1)) w8(q++, rnd(0, 0xBF));
                else w8(q++, 0xC0 | k), w8(q++, int(rng()));
                total -= k, col -= k;
                if (col <= 0) col += line;
            }
        } else if (kind < 9) {  // Rohdaten
            w16(pcx, 0), bw = rnd(1, 100), bh = rnd(1, 100);
            if (rnd(0, 9) == 0) std::memset(mem::ptr(pcx + 0x10), 0, uint32_t(bw * bh));  // leere Karte
            w16(pcx + 4, bw), w16(pcx + 6, bh);
        } else {
            w16(pcx, 0x5753);
        }
        // Raumgröße: 0/0, fremd, passend, und Grenzfälle: nur eine Seite 0, nur eine Seite passend
        uint16_t rw = uint16_t(bw), rh = uint16_t(bh);
        switch (rnd(0, 7)) {
            case 0: rw = 0, rh = 0; break;
            case 1: rw = uint16_t(rnd(1, 300)), rh = uint16_t(rnd(1, 200)); break;
            case 2: rw = 0; break;
            case 3: rh = 0; break;
            case 4: rh = uint16_t(bh + rnd(1, 5)); break;
            case 5: rw = uint16_t(bw + rnd(1, 5)); break;
            default: break;
        }
        mem::obj3<uint16_t>(0xABA26) = rw, mem::obj3<uint16_t>(0xABA24) = rh;
        if (n % 3 == 0) {
            ++cases;
            if (!check_call(0x1DC70, Regs{pcx, 2, 3, rows, 5, 6, 7}, {})) ++bad;
            continue;
        }
        if (n % 3 == 2) {  // 0x1DE10 auf dieser Karte, roh mit Raumgröße = Bildgröße
            if (kind == 9) continue;
            mem::obj3<uint32_t>(0xA6F5C) = pcx;
            mem::obj3<uint8_t>(0xABC5D) = uint8_t(rnd(0, 19) == 0 ? 2 : kind < 7 ? 1 : 0);
            mem::obj3<uint16_t>(0xABA26) = uint16_t(bw), mem::obj3<uint16_t>(0xABA24) = uint16_t(bh);
            ++cases;
            if (!check_call(0x1DE10, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
            continue;
        }
        const uint32_t cmd = rnd(0, 1) ? 0x15DA0 : 0x16180;
        const uint32_t hp[2] = {rnd(0, 19) ? pcx : 0, pcx};
        std::memcpy(mem::ptr(handles), hp, 8);
        w16(code, rnd(0, 1));
        mem::obj3<uint32_t>(0xA6838) = handles, mem::obj3<uint32_t>(0xA6848) = code;
        if (!script_covers(cmd)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(cmd, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code), mem::free_block(handles), mem::free_block(rows), mem::free_block(pcx);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest Raumkarten: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// Laufwege (0x1BFD0), SET_WALKPOINTS, SET_SIZE: eigener Raum mit Größenkarte (Werte 1–9, Lücken mit
// 0, manchmal ganz leer) roh und als PCX, Laufpunkte innen und außen, 0–21 Stück.
void run_walk_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto w16 = [](uint32_t a, int v) { const uint16_t x = uint16_t(v); std::memcpy(mem::ptr(a), &x, 2); };
    auto w8 = [](uint32_t a, int v) { *static_cast<uint8_t *>(mem::ptr(a)) = uint8_t(v); };
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xA6874, 0xA730E - 0xA6874, {}}, {0xA682C, 4, {}}, {0xABA24, 4, {}},
                               {0xA347C, 0x1000, {}}, {0xABC5B, 7, {}}, {0xA6870, 4, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    const uint32_t raw = mem::alloc_block(0x10 + 64 * 48), pcx = mem::alloc_block(0x80 + 2 * 64 * 48), tab = mem::alloc_block(0x100);
    const uint32_t handles = mem::alloc_block(8), code = mem::alloc_block(8);
    int cases = 0, bad = 0, skipped = 0;
    for (int n = 0; n < 3000; ++n) {
        const int W = rnd(8, 64), H = rnd(8, 48);
        w16(raw, 0), w16(raw + 4, W), w16(raw + 6, H);
        const bool empty = rnd(0, 19) == 0;
        for (int i = 0; i < W * H; ++i) w8(raw + 0x10 + uint32_t(i), empty ? 0 : rnd(1, 9));
        for (int k = 0, holes = empty ? 0 : rnd(0, 4); k < holes; ++k) {  // Lücken
            const int x0 = rnd(0, W - 1), y0 = rnd(0, H - 1), x1 = std::min(W, x0 + rnd(1, 20)), y1 = std::min(H, y0 + rnd(1, 20));
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x) w8(raw + 0x10 + uint32_t(y * W + x), 0);
        }
        // dieselbe Karte als PCX (Läufe innerhalb der Zeilen)
        for (uint32_t i = 0; i < 0x80; ++i) w8(pcx + i, 0);
        w8(pcx, 0x0A), w8(pcx + 1, 5), w8(pcx + 2, 1), w8(pcx + 3, 8), w8(pcx + 0x41, 1);
        w16(pcx + 8, W - 1), w16(pcx + 0x0A, H - 1), w16(pcx + 0x42, W);
        uint32_t q = pcx + 0x80;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W;) {
                const uint8_t v = *static_cast<uint8_t *>(mem::ptr(raw + 0x10 + uint32_t(y * W + x)));
                int k = 1;
                while (x + k < W && k < 63 && *static_cast<uint8_t *>(mem::ptr(raw + 0x10 + uint32_t(y * W + x + k))) == v) ++k;
                if (k == 1 && rnd(0, 1)) w8(q++, v);
                else w8(q++, 0xC0 | k), w8(q++, v);
                x += k;
            }
        // Laufpunkte
        const int cnt = rnd(0, 9) ? rnd(0, 20) : 21;
        w16(tab, cnt);
        for (int i = 0; i < cnt; ++i) w16(tab + 2 + 4 * uint32_t(i), rnd(-3, W + 3)), w16(tab + 4 + 4 * uint32_t(i), rnd(-3, H + 3));
        const bool as_pcx = rnd(0, 1);
        const int mode = n % 3;
        uint32_t id;
        mem::obj3<uint16_t>(0xABA26) = uint16_t(W), mem::obj3<uint16_t>(0xABA24) = uint16_t(H);
        if (mode < 2) {
            mem::obj3<uint32_t>(0xA6F5C) = rnd(0, 19) ? (as_pcx ? pcx : raw) : 0;
            mem::obj3<uint8_t>(0xABC5D) = uint8_t(rnd(0, 29) == 0 ? 2 : as_pcx ? 1 : 0);
            if (as_pcx) {
                Regs t{};
                t.eax = pcx, t.edx = mem::obj3_lin(0xA347C);
                pcx_rows(t);
            }
        }
        if (mode == 0) {
            mem::obj3<uint32_t>(0xA682C) = rnd(0, 19) ? tab : 0;
            id = 0x1BFD0;
            if (!walk_build_covers(id)) {
                ++skipped;
                continue;
            }
        } else {
            if (mode == 1) {
                id = 0x16E80;
                mem::obj3<uint32_t>(0xA6860) = tab - 0x40;
                const uint32_t j = 0x40;
                std::memcpy(mem::ptr(code), &j, 4);
            } else {
                id = 0x16400;
                mem::obj3<uint32_t>(0xA682C) = tab;
                if (rnd(0, 1)) mem::obj3<uint16_t>(0xABA26) = 0, mem::obj3<uint16_t>(0xABA24) = 0;
                const uint32_t hp[2] = {as_pcx ? pcx : raw, 0};
                std::memcpy(mem::ptr(handles), hp, 8);
                w16(code, rnd(0, 9) ? 0 : 1);
                mem::obj3<uint32_t>(0xA6838) = handles;
            }
            mem::obj3<uint32_t>(0xA6848) = code;
            if (!script_covers(id)) {
                ++skipped;
                continue;
            }
        }
        ++cases;
        if (!check_call(id, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code), mem::free_block(handles), mem::free_block(tab), mem::free_block(pcx), mem::free_block(raw);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest Laufwege: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// COPY_VIRTUAL (0x139A0): eigene Bilder roh oder mit Kopf (0xA/0xB), auch fremde Typen und Größen,
// die nicht zum Raum passen; die Ansicht (0x24310) läuft in beiden Läufen als Original.
void run_copy_virtual_selftest() {
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    auto w16 = [](uint32_t a, int v) { const uint16_t x = uint16_t(v); std::memcpy(mem::ptr(a), &x, 2); };
    struct Save { uint32_t addr, size; std::vector<uint8_t> data; };
    std::vector<Save> saved = {{0xA6830, 0x3C, {}}, {0xABA24, 0x10, {}}, {0xABC57, 1, {}}, {0xABC5F, 1, {}}, {0x868BC, 8, {}},
                               {0x86918, 4, {}}, {0x86948, 0x10, {}}, {0xABC6C, 0x7C, {}}, {0xABEF6, 0xD, {}}};
    for (Save &v : saved) v.data.assign(&mem::obj3<uint8_t>(v.addr), &mem::obj3<uint8_t>(v.addr) + v.size);
    constexpr int kMaxW = 1300, kMaxH = 500;
    const uint32_t pic = mem::alloc_block(0x10 + kMaxW * kMaxH), handles = mem::alloc_block(8), code = mem::alloc_block(8);
    int cases = 0, bad = 0, skipped = 0;
    set_trace_only(true);
    for (int n = 0; n < 300; ++n) {
        const int W = rnd(0, 3) ? rnd(320, kMaxW) : rnd(1, 319), H = rnd(0, 3) ? rnd(200, kMaxH) : rnd(1, 199);
        const int kind = rnd(0, 9);
        const int type = kind < 5 ? 0 : kind < 7 ? 0xA : kind < 9 ? 0xB : rnd(1, 20);
        for (int i = 0; i < 8; ++i) w16(pic + 2 * uint32_t(i), rnd(0, 0xFFFF));
        w16(pic, type);
        if (type == 0) w16(pic + 4, W), w16(pic + 6, H);
        else w16(pic + 0xA, W), w16(pic + 0xC, H);
        for (int i = 0; i < W * H; i += 97) *static_cast<uint8_t *>(mem::ptr(pic + 0x10 + uint32_t(i))) = uint8_t(rnd(0, 255));
        const int room = rnd(0, 3);  // 0: 0/0, 1: passend, 2: fremd, 3: eine Seite 0
        mem::obj3<uint16_t>(0xABA26) = uint16_t(room == 0 ? 0 : room == 1 ? W : room == 2 ? rnd(1, 999) : 0);
        mem::obj3<uint16_t>(0xABA24) = uint16_t(room == 0 ? 0 : room == 1 ? H : room == 2 ? rnd(1, 999) : H);
        const uint32_t hp[2] = {pic, 0};
        std::memcpy(mem::ptr(handles), hp, 8);
        w16(code, 0);
        mem::obj3<uint32_t>(0xA6838) = handles, mem::obj3<uint32_t>(0xA6848) = code;
        mem::obj3<uint16_t>(0xABA30) = uint16_t(rnd(0, 999)), mem::obj3<uint16_t>(0xABA32) = uint16_t(rnd(0, 999));
        mem::obj3<uint8_t>(0xABC57) = uint8_t(rnd(0, 255)), mem::obj3<uint8_t>(0xABC5F) = uint8_t(rnd(0, 255));
        if (!script_covers(0x139A0)) {
            ++skipped;
            continue;
        }
        ++cases;
        if (!check_call(0x139A0, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    set_trace_only(false);
    mem::free_block(code), mem::free_block(handles), mem::free_block(pic);
    for (const Save &v : saved) std::memcpy(&mem::obj3<uint8_t>(v.addr), v.data.data(), v.size);
    log::info("Selbsttest COPY_VIRTUAL: %d Fälle, %d Abweichungen (%d dem Original überlassen)", cases, bad, skipped);
}

// IF_AREA/IF_OBJECT (0x13760/0x137D0) mit dem echten Treffertest: Punkt zufällig im geladenen Raum.
// Erst möglich, wenn Mausmaske und Skript geladen sind; false bis dahin.
bool run_hit_selftest() {
    if (mem::obj3<uint32_t>(0xA6F60) == 0 || mem::obj3<uint32_t>(0xA6860) == 0 || mem::obj3<uint32_t>(0xA6868) == 0)
        return false;
    const int rw = mem::obj3<uint16_t>(0xABA26), rh = mem::obj3<uint16_t>(0xABA24);
    if (rw <= 0 || rh <= 0) return false;
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    uint8_t saved_vm[0x3C];
    std::memcpy(saved_vm, &mem::obj3<uint8_t>(0xA6830), sizeof saved_vm);
    static constexpr uint32_t kHitVars[] = {0xA6F64, 0xA6F68, 0xA6870, 0xABA2A};  // + 0xABA2C (in ABA2A+2)
    uint32_t saved_hit[std::size(kHitVars)];
    for (size_t i = 0; i < std::size(kHitVars); ++i) saved_hit[i] = mem::obj3<uint32_t>(kHitVars[i]);
    // Rechtecke der Objekte (Liste ab [0x86830], +4 nächstes, Lage +0x0E/+0x12, Größe +0x26/+0x2A)
    struct Rect { int x, y, w, h; };
    std::vector<Rect> objs;
    const uint32_t end = mem::obj3_lin(0x86874);
    uint32_t o = mem::obj3<uint32_t>(0x86830);
    for (int guard = 0; o && o != end && guard < 1024; ++guard, o = *static_cast<uint32_t *>(mem::ptr(o + 4))) {
        auto i32 = [&](uint32_t off) { return *static_cast<int32_t *>(mem::ptr(o + off)); };
        if (i32(0x26) > 0 && i32(0x2A) > 0 && i32(0x26) < 2048 && i32(0x2A) < 1024)
            objs.push_back({i32(0x0E), i32(0x12), i32(0x26), i32(0x2A)});
    }
    if (objs.size() < 3) return false;  // Raum noch im Aufbau
    const uint32_t code = mem::alloc_block(16);
    int cases = 0, bad = 0, hits[3] = {};
    for (int n = 0; n < 3000; ++n) {
        const bool area = n & 1;
        auto *pc = static_cast<uint8_t *>(mem::ptr(code));
        for (int i = 0; i < 16; ++i) pc[i] = uint8_t(rng());
        pc[0] = area ? 4 : 5;
        mem::obj3<int32_t>(0xA6830) = rnd(-5, rw + 5), mem::obj3<int32_t>(0xA6834) = rnd(-5, rh + 5);
        if (!objs.empty() && rnd(0, 1)) {
            const Rect &b = objs[size_t(rnd(0, int(objs.size()) - 1))];
            mem::obj3<int32_t>(0xA6830) = b.x + rnd(0, b.w - 1), mem::obj3<int32_t>(0xA6834) = b.y + rnd(0, b.h - 1);
        }
        // Nummer: oft die getroffene, damit beide Sprungwege vorkommen
        Regs h{};
        h.eax = uint32_t(mem::obj3<int32_t>(0xA6830)), h.edx = uint32_t(mem::obj3<int32_t>(0xA6834));
        mem::obj3<uint32_t>(0xA6870) = 1;  // Treffertest erzwingen
        hit_test(h);
        const uint16_t kind = mem::obj3<uint16_t>(0xABA2A);
        ++hits[std::min<int>(kind, 2)];
        if (rnd(0, 1)) pc[1] = uint8_t(mem::obj3<uint16_t>(0xABA2C));
        mem::obj3<uint32_t>(0xA6870) = uint32_t(rnd(0, 1));
        mem::obj3<uint32_t>(0xA6848) = code + 1;
        ++cases;
        if (!check_call(area ? 0x13760 : 0x137D0, Regs{1, 2, 3, 4, 5, 6, 7}, {})) ++bad;
    }
    mem::free_block(code);
    std::memcpy(&mem::obj3<uint8_t>(0xA6830), saved_vm, sizeof saved_vm);
    for (size_t i = 0; i < std::size(kHitVars); ++i) mem::obj3<uint32_t>(kHitVars[i]) = saved_hit[i];
    mem::obj3<uint32_t>(0xA6870) = 1;
    log::info("Selbsttest Treffer-Befehle: %zu Objekte, %d Fälle (ohne Treffer %d, Objekt %d, Bereich %d), %d Abweichungen", objs.size(),
              cases, hits[0], hits[1], hits[2], bad);
    return true;
}

// Bildschirmausgabe (0x269F0) und Füllen (0x21C30) auf den echten Bildspeicher. Erst möglich, wenn
// ein VESA-Modus mit Fenster läuft; false bis dahin. Bildspeicher und Versätze werden danach
// wiederhergestellt.
bool run_screen_selftest() {
    auto v32 = [](uint32_t a) -> int32_t & { return mem::obj3<int32_t>(a); };
    if (mem::obj3<uint16_t>(0xABEFA) == 0xFFFF || v32(0xABC7C) <= 0 || v32(0xABC74) <= 0) return false;
    std::mt19937 rng(1996);
    auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    const int32_t pitch = v32(0xABC7C), height = v32(0xABC74);
    static constexpr uint32_t kOffsets[] = {0xABC6C, 0xABC70, 0xABCA8, 0xABCA0, 0xABC80, 0xABC88, 0xABC8C};
    int32_t saved[std::size(kOffsets)];
    for (size_t i = 0; i < std::size(kOffsets); ++i) saved[i] = v32(kOffsets[i]), v32(kOffsets[i]) = 0;
    gfx::vesa::vram_flush();
    uint8_t *vram = gfx::vesa::vram_at(0, 0);
    const std::vector<uint8_t> keep(vram, vram + gfx::vesa::kVramBytes);
    int cases = 0, bad = 0;
    for (int n = 0; n < 1000; ++n) {
        // Füllen schneidet selbst zu: Lage auch teils oder ganz außerhalb
        v32(0xABC80) = rnd(0, 1) ? 0 : rnd(0, 64);
        const int w = rnd(0, 3) ? rnd(0, 80) : rnd(0, pitch + 20), h = rnd(0, 3) ? rnd(0, 60) : rnd(0, height + 20);
        const int x = rnd(-w - 10, pitch + 10), y = rnd(-h - 10, height + 10);
        const uint32_t color = rnd(0, 7) ? uint32_t(rnd(0, 255)) : uint32_t(rnd(0, 0x7FFFFFFF));
        ++cases;
        if (!check_call(0x21C30, Regs{uint32_t(x), uint32_t(w), uint32_t(h), uint32_t(y), 0x11111111, 0x22222222, 0x33333333},
                        {color}))
            ++bad;
        // Ausgabe schneidet nicht zu: Bild ganz auf dem Bildschirm, Versätze klein
        v32(0xABC80) = rnd(0, 8), v32(0xABC88) = rnd(0, 8), v32(0xABC8C) = rnd(0, 4);
        v32(0xABC6C) = rnd(0, 8), v32(0xABCA8) = rnd(0, v32(0xABC6C));
        v32(0xABC70) = rnd(0, 4), v32(0xABCA0) = rnd(0, v32(0xABC70));
        const int iw = rnd(1, rnd(0, 3) ? 120 : pitch - 40), ih = rnd(1, rnd(0, 3) ? 80 : height - 20);
        const uint32_t img = mem::alloc_block(uint32_t(6 + iw * ih));
        const int16_t head[2] = {int16_t(iw), int16_t(ih)};
        std::memcpy(mem::ptr(img), head, 4);
        for (int i = 0; i < iw * ih; ++i) static_cast<uint8_t *>(mem::ptr(img + 6))[i] = uint8_t(rnd(0, 255));
        const int ix = rnd(0, pitch - iw - 24), iy = rnd(0, height - ih - 12);
        ++cases;
        if (!check_call(0x269F0, Regs{img, uint32_t(iy), 0x44444444, uint32_t(ix), 0x11111111, 0x22222222, 0x33333333}, {}))
            ++bad;
        mem::free_block(img);
    }
    for (size_t i = 0; i < std::size(kOffsets); ++i) v32(kOffsets[i]) = saved[i];
    std::memcpy(vram, keep.data(), keep.size());
    gfx::vesa::vram_reload();
    log::info("Selbsttest Bildschirm (%dx%d): %d Fälle, %d Abweichungen", pitch, height, cases, bad);
    return true;
}

}  // namespace bs::ersatz
