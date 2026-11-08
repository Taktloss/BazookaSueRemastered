#!/usr/bin/env python3
"""Parser und Disassembler für den Skript-Container `CODE` von Bazooka Sue (Black Box Engine).

Format und Befehlstabelle: docs/formats/code.md. Operandenlängen stammen aus den Handlern in
DEMO.EXE (Adressen in OPS), nicht aus Laufzeitbeobachtung.

Aufruf:
  python3 tools/formats/bs_code.py list  <CODE>          Records auflisten
  python3 tools/formats/bs_code.py check <CODE> [...]    jeden Record prüfen und jedes Skript
                                                         linear bis zum exakten Ende dekodieren
  python3 tools/formats/bs_code.py dis   <CODE> <Name>   Disassembly nach stdout (nur für den
                                                         Scratchpad, nicht ins Repo legen)
  python3 tools/formats/bs_code.py stats <CODE> [...]    Häufigkeit der Opcodes

Nur Python-Standardbibliothek. Liest Spieldaten, schreibt keine.
"""
import collections
import struct
import sys
import zlib

HEADER_SIZE = 0x20
TRAILER = b"Compiled with Scr v"  # Text am Dateiende ("... (c) Axel Plinge"), kein Record

# Operanden-Kürzel:
#   b  u8        w  u16       d  i32       u  u32
#   v  u16 Variablennummer (Index in das dword-Feld [0xA6844])
#   h  u16 Ressourcen-Handle (Index in [0xA6838])
#   S  u8 Sprite-/Objektnummer (Eintrag 0x46 Byte ab 0xA7310)
#   P  u8 Prozessnummer
#   n  u16 Sample-Slot (0x1D Byte ab 0xA447C)
#   j  u32 Sprungziel relativ zum Skriptanfang
#   o  u32 Offset eines Records in der Datei CODE
#   f  u32 Offset in der Datei DAT
#   l  u32 Länge in Byte
#   z  nullterminierte Zeichenkette (DOS-Codepage)
#   X  Sonderfall, eigener Dekoder
# (Nr): (Name, Operanden, Handler, Stufe des Namens: B = Name aus Fehlermeldung, V = vermutet)
OPS = {
    0x00: ("BREAKPOINT", "", 0x13550, "V"),
    0x01: ("START_PROCESS", "jP", 0x135F0, "V"),
    0x02: ("ADD_VAR", "vd", 0x136E0, "V"),
    0x03: ("MOVE_POINT", "dd", 0x13720, "V"),
    0x04: ("IF_AREA", "bj", 0x13760, "V"),
    0x05: ("IF_OBJECT", "bj", 0x137D0, "V"),
    0x06: ("IF_VAR_EQ", "vdj", 0x13840, "V"),
    0x07: ("COPY_PAL", "hb", 0x138A0, "B"),
    0x08: ("COPY_VIRTUAL", "h", 0x139A0, "B"),
    0x09: ("DEBUG", "X", 0x13BD0, "B"),
    0x0A: ("RETURN", "", 0x14BD0, "V"),
    0x0B: ("SET_FADE_LEVEL", "v", 0x14C50, "V"),
    0x0C: ("FOR", "u", 0x14C80, "V"),
    0x0D: ("GOSUB", "j", 0x14D20, "V"),
    0x0E: ("GOTO", "j", 0x14DA0, "V"),
    0x0F: ("KILL_PROCESS", "P", 0x14DC0, "V"),
    0x10: ("LOADRAW", "flh", 0x14E70, "B"),
    0x11: ("FREE", "h", 0x15200, "B"),
    0x12: ("WAIT_LBUTTON_DOWN", "", 0x15320, "V"),
    0x13: ("WAIT_LBUTTON_UP", "", 0x15390, "V"),
    0x14: ("WAIT_RBUTTON_DOWN", "", 0x15400, "V"),
    0x15: ("WAIT_RBUTTON_UP", "", 0x15470, "V"),
    0x16: ("MOV_SPRITE", "hb", 0x154E0, "B"),
    0x17: ("LOAD_SCRIPT", "o", 0x156E0, "V"),
    0x18: ("NEXT", "", 0x15720, "B"),
    0x19: ("FADE_PAL", "", 0x157B0, "V"),
    0x1A: ("REMAP_PIC", "hb", 0x158F0, "B"),
    0x1B: ("DEL_SPRITE", "S", 0x15CC0, "V"),
    0x1C: ("SET_ACTUAL_SPRITE", "S", 0x15D30, "B"),
    0x1D: ("SET_EBENE", "h", 0x15DA0, "B"),
    0x1E: ("SET_EXAMINE", "hj", 0x15FF0, "B"),
    0x1F: ("SET_FONT", "h", 0x160A0, "B"),
    0x20: ("SET_MAUS_AREA", "h", 0x16180, "B"),
    0x21: ("APPLY_FADE_LEVEL", "", 0x163D0, "V"),
    0x22: ("SET_SIZE", "h", 0x16400, "B"),
    0x23: ("SET_SPRITE", "Shb", 0x166F0, "B"),
    0x24: ("SET_SPRITE_EBENE", "b", 0x168B0, "B"),
    0x25: ("SET_SPRITE_HANDLE", "h", 0x16920, "B"),
    0x26: ("POINT_FROM_SPRITE", "S", 0x16A60, "V"),
    0x27: ("ADD_SUEANIM", "hbb", 0x16C10, "V"),
    0x28: ("SET_TEXT", "z", 0x16CD0, "B"),
    0x29: ("SET_VAR", "dv", 0x16E50, "V"),
    0x2A: ("SET_WALKPOINTS", "j", 0x16E80, "V"),
    0x2B: ("SET_POINT", "dd", 0x16EF0, "V"),
    0x2C: ("SET_POINT2", "dd", 0x16F20, "V"),
    0x2D: ("EXAMINE_MENU", "", 0x16F50, "V"),
    0x2E: ("WAIT", "u", 0x17310, "V"),
    0x2F: ("WAIT_RANDOM", "uu", 0x17350, "V"),
    0x30: ("YIELD", "", 0x16F60, "V"),
    0x31: ("UPDATE_SPRITE", "", 0x173B0, "B"),
    0x32: ("PLAY_ANIM_FILE", "X", 0x17590, "B"),
    0x33: ("COPY_VAR", "vv", 0x17C10, "V"),
    0x34: ("IF_VAR_GT", "vdj", 0x17CA0, "V"),
    0x35: ("BREAK", "", 0x17D00, "B"),
    0x36: ("IF_VAR_LT", "vdj", 0x17D50, "V"),
    0x37: ("MUSIC_START", "", 0x17DB0, "V"),
    0x38: ("MUSIC_STOP", "", 0x17E50, "V"),
    0x39: ("SAMPLE_PLAY", "n", 0x17EF0, "V"),
    0x3A: ("SAMPLE_STOP", "n", 0x184B0, "V"),
    0x3B: ("GET_POINT", "vv", 0x186C0, "V"),
    0x3C: ("GAME_MENU", "", 0x18D30, "V"),
    0x3D: ("SCROLL_TO", "dd", 0x1BAE0, "V"),
    0x3E: ("SCROLL_BY", "dd", 0x1BB70, "V"),
    0x3F: ("MAKE_MASK", "hh", 0x1BC20, "B"),
    0x40: ("POINT_FROM_MOUSE", "", 0x1BFA0, "V"),
    0x41: ("SAMPLE_LOAD", "nz", 0x184F0, "V"),
    0x42: ("SAMPLE_FREE", "n", 0x18680, "V"),
    0x43: ("MUSIC_LOAD", "z", 0x17DD0, "V"),
    0x44: ("MUSIC_UNLOAD", "", 0x17E70, "V"),
    0x45: ("SPRITE_FLAG1_ON", "S", 0x18720, "V"),
    0x46: ("SPRITE_FLAG1_OFF", "S", 0x18750, "V"),
    0x47: ("SET_ANIM_HANDLE", "hh", 0x18780, "B"),
    0x48: ("STEP_ANIM", "hw", 0x18990, "B"),
    0x49: ("SPRITE_FULLRECT_ON", "S", 0x18AF0, "V"),
    0x4A: ("SPRITE_FULLRECT_OFF", "S", 0x18B20, "V"),
    0x4B: ("SUE_ANIM_STEP", "b", 0x18B50, "V"),
    0x4C: ("FADE_PAL_OPT", "", 0x15860, "V"),
    0x4D: ("SET_SPRITE_TEXT", "", 0x16AD0, "B"),
    0x4E: ("WAIT_SAMPLE", "n", 0x16B50, "V"),
    0x4F: ("SAMPLE_LOOP", "n", 0x17FC0, "V"),
    0x50: ("LOAD_STEP_SOUNDS", "z", 0x18560, "V"),
    0x51: ("SAMPLE_PLAY_PV", "nbb", 0x18090, "V"),
    0x52: ("SAMPLE_LOOP_PV", "nbb", 0x18180, "V"),
    0x53: ("SAMPLE_SET_PAN", "nb", 0x18270, "V"),
    0x54: ("SAMPLE_SET_VOL", "nb", 0x182D0, "V"),
    0x55: ("CD_PLAY", "b", 0x18340, "B"),
    0x56: ("CD_STOP", "", 0x183D0, "V"),
    0x57: ("SPEECH_PLAY", "n", 0x183E0, "V"),
    0x58: ("RANDOM", "uv", 0x17C60, "V"),
    0x59: ("MUSIC_DUCK", "", 0x17E90, "V"),
    0x5A: ("MUSIC_RESTORE", "", 0x17ED0, "V"),
}

