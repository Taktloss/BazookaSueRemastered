#!/usr/bin/env python3
"""Parser für den Grafik-Container `DAT` von Bazooka Sue (Black Box Engine).

Format: docs/formats/dat.md. `DAT` hat kein eigenes Inhaltsverzeichnis. Die Skripte in `CODE`
laden Ressourcen mit LOADRAW (Opcode 0x10, Operanden u32 Offset, u32 Länge, u16 Handle; Handler
0x14E70). Dieses Tool baut daraus das Verzeichnis, prüft, dass die Einträge `DAT` lückenlos und
ohne Überlappung belegen, und dekodiert jeden Eintrag vollständig nach seinem Typ.

Aufruf:
  python3 tools/formats/bs_dat.py list   <DAT> [--code CODE] [-v]   Übersicht je Typ (-v: jeder Eintrag)
  python3 tools/formats/bs_dat.py check  <DAT> [--code CODE]        ganze Datei prüfen, Exit 1 bei Fehler
  python3 tools/formats/bs_dat.py export <DAT> <Nr|0xOffset> <aus.ppm> [--code CODE]
          [--frame N] [--pal Nr|0xOffset[@Start] ...] [--pal-auto] [--pal-grau]
  python3 tools/formats/bs_dat.py info   <DAT> <Nr|0xOffset> [--code CODE]

<Nr> ist die laufende Nummer im Verzeichnis (Spalte "Nr" in `list -v`), 0xOffset der Dateioffset.
`--code` fehlt: `CODE` im Verzeichnis von `DAT`. Nur Python-Standardbibliothek. Liest Spieldaten,
schreibt nur die mit `export` ausdrücklich genannte Datei (nicht ins Repo legen).
"""
import collections
import hashlib
import os
import struct
import sys

# ---------------------------------------------------------------------------------------------
# Verzeichnis aus CODE

CODE_HDR = 0x20
CODE_TRAILER = b"Compiled with Scr v"
OP_LOADRAW = 0x10


class FormatError(Exception):
    pass


def code_records(code):
    """Records von CODE: Kopf 0x20 Byte (u32 Länge, ..., Name bei +0x0A), dann Rumpf."""
    off, out = 0, []
    while off < len(code):
        if code.startswith(CODE_TRAILER, off):
            break
        if off + CODE_HDR > len(code):
            raise FormatError("CODE: Rest bei 0x%X ist kein Record-Kopf" % off)
        size = struct.unpack_from("<I", code, off)[0]
        name = code[off + 10:off + 18].decode("cp437").rstrip(" ")
        body = off + CODE_HDR
        if body + size > len(code):
            raise FormatError("CODE: Record %r reicht über das Dateiende" % name)
        out.append((name, body, size))
        off = body + size
    return out


def code_dat_size(code):
    """CODE-Kopfrecord +0x12: erwartete Größe von DAT (Engine 0x12AA8 vergleicht mit filelength)."""
    return struct.unpack_from("<I", code, 0x12)[0]


def code_handle_count(code):
    """CODE-Kopfrecord +0x16: Anzahl Handles (LOADRAW 0x14EB4 prüft Handle < [0x92512])."""
    return struct.unpack_from("<H", code, 0x16)[0]


