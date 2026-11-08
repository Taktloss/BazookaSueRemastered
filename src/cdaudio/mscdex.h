// MSCDEX (int 2Fh/15xxh): CD-Laufwerk und CD-Audio.
//
// Die Engine spielt die einzige Audiospur über einen Skriptbefehl (0x18351 -> cd_play_track
// 0x10640): IOCTL 0Ah/0Bh für Spuranfang und -ende, 85h anhalten, 84h abspielen (LBA) [B]
// (docs/cdaudio.md). Die Wiedergabe übernimmt player.cpp.
#pragma once

#include <cstdint>
#include <filesystem>

namespace bs::cdaudio {

constexpr uint16_t kDrive = 3;  // D: (0 = A:) [V] beliebig, vfs ignoriert Laufwerksbuchstaben

// Gerätetreiber-Anfrage (int 2Fh/1510h), Kopf an der linearen Adresse header.
void device_request(uint8_t *header);

// Audioquelle: Rohabbild oder Verzeichnis mit trackNN.wav (leer = stumm).
void init(const std::filesystem::path &source);
void shutdown();

}  // namespace bs::cdaudio