# DEBUG (0x09): Unterbefehl u8, Handler 0x13BD0. 0x5D/0x5E lesen 4 x u16, alle anderen nichts.
# Andere Werte -> "DEBUG %d in Script wird nicht unterstützt" (Abbruch). Namen vermutet, s. Doku.
DEBUG_SUB = {0x00: ("NOP", ""), 0x02: ("WALK_TO", ""), 0x06: ("TEXT_CLEAR", ""),
             0x07: ("TEXT_SHOW", ""), 0x08: ("SCROLL_FOLLOW", ""), 0x0C: ("NOP_0C", ""),
             0x1A: ("SUE_POS_STORE", ""), 0x5D: ("CLEAR_RECT", "wwww"),
             0x5E: ("SET_VIEW", "wwww"), 0x5F: ("RESET_VIEW", ""), 0x60: ("TESTDUMP", ""),
             0x61: ("INFO", ""), 0x62: ("SHOW_MASK", ""), 0x63: ("SHOW_SIZE", "")}

FIXED = {"b": 1, "S": 1, "P": 1, "w": 2, "v": 2, "h": 2, "n": 2,
         "d": 4, "u": 4, "j": 4, "o": 4, "f": 4, "l": 4}


class Record:
    __slots__ = ("off", "size", "stamp", "flag", "type", "name", "crc", "extra", "data")

    def stamp_str(self):
        d, t = self.stamp >> 16, self.stamp & 0xFFFF
        return "%04d-%02d-%02d %02d:%02d:%02d" % (
            1980 + (d >> 9), (d >> 5) & 15, d & 31, t >> 11, (t >> 5) & 63, (t & 31) * 2)

    def crc_ok(self):
        # 0x28EE0: CRC-32 (Tabelle 0x86958, Polynom 0xEDB88320), Startwert 0, ohne Schluss-XOR.
        # zlib.crc32 rechnet mit ~0 vorher/nachher; das gleicht ~ an beiden Enden aus.
        return (zlib.crc32(self.data, 0xFFFFFFFF) ^ 0xFFFFFFFF) == self.crc


