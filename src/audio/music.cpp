#include <cmath>
#include "audio/music.h"

#include <SDL3/SDL.h>

#include <memory>
#include <vector>

#include "audio/opl.h"
#include "audio/opl_driver.h"
#include "audio/smf.h"
#include "dos/vfs.h"
#include "platform/log.h"

namespace bs::audio::music {
namespace {

// Zustand unter der Sperre des Streams (Callback läuft mit gesperrtem Stream).
SDL_AudioStream *g_stream = nullptr;
std::unique_ptr<Opl3> g_opl;
std::unique_ptr<OplDriver> g_driver;
Smf g_song;
bool g_loaded = false, g_playing = false, g_ended = false;
size_t g_next = 0;          // nächstes Ereignis
double g_tick = 0;          // aktuelle Position in MIDI-Takten
double g_ticks_per_sample = 0;
std::vector<int16_t> g_buf;
float g_user_gain = 1.0f;  // Einstellung des Spielers, unabhängig von der Lautstärke der Engine

struct Lock {
    Lock() { if (g_stream) SDL_LockAudioStream(g_stream); }
    ~Lock() { if (g_stream) SDL_UnlockAudioStream(g_stream); }
};

void set_tempo(uint32_t us_per_quarter) {
    // Takte je Sample = ppq / (Sekunden je Viertel · Samplerate)
    g_ticks_per_sample = g_song.ppq / (us_per_quarter / 1e6 * g_opl->rate());
}

void dispatch(const MidiEvent &e) {
    const int ch = e.status & 0x0F;
    switch (e.status & 0xF0) {
        case 0x80: g_driver->note_off(ch, e.a); break;
        case 0x90: e.b ? g_driver->note_on(ch, e.a, e.b) : g_driver->note_off(ch, e.a); break;
        case 0xB0: g_driver->control(ch, e.a, e.b); break;
        case 0xC0: g_driver->program(ch, e.a); break;
        case 0xE0: g_driver->pitch_bend(ch, e.a | e.b << 7); break;
        case 0xF0:
            if (e.status == 0xFF && e.a == 0x51 && e.meta) set_tempo(e.meta);
            break;
        default: break;
    }
}

// FM-Pegel wie im Original: In DOSBox-X (SB16) liegt die FM-Musik allein (Digitalkanal stumm) beim
// 0,726-Fachen des ungedämpften ymfm-Ausgangs, in zwei Szenen mit verschiedenen Songs gleich (TOWNS2,
// SUMPFLA2; docs/sound.md §4.1) [B für DOSBox-X, V für echte Hardware]. Die Schlagzeug-Samples
// (mix_samples) laufen im Original über den Digitalkanal und bleiben ungedämpft.
constexpr float kFmGain = 0.726f;
void generate_fm(int16_t *out, int n) {
    g_opl->generate(out, n);
    for (int i = 0; i < 2 * n; ++i) out[i] = int16_t(std::lround(out[i] * kFmGain));
}

void SDLCALL feed(void *, SDL_AudioStream *stream, int additional, int) {
    int frames = std::max(additional / 4, 64);
    g_buf.resize(size_t(frames) * 2);
    int16_t *out = g_buf.data();
    while (frames > 0) {
        int n = frames;
        if (g_playing) {
            // Ereignisse an der aktuellen Position abarbeiten, dann bis zum nächsten erzeugen.
            while (g_next < g_song.events.size() && g_song.events[g_next].tick <= g_tick)
                dispatch(g_song.events[g_next++]);
            if (g_driver->has_pending()) {
                // ein Sample zwischen Key-off und Key-on, sonst sieht der Emulator keine Flanke
                generate_fm(out, 1);
                g_driver->mix_samples(out, 1);
                g_driver->flush_pending();
                out += 2;
                --frames;
                g_tick += g_ticks_per_sample;
                continue;
            }
            const double target = g_next < g_song.events.size() ? g_song.events[g_next].tick : g_song.end_tick;
            if (g_tick >= target && g_next >= g_song.events.size()) {
                g_playing = false;
                g_ended = true;  // Engine fragt das ab und startet den Song neu
            } else {
                const double need = (target - g_tick) / g_ticks_per_sample;
                n = std::max(1, std::min(frames, int(need + 0.999)));
                g_tick += n * g_ticks_per_sample;
            }
        }
        generate_fm(out, n);
        g_driver->mix_samples(out, n);
        out += 2 * n;
        frames -= n;
    }
    SDL_PutAudioStreamData(stream, g_buf.data(), int(g_buf.size() * sizeof(int16_t)));
}

}  // namespace

void init() {
    g_opl = std::make_unique<Opl3>();
    g_driver = std::make_unique<OplDriver>(*g_opl);
    g_driver->reset();
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, int(g_opl->rate())};
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
    if (!g_stream) {
        log::warn("Musik: Audiogerät: %s", SDL_GetError());
        return;
    }
    SDL_SetAudioStreamGain(g_stream, g_user_gain);
    SDL_ResumeAudioStreamDevice(g_stream);
}

void shutdown() {
    if (g_stream) SDL_DestroyAudioStream(g_stream);
    g_stream = nullptr;
    g_driver.reset();
    g_opl.reset();
}

bool load(const std::string &midi, const std::string &txt, const std::string &patch_dir) {
    if (!g_opl) return false;
    const auto path = vfs::find(midi.c_str());
    Smf song;
    if (!path || !load_smf(*path, &song)) return false;
    Lock lock;
    g_playing = false;
    g_song = std::move(song);
    g_loaded = true;
    // Patchliste: X.TXT, sonst PATCH\WAV.TXT wie im Original [B] (0x1146F)
    if (!g_driver->load_patches(txt, patch_dir)) log::warn("Musik: Patchliste %s fehlt", txt.c_str());
    log::info("Musik: %s geladen (%zu Ereignisse)", midi.c_str(), g_song.events.size());
    return true;
}

void unload() {
    Lock lock;
    g_playing = false;
    g_loaded = false;
    if (g_driver) g_driver->all_notes_off();
}

void start() {
    Lock lock;
    if (!g_loaded) return;
    g_driver->reset();
    g_next = 0;
    g_tick = 0;
    set_tempo(500000);  // MIDI-Standard bis zum ersten Tempo-Ereignis
    g_playing = true;
    g_ended = false;
}

void stop() {
    Lock lock;
    g_playing = false;
    if (g_driver) g_driver->all_notes_off();
}

bool ended() {
    Lock lock;
    return g_ended;
}

void set_user_gain(float gain) {
    g_user_gain = gain;
    if (g_stream) SDL_SetAudioStreamGain(g_stream, gain);
}

void set_volume(uint8_t vol) {
    // Die Bibliothek setzt sie je MIDI-Kanal (0x3543A) als Faktor mvol/16 in der Pegelformel [B].
    Lock lock;
    if (g_driver) g_driver->set_master(vol);
}

}  // namespace bs::audio::music
