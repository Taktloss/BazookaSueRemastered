#include "input/keyboard.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <deque>

#include "gfx/display.h"
#include "platform/log.h"

namespace bs::input {
namespace {

using log::Channel;

// Der BIOS-Puffer fasst 15 Tasten; weitere werden verworfen (dort mit Piepton).
constexpr size_t kBufferSize = 15;
std::deque<uint16_t> g_queue;

void push(uint16_t key) {
    if (g_queue.size() < kBufferSize) g_queue.push_back(key);
    log::trace(Channel::Int, "Taste %04X", key);
}

// Tasten ohne Zeichen bzw. mit festem Zeichen: BIOS-Codes für normal, Shift, Strg, Alt
// [B] IBM PC/AT BIOS, int 16h AH=00h (erweiterte Codes von AH=10h ausgelassen; F11/F12 nur 10h).
struct Special {
    SDL_Scancode sc;
    uint16_t normal, shift, ctrl, alt;
};
constexpr Special kSpecial[] = {
    {SDL_SCANCODE_ESCAPE, 0x011B, 0x011B, 0x011B, 0x0100},
    {SDL_SCANCODE_BACKSPACE, 0x0E08, 0x0E08, 0x0E7F, 0x0E00},
    {SDL_SCANCODE_TAB, 0x0F09, 0x0F00, 0x9400, 0xA500},
    {SDL_SCANCODE_RETURN, 0x1C0D, 0x1C0D, 0x1C0A, 0x1C00},
    {SDL_SCANCODE_KP_ENTER, 0x1C0D, 0x1C0D, 0x1C0A, 0xA600},
    {SDL_SCANCODE_SPACE, 0x3920, 0x3920, 0x3920, 0x3920},
    {SDL_SCANCODE_F11, 0x8500, 0x8700, 0x8900, 0x8B00},
    {SDL_SCANCODE_F12, 0x8600, 0x8800, 0x8A00, 0x8C00},
    {SDL_SCANCODE_HOME, 0x4700, 0x4700, 0x7700, 0x9700},
    {SDL_SCANCODE_UP, 0x4800, 0x4800, 0x8D00, 0x9800},
    {SDL_SCANCODE_PAGEUP, 0x4900, 0x4900, 0x8400, 0x9900},
    {SDL_SCANCODE_LEFT, 0x4B00, 0x4B00, 0x7300, 0x9B00},
    {SDL_SCANCODE_RIGHT, 0x4D00, 0x4D00, 0x7400, 0x9D00},
    {SDL_SCANCODE_END, 0x4F00, 0x4F00, 0x7500, 0x9F00},
    {SDL_SCANCODE_DOWN, 0x5000, 0x5000, 0x9100, 0xA000},
    {SDL_SCANCODE_PAGEDOWN, 0x5100, 0x5100, 0x7600, 0xA100},
    {SDL_SCANCODE_INSERT, 0x5200, 0x5200, 0x9200, 0xA200},
    {SDL_SCANCODE_DELETE, 0x5300, 0x5300, 0x9300, 0xA300},
};

// Scancode Satz 1 der Taste an dieser Stelle (SDL-Scancodes benennen die US-Belegung).
uint8_t set1(SDL_Scancode sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
        static const uint8_t letters[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17,
                                            0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13,
                                            0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
        return letters[sc - SDL_SCANCODE_A];
    }
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0) return uint8_t(0x02 + (sc - SDL_SCANCODE_1));
    switch (sc) {
        case SDL_SCANCODE_MINUS: return 0x0C;
        case SDL_SCANCODE_EQUALS: return 0x0D;
        case SDL_SCANCODE_LEFTBRACKET: return 0x1A;
        case SDL_SCANCODE_RIGHTBRACKET: return 0x1B;
        case SDL_SCANCODE_BACKSLASH:
        case SDL_SCANCODE_NONUSHASH: return 0x2B;
        case SDL_SCANCODE_SEMICOLON: return 0x27;
        case SDL_SCANCODE_APOSTROPHE: return 0x28;
        case SDL_SCANCODE_GRAVE: return 0x29;
        case SDL_SCANCODE_COMMA: return 0x33;
        case SDL_SCANCODE_PERIOD: return 0x34;
        case SDL_SCANCODE_SLASH: return 0x35;
        case SDL_SCANCODE_NONUSBACKSLASH: return 0x56;
        case SDL_SCANCODE_KP_DIVIDE: return 0x35;
        case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
        case SDL_SCANCODE_KP_MINUS: return 0x4A;
        case SDL_SCANCODE_KP_PLUS: return 0x4E;
        default: return 0;
    }
}

// Unicode -> CP437 für Zeichen, die eine Tastatur liefern kann; 0 = nicht darstellbar.
uint8_t to_cp437(SDL_Keycode cp) {
    if (cp >= 0x20 && cp < 0x7F) return uint8_t(cp);
    switch (cp) {
        case 0xE4: return 0x84;  // ä
        case 0xF6: return 0x94;  // ö
        case 0xFC: return 0x81;  // ü
        case 0xC4: return 0x8E;  // Ä
        case 0xD6: return 0x99;  // Ö
        case 0xDC: return 0x9A;  // Ü
        case 0xDF: return 0xE1;  // ß
        case 0xA7: return 0x15;  // §
        case 0xB0: return 0xF8;  // °
        case 0xB5: return 0xE6;  // µ
        case 0xB2: return 0xFD;  // ²
        case 0xE9: return 0x82;  // é
        default: return 0;
    }
}

// Ziffernblock: mit NumLock Ziffern, sonst wie die Navigationstasten.
bool keypad(SDL_Scancode sc, SDL_Keymod mod, uint16_t *key) {
    static const struct {
        SDL_Scancode sc;
        uint8_t code;
        char digit;
        SDL_Scancode nav;
    } kp[] = {
        {SDL_SCANCODE_KP_7, 0x47, '7', SDL_SCANCODE_HOME},  {SDL_SCANCODE_KP_8, 0x48, '8', SDL_SCANCODE_UP},
        {SDL_SCANCODE_KP_9, 0x49, '9', SDL_SCANCODE_PAGEUP}, {SDL_SCANCODE_KP_4, 0x4B, '4', SDL_SCANCODE_LEFT},
        {SDL_SCANCODE_KP_5, 0x4C, '5', SDL_SCANCODE_UNKNOWN}, {SDL_SCANCODE_KP_6, 0x4D, '6', SDL_SCANCODE_RIGHT},
        {SDL_SCANCODE_KP_1, 0x4F, '1', SDL_SCANCODE_END},   {SDL_SCANCODE_KP_2, 0x50, '2', SDL_SCANCODE_DOWN},
        {SDL_SCANCODE_KP_3, 0x51, '3', SDL_SCANCODE_PAGEDOWN}, {SDL_SCANCODE_KP_0, 0x52, '0', SDL_SCANCODE_INSERT},
        {SDL_SCANCODE_KP_PERIOD, 0x53, ',', SDL_SCANCODE_DELETE},
    };
    for (const auto &k : kp) {
        if (k.sc != sc) continue;
        if (mod & SDL_KMOD_NUM) {
            *key = uint16_t(k.code << 8 | uint8_t(k.digit));
            return true;
        }
        for (const auto &s : kSpecial)
            if (s.sc == k.nav) {
                *key = (mod & SDL_KMOD_CTRL) ? s.ctrl : s.normal;
                return true;
            }
        return false;  // 5 ohne NumLock: kein Code
    }
    return false;
}

uint16_t ascii_key(char c) {
    if (c == '\n') c = '\r';
    if (c == '\r') return 0x1C0D;
    if (c == 27) return 0x011B;
    if (c == ' ') return 0x3920;
    const char l = char(std::tolower(static_cast<unsigned char>(c)));
    uint8_t code = 0;
    if (l >= 'a' && l <= 'z') code = set1(SDL_Scancode(SDL_SCANCODE_A + (l - 'a')));
    else if (l >= '1' && l <= '9') code = uint8_t(0x02 + (l - '1'));
    else if (l == '0') code = 0x0B;
    return uint16_t(code << 8 | static_cast<unsigned char>(c));
}

}  // namespace