def read_records(blob):
    """Records hintereinander, ab Offset 0, bis Dateiende. Kopf 0x20 Byte (Loader 0x1DFC0)."""
    recs, off = [], 0
    while off < len(blob):
        if blob.startswith(TRAILER, off):
            break  # Abspann des Skript-Compilers, liest die Engine nie
        if off + HEADER_SIZE > len(blob):
            raise ValueError("Rest von %d Byte bei 0x%X ist kein Kopf" % (len(blob) - off, off))
        size, stamp, flag, typ = struct.unpack_from("<IIBB", blob, off)
        r = Record()
        r.off, r.size, r.stamp, r.flag, r.type = off, size, stamp, flag, chr(typ)
        r.name = blob[off + 10:off + 18].decode("cp437").rstrip(" ")
        r.crc = struct.unpack_from("<I", blob, off + 0x12)[0]
        r.extra = blob[off + 0x16:off + 0x20]
        r.data = blob[off + HEADER_SIZE:off + HEADER_SIZE + size]
        if len(r.data) != size:
            raise ValueError("Record %r bei 0x%X: Länge %d reicht über das Dateiende" % (r.name, off, size))
        recs.append(r)
        off += HEADER_SIZE + size
    return recs


class DecodeError(Exception):
    pass


class Insn:
    __slots__ = ("pc", "op", "name", "args", "size")

    def __init__(self, pc, op, name, args, size):
        self.pc, self.op, self.name, self.args, self.size = pc, op, name, args, size


