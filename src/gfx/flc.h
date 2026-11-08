// Abspielen von Autodesk-FLC/FLI-Filmen (Standardformat, alle Filme des Spiels liegen so vor,
// docs/formats/dat.md). Eigener Decoder für das Archiv im Startmenü (docs/archive.md); das Spiel
// selbst spielt seine Filme weiterhin mit dem Engine-Code.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace bs::gfx {

class Flc {
public:
    bool open(const std::filesystem::path &path);
    int width() const { return m_w; }
    int height() const { return m_h; }
    int frames() const { return m_frames; }
    int frame_index() const { return m_index; }
    uint32_t delay_ms() const { return m_delay; }
    // Nächstes Bild dekodieren; false am Ende (ohne Schleife).
    bool next();
    // Aktuelles Bild als XRGB8888 (width × height).
    void to_xrgb(uint32_t *out) const;

private:
    void chunk(uint16_t type, const uint8_t *p, const uint8_t *end);
    void palette(const uint8_t *p, const uint8_t *end, int shift);
    void delta_flc(const uint8_t *p, const uint8_t *end);
    void delta_fli(const uint8_t *p, const uint8_t *end);
    void byte_run(const uint8_t *p, const uint8_t *end);

    std::vector<uint8_t> m_data, m_pixels;
    std::array<uint32_t, 256> m_pal{};
    int m_w = 0, m_h = 0, m_frames = 0, m_index = 0;
    uint32_t m_delay = 70, m_pos = 0;
};

}  // namespace bs::gfx
