#!/usr/bin/env python3
"""Wandelt eine LE-EXE (DOS/4GW, Watcom) in ein ELF32-i386 (ET_EXEC) für Ghidra/objdump um.

  - Jedes LE-Objekt wird ein PT_LOAD-Segment an seiner Basisadresse, mit Sektion
    (.text/.text16/.data + .bss für den Rest bis vsize). Objekt-Namen werden aus den Flags
    abgeleitet: ausführbar + BIG -> .text, ausführbar ohne BIG -> .text16 (16-Bit-Code),
    sonst .data.
  - Alle internen Fixups werden vorab angewandt (wie der DOS/4GW-Loader bei Flat-Modell):
      off32  : Objektbasis + Zieloffset
      rel32  : Ziel - (Stelle + 4)
      off16  : Zieloffset (16 Bit)
      far16:16 / far16:32 : nur der Offsetanteil, der Selektor bleibt unverändert
      sel16  : NICHT angewandt (im Flat-ELF bedeutungslos), nur in der JSON markiert
  - Einsprungpunkt = Basis(eip_object) + eip.
  - Begleitdatei <out>.fixups.json: alle Fixup-Stellen mit Ziel und Rohwert (vor dem
    Patchen) für tools/exe/ghidra/LEFixups.java.

Aufruf:
    python3 tools/exe/le2elf.py ~/dumps/BazookaSue_extracted/DEMO.EXE ~/dumps/BazookaSue_re/DEMO.elf

Die Ausgaben enthalten den Programmcode und gehören NICHT ins Repo.
"""
import hashlib
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lefile import LEFile, SRC_TYPES  # noqa: E402

PAGE = 0x1000
PF_X, PF_W, PF_R = 1, 2, 4
SHF_WRITE, SHF_ALLOC, SHF_EXEC = 1, 2, 4
SHT_PROGBITS, SHT_STRTAB, SHT_NOBITS = 1, 3, 8


def section_name(o):
    if o.flags & 0x4:
        return ".text" if o.flags & 0x2000 else ".text16"
    return ".data"


def build_images(le):
    """Objektinhalte (bytearray, Länge vsize) mit angewandten Fixups + Liste der Stellen."""
    imgs = {}
    filesz = {}
    for o in le.objects:
        fd = le.object_file_data(o)
        filesz[o.index] = len(fd)
        imgs[o.index] = bytearray(fd.ljust(o.vsize, b"\0"))
    sites = []
    for (obj, off), (f, nrec) in sorted(le.fixup_sites().items()):
        o = le.objects[obj - 1]
        t = le.objects[f.tobj - 1]
        name, width = SRC_TYPES.get(f.src_type, (None, 0))
        if name is None:
            raise NotImplementedError("Source-Typ 0x%X bei obj%d+0x%X" % (f.src_type, obj, off))
        img = imgs[obj]
        if off < 0 or off + width > len(img):
            raise ValueError("Fixup obj%d+0x%X liegt außerhalb des Objekts" % (obj, off))
        raw = int.from_bytes(img[off:off + width], "little")
        target = None if f.toff is None else t.base + f.toff
        site = o.base + off
        applied = True
        if name == "off32":
            img[off:off + 4] = struct.pack("<I", target & 0xFFFFFFFF)
        elif name == "rel32":
            img[off:off + 4] = struct.pack("<I", (target - (site + 4)) & 0xFFFFFFFF)
        elif name == "off16":
            img[off:off + 2] = struct.pack("<H", f.toff & 0xFFFF)
        elif name == "far16:16":
            img[off:off + 2] = struct.pack("<H", f.toff & 0xFFFF)
        elif name == "far16:32":
            img[off:off + 4] = struct.pack("<I", target & 0xFFFFFFFF)
        else:  # sel16, byte: nicht sinnvoll im Flat-Modell
            applied = False
        sites.append({
            "site": site, "obj": obj, "off": off, "type": name, "tobj": f.tobj, "toff": f.toff,
            "target": target, "raw": raw, "applied": applied, "records": nrec,
            "page": f.page, "src_off": f.src_off,
        })
    mark_tables(sites, le)
    return imgs, filesz, sites


def mark_tables(sites, le, min_run=3):
    """Markiert Läufe von >= min_run off32-Stellen im Codeobjekt mit Abstand 4 (Sprung-
    tabellen, von Watcom in den Code gelegt). Heuristik [V]: wird von LEFixups.java genutzt,
    um dort Zeigerdaten statt Code anzulegen."""
    code = {o.index for o in le.objects if o.flags & 0x4}
    run = []

    def flush():
        if len(run) >= min_run:
            for s in run:
                s["table"] = True
    for s in sites:
        s["table"] = False
        if s["obj"] in code and s["type"] == "off32":
            if run and s["site"] == run[-1]["site"] + 4 and s["obj"] == run[-1]["obj"]:
                run.append(s)
                continue
            flush()
            run = [s]
        else:
            flush()
            run = []
    flush()


