#include "audio/opl_driver.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>

#include "audio/wav.h"
#include "dos/vfs.h"
#include "platform/log.h"

namespace bs::audio {
namespace {

// Tabellen der Bibliothek [B] (Bericht des Analyse-Agenten, docs/sound.md §6)
constexpr uint16_t kFnum[12] = {345, 365, 387, 410, 435, 460, 488, 517, 547, 580, 615, 651};  // 0x2E37D
constexpr uint16_t kFnumDiff[12] = {20, 22, 23, 25, 25, 28, 29, 30, 33, 35, 36, 39};          // 0x2E365
constexpr int kVoiceOrder[18] = {17, 16, 15, 8, 7, 6, 14, 11, 13, 10, 12, 9, 5, 2, 4, 1, 3, 0};  // 0x870C2
constexpr int kOpOffset[9] = {0, 1, 2, 8, 9, 10, 16, 17, 18};  // Operator 1 je Kanal, Operator 2 = +3
constexpr int kDrumChannel = 9;

std::vector<uint8_t> read_file(const std::filesystem::path &p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

// --- Laden --------------------------------------------------------------------------------------

bool OplDriver::load_patches(const std::string &txt, const std::string &patch_dir) {
    m_bank = {};
    for (auto &s : m_drum_samples) s = {};
    for (auto &s : m_prog_samples) s = {};
    auto path = vfs::find(txt.c_str());
    if (!path) path = vfs::find((patch_dir + "WAV.TXT").c_str());  // Ersatz wie im Original [B]
    if (!path) return false;
    std::ifstream in(*path);
    std::string line;
    const int rate = int(m_opl.rate());
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream ss(line);
        std::vector<std::string> tok;
        for (std::string t; ss >> t;) tok.push_back(t);
        if (tok.empty() || tok[0][0] == 't' || tok[0][0] == ';') continue;
        // Zahl-Tokens: fN, dNN, iNN, vNN, pNN, oNN; Ein-Buchstaben-Flags; letztes Token = Datei.
        int bank = -1, drum = -1, prog = -1, vol = 0x80, pan = 0x80, base = 60;
        std::string file;
        for (const auto &t : tok) {
            const bool num = t.size() > 1 && std::all_of(t.begin() + 1, t.end(), ::isdigit);
            if (num) {
                const int v = std::stoi(t.substr(1));
                switch (t[0]) {
                    case 'f': bank = v; break;
                    case 'd': drum = v; break;
                    case 'i': prog = v; break;
                    case 'v': vol = v; break;
                    case 'p': pan = v; break;
                    case 'o': base = v; break;
                    default: break;
                }
            } else if (t.size() > 1) {
                file = t;
            }
        }
        if (bank == 0 && !file.empty()) {  // nur Slot 0 wird je benutzt [B]
            const auto bp = vfs::find((patch_dir + file).c_str());
            const auto d = bp ? read_file(*bp) : std::vector<uint8_t>{};
            if (d.size() < 0x28) {
                log::warn("Musik: Bank %s fehlt", file.c_str());
                continue;
            }
            const int nmel = d[0x20], ndrum = d[0x22];  // nur die Low-Bytes zählen [B] (0x35065)
            m_bank.first_drum = d[0x26];
            auto rec = [&](int i) {
                Record r;
                const size_t off = 0x28 + size_t(i) * 24;
                if (off + 24 > d.size()) return r;
                std::memcpy(r.b.data(), &d[off], 24);
                // leer, wenn Op1- und Op2-Dword 0 oder Flag FFh [B]
                r.empty = r.b[0] == 0xFF || (std::memcmp(&r.b[2], "\0\0\0\0", 4) == 0 &&
                                              std::memcmp(&r.b[8], "\0\0\0\0", 4) == 0);
                return r;
            };
            for (int i = 0; i < nmel; ++i) m_bank.melodic.push_back(rec(i));
            for (int i = 0; i < ndrum; ++i) m_bank.drums.push_back(rec(nmel + i));
            m_bank.loaded = true;
        } else if ((drum >= 0 || prog >= 0) && !file.empty()) {
            Wav w;
            const auto wp = vfs::find((patch_dir + file).c_str());
            if (!wp || !load_wav(*wp, &w)) {
                log::warn("Musik: Sample %s fehlt", file.c_str());
                continue;
            }
            const SDL_AudioSpec dst{SDL_AUDIO_F32, 2, rate};
            Uint8 *out = nullptr;
            int len = 0;
            if (!SDL_ConvertAudioSamples(&w.spec, w.data.data(), int(w.data.size()), &dst, &out, &len)) continue;
            auto frames = std::make_shared<std::vector<float>>(reinterpret_cast<float *>(out),
                                                               reinterpret_cast<float *>(out) + len / 4);
            SDL_free(out);
            SampleMap &m = drum >= 0 ? m_drum_samples[drum & 127] : m_prog_samples[prog & 127];
            m = {frames, vol, pan, base};
        }
    }
    if (!m_bank.loaded) log::warn("Musik: keine FM-Bank in %s", log::u8(*path).c_str());
    return true;
}

// --- Register -----------------------------------------------------------------------------------

void OplDriver::write(int v, int reg, uint8_t value) {
    // reg: 20h/40h/60h/80h/E0h (Operator 1, +3 für Operator 2 über die Aufrufer), A0h/B0h/C0h (Kanal)
    const int bank = v >= 9 ? 0x100 : 0;
    m_opl.write(uint16_t(bank | reg), value);
}

void OplDriver::reset() {
    m_opl.reset();
    m_opl.write(0x105, 0x01);  // OPL3-Modus
    m_opl.write(0x104, 0x00);  // keine 4-Op-Paare
    m_opl.write(0x001, 0x00);
    m_opl.write(0x0BD, 0xC0);  // Tremolo/Vibrato tief, kein Rhythmusmodus [B] (0x34ADC)
    m_opl.write(0x008, 0x40);
    m_voice = {};
    m_ch = {};
    m_pending.clear();
    m_samples.clear();
}

int OplDriver::strength(const Voice &v) const {
    // S = min(255, (vel + CC7·3/2) · E / 157), E = CC11 · mvol / 16 [B] (0x2E9CD)
    const Channel &c = m_ch[v.ch];
    const int e = c.cc11 * m_master / 16;
    return std::min(255, (v.vel + c.cc7 * 3 / 2) * e / 157);
}

void OplDriver::set_levels(int vi) {
    const Voice &v = m_voice[vi];
    const auto &b = v.rec->b;
    const int s = strength(v);
    const int c = vi % 9, op1 = kOpOffset[c], op2 = op1 + 3;
    auto level = [&](uint8_t r40, bool carrier) {
        if (!carrier) return r40;
        const int tl = r40 & 0x3F;
        const int att = 63 - std::min(63, (((63 - tl) * s) >> 8) + 1);
        return uint8_t((r40 & 0xC0) | att);
    };
    write(vi, 0x40 + op1, level(b[3], b[7] & 1));  // Op1 ist bei additiver Verbindung Träger
    write(vi, 0x40 + op2, level(b[9], true));
}

void OplDriver::set_pitch(int vi) {
    Voice &v = m_voice[vi];
    const Channel &c = m_ch[v.ch];
    int note = v.note;
    if (v.ch == kDrumChannel) note = v.rec->b[1];  // feste Note
    else note += int8_t(v.rec->b[1]);              // Transponierung [B]
    // Tonhöhe in 1/4096 Halbton; Bend = (Wert − 8192) · Range / 256 [B] (0x2E397)
    const int p = std::max(0, note * 4096 + (v.ch == kDrumChannel ? 0 : (c.bend - 8192) * c.range / 256));
    const int n = p >> 12, frac = p & 0xFFF;
    const int block = std::clamp(n / 12 - 1, 0, 7);
    const int fnum = kFnum[n % 12] + (((frac >> 3) * kFnumDiff[n % 12]) >> 9);
    write(vi, 0xA0 + vi % 9, uint8_t(fnum));
    v.b0 = uint8_t((block << 2) | ((fnum >> 8) & 3));
    write(vi, 0xB0 + vi % 9, uint8_t(v.b0 | (v.on ? 0x20 : 0)));
}

void OplDriver::key_off(int vi) {
    Voice &v = m_voice[vi];
    if (v.on) write(vi, 0xB0 + vi % 9, v.b0);
    v.on = false;
    v.held = false;
    v.stamp = ++m_clock;
}

// Freie Stimme in der Reihenfolge der Bibliothek, sonst stehlen: Stimme mit der höchsten
// Kanalnummer, wenn sie >= dem neuen Kanal ist [B] (0x2F9F2). Vereinfacht: die frei gewordene, die am
// längsten ausklingt, zuerst.
int OplDriver::allocate(int ch) {
    int best = -1;
    for (int vi : kVoiceOrder)
        if (!m_voice[vi].on && !m_voice[vi].held && (best < 0 || m_voice[vi].stamp < m_voice[best].stamp)) best = vi;
    if (best >= 0) return best;
    for (int vi : kVoiceOrder)
        if (m_voice[vi].held) {
            key_off(vi);
            return vi;
        }
    for (int vi : kVoiceOrder)
        if (m_voice[vi].ch >= ch && (best < 0 || m_voice[vi].ch > m_voice[best].ch)) best = vi;
    return best;
}

// --- MIDI ---------------------------------------------------------------------------------------

void OplDriver::note_on(int ch, int note, int vel) {
    Channel &c = m_ch[ch];
    // Sample statt FM, wenn eingetragen [B] (0x38BB7)
    const SampleMap *sm = ch == kDrumChannel ? &m_drum_samples[note & 127] : &m_prog_samples[c.prog & 127];
    if (sm->frames) {
        Voice tmp;
        tmp.ch = ch;
        tmp.vel = vel;
        int s = strength(tmp);
        if (sm->vol != 0x80) s = s * sm->vol / 128;
        s >>= 1;
        const int pan = sm->pan != 0x80 ? sm->pan : c.pan;
        // Lautstärkebyte → Pegel quadratisch: In DOSBox-X ist das Schlagzeug von TOWNS2 (Byte 11–14) 0,102-mal
        // so laut wie linear gerechnet, (12,5/127)² = 0,097; bei 127 (Hintergrundschleifen) Gewinn 1,0
        // (docs/sound.md §4.1) [B für DOSBox-X; wo die Bibliothek das rechnet, ist offen].
        const float lin = s / 127.0f, g = lin * lin, pr = std::clamp(pan / 127.0f, 0.0f, 1.0f);
        // Tonhöhe bei Programmsamples (note − o + 64) noch nicht umgesetzt [V]
        m_samples.push_back({sm->frames, 0, g * std::min(1.0f, 2 * (1 - pr)), g * std::min(1.0f, 2 * pr)});
        return;
    }
    if (!m_bank.loaded) return;
    const Record *rec = nullptr;
    if (ch == kDrumChannel) {
        const int i = note - m_bank.first_drum;
        if (i >= 0 && i < int(m_bank.drums.size())) rec = &m_bank.drums[i];
    } else if (c.prog < int(m_bank.melodic.size())) {
        rec = &m_bank.melodic[c.prog];
    }
    if (!rec || rec->empty) return;
    const int vi = allocate(ch);
    if (vi < 0) return;
    Voice &v = m_voice[vi];
    if (v.on) write(vi, 0xB0 + vi % 9, v.b0);  // gestohlen
    v = {ch, note, vel, rec, false, false, ++m_clock, 0};
    // Patch schreiben: 20/40/60/80/E0 für beide Operatoren, C0 mit Pan-Bits (OPL3) [B]
    const auto &b = rec->b;
    const int op1 = kOpOffset[vi % 9], op2 = op1 + 3;
    const int regs[5] = {0x20, 0x40, 0x60, 0x80, 0xE0};
    for (int i = 0; i < 5; ++i) {
        write(vi, regs[i] + op1, b[2 + i]);
        write(vi, regs[i] + op2, b[8 + i]);
    }
    // Pan aus CC10 beim Anschlag: ≤16 links, ≥111 rechts, sonst beide [B] (17–47 spielt die
    // Bibliothek zweistimmig; hier vereinfacht beide [V])
    const uint8_t pan_bits = c.pan <= 16 ? 0x10 : c.pan >= 111 ? 0x20 : 0x30;
    write(vi, 0xC0 + vi % 9, uint8_t((b[7] & 0xCF) | pan_bits));
    set_levels(vi);
    set_pitch(vi);  // ohne Key-on
    v.on = true;
    m_pending.push_back(vi);
}

void OplDriver::flush_pending() {
    for (int vi : m_pending)
        if (m_voice[vi].on) write(vi, 0xB0 + vi % 9, uint8_t(m_voice[vi].b0 | 0x20));
    m_pending.clear();
}

void OplDriver::note_off(int ch, int note) {
    for (int vi = 0; vi < 18; ++vi) {
        Voice &v = m_voice[vi];
        if (!v.on || v.ch != ch || v.note != note) continue;
        if (m_ch[ch].sustain) {
            v.held = true;
            continue;
        }
        key_off(vi);
        std::erase(m_pending, vi);
    }
}

void OplDriver::program(int ch, int prog) { m_ch[ch].prog = prog; }  // wirkt ab der nächsten Note

void OplDriver::control(int ch, int cc, int value) {
    Channel &c = m_ch[ch];
    switch (cc) {
        case 7: c.cc7 = value; break;   // nur für neue Noten [B]
        case 10: c.pan = value; break;  // dito
        case 11:
            c.cc11 = value;
            for (int vi = 0; vi < 18; ++vi)
                if (m_voice[vi].on && m_voice[vi].ch == ch) set_levels(vi);
            break;
        case 64:
            c.sustain = value >= 64;
            if (!c.sustain)
                for (int vi = 0; vi < 18; ++vi)
                    if (m_voice[vi].ch == ch && m_voice[vi].held) key_off(vi);
            break;
        case 121: c.cc7 = 127, c.cc11 = 127, c.pan = 64, c.bend = 8192, c.sustain = false; break;
        case 123:
            for (int vi = 0; vi < 18; ++vi)
                if (m_voice[vi].ch == ch) key_off(vi);
            break;
        default: break;  // CC0/1/91/93 speichert die Bibliothek nur [B]
    }
}

void OplDriver::pitch_bend(int ch, int value) {
    m_ch[ch].bend = value;
    for (int vi = 0; vi < 18; ++vi)
        if (m_voice[vi].on && m_voice[vi].ch == ch && m_voice[vi].rec) set_pitch(vi);
}

void OplDriver::all_notes_off() {
    for (int vi = 0; vi < 18; ++vi) key_off(vi);
    m_pending.clear();
    m_samples.clear();
}

void OplDriver::set_master(int mvol) {
    m_master = std::clamp(mvol, 0, 16);
    for (int vi = 0; vi < 18; ++vi)
        if (m_voice[vi].on && m_voice[vi].rec) set_levels(vi);
}

void OplDriver::mix_samples(int16_t *out, int n) {
    for (auto &s : m_samples) {
        const auto &f = *s.frames;
        const size_t total = f.size() / 2;
        for (int i = 0; i < n && s.pos < total; ++i, ++s.pos) {
            const int l = out[2 * i] + int(f[2 * s.pos] * s.l * 32767);
            const int r = out[2 * i + 1] + int(f[2 * s.pos + 1] * s.r * 32767);
            out[2 * i] = int16_t(std::clamp(l, -32768, 32767));
            out[2 * i + 1] = int16_t(std::clamp(r, -32768, 32767));
        }
    }
    std::erase_if(m_samples, [](const SampleVoice &s) { return s.pos >= s.frames->size() / 2; });
}

}  // namespace bs::audio
