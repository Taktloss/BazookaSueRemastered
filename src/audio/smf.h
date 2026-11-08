// Standard-MIDI-Dateien (Typ 0 und 1) in eine zeitlich sortierte Ereignisliste einlesen.
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace bs::audio {

struct MidiEvent {
    uint32_t tick;
    uint8_t status;  // 8n–En Kanalereignis, 0xFF Meta
    uint8_t a, b;    // Datenbytes; bei Meta: a = Typ
    uint32_t meta;   // Meta 51h (Tempo): Mikrosekunden je Viertel
};

struct Smf {
    uint16_t ppq = 0;
    std::vector<MidiEvent> events;  // nach tick sortiert, Spurreihenfolge bleibt bei Gleichstand
    uint32_t end_tick = 0;          // letztes Spurende
};

bool load_smf(const std::filesystem::path &path, Smf *out);

}  // namespace bs::audio
