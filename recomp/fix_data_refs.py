#!/usr/bin/env python3
"""Biegt Verweise auf Daten hinter ersetzten Befehlen um.

Ersatzbefehle mit Platzhalter {DATA:loc_A-loc_B} (instruction_replacements.sci) decken einen
Befehl samt den Daten dahinter ab, z. B. iretd + Zähler. SR adressiert Daten in diesem Bereich
relativ zum ersetzten Befehl: "(loc_S + (k))". Nach dem Ersatz steht dort aber neuer Code, die
Daten liegen ab loc_A. Dieses Script ersetzt deshalb in seg*.inc jedes "(loc_S + (k))" mit
A <= S+k < B durch "(loc_A + (S+k-A))".

Aufruf: fix_data_refs.py <instruction_replacements.sci> <Verzeichnis mit seg*.inc>
"""
import glob
import os
import re
import sys

REPL = re.compile(r'^loc_([0-9A-Fa-f]+),\d+,.*\{DATA:loc_([0-9A-Fa-f]+)-loc_([0-9A-Fa-f]+)\}')
REF = re.compile(r'\(loc_([0-9A-Fa-f]+) \+ \((\d+)\)\)')


def main():
    sci, outdir = sys.argv[1], sys.argv[2]
    ranges = {}
    with open(sci, encoding='utf-8') as f:
        for line in f:
            m = REPL.match(line.strip())
            if m:
                s, a, b = (int(x, 16) for x in m.groups())
                ranges[s] = (a, b)
    total = 0

    def fix(m):
        nonlocal total
        s, k = int(m.group(1), 16), int(m.group(2))
        if s not in ranges:
            return m.group(0)
        a, b = ranges[s]
        t = s + k
        if not a <= t < b:
            return m.group(0)
        total += 1
        return f'(loc_{a:X} + ({t - a}))'

    for path in sorted(glob.glob(os.path.join(outdir, 'seg*.inc'))):
        with open(path, encoding='utf-8') as f:
            text = f.read()
        new = REF.sub(fix, text)
        if new != text:
            with open(path, 'w', encoding='utf-8') as f:
                f.write(new)
    print(f'fix_data_refs: {total} Verweise umgebogen')


if __name__ == '__main__':
    main()