def build_index(code, dat_size):
    """Sucht LOADRAW-Muster in allen Skripten und legt daraus die lückenlose Kette über DAT.

    Die Suche ist bytebasiert (ohne Disassembler). Fehltreffer fallen heraus, weil nur Einträge
    zählen, deren Ende genau auf den Anfang eines anderen Eintrags oder auf das Dateiende fällt.
    Gibt (Liste[(off, size)], refs{(off,size): [(skript, handle, pc)]}) zurück.
    """
    cand = collections.defaultdict(list)
    for name, body, size in code_records(code):
        end = body + size
        i = code.find(bytes([OP_LOADRAW]), body, end)
        while 0 <= i and i + 11 <= end:
            off, ln, h = struct.unpack_from("<IIH", code, i + 1)
            if 0 < ln and off + ln <= dat_size:
                cand[(off, ln)].append((name, h, i - body))
            i = code.find(bytes([OP_LOADRAW]), i + 1, end)
    by_start = collections.defaultdict(set)
    for off, ln in cand:
        by_start[off].add(ln)
    starts = set(by_start) | {dat_size}
    chain, pos = [], 0
    while pos < dat_size:
        nxt = [ln for ln in by_start.get(pos, ()) if pos + ln in starts]
        if len(nxt) != 1:
            raise FormatError("Verzeichnis: bei Offset 0x%X %s" % (
                pos, "kein LOADRAW-Eintrag" if not nxt else "mehrdeutig %r" % sorted(nxt)))
        chain.append((pos, nxt[0]))
        pos += nxt[0]
    refs = {k: cand[k] for k in chain}
    return chain, refs


# Folgebefehle, die ein Handle als Raumbild/Maske verwenden (für die Rolle; heuristisch):
# COPY_VIRTUAL 0x08, SET_EBENE 0x1D, SET_MAUS_AREA 0x20, SET_SIZE 0x22 (je <op> <u16 handle>).
ROLE_OPS = {0x08: "pic", 0x1D: "lev", 0x20: "mau", 0x22: "siz"}
ROLE_KINDS = {"RAW": ("pic", "lev", "mau", "siz"), "PCX": ("lev", "mau", "siz")}


def guess_roles(code, refs, kinds):
    """Rolle je RAW-/PCX-Eintrag: erstes Muster <op> <u16 handle> nach dem LOADRAW im selben
    Skript. Bytesuche ohne Disassembler, daher nur Vermutung; nur zum Typ passende Rollen."""
    recs = {name: (body, size) for name, body, size in code_records(code)}
    roles = {}
    for key, lst in refs.items():
        allowed = ROLE_KINDS.get(kinds.get(key), ())
        found = collections.Counter()
        for name, h, pc in lst:
            body, size = recs[name]
            hb = struct.pack("<H", h)
            best = None
            for op, role in ROLE_OPS.items():
                if role not in allowed:
                    continue
                j = code.find(bytes([op]) + hb, body + pc + 11, body + size)
                if j >= 0 and (best is None or j < best[0]):
                    best = (j, role)
            if best:
                found[best[1]] += 1
        roles[key] = found.most_common(1)[0][0] if found else ""
    return roles


# ---------------------------------------------------------------------------------------------
# Typen

RW_ROW = {0: 4, 1: 8, 2: 4, 3: 6}  # Bytes je Zeileneintrag (0x158CC/0x158E0, 0x1BF00)


def rw_rows(b, base, t, h):
    """Zeilentabelle eines RW-Bilds (Kopf bei base). Liefert (y, daten_off, x, länge, transp)."""
    out = []
    step = RW_ROW[t]
    for y in range(h):
        e = base + 16 + y * step
        if t == 0:  # 0x13299 / 0x27853
            o, x, ln = struct.unpack_from("<HBB", b, e)
            f, o = o >> 15, (o & 0x7FFF) + e
        elif t == 1:  # 0x132E0 / 0x2789A
            o, x, ln = struct.unpack_from("<IHH", b, e)
            f, o = o >> 31, (o & 0x7FFFFFFF) + e
        elif t == 2:  # 0x1333F / 0x278E2
            v = struct.unpack_from("<I", b, e)[0]
            f, x, ln, o = v >> 31, (v >> 25) & 0x3F, (v >> 17) & 0xFF, (v & 0x1FFFF) + e
        else:  # 0x13388 / 0x2792A: u16 x (Bit 15 = transp.), u32 Länge<<20 | Offset ab e+2
            s, v = struct.unpack_from("<HI", b, e)
            f, x, ln, o = s >> 15, s & 0x0FFF, v >> 20, (v & 0xFFFFF) + e + 2
        out.append((y, o, x, ln, f))
    return out


