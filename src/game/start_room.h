// Entwicklerhilfe: im Raum eines anderen Skripts starten (BS_RAUM=<Name>), z. B. für Zwischensequenzen.
#pragma once

#include <cstdint>

namespace bs::start_room {

// Aufgerufen vor LOAD_SCRIPT (0x156E0) mit der Adresse des Operanden (u32 Record-Offset in CODE):
// Der erste Sprung aus CHEAT in den ersten Raum (TOWN1) geht stattdessen zum Skript aus BS_RAUM.
void before_load_script(uint32_t operand_lin);

}  // namespace bs::start_room
