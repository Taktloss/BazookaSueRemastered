// VGA-Register, die das Spiel direkt anspricht: DAC (Palette, 3C7h–3C9h) und Statusregister 3DAh
// (Bit 3 = vertikaler Strahlrücklauf). Siehe docs/gfx.md.
#pragma once

#include <array>
#include <cstdint>

namespace bs::gfx::vga {

// 256 Einträge, je 6 Bit pro Kanal wie im VGA-DAC.
using Palette = std::array<std::array<uint8_t, 3>, 256>;
const Palette &palette();
// Gesamter DAC-Zustand (Palette und Zeiger), für den Prüfmodus der Ersatzfunktionen.
struct DacState {
    Palette pal;
    uint8_t write_index, read_index;
    int write_comp, read_comp;
    bool operator==(const DacState &) const = default;
};
DacState dac_state();
void set_dac_state(const DacState &s);
// Hat die Engine in den letzten 100 ms den Strahlrücklauf abgefragt? Dann gibt nur der Rücklauf
// Bilder aus, nicht zusätzlich der Timer (sonst Bildrisse mitten im Zeichnen, z. B. im Intro).
bool retrace_polled_recently();

// Port-Zugriffe; port ist bereits auf 10 Bit maskiert (ISA-Dekodierung).
bool handles_port(uint16_t port);
uint8_t in(uint16_t port);
void out(uint16_t port, uint8_t value);

}  // namespace bs::gfx::vga
