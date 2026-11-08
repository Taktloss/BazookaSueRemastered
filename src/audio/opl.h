// OPL3 (YMF262) über ymfm. Registeradressen 000h–1FFh wie an Port 388h/38Ah.
#pragma once

#include <cstdint>
#include <memory>

namespace bs::audio {

class Opl3 {
public:
    Opl3();
    ~Opl3();
    void reset();
    void write(uint16_t reg, uint8_t value);
    // n Stereo-Samples (int16, L/R) mit rate() erzeugen.
    void generate(int16_t *out, int n);
    uint32_t rate() const;  // 49 716 Hz bei 14,318 MHz

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}  // namespace bs::audio
