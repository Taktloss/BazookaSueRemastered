#include "game/start_room.h"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "dos/vfs.h"
#include "platform/log.h"
#include "runtime/memory.h"

namespace bs::start_room {
namespace {

constexpr uint32_t kFirstRoom = 0x9A;  // CHEAT: LOAD_SCRIPT 0x9A (TOWN1), docs/formats/code.md §2

// Record-Offset des Skripts mit diesem Namen (Kopf: u32 Länge, Typ bei +9, Name char[8] bei +0x0A
// mit Leerzeichen aufgefüllt; code.md §1.1), 0 wenn es fehlt.
uint32_t find_script(const std::string &want) {
    const auto path = vfs::find("C:\\CODE");
    if (!path) return 0;
    std::ifstream f(*path, std::ios::binary);
    const std::vector<uint8_t> blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (size_t off = 0; off + 0x20 <= blob.size();) {
        uint32_t size;
        std::memcpy(&size, blob.data() + off, 4);
        if (std::memcmp(blob.data() + off, "Compiled", 8) == 0 || off + 0x20 + size > blob.size()) break;
        std::string name(reinterpret_cast<const char *>(blob.data() + off + 0x0A), 8);
        while (!name.empty() && name.back() == ' ') name.pop_back();
        bool same = name.size() == want.size();
        for (size_t i = 0; same && i < name.size(); ++i)
            same = std::toupper(static_cast<unsigned char>(name[i])) == std::toupper(static_cast<unsigned char>(want[i]));
        if (same && blob[off + 9] == 'S') return uint32_t(off);
        off += 0x20 + size;
    }
    return 0;
}

}  // namespace

void before_load_script(uint32_t operand_lin) {
    static bool done = false;
    if (done) return;
    const char *want = std::getenv("BS_RAUM");
    if (!want || !*want) return void(done = true);
    uint32_t target;
    std::memcpy(&target, mem::ptr(operand_lin), 4);
    if (target != kFirstRoom) return;
    done = true;
    const uint32_t off = find_script(want);
    if (!off) return log::warn("BS_RAUM: Skript %s nicht gefunden, Start wie gewohnt", want);
    std::memcpy(mem::ptr(operand_lin), &off, 4);
    log::info("BS_RAUM: Start in %s (Offset 0x%X) statt im ersten Raum", want, off);
}

}  // namespace bs::start_room
