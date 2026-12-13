#include "audio/mixer.h"

#include <SDL3/SDL.h>

#include <algorithm>

#include "platform/log.h"

namespace bs::audio::mixer {
namespace {

struct Voice {
    uint32_t id;
    std::shared_ptr<const Sample> sample;
    size_t pos;
    float gain_l, gain_r;
    bool loop;
};

// Zustand unter der Sperre des Streams (feed() läuft mit gesperrtem Stream, siehe cdaudio/player.cpp).
SDL_AudioStream *g_stream = nullptr;
std::vector<Voice> g_voices;
uint32_t g_next_id = 1;
MusicSource g_music;
float g_music_gain = 1.0f;
std::vector<float> g_mix, g_music_buf;
float g_dc_in[2] = {}, g_dc_out[2] = {};  // Hochpass je Kanal

struct Lock {
    Lock() { if (g_stream) SDL_LockAudioStream(g_stream); }
    ~Lock() { if (g_stream) SDL_UnlockAudioStream(g_stream); }
};

void SDLCALL feed(void *, SDL_AudioStream *stream, int additional, int) {
    const int frames = std::max(additional / int(2 * sizeof(float)), 256);
    g_mix.assign(size_t(frames) * 2, 0.0f);
    if (g_music) {
        g_music_buf.resize(size_t(frames) * 2);
        g_music(g_music_buf.data(), frames);
        for (size_t i = 0; i < g_mix.size(); ++i) g_mix[i] += g_music_buf[i] * g_music_gain;
    }
    for (auto &v : g_voices) {
        const auto &f = v.sample->frames;
        const size_t n = v.sample->frame_count();
        for (int i = 0; i < frames && n; ++i) {
            if (v.pos >= n) {
                if (!v.loop) break;
                v.pos = 0;
            }
            g_mix[2 * i] += f[2 * v.pos] * v.gain_l;
            g_mix[2 * i + 1] += f[2 * v.pos + 1] * v.gain_r;
            ++v.pos;
        }
    }
    std::erase_if(g_voices, [](const Voice &v) { return !v.loop && v.pos >= v.sample->frame_count(); });
    // Hochpass 5 Hz wie die Kondensatoren am Ausgang einer Soundkarte: Viele WAVs des Spiels haben einen
    // Gleichanteil (MYTBG1 +0,13, MYAUTO1 +0,17, sanda +0,17). Ohne Filter summierte er sich auf 0,15–0,3
    // und die Spitzen wurden abgeschnitten; im Original (DOSBox-X, SB16) fällt er auf 0 [B].
    constexpr float kR = 1.0f - 2.0f * 3.14159265f * 5.0f / float(kRate);
    for (size_t i = 0; i < g_mix.size(); ++i) {
        float &prev_in = g_dc_in[i & 1], &prev_out = g_dc_out[i & 1];
        const float y = g_mix[i] - prev_in + kR * prev_out;
        prev_in = g_mix[i], prev_out = y, g_mix[i] = y;
    }
    for (float &x : g_mix) x = std::clamp(x, -1.0f, 1.0f);
    SDL_PutAudioStreamData(stream, g_mix.data(), int(g_mix.size() * sizeof(float)));
}

}  // namespace

void init() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        log::warn("Sound: SDL-Audio: %s", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kRate};
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
    if (!g_stream) {
        log::warn("Sound: Audiogerät: %s", SDL_GetError());
        return;
    }
    SDL_ResumeAudioStreamDevice(g_stream);
}

void shutdown() {
    if (g_stream) SDL_DestroyAudioStream(g_stream);
    g_stream = nullptr;
    g_voices.clear();
}

std::shared_ptr<const Sample> convert(const Wav &wav) {
    auto s = std::make_shared<Sample>();
    s->bits = int(SDL_AUDIO_BITSIZE(wav.spec.format));
    s->channels = wav.spec.channels;
    const SDL_AudioSpec dst{SDL_AUDIO_F32, 2, kRate};
    Uint8 *out = nullptr;
    int out_len = 0;
    if (!SDL_ConvertAudioSamples(&wav.spec, wav.data.data(), int(wav.data.size()), &dst, &out, &out_len)) {
        log::warn("Sound: Umrechnen: %s", SDL_GetError());
        return s;
    }
    s->frames.assign(reinterpret_cast<float *>(out), reinterpret_cast<float *>(out) + out_len / sizeof(float));
    SDL_free(out);
    return s;
}

uint32_t play(std::shared_ptr<const Sample> s, float gain_l, float gain_r, bool loop) {
    Lock lock;
    const uint32_t id = g_next_id++;
    if (g_next_id > 0xFFFF) g_next_id = 1;  // die Engine speichert nur 16 Bit (Slot +11h)
    if (g_stream && s && s->frame_count()) g_voices.push_back({id, std::move(s), 0, gain_l, gain_r, loop});
    return id;
}

void stop(uint32_t voice) {
    Lock lock;
    std::erase_if(g_voices, [voice](const Voice &v) { return v.id == voice; });
}

void stop_all() {
    Lock lock;
    g_voices.clear();
}

bool playing(uint32_t voice) {
    Lock lock;
    return std::any_of(g_voices.begin(), g_voices.end(), [voice](const Voice &v) { return v.id == voice; });
}

void set_music(MusicSource src) {
    Lock lock;
    g_music = std::move(src);
}

void set_music_gain(float gain) {
    Lock lock;
    g_music_gain = gain;
}

}  // namespace bs::audio::mixer
