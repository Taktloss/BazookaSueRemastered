// Virtueller Speicher, plattformabhängig (Linux: mmap/memfd, Windows: VirtualAlloc/File-Mapping).
//
// Das Rekompilat sieht Host-Adressen als lineare 32-Bit-Adressen; alles, was es erreicht, muss
// unterhalb von 4 GiB liegen (docs/runtime.md §3).
#pragma once

#include <cstddef>
#include <cstdint>

namespace bs::vmem {

// Seitengröße für Zuteilungen (Linux 4 KiB, Windows 64 KiB Zuteilungsgranularität).
size_t granularity();

// Lesbar/beschreibbar, mit Nullen gefüllt, unterhalb von 4 GiB. nullptr, wenn kein Platz ist.
void *alloc_low(size_t bytes);
void free(void *p, size_t bytes);

// An fester Adresse einblenden, ohne Bestehendes zu ersetzen. false, wenn belegt.
// Unter Windows liegt der Bereich unter 1 MiB im Programmabbild (Abschnitt .dosmem, sonst belegen
// Stack, Heaps und NLS-Tabellen ihn vor main); Anforderungen dort gelingen ohne Einblenden.
bool alloc_at(uintptr_t addr, size_t bytes);

// Code-Bereich zusätzlich beschreibbar machen (Daten im Codesegment des Originals).
// Unter Linux erledigt das das Segment-Flag beim Build; unter Windows VirtualProtect.
bool make_code_writable(void *begin, void *end);

// Gemeinsamer Speicher (Bildspeicher): eine Host-Abbildung des Ganzen und Fenster an festen Adressen.
class Shared {
public:
    bool create(size_t bytes);
    uint8_t *host() const { return m_host; }
    // Ausschnitt ab offset (Vielfaches der Granularität) bei addr einblenden. replace: ein dort
    // bereits eingeblendetes Fenster ersetzen (Bankwechsel).
    // Liegt addr in .dosmem (Windows), ist das Fenster eine Kopie: Beim Wechsel wandert der alte
    // Inhalt nach host() zurück und der neue ins Fenster.
    bool map_at(uintptr_t addr, size_t offset, size_t bytes, bool replace);
    // Vor dem Lesen von host(): Inhalt eines kopierten Fensters zurückschreiben.
    void sync();
    // Nach dem Ändern von host() an der Fensterkopie vorbei: Kopie neu aus host() füllen.
    void reload();
    // Direkt in den Speicher schreiben, ohne Fenster: host() und, falls dort eingeblendet, die
    // Fensterkopie, damit ein späteres sync() nichts überschreibt.
    void write(size_t offset, const void *src, size_t bytes);

private:
    uint8_t *m_host = nullptr;
    size_t m_size = 0;
#ifdef _WIN32
    void *m_handle = nullptr;
    uint8_t *m_copy = nullptr;  // kopiertes Fenster in .dosmem
    size_t m_copy_off = 0, m_copy_size = 0;
#else
    int m_fd = -1;
#endif
};

}  // namespace bs::vmem
