#include <algorithm>
#include "gfx/vesa.h"

#include <cstring>

#include "platform/log.h"
#include "platform/vmem.h"
#include "runtime/memory.h"

namespace bs::gfx::vesa {
namespace {

using log::Channel;

constexpr uint32_t kVramSize = 4u << 20;
constexpr uint32_t kWindowLin = 0xA0000;
constexpr uint32_t kWindowSize = 0x10000;  // = Granularität
constexpr uint16_t kOk = 0x004F, kFail = 0x014F;
constexpr uint32_t kMaxPitch = 0x2000;  // größte Zeilenlänge in Byte [V] frei gewählt

struct Mode {
    uint16_t number;
    uint16_t width, height;
};
// Angebotene Modi, alle 8 Bit/Pixel, gepackt. Welche die Engine wählt: docs/gfx.md.
constexpr Mode kModes[] = {
    {0x100, 640, 400}, {0x101, 640, 480}, {0x103, 800, 600}, {0x105, 1024, 768},
};

vmem::Shared g_shared;
uint8_t *g_vram = nullptr;      // Host-Abbildung des ganzen Bildspeichers
uint16_t g_info_seg = 0;        // DOS-Block für OEM-Text und Modusliste

uint16_t g_mode = 0x03;         // aktueller Modus (VGA-Nummer oder VESA)
int g_width = 0, g_height = 0;
uint32_t g_pitch = 0;
uint32_t g_start = 0;
uint32_t g_bank = 0;

void map_window(uint32_t bank) {
    if (!g_shared.map_at(kWindowLin, size_t(bank) * kWindowSize, kWindowSize, true))
        log::fatal("VESA-Fenster: Bank %u lässt sich nicht einblenden", bank);
    g_bank = bank;
}

const Mode *find_mode(uint16_t n) {
    for (const Mode &m : kModes)
        if (m.number == (n & 0x1FF)) return &m;
    return nullptr;
}

void set_ax(RealModeRegs &r, uint16_t v) { r.eax = (r.eax & 0xFFFF0000) | v; }
void set_bx(RealModeRegs &r, uint16_t v) { r.ebx = (r.ebx & 0xFFFF0000) | v; }
void set_cx(RealModeRegs &r, uint16_t v) { r.ecx = (r.ecx & 0xFFFF0000) | v; }
void set_dx(RealModeRegs &r, uint16_t v) { r.edx = (r.edx & 0xFFFF0000) | v; }
uint8_t *rm_ptr(uint16_t seg, uint16_t off) {
    return static_cast<uint8_t *>(mem::ptr((uint32_t(seg) << 4) + off));
}
template <class T>
void put(uint8_t *p, uint32_t off, T v) {
    std::memcpy(p + off, &v, sizeof v);
}

void set_mode(uint16_t number, int w, int h, uint32_t pitch, bool clear) {
    g_mode = number;
    g_width = w;
    g_height = h;
    g_pitch = pitch;
    g_start = 0;
    if (clear) {
        std::memset(g_vram, 0, kVramSize);
        std::memset(mem::ptr(kWindowLin), 0, kWindowSize);  // kopiertes Fenster (Windows) ebenso
    }
    map_window(0);
    log::info("Grafikmodus %03Xh: %d×%d, %u Byte/Zeile", number, w, h, pitch);
}

// 4F00h: VBE-Info (VBE 2.0) nach ES:DI.
void vbe_info(RealModeRegs &r) {
    uint8_t *b = rm_ptr(r.es, uint16_t(r.edi));
    std::memset(b, 0, 256);
    std::memcpy(b, "VESA", 4);
    put<uint16_t>(b, 0x04, 0x0200);
    // OEM-Text und Modusliste im eigenen DOS-Block (Offset 0 bzw. 0x20)
    uint8_t *info = rm_ptr(g_info_seg, 0);
    std::strcpy(reinterpret_cast<char *>(info), "Bazooka Sue Remastered");
    put<uint16_t>(b, 0x06, 0x0000);
    put<uint16_t>(b, 0x08, g_info_seg);
    put<uint32_t>(b, 0x0A, 0);  // Fähigkeiten: DAC fest 6 Bit
    uint16_t off = 0x20;
    for (const Mode &m : kModes) put<uint16_t>(info, off, m.number), off += 2;
    put<uint16_t>(info, off, 0xFFFF);
    put<uint16_t>(b, 0x0E, 0x20);
    put<uint16_t>(b, 0x10, g_info_seg);
    put<uint16_t>(b, 0x12, uint16_t(kVramSize >> 16));
    set_ax(r, kOk);
}

// 4F01h: Modusinfo für CX nach ES:DI.
void mode_info(RealModeRegs &r) {
    const Mode *m = find_mode(uint16_t(r.ecx));
    if (!m) return set_ax(r, kFail);
    uint8_t *b = rm_ptr(r.es, uint16_t(r.edi));
    std::memset(b, 0, 256);
    put<uint16_t>(b, 0x00, 0x001F);  // unterstützt, Zusatzinfo, BIOS-Ausgabe, Farbe, Grafik
    b[0x02] = 0x07;                  // Fenster A: vorhanden, lesbar, beschreibbar
    b[0x03] = 0x00;                  // Fenster B: nicht vorhanden
    put<uint16_t>(b, 0x04, 64);      // Granularität in KiB
    put<uint16_t>(b, 0x06, 64);      // Fenstergröße in KiB
    put<uint16_t>(b, 0x08, 0xA000);  // Segment Fenster A
    put<uint32_t>(b, 0x0C, 0);       // Fensterfunktion: keine (Engine nutzt 4F05h über int 10h)
    put<uint16_t>(b, 0x10, m->width);
    put<uint16_t>(b, 0x12, m->width);
    put<uint16_t>(b, 0x14, m->height);
    b[0x16] = 8;
    b[0x17] = 16;
    b[0x18] = 1;  // Ebenen
    b[0x19] = 8;  // Bit/Pixel
    b[0x1A] = 1;  // Bänke
    b[0x1B] = 4;  // Speichermodell: gepackt
    b[0x1C] = 0;
    b[0x1D] = uint8_t(kVramSize / (uint32_t(m->width) * m->height) - 1);  // weitere Bildseiten
    b[0x1E] = 1;
    set_ax(r, kOk);
}

void vbe(RealModeRegs &r) {
    const uint8_t fn = uint8_t(r.eax);
    log::trace(Channel::Int, "VESA %02Xh BX=%04X CX=%04X DX=%04X", fn, uint16_t(r.ebx),
               uint16_t(r.ecx), uint16_t(r.edx));
    switch (fn) {
        case 0x00: return vbe_info(r);
        case 0x01: return mode_info(r);
        case 0x02: {
            const uint16_t n = uint16_t(r.ebx);
            const Mode *m = find_mode(n);
            if (!m) return set_ax(r, kFail);
            set_mode(m->number, m->width, m->height, m->width, (n & 0x8000) == 0);
            return set_ax(r, kOk);
        }
        case 0x03:
            set_bx(r, g_mode);
            return set_ax(r, kOk);
        case 0x05: {  // Fenster: BH 0 = setzen, 1 = lesen; BL Fenster; DX Bank
            if (uint8_t(r.ebx) != 0) return set_ax(r, kFail);
            if (uint8_t(r.ebx >> 8) == 1) {
                set_dx(r, uint16_t(g_bank));
                return set_ax(r, kOk);
            }
            const uint32_t bank = uint16_t(r.edx);
            if (bank >= kVramSize / kWindowSize) return set_ax(r, kFail);
            if (bank != g_bank) map_window(bank);
            return set_ax(r, kOk);
        }
        case 0x06: {  // logische Zeilenlänge: BL 0 setzen (CX Pixel), 1 lesen, 2 setzen (CX Byte),
                      // 3 Höchstwert lesen. Bei 8 Bit/Pixel sind Pixel = Byte.
            const uint8_t sub = uint8_t(r.ebx);
            uint32_t pitch = g_pitch;
            if (sub == 0 || sub == 2) pitch = g_pitch = uint16_t(r.ecx);
            else if (sub == 3) pitch = kMaxPitch;
            else if (sub != 1) return set_ax(r, kFail);
            set_bx(r, uint16_t(pitch));
            set_cx(r, uint16_t(pitch));
            set_dx(r, uint16_t(kVramSize / pitch));
            log::trace(Channel::Int, "VESA Zeilenlänge (BL=%u): %u", sub, pitch);
            return set_ax(r, kOk);
        }
        case 0x07: {  // Anzeigestart: BL 00h/80h setzen (CX Pixel, DX Zeile), 01h lesen
            const uint8_t sub = uint8_t(r.ebx);
            if (sub == 0x01) {
                set_bx(r, 0);
                set_cx(r, uint16_t(g_start % g_pitch));
                set_dx(r, uint16_t(g_start / g_pitch));
                return set_ax(r, kOk);
            }
            g_start = uint32_t(uint16_t(r.edx)) * g_pitch + uint16_t(r.ecx);
            return set_ax(r, kOk);
        }
        default:
            log::fatal("VESA-Funktion 4F%02Xh nicht umgesetzt (BX=%04X)", fn, uint16_t(r.ebx));
    }
}

}  // namespace

void init() {
    if (!g_shared.create(kVramSize)) log::fatal("Bildspeicher lässt sich nicht anlegen");
    g_vram = g_shared.host();
    if (!g_shared.map_at(kWindowLin, 0, kWindowSize, false))
        log::fatal("VESA-Fenster bei 0x%X lässt sich nicht einblenden", kWindowLin);
    g_info_seg = mem::dos_alloc(8, nullptr);
    if (g_info_seg == 0) log::fatal("Kein DOS-Speicher für die VBE-Info");
}

void int10(RealModeRegs &r) {
    const uint8_t ah = uint8_t(r.eax >> 8);
    if (ah == 0x4F) return vbe(r);
    if (ah == 0x00) {  // VGA-Modus setzen: AL
        const uint8_t m = uint8_t(r.eax) & 0x7F;
        if (m == 0x13) return set_mode(0x13, 320, 200, 320, (r.eax & 0x80) == 0);
        if (m == 0x03 || m == 0x02) {
            g_mode = m;
            g_width = g_height = 0;
            log::info("Textmodus %02Xh", m);
            return;
        }
    }
    log::fatal("int 10h AX=%04X nicht umgesetzt", uint16_t(r.eax));
}

static_assert(kVramBytes == kVramSize && kBankSize == kWindowSize);

uint8_t *vram_at(uint32_t bank, uint32_t offset) {
    const uint64_t a = uint64_t(bank) * kWindowSize + offset;
    return g_vram && a < kVramSize ? g_vram + a : nullptr;
}

void vram_write(uint32_t bank, uint32_t offset, const uint8_t *src, uint32_t n) {
    const uint64_t a = uint64_t(bank) * kWindowSize + offset;
    if (!g_vram || a >= kVramSize) return;
    g_shared.write(size_t(a), src, size_t(std::min<uint64_t>(n, kVramSize - a)));
}
void vram_flush() { g_shared.sync(); }
void vram_reload() { g_shared.reload(); }

View view() {
    g_shared.sync();
    View v;
    v.mem = g_vram;
    v.mem_size = kVramSize;
    v.start = g_start;
    v.pitch = g_pitch;
    v.width = g_width;
    v.height = g_height;
    return v;
}

}  // namespace bs::gfx::vesa
