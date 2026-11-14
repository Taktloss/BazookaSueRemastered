// Ersatz der Sound-Glue der Engine (0x110A0–0x118F0, docs/sound.md), Weg B (docs/decisions.md 9/10).
//
// Die Funktionen werden über recomp/x64/external_procedures.sci statt der Originale aufgerufen. Die
// Stubs in glue.asm übergeben die Watcom-Register (eax, edx, ebx, ecx) und geben eax zurück.
// Die Slot-Struktur und die Flags der Engine werden wie im Original gepflegt, weil die Engine sie
// selbst liest.
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>

#include "game/subtitles.h"
#include "audio/glue.h"
#include "ersatz/ersatz.h"
#include "audio/mixer.h"
#include "audio/music.h"
#include "audio/wav.h"
#include "dos/vfs.h"
#include "platform/log.h"
#include "runtime/memory.h"

namespace bs::audio {
namespace {

using log::Channel;

// Variablen der Engine [B] (docs/sound.md)
constexpr uint32_t kSoundActive = 0x85C89;  // Byte: Sound aktiv
constexpr uint32_t kSongLoaded = 0x85C8A;   // Byte: Song geladen
constexpr uint32_t kSongHandle = 0x85C94;   // Dword: Musik-Handle, FFFFh = keiner
constexpr uint32_t kWavDir = 0x91D6C, kMidiDir = 0x91E6C, kPatchDir = 0x91FEC;

// Slot (0x1D Byte) [B]
struct Slot {
    uint32_t buf;     // +00 Puffer (hier: Kennung des Samples, 0 = leer)
    uint32_t len;     // +04 Länge in Byte
    uint16_t rate;    // +08
    uint8_t ch;       // +0A
    uint8_t bits;     // +0B
    uint8_t vol;      // +0C 0–127
    uint8_t rawvol;   // +0D
    uint8_t zero;     // +0E
    uint8_t pan;      // +0F 0–127, 64 = Mitte
    uint8_t loop;     // +10
    uint32_t voice;   // +11 Stimme, 0 = keine
    uint32_t start;   // +15 Startzeit (Spielzeit)
    uint32_t ticks;   // +19 Dauer in PIT-Takten
} __attribute__((packed));
static_assert(sizeof(Slot) == 0x1D);

std::unordered_map<uint32_t, std::shared_ptr<const mixer::Sample>> g_samples;
uint32_t g_next_sample = 1;

bool active() { return mem::obj3<uint8_t>(kSoundActive) != 0; }
Slot &slot(uint32_t p) { return *static_cast<Slot *>(mem::ptr(p)); }
std::string str(uint32_t orig) { return reinterpret_cast<const char *>(mem::obj3_ptr(orig)); }

void stop_voice(Slot &s) {
    if (s.voice) mixer::stop(s.voice);
}

}  // namespace
}  // namespace bs::audio

using namespace bs;
using namespace bs::audio;

