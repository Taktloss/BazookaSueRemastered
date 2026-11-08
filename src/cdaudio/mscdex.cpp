#include "cdaudio/mscdex.h"

#include <cstring>

#include "cdaudio/player.h"

#include "platform/log.h"
#include "runtime/memory.h"

namespace bs::cdaudio {
namespace {

// Inhaltsverzeichnis der Original-CD (docs/inventory.md §1):
//  Spur 1 Daten: LBA 0–232 857 [B]
//  Spur 2 Audio: Bereich 232 858–269 836 [B]; eine einzige Spur und 150 Sektoren Pregap
//  [B 2026-11-08: letzter Sektor mit Sync 232 857, erstes Audio ungleich 0 bei 233 010, dazwischen Stille]
constexpr uint32_t kTrack2Lba = 232858 + 150;
constexpr uint32_t kLeadoutLba = 269837;
constexpr uint8_t kFirstTrack = 1, kLastTrack = 2;
constexpr uint32_t kTrackLba[] = {0, 0, kTrack2Lba};  // Index = Spurnummer

constexpr uint16_t kStatusDone = 0x0100, kStatusBusy = 0x0200, kStatusError = 0x8000;
constexpr uint16_t kErrUnknownCommand = 0x03;

// Rotbuch-Adresse (Frame, Sekunde, Minute, 0) als Dword wie in MSCDEX.
uint32_t pack_msf(uint32_t f) { return (f % 75) | ((f / 75 % 60) << 8) | ((f / 75 / 60) << 16); }
uint32_t msf(uint32_t lba) { return pack_msf(lba + 150); }
uint32_t msf_to_lba(uint32_t m) {
    return ((m >> 16) & 0xFF) * 60 * 75 + ((m >> 8) & 0xFF) * 75 + (m & 0xFF) - 150;
}
uint8_t track_of(uint32_t lba) { return lba >= kTrack2Lba ? 2 : 1; }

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
        case 0x0C: {  // Q-Kanal: Steuerbits, Spur, Index, Zeit in der Spur, Zeit auf der CD (binär
                      // wie DOSBox [V])
            const auto st = player::state();
            const uint32_t lba = st.lba, t = track_of(lba);
            const uint32_t rel = pack_msf(lba > kTrackLba[t] ? lba - kTrackLba[t] : 0);
            const uint32_t abs = msf(lba);
            cb[1] = t == 1 ? 0x41 : 0x01;
            cb[2] = uint8_t(t);
            cb[3] = 1;
            cb[4] = uint8_t(rel >> 16), cb[5] = uint8_t(rel >> 8), cb[6] = uint8_t(rel);
            cb[7] = 0;
            cb[8] = uint8_t(abs >> 16), cb[9] = uint8_t(abs >> 8), cb[10] = uint8_t(abs);
            return kStatusDone;
        }
        case 0x0F: {  // Audio-Status: Bit 0 pausiert; Start und Ende für „Fortsetzen“ (MSF)
            const auto st = player::state();
            wr<uint16_t>(cb + 1, st.paused ? 1 : 0);
            wr<uint32_t>(cb + 3, msf(st.lba));
            wr<uint32_t>(cb + 7, msf(st.end));
            return kStatusDone;
        }
        default:
            log::warn("MSCDEX: IOCTL-Eingabe %02Xh nicht umgesetzt", cb[0]);
            return kStatusDone | kStatusError | kErrUnknownCommand;
    }
}

}  // namespace

void init(const std::filesystem::path &source) { player::init(source, kTrackLba, kLastTrack); }
void shutdown() { player::shutdown(); }

void device_request(uint8_t *h) {
    const uint8_t cmd = h[2];
    uint16_t status = kStatusDone;
    switch (cmd) {
        case 0x03: status = ioctl_input(far_ptr(h + 0x0E)); break;
        case 0x0C: {  // IOCTL-Ausgabe: nur Lautstärke (03h) zählt, Auswerfen/Sperren ignorieren
            const uint8_t *cb = far_ptr(h + 0x0E);
            if (cb[0] == 0x03) player::set_volume(cb[2], cb[4]);  // Kanal 0 und 1 [B] 0x10F00
            break;
        }
        case 0x0D: break;          // Gerät öffnen
        case 0x0E: break;          // Gerät schließen
        case 0x84: {               // Audio abspielen: +0Dh Adressmodus, +0Eh Start, +12h Anzahl
            const uint32_t raw = rd<uint32_t>(h + 0x0E), count = rd<uint32_t>(h + 0x12);
            const uint32_t start = h[0x0D] ? msf_to_lba(raw) : raw;
            log::info("MSCDEX: Audio ab LBA %u, %u Sektoren (%.1f s)", start, count, count / 75.0);
            if (count) player::play(start, count);
            break;
        }
        case 0x85:  // Audio anhalten: erst Pause, im Pausezustand ganz beenden
            if (player::state().paused) player::stop();
            else player::pause();
            break;
        case 0x88:  // Audio fortsetzen
            if (!player::resume()) status |= kStatusError | 0x0C;  // allgemeiner Fehler
            break;
        default:
            log::warn("MSCDEX: Befehl %02Xh nicht umgesetzt", cmd);
            status = kStatusDone | kStatusError | kErrUnknownCommand;
    }
    // „Beschäftigt“ zeigt laufende Wiedergabe an (auch im Status der IOCTL-Antworten) [B] MSCDEX-Spez.
    if (const auto st = player::state(); st.playing && !st.paused) status |= kStatusBusy;
    wr<uint16_t>(h + 3, status);
    log::trace(log::Channel::Int, "MSCDEX: Befehl %02Xh%s -> Status %04X", cmd,
               cmd == 0x03 ? " (IOCTL-Eingabe)" : "", status);
}

}  // namespace bs::cdaudio
