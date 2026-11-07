#!/usr/bin/env python3
"""Prüft die Bereichsgrenzen Engine / Bibliotheken / Watcom-Runtime in DEMO.EXE.

Zwei unabhängige Belege:
1. Strings: Jede Funktion bekommt Kategorien nach den Strings, auf die sie verweist
   (Engine-, Sound- oder Runtime-Texte, Regeln unten). Erwartet wird, dass jede Kategorie
   nur in "ihrem" Bereich vorkommt.
2. Aufrufgraph: Kanten zwischen den Bereichen. Erwartet: Engine -> Bibl/Runtime, Bibl -> Runtime,
   aber kaum Runtime -> Engine (Ausnahme: main) und Bibl -> Engine (Ausnahme: Callbacks).

Eingaben (außerhalb des Repos, erzeugt von tools/exe/ghidra/import_demo.sh und ExportXrefs.java):
  ~/dumps/BazookaSue_re/DEMO.elf, ~/dumps/BazookaSue_re/xrefs.tsv

Aufruf: python3 tools/exe/region_check.py [DEMO.elf] [xrefs.tsv] [--grenzen=0x293C0,0x2E397,0x54ED2]
  Grenzen: Engine | Sound-Setup | Bibl | Runtime (Standard: Stand docs/engine/regions.md).
Ausgabe: nur Zahlen, Adressen und kurze String-Anfänge (max. 40 Zeichen) als Beleg.
"""
import collections
import os
import re
import struct
import sys

CATS = {
    "engine": r"Script|script|SPRITE|LOADRAW|SET_[A-Z]|FLC|Inventory|Save-File|sue\.cfg|Walkpoint|"
              r"Palette|Font|VESA|VideoMode|Screen|MSCDEX|CD-Rom|Track|trace\.log|demo\.log|Black Box",
    "sound": r"Sound Blaster|Select |IRQ|DMA|blaster|ULTRA|ultra|MPU|mpu|Gravis|Soundscape|Monterey|"
             r"SFX|XMS|jvsound|patches|music|voice|Voice|GF1PATCH|SFBANK|FM ",
    "runtime": r"No such file|Argument list|Exec format|Bad file|Not enough memory|Permission denied|"
               r"Floating-point|DOS/4G|ABNORMAL|Stack Overflow|NULL assignment|Domain error|"
               r"real mode selector|file structures|singularity|loss of significance|range error",
}


def load_elf(path):
    d = open(path, "rb").read()
    phoff, = struct.unpack_from("<I", d, 28)
    phentsize, phnum = struct.unpack_from("<HH", d, 42)
    segs = []
    for i in range(phnum):
        p_type, p_off, p_vaddr, _, p_filesz, p_memsz, _, _ = struct.unpack_from("<8I", d, phoff + i * phentsize)
        if p_type == 1:
            segs.append((p_vaddr, d[p_off:p_off + p_filesz]))
    return segs


def cstring(segs, addr):
    for base, data in segs:
        if base <= addr < base + len(data):
            o = addr - base
            e = data.find(b"\0", o, o + 400)
            s = data[o:e if e >= 0 else o + 400]
            if len(s) >= 4 and all(32 <= c < 127 or c >= 0x80 or c in (9, 10, 13) for c in s):
                return s.decode("cp437")
    return None


def main():
    argv = [a for a in sys.argv[1:] if not a.startswith("--")]
    elf = os.path.expanduser(argv[0] if argv else "~/dumps/BazookaSue_re/DEMO.elf")
    xr = os.path.expanduser(argv[1] if len(argv) > 1 else "~/dumps/BazookaSue_re/xrefs.tsv")
    bounds = [0x293C0, 0x2E397, 0x54ED2]
    for a in sys.argv[1:]:
        if a.startswith("--grenzen="):
            bounds = [int(x, 16) for x in a.split("=", 1)[1].split(",")]
    names = ["Engine", "Setup", "Bibl", "Runtime"] if len(bounds) == 3 else ["Engine", "Bibl", "Runtime"]

    def region(a):
        for b, n in zip(bounds, names):
            if a < b:
                return n
        return names[-1]

    segs = load_elf(elf)
    rows = [l.split("\t") for l in open(xr, encoding="utf-8").read().splitlines()[1:]]
    funcs = {int(r[0], 16): r for r in rows}
    cat_by_region = collections.Counter()
    misplaced = []
    func_cats = {}
    for a, r in sorted(funcs.items()):
        cats = set()
        hits = {}
        for x in filter(None, r[3].split(",")):
            s = cstring(segs, int(x, 16))
            if not s:
                continue
            for c, rx in CATS.items():
                if re.search(rx, s):
                    cats.add(c)
                    hits.setdefault(c, s)
        func_cats[a] = cats
        for c in cats:
            cat_by_region[(region(a), c)] += 1
        exp = {"Engine": "engine", "Setup": "sound", "Bibl": "sound", "Runtime": "runtime"}[region(a)]
        for c in cats - {exp}:
            misplaced.append((a, region(a), c, hits[c][:40].replace("\n", " ")))

    print("## String-Kategorien je Bereich (Funktionen)\n")
    print("| Bereich | engine | sound | runtime |\n|---|---:|---:|---:|")
    for reg in names:
        print("| %s | %d | %d | %d |" % (reg, cat_by_region[(reg, "engine")], cat_by_region[(reg, "sound")],
                                       cat_by_region[(reg, "runtime")]))
    print("\n## Funktionen mit Kategorie außerhalb ihres Bereichs (%d)\n" % len(misplaced))
    for a, reg, c, s in misplaced:
        print("- 0x%05X %-7s %-7s %r" % (a, reg, c, s))

    print("\n## Aufrufkanten zwischen Bereichen\n")
    edges = collections.Counter()
    cross = collections.defaultdict(list)
    for a, r in funcs.items():
        for x in filter(None, r[2].split(",")):
            t = int(x, 16)
            if t not in funcs:
                continue
            edges[(region(a), region(t))] += 1
            if names.index(region(a)) > names.index(region(t)) and not (region(a), region(t)) == ("Bibl", "Setup"):
                cross[(region(a), region(t))].append((a, t))
    print("| von \\ nach | " + " | ".join(names) + " |\n|---|" + "---:|" * len(names))
    for s in names:
        print("| %s | " % s + " | ".join(str(edges[(s, t)]) for t in names) + " |")
    for k, v in cross.items():
        print("\n%s -> %s (%d): %s" % (k[0], k[1], len(v), ", ".join("0x%05X->0x%05X" % p for p in v[:15])))

    # Grenzbereiche: letzte/erste Funktionen mit Kategorie um die Grenzen
    print("\n## Kategorien nahe den Grenzen\n")
    for b in bounds:
        near = [a for a in sorted(funcs) if abs(a - b) < 0x3000]
        print("Grenze 0x%05X: " % b + ", ".join("0x%05X:%s" % (a, "/".join(sorted(func_cats[a])) or "-") for a in near))


if __name__ == "__main__":
    main()