def _rd(data, pc, kind):
    n = FIXED[kind]
    if pc + n > len(data):
        raise DecodeError("Operand '%s' bei 0x%X reicht über das Skriptende" % (kind, pc))
    if n == 1:
        v = data[pc]
    elif n == 2:
        v = struct.unpack_from("<H", data, pc)[0]
    elif kind == "d":
        v = struct.unpack_from("<i", data, pc)[0]
    else:
        v = struct.unpack_from("<I", data, pc)[0]
    return v, pc + n


def _rdz(data, pc):
    e = data.find(b"\0", pc)
    if e < 0:
        raise DecodeError("Zeichenkette bei 0x%X ohne Nullbyte" % pc)
    return data[pc:e].decode("cp437"), e + 1


def _operands(data, pc, spec):
    args = []
    for k in spec:
        if k == "z":
            v, pc = _rdz(data, pc)
        else:
            v, pc = _rd(data, pc, k)
        args.append((k, v))
    return args, pc


def decode_one(data, pc):
    start = pc
    op = data[pc]
    pc += 1
    if op not in OPS:
        raise DecodeError("Unbekannter Opcode 0x%02X bei 0x%X" % (op, start))
    name, spec, _, _ = OPS[op]
    if op == 0x09:
        sub, pc = _rd(data, pc, "b")
        if sub not in DEBUG_SUB:
            raise DecodeError("DEBUG-Unterbefehl 0x%02X bei 0x%X unbekannt" % (sub, start))
        sname, sspec = DEBUG_SUB[sub]
        args, pc = _operands(data, pc, sspec)
        return Insn(start, op, "DEBUG." + sname, args, pc - start)
    if op == 0x32:
        # 0x175F0: Flags u8; Bit 0x20 -> u32 Bildzeit (ms); Bit 0x10 -> Dateiname (FLC-Pfad +
        # Name, nullterminiert); sonst Bit 0x02 -> u16 Handle; sonst u32 Offset in DAT.
        flags, pc = _rd(data, pc, "b")
        args = [("b", flags)]
        if flags & 0x20:
            v, pc = _rd(data, pc, "u")
            args.append(("u", v))
        if flags & 0x10:
            v, pc = _rdz(data, pc)
            args.append(("z", v))
        elif flags & 0x02:
            v, pc = _rd(data, pc, "h")
            args.append(("h", v))
        else:
            v, pc = _rd(data, pc, "f")
            args.append(("f", v))
        return Insn(start, op, name, args, pc - start)
    args, pc = _operands(data, pc, spec)
    return Insn(start, op, name, args, pc - start)


