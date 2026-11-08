// Musik: MIDI-Songs der Engine (MIDI\X.MID + X.TXT). Stand: Schnittstelle, noch ohne Klang; die
// OPL3-Wiedergabe mit den Originalbänken folgt (docs/decisions.md 10).
#pragma once

#include <cstdint>
#include <string>

namespace bs::audio::music {

void init();
void shutdown();
bool load(const std::string &midi_dos_path, const std::string &txt_dos_path);
void unload();
void start();
void stop();
bool ended();
void set_volume(uint8_t vol);  // 0–127

}  // namespace bs::audio::music