class Res:
    """Ein dekodierter Eintrag. kind: Typname; info: Kurzbeschreibung; extra: Überhang in Byte."""

    def __init__(self, kind, info, extra=0, frames=None, notes=None):
        self.kind, self.info, self.extra = kind, info, extra
        self.frames = frames or []  # für Bilder: [(w, h, getpixel-Funktion bzw. Zeilen)]
        self.notes = notes or []


def parse_rw(b):
    if len(b) < 16:
        raise FormatError("RW: kürzer als Kopf")
    t, a, h = struct.unpack_from("<HHH", b, 2)
    heads = []
    if t == 4:
        n = a
        if n == 0 or any(b[6:16]):
            raise FormatError("RW4: Anzahl 0 oder Kopfbytes 6..15 nicht 0")
        p = 16
        for i in range(n):
            if b[p:p + 2] != b"RW":
                raise FormatError("RW4: Teilbild %d bei +0x%X ohne 'RW'" % (i, p))
            ft, w, fh = struct.unpack_from("<HHH", b, p + 2)
            if ft not in RW_ROW:
                raise FormatError("RW4: Teilbild %d Typ %d" % (i, ft))
            heads.append((p, ft, w, fh))
            p += 16 + fh * RW_ROW[ft]
            if p > len(b):
                raise FormatError("RW4: Zeilentabellen reichen über das Ende")
    elif t in RW_ROW:
        heads.append((0, t, a, h))
        p = 16 + h * RW_ROW[t]
        if p > len(b):
            raise FormatError("RW%d: Zeilentabelle reicht über das Ende" % t)
    else:
        raise FormatError("RW: unbekannter Typ %d" % t)
    hdr_end = p
    spans = []
    frames = []
    for base, ft, w, fh in heads:
        if b[base + 12:base + 16] != b"\0\0\0\0":
            raise FormatError("RW: Kopfbytes 12..15 nicht 0 bei +0x%X" % base)
        rows = rw_rows(b, base, ft, fh)
        for y, o, x, ln, f in rows:
            if ln == 0:
                continue
            if o < hdr_end or o + ln > len(b):
                raise FormatError("RW: Zeile %d (Bild +0x%X) zeigt außerhalb der Pixeldaten" % (y, base))
            if x + ln > w:
                raise FormatError("RW: Zeile %d (Bild +0x%X) breiter als das Bild" % (y, base))
            spans.append((o, o + ln))
        ax, ay = struct.unpack_from("<hh", b, base + 8)
        frames.append((w, fh, ("rw", base, ft, rows), (ax, ay)))
    # Pixeldaten müssen von den Zeilen lückenlos bis genau zum Ende belegt sein
    spans.sort()
    pos = hdr_end
    for s, e in spans:
        if s > pos:
            raise FormatError("RW: %d Byte Pixeldaten ab +0x%X von keiner Zeile benutzt" % (s - pos, pos))
        pos = max(pos, e)
    if pos != len(b):
        raise FormatError("RW: %d Byte nach den Pixeldaten" % (len(b) - pos))
    kind = "RW%d" % t
    sub = collections.Counter(ft for _, ft, _, _ in heads)
    info = ("%d Bilder (%s)" % (len(heads), ", ".join("%d× Typ %d" % (v, k) for k, v in sorted(sub.items())))
            if t == 4 else "%d×%d" % (heads[0][2], heads[0][3]))
    return Res(kind, info, frames=frames)


def parse_raw(b):
    x0, y0, w, h, ax, ay, cnt = struct.unpack_from("<HHHHhhI", b, 0)
    if x0 or y0:
        raise FormatError("RAW: Kopf +0/+2 nicht 0")
    need = 16 + w * h
    if w == 0 or h == 0 or need > len(b):
        raise FormatError("RAW: %d×%d passt nicht in %d Byte" % (w, h, len(b)))
    extra = len(b) - need
    # Beobachtet: Überhang ist entweder 0, 0x4000 oder 0x4000 + w (Müll aus dem Erzeugerprogramm).
    # Jede andere Länge spricht für eine falsche Größe im Kopf.
    if extra not in (0, 0x4000, 0x4000 + w):
        raise FormatError("RAW: %d×%d lässt %d Byte übrig (erlaubt 0, 0x4000, 0x4000+w)" % (w, h, extra))
    r = Res("RAW", "%d×%d" % (w, h), extra=extra, frames=[(w, h, ("raw", 16), (ax, ay))])
    if extra:
        r.notes.append("Überhang %d Byte nach w·h (von der Engine nicht gelesen)" % extra)
    return r