extern "C" {

// 0x110A0 sound_init. Gibt 0 zurück, damit die Engine ihren eigenen Timer 0x291B0 installiert: der
// Timer der Bibliothek fällt mit ihr weg, die Spielzeit [0x8774C] muss weiterlaufen (docs/timer.md).
// Das Flag „Sound aktiv“ wird trotzdem gesetzt.
uint32_t bs_sound_init(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (active()) return 1;
    mixer::init();
    music::init();
    mem::obj3<uint8_t>(kSoundActive) = 1;
    log::info("Sound: eigene Glue aktiv (Mixer %d Hz)", mixer::kRate);
    return 0;
}

// 0x112F0 sound_exit
uint32_t bs_sound_exit(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (!active()) return 0;
    music::unload();
    mem::obj3<uint8_t>(kSongLoaded) = 0;
    mem::obj3<uint8_t>(kSoundActive) = 0;
    mixer::stop_all();
    music::shutdown();
    mixer::shutdown();
    return 0;
}

// 0x11330 music_load(eax = Dateiname im MIDI-Verzeichnis). 1 = geladen; 0 nach Fehlermeldung im Original.
uint32_t bs_sound_music_load(uint32_t name, uint32_t, uint32_t, uint32_t) {
    if (!active()) return 1;
    music::unload();
    mem::obj3<uint8_t>(kSongLoaded) = 0;
    // Name mit Endung (z. B. „band3.mid“); die Patchliste hat denselben Namen mit .TXT [B] (0x1142E:
    // _splitpath/_makepath mit „.txt“ aus 0x80BA0).
    const std::string dir = str(kMidiDir), n = static_cast<const char *>(mem::ptr(name));
    const std::string base = n.substr(0, n.rfind('.'));
    if (music::load(dir + n, dir + base + ".TXT", str(kPatchDir))) mem::obj3<uint8_t>(kSongLoaded) = 1;
    else log::warn("Sound: Musik %s nicht geladen", n.c_str());
    return 1;  // [V] Fehler nicht weitergeben: ohne Musik weiterspielen statt Abbruch (0x12BB7)
}

// 0x11560 music_volume(al = 0–16, 16 = unverändert, Standard 8) [B]
static uint32_t music_volume_impl(uint32_t vol, uint32_t, uint32_t, uint32_t) {
    if (active()) music::set_volume(uint8_t(vol));
    return 0;
}
uint32_t bs_sound_music_volume(uint32_t a, uint32_t d, uint32_t b, uint32_t c) {
    return bs::ersatz::glue_call(0x11560, music_volume_impl, a, d, b, c);
}

// 0x11590 music_start: aus Lautstärke [0x85C88], Song von vorn.
static uint32_t music_start_impl(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_music_start(uint32_t a, uint32_t d, uint32_t b, uint32_t c) {
    return bs::ersatz::glue_call(0x11590, music_start_impl, a, d, b, c);
}
static uint32_t music_start_impl(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (!active() || !mem::obj3<uint8_t>(kSongLoaded)) return 0;
    music::set_volume(mem::obj3<uint8_t>(0x85C88));
    music::start();
    mem::obj3<uint32_t>(kSongHandle) = 1;
    return 0;
}

// 0x11610 music_stop
static uint32_t music_stop_impl(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_music_stop(uint32_t a, uint32_t d, uint32_t b, uint32_t c) {
    return bs::ersatz::glue_call(0x11610, music_stop_impl, a, d, b, c);
}
static uint32_t music_stop_impl(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (!active() || mem::obj3<uint32_t>(kSongHandle) == 0xFFFF) return 0;
    music::stop();
    mem::obj3<uint32_t>(kSongHandle) = 0xFFFF;
    return 0;
}

// 0x11650 music_ended: 1, wenn der Song zu Ende ist (die Engine startet ihn dann neu).
uint32_t bs_sound_music_ended(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (!active() || mem::obj3<uint32_t>(kSongHandle) == 0xFFFF) return 0;
    return music::ended() ? 1 : 0;
}

// 0x11690 music_unload
uint32_t bs_sound_music_unload(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (!active() || !mem::obj3<uint8_t>(kSongLoaded)) return 0;
    bs_sound_music_stop(0, 0, 0, 0);
    music::unload();
    mem::obj3<uint8_t>(kSongLoaded) = 0;
    return 0;
}

// 0x115F0 Musik und alle Samples stoppen; 0x118F0 alle Samples stoppen.
uint32_t bs_sound_stop_everything(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (!active()) return 0;
    bs_sound_music_stop(0, 0, 0, 0);
    mixer::stop_all();
    return 0;
}
uint32_t bs_sound_stop_samples(uint32_t, uint32_t, uint32_t, uint32_t) {
    if (active()) mixer::stop_all();
    return 0;
}

// Dateiname und Dauer je Slot, für die Untertitel (game/subtitles.h)
struct SlotInfo {
    std::string name;
    double seconds = 0;
};
std::unordered_map<uint32_t, SlotInfo> g_slot_info;

// 0x117F0 sample_free(eax = Slot)
static uint32_t sample_free_impl(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_sample_free(uint32_t p, uint32_t d, uint32_t b, uint32_t c) {
    return bs::ersatz::glue_call(0x117F0, sample_free_impl, p, d, b, c);
}
static uint32_t sample_free_impl(uint32_t p, uint32_t, uint32_t, uint32_t) {
    if (!active()) return 0;
    Slot &s = slot(p);
    if (s.buf == 0) return 0;
    stop_voice(s);
    if (auto it = g_slot_info.find(p); it != g_slot_info.end()) subtitles::stop(it->second.name), g_slot_info.erase(it);
    g_samples.erase(s.buf);
    s.buf = 0;
    s.voice = 0;
    return 0;
}

// 0x116D0 sample_load(eax = Slot, edx = Dateiname relativ zum WAV-Verzeichnis). al = 1: geladen.
uint32_t bs_sound_sample_load(uint32_t p, uint32_t name, uint32_t, uint32_t) {
    if (!active()) return 0;
    bs_sound_sample_free(p, 0, 0, 0);
    const std::string dos = str(kWavDir) + static_cast<const char *>(mem::ptr(name));
    Wav wav;
    const auto path = vfs::find(dos.c_str());
    if (!path || !load_wav(*path, &wav)) {
        log::warn("Sound: %s nicht ladbar", dos.c_str());  // Original: Meldung 0x80BE0, weiter
        return 0;
    }
    auto sample = mixer::convert(wav);
    Slot &s = slot(p);
    // Die Engine rechnet die Dauer mit fest 22 050 Hz aus Länge, Kanälen und Bits (0x11781). Die
    // Felder werden so gefüllt, dass das die echte Dauer ergibt: 22 050 Hz, 8 Bit, Mono [V] (was die
    // Bibliothek je nach Ausgabegerät eintrüge, ist nicht geprüft).
    const uint64_t frames = sample->frame_count();
    s.len = uint32_t(frames * 22050 / mixer::kRate);
    s.rate = 22050;
    s.ch = 1;
    s.bits = 8;
    s.buf = g_next_sample++;
    if (g_next_sample == 0) g_next_sample = 1;
    g_samples[s.buf] = std::move(sample);
    // Formel des Originals: ((len·10 [/2 Stereo] [/2 16 Bit]) / 22050) · 1 193 180 / 10
    int32_t d = int32_t(s.len * 10);
    if (s.ch == 2) d /= 2;
    if (s.bits == 16) d /= 2;
    s.ticks = uint32_t((d / 0x5622) * 0x1234DC / 10);
    s.start = 0;
    s.voice = 0;
    g_slot_info[p] = {static_cast<const char *>(mem::ptr(name)), double(frames) / mixer::kRate};
    log::trace(Channel::Dos, "Sound: %s geladen (%u Frames)", dos.c_str(), unsigned(frames));
    return 1;
}

// 0x11840 sample_play(eax = Slot): Lautstärke +0C, Pan +0F, Loop +10.
static uint32_t sample_play_impl(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_sample_play(uint32_t p, uint32_t d, uint32_t b, uint32_t c) {
    return bs::ersatz::glue_call(0x11840, sample_play_impl, p, d, b, c);
}
static uint32_t sample_play_impl(uint32_t p, uint32_t, uint32_t, uint32_t) {
    if (!active()) return 0;
    Slot &s = slot(p);
    if (s.buf == 0) return 0;
    stop_voice(s);
    const auto it = g_samples.find(s.buf);
    if (it == g_samples.end()) return 0;
    // Lautstärke linear, Pan linear mit voller Lautstärke in der Mitte [V]
    const float vol = (s.vol & 0x7F) / 127.0f;
    const float pan = (s.pan & 0x7F) / 127.0f;
    const float l = vol * std::min(1.0f, 2.0f * (1.0f - pan));
    const float r = vol * std::min(1.0f, 2.0f * pan);
    s.voice = mixer::play(it->second, l, r, s.loop != 0) & 0xFFFF;
    if (auto si = g_slot_info.find(p); si != g_slot_info.end() && !s.loop)
        subtitles::start(si->second.name, si->second.seconds);
    return s.voice;
}

// 0x118B0 sample_stop(eax = Slot)
static uint32_t sample_stop_impl(uint32_t, uint32_t, uint32_t, uint32_t);
uint32_t bs_sound_sample_stop(uint32_t p, uint32_t d, uint32_t b, uint32_t c) {
    return bs::ersatz::glue_call(0x118B0, sample_stop_impl, p, d, b, c);
}
static uint32_t sample_stop_impl(uint32_t p, uint32_t, uint32_t, uint32_t) {
    if (!active()) return 0;
    Slot &s = slot(p);
    if (s.buf == 0 || s.voice == 0) return 0;
    if (auto si = g_slot_info.find(p); si != g_slot_info.end()) subtitles::stop(si->second.name);
    stop_voice(s);
    s.voice = 0;
    return 0;
}

}  // extern "C"

namespace bs::audio {

void reset_glue() {
    bs_sound_exit(0, 0, 0, 0);  // falls das Programm ohne sound_exit endete
    g_samples.clear();
    g_slot_info.clear();
}

}  // namespace bs::audio
