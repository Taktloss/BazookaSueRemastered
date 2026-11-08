// CD-Audio-Wiedergabe (Rotbuch, 44,1 kHz, 16 Bit, Stereo) über einen SDL3-Audiostream.
//
// Quelle (Kommandozeile --cd):
//  - Rohabbild der Original-CD (.img/.bin, 2352 Byte je Sektor ab LBA 0), oder
//  - Verzeichnis mit trackNN.wav (Audio der Spur NN, beliebiges WAV-Format, wird umgerechnet).
// Ohne Quelle läuft alles wie mit CD, nur stumm.
#pragma once

#include <cstdint>
#include <filesystem>

namespace bs::cdaudio::player {

// track_lba: Startadresse (LBA) jeder Spur für die WAV-Zuordnung, Index = Spurnummer.
void init(const std::filesystem::path &source, const uint32_t *track_lba, int last_track);
void shutdown();

void play(uint32_t lba, uint32_t sectors);  // ersetzt eine laufende Wiedergabe
void pause();                               // MSCDEX 85h bei laufender Wiedergabe
void stop();                                // MSCDEX 85h im Pausezustand
bool resume();                              // MSCDEX 88h; false: nichts pausiert
void set_volume(uint8_t left, uint8_t right);

struct State {
    bool playing = false, paused = false;
    uint32_t lba = 0;               // aktuelle Position
    uint32_t start = 0, end = 0;    // Bereich der letzten Wiedergabe (end exklusiv)
};
State state();

}  // namespace bs::cdaudio::player