def parse_pcx(b):
    if len(b) < 128 + 769:
        raise FormatError("PCX: zu kurz")
    man, ver, enc, bpp = b[0], b[1], b[2], b[3]
    x0, y0, x1, y1 = struct.unpack_from("<4H", b, 4)
    planes, bpl = b[0x41], struct.unpack_from("<H", b, 0x42)[0]
    # Engine 0x1DC70: Byte0 = 0x0A, Version >= 5, 8 Bit, 1 Ebene; Kodierung 1 (sonst Fehler 0x1DDF7)
    if man != 10 or ver < 5 or bpp != 8 or planes != 1 or enc != 1:
        raise FormatError("PCX: Kopf %r nicht 0A 05 01 08 / 1 Ebene" % (b[:4].hex(),))
    w, h = x1 - x0 + 1, y1 - y0 + 1
    if bpl < w:
        raise FormatError("PCX: Zeilenlänge %d < Breite %d" % (bpl, w))
    need, got, p = bpl * h, 0, 128
    end = len(b) - 769
    while got < need:
        if p >= end:
            raise FormatError("PCX: RLE-Daten enden vor dem Bild")
        c = b[p]
        p += 1
        if c >= 0xC0:
            got += c & 0x3F
            p += 1
        else:
            got += 1
    if got != need:
        raise FormatError("PCX: Lauf über das Bildende hinaus (%d > %d)" % (got, need))
    if p != end or b[end] != 0x0C:
        raise FormatError("PCX: nach den Bilddaten folgt keine Palette 0x0C+768 (Rest %d)" % (len(b) - p))
    return Res("PCX", "%d×%d" % (w, h), frames=[(w, h, ("pcx", bpl), (0, 0))])


