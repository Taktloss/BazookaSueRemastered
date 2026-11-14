"""Prüft, dass ein Auslieferungspaket weder den Spielcode noch Teile der DEMO.EXE enthält.

Sucht 64-Byte-Stücke (alle 1 KiB) aus den geladenen Abschnitten des Rekompilats und aus der EXE in
jeder Datei des Pakets. Nullbereiche, Stücke mit wenigen verschiedenen Bytes und Stücke der
allgemeinen CRC-32-Tabelle (steckt in der EXE wie in NASM) werden übersprungen.

Aufruf: pruefe_paket.py <DEMO.o> <DEMO.EXE> <Paketordner>...
"""
import os
import struct
import sys


def crc_table():
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ 0xEDB88320 if c & 1 else c >> 1
        t.append(c)
    return struct.pack("<256I", *t)


CRC = crc_table()


def chunks(data, step=1024, size=64):
    for k in range(0, len(data) - size, step):
        c = data[k:k + size]
        if len(set(c)) >= 16 and c not in CRC:
            yield c


def code_sections(path):
    d = open(path, "rb").read()
    shoff, = struct.unpack_from("<Q", d, 0x28)
    n, = struct.unpack_from("<H", d, 0x3C)
    for i in range(n):
        s = struct.unpack_from("<IIQQQQIIQQ", d, shoff + i * 64)
        if s[2] & 2 and s[1] != 8:
            yield d[s[4]:s[4] + s[5]]


def main():
    obj, exe, dirs = sys.argv[1], sys.argv[2], sys.argv[3:]
    probes = [c for sec in code_sections(obj) for c in chunks(sec)]
    probes += list(chunks(open(exe, "rb").read()))
    bad = 0
    for top in dirs:
        for root, _, files in os.walk(top):
            for f in files:
                p = os.path.join(root, f)
                data = open(p, "rb").read()
                hits = sum(1 for c in probes if c in data)
                if hits:
                    print("FEHLER: %s enthält %d Stücke aus Spielcode/EXE" % (p, hits))
                    bad += 1
    print("Paketprüfung: %d Stichproben, %s" % (len(probes), "Treffer!" if bad else "keine Treffer"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
