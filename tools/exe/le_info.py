#!/usr/bin/env python3
"""Liest MZ-Stub und LE/LX-Header einer DOS-Extender-EXE und gibt die Strukturen aus.

Nur Metadaten, keine Code-Auszüge. Aufruf:
    python3 tools/exe/le_info.py ~/dumps/BazookaSue_extracted/DEMO.EXE
"""
import struct
import sys

from lefile import LE_FIELDS, OBJ_FLAGS, SRC_TYPES, LEFile


def names_table(d, off):
    out = []
    while d[off]:
        n = d[off]
        out.append((d[off + 1:off + 1 + n].decode("latin1"), struct.unpack("<H", d[off + 1 + n:off + 3 + n])[0]))
        off += n + 3
    return out


def main():
    d = open(sys.argv[1], "rb").read()
    assert d[:2] == b"MZ"
    mz_last, mz_pages = struct.unpack("<HH", d[2:6])
    stub_len = mz_pages * 512 - (512 - mz_last if mz_last else 0)
    lfanew = struct.unpack("<I", d[0x3C:0x40])[0]
    print("Dateigröße        : %d" % len(d))
    print("MZ-Stub (Image)   : %d Byte, e_lfanew = 0x%X" % (stub_len, lfanew))
    sig = d[lfanew:lfanew + 2]
    print("Signatur          : %r" % sig)
    if sig not in (b"LE", b"LX"):
        return
    h = {}
    for off, name, fmt in LE_FIELDS:
        h[name] = struct.unpack_from("<" + fmt, d, lfanew + off)[0]
        print("  %-28s 0x%X (%d)" % (name, h[name], h[name]))
    print("\nObjekte:")
    for i in range(h["num_objects"]):
        vsize, base, flags, pmi, npages, _ = struct.unpack_from("<6I", d, lfanew + h["object_table_off"] + i * 24)
        fl = "|".join(n for b, n in OBJ_FLAGS if flags & b)
        print("  #%d  base=0x%08X vsize=0x%06X (%d) flags=0x%04X %-24s pages %d..%d" % (
            i + 1, base, vsize, vsize, flags, fl, pmi, pmi + npages - 1))
    print("\nResidente Namen  :", names_table(d, lfanew + h["resident_names_off"]))
    if h["nonresident_names_off_file"]:
        print("Nichtresid. Namen:", names_table(d, h["nonresident_names_off_file"]))
    print("Import-Module    : %d" % h["num_import_modules"])
    end_pages = h["data_pages_off_file"] + (h["num_pages"] - 1) * h["page_size"] + h["last_page_bytes"]
    print("\nEnde der Datenseiten : 0x%X, Datei-Ende 0x%X, Rest %d Byte" % (end_pages, len(d), len(d) - end_pages))
    if h["debug_info_len"]:
        print("Debug-Info: Offset 0x%X, Länge %d" % (h["debug_info_off_file"], h["debug_info_len"]))
    tail = d[-16:]
    print("Letzte 16 Byte : %s" % tail.hex(" "))
    fixup_stats(sys.argv[1])


def fixup_stats(path):
    """Zählt Fixups nach Quelltyp, Ziel und Zielobjekt (Parser in lefile.py).
    Gezählt werden eindeutige Stellen; Fixups über Seitengrenzen stehen zweimal in der Tabelle."""
    from collections import Counter
    le = LEFile(path)
    recs = le.fixups()
    sites = le.fixup_sites()
    cnt, tgt_obj, targets = Counter(), Counter(), set()
    for f, _n in sites.values():
        cnt[SRC_TYPES.get(f.src_type, (hex(f.src_type),))[0]] += 1
        tgt_obj[f.tobj] += 1
        if f.toff is not None:
            targets.add((f.tobj, f.toff))
    print("\nFixup-Einträge (Records × Source-Offsets): %d, eindeutige Stellen: %d" % (len(recs), len(sites)))
    print("Fixups (intern) nach Quelltyp :", dict(cnt))
    print("Fixups nach Zielobjekt        :", dict(tgt_obj))
    print("verschiedene Ziele (obj,ofs)  :", len(targets))
    print("davon in Objekt 1 (Code)      :", sum(1 for o, _ in targets if o == 1))


if __name__ == "__main__":
    main()
