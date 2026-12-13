// MIDI -> OPL3 nach dem FM-Treiber der Soundbibliothek („Sound Drive“), docs/sound.md §6.
//
// Umfang: OPL3-Modus mit 18 2-Op-Stimmen, Bank f0 aus der Patchliste (alle Songs nutzen nur sie:
// CC114 für andere Bänke kommt nicht vor [B]). Drums (Kanal 10) und Programme mit Sample-Eintrag
// spielen WAVs aus PATCH\ statt FM.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "audio/opl.h"

namespace bs::audio {

class OplDriver {
public:
    explicit OplDriver(Opl3 &opl) : m_opl(opl) {}
    // Patchliste (MIDI\X.TXT) laden; patch_dir = DOS-Pfad des PATCH-Verzeichnisses mit „\“ am Ende.
    bool load_patches(const std::string &txt_dos_path, const std::string &patch_dir);
    void reset();
    void note_on(int ch, int note, int vel);
    void note_off(int ch, int note);
    void program(int ch, int prog);
    void control(int ch, int cc, int value);
    void pitch_bend(int ch, int value);  // 0–16383, Mitte 8192
    void all_notes_off();
    void set_master(int mvol);  // Glue-Lautstärke 0–16 (16 = unverändert)

    // Key-on erst nach einem erzeugten Sample schreiben, damit der Emulator die Flanke sieht.
    bool has_pending() const { return !m_pending.empty(); }
    void flush_pending();
    // Sample-Stimmen (Drums) auf out addieren: n Stereo-Frames int16 mit der OPL-Rate.
    void mix_samples(int16_t *out, int n);

private:
    struct Record {
        std::array<uint8_t, 24> b{};
        bool empty = true;
    };
    struct Bank {
        std::vector<Record> melodic, drums;
        int first_drum = 0;
        bool loaded = false;
    };
    struct SampleMap {
        std::shared_ptr<std::vector<float>> frames;  // Stereo, OPL-Rate
        int vol = 0x80, pan = 0x80, base = 60;
        int bits = 8, channels = 1;  // Format der Datei (lib_volume.h)
    };
    struct Channel {
        int prog = 0, cc7 = 127, cc11 = 127, pan = 64, bend = 8192, range = 256;
        bool sustain = false;
    };
    struct Voice {
        int ch = -1, note = -1, vel = 0;
        const Record *rec = nullptr;
        bool on = false, held = false;
        uint64_t stamp = 0;  // Zeitpunkt der Belegung/Freigabe für die Vergabe
        uint8_t b0 = 0;      // zuletzt geschriebenes B0h ohne Key-on
    };
    struct SampleVoice {
        std::shared_ptr<std::vector<float>> frames;
        size_t pos = 0;
        float l = 0, r = 0;
    };

    void write(int voice, int reg, uint8_t value);
    int allocate(int ch);
    void key_off(int v);
    void set_pitch(int v);
    void set_levels(int v);
    int strength(const Voice &v) const;

    Opl3 &m_opl;
    Bank m_bank;
    std::array<SampleMap, 128> m_drum_samples, m_prog_samples;
    std::array<Channel, 16> m_ch;
    std::array<Voice, 18> m_voice;
    std::vector<int> m_pending;
    std::vector<SampleVoice> m_samples;
    uint64_t m_clock = 0;
    int m_master = 16;
};

}  // namespace bs::audio
