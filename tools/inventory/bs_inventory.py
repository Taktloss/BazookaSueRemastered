#!/usr/bin/env python3
"""Bestandsaufnahme der Bazooka-Sue-CD (Phase 0, Schritt 1).

Liest das CD-Image direkt (Raw 2352 Byte/Sektor Mode 1/Mode 2-XA oder
ISO mit 2048 Byte/Sektor), läuft den ISO-9660-Verzeichnisbaum ab und
schreibt eine Markdown-Dateiliste mit Größe, Endung, Magic Bytes und
vermutetem Typ.

Es werden KEINE Spieldaten kopiert; die Ausgabe enthält nur Metadaten
und höchstens 8 Byte Dateianfang pro Datei.

Dateinamen werden als rohe Bytes gelesen und als CP437 dekodiert
(für die vorkommenden Zeichen Ä/Ö/Ü identisch mit CP850).

Aufruf:
    python3 tools/inventory/bs_inventory.py /pfad/BazookaSue.img > docs/inventory_files.md
"""
import struct
import sys
from collections import Counter

SYNC = bytes.fromhex("00ffffffffffffffffffff00")


class Image:
    def __init__(self, path):
        self.f = open(path, "rb")
        head = self.f.read(16)
        self.f.seek(0, 2)
        self.size = self.f.tell()
        if head[:12] == SYNC and self.size % 2352 == 0:
            self.raw = True
            self.mode = head[15]
        else:
            self.raw = False
            self.mode = None

    def sector(self, lba):
        if self.raw:
            self.f.seek(lba * 2352)
            s = self.f.read(2352)
            # Mode 1: Nutzdaten ab 16; Mode 2 Form 1 (XA): 8 Byte Subheader -> ab 24
            off = 16 if s[15] == 1 else 24
            return s[off:off + 2048]
        self.f.seek(lba * 2048)
        return self.f.read(2048)

    def read(self, lba, n):
        out = bytearray()
        while len(out) < n:
            out += self.sector(lba)
            lba += 1
        return bytes(out[:n])


