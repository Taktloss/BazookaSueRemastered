// Tabellen zum Laden des Rekompilats, erzeugt beim Bauen von recomp/symbols.py.
#pragma once

#include <cstddef>
#include <cstdint>

namespace bs::game_code {

struct Symbol {
    const char *name;
    uintptr_t addr;
};

extern const Symbol kImports[];  // Symbole des Ports, auf die das Rekompilat verweist
extern const Symbol kExports[];  // Symbole des Rekompilats mit der Adresse, die der Port erwartet
extern const size_t kNumImports, kNumExports;
extern const uintptr_t kEnd;     // Ende des geladenen Bereichs

}  // namespace bs::game_code
