#include "runtime/memory.h"

#include <cstring>
#include <iterator>
#include <map>

#include "platform/log.h"
#include "platform/vmem.h"

namespace bs::mem {
namespace {

using log::Channel;

uint32_t round_page(uint32_t n) {
    const uint32_t g = uint32_t(vmem::granularity());
    return (n + g - 1) & ~(g - 1);
}

// Heap-Blöcke: lineare Adresse -> Größe (vom Spiel angefordert) und gemappte Größe.
struct Block {
    uint32_t size;
    uint32_t mapped;
};
std::map<uint32_t, Block> g_blocks;

// DOS-Speicher: Segment -> Größe in Paragraphen (nur belegte Blöcke).
std::map<uint16_t, uint16_t> g_dos_used;
std::map<uint32_t, Block> g_blocks_saved;
std::map<uint16_t, uint16_t> g_dos_saved;

uint32_t map_low(uint32_t bytes) { return uint32_t(uintptr_t(vmem::alloc_low(bytes))); }

// Größter freier DOS-Block (Paragraphen) und dessen Anfang.
uint16_t dos_largest_free(uint16_t *start_out) {
    const uint32_t first = kDosLow >> 4, last = kDosHigh >> 4;
    uint32_t cur = first, best = 0, best_start = 0;
    for (auto [seg, paras] : g_dos_used) {
        if (seg > cur && seg - cur > best) best = seg - cur, best_start = cur;
        cur = uint32_t(seg) + paras;
    }
    if (last > cur && last - cur > best) best = last - cur, best_start = cur;
    if (start_out) *start_out = uint16_t(best_start);
    return uint16_t(best > 0xFFFF ? 0xFFFF : best);
}

// Erster freier Block mit mindestens n Paragraphen (first fit) oder 0.
uint16_t dos_find(uint16_t n) {
    const uint32_t first = kDosLow >> 4, last = kDosHigh >> 4;
    uint32_t cur = first;
    for (auto [seg, paras] : g_dos_used) {
        if (seg >= cur + n) return uint16_t(cur);
        cur = uint32_t(seg) + paras;
    }
    return (last >= cur + n) ? uint16_t(cur) : 0;
}

}  // namespace

void init() {
    if (!vmem::make_code_writable(bs_code_begin, bs_code_end))
        log::fatal("Codeabschnitt lässt sich nicht beschreibbar machen");
    // DOS-Speicher am Stück, sonst stückweise: Unter Windows kann der Lader dort schon etwas
    // abgelegt haben. Belegte Stücke gelten für die DOS-Verwaltung als vergeben.
    if (!vmem::alloc_at(kDosLow, kDosHigh - kDosLow)) {
        const uint32_t g = uint32_t(vmem::granularity());
        uint32_t usable = 0;
        for (uint32_t a = kDosLow; a < kDosHigh; a += g) {
            if (vmem::alloc_at(a, g)) usable += g;
            else g_dos_used[uint16_t(a >> 4)] = uint16_t(g >> 4);
        }
        if (usable < 0x40000) log::fatal("Zu wenig DOS-Speicher frei (%u KiB)", usable >> 10);
        log::info("DOS-Speicher: %u KiB frei, Rest vom System belegt", usable >> 10);
    }
    log::trace(Channel::Mem, "obj3 bei 0x%08X, DOS-Speicher 0x%X–0x%X", lin(bs_obj3_base), kDosLow,
               kDosHigh);
}

void checkpoint() {
    g_blocks_saved = g_blocks;
    g_dos_saved = g_dos_used;
}

void restore() {
    for (auto it = g_blocks.begin(); it != g_blocks.end();) {
        if (g_blocks_saved.contains(it->first)) {
            ++it;
            continue;
        }
        vmem::free(ptr(it->first), it->second.mapped);
        it = g_blocks.erase(it);
    }
    g_dos_used = g_dos_saved;
}

uint8_t *obj3_ptr(uint32_t orig_addr) {
    if (orig_addr < kObj3Orig || orig_addr >= kObj3End)
        log::fatal("Adresse 0x%X liegt nicht in obj3", orig_addr);
    return bs_obj3_base + (orig_addr - kObj3Orig);
}

uint32_t obj3_lin(uint32_t orig_addr) { return lin(obj3_ptr(orig_addr)); }

uint32_t lin(const void *p) {
    const uintptr_t v = uintptr_t(p);
    if (v >= 0x100000000ull) log::fatal("Zeiger %p liegt nicht unter 4 GiB", p);
    return uint32_t(v);
}

uint32_t alloc_block(uint32_t size) {
    const uint32_t mapped = round_page(size ? size : 1);
    const uint32_t a = map_low(mapped);
    if (a == 0) {
        log::warn("Heap: %u Byte unter 4 GiB nicht verfügbar", size);
        return 0;
    }
    g_blocks[a] = {size, mapped};
    log::trace(Channel::Mem, "alloc_block(%u) = 0x%08X", size, a);
    return a;
}

bool free_block(uint32_t linear) {
    auto it = g_blocks.find(linear);
    if (it == g_blocks.end()) return false;
    vmem::free(ptr(linear), it->second.mapped);
    g_blocks.erase(it);
    log::trace(Channel::Mem, "free_block(0x%08X)", linear);
    return true;
}

uint32_t resize_block(uint32_t linear, uint32_t new_size) {
    auto it = g_blocks.find(linear);
    if (it == g_blocks.end()) return 0;
    if (round_page(new_size ? new_size : 1) <= it->second.mapped) {
        it->second.size = new_size;
        return linear;
    }
    const uint32_t n = alloc_block(new_size);
    if (n == 0) return 0;
    std::memcpy(ptr(n), ptr(linear), it->second.size < new_size ? it->second.size : new_size);
    free_block(linear);
    return n;
}

bool containing_block(uint32_t linear, uint32_t *start, uint32_t *size) {
    auto it = g_blocks.upper_bound(linear);
    if (it == g_blocks.begin()) return false;
    --it;
    if (linear - it->first >= it->second.size) return false;
    *start = it->first, *size = it->second.size;
    return true;
}

uint32_t block_size(uint32_t linear) {
    auto it = g_blocks.find(linear);
    return it == g_blocks.end() ? 0 : it->second.size;
}

uint16_t dos_alloc(uint16_t paragraphs, uint16_t *largest) {
    const uint16_t seg = paragraphs ? dos_find(paragraphs) : 0;
    if (seg == 0) {
        if (largest) *largest = dos_largest_free(nullptr);
        return 0;
    }
    g_dos_used[seg] = paragraphs;
    std::memset(ptr(uint32_t(seg) << 4), 0, uint32_t(paragraphs) << 4);
    log::trace(Channel::Mem, "dos_alloc(%u Par.) = %04X", paragraphs, seg);
    return seg;
}

bool dos_free(uint16_t segment) { return g_dos_used.erase(segment) == 1; }

bool dos_resize(uint16_t segment, uint16_t paragraphs, uint16_t *largest) {
    auto it = g_dos_used.find(segment);
    if (it == g_dos_used.end()) return false;
    const auto next = std::next(it);
    const uint32_t limit = next == g_dos_used.end() ? (kDosHigh >> 4) : next->first;
    if (uint32_t(segment) + paragraphs > limit) {
        if (largest) *largest = uint16_t(limit - segment);
        return false;
    }
    it->second = paragraphs;
    return true;
}

uint32_t alloc_string(const char *s) {
    const uint32_t n = uint32_t(std::strlen(s)) + 1;
    const uint32_t a = alloc_block(n);
    if (a) std::memcpy(ptr(a), s, n);
    return a;
}

}  // namespace bs::mem
