// Programmierbarer Intervall-Timer (8253/8254, Ports 40h–43h) und Taktquelle für den
// Timer-Interrupt (IRQ 0 -> int 08h).
#pragma once

#include <cstdint>

namespace bs::pit {

void init();
void shutdown();

bool handles_port(uint16_t port);
uint8_t in(uint16_t port);
void out(uint16_t port, uint8_t value);

// Aktuelle Frequenz von Kanal 0 in Hz.
double frequency();
// Aktueller Teiler von Kanal 0 (1–65536).
uint32_t reload();

}  // namespace bs::pit
