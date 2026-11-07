#!/usr/bin/env python3
"""Füllt Platzhalter in den SR-Steuerdateien aus der DEMO.EXE des Nutzers.

Hintergrund: Ein Eintrag in instruction_replacements.sci lässt SR direkt hinter dem ersetzten Bereich
eine neue Einsprungstelle anlegen. Steht hinter dem Befehl (z. B. iretd) eine Datentabelle, würde SR
diese als Code übersetzen. Deshalb deckt der Ersatz den Befehl *und* die Tabelle ab und gibt die
Tabelle als Daten aus. Die Tabellenbytes stammen aus der EXE und gehören nicht ins Repo. In der .sci
steht nur ein Platzhalter, den dieses Script beim Build ersetzt:

    {DATA:loc_ANFANG-loc_ENDE}   Bytes [ANFANG, ENDE) als "db"/"dd" mit Sprungmarken

Ausgabe je Platzhalter, getrennt durch "|" (SR-Zeilentrenner):
  - "loc_ANFANG:" immer, dazu "loc_X:" an jeder Adresse, auf die ein Fixup zeigt (SR verweist mit diesen Namen darauf);
  - "dd loc_Z" bzw. "dd loc_Z + n" an jeder off32-Fixup-Stelle;
  - sonst "db 0x.., .." (höchstens 16 Byte je Zeile).

Aufruf: expand_sci.py <DEMO.EXE> <eingabe.sci> <ausgabe.sci>
"""
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "exe"))
from lefile import LEFile  # noqa: E402

PH = re.compile(r"\{DATA:loc_([0-9A-Fa-f]+)-loc_([0-9A-Fa-f]+)\}")


def load(exe):
    le = LEFile(exe)
    mem = {}
    for o in le.objects:
        mem[o.base] = le.object_file_data(o)
    targets, sites = set(), {}
    for (obj, off), (f, _) in le.fixup_sites().items():
        if f.toff is None:
            continue
        src = le.objects[obj - 1].base + off
        tgt = le.objects[f.tobj - 1].base + f.toff
        targets.add(tgt)
        if (f.src_type & 0x0F) == 0x07:  # off32
            sites[src] = tgt
    return mem, targets, sites


def byte_at(mem, a):
    for base, data in mem.items():
        if base <= a < base + len(data):
            return data[a - base]
    raise ValueError("Adresse 0x%X außerhalb der Objekte" % a)


def expand(mem, targets, sites, start, end):
    out, run = [], []

    def flush():
        if run:
            out.append("db " + ", ".join("0x%02X" % b for b in run))
            run.clear()

    out.append("loc_%X:" % start)  # Anfangsmarke immer, damit der Ersatz darauf verweisen kann
    a = start
    while a < end:
        if a in targets and a != start:
            flush()
            out.append("loc_%X:" % a)
        if a in sites and a + 4 <= end:
            flush()
            out.append("dd loc_%X" % sites[a])
            a += 4
            continue
        run.append(byte_at(mem, a))
        if len(run) == 16:
            flush()
        a += 1
    flush()
    return "|".join(out)


def main():
    exe, src, dst = sys.argv[1:4]
    mem, targets, sites = load(exe)
    text = open(src, encoding="utf-8").read()
    n = 0

    def rep(m):
        nonlocal n
        n += 1
        return expand(mem, targets, sites, int(m.group(1), 16), int(m.group(2), 16))

    text = PH.sub(rep, text)
    open(dst, "w", encoding="utf-8").write(text)
    if n:
        print("expand_sci: %s, %d Platzhalter gefüllt" % (os.path.basename(src), n))


if __name__ == "__main__":
    main()
