#include <algorithm>
#include "platform/vmem.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <cstring>

namespace bs::vmem {

#ifdef _WIN32

namespace {
// Unterer Adressraum im Programmabbild. Der Link legt .dosmem bei 0x11000 fest (Programmabbild ab
// 0x10000, CMakeLists.txt); kLowEnd = 0x111000 deckt DOS-Speicher und VGA-Fenster 0xA0000 ab.
constexpr uintptr_t kLowBegin = 0x11000, kLowEnd = 0x111000;
__attribute__((section(".dosmem"), used)) alignas(4096) uint8_t g_low[kLowEnd - kLowBegin];

bool in_low(uintptr_t addr, size_t bytes) {
    return uintptr_t(g_low) == kLowBegin && addr >= kLowBegin && addr + bytes <= kLowEnd;
}
}  // namespace

size_t granularity() {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwAllocationGranularity;
}

// Windows kennt kein MAP_32BIT: freien Bereich unter 4 GiB suchen und dort anfordern.
void *alloc_low(size_t bytes) {
    const uintptr_t g = granularity();
    uintptr_t a = 0x10000000;  // oberhalb von DOS-Bereich und Programmabbild
    MEMORY_BASIC_INFORMATION mi;
    while (a + bytes <= 0x100000000ull && VirtualQuery(reinterpret_cast<void *>(a), &mi, sizeof mi)) {
        const uintptr_t base = uintptr_t(mi.BaseAddress), end = base + mi.RegionSize;
        if (mi.State == MEM_FREE) {
            const uintptr_t start = (a + g - 1) & ~(g - 1);
            if (start + bytes <= end && start + bytes <= 0x100000000ull) {
                void *p = VirtualAlloc(reinterpret_cast<void *>(start), bytes, MEM_RESERVE | MEM_COMMIT,
                                       PAGE_READWRITE);
                if (p) return p;
            }
        }
        a = end > a ? end : a + g;
    }
    return nullptr;
}

void free(void *p, size_t) { VirtualFree(p, 0, MEM_RELEASE); }

bool alloc_at(uintptr_t addr, size_t bytes) {
    if (in_low(addr, bytes)) return true;  // gehört zum Programmabbild, mit Nullen gefüllt
    return VirtualAlloc(reinterpret_cast<void *>(addr), bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) ==
           reinterpret_cast<void *>(addr);
}

bool make_code_writable(void *begin, void *end) {
    DWORD old;
    return VirtualProtect(begin, uintptr_t(end) - uintptr_t(begin), PAGE_EXECUTE_READWRITE, &old) != 0;
}

bool Shared::create(size_t bytes) {
    m_handle = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, DWORD(bytes), nullptr);
    if (!m_handle) return false;
    m_host = static_cast<uint8_t *>(MapViewOfFile(m_handle, FILE_MAP_ALL_ACCESS, 0, 0, bytes));
    m_size = bytes;
    return m_host != nullptr;
}

bool Shared::map_at(uintptr_t addr, size_t offset, size_t bytes, bool replace) {
    void *want = reinterpret_cast<void *>(addr);
    if (in_low(addr, bytes)) {
        if (offset + bytes > m_size) return false;
        sync();
        m_copy = static_cast<uint8_t *>(want);
        m_copy_off = offset;
        m_copy_size = bytes;
        std::memcpy(m_copy, m_host + offset, bytes);
        return true;
    }
    if (replace) UnmapViewOfFile(want);
    return MapViewOfFileEx(m_handle, FILE_MAP_ALL_ACCESS, 0, DWORD(offset), bytes, want) == want;
}

void Shared::sync() {
    if (m_copy) std::memcpy(m_host + m_copy_off, m_copy, m_copy_size);
}

void Shared::reload() {
    if (m_copy) std::memcpy(m_copy, m_host + m_copy_off, m_copy_size);
}

void Shared::write(size_t offset, const void *src, size_t bytes) {
    std::memcpy(m_host + offset, src, bytes);
    if (!m_copy) return;
    const size_t lo = std::max(offset, m_copy_off), hi = std::min(offset + bytes, m_copy_off + m_copy_size);
    if (lo < hi) std::memcpy(m_copy + (lo - m_copy_off), static_cast<const uint8_t *>(src) + (lo - offset), hi - lo);
}

#else

size_t granularity() { return size_t(sysconf(_SC_PAGESIZE)); }

void *alloc_low(size_t bytes) {
    void *p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    if (uintptr_t(p) + bytes > 0x100000000ull) {
        munmap(p, bytes);
        return nullptr;
    }
    return p;
}

void free(void *p, size_t bytes) { munmap(p, bytes); }

bool alloc_at(uintptr_t addr, size_t bytes) {
    void *want = reinterpret_cast<void *>(addr);
    return mmap(want, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1,
                0) == want;
}

bool make_code_writable(void *begin, void *end) {
    const uintptr_t page = 4096, a = uintptr_t(begin) & ~(page - 1), e = (uintptr_t(end) + page - 1) & ~(page - 1);
    return mprotect(reinterpret_cast<void *>(a), e - a, PROT_READ | PROT_WRITE | PROT_EXEC) == 0;
}

bool Shared::create(size_t bytes) {
    m_fd = memfd_create("bs-vram", 0);
    if (m_fd < 0 || ftruncate(m_fd, off_t(bytes)) != 0) return false;
    void *p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
    if (p == MAP_FAILED) return false;
    m_host = static_cast<uint8_t *>(p);
    m_size = bytes;
    return true;
}

bool Shared::map_at(uintptr_t addr, size_t offset, size_t bytes, bool replace) {
    void *want = reinterpret_cast<void *>(addr);
    const int flags = MAP_SHARED | (replace ? MAP_FIXED : MAP_FIXED_NOREPLACE);
    return mmap(want, bytes, PROT_READ | PROT_WRITE, flags, m_fd, off_t(offset)) == want;
}

void Shared::sync() {}  // echte Abbildung, nichts zu kopieren
void Shared::reload() {}
void Shared::write(size_t offset, const void *src, size_t bytes) { std::memcpy(m_host + offset, src, bytes); }

#endif

}  // namespace bs::vmem
