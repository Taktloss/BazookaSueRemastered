#include "gfx/settings.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace bs::gfx::settings {
namespace {

std::filesystem::path file() {
    char *pref = SDL_GetPrefPath("BazookaSueRemastered", "BazookaSue");
    std::filesystem::path p =
        pref ? std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(pref))) : ".";
    SDL_free(pref);
    return p / "anzeige.cfg";
}

}  // namespace

Video load() {
    Video v;
    std::ifstream f(file(), std::ios::binary);
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), val = line.substr(eq + 1);
        if (k == "filter") v.filter = val == "pixel" ? Filter::Pixel : val == "xbrz" ? Filter::Xbrz : Filter::Sharp;
        else if (k == "ganzzahlig") v.integer = val == "1";
        else if (k == "roehre") v.crt = val == "1";
        else if (k == "untertitel") v.subtitles = val == "1";
        else if (k == "musik" && val.size() == 1 && val[0] >= '0' && val[0] <= '3') v.music = val[0] - '0';
    }
    return v;
}

void save(const Video &v) {
    std::ofstream f(file(), std::ios::binary | std::ios::trunc);
    f << "filter=" << (v.filter == Filter::Pixel ? "pixel" : v.filter == Filter::Xbrz ? "xbrz" : "scharf")
      << "\nganzzahlig=" << (v.integer ? 1 : 0) << "\nroehre=" << (v.crt ? 1 : 0)
      << "\nuntertitel=" << (v.subtitles ? 1 : 0) << "\nmusik=" << v.music << "\n";
}

}  // namespace bs::gfx::settings
