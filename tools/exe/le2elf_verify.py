#!/usr/bin/env python3
"""Prüft ein mit le2elf.py erzeugtes ELF gegen die LE-Rohdaten.

  1. Jedes Byte jedes PT_LOAD-Segments wird mit den Datenseiten der EXE verglichen
     (Dateioffset unabhängig von lefile.py direkt aus dem LE-Header berechnet).
     Abweichungen dürfen nur an Fixup-Stellen aus der JSON auftreten.
  2. An jeder off32-Stelle muss gelten: ELF-Wert = Basis(Zielobjekt) + Rohwert der EXE und
     Rohwert = Zieloffset aus der Fixup-Tabelle (so legt Watcom die Werte ab, s. docs).
  3. Ausgabe einiger Stichproben (Adresse, Rohbytes, gepatchte Bytes).

Aufruf:
    python3 tools/exe/le2elf_verify.py DEMO.EXE DEMO.elf [Anzahl Stichproben]
"""
import json
import random
import struct
import sys


def main():
    exe, elf = sys.argv[1], sys.argv[2]
    nsamples = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    d = open(exe, "rb").read()
    e = open(elf, "rb").read()
    meta = json.load(open(elf + ".fixups.json"))
    L = struct.unpack_from("<I", d, 0x3C)[0]
    page_size, data_off = struct.unpack_from("<I", d, L + 0x28)[0], struct.unpack_from("<I", d, L + 0x80)[0]
    ot = L + struct.unpack_from("<I", d, L + 0x40)[0]
    nobj = struct.unpack_from("<I", d, L + 0x44)[0]
    objs = {}
    for i in range(nobj):
        vsize, base, flags, pmi, npages, _ = struct.unpack_from("<6I", d, ot + 24 * i)
        objs[i + 1] = (base, vsize, pmi)
    # ELF-Programmkopfzeilen
    phoff, = struct.unpack_from("<I", e, 0x1C)
    phnum, = struct.unpack_from("<H", e, 0x2C)
    segs = {}
    for i in range(phnum):
        _t, fo, va, _pa, fsz, msz, _fl, _al = struct.unpack_from("<8I", e, phoff + 32 * i)
        segs[va] = (fo, fsz, msz)
    by_site = {s["site"]: s for s in meta["fixups"]}
    patched = {}
    for s in meta["fixups"]:
        w = {"off32": 4, "rel32": 4, "far16:32": 4, "off16": 2, "far16:16": 2}.get(s["type"], 0)
        if s["applied"]:
            for k in range(w):
                patched[s["site"] + k] = s["site"]
    diff_ok = diff_bad = same = 0
    for idx, (base, vsize, pmi) in objs.items():
        fo, fsz, msz = segs[base]
        assert msz == vsize, "memsz != vsize bei Objekt %d" % idx
        for off in range(fsz):
            # Datenseiten liegen bei DEMO.EXE logisch = physisch hintereinander (in le_info geprüft)
            raw = d[data_off + (pmi - 1) * page_size + off]
            if e[fo + off] == raw:
                same += 1
            elif base + off in patched:
                diff_ok += 1
            else:
                diff_bad += 1
                if diff_bad <= 5:
                    print("ABWEICHUNG ohne Fixup bei 0x%08X" % (base + off))
    bad_val = 0
    for s in meta["fixups"]:
        if s["type"] != "off32":
            continue
        fo, fsz, _ = segs[objs[s["obj"]][0]]
        val, = struct.unpack_from("<I", e, fo + s["off"])
        ro = data_off + (objs[s["obj"]][2] - 1) * page_size + s["off"]
        rawv = int.from_bytes(d[ro:ro + 4], "little")  # letzte Stelle darf über das Dateiende (BSS) reichen
        if val != objs[s["tobj"]][0] + rawv or rawv != s["toff"] or val != s["target"]:
            bad_val += 1
    print("Bytes gleich: %d, abweichend an Fixup-Stellen: %d, abweichend OHNE Fixup: %d" % (same, diff_ok, diff_bad))
    print("off32-Stellen mit falschem Wert: %d von %d" % (bad_val, sum(s["type"] == "off32" for s in meta["fixups"])))
    rnd = random.Random(1997)
    pick = rnd.sample([s for s in meta["fixups"] if s["type"] == "off32"], nsamples)
    pick += [s for s in meta["fixups"] if s["records"] > 1]
    pick += [s for s in meta["fixups"] if s["type"] != "off32"][:2]
    for s in sorted(pick, key=lambda s: s["site"]):
        base, _, pmi = objs[s["obj"]]
        fo = segs[base][0]
        dfo = data_off + (pmi - 1) * page_size + s["off"]
        print("  0x%08X obj%d+0x%05X Datei 0x%05X %-6s roh %s -> ELF %s  Ziel obj%d+%s%s" % (
            s["site"], s["obj"], s["off"], dfo, s["type"], d[dfo:dfo + 4].hex(" "),
            e[fo + s["off"]:fo + s["off"] + 4].hex(" "), s["tobj"],
            "0x%X" % s["toff"] if s["toff"] is not None else "(Selektor)",
            "  (über Seitengrenze, %d Records)" % s["records"] if s["records"] > 1 else ""))
    sys.exit(1 if diff_bad or bad_val else 0)


if __name__ == "__main__":
    main()
