// Speicher des Rekompilats.
//
// Das Spiel läuft im flachen 32-Bit-Modell von DOS/4GW: Jede Adresse ist eine lineare 32-Bit-Adresse
// (DS-Basis 0). Im Port ist eine lineare Adresse gleich der Host-Adresse; alles, was das Spiel sieht,
// muss deshalb unterhalb von 4 GiB liegen:
//  - Code und Daten des Rekompilats: Link ohne PIE (CMakeLists.txt).
//  - Heap des Spiels (DPMI 0501h, DOS 48h): eigene Blöcke unter 4 GiB (platform/vmem).
//  - DOS-Speicher (< 1 MiB, Real-Mode-Segmente für DPMI 0100h/0300h): fester Bereich
//    kDosLow..kDosHigh. Unter 0x10000 lässt weder Linux (vm.mmap_min_addr) noch Windows etwas zu.
#pragma once

#include <cstddef>
#include <cstdint>

extern "C" uint8_t bs_obj3_base[];  // Alias für loc_80000 (recomp/x64/global_aliases.sci)
extern "C" uint8_t stack_start[];   // Ende von obj3 (0xBD740)
// Codeabschnitt cseg01 (Marken aus recomp/build-x64.sh). Beschreibbar, weil das Original dort
// Variablen ablegt (docs/recomp.md).
extern "C" uint8_t bs_code_begin[], bs_code_end[];

namespace bs::mem {

// Original-Adresse des Datenobjekts obj3 (docs/executable.md). SR legt obj3 lückenlos ab, die
// Abstände innerhalb bleiben gleich [B] (seg03.inc beginnt mit loc_80000, endet mit loc_BD740).
constexpr uint32_t kObj3Orig = 0x80000;
constexpr uint32_t kObj3End = 0xBD740;  // Ende einschließlich Stack (stack_start)

// Ab 0x20000: unter Windows liegen bei 0x10000 die Kopfdaten des Programmabbilds (platform/vmem.cpp).
constexpr uint32_t kDosLow = 0x20000;
constexpr uint32_t kDosHigh = 0xA0000;

void init();

// Zugriff auf eine Variable in obj3 über ihre Original-Adresse.
uint8_t *obj3_ptr(uint32_t orig_addr);
template <class T>
T &obj3(uint32_t orig_addr) {
    return *reinterpret_cast<T *>(obj3_ptr(orig_addr));
}
// Original-Adresse in obj3 -> lineare Adresse im Port.
uint32_t obj3_lin(uint32_t orig_addr);

inline void *ptr(uint32_t linear) { return reinterpret_cast<void *>(uintptr_t(linear)); }
inline char *cptr(uint32_t linear) { return reinterpret_cast<char *>(uintptr_t(linear)); }
uint32_t lin(const void *p);  // bricht ab, wenn p nicht unter 4 GiB liegt

// Heap-Blöcke für das Spiel (lineare Adresse, 0 bei Fehler). Größen in Byte.
uint32_t alloc_block(uint32_t size);
bool free_block(uint32_t linear);
uint32_t resize_block(uint32_t linear, uint32_t new_size);  // darf verschieben
uint32_t block_size(uint32_t linear);                       // 0, wenn unbekannt
// Heap-Block, in dem die Adresse liegt: Anfang und Größe; false, wenn sie in keinem liegt.
bool containing_block(uint32_t linear, uint32_t *start, uint32_t *size);

// DOS-Speicher in Paragraphen (16 Byte). Rückgabe: Segment oder 0; bei 0 steht in *largest der
// größte freie Block.
uint16_t dos_alloc(uint16_t paragraphs, uint16_t *largest);
bool dos_free(uint16_t segment);

// Zwischen zwei Programmläufen (Intro, dann Spiel): Heap- und DOS-Blöcke auf den Stand von
// checkpoint() zurücksetzen. Alles danach Angeforderte wird freigegeben.
void checkpoint();
void restore();
bool dos_resize(uint16_t segment, uint16_t paragraphs, uint16_t *largest);

// Kopiert eine Zeichenkette in einen neuen Block unter 4 GiB.
uint32_t alloc_string(const char *s);

}  // namespace bs::mem
