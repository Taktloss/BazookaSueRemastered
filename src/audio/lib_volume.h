// Lautstärke und Panorama wie in der Soundbibliothek des Originals [B] (docs/sound.md §4.1).
//
// Die Bibliothek setzt die Lautstärke v (0–127) erst um (0x381AF, Zweig für die Sound Blaster 16):
//   u = v ≥ 64 ? (v − 64) / 2 + 96 : 3·v / 2
// und mischt dann in Zweierpotenzen, ohne Multiplikation:
//   16 Bit: Wert >> ((127 − u) >> 4)   (0x36926, Panorama 0x369B2)
//   8 Bit:  Wert << (u >> 4)           (0x3665F, Panorama 0x366E7), Ziel 16 Bit
// 8-Bit-Samples kommen deshalb höchstens mit halber Amplitude heraus (Schub 7 statt 8).
// Panorama nur bei Mono: p < 60 senkt rechts auf (p·u) >> 6, p > 68 links auf ((127 − p)·u) >> 6.
// Gemessen in DOSBox-X mit der Stadtschleife MYTBG1 (16 Bit) bei v = 32…127: 1/16, 1/8, ½, ½, 1, 1, 1.
#pragma once

#include <cmath>

namespace bs::audio {

struct LibGain {
    float l, r;
};

inline LibGain lib_gain(int vol, int pan, int bits, int channels) {
    const int v = vol & 0x7F;
    const int u = v >= 64 ? (v - 64) / 2 + 96 : 3 * v / 2;
    int ul = u, ur = u;
    if (channels == 1) {
        const int p = pan & 0x7F;
        if (p < 0x3C) ur = ((p * u) >> 6) & 0xFF;
        else if (p > 0x44) ul = (((0x7F - p) * u) >> 6) & 0xFF;
    }
    auto g = [bits](int x) {
        return bits == 16 ? std::ldexp(1.0f, -((0x7F - x) >> 4)) : std::ldexp(1.0f, (x >> 4) - 8);
    };
    return {g(ul), g(ur)};
}

}  // namespace bs::audio