class Data:
    """Eingebettete Daten im Skript (keine Befehle)."""
    __slots__ = ("pc", "op", "name", "args", "size", "raw")

    def __init__(self, pc, name, raw, args):
        self.pc, self.op, self.name, self.raw, self.size, self.args = pc, None, name, raw, len(raw), args


def walkpoints(raw):
    """Tabelle von SET_WALKPOINTS (0x16E80, ausgewertet in 0x1BFD0): u16 Anzahl, dann (u16 x, u16 y)."""
    n = struct.unpack_from("<H", raw, 0)[0]
    pts = [struct.unpack_from("<HH", raw, 2 + 4 * i) for i in range((len(raw) - 2) // 4)]
    return n, pts


# Befehle, nach denen der Ablauf nicht beim nächsten Byte weitergeht.
NO_FALLTHROUGH = {0x00, 0x0A, 0x0E, 0x17}


def walkpoint_targets(data):
    """Sucht die Ziele aller erreichbaren SET_WALKPOINTS-Befehle (Ablaufverfolgung ab 0).

    Nur so lassen sich die Tabellen im Code finden, bevor der lineare Durchlauf sie erreicht:
    Der Verweis steht oft erst hinter der Tabelle.
    """
    todo, seen, targets = [0], set(), set()
    while todo:
        pc = todo.pop()
        while 0 <= pc < len(data) and pc not in seen:
            seen.add(pc)
            try:
                ins = decode_one(data, pc)
            except DecodeError:
                break
            for k, v in ins.args:
                if k == "j":
                    if ins.op == 0x2A:
                        targets.add(v)
                    else:
                        todo.append(v)
            if ins.op in NO_FALLTHROUGH:
                break
            pc += ins.size
    return targets


def disassemble(data):
    """Linear vom Anfang bis zum Ende. Fehler, wenn ein Befehl nicht exakt am Ende aufhört.

    Einzige Ausnahme: Der Compiler legt Laufpunkt-Tabellen (Ziel von SET_WALKPOINTS) direkt in
    den Code und springt darüber: GOTO @E; <eine oder mehrere Tabellen>; E: ... Folgt auf ein
    GOTO nach vorn eine solche Tabelle, gilt alles bis E als Daten.
    """
    wp = walkpoint_targets(data)
    pc, out = 0, []
    while pc < len(data):
        ins = decode_one(data, pc)
        out.append(ins)
        pc += ins.size
        if ins.op == 0x0E and pc in wp and ins.args[0][1] > pc:
            end = ins.args[0][1]
            if end > len(data):
                raise DecodeError("Laufpunkt-Tabelle bei 0x%X reicht über das Skriptende" % pc)
            starts = sorted(t for t in wp if pc <= t < end) + [end]
            for a, b in zip(starts, starts[1:]):
                raw = data[a:b]
                n, pts = walkpoints(raw)
                out.append(Data(a, "WALKPOINTS", raw, [("w", n)] + [("p", q) for q in pts]))
            pc = end
    if pc != len(data):
        raise DecodeError("Dekodierung endet bei 0x%X statt 0x%X" % (pc, len(data)))
    return out


def fmt_arg(k, v):
    if k == "z":
        return '"%s"' % v
    if k == "j":
        return "@%05X" % v
    if k in "of":
        return "0x%X" % v
    if k == "v":
        return "var[%d]" % v
    if k == "h":
        return "h%d" % v
    if k == "n":
        return "smp%d" % v
    if k == "S":
        return "spr%d" % v
    if k == "P":
        return "proc%d" % v
    if k == "p":
        return "(%d,%d)" % v
    return str(v)


def load(path):
    return read_records(open(path, "rb").read())


def trailer(path):
    blob = open(path, "rb").read()
    i = blob.rfind(TRAILER)
    return blob[i:].decode("cp437") if i >= 0 else ""


def cmd_list(path):
    recs = load(path)
    print("%-8s %-9s %-4s %8s %-19s %-8s %-3s %s" % ("Offset", "Name", "Typ", "Länge", "Zeit", "CRC", "ok", "Kopf+0x16"))
    for r in recs:
        ok = "-" if r.size == 0 else ("ja" if r.crc_ok() else "NEIN")
        print("%08X %-9s %-4s %8d %-19s %08X %-3s %s" % (r.off, r.name, r.type, r.size, r.stamp_str(), r.crc, ok, r.extra.hex(" ")))
    print("%d Records; Abspann: %r" % (len(recs), trailer(path)))


def check_file(path):
    recs = load(path)
    bad = 0
    nscripts = nbytes = ninsn = 0
    ops = collections.Counter()
    jumps = badjumps = 0
    offsets = {r.off for r in recs}
    badrefs = ndata = 0
    for r in recs:
        if r.size == 0:
            continue
        if not r.crc_ok():
            print("FEHLER %s: CRC" % r.name)
            bad += 1
            continue
        try:
            ins = disassemble(r.data)
        except DecodeError as e:
            print("FEHLER %s: %s" % (r.name, e))
            bad += 1
            continue
        starts = {i.pc for i in ins if i.op is not None}
        tables = {i.pc for i in ins if i.op is None}
        for i in ins:
            if i.op is None:
                ndata += i.size
                continue
            ops[i.op] += 1
            for k, v in i.args:
                if k == "j":
                    jumps += 1
                    if v not in (tables if i.op == 0x2A else starts):
                        badjumps += 1
                        print("WARNUNG %s: Sprungziel @%05X bei %05X liegt nicht auf einem Befehlsanfang" % (r.name, v, i.pc))
                if k == "o" and v not in offsets:
                    badrefs += 1
                    print("WARNUNG %s: LOAD_SCRIPT 0x%X bei %05X ist kein Record" % (r.name, v, i.pc))
        nscripts += 1
        nbytes += r.size
        ninsn += sum(1 for i in ins if i.op is not None)
    print("%s: %d Records, %d Skripte, %d Byte, %d Befehle, %d Sprungziele (%d daneben), "
          "%d Skriptverweise daneben, %d Byte Laufpunkt-Tabellen, %d Fehler" % (
              path, len(recs), nscripts, nbytes, ninsn, jumps, badjumps, badrefs, ndata, bad))
    return bad + badjumps + badrefs, ops


def cmd_check(paths):
    total_bad, ops = 0, collections.Counter()
    for p in paths:
        b, o = check_file(p)
        total_bad += b
        ops += o
    unused = [n for n in OPS if n not in ops]
    print("Opcodes benutzt: %d von %d; nie benutzt: %s" % (len(ops), len(OPS), " ".join("0x%02X" % n for n in unused) or "-"))
    return 1 if total_bad else 0


def cmd_stats(paths):
    ops = collections.Counter()
    for p in paths:
        for r in load(p):
            if r.size:
                for i in disassemble(r.data):
                    if i.op is not None:
                        ops[(i.op, i.name if i.op == 9 else OPS[i.op][0])] += 1
    for (op, name), n in sorted(ops.items()):
        print("0x%02X %-24s %7d" % (op, name, n))


def cmd_dis(path, name):
    for r in load(path):
        if r.name.upper() == name.upper():
            print("; %s  Offset 0x%X  Länge %d  %s" % (r.name, r.off, r.size, r.stamp_str()))
            for i in disassemble(r.data):
                print("%05X  %-22s %s" % (i.pc, i.name, ", ".join(fmt_arg(k, v) for k, v in i.args)))
            return 0
    print("Kein Record %r" % name, file=sys.stderr)
    return 1


def main(argv):
    if len(argv) < 3 or argv[1] not in ("list", "check", "dis", "stats"):
        print(__doc__, file=sys.stderr)
        return 2
    if argv[1] == "list":
        cmd_list(argv[2])
        return 0
    if argv[1] == "check":
        return cmd_check(argv[2:])
    if argv[1] == "stats":
        cmd_stats(argv[2:])
        return 0
    if len(argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    return cmd_dis(argv[2], argv[3])


if __name__ == "__main__":
    sys.exit(main(sys.argv))