def parse_pal(b):
    n = struct.unpack_from("<H", b, 0)[0]
    if n == 0 or 2 + 3 * n > len(b):
        raise FormatError("PAL: %d Einträge passen nicht in %d Byte" % (n, len(b)))
    extra = len(b) - 2 - 3 * n
    if extra % 3:
        raise FormatError("PAL: Länge %d nicht 2 + 3·k" % len(b))
    if max(b[2:]) > 63:
        raise FormatError("PAL: Wert > 63 (VGA-DAC 6 Bit)")
    r = Res("PAL", "%d Farben" % n, extra=extra)
    if extra:
        r.notes.append("%d weitere Farben hinter der Anzahl (COPY_PAL kopiert nur %d)" % (extra // 3, n))
    return r


def parse_font(b):
    size, typ, first, h, a, c, stride = struct.unpack_from("<7I", b, 0)
    if size != len(b) or typ != 1 or first >= 256:
        raise FormatError("FNT: Kopf (Länge %d, Typ %d, erstes Zeichen %d)" % (size, typ, first))
    n = 256 - first
    need = 0x1C + 8 * n + h * stride
    if need != len(b):
        raise FormatError("FNT: berechnet %d Byte, vorhanden %d" % (need, len(b)))
    tab = 0x1C
    for i in range(n):
        cw, cx = struct.unpack_from("<HH", b, tab + 4 * i)
        if cx + cw > stride:
            raise FormatError("FNT: Zeichen %d liegt außerhalb der Bitmap" % (first + i))
    bm = 0x1C + 8 * n
    return Res("FNT", "Höhe %d, Bitmap %d×%d, ab Zeichen %d" % (h, stride, h, first),
               frames=[(stride, h, ("raw", bm), (0, 0))])


def parse_flc(b):
    size, magic, frames, w, h, depth = struct.unpack_from("<IHHHHH", b, 0)
    if size != len(b) or magic != 0xAF12 or depth != 8:
        raise FormatError("FLC: Kopf (Länge %d, Magic %04X, Tiefe %d)" % (size, magic, depth))
    p, nframes = 128, 0
    while p < len(b):
        if p + 6 > len(b):
            raise FormatError("FLC: Chunkkopf über das Ende")
        cs, typ = struct.unpack_from("<IH", b, p)
        if cs < 6 or p + cs > len(b):
            raise FormatError("FLC: Chunk bei +0x%X Länge %d" % (p, cs))
        if typ == 0xF1FA:
            nsub = struct.unpack_from("<H", b, p + 6)[0]
            q = p + 16
            for _ in range(nsub):
                ss, st = struct.unpack_from("<IH", b, q)
                if ss < 6 or q + ss > p + cs:
                    raise FormatError("FLC: Teilchunk bei +0x%X" % q)
                q += ss
            if q != p + cs:
                raise FormatError("FLC: Frame bei +0x%X nicht voll belegt" % p)
            nframes += 1
        elif typ != 0xF100:
            raise FormatError("FLC: unbekannter Chunk %04X" % typ)
        p += cs
    if nframes != frames + 1:
        raise FormatError("FLC: %d Frames statt %d+1 (Ringframe)" % (nframes, frames))
    return Res("FLC", "%d×%d, %d Frames" % (w, h, frames), frames=[(w, h, ("flc",), (0, 0))])


def classify(b):
    """Typ allein aus dem Inhalt (die Engine kennt den Typ aus dem Befehl, der das Handle nutzt)."""
    if b[:2] == b"RW":
        return parse_rw
    if len(b) >= 6 and b[4:6] == b"\x12\xaf":
        return parse_flc
    if len(b) >= 4 and b[:4] == b"\x0a\x05\x01\x08":
        return parse_pcx
    if len(b) >= 8 and struct.unpack_from("<I", b, 4)[0] == 1 and struct.unpack_from("<I", b, 0)[0] == len(b):
        return parse_font
    if len(b) >= 16 and b[:4] == b"\0\0\0\0":
        return parse_raw
    if len(b) >= 5:
        return parse_pal
    raise FormatError("unbekannter Typ")


def parse(b):
    return classify(b)(b)


# ---------------------------------------------------------------------------------------------
# Bilder (nur für export)

def frame_pixels(b, fr):
    """Gibt (w, h, bytearray) mit Farbindex je Pixel zurück; 0 = durchsichtig bei RW."""
    w, h, src, _ = fr
    if src[0] == "raw":
        o = src[1]
        return w, h, bytearray(b[o:o + w * h])
    if src[0] == "pcx":
        bpl = src[1]
        out, p = bytearray(), 128
        while len(out) < bpl * h:
            c = b[p]
            p += 1
            if c >= 0xC0:
                out += bytes([b[p]]) * (c & 0x3F)
                p += 1
            else:
                out.append(c)
        img = bytearray()
        for y in range(h):
            img += out[y * bpl:y * bpl + w]
        return w, h, img
    if src[0] == "rw":
        _, base, ft, rows = src
        img = bytearray(w * h)
        for y, o, x, ln, f in rows:
            img[y * w + x:y * w + x + ln] = b[o:o + ln]
        return w, h, img
    if src[0] == "flc":
        return flc_first_frame(b)[:3]
    raise FormatError("nicht exportierbar")


def flc_first_frame(b):
    """Erstes Bild eines FLC (COLOR_256, BYTE_RUN, BLACK, COPY). Gibt (w, h, Pixel, Palette 8 Bit)."""
    _, _, _, w, h, _ = struct.unpack_from("<IHHHHH", b, 0)
    img = bytearray(w * h)
    pal = bytearray(768)
    p = 128
    while p < len(b):
        cs, typ = struct.unpack_from("<IH", b, p)
        if typ == 0xF1FA:
            nsub = struct.unpack_from("<H", b, p + 6)[0]
            q = p + 16
            for _ in range(nsub):
                ss, st = struct.unpack_from("<IH", b, q)
                d = q + 6
                if st == 4:  # COLOR_256, 8 Bit je Kanal
                    np_ = struct.unpack_from("<H", b, d)[0]
                    d += 2
                    idx = 0
                    for _ in range(np_):
                        idx += b[d]
                        cnt = b[d + 1] or 256
                        d += 2
                        pal[idx * 3:(idx + cnt) * 3] = b[d:d + cnt * 3]
                        d += cnt * 3
                        idx += cnt
                elif st == 15:  # BRUN
                    for y in range(h):
                        d += 1
                        x = 0
                        while x < w:
                            c = struct.unpack_from("b", b, d)[0]
                            d += 1
                            if c >= 0:
                                img[y * w + x:y * w + x + c] = bytes([b[d]]) * c
                                d += 1
                                x += c
                            else:
                                img[y * w + x:y * w + x - c] = b[d:d - c]
                                d -= c
                                x -= c
                elif st == 16:  # COPY
                    img[:] = b[d:d + w * h]
                elif st == 13:  # BLACK
                    img[:] = bytes(w * h)
                q += ss
            return w, h, img, pal
        p += cs
    return w, h, img, pal


def write_ppm(path, w, h, img, pal, scale6=True):
    out = bytearray()
    for v in img:
        r, g, bb = pal[v * 3:v * 3 + 3]
        if scale6:
            r, g, bb = (r * 255 + 31) // 63, (g * 255 + 31) // 63, (bb * 255 + 31) // 63
        out += bytes((r, g, bb))
    with open(path, "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (w, h))
        f.write(out)


# ---------------------------------------------------------------------------------------------
# CLI

class Ctx:
    def __init__(self, dat_path, code_path):
        self.dat_path = dat_path
        self.dat_size = os.path.getsize(dat_path)
        code_path = code_path or os.path.join(os.path.dirname(os.path.abspath(dat_path)), "CODE")
        with open(code_path, "rb") as f:
            self.code = f.read()
        self.chain, self.refs = build_index(self.code, self.dat_size)
        self.f = open(dat_path, "rb")

    def read(self, i):
        off, ln = self.chain[i]
        self.f.seek(off)
        b = self.f.read(ln)
        if len(b) != ln:
            raise FormatError("DAT zu kurz")
        return b

    def lookup(self, s):
        if s.lower().startswith("0x"):
            off = int(s, 16)
            for i, (o, _) in enumerate(self.chain):
                if o == off:
                    return i
            raise SystemExit("kein Eintrag beginnt bei %s" % s)
        i = int(s)
        if not 0 <= i < len(self.chain):
            raise SystemExit("Nummer außerhalb 0..%d" % (len(self.chain) - 1))
        return i


def opt(args, name, default=None, many=False):
    vals = []
    while name in args:
        k = args.index(name)
        vals.append(args[k + 1])
        del args[k:k + 2]
    if many:
        return vals
    return vals[-1] if vals else default


def flag(args, name):
    if name in args:
        args.remove(name)
        return True
    return False


def cmd_check(ctx):
    errors = 0
    per = collections.Counter()
    nbytes = collections.Counter()
    extra = collections.Counter()
    covered = 0
    for i, (off, ln) in enumerate(ctx.chain):
        try:
            r = parse(ctx.read(i))
        except (FormatError, struct.error, IndexError) as e:
            print("FEHLER Nr %d @0x%08X (%d Byte): %s" % (i, off, ln, e))
            errors += 1
            continue
        per[r.kind] += 1
        nbytes[r.kind] += ln
        extra[r.kind] += r.extra
        covered += ln
    print("DAT %s: %d Byte, %d Einträge aus %d LOADRAW-Verweisen in CODE" % (
        ctx.dat_path, ctx.dat_size, len(ctx.chain), sum(len(v) for v in ctx.refs.values())))
    exp = code_dat_size(ctx.code)
    print("Größe laut CODE-Kopf (+0x12): %d -> %s" % (exp, "stimmt" if exp == ctx.dat_size else "ABWEICHUNG"))
    if exp != ctx.dat_size:
        errors += 1
    nh = code_handle_count(ctx.code)
    bad = sorted({h for v in ctx.refs.values() for _, h, _ in v if h >= nh})
    print("Handles laut CODE-Kopf (+0x16): %d -> %s" % (nh, "alle kleiner" if not bad else "ZU GROSS: %r" % bad[:8]))
    errors += len(bad)
    for k in sorted(per):
        print("  %-4s %5d Einträge %11d Byte%s" % (
            k, per[k], nbytes[k], ("  (davon %d Byte Überhang)" % extra[k]) if extra[k] else ""))
    print("belegt und dekodiert: %d von %d Byte, Fehler: %d" % (covered, ctx.dat_size, errors))
    return 1 if errors or covered != ctx.dat_size else 0


def cmd_list(ctx, verbose):
    per = collections.defaultdict(list)
    parsed = []
    seen = collections.Counter()
    for i, (off, ln) in enumerate(ctx.chain):
        b = ctx.read(i)
        try:
            r = parse(b)
        except FormatError as e:
            r = Res("??", str(e))
        parsed.append(r)
        seen[(r.kind, hashlib.md5(b).digest())] += 1
        per[r.kind].append((i, off, ln))
    roles = {}
    if verbose:
        kinds = {key: parsed[i].kind for i, key in enumerate(ctx.chain)}
        roles = guess_roles(ctx.code, ctx.refs, kinds)
        print("%5s %-10s %8s %-4s %-5s %-36s %s" % ("Nr", "Offset", "Byte", "Typ", "Rolle", "Inhalt", "Skript"))
    for i, (off, ln) in enumerate(ctx.chain):
        r = parsed[i]
        if verbose:
            rf = ctx.refs[(off, ln)]
            scripts = sorted({n for n, _, _ in rf})
            print("%5d 0x%08X %8d %-4s %-5s %-36s %s%s" % (
                i, off, ln, r.kind, roles.get((off, ln), ""), r.info,
                ",".join(scripts[:4]) + ("…" if len(scripts) > 4 else ""),
                ("  [" + "; ".join(r.notes) + "]") if r.notes else ""))
    if verbose:
        print()
    print("%-4s %6s %12s %9s %9s %10s" % ("Typ", "Anzahl", "Byte", "min", "max", "verschieden"))
    for k in sorted(per):
        sizes = [ln for _, _, ln in per[k]]
        uniq = sum(1 for (kk, _) in seen if kk == k)
        print("%-4s %6d %12d %9d %9d %10d" % (k, len(sizes), sum(sizes), min(sizes), max(sizes), uniq))
    print("gesamt %d Einträge, %d mit verschiedenem Inhalt" % (len(ctx.chain), len(seen)))
    return 0


def palette_from(ctx, specs, auto_idx, gray):
    pal = bytearray(768)
    if gray or (not specs and auto_idx is None):
        for i in range(256):
            pal[i * 3:i * 3 + 3] = bytes([i * 63 // 255] * 3)
        return pal
    todo = []
    if auto_idx is not None:
        # COPY_PAL (07 <u16 handle> <u8 start>) im selben Skript, mit den dort geladenen Paletten
        off, ln = ctx.chain[auto_idx]
        name = ctx.refs[(off, ln)][0][0]
        recs = {n: (bo, sz) for n, bo, sz in code_records(ctx.code)}
        body, size = recs[name]
        handles = {}
        for key, lst in ctx.refs.items():
            for n, h, pc in lst:
                if n == name:
                    handles.setdefault(h, []).append((pc, key))
        # Je LOADRAW einer Palette nur das erste passende Muster danach (Bytesuche, spätere
        # Treffer sind oft Operanden anderer Befehle).
        for h, lst in handles.items():
            hb = struct.pack("<H", h)
            for pc, key in sorted(lst):
                if classify(ctx_read_key(ctx, key)) is not parse_pal:
                    continue
                j = ctx.code.find(b"\x07" + hb, body + pc + 11, body + size)
                if j >= 0:
                    todo.append((j, key, ctx.code[j + 3]))
        todo = [(key, start) for _, key, start in sorted(todo)]
    for s in specs:
        ref, _, start = s.partition("@")
        i = ctx.lookup(ref)
        todo.append((ctx.chain[i], int(start or "0", 0)))
    for key, start in todo:
        b = ctx_read_key(ctx, key)
        n = min(struct.unpack_from("<H", b, 0)[0], 256 - start)
        pal[start * 3:(start + n) * 3] = b[2:2 + n * 3]
    return pal


def ctx_read_key(ctx, key):
    ctx.f.seek(key[0])
    return ctx.f.read(key[1])


def cmd_export(ctx, ref, out, args):
    i = ctx.lookup(ref)
    b = ctx.read(i)
    r = parse(b)
    if not r.frames:
        raise SystemExit("Eintrag %d (%s) ist kein Bild" % (i, r.kind))
    fsel = opt(args, "--frame")
    pals = opt(args, "--pal", many=True)
    auto = flag(args, "--pal-auto")
    gray = flag(args, "--pal-grau")
    if r.kind == "FLC":
        w, h, img, pal8 = flc_first_frame(b)
        write_ppm(out, w, h, img, pal8, scale6=False)
        print("%s: FLC erstes Bild %d×%d" % (out, w, h))
        return 0
    pal = palette_from(ctx, pals, i if auto else None, gray)
    frames = r.frames if fsel is None else [r.frames[int(fsel)]]
    imgs = [frame_pixels(b, fr) for fr in frames]
    # Blatt: Bilder nebeneinander, 1 Pixel Abstand
    W = sum(w for w, _, _ in imgs) + len(imgs) - 1
    H = max(h for _, h, _ in imgs)
    sheet = bytearray(W * H)
    x = 0
    for w, h, img in imgs:
        for y in range(h):
            sheet[y * W + x:y * W + x + w] = img[y * w:(y + 1) * w]
        x += w + 1
    write_ppm(out, W, H, sheet, pal)
    print("%s: %s %s, %d Bild(er), %d×%d" % (out, r.kind, r.info, len(imgs), W, H))
    return 0


def cmd_info(ctx, ref):
    i = ctx.lookup(ref)
    off, ln = ctx.chain[i]
    b = ctx.read(i)
    r = parse(b)
    print("Nr %d, Offset 0x%08X, %d Byte, Typ %s: %s" % (i, off, ln, r.kind, r.info))
    for n in r.notes:
        print("  " + n)
    for k, fr in enumerate(r.frames[:200]):
        print("  Bild %d: %d×%d, Ankerpunkt %r" % (k, fr[0], fr[1], fr[3]))
    for n, h, pc in ctx.refs[(off, ln)]:
        print("  LOADRAW in Skript %-8s bei +0x%05X, Handle 0x%04X" % (n, pc, h))
    return 0


def main(argv):
    args = list(argv[1:])
    if len(args) < 2 or args[0] not in ("list", "check", "export", "info"):
        print(__doc__)
        return 2
    code = opt(args, "--code")
    verbose = flag(args, "-v")
    cmd, dat = args[0], args[1]
    try:
        ctx = Ctx(dat, code)
    except FormatError as e:
        print("FEHLER: %s" % e)
        return 1
    if cmd == "check":
        return cmd_check(ctx)
    if cmd == "list":
        return cmd_list(ctx, verbose)
    if cmd == "info":
        return cmd_info(ctx, args[2])
    if cmd == "export":
        if len(args) < 4:
            print(__doc__)
            return 2
        return cmd_export(ctx, args[2], args[3], args[4:])
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
