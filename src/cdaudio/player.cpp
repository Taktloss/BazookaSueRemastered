#include "cdaudio/player.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

#include "platform/log.h"

namespace bs::cdaudio::player {
namespace {

namespace fs = std::filesystem;

constexpr size_t kSectorBytes = 2352;  // 588 Stereo-Samples à 16 Bit
constexpr int kRate = 44100;

std::mutex g_mutex;
State g_state;
SDL_AudioStream *g_stream = nullptr;

// Quelle 1: Rohabbild
std::FILE *g_image = nullptr;
// Quelle 2: Spuren als PCM im CD-Format, Schlüssel = Start-LBA
std::map<uint32_t, std::vector<uint8_t>> g_tracks;

// Einen Sektor Rohaudio lesen; außerhalb der Quelle Stille.
void read_sector(uint32_t lba, uint8_t *out) {
    std::memset(out, 0, kSectorBytes);
    if (g_image) {
        if (std::fseek(g_image, long(uint64_t(lba) * kSectorBytes), SEEK_SET) == 0 &&
            std::fread(out, 1, kSectorBytes, g_image) != kSectorBytes)
            std::memset(out, 0, kSectorBytes);
        return;
    }
    auto it = g_tracks.upper_bound(lba);
    if (it == g_tracks.begin()) return;
    --it;
    const uint64_t off = uint64_t(lba - it->first) * kSectorBytes;
    if (off < it->second.size())
        std::memcpy(out, it->second.data() + off, std::min<uint64_t>(kSectorBytes, it->second.size() - off));
}

// Audio-Thread: fordert Daten an, solange die Wiedergabe läuft.
void SDLCALL feed(void *, SDL_AudioStream *stream, int additional, int) {
    std::lock_guard lock(g_mutex);
    uint8_t buf[kSectorBytes];
    while (additional > 0) {
        if (!g_state.playing || g_state.paused) {
            std::memset(buf, 0, sizeof buf);
            SDL_PutAudioStreamData(stream, buf, std::min<int>(additional, int(sizeof buf)));
            additional -= int(sizeof buf);
            continue;
        }
        if (g_state.lba >= g_state.end) {
            g_state.playing = false;  // Ende des Bereichs: MSCDEX meldet nicht mehr „beschäftigt“
            log::trace(log::Channel::Int, "CD-Audio: Ende bei LBA %u", g_state.lba);
            continue;
        }
        read_sector(g_state.lba++, buf);
        SDL_PutAudioStreamData(stream, buf, int(sizeof buf));
        additional -= int(sizeof buf);
    }
}

bool load_wav_tracks(const fs::path &dir, const uint32_t *track_lba, int last_track) {
    const SDL_AudioSpec cd{SDL_AUDIO_S16LE, 2, kRate};
    for (int t = 1; t <= last_track; ++t) {
        char name[32];
        std::snprintf(name, sizeof name, "track%02d.wav", t);
        const fs::path p = dir / name;
        if (!fs::exists(p)) continue;
        SDL_AudioSpec spec;
        Uint8 *data = nullptr, *conv = nullptr;
        Uint32 len = 0;
        int conv_len = 0;
        if (!SDL_LoadWAV(log::u8(p).c_str(), &spec, &data, &len)) {
            log::warn("CD-Audio: %s: %s", log::u8(p).c_str(), SDL_GetError());
            continue;
        }
        const bool ok = SDL_ConvertAudioSamples(&spec, data, int(len), &cd, &conv, &conv_len);
        SDL_free(data);
        if (!ok) {
            log::warn("CD-Audio: %s umrechnen: %s", log::u8(p).c_str(), SDL_GetError());
            continue;
        }
        g_tracks[track_lba[t]].assign(conv, conv + conv_len);
        SDL_free(conv);
        log::info("CD-Audio: Spur %d aus %s (%.1f s)", t, log::u8(p).c_str(), conv_len / 4.0 / kRate);
    }
    return !g_tracks.empty();
}

}  // namespace

void init(const fs::path &source, const uint32_t *track_lba, int last_track) {
    if (source.empty()) {
        log::info("CD-Audio: keine Quelle (--cd), Wiedergabe stumm");
        return;
    }
    std::error_code ec;
    if (fs::is_directory(source, ec)) {
        if (!load_wav_tracks(source, track_lba, last_track))
            log::warn("CD-Audio: keine trackNN.wav in %s", log::u8(source).c_str());
    } else {
        #ifdef _WIN32
        g_image = _wfopen(source.c_str(), L"rb");
#else
        g_image = std::fopen(source.c_str(), "rb");
#endif
        if (!g_image) {
            log::warn("CD-Audio: %s nicht lesbar", log::u8(source).c_str());
            return;
        }
        const auto size = fs::file_size(source, ec);
        if (ec || size % kSectorBytes != 0)
            log::warn("CD-Audio: %s ist kein Rohabbild mit 2352 Byte je Sektor", log::u8(source).c_str());
        log::info("CD-Audio: Rohabbild %s", log::u8(source).c_str());
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        log::warn("CD-Audio: SDL-Audio: %s", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_S16LE, 2, kRate};
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
    if (!g_stream) {
        log::warn("CD-Audio: Audiogerät: %s", SDL_GetError());
        return;
    }
    SDL_ResumeAudioStreamDevice(g_stream);
}

void shutdown() {
    if (g_stream) SDL_DestroyAudioStream(g_stream);
    g_stream = nullptr;
    if (g_image) std::fclose(g_image);
    g_image = nullptr;
}

void play(uint32_t lba, uint32_t sectors) {
    // Erst den Stream sperren, dann g_mutex, wie SDL es beim Aufruf von feed() tut. Andersherum
    // können sich Spiel- und Ton-Thread gegenseitig blockieren.
    if (g_stream) SDL_LockAudioStream(g_stream);
    {
        std::lock_guard lock(g_mutex);
        g_state = {true, false, lba, lba, lba + sectors};
    }
    if (g_stream) {
        SDL_ClearAudioStream(g_stream);
        SDL_UnlockAudioStream(g_stream);
    }
}

void pause() {
    std::lock_guard lock(g_mutex);
    if (g_state.playing) g_state.paused = true;
}

void stop() {
    std::lock_guard lock(g_mutex);
    g_state.playing = g_state.paused = false;
}

bool resume() {
    std::lock_guard lock(g_mutex);
    if (!g_state.paused) return false;
    g_state.paused = false;
    return true;
}

void set_volume(uint8_t left, uint8_t right) {
    if (g_stream) SDL_SetAudioStreamGain(g_stream, (left + right) / 510.0f);
}

State state() {
    std::lock_guard lock(g_mutex);
    return g_state;
}

}  // namespace bs::cdaudio::player
