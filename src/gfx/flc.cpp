#include "gfx/flc.h"

#include <cstring>
#include <fstream>
#include <iterator>

namespace bs::gfx {
namespace {

uint16_t u16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

constexpr uint16_t kFli = 0xAF11, kFlc = 0xAF12, kFrame = 0xF1FA;

}  // namespace

// Kopf (128 Byte): Größe, Kennung AF11/AF12, Bilder, Breite, Höhe, Tiefe, Flags, Geschwindigkeit
// (FLC: ms, FLI: 1/70 s), bei FLC +80 Offset des ersten Bildes.
bool Flc::open(const std::filesystem::path &path) {
    std::ifstream f(path, std::ios::binary);
    m_data.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    if (m_data.size() < 128) return false;
    const uint16_t magic = u16(&m_data[4]);
    if (magic != kFli && magic != kFlc) return false;
    m_frames = u16(&m_data[6]);
    m_w = u16(&m_data[8]);
    m_h = u16(&m_data[10]);
    if (m_w <= 0 || m_h <= 0 || m_w > 2048 || m_h > 2048) return false;
    const uint32_t speed = u32(&m_data[16]);
    m_delay = magic == kFli ? speed * 1000 / 70 : speed;
    if (m_delay == 0) m_delay = 70;
    m_pos = magic == kFlc && u32(&m_data[80]) ? u32(&m_data[80]) : 128;
    m_pixels.assign(size_t(m_w) * m_h, 0);
    m_index = 0;
    return true;
}

bool Flc::next() {
    while (m_index < m_frames && m_pos + 16 <= m_data.size()) {
        const uint8_t *h = &m_data[m_pos];
        const uint32_t size = u32(h);
        const uint16_t type = u16(h + 4);
        if (size < 16 || m_pos + size > m_data.size()) return false;
        m_pos += size;
        if (type != kFrame) continue;  // Präfix-Chunks u. Ä. überspringen
        const uint8_t *p = h + 16, *end = h + size;
        for (int n = u16(h + 6); n > 0 && p + 6 <= end; --n) {
            const uint32_t cs = u32(p);
            if (cs < 6 || p + cs > end) break;
            chunk(u16(p + 4), p + 6, p + cs);
            p += cs;
        }
        if (u16(h + 8)) m_delay = u16(h + 8);
        ++m_index;
        return true;
    }
    return false;
}

void Flc::chunk(uint16_t type, const uint8_t *p, const uint8_t *end) {
    switch (type) {
        case 4: palette(p, end, 0); break;   // COLOR_256 (8 Bit je Kanal)
        case 11: palette(p, end, 2); break;  // COLOR_64 (6 Bit)
        case 7: delta_flc(p, end); break;    // DELTA_FLC (Wörter)
        case 12: delta_fli(p, end); break;   // DELTA_FLI (Bytes)
        case 13: std::fill(m_pixels.begin(), m_pixels.end(), 0); break;  // BLACK
        case 15: byte_run(p, end); break;    // BYTE_RUN (Vollbild, RLE)
        case 16:                             // FLI_COPY (Vollbild, roh)
            if (end - p >= ptrdiff_t(m_pixels.size())) std::memcpy(m_pixels.data(), p, m_pixels.size());
            break;
        default: break;  // PSTAMP (18) und Unbekanntes
    }
}

void Flc::palette(const uint8_t *p, const uint8_t *end, int shift) {
    if (p + 2 > end) return;
    int idx = 0;
    const int packets = u16(p);
    p += 2;
    for (int i = 0; i < packets; ++i) {
        if (p + 2 > end) return;
        idx += p[0];
        int count = p[1] ? p[1] : 256;
        p += 2;
        for (; count > 0 && idx < 256 && p + 3 <= end; --count, ++idx, p += 3) {
            const auto c = [&](int k) { return uint32_t(shift ? (p[k] << 2 | p[k] >> 4) : p[k]); };
            m_pal[idx] = c(0) << 16 | c(1) << 8 | c(2);
        }
    }
}

void Flc::delta_flc(const uint8_t *p, const uint8_t *end) {
    if (p + 2 > end) return;
    int lines = u16(p);
    p += 2;
    for (int y = 0; lines > 0 && y < m_h && p + 2 <= end;) {
        const uint16_t w = u16(p);
        p += 2;
        if ((w & 0xC000) == 0xC000) {  // Zeilen überspringen
            y += 0x10000 - w;
            continue;
        }
        uint8_t *row = &m_pixels[size_t(y) * m_w];
        if ((w & 0xC000) == 0x8000) {  // letztes Pixel der Zeile, dann folgt das Paketwort
            row[m_w - 1] = uint8_t(w & 0xFF);
            continue;
        }
        int x = 0;
        for (int packets = w; packets > 0 && p + 2 <= end; --packets) {
            x += p[0];
            const int8_t c = int8_t(p[1]);
            p += 2;
            if (c >= 0) {
                for (int i = 0; i < c && p + 2 <= end; ++i, p += 2, x += 2)
                    if (x + 1 < m_w) row[x] = p[0], row[x + 1] = p[1];
            } else {
                if (p + 2 > end) return;
                for (int i = 0; i < -c; ++i, x += 2)
                    if (x + 1 < m_w) row[x] = p[0], row[x + 1] = p[1];
                p += 2;
            }
        }
        ++y;
        --lines;
    }
}

void Flc::delta_fli(const uint8_t *p, const uint8_t *end) {
    if (p + 4 > end) return;
    int y = u16(p);
    const int lines = u16(p + 2);
    p += 4;
    for (int l = 0; l < lines && y < m_h && p < end; ++l, ++y) {
        uint8_t *row = &m_pixels[size_t(y) * m_w];
        int x = 0;
        for (int packets = *p++; packets > 0 && p + 2 <= end; --packets) {
            x += p[0];
            const int8_t c = int8_t(p[1]);
            p += 2;
            if (c >= 0) {
                for (int i = 0; i < c && p < end; ++i, ++x, ++p)
                    if (x < m_w) row[x] = *p;
            } else {
                if (p >= end) return;
                for (int i = 0; i < -c; ++i, ++x)
                    if (x < m_w) row[x] = *p;
                ++p;
            }
        }
    }
}

void Flc::byte_run(const uint8_t *p, const uint8_t *end) {
    for (int y = 0; y < m_h && p < end; ++y) {
        uint8_t *row = &m_pixels[size_t(y) * m_w];
        ++p;  // Paketanzahl (veraltet, wird ignoriert)
        for (int x = 0; x < m_w && p < end;) {
            const int8_t c = int8_t(*p++);
            if (c >= 0) {
                if (p >= end) return;
                for (int i = 0; i < c && x < m_w; ++i) row[x++] = *p;
                ++p;
            } else {
                for (int i = 0; i < -c && x < m_w && p < end; ++i) row[x++] = *p++;
            }
        }
    }
}

void Flc::to_xrgb(uint32_t *out) const {
    for (size_t i = 0; i < m_pixels.size(); ++i) out[i] = m_pal[m_pixels[i]];
}

}  // namespace bs::gfx
