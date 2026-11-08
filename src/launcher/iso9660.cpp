#include "launcher/iso9660.h"

#include <cstring>
#include <vector>

namespace bs::iso {
namespace {

constexpr uint32_t kRaw = 2352, kData = 2048;
constexpr uint8_t kSync[12] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};

uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

int64_t file_size(std::FILE *f) {
    if (std::fseek(f, 0, SEEK_END) != 0) return -1;
#ifdef _WIN32
    return _ftelli64(f);
#else
    return ftello(f);
#endif
}

bool seek(std::FILE *f, int64_t pos) {
#ifdef _WIN32
    return _fseeki64(f, pos, SEEK_SET) == 0;
#else
    return fseeko(f, pos, SEEK_SET) == 0;
#endif
}

}  // namespace

Image::~Image() {
    if (m_f) std::fclose(m_f);
}

bool Image::open(const std::filesystem::path &path) {
#ifdef _WIN32
    m_f = _wfopen(path.c_str(), L"rb");
#else
    m_f = std::fopen(path.c_str(), "rb");
#endif
    if (!m_f) {
        m_error = "Datei lässt sich nicht öffnen";
        return false;
    }
    const int64_t size = file_size(m_f);
    uint8_t head[16] = {};
    if (size <= 0 || !seek(m_f, 0) || std::fread(head, 1, sizeof head, m_f) != sizeof head) {
        m_error = "Datei ist leer oder nicht lesbar";
        return false;
    }
    m_raw = std::memcmp(head, kSync, sizeof kSync) == 0 && size % kRaw == 0;
    uint8_t pvd[kData];
    if (!sector(16, pvd) || pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0) {
        m_error = "kein ISO-9660-Dateisystem gefunden (Sektor 16)";
        return false;
    }
    m_root_lba = le32(pvd + 156 + 2);
    m_root_size = le32(pvd + 156 + 10);
    return true;
}

bool Image::sector(uint32_t lba, uint8_t *out) {
    if (!m_raw) return seek(m_f, int64_t(lba) * kData) && std::fread(out, 1, kData, m_f) == kData;
    uint8_t s[kRaw];
    if (!seek(m_f, int64_t(lba) * kRaw) || std::fread(s, 1, kRaw, m_f) != kRaw) return false;
    // Mode 1: Nutzdaten ab Byte 16; Mode 2 Form 1 (XA): 8 Byte Subheader, ab Byte 24
    std::memcpy(out, s + (s[15] == 1 ? 16 : 24), kData);
    return true;
}

bool Image::read(uint32_t lba, uint32_t n, uint8_t *out) {
    uint8_t buf[kData];
    while (n > 0) {
        if (!sector(lba++, buf)) return false;
        const uint32_t k = n < kData ? n : kData;
        std::memcpy(out, buf, k);
        out += k;
        n -= k;
    }
    return true;
}

bool Image::walk(const std::function<void(const Entry &)> &fn) {
    return walk_dir(m_root_lba, m_root_size, "", 0, fn);
}

bool Image::walk_dir(uint32_t lba, uint32_t size, const std::string &prefix, int depth,
                     const std::function<void(const Entry &)> &fn) {
    if (depth > 16) return false;  // ISO 9660 erlaubt 8 Ebenen; Schutz vor kaputten Abbildern
    std::vector<uint8_t> d(size);
    if (!read(lba, size, d.data())) return false;
    // Einträge überschreiten keine Sektorgrenze; Länge 0 heißt: weiter im nächsten Sektor.
    for (uint32_t off = 0; off < size;) {
        const uint8_t len = d[off];
        if (len == 0) {
            off = (off / kData + 1) * kData;
            continue;
        }
        if (off + len > size || len < 34) return false;
        const uint8_t *r = d.data() + off;
        const uint8_t name_len = r[32];
        off += len;
        if (name_len == 1 && (r[33] == 0 || r[33] == 1)) continue;  // „.“ und „..“
        std::string name(reinterpret_cast<const char *>(r + 33), name_len);
        if (auto p = name.find(';'); p != std::string::npos) name.resize(p);
        if (!name.empty() && name.back() == '.') name.pop_back();  // „NAME.“ ohne Endung
        Entry e;
        e.raw_path = prefix.empty() ? name : prefix + "/" + name;
        e.lba = le32(r + 2);
        e.size = le32(r + 10);
        e.dir = (r[25] & 2) != 0;
        fn(e);
        if (e.dir && !walk_dir(e.lba, e.size, e.raw_path, depth + 1, fn)) return false;
    }
    return true;
}

}  // namespace bs::iso
