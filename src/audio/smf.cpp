#include "audio/smf.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

#include "platform/log.h"

namespace bs::audio {
namespace {

uint32_t be32(const uint8_t *p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint16_t be16(const uint8_t *p) { return uint16_t(p[0] << 8 | p[1]); }

bool read_track(const uint8_t *p, const uint8_t *end, std::vector<MidiEvent> *ev, uint32_t *last) {
    uint32_t tick = 0;
    uint8_t running = 0;
    auto vlq = [&](uint32_t *v) {
        *v = 0;
        for (int i = 0; i < 4 && p < end; ++i) {
            const uint8_t c = *p++;
            *v = (*v << 7) | (c & 0x7F);
            if (!(c & 0x80)) return true;
        }
        return false;
    };
    while (p < end) {
        uint32_t delta;
        if (!vlq(&delta)) return false;
        tick += delta;
        uint8_t st = *p;
        if (st & 0x80) ++p;
        else if (running) st = running;
        else return false;
        if (st == 0xFF) {
            if (p + 1 > end) return false;
            const uint8_t type = *p++;
            uint32_t len;
            if (!vlq(&len) || p + len > end) return false;
            MidiEvent e{tick, 0xFF, type, 0, 0};
            if (type == 0x51 && len == 3) e.meta = uint32_t(p[0]) << 16 | p[1] << 8 | p[2];
            if (type == 0x2F) {
                *last = std::max(*last, tick);
                return true;
            }
            ev->push_back(e);
            p += len;
        } else if (st == 0xF0 || st == 0xF7) {
            uint32_t len;
            if (!vlq(&len) || p + len > end) return false;
            p += len;  // SysEx wird nicht gebraucht [V]
        } else {
            running = st;
            const int n = (st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0 ? 1 : 2;
            if (p + n > end) return false;
            MidiEvent e{tick, st, p[0], n == 2 ? p[1] : uint8_t(0), 0};
            p += n;
            ev->push_back(e);
        }
    }
    *last = std::max(*last, tick);
    return true;
}

}  // namespace

bool load_smf(const std::filesystem::path &path, Smf *out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const std::vector<uint8_t> f((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (f.size() < 14 || std::memcmp(f.data(), "MThd", 4) != 0) return false;
    const uint16_t ntracks = be16(&f[10]), division = be16(&f[12]);
    if (division & 0x8000) {
        log::warn("MIDI %s: SMPTE-Zeitbasis nicht unterstützt", log::u8(path).c_str());
        return false;
    }
    *out = {};
    out->ppq = division;
    size_t pos = 8 + be32(&f[4]);
    for (int t = 0; t < ntracks && pos + 8 <= f.size(); ++t) {
        const uint32_t len = be32(&f[pos + 4]);
        const size_t start = pos + 8, stop = std::min(f.size(), start + len);
        if (std::memcmp(&f[pos], "MTrk", 4) == 0 &&
            !read_track(f.data() + start, f.data() + stop, &out->events, &out->end_tick))
            log::warn("MIDI %s: Spur %d fehlerhaft", log::u8(path).c_str(), t);
        pos = start + len;
    }
    std::stable_sort(out->events.begin(), out->events.end(),
                     [](const MidiEvent &a, const MidiEvent &b) { return a.tick < b.tick; });
    return true;
}

}  // namespace bs::audio
