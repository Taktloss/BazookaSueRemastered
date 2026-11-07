// MSCDEX (int 2Fh/15xxh): CD-Laufwerk und CD-Audio.
//
// Stand Meilenstein „Start“: Gerätebefehle werden beantwortet, Audio wird noch nicht abgespielt
// (nur protokolliert). Die Wiedergabe aus dem Image bzw. einer Audiodatei folgt im Meilenstein
// CD-Audio.
#pragma once

#include <cstdint>

namespace bs::cdaudio {

constexpr uint16_t kDrive = 3;  // D: (0 = A:) [V] beliebig, vfs ignoriert Laufwerksbuchstaben

// Gerätetreiber-Anfrage (int 2Fh/1510h), Kopf an der linearen Adresse header.
void device_request(uint8_t *header);

}  // namespace bs::cdaudio
