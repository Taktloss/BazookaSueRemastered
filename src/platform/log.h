// Protokollausgabe der Laufzeitschicht (stderr).
#pragma once

#include <cstdarg>
#include <cstdint>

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
bool enabled(Channel c);

void trace(Channel c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void info(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void warn(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
[[noreturn]] void fatal(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

}  // namespace bs::log
