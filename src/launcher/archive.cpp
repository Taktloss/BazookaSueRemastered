#include "launcher/archive.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <map>

#include "dos/vfs.h"
#include "platform/log.h"

namespace bs::archive {
namespace fs = std::filesystem;
namespace {

std::string upper(std::string s) {
    for (char &c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}

// Inhalt einer Datei in Großbuchstaben (zum Suchen nach Dateinamen).
std::string read_upper(const fs::path &file) {
    std::ifstream f(file, std::ios::binary);
    return vfs::dos_upper_text(std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
}

// Eigene Beschreibungen der Funde aus docs/cut_content.md (Schlüssel: Dateiname bzw. Ordner).
const std::map<std::string, std::string> &notes() {
    static const std::map<std::string, std::string> n = {
        {"TRAILER2.FLC", "Werbetrailer (ca. 2:18 min, ohne Ton): Dr. Dr. Bruth stellt das Spiel und "
                         "seine Monster vor, Abspann im Kinostil. Kommt im Spiel nie vor."},
        {"00KERZE.FLC", "Sue mit Kerze in einer Bibliothek mit Klavier."},
        {"BANKRAUS.FLC", "Straße mit Bank und Polizei, vielleicht ein gestrichener Bankraub."},
        {"BIBSPK.FLC", "Nahaufnahme von Sue (Sprechanimation?)."},
        {"CAFESTRI.FLC", "Sue tanzt, frühere Fassung der Szene in der Halle?"},
        {"HOG_SUE.FLC", "Vollbild-Fassung der Szene bei Hoogy."},
        {"MOTNIGH1.FLC", "Motel bei Nacht, Gegenstück zur benutzten Fassung."},
        {"POSU4.FLC", "Einzelne Pose von Sue."},
        {"SUMPFSUE.FLC", "Sue im Schlauchboot."},
        {"TANKEN.FLC", "Zapfpistole, die Tankstelle benutzt keinen Film."},
        {"TANKEN1.FLC", "Zapfpistole (fast gleich wie TANKEN)."},
        {"TANKEN2.FLC", "Zapfpistole, längere Fassung."},
        {"TILT.FLC", "Sue in der Eingangshalle, frühere Fassung von TILT2."},
        {"ULAB1.FLC", "Dr. Bruth im Labor, frühere Fassung von ULAB2."},
        {"TOWNS.MID", "Frühere Fassung der Stadtmusik (im Spiel: TOWNS2)."},
        {"MOTEL.MID", "Frühere Fassung (im Spiel: MOTEL2)."},
        {"MAP.MID", "Frühere Fassung (im Spiel: MAP2)."},
        {"BIBLIO.MID", "Frühere Fassung (im Spiel: BIBLIO2)."},
        {"FRIEDHOF.MID", "Frühere Fassung (im Spiel: FRIEDHF2)."},
        {"LABOR.MID", "Frühere Fassung (im Spiel: LABOR2)."},
        {"SUMPFLAB.MID", "Frühere Fassung (im Spiel: SUMPFLA2)."},
        {"VILLAA.MID", "Frühere Fassung (im Spiel: VILLAA2)."},
        {"VILLAI.MID", "Frühere Fassung (im Spiel: VILLAI2)."},
        {"BAND.MID", "Bandmusik, im Spiel läuft nur BAND3."},
        {"BAND2.MID", "Bandmusik, im Spiel läuft nur BAND3."},
        {"BAND4.MID", "Bandmusik, im Spiel läuft nur BAND3."},
        {"RADIO.MID", "Radiomusik, kommt im Spiel nicht vor."},
        {"RADIO2.MID", "Radiomusik, kommt im Spiel nicht vor."},
        {"037", "Gestrichener Raum zwischen Motel und Villa: nur Sues Kommentare sind übrig."},
        {"039", "Gestrichener Raum im Villa-Abschnitt: nur Sues Kommentare sind übrig."},
        {"015:07", "Gestrichener Dialog in der Stadt (Raum 015, Dialog 07), Sue und „K“."},
    };
    return n;
}

// Sprachzeilen heißen <Sprecher><Raum 3><Dialog 2><Zeile 2>.WAV, z. B. S0370100 [B: inventory.md].
bool is_speech(const std::string &stem) {
    return stem.size() == 8 && std::isalpha(uint8_t(stem[0])) &&
           std::all_of(stem.begin() + 1, stem.end(), [](char c) { return std::isdigit(uint8_t(c)); });
}

}  // namespace

std::vector<Item> scan(const fs::path &game_dir) {
    // Ein Dateiname gilt als benutzt, wenn er irgendwo in den Skripten steht. Ein reiner
    // Zeichenkettenvergleich reicht nicht: vor dem Namen steht oft ein druckbares Befehlsbyte
    // (MUSIC_LOAD 0x43 = „C“ → „CTOWNS2.MID“).
    const std::string scripts = read_upper(vfs::child(game_dir, "CODE")) + '\n' + read_upper(vfs::child(game_dir, "INTRO/CODE"));
    auto used = [&](const std::string &fname) {
        for (size_t p = scripts.find(fname); p != std::string::npos; p = scripts.find(fname, p + 1)) {
            const char before = p ? scripts[p - 1] : 0;  // nicht Teil eines längeren Namens (z. B. XTOWNS)
            if (!std::isalnum(uint8_t(before)) || before == 'C' || before == 'A' || before == 'P') return true;
        }
        return false;
    };
    std::vector<Item> items;
    std::error_code ec;
    auto add_dir = [&](const char *sub, const char *ext, Kind kind) {
        const fs::path dir = vfs::child(game_dir, sub);
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator();
             it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string fname = vfs::dos_name(it->path());  // CP437 wie in den Skripten
            if (fname.size() < 4 || fname.substr(fname.size() - 4) != ext || used(fname)) continue;
            const std::string stem = fname.substr(0, fname.size() - 4);
            const std::string rel = upper(log::u8(it->path().lexically_relative(dir)));
            Item i{kind, rel, "", it->path(), ""};
            std::replace(i.name.begin(), i.name.end(), '/', '\\');
            if (kind == Kind::Music) i.dos = "C:\\MIDI\\" + fname;
            if (kind == Kind::Sound && is_speech(stem)) i.kind = Kind::Speech;
            const auto &n = notes();
            if (auto f = n.find(fname); f != n.end()) i.note = f->second;
            else if (i.kind == Kind::Speech) {
                const std::string room = stem.substr(1, 3), dialog = stem.substr(4, 2);
                if (auto r = n.find(room); r != n.end()) i.note = r->second;
                else if (auto d = n.find(room + ":" + dialog); d != n.end()) i.note = d->second;
            }
            items.push_back(std::move(i));
        }
        ec.clear();
    };
    add_dir("FLC", ".FLC", Kind::Film);
    add_dir("MIDI", ".MID", Kind::Music);
    add_dir("WAV", ".WAV", Kind::Sound);
    // Beschriebene zuerst, sonst nach Name
    std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        const bool ta = a.name == "TRAILER2.FLC", tb = b.name == "TRAILER2.FLC";  // der größte Fund zuerst
        if (ta != tb) return ta;
        if (a.note.empty() != b.note.empty()) return !a.note.empty();
        return a.name < b.name;
    });
    log::info("Archiv: %zu ungenutzte Dateien", items.size());
    return items;
}

}  // namespace bs::archive
