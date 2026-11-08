// int 21h: DOS-Funktionen, wie sie die Watcom-Runtime unter DOS/4GW aufruft.
//
// Unter DOS/4GW sind Zeiger und Längen 32 Bit breit (DS:EDX, ECX); DS hat die Basis 0, die
// Adressen sind also linear. Liste der vom Rekompilat benutzten Funktionen:
// docs/engine/interfaces.md §6.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <filesystem>
#include <string>
#include <cerrno>
#include <ctime>

#include "dos/dos.h"
#include "dos/vfs.h"
#include "input/keyboard.h"
#include "platform/log.h"
#include "runtime/game_state.h"
#include "runtime/interrupts.h"
#include "runtime/memory.h"

namespace bs::dos {
namespace {

// localtime_r gibt es unter Windows nicht; localtime_s hat dort die Argumente vertauscht.
void local_tm(const time_t *t, std::tm *out) {
#ifdef _WIN32
    localtime_s(out, t);
#else
    localtime_r(t, out);
#endif
}

// Host-Datei öffnen; unter Windows mit breitem Pfad und immer im Binärmodus.
int open_path(const std::filesystem::path &p, int flags) {
#ifdef _WIN32
    return ::_wopen(p.c_str(), flags | O_BINARY, _S_IREAD | _S_IWRITE);
#else
    return ::open(p.c_str(), flags, 0644);
#endif
}

using log::Channel;

// DOS-Fehlercodes
constexpr uint16_t kErrFunction = 1, kErrFileNotFound = 2, kErrPathNotFound = 3,
                   kErrTooManyFiles = 4, kErrAccess = 5, kErrHandle = 6;

constexpr int kMaxHandles = 64;
constexpr int kFirstFileHandle = 5;  // 0–4: stdin, stdout, stderr, stdaux, stdprn

// Offene Datei. pending_copy: zum Schreiben geöffnet, aber noch die Originaldatei (nur lesend);
// beim ersten Schreiben wird sie ins Speicherverzeichnis kopiert. Die Soundbibliothek öffnet
// WAV/MIDI-Dateien mit Schreibrecht, schreibt aber nicht hinein [B] (Lauf vom 2026-11-08).
struct File {
    int fd = -1;
    bool pending_copy = false;
    std::string dos_path;
};
std::array<File, kMaxHandles> g_files;

uint8_t g_pending_ext = 0;  // Scancode einer erweiterten Taste, deren 0 schon geliefert ist

uint8_t dos_getch() {
    if (g_pending_ext) {
        const uint8_t sc = g_pending_ext;
        g_pending_ext = 0;
        return sc;
    }
    const uint16_t k = input::read_key();
    const uint8_t ch = uint8_t(k), sc = uint8_t(k >> 8);
    if (ch == 0 || ch == 0xE0) {
        g_pending_ext = sc;
        return 0;
    }
    return ch;
}

void fail(CpuRegs &r, uint16_t code) {
    r.eax.w.x = code;
    r.set_carry(true);
}

void ok(CpuRegs &r) { r.set_carry(false); }

uint16_t errno_to_dos(int e) {
    switch (e) {
        case ENOENT: return kErrFileNotFound;
        case ENOTDIR: return kErrPathNotFound;
        case EMFILE:
        case ENFILE: return kErrTooManyFiles;
        case EBADF: return kErrHandle;
        default: return kErrAccess;
    }
}

int new_handle(int fd, bool pending_copy, const char *dos_path) {
    for (int h = kFirstFileHandle; h < kMaxHandles; ++h)
        if (g_files[h].fd < 0) {
            g_files[h] = {fd, pending_copy, dos_path};
            return h;
        }
    return -1;
}

int host_fd(uint16_t h) {
    if (h <= 2) return h;  // stdin/stdout/stderr
    return (h < kMaxHandles) ? g_files[h].fd : -1;
}

// Vor dem ersten Schreiben: Originaldatei kopieren und die Kopie an derselben Stelle öffnen.
int fd_for_write(uint16_t h) {
    const int fd = host_fd(h);
    if (fd < 0 || h <= 2 || !g_files[h].pending_copy) return fd;
    File &f = g_files[h];
    const off_t pos = ::lseek(fd, 0, SEEK_CUR);
    const auto p = vfs::writable(f.dos_path.c_str(), true);
    const int nfd = p ? open_path(*p, O_RDWR) : -1;
    if (nfd < 0) return -1;
    ::lseek(nfd, pos, SEEK_SET);
    ::close(fd);
    f.fd = nfd;
    f.pending_copy = false;
    log::trace(Channel::Dos, "Kopie zum Schreiben: %s", log::u8(*p).c_str());
    return nfd;
}

const char *path_arg(const CpuRegs &r) { return mem::cptr(r.edx.e); }

void open_file(CpuRegs &r, bool create) {
    const char *name = path_arg(r);
    const unsigned access = r.eax.b.l & 3;  // 0 = lesen, 1 = schreiben, 2 = beides
    int fd = -1;
    bool pending_copy = false;
    if (create) {
        if (auto p = vfs::writable(name, false))
            fd = open_path(*p, O_RDWR | O_CREAT | O_TRUNC);
        else
            errno = ENOENT;
    } else if (access == 0) {
        if (auto p = vfs::find(name)) fd = open_path(*p, O_RDONLY);
        else errno = ENOENT;
    } else if (auto saved = vfs::find_saved(name)) {
        fd = open_path(*saved, O_RDWR);
    } else if (auto orig = vfs::find(name)) {
        fd = open_path(*orig, O_RDONLY);
        pending_copy = true;
    } else {
        errno = ENOENT;
    }
    if (fd < 0) {
        const uint16_t code = errno_to_dos(errno);
        log::trace(Channel::Dos, "%s(\"%s\", %u) -> Fehler %u", create ? "create" : "open",
                   vfs::cp437_to_utf8(name).c_str(), access, code);
        return fail(r, code);
    }
    const int h = new_handle(fd, pending_copy, name);
    if (h < 0) {
        ::close(fd);
        return fail(r, kErrTooManyFiles);
    }
    log::trace(Channel::Dos, "%s(\"%s\", %u) = %d", create ? "create" : "open",
               vfs::cp437_to_utf8(name).c_str(), access, h);
    r.eax.e = uint32_t(h);
    ok(r);
}

void close_file(CpuRegs &r) {
    const uint16_t h = r.ebx.w.x;
    if (h < kFirstFileHandle) return ok(r);  // Standardgeräte bleiben offen
    if (h >= kMaxHandles || g_files[h].fd < 0) return fail(r, kErrHandle);
    ::close(g_files[h].fd);
    g_files[h] = {};
    log::trace(Channel::Dos, "close(%u)", h);
    ok(r);
}

void read_file(CpuRegs &r) {
    const int fd = host_fd(r.ebx.w.x);
    if (fd < 0) return fail(r, kErrHandle);
    if (fd == 0) {  // stdin: Tastatur kommt später über input/
        r.eax.e = 0;
        return ok(r);
    }
    const ssize_t n = ::read(fd, mem::ptr(r.edx.e), r.ecx.e);
    if (n < 0) return fail(r, errno_to_dos(errno));
    log::trace(Channel::Dos, "read(%u, 0x%08X, %u) = %lld", r.ebx.w.x, r.edx.e, r.ecx.e, (long long)n);
    r.eax.e = uint32_t(n);
    ok(r);
}

void write_file(CpuRegs &r) {
    const int fd = fd_for_write(r.ebx.w.x);
    if (fd < 0) return fail(r, kErrHandle);
    if (r.ecx.e == 0) {  // Länge 0: Datei an der aktuellen Position abschneiden
        if (fd > 2) {
            const off_t pos = ::lseek(fd, 0, SEEK_CUR);
            if (pos < 0 || ::ftruncate(fd, pos) != 0) return fail(r, errno_to_dos(errno));
        }
        r.eax.e = 0;
        return ok(r);
    }
    const ssize_t n = ::write(fd, mem::ptr(r.edx.e), r.ecx.e);
    if (n < 0) return fail(r, errno_to_dos(errno));
    r.eax.e = uint32_t(n);
    ok(r);
}

void seek_file(CpuRegs &r) {
    const int fd = host_fd(r.ebx.w.x);
    if (fd <= 2) return fail(r, kErrHandle);
    const int whence = r.eax.b.l == 0 ? SEEK_SET : r.eax.b.l == 1 ? SEEK_CUR : SEEK_END;
    const int32_t off = int32_t((uint32_t(r.ecx.w.x) << 16) | r.edx.w.x);
    const off_t pos = ::lseek(fd, off, whence);
    if (pos < 0) return fail(r, kErrFunction);
    r.eax.w.x = uint16_t(pos);
    r.edx.w.x = uint16_t(pos >> 16);
    ok(r);
}

void ioctl(CpuRegs &r) {
    if (r.eax.b.l != 0) interrupts::unimplemented("int 21h/44h (Unterfunktion)", r);
    const uint16_t h = r.ebx.w.x;
    const int fd = host_fd(h);
    if (fd < 0) return fail(r, kErrHandle);
    // Geräteinfo: Bit 7 = Zeichengerät; bei stdin/stdout zusätzlich Bit 0/1 (Konsole).
    if (h == 0) r.edx.w.x = 0x80 | 0x01;
    else if (h <= 2) r.edx.w.x = 0x80 | 0x02;
    else if (h < kFirstFileHandle) r.edx.w.x = 0x80;
    else r.edx.w.x = 0x0002;  // Datei auf Laufwerk C:, nicht beschrieben
    ok(r);
}

void file_time(CpuRegs &r) {
    const int fd = host_fd(r.ebx.w.x);
    if (fd <= 2) return fail(r, kErrHandle);
    if (r.eax.b.l == 1) return ok(r);  // Setzen: ignorieren [V] ohne Folgen für das Spiel
    struct stat st{};
    if (::fstat(fd, &st) != 0) return fail(r, errno_to_dos(errno));
    std::tm tm{};
    local_tm(&st.st_mtime, &tm);
    r.ecx.w.x = uint16_t((tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec / 2));
    r.edx.w.x = uint16_t(((tm.tm_year - 80) << 9) | ((tm.tm_mon + 1) << 5) | tm.tm_mday);
    ok(r);
}

std::tm local_now(long *centis) {
    timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    std::tm tm{};
    local_tm(&ts.tv_sec, &tm);
    if (centis) *centis = ts.tv_nsec / 10'000'000;
    return tm;
}

}  // namespace

void int21(CpuRegs &r) {
    switch (r.eax.b.h) {
        case 0x2A: {  // Datum: CX Jahr, DH Monat, DL Tag, AL Wochentag
            const std::tm tm = local_now(nullptr);
            r.ecx.w.x = uint16_t(tm.tm_year + 1900);
            r.edx.b.h = uint8_t(tm.tm_mon + 1);
            r.edx.b.l = uint8_t(tm.tm_mday);
            r.eax.b.l = uint8_t(tm.tm_wday);
            return;
        }
        case 0x2C: {  // Uhrzeit: CH Stunde, CL Minute, DH Sekunde, DL Hundertstel
            long cs = 0;
            const std::tm tm = local_now(&cs);
            r.ecx.b.h = uint8_t(tm.tm_hour);
            r.ecx.b.l = uint8_t(tm.tm_min);
            r.edx.b.h = uint8_t(tm.tm_sec);
            r.edx.b.l = uint8_t(cs);
            return;
        }
        // Tastatur über DOS (getch/kbhit der Runtime; die Namenseingabe beim Speichern nutzt
        // 0Bh und dann 07h/08h [B] Lauf vom 2026-11-08). Erweiterte Tasten liefern wie bei DOS erst
        // 0 und beim nächsten Aufruf den Scancode.
        case 0x0B: {  // Taste vorhanden? AL = FFh ja, 00h nein
            uint16_t k;
            r.eax.b.l = (g_pending_ext || input::peek_key(&k)) ? 0xFF : 0x00;
            return;
        }
        case 0x01:  // Zeichen lesen mit Echo (Echo entfällt, es gibt keine Textkonsole)
        case 0x07:  // ohne Echo, ohne Strg+C-Prüfung
        case 0x08:  // ohne Echo
            r.eax.b.l = dos_getch();
            return;
        case 0x06:  // direkte Konsolen-E/A: DL = FFh Eingabe ohne Warten (ZF = 1: keine Taste)
            if (r.edx.b.l == 0xFF) {
                uint16_t k;
                const bool have = g_pending_ext || input::peek_key(&k);
                r.set_zero(!have);
                r.eax.b.l = have ? dos_getch() : 0;
            }
            return;
        case 0x25:  // Vektor setzen: AL = Nummer, DS:EDX = Handler
            interrupts::set_pm_vector(r.eax.b.l, r.edx.e);
            return;
        case 0x30:  // DOS-Version: AL = Hauptversion, AH = Unterversion
            r.eax.w.x = 6 | (22 << 8);
            r.ebx.w.x = 0;
            return;
        case 0x34: {  // InDOS-Flag: ES:EBX. Im Port ist DOS nie beschäftigt.
            static uint8_t in_dos = 0;  // liegt unter 4 GiB (Link ohne PIE)
            r.ebx.e = mem::lin(&in_dos);
            return;
        }
        case 0x35:  // Vektor lesen: ES:EBX
            r.ebx.e = interrupts::pm_vector(r.eax.b.l);
            return;
        case 0x3C: return open_file(r, true);
        case 0x3D: return open_file(r, false);
        case 0x3E: return close_file(r);
        case 0x3F: return read_file(r);
        case 0x40: return write_file(r);
        case 0x41: {
            const char *name = path_arg(r);
            if (vfs::remove(name)) return ok(r);
            return fail(r, vfs::find(name) ? kErrAccess : kErrFileNotFound);
        }
        case 0x42: return seek_file(r);
        case 0x44: return ioctl(r);
        case 0x4C:
            log::info("Spiel beendet sich (int 21h/4Ch, Code %u)", r.eax.b.l);
            game::exit_game(r.eax.b.l);
        case 0x57: return file_time(r);
        default: interrupts::unimplemented("int 21h", r);
    }
}

void reset_files() {
    for (int h = kFirstFileHandle; h < kMaxHandles; ++h)
        if (g_files[h].fd >= 0) {
            ::close(g_files[h].fd);
            g_files[h] = {};
        }
    g_pending_ext = 0;
}

}  // namespace bs::dos
