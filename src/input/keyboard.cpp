#include "input/keyboard.h"

#include <cctype>
#include <cstdio>
#include <deque>

#include "platform/log.h"

namespace bs::input {
namespace {

std::deque<uint16_t> g_queue;

// Scancodes (Satz 1) für ASCII; nur was die Dialoge brauchen. [B] Standard-PC/AT-Belegung.
uint8_t scancode(char c) {
    static const char *rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const uint8_t first[] = {0x02, 0x10, 0x1E, 0x2C};
    const char l = char(std::tolower(static_cast<unsigned char>(c)));
    for (int r = 0; r < 4; ++r)
        for (int i = 0; rows[r][i]; ++i)
            if (rows[r][i] == l) return uint8_t(first[r] + i);
    if (c == '\r' || c == '\n') return 0x1C;
    if (c == ' ') return 0x39;
    if (c == 27) return 0x01;
    return 0;
}

uint16_t make_key(char c) {
    if (c == '\n') c = '\r';
    return uint16_t((scancode(c) << 8) | static_cast<unsigned char>(c));
}

}  // namespace

void queue_keys(const std::string &keys) {
    for (char c : keys) g_queue.push_back(make_key(c));
}

bool peek_key(uint16_t *key) {
    if (g_queue.empty()) return false;
    *key = g_queue.front();
    return true;
}

uint16_t read_key() {
    if (!g_queue.empty()) {
        const uint16_t k = g_queue.front();
        g_queue.pop_front();
        return k;
    }
    std::fflush(stdout);
    const int c = std::getchar();
    if (c == EOF) log::fatal("Tastatur: keine Eingabe mehr (stdin zu Ende)");
    return make_key(char(c));
}

}  // namespace bs::input
