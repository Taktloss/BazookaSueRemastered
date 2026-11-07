#!/usr/bin/env python3
"""Entpackt das Bazooka-Sue-CD-Image codepage-korrekt in ein Verzeichnis.

- Liest das Image direkt (Raw 2352 Mode 1/Mode 2-XA oder 2048), siehe bs_inventory.py.
- Dateinamen sind auf der CD rohe DOS-Codepage-Bytes (Ü=0x9A, Ö=0x99) und werden
  als CP437 nach UTF-8 umgewandelt. Für Ä/Ö/Ü ist CP437 identisch mit CP850.
- Schreibt zusätzlich `_names_cp437.tsv` (UTF-8-Name <TAB> rohe Bytes hex), damit die
  Originalbytes jedes Namens nachvollziehbar bleiben.
- Datei-mtime = Datum aus dem ISO-Verzeichniseintrag.
- Gibt am Ende die Prüfsumme der Gesamtgröße aus und bricht ab, wenn das Ziel nicht leer ist.

Aufruf:
    python3 tools/inventory/bs_extract.py ~/dumps/BazookaSue.img ~/dumps/BazookaSue_extracted
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bs_inventory import Image, walk  # noqa: E402

CHUNK = 2048 * 512


def main():
    src, dst = sys.argv[1], os.path.expanduser(sys.argv[2])
    if os.path.exists(dst) and os.listdir(dst):
        sys.exit("Ziel %s ist nicht leer – Abbruch." % dst)
    img = Image(src)
    _, files = walk(img)
    total = 0
    names = []
    for f in files:
        rel = f["raw"].decode("cp437")
        out = os.path.join(dst, *rel.split("/"))
        os.makedirs(os.path.dirname(out), exist_ok=True)
        lba, left = f["lba"], f["size"]
        with open(out, "wb") as o:
            while left:
                n = min(left, CHUNK)
                o.write(img.read(lba, n))
                lba += n // 2048
                left -= n
        if os.path.getsize(out) != f["size"]:
            sys.exit("Größenfehler bei %s" % rel)
        t = time.mktime(time.strptime(f["date"], "%Y-%m-%d"))
        os.utime(out, (t, t))
        total += f["size"]
        names.append("%s\t%s\n" % (rel, f["raw"].hex()))
    with open(os.path.join(dst, "_names_cp437.tsv"), "w", encoding="utf-8") as o:
        o.write("# utf8_path\traw_iso9660_bytes_hex\n")
        o.writelines(sorted(names))
    print("%d Dateien, %d Byte nach %s" % (len(files), total, dst))


if __name__ == "__main__":
    main()
