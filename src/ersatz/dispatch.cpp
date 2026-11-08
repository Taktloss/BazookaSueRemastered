// Verteiler für die Haken aus bridge.asm, Betriebsarten an/aus/pruefen (docs/ersatz.md).
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ersatz/ersatz.h"
#include "platform/log.h"
#include "runtime/game_state.h"
#include "runtime/memory.h"

extern "C" {
void bs_call_guest_regs(uint32_t *esp_slot, uint32_t address, bs::ersatz::Regs *r);
extern uint8_t bs_orig_13170[], bs_orig_1DF30[], bs_orig_28EE0[];
}

namespace bs::ersatz {
namespace {

enum class Mode { On, Off, Check };

struct Var {
    uint32_t orig, size;  // Original-Adresse in obj3, Größe in Byte
};

struct Entry {
    uint32_t id;
    const char *name;
    void (*impl)(Regs &);
    uint8_t *orig;
    std::vector<Var> outputs;  // Speicherwirkung, die verglichen wird
    bool compare_regs;         // false: Aufrufer lesen die Register nicht [B]
    uint64_t calls = 0, diffs = 0;
};

std::vector<Entry> &table() {
    static std::vector<Entry> t = {
        // 0x13170: Aufrufer (0x13760, 0x137D0, 0x17240) lesen nur kHitKind/kHitId, nicht EAX/EDX [B]
        {0x13170, "Treffertest", hit_test, bs_orig_13170, {{0xA6F64, 4}, {0xA6F68, 4}, {0xA6870, 4}, {0xABA2A, 2}, {0xABA2C, 2}}, false},
        {0x1DF30, "Maskenzeile", mask_row_value, bs_orig_1DF30, {}, true},
        {0x28EE0, "CRC-32", crc32, bs_orig_28EE0, {}, true},
    };
    return t;
}

Mode mode() {
    static const Mode m = [] {
        const char *e = std::getenv("BS_ERSATZ");
        const Mode v = !e ? Mode::On : !std::strcmp(e, "aus") ? Mode::Off : !std::strcmp(e, "pruefen") ? Mode::Check : Mode::On;
        log::info("Ersatzfunktionen: %s", v == Mode::On ? "an" : v == Mode::Off ? "aus" : "pruefen");
        if (v == Mode::Check) {
            table();  // vor atexit anlegen, sonst ist sie beim Bericht schon abgebaut
            std::atexit([] {
                for (const Entry &e : table())
                    log::info("Ersatz %s (0x%X): %llu Aufrufe, %llu Abweichungen", e.name, e.id,
                              (unsigned long long)e.calls, (unsigned long long)e.diffs);
            });
        }
        return v;
    }();
    return m;
}

bool g_in_original = false;  // Original läuft gerade zum Vergleich: innere Haken nicht ersetzen

std::vector<uint8_t> snapshot(const Entry &e) {
    std::vector<uint8_t> s;
    for (const Var &v : e.outputs) {
        const uint8_t *p = mem::obj3_ptr(v.orig);
        s.insert(s.end(), p, p + v.size);
    }
    return s;
}
void restore(const Entry &e, const std::vector<uint8_t> &s) {
    size_t i = 0;
    for (const Var &v : e.outputs) std::memcpy(mem::obj3_ptr(v.orig), &s[i], v.size), i += v.size;
}

std::string describe(const Regs &r) {
    char buf[128];
    std::snprintf(buf, sizeof buf, "eax=%08X ebx=%08X ecx=%08X edx=%08X esi=%08X edi=%08X ebp=%08X", r.eax, r.ebx,
                  r.ecx, r.edx, r.esi, r.edi, r.ebp);
    return buf;
}

void check(Entry &e, Regs &r) {
    const auto before = snapshot(e);
    Regs orig = r;
    g_in_original = true;
    bs_call_guest_regs(game::esp_slot(), uint32_t(reinterpret_cast<uintptr_t>(e.orig)), &orig);
    g_in_original = false;
    const auto after_orig = snapshot(e);
    restore(e, before);
    Regs mine = r;
    e.impl(mine);
    const auto after_mine = snapshot(e);
    ++e.calls;
    const bool regs_differ = e.compare_regs && std::memcmp(&orig, &mine, sizeof orig) != 0;
    if (regs_differ || after_orig != after_mine) {
        if (++e.diffs <= 20) {
            log::warn("Ersatz %s weicht ab, Eingabe %s", e.name, describe(r).c_str());
            log::warn("  Original %s", describe(orig).c_str());
            log::warn("  Ersatz   %s", describe(mine).c_str());
            size_t i = 0;
            for (const Var &v : e.outputs) {
                if (std::memcmp(&after_orig[i], &after_mine[i], v.size)) {
                    uint32_t a = 0, m = 0;
                    std::memcpy(&a, &after_orig[i], v.size);
                    std::memcpy(&m, &after_mine[i], v.size);
                    log::warn("  [0x%X] Original %X, Ersatz %X", v.orig, a, m);
                }
                i += v.size;
            }
        }
    }
    restore(e, after_orig);  // weiter mit dem Ergebnis des Originals
    r = orig;
}

}  // namespace
}  // namespace bs::ersatz

// Rückgabe 1: Original überspringen (Register stehen in *r), 0: Original ausführen.
extern "C" uint32_t bs_hook_dispatch(uint32_t id, bs::ersatz::Regs *r) {
    using namespace bs::ersatz;
    const Mode m = mode();
    if (m == Mode::Off || g_in_original) return 0;
    for (Entry &e : table()) {
        if (e.id != id) continue;
        if (m == Mode::Check) check(e, *r);
        else e.impl(*r);
        return 1;
    }
    bs::log::fatal("Ersatz: unbekannter Haken 0x%X", id);
}