def write_elf(path, le, imgs, filesz):
    objs = le.objects
    entry = objs[le.h["eip_object"] - 1].base + le.h["eip"]
    nph = len(objs)
    ehsize, phsize, shsize = 52, 32, 40
    # Segmentdaten ab der ersten Seitengrenze hinter den Headern, je Objekt seitenausgerichtet
    off = PAGE
    layout = []
    for o in objs:
        layout.append(off)
        off += (filesz[o.index] + PAGE - 1) // PAGE * PAGE
    # Sektionen
    secs = []  # (name, type, flags, addr, offset, size)
    for o, fo in zip(objs, layout):
        nm = section_name(o)
        fl = SHF_ALLOC | (SHF_EXEC if o.flags & 0x4 else 0) | (SHF_WRITE if o.flags & 0x2 else 0)
        secs.append((nm, SHT_PROGBITS, fl, o.base, fo, filesz[o.index]))
        if o.vsize > filesz[o.index]:
            secs.append((".bss" if nm == ".data" else nm + ".bss", SHT_NOBITS, fl,
                         o.base + filesz[o.index], fo + filesz[o.index], o.vsize - filesz[o.index]))
    shstr = b"\0"
    name_off = []
    for s in secs + [(".shstrtab",)]:
        name_off.append(len(shstr))
        shstr += s[0].encode() + b"\0"
    shstr_off = off
    shoff = (shstr_off + len(shstr) + 3) & ~3
    nsh = 1 + len(secs) + 1

    out = bytearray()
    out += b"\x7fELF" + bytes([1, 1, 1, 0]) + b"\0" * 8          # ELFCLASS32, LSB, V1, SYSV
    out += struct.pack("<HHIIIIIHHHHHH", 2, 3, 1, entry, ehsize, shoff, 0,
                       ehsize, phsize, nph, shsize, nsh, nsh - 1)
    for o, fo in zip(objs, layout):
        fl = (PF_R if o.flags & 0x1 else 0) | (PF_W if o.flags & 0x2 else 0) | (PF_X if o.flags & 0x4 else 0)
        out += struct.pack("<8I", 1, fo, o.base, o.base, filesz[o.index], o.vsize, fl, PAGE)
    for o, fo in zip(objs, layout):
        out += b"\0" * (fo - len(out))
        out += imgs[o.index][:filesz[o.index]]
    out += b"\0" * (shstr_off - len(out))
    out += shstr
    out += b"\0" * (shoff - len(out))
    out += b"\0" * shsize                                         # SHN_UNDEF
    for (nm, typ, fl, addr, fo, size), no in zip(secs, name_off):
        out += struct.pack("<10I", no, typ, fl, addr, fo, size, 0, 0, 16 if fl & SHF_EXEC else 4, 0)
    out += struct.pack("<10I", name_off[-1], SHT_STRTAB, 0, 0, shstr_off, len(shstr), 0, 0, 1, 0)
    with open(path, "wb") as fh:
        fh.write(out)
    return entry, secs


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1], sys.argv[2]
    le = LEFile(src)
    imgs, filesz, sites = build_images(le)
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    entry, secs = write_elf(dst, le, imgs, filesz)
    meta = {
        "source": os.path.basename(src),
        "source_sha256": hashlib.sha256(le.d).hexdigest(),
        "elf": os.path.basename(dst),
        "entry": entry,
        "objects": [{"index": o.index, "base": o.base, "vsize": o.vsize, "flags": o.flags,
                     "filesz": filesz[o.index], "section": section_name(o)} for o in le.objects],
        "fixup_records": len(le.fixups()),
        "fixups": sites,
    }
    with open(dst + ".fixups.json", "w") as fh:
        json.dump(meta, fh, indent=0)
    from collections import Counter
    print("ELF       : %s (Einsprung 0x%08X)" % (dst, entry))
    for nm, typ, fl, addr, fo, size in secs:
        print("  %-10s addr=0x%08X size=0x%06X%s" % (nm, addr, size, " (NOBITS)" if typ == SHT_NOBITS else ""))
    print("Fixups    : %d Einträge, %d Stellen, angewandt %d, nur markiert %d" % (
        len(le.fixups()), len(sites), sum(s["applied"] for s in sites), sum(not s["applied"] for s in sites)))
    print("  nach Typ:", dict(Counter(s["type"] for s in sites)))
    print("  über Seitengrenzen (2 Records):", sum(s["records"] > 1 for s in sites))
    print("  Sprungtabellen-Stellen im Code [V]:", sum(s["table"] for s in sites))
    print("JSON      : %s.fixups.json" % dst)


if __name__ == "__main__":
    main()
