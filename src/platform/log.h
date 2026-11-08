// Protokollausgabe der Laufzeitschicht (stderr).
#pragma once

#include <cstdarg>
#include <cstdint>
#include <filesystem>
#include <string>

// Formatprüfung nach C99 (unter MinGW nutzt der Port die C99-printf, CMakeLists.txt).
#ifdef _WIN32
#define BS_PRINTF(f, a) __attribute__((format(gnu_printf, f, a)))
#else
#define BS_PRINTF(f, a) __attribute__((format(printf, f, a)))
#endif

namespace bs::log {

enum class Channel : uint32_t {
    Int = 1u << 0,   // jeder Software-Interrupt
    Dos = 1u << 1,   // DOS-Dateifunktionen
    Dpmi = 1u << 2,  // DPMI
    Port = 1u << 3,  // Port-Ein-/Ausgabe
    Mem = 1u << 4,   // Speicherverwaltung
};

// Kanäle aus der Umgebungsvariablen BS_TRACE (Kommaliste: int,dos,dpmi,port,mem,all).
void init_from_env();

// Pfad als UTF-8 für Meldungen und SDL (unter Windows ist path::c_str() ein wchar_t-Zeiger).
inline std::string u8(const std::filesystem::path &p) {
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}
bool enabled(Channel c);

void trace(Channel c, const char *fmt, ...) BS_PRINTF(2, 3);
void info(const char *fmt, ...) BS_PRINTF(1, 2);
void warn(const char *fmt, ...) BS_PRINTF(1, 2);
[[noreturn]] void fatal(const char *fmt, ...) BS_PRINTF(1, 2);

}  // namespace bs::log
