#!/usr/bin/env python3
"""Liest MZ-Stub und LE/LX-Header einer DOS-Extender-EXE und gibt die Strukturen aus.

Nur Metadaten, keine Code-Auszüge. Aufruf:
    python3 tools/exe/le_info.py ~/dumps/BazookaSue_extracted/DEMO.EXE
"""
import struct
import sys

LE_FIELDS = [  # (Offset, Name, Format) relativ zum LE-Header
    (0x02, "byte_order", "B"), (0x03, "word_order", "B"), (0x04, "format_level", "I"),
    (0x08, "cpu", "H"), (0x0A, "os", "H"), (0x0C, "module_version", "I"),
    (0x10, "module_flags", "I"), (0x14, "num_pages", "I"),
    (0x18, "eip_object", "I"), (0x1C, "eip", "I"), (0x20, "esp_object", "I"), (0x24, "esp", "I"),
    (0x28, "page_size", "I"), (0x2C, "last_page_bytes", "I"),
    (0x30, "fixup_section_size", "I"), (0x38, "loader_section_size", "I"),
    (0x40, "object_table_off", "I"), (0x44, "num_objects", "I"), (0x48, "object_pagemap_off", "I"),
    (0x50, "resource_table_off", "I"), (0x54, "num_resources", "I"),
    (0x58, "resident_names_off", "I"), (0x5C, "entry_table_off", "I"),
    (0x68, "fixup_page_table_off", "I"), (0x6C, "fixup_record_table_off", "I"),
    (0x70, "import_module_table_off", "I"), (0x74, "num_import_modules", "I"),
    (0x78, "import_proc_table_off", "I"),
    (0x80, "data_pages_off_file", "I"), (0x84, "num_preload_pages", "I"),
    (0x88, "nonresident_names_off_file", "I"), (0x8C, "nonresident_names_len", "I"),
    (0x94, "auto_data_object", "I"), (0x98, "debug_info_off_file", "I"), (0x9C, "debug_info_len", "I"),
    (0xA8, "heap_size", "I"),
]
OBJ_FLAGS = [(0x1, "R"), (0x2, "W"), (0x4, "X"), (0x8, "RES"), (0x10, "DISC"), (0x20, "SHR"),
             (0x40, "PRELOAD"), (0x80, "INVALID"), (0x2000, "BIG/32"), (0x1000, "ALIAS16")]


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
    fixup_stats(d, lfanew, h)


def fixup_stats(d, L, h):
    """Zählt Fixup-Records nach Quelltyp, Ziel und Zielobjekt (LE-Format)."""
    from collections import Counter
    src_names = {0x0: "byte", 0x2: "sel16", 0x3: "far16:16", 0x5: "off16", 0x6: "far48", 0x7: "off32", 0x8: "rel32"}
    fpt = L + h["fixup_page_table_off"]
    frt = L + h["fixup_record_table_off"]
    pages = [struct.unpack_from("<I", d, fpt + 4 * i)[0] for i in range(h["num_pages"] + 1)]
    cnt, tgt_obj, targets = Counter(), Counter(), set()
    for i in range(h["num_pages"]):
        p, end = frt + pages[i], frt + pages[i + 1]
        while p < end:
            src, flg = d[p], d[p + 1]
            p += 2
            if src & 0x20:
                nsrc = d[p]; p += 1; nofs = nsrc
            else:
                nofs = 1
            p += 2 * (1 if not src & 0x20 else 0)  # einzelner Source-Offset
            kind = flg & 3
            if kind != 0:
                cnt["nicht-intern(%d)" % kind] += 1
                break  # Imports kommen hier nicht vor (0 Import-Module)
            if flg & 0x40:
                obj = struct.unpack_from("<H", d, p)[0]; p += 2
            else:
                obj = d[p]; p += 1
            if (src & 0xF) == 2:
                tofs = None
            elif flg & 0x10:
                tofs = struct.unpack_from("<I", d, p)[0]; p += 4
            else:
                tofs = struct.unpack_from("<H", d, p)[0]; p += 2
            if src & 0x20:
                p += 2 * nofs
            cnt[src_names.get(src & 0xF, hex(src & 0xF))] += nofs
            tgt_obj[obj] += nofs
            if tofs is not None:
                targets.add((obj, tofs))
    print("\nFixups (intern) nach Quelltyp :", dict(cnt))
    print("Fixups nach Zielobjekt        :", dict(tgt_obj))
    print("verschiedene Ziele (obj,ofs)  :", len(targets))
    print("davon in Objekt 1 (Code)      :", sum(1 for o, _ in targets if o == 1))


if __name__ == "__main__":
    main()
