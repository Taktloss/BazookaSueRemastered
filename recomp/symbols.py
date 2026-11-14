"""Erzeugt aus dem Rekompilat (DEMO.o, ELF64) die Verknüpfung mit dem Port, ohne den Code selbst.

Der Port enthält das Rekompilat nicht: Es entsteht beim Nutzer aus dessen DEMO.EXE (Einrichtung,
src/platform/game_code.cpp) und wird beim Start an die feste Adresse kBase geladen. Weil SR und
NASM bei derselben EXE dasselbe Objekt erzeugen, stehen die Adressen der Symbole schon beim Bauen
fest. Dieses Script legt sie nach derselben Regel wie der Lader fest:
  - Abschnitte mit SHF_ALLOC in der Reihenfolge der Abschnittstabelle, jeder auf 4 KiB ausgerichtet,
    der erste bei kBase.

Ausgabe:
  <rsp>  Antwortdatei für den Linker: --defsym=<Symbol>=<Adresse> für jedes globale Symbol
  <cpp>  Tabellen für den Lader: Importe (Symbole des Ports, die das Rekompilat braucht) und Exporte
         (Name, erwartete Adresse) zur Prüfung, dass das erzeugte Objekt passt.
In beiden Dateien stehen nur Namen und Zahlen, kein Code aus der EXE.

Aufruf: symbols.py <DEMO.o> <rsp> <cpp>
"""
import struct
import sys

BASE = 0x20000000  # muss zu kBase in src/platform/game_code.cpp passen
SHF_ALLOC = 2


def main():
    obj, rsp, cpp = sys.argv[1:4]
    d = open(obj, "rb").read()
    if d[:4] != b"\x7fELF" or d[4] != 2:
        sys.exit("symbols.py: kein ELF64-Objekt")
    shoff, = struct.unpack_from("<Q", d, 0x28)
    shentsize, shnum = struct.unpack_from("<HH", d, 0x3A)
    secs = [struct.unpack_from("<IIQQQQIIQQ", d, shoff + i * shentsize) for i in range(shnum)]
    addr, cur = {}, BASE
    for i, s in enumerate(secs):
        if s[2] & SHF_ALLOC:
            cur = (cur + 0xFFF) & ~0xFFF
            addr[i] = cur
            cur += s[5]
    end = cur
    exports, imports = [], set()
    for s in secs:
        if s[1] != 2:  # SHT_SYMTAB
            continue
        strtab = secs[s[6]]
        for k in range(1, s[5] // 24):
            name_off, info, _, shndx, value, _ = struct.unpack_from("<IBBHQQ", d, s[4] + k * 24)
            if info >> 4 != 1:  # nur STB_GLOBAL
                continue
            o = strtab[4] + name_off
            name = d[o:d.index(b"\0", o)].decode()
            if shndx == 0:
                imports.add(name)
            elif shndx in addr:
                exports.append((name, addr[shndx] + value))
            elif shndx == 0xFFF1:  # SHN_ABS
                exports.append((name, value))
    exports.sort()
    with open(rsp, "w") as f:
        for n, a in exports:
            f.write("--defsym=%s=0x%X\n" % (n, a))
    with open(cpp, "w") as f:
        f.write("// Erzeugt von recomp/symbols.py, nicht bearbeiten.\n#include \"platform/game_code_table.h\"\n\n")
        for n in sorted(imports):
            f.write('extern "C" char %s[];\n' % n)
        f.write("\nnamespace bs::game_code {\nconst Symbol kImports[] = {\n")
        for n in sorted(imports):
            f.write('    {"%s", reinterpret_cast<uintptr_t>(%s)},\n' % (n, n))
        f.write("};\nconst Symbol kExports[] = {\n")
        for n, a in exports:
            f.write('    {"%s", 0x%X},\n' % (n, a))
        f.write("};\nconst size_t kNumImports = sizeof kImports / sizeof kImports[0];\n")
        f.write("const size_t kNumExports = sizeof kExports / sizeof kExports[0];\n")
        f.write("const uintptr_t kEnd = 0x%X;\n}  // namespace bs::game_code\n" % end)


if __name__ == "__main__":
    main()
