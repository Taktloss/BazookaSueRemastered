// Mischer für Samples (Sprache, Effekte) und Musik: ein SDL3-Audiostream, Float, Stereo.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "audio/wav.h"

namespace bs::audio::mixer {

constexpr int kRate = 44100;

// Sample im Mischformat (Float, Stereo, kRate).
struct Sample {
    std::vector<float> frames;  // L, R, L, R, …
    int bits = 16, channels = 2;  // Format der Datei (für die Lautstärke der Bibliothek, lib_volume.h)
    size_t frame_count() const { return frames.size() / 2; }
};

void init();
void shutdown();

std::shared_ptr<const Sample> convert(const Wav &wav);

// Stimme starten; Rückgabe: Kennung > 0. gain_l/gain_r 0–1.
uint32_t play(std::shared_ptr<const Sample> s, float gain_l, float gain_r, bool loop);
void stop(uint32_t voice);
void stop_all();
bool playing(uint32_t voice);

// Musikquelle: füllt frames Stereo-Frames (addiert nicht, schreibt). Läuft im Audio-Thread.
using MusicSource = std::function<void(float *out, int frames)>;
void set_music(MusicSource src);
void set_music_gain(float gain);

}  // namespace bs::audio::mixer
