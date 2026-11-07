// int 21h: DOS-Funktionen, wie sie die Watcom-Runtime unter DOS/4GW aufruft.
//
// Unter DOS/4GW sind Zeiger und Längen 32 Bit breit (DS:EDX, ECX); DS hat die Basis 0, die
// Adressen sind also linear. Liste der vom Rekompilat benutzten Funktionen:
// docs/engine/interfaces.md §6.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <ctime>

#include "dos/dos.h"
#include "dos/vfs.h"
#include "platform/log.h"
#include "runtime/game_state.h"
#include "runtime/interrupts.h"
#include "runtime/memory.h"

namespace bs::dos {
namespace {

using log::Channel;

// DOS-Fehlercodes
constexpr uint16_t kErrFunction = 1, kErrFileNotFound = 2, kErrPathNotFound = 3,
                   kErrTooManyFiles = 4, kErrAccess = 5, kErrHandle = 6;

constexpr int kMaxHandles = 64;
constexpr int kFirstFileHandle = 5;  // 0–4: stdin, stdout, stderr, stdaux, stdprn
std::array<int, kMaxHandles> g_fd = [] {
    std::array<int, kMaxHandles> a{};
    a.fill(-1);
    return a;
}();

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

int new_handle(int fd) {
    for (int h = kFirstFileHandle; h < kMaxHandles; ++h)
        if (g_fd[h] < 0) {
            g_fd[h] = fd;
            return h;
        }
    return -1;
}

int host_fd(uint16_t h) {
    if (h <= 2) return h;  // stdin/stdout/stderr
    return (h < kMaxHandles) ? g_fd[h] : -1;
}

const char *path_arg(const CpuRegs &r) { return mem::cptr(r.edx.e); }

void open_file(CpuRegs &r, bool create) {
    const char *name = path_arg(r);
    const unsigned access = r.eax.b.l & 3;  // 0 = lesen, 1 = schreiben, 2 = beides
    int fd = -1;
    if (create) {
        if (auto p = vfs::writable(name, false))
            fd = ::open(p->c_str(), O_RDWR | O_CREAT | O_TRUNC, 0644);
        else
            errno = ENOENT;
    } else if (access == 0) {
        if (auto p = vfs::find(name)) fd = ::open(p->c_str(), O_RDONLY);
        else errno = ENOENT;
    } else {
        if (!vfs::find(name)) errno = ENOENT;
        else if (auto p = vfs::writable(name, true))
            fd = ::open(p->c_str(), access == 1 ? O_WRONLY : O_RDWR);
    }
    if (fd < 0) {
        const uint16_t code = errno_to_dos(errno);
        log::trace(Channel::Dos, "%s(\"%s\", %u) -> Fehler %u", create ? "create" : "open",
                   vfs::cp437_to_utf8(name).c_str(), access, code);
        return fail(r, code);
    }
    const int h = new_handle(fd);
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
    if (h >= kMaxHandles || g_fd[h] < 0) return fail(r, kErrHandle);
    ::close(g_fd[h]);
    g_fd[h] = -1;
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
    log::trace(Channel::Dos, "read(%u, 0x%08X, %u) = %zd", r.ebx.w.x, r.edx.e, r.ecx.e, n);
    r.eax.e = uint32_t(n);
    ok(r);
}

void write_file(CpuRegs &r) {
    const int fd = host_fd(r.ebx.w.x);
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
    localtime_r(&st.st_mtime, &tm);
    r.ecx.w.x = uint16_t((tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec / 2));
    r.edx.w.x = uint16_t(((tm.tm_year - 80) << 9) | ((tm.tm_mon + 1) << 5) | tm.tm_mday);
    ok(r);
}

std::tm local_now(long *centis) {
    timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    std::tm tm{};
    localtime_r(&ts.tv_sec, &tm);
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
        case 0x0B:  // Tastaturstatus: vorerst nie eine Taste
            r.eax.b.l = 0;
            return;
        case 0x25:  // Vektor setzen: AL = Nummer, DS:EDX = Handler
            interrupts::set_pm_vector(r.eax.b.l, r.edx.e);
            return;
        case 0x30:  // DOS-Version: AL = Hauptversion, AH = Unterversion
            r.eax.w.x = 6 | (22 << 8);
            r.ebx.w.x = 0;
            return;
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

}  // namespace bs::dos
