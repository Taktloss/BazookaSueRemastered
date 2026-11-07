#!/usr/bin/env python3
"""Fasst in den SR-Ausgabedateien (seg*.inc) gleiche aufeinanderfolgende "db"-Zeilen zu "times n db"
zusammen. Das beschleunigt NASM stark. Gleiche Aufgabe wie compact_source.py der SR-Spiele, hier
neu geschrieben für eine beliebige Anzahl Segmente.

Aufruf: compact_source.py <Verzeichnis mit seg*.inc>
"""
import glob
import os
import sys


def compact(path):
    tmp = path + ".tmp"
    with open(path, encoding="utf-8", errors="surrogateescape") as fin, \
            open(tmp, "w", encoding="utf-8", errors="surrogateescape") as fout:
        rep, n = None, 0

        def flush():
            if n == 0:
                return
            if rep.strip() == "resb 1":
                fout.write("resb %d\n" % n)
            elif n <= 2:
                fout.write(rep * n)
            else:
                fout.write("times %d %s" % (n, rep))

        for line in fin:
            if n and line == rep:
                n += 1
                continue
            flush()
            if line.startswith("db ") or line.strip() == "resb 1":
                rep, n = line, 1
            else:
                rep, n = None, 0
                fout.write(line)
        flush()
    os.replace(tmp, path)


def main():
    for p in sorted(glob.glob(os.path.join(sys.argv[1], "seg*.inc"))):
        compact(p)


if __name__ == "__main__":
    main()
