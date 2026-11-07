#include "cdaudio/mscdex.h"

#include <cstring>

#include "platform/log.h"
#include "runtime/memory.h"

namespace bs::cdaudio {
namespace {

// Inhaltsverzeichnis der Original-CD (docs/inventory.md §1):
//  Spur 1 Daten: LBA 0–232 857 [B]
//  Spur 2 Audio: Bereich 232 858–269 836 [B]; eine einzige Spur und 150 Sektoren Pregap [V]
constexpr uint32_t kTrack2Lba = 232858 + 150;
constexpr uint32_t kLeadoutLba = 269837;
constexpr uint8_t kFirstTrack = 1, kLastTrack = 2;

constexpr uint16_t kStatusDone = 0x0100, kStatusBusy = 0x0200, kStatusError = 0x8000;
constexpr uint16_t kErrUnknownCommand = 0x03;

// Rotbuch-Adresse (Frame, Sekunde, Minute, 0) als Dword wie in MSCDEX.
uint32_t msf(uint32_t lba) {
    const uint32_t f = lba + 150;
    return (f % 75) | ((f / 75 % 60) << 8) | ((f / 75 / 60) << 16);
}

bool g_playing = false;

template <class T>
T rd(const uint8_t *p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}
template <class T>
void wr(uint8_t *p, T v) {
    std::memcpy(p, &v, sizeof v);
}

uint8_t *far_ptr(const uint8_t *p) {  // Offset:Segment aus dem Anfragekopf
    return static_cast<uint8_t *>(mem::ptr((uint32_t(rd<uint16_t>(p + 2)) << 4) + rd<uint16_t>(p)));
}

// IOCTL-Eingabe (Befehl 03h): Steuerblock an der Übertragungsadresse.
uint16_t ioctl_input(uint8_t *cb) {
    switch (cb[0]) {
        case 0x00:  // Adresse des Gerätetreiberkopfs
            wr<uint32_t>(cb + 1, 0);
            return kStatusDone;
        case 0x01:  // Kopfposition
            wr<uint32_t>(cb + 2, 0);
            return kStatusDone;
        case 0x06:  // Gerätestatus: Tür zu, Rohlesen, Audio möglich (Bit 4), Rotbuch (Bit 9)
            wr<uint32_t>(cb + 1, (1u << 4) | (1u << 9) | (1u << 2));
            return kStatusDone;
        case 0x07:  // Sektorgröße
            wr<uint16_t>(cb + 2, 2048);
            return kStatusDone;
        case 0x08:  // Datenträgergröße
            wr<uint32_t>(cb + 1, kLeadoutLba);
            return kStatusDone;
        case 0x09:  // Medium gewechselt? 1 = nein
            cb[1] = 1;
            return kStatusDone;
        case 0x0A:  // Audio-Disk-Info: erste/letzte Spur, Lead-out
            cb[1] = kFirstTrack;
            cb[2] = kLastTrack;
            wr<uint32_t>(cb + 3, msf(kLeadoutLba));
            return kStatusDone;
        case 0x0B: {  // Spurinfo: Startadresse, Steuerbits (0x40 = Daten)
            const uint8_t t = cb[1];
            if (t < kFirstTrack || t > kLastTrack) return kStatusDone | kStatusError | 0x08;
            wr<uint32_t>(cb + 2, msf(t == 1 ? 0 : kTrack2Lba));
            cb[6] = t == 1 ? 0x40 : 0x00;
            return kStatusDone;
        }
        case 0x0C:  // Q-Kanal: aktuelle Position; ohne Wiedergabe alles 0
            std::memset(cb + 1, 0, 10);
            return kStatusDone;
        case 0x0F:  // Audio-Status: pausiert?, Fortsetzen-Start/-Ende
            std::memset(cb + 1, 0, 10);
            return kStatusDone;
        default:
            log::warn("MSCDEX: IOCTL-Eingabe %02Xh nicht umgesetzt", cb[0]);
            return kStatusDone | kStatusError | kErrUnknownCommand;
    }
}

}  // namespace

void device_request(uint8_t *h) {
    const uint8_t cmd = h[2];
    uint16_t status = kStatusDone;
    switch (cmd) {
        case 0x03: status = ioctl_input(far_ptr(h + 0x0E)); break;
        case 0x0C: break;          // IOCTL-Ausgabe (Auswerfen, Sperren …): ignorieren
        case 0x0D: break;          // Gerät öffnen
        case 0x0E: break;          // Gerät schließen
        case 0x84: {               // Audio abspielen: +0Dh Adressmodus, +0Eh Start, +12h Anzahl
            const uint32_t start = rd<uint32_t>(h + 0x0E), count = rd<uint32_t>(h + 0x12);
            log::info("MSCDEX: Audio abspielen ab %s 0x%08X, %u Sektoren (noch stumm)",
                      h[0x0D] ? "MSF" : "LBA", start, count);
            g_playing = true;
            break;
        }
        case 0x85:  // Audio anhalten
            g_playing = false;
            break;
        case 0x88:  // Audio fortsetzen
            break;
        default:
            log::warn("MSCDEX: Befehl %02Xh nicht umgesetzt", cmd);
            status = kStatusDone | kStatusError | kErrUnknownCommand;
    }
    if (g_playing && cmd == 0x03) status |= kStatusBusy;
    wr<uint16_t>(h + 3, status);
    log::trace(log::Channel::Int, "MSCDEX: Befehl %02Xh%s -> Status %04X", cmd,
               cmd == 0x03 ? " (IOCTL-Eingabe)" : "", status);
}

}  // namespace bs::cdaudio
