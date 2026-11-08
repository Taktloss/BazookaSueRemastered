#include "audio/music.h"

#include "dos/vfs.h"
#include "platform/log.h"

namespace bs::audio::music {

// Vorläufig: Songs werden nur gesucht, gespielt wird noch nichts.

void init() {}
void shutdown() {}

bool load(const std::string &midi, const std::string &txt) {
    if (!vfs::find(midi.c_str())) return false;
    log::info("Musik: %s (Patches %s) – noch stumm", midi.c_str(), txt.c_str());
    return true;
}

void unload() {}
void start() {}
void stop() {}
bool ended() { return false; }
void set_volume(uint8_t) {}

}  // namespace bs::audio::music
