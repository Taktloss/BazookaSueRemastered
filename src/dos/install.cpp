#include "dos/install.h"

#include <fstream>
#include <string>

#include "dos/vfs.h"
#include "platform/log.h"

namespace bs::install {
namespace {

void write_if_missing(const char *dos_path, const std::string &content) {
    if (vfs::find(dos_path)) return;
    const auto p = vfs::writable(dos_path, false);
    if (!p) log::fatal("Kann %s nicht anlegen", dos_path);
    std::ofstream f(*p, std::ios::binary);
    f << content;
    if (!f) log::fatal("Kann %s nicht schreiben", log::u8(*p).c_str());
    log::info("%s angelegt", dos_path);
}

}  // namespace

void ensure_config() {
    // sue.cfg im Programmverzeichnis (argv[0] = C:\DEMO.EXE). Aufbau wie in INSTALL.CFG der CD,
    // Modus „Maximal“ [B]: CDROM=<Laufwerk>:, SAVE=<Pfad>, INV/PATCH/WAV/MIDI/FLC=<Pfad><Name>\,
    // DAT=<Pfad>DAT, CODE=<Pfad>code. Pfad = C:\, da vfs alle Laufwerke auf die Wurzel abbildet.
    // Zeilenende CRLF [V] (wie die übrigen Textdateien der CD).
    write_if_missing("C:\\sue.cfg",
                     "CDROM=D:\r\n"
                     "SAVE=C:\\\r\n"
                     "INV=C:\\INV\\\r\n"
                     "PATCH=C:\\PATCH\\\r\n"
                     "WAV=C:\\WAV\\\r\n"
                     "MIDI=C:\\MIDI\\\r\n"
                     "FLC=C:\\FLC\\\r\n"
                     "DAT=C:\\DAT\r\n"
                     "CODE=C:\\code\r\n");
    // Ergebnis des Sound-Setup-Dialogs 0x295B0 mit „L. No music card“, Byte für Byte so, wie das
    // Spiel selbst es schreibt [B] (Lauf vom 2026-11-07). Ton kommt später über die
    // Sound-Glue-Funktionen (docs/engine/interfaces.md §2), nicht über die Soundbibliothek.
    write_if_missing("C:\\PATCH\\jvsound.cfg", "fmspeed=128\r\n16bit=1\r\nmidi=none\r\nwave=none\r\n");
    // Intro: dieselbe Engine, gestartet als C:\INTRO\DEMO.EXE mit eigener sue.cfg. Aufbau wie der
    // Installer sie schreibt [B] (INSTALL.CFG): WAV, FLC, DAT, CODE aus INTRO\, der Rest wie oben.
    write_if_missing("C:\\INTRO\\sue.cfg",
                     "CDROM=D:\r\n"
                     "SAVE=C:\\\r\n"
                     "INV=C:\\INV\\\r\n"
                     "PATCH=C:\\PATCH\\\r\n"
                     "MIDI=C:\\MIDI\\\r\n"
                     "WAV=C:\\INTRO\\WAV\\\r\n"
                     "FLC=C:\\INTRO\\FLC\\\r\n"
                     "DAT=C:\\INTRO\\DAT\r\n"
                     "CODE=C:\\INTRO\\CODE\r\n");
}

}  // namespace bs::install
