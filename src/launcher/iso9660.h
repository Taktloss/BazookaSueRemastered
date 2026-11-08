// ISO-9660-Leser für CD-Abbilder: Rohabbild (2352 Byte/Sektor, Mode 1 oder Mode 2 Form 1) oder
// reines Datenabbild (2048 Byte/Sektor, .iso). Nur das Nötigste zum Auslesen der Datenspur:
// Primärer Volumendeskriptor, Verzeichnisbaum, Dateiinhalt. Keine Joliet-/Rock-Ridge-Namen.
// Vorbild: tools/inventory/bs_inventory.py.
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>

namespace bs::iso {

struct Entry {
    std::string raw_path;  // Bytes wie auf der CD (CP437), „/“ als Trenner, ohne „;1“
    uint32_t lba = 0;
    uint32_t size = 0;
    bool dir = false;
};

class Image {
public:
    ~Image();
    // false mit Meldung in error(), wenn keine lesbare ISO-9660-Datenspur gefunden wird.
    bool open(const std::filesystem::path &path);
    const std::string &error() const { return m_error; }
    bool raw() const { return m_raw; }  // Rohabbild: enthält auch die Audiospuren

    // Alle Einträge unter der Wurzel, Verzeichnisse vor ihrem Inhalt.
    bool walk(const std::function<void(const Entry &)> &fn);
    // n Byte ab Sektor lba nach out (n darf kein Vielfaches von 2048 sein).
    bool read(uint32_t lba, uint32_t n, uint8_t *out);

private:
    bool sector(uint32_t lba, uint8_t *out);  // 2048 Byte Nutzdaten
    bool walk_dir(uint32_t lba, uint32_t size, const std::string &prefix, int depth,
                  const std::function<void(const Entry &)> &fn);

    std::FILE *m_f = nullptr;
    bool m_raw = false;
    uint32_t m_root_lba = 0, m_root_size = 0;
    std::string m_error;
};

}  // namespace bs::iso
