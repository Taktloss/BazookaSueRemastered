#include "audio/opl.h"

#include <algorithm>

#include "ymfm_opl.h"

namespace bs::audio {

namespace {
constexpr uint32_t kClock = 14318180;  // OPL3-Takt auf Sound-Blaster-Karten
}

struct Opl3::Impl {
    ymfm::ymfm_interface intf;
    ymfm::ymf262 chip{intf};
};

Opl3::Opl3() : m(std::make_unique<Impl>()) { reset(); }
Opl3::~Opl3() = default;

void Opl3::reset() { m->chip.reset(); }

void Opl3::write(uint16_t reg, uint8_t value) {
    const uint32_t bank = (reg & 0x100) ? 2 : 0;
    m->chip.write(bank, uint8_t(reg));
    m->chip.write(bank + 1, value);
}

void Opl3::generate(int16_t *out, int n) {
    ymfm::ymf262::output_data o;
    for (int i = 0; i < n; ++i) {
        m->chip.generate(&o);
        out[2 * i] = int16_t(std::clamp(o.data[0], -32768, 32767));
        out[2 * i + 1] = int16_t(std::clamp(o.data[1], -32768, 32767));
    }
}

uint32_t Opl3::rate() const { return m->chip.sample_rate(kClock); }

}  // namespace bs::audio