void queue_keys(const std::string &keys) {
    for (char c : keys) push(ascii_key(c));
}

void key_down(SDL_Scancode sc, SDL_Keymod mod) {
    const bool shift = mod & SDL_KMOD_SHIFT, ctrl = mod & SDL_KMOD_CTRL, alt = mod & SDL_KMOD_ALT;
    auto pick = [&](uint16_t n, uint16_t s, uint16_t c, uint16_t a) {
        return alt ? a : ctrl ? c : shift ? s : n;
    };
    for (const auto &s : kSpecial)
        if (s.sc == sc) return push(pick(s.normal, s.shift, s.ctrl, s.alt));
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F10) {
        const int i = sc - SDL_SCANCODE_F1;
        return push(uint16_t(pick(0x3B + i, 0x54 + i, 0x5E + i, 0x68 + i) << 8));
    }
    if (uint16_t k; keypad(sc, mod, &k)) return push(k);

    const uint8_t code = set1(sc);
    if (code == 0) return;  // Modifikatoren, unbekannte Tasten
    if (alt) return push(uint16_t(code << 8));
    if (ctrl) {
        if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
            // Zeichen nach Belegung (deutsch: Y/Z vertauscht), Strg+Buchstabe = 01h–1Ah
            const SDL_Keycode k = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
            if (k >= 'a' && k <= 'z') return push(uint16_t(code << 8 | (k - 'a' + 1)));
        }
        return;
    }
    // Zeichen nach Tastaturbelegung des Systems (Shift, AltGr, CapsLock berücksichtigt)
    const SDL_Keymod layout_mod = mod & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS | SDL_KMOD_MODE);
    const uint8_t ch = to_cp437(SDL_GetKeyFromScancode(sc, layout_mod, false));
    if (ch) push(uint16_t(code << 8 | ch));
}

void clear_keys() { g_queue.clear(); }

bool peek_key(uint16_t *key) {
    if (g_queue.empty()) return false;
    *key = g_queue.front();
    return true;
}

uint16_t read_key() {
    while (g_queue.empty()) {
        // Wie das BIOS warten; Fenster bleibt bedienbar. Schließen beendet das Spiel.
        gfx::display::present_if_due();
        gfx::display::pump();
        SDL_Delay(5);
    }
    const uint16_t k = g_queue.front();
    g_queue.pop_front();
    return k;
}

}  // namespace bs::input
