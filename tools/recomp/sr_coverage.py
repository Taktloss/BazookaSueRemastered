#!/usr/bin/env python3
"""Misst, welche Ghidra-Funktionen SR als Code übersetzt hat.

Grundlage: SR schreibt den Codeabschnitt nach seg01.inc. Eine Sprungmarke "loc_X:", auf die ein
Befehl folgt, gilt als übersetzter Code; folgt "db"/"dd", hat SR die Stelle als Daten behandelt.
Verglichen wird mit der Funktionsliste aus Ghidra (functions.tsv, tools/exe/ghidra/import_demo.sh).

Aufruf: sr_coverage.py [build/recomp/seg01.inc] [~/dumps/BazookaSue_re/functions.tsv] [--fehlend]
Ausgabe: nur Zahlen und Adressen.
"""
import collections
import os
import re
import sys

BOUNDS = [(0x293C0, "Engine"), (0x2E397, "Setup"), (0x54ED2, "Bibl"), (0x60947, "Runtime")]
LABEL = re.compile(r"^loc_([0-9A-F]+):")
DATA = re.compile(r"^\s*(db|dd|dw|align|times|resb)\b")


def region(a):
    for b, n in BOUNDS:
        if a < b:
            return n
    return "sonst"


def code_labels(path):
    lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
    code = set()
    for i, l in enumerate(lines):
        m = LABEL.match(l)
        if not m:
            continue
        j = i + 1
        while j < len(lines) and LABEL.match(lines[j]):
            j += 1
        if j < len(lines) and not DATA.match(lines[j]):
            code.add(int(m.group(1), 16))
    return code


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    seg = args[0] if args else "build/recomp/seg01.inc"
    ftsv = os.path.expanduser(args[1] if len(args) > 1 else "~/dumps/BazookaSue_re/functions.tsv")
    code = code_labels(seg)
    tot, ok, miss = collections.Counter(), collections.Counter(), []
    for l in open(ftsv, encoding="utf-8").read().splitlines()[1:]:
        a = int(l.split("\t")[0], 16)
        if not 0x10000 <= a < 0x60947:
            continue
        r = region(a)
        tot[r] += 1
        if a in code:
            ok[r] += 1
        else:
            miss.append(a)
    print("Ghidra-Funktionen als Code übersetzt: " +
          ", ".join("%s %d/%d" % (r, ok[r], tot[r]) for _, r in BOUNDS) +
          ", gesamt %d/%d" % (sum(ok.values()), sum(tot.values())))
    print("SR-Codemarken insgesamt: %d" % len(code))
    if "--fehlend" in sys.argv:
        for a in miss:
            print("fehlt 0x%05X %s" % (a, region(a)))


if __name__ == "__main__":
    main()