def walk(img):
    pvd = img.sector(16)
    assert pvd[1:6] == b"CD001", "kein ISO-9660-PVD in Sektor 16"
    root = pvd[156:190]
    files = []

    def rec(lba, size, path):
        data = img.read(lba, size)
        p = 0
        while p < len(data):
            ln = data[p]
            if ln == 0:
                p = (p // 2048 + 1) * 2048
                continue
            r = data[p:p + ln]
            p += ln
            elba, esz = struct.unpack("<I", r[2:6])[0], struct.unpack("<I", r[10:14])[0]
            flags, nl = r[25], r[32]
            name = r[33:33 + nl]
            if name in (b"\x00", b"\x01"):
                continue
            y, mo, d = r[18:21]
            if flags & 2:
                rec(elba, esz, path + [name])
            else:
                if b";" in name:
                    name = name[:name.index(b";")]
                if name.endswith(b"."):
                    name = name[:-1]
                files.append(dict(raw=b"/".join(path + [name]), lba=elba, size=esz,
                                  date="%04d-%02d-%02d" % (1900 + y, mo, d)))

    rec(struct.unpack("<I", root[2:6])[0], struct.unpack("<I", root[10:14])[0], [])
    return pvd, files


# --- Zuordnung zum Spiel (belegt durch INSTALL.CFG / README.TXT / DAM.INI, siehe docs/inventory.md)
def owner(p):
    top = p.split("/")[0]
    if top in ("WAV", "FLC", "INV", "MIDI", "PATCH", "INTRO"):
        return "Sue"
    if p in ("CODE", "DAT", "DEMO.EXE", "DOS4GW.EXE", "ULTRAMID.EXE", "ULTRAMID.INI",
             "INSTALL.EXE", "INSTALL.CFG", "INSTALL.13H"):
        return "Sue"
    if p.startswith("ANLEITUN/SUE/"):
        return "Sue-Doku"
    if top in ("GFX32", "GFX65", "GUIGFX", "SFX", "MAP", "TXT", "MANUAL") or p.startswith("ANLEITUN/ASEAF/") \
            or p in ("SEAFGT.EXE", "SEAFGTDB.EXE", "SEA.BAT", "DAM.INI", "DESKTOP.INI", "README.TXT"):
        return "SeaFight"
    if top in ("DAT1", "READER_I") or p in ("STARTW31.EXE", "STARTW9.EXE", "AUTORUN.INF", "MEDIA1.ICO"):
        return "CD-Menü"
    if p == "TIPS.WRI":
        return "fremd (Oldtimer)"
    return "?"


def guess(p, h, size):
    ext = p.rsplit(".", 1)[1].upper() if "." in p.rsplit("/", 1)[-1] else ""
    if h[:4] == b"RIFF" and h[8:12] == b"WAVE":
        return "RIFF WAVE (PCM)"
    if len(h) >= 6 and struct.unpack("<H", h[4:6])[0] == 0xAF12:
        return "Autodesk FLC (0xAF12)"
    if h[:4] == b"MThd":
        return "Standard MIDI"
    if h[:2] == b"MZ":
        return "MZ-Executable (Details: docs/executable.md)" if owner(p) == "Sue" else "MZ/NE/PE-Executable"
    if h[:3] == b"\x0a\x05\x01":
        return "PCX v5, RLE, 8 bpp"
    if h[:4] == b"GIF8":
        return "GIF"
    if h[:3] == b"\xff\xd8\xff":
        return "JPEG/JFIF"
    if h[:4] == b"%PDF":
        return "PDF"
    if h[:4] == bytes.fromhex("d0cf11e0"):
        return "OLE2 (Word-DOC)"
    if h[:5] == b"{\\rtf":
        return "RTF"
    if h[:4] == b"KWAJ":
        return "MS-COMPRESS (KWAJ)"
    if h[:23] == b"Junglevision Patch File":
        return "Junglevision OPL-Patchbank"
    if h[:4] == b"JSOS":
        return "Medi8or-Projekt (Vermutung)"
    if h[:4] == b"MIDX":
        return "Medi8or-Index (Vermutung)"
    if h[:2] == b"BM":
        return "BMP (als .ICO benannt)"
    if h[:4] == b"\x00\x00\x02\x00":
        return "Windows-Cursor"
    if h[:4] == bytes.fromhex("d7cdc69a"):
        return "Placeable WMF"
    if p == "DAT":
        return "Sue-Container, 'RW'-Chunks (Phase 1)"
    if p in ("CODE", "INTRO/CODE"):
        return "Sue-Skriptcontainer (Phase 1)"
    if p == "INTRO/DAT":
        return "Sue-Datencontainer Intro (Phase 1)"
    if ext == "FNT":
        return "Sue-Font (Phase 1)"
    if ext == "13H" and size == 64768:
        return "Rohbild 320x200 + 768 B Palette (Vermutung)"
    if ext == "WRI":
        return "Windows Write"
    if ext in ("GRO", "LIB", "BCF"):
        return "TriNodE-Grafik/Sound-Format (SeaFight)"
    if ext in ("MAP", "MSN"):
        return "SeaFight Karte/Mission"
    if p == "WAV/016/WICHTIG.TXT":
        return "Entwickler-Notiz mit Binärresten"
    if ext in ("TXT", "INI", "INF", "CFG", "BAT", "HTM", "LST", "MST"):
        return "Text"
    if ext in ("DLL", "MOM", "MF2"):
        return "Windows-Modul"
    return "unbekannt"


def main():
    img = Image(sys.argv[1])
    pvd, files = walk(img)
    w = sys.stdout.write
    w("# Dateiliste der CD (generiert)\n\n")
    w("Erzeugt mit `tools/inventory/bs_inventory.py`. Nicht von Hand bearbeiten.\n\n")
    w("- Image: %d Byte, %s\n" % (img.size, "Raw 2352 B/Sektor, Mode %d" % img.mode if img.raw else "2048 B/Sektor"))
    w("- Volume-ID: `%s`, System-ID: `%s`, Volumegröße: %d Sektoren\n" % (
        pvd[40:72].decode("ascii").strip(), pvd[8:40].decode("ascii").strip(), struct.unpack("<I", pvd[80:84])[0]))
    w("- Dateien: %d, Summe: %d Byte\n\n" % (len(files), sum(f["size"] for f in files)))

    w("| Pfad | Größe | Datum | LBA | Endung | Magic (8 B) | vermuteter Typ | gehört zu |\n")
    w("|---|---:|---|---:|---|---|---|---|\n")
    stats = Counter()
    for f in sorted(files, key=lambda f: f["raw"]):
        p = f["raw"].decode("cp437")
        h = img.read(f["lba"], min(f["size"], 32)) if f["size"] else b""
        ext = p.rsplit(".", 1)[1] if "." in p.rsplit("/", 1)[-1] else ""
        t = guess(p, h, f["size"])
        o = owner(p)
        stats[(o, t)] += 1
        name = p if all(c < 128 for c in f["raw"]) else "%s (roh: `%s`)" % (p, f["raw"].rsplit(b"/", 1)[-1].hex(" "))
        w("| %s | %d | %s | %d | %s | `%s` | %s | %s |\n" % (
            name, f["size"], f["date"], f["lba"], ext, h[:8].hex(" "), t, o))
    w("\n## Zusammenfassung nach Zugehörigkeit und Typ\n\n| gehört zu | Typ | Anzahl |\n|---|---|---:|\n")
    for (o, t), n in sorted(stats.items()):
        w("| %s | %s | %d |\n" % (o, t, n))


if __name__ == "__main__":
    main()
