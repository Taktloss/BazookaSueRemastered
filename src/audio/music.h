// Musik: MIDI-Songs der Engine (MIDI\X.MID + X.TXT) als OPL3-FM mit den Originalbänken
// (docs/decisions.md 10, docs/sound.md §6).
#pragma once

#include <cstdint>
#include <string>

namespace bs::audio::music {

void init();
void shutdown();
bool load(const std::string &midi_dos_path, const std::string &txt_dos_path, const std::string &patch_dir);
void unload();
void start();
void stop();
bool ended();
// Einstellung „Musik“ des Ports (Faktor, 1 = wie im Original); wirkt sofort und nach Neustarts weiter.
void set_user_gain(float gain);
void set_volume(uint8_t vol);  // Glue-Lautstärke 0–16, 16 = unverändert [B]

}  // namespace bs::audio::music
