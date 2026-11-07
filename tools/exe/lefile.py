"""Gemeinsamer Parser für LE-Dateien (MZ-Stub + Linear Executable, DOS/4GW).

Wird von le_info.py (Statistik) und le2elf.py (Umwandlung nach ELF) benutzt.
Nur Python-Standardbibliothek.

Umgesetzt nach der LE/LX-Formatbeschreibung (IBM "LX format", Watcom-Doku), geprüft an
DEMO.EXE (s. docs/executable.md). Unterstützt:
  - Objekttabelle, Object Page Map (LE: 3-Byte-Seitennummer, höchstwertiges Byte zuerst),
    Seitentypen 0 (normal) und 3 (Nullseite). Iterierte/ungültige Seiten -> Fehler.
  - Fixup Page Table + Fixup Record Table, nur interne Referenzen (Imports -> Fehler).
  - Source-Listen (Source-Typ-Bit 0x20): ein Record gilt für mehrere Source-Offsets.
  - Source-Offsets sind vorzeichenbehaftet (int16): ein Fixup, das über eine Seitengrenze
    reicht, steht in beiden Seiten (einmal mit Offset nahe 0x1000, einmal negativ). Die
    Funktion fixup_sites() fasst solche Doppel-Einträge zu einer Stelle zusammen.
"""
import struct
from collections import namedtuple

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

# Source-Typ (untere 4 Bit) -> (Name, Breite des Felds in Byte)
SRC_TYPES = {0x0: ("byte", 1), 0x2: ("sel16", 2), 0x3: ("far16:16", 4), 0x5: ("off16", 2),
             0x6: ("far16:32", 6), 0x7: ("off32", 4), 0x8: ("rel32", 4)}

LEObject = namedtuple("LEObject", "index base vsize flags first_page num_pages")
# Ein Fixup-Record-Eintrag, je Source-Offset einer (Listen werden aufgefächert)
LEFixup = namedtuple("LEFixup", "page src_type src_flags flags src_off obj tobj toff")


class LEFile:
    def __init__(self, path):
        self.path = path
        self.d = d = open(path, "rb").read()
        if d[:2] != b"MZ":
            raise ValueError("kein MZ-Header")
        self.lfanew = L = struct.unpack_from("<I", d, 0x3C)[0]
        if d[L:L + 2] != b"LE":
            raise ValueError("keine LE-Signatur bei 0x%X" % L)
        self.h = h = {}
        for off, name, fmt in LE_FIELDS:
            h[name] = struct.unpack_from("<" + fmt, d, L + off)[0]
        self.objects = []
        for i in range(h["num_objects"]):
            vsize, base, flags, pmi, npages, _ = struct.unpack_from(
                "<6I", d, L + h["object_table_off"] + i * 24)
            self.objects.append(LEObject(i + 1, base, vsize, flags, pmi, npages))
        self._fixups = None

    # --- Seiten und Objektinhalte -------------------------------------------------
    def page_entry(self, logical_page):
        """(physische Seitennummer, Typ) aus der Object Page Map, logical_page 1-basiert."""
        o = self.lfanew + self.h["object_pagemap_off"] + 4 * (logical_page - 1)
        b = self.d[o:o + 4]
        return (b[0] << 16) | (b[1] << 8) | b[2], b[3]

    def page_data(self, logical_page):
        num, typ = self.page_entry(logical_page)
        ps = self.h["page_size"]
        if typ == 3:
            return b"\0" * ps
        if typ != 0:
            raise NotImplementedError("Seitentyp %d (Seite %d)" % (typ, logical_page))
        size = self.h["last_page_bytes"] if num == self.h["num_pages"] else ps
        off = self.h["data_pages_off_file"] + (num - 1) * ps
        return self.d[off:off + size]

    def object_file_data(self, obj):
        """Bytes eines Objekts, wie sie in der Datei stehen (ohne BSS-Anteil), auf vsize gekürzt.
        Lücken zwischen kurzen Seiten werden mit Nullen gefüllt."""
        ps = self.h["page_size"]
        out = bytearray()
        for i in range(obj.num_pages):
            pd = self.page_data(obj.first_page + i)
            if i < obj.num_pages - 1:
                pd = pd.ljust(ps, b"\0")
            out += pd
        return bytes(out[:obj.vsize])

    def object_of_page(self, logical_page):
        for o in self.objects:
            if o.first_page <= logical_page < o.first_page + o.num_pages:
                return o
        raise ValueError("Seite %d gehört zu keinem Objekt" % logical_page)

    # --- Fixups ---------------------------------------------------------------------
    def fixups(self):
        """Alle Fixup-Einträge (je Source-Offset ein LEFixup, Listen aufgefächert)."""
        if self._fixups is not None:
            return self._fixups
        d, h = self.d, self.h
        fpt = self.lfanew + h["fixup_page_table_off"]
        frt = self.lfanew + h["fixup_record_table_off"]
        pages = struct.unpack_from("<%dI" % (h["num_pages"] + 1), d, fpt)
        out = []
        for i in range(h["num_pages"]):
            obj = self.object_of_page(i + 1).index
            p, end = frt + pages[i], frt + pages[i + 1]
            while p < end:
                src, flg = d[p], d[p + 1]
                p += 2
                if src & 0x20:          # Source-Liste: Anzahl jetzt, Offsets am Ende
                    nsrc = d[p]; p += 1
                    offs = None
                else:
                    offs = [struct.unpack_from("<h", d, p)[0]]; p += 2
                kind = flg & 3
                if kind != 0:
                    raise NotImplementedError("Fixup-Zieltyp %d (nur intern unterstützt), Seite %d"
                                              % (kind, i + 1))
                if flg & 0x40:
                    tobj = struct.unpack_from("<H", d, p)[0]; p += 2
                else:
                    tobj = d[p]; p += 1
                if (src & 0xF) == 2:     # Selektor: kein Zieloffset
                    toff = None
                elif flg & 0x10:
                    toff = struct.unpack_from("<I", d, p)[0]; p += 4
                else:
                    toff = struct.unpack_from("<H", d, p)[0]; p += 2
                if flg & 0x04:
                    raise NotImplementedError("additive Fixups bei internen Referenzen")
                if offs is None:
                    offs = list(struct.unpack_from("<%dh" % nsrc, d, p)); p += 2 * nsrc
                for so in offs:
                    out.append(LEFixup(i + 1, src & 0xF, src & 0xF0, flg, so, obj, tobj, toff))
            if p != end:
                raise ValueError("Fixup-Records von Seite %d überlaufen (0x%X != 0x%X)" % (i + 1, p, end))
        self._fixups = out
        return out

    def fixup_sites(self):
        """Fixups als eindeutige Stellen: dict (obj, Offset im Objekt) -> (LEFixup, Anzahl Records).
        Doppel-Einträge an Seitengrenzen müssen dasselbe Ziel haben (wird geprüft)."""
        ps = self.h["page_size"]
        sites = {}
        for f in self.fixups():
            o = self.objects[f.obj - 1]
            off = (f.page - o.first_page) * ps + f.src_off
            key = (f.obj, off)
            if key in sites:
                g, n = sites[key]
                if (g.src_type, g.tobj, g.toff) != (f.src_type, f.tobj, f.toff):
                    raise ValueError("widersprüchliche Fixups an obj%d+0x%X" % key)
                sites[key] = (g, n + 1)
            else:
                sites[key] = (f, 1)
        return sites
