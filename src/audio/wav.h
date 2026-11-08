// WAV-Dateien des Spiels laden (RIFF/WAVE, PCM).
//
// Die Dateien haben Eigenheiten (docs/inventory.md §3.3): falsches RIFF-Längenfeld, Chunks hinter
// „data“, Füllbytes. Der Parser verlässt sich deshalb nur auf die Chunks und das Dateiende.
#pragma once

#include <SDL3/SDL_audio.h>

#include <cstdint>
#include <filesystem>
#include <vector>

namespace bs::audio {

struct Wav {
    SDL_AudioSpec spec{};       // Format der Datei (U8 bzw. S16LE)
    std::vector<uint8_t> data;  // PCM-Daten aus dem data-Chunk
};

bool load_wav(const std::filesystem::path &path, Wav *out);

}  // namespace bs::audio
