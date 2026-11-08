#include "audio/wav.h"

#include <cstring>
#include <fstream>
#include <iterator>

#include "platform/log.h"

namespace bs::audio {
namespace {

uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
uint16_t u16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }

}  // namespace

bool load_wav(const std::filesystem::path &path, Wav *out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const std::vector<uint8_t> f((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (f.size() < 12 || std::memcmp(f.data(), "RIFF", 4) != 0 || std::memcmp(f.data() + 8, "WAVE", 4) != 0) {
        log::warn("WAV %s: kein RIFF/WAVE", log::u8(path).c_str());
        return false;
    }
    bool have_fmt = false;
    uint16_t channels = 0, bits = 0;
    uint32_t rate = 0;
    // Chunks bis zum Dateiende ablaufen, nicht bis zur RIFF-Länge.
    for (size_t pos = 12; pos + 8 <= f.size();) {
        const uint8_t *c = f.data() + pos;
        const uint32_t len = u32(c + 4);
        const size_t avail = f.size() - (pos + 8);
        if (std::memcmp(c, "fmt ", 4) == 0 && len >= 16 && avail >= 16) {
            if (u16(c + 8) != 1) {
                log::warn("WAV %s: Format %u statt PCM", log::u8(path).c_str(), u16(c + 8));
                return false;
            }
            channels = u16(c + 10);
            rate = u32(c + 12);
            bits = u16(c + 22);
            have_fmt = true;
        } else if (std::memcmp(c, "data", 4) == 0) {
            const size_t n = std::min<size_t>(len, avail);
            out->data.assign(c + 8, c + 8 + n);
            if (have_fmt) break;
        }
        pos += 8 + size_t(len) + (len & 1);  // Chunks sind auf gerade Längen aufgefüllt
    }
    if (!have_fmt || channels < 1 || channels > 2 || (bits != 8 && bits != 16) || rate == 0) {
        log::warn("WAV %s: fmt fehlt oder nicht unterstützt", log::u8(path).c_str());
        return false;
    }
    const size_t frame = channels * (bits / 8);
    out->data.resize(out->data.size() / frame * frame);
    out->spec = {bits == 8 ? SDL_AUDIO_U8 : SDL_AUDIO_S16LE, channels, int(rate)};
    return true;
}

}  // namespace bs::audio
