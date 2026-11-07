#!/usr/bin/env python3
"""Ordnet die Fixup-Ziele, die SR nicht selbst einordnet, als Code oder Daten ein.

SR legt für Fixups von Code nach Code nur dann eine Einsprungstelle an, wenn sie aus einer
Sprungtabelle stammen (benachbarte Fixups) oder in fixup_interpret_as_code.sci stehen. Alle übrigen
Ziele listet SR mit --list_invalid_code_fixups auf. Dieses Script ordnet sie ein. Gezählt werden die
Fixup-*Stellen*, die auf ein Ziel zeigen:

  Daten: Mindestens eine Stelle ist ein Speicheroperand ([X], ds:X; "lea" zählt nicht), oder das Ziel ist laut Ghidra
         kein Befehlsanfang.
  Code:  Alle Stellen sind Direktwerte (mov r, X / push X / mov [m], X / cmp r, X ...), und das Ziel
         ist laut Ghidra ein Befehlsanfang.
  unklar: alles andere. Diese Fälle muss man von Hand ansehen.

Eingaben: DEMO.elf + DEMO.elf.fixups.json (le2elf.py), insns.tsv (Ghidra: Adresse, Mnemonic, Text;
lokales Hilfsscript), invalid_fixups.txt (SR).
Ausgabe: fixup_interpret_as_code.sci und fixup_do_not_interpret_as_code.sci (nur Adressen) sowie
eine Übersicht auf stdout. Die Belege (Befehlstexte) gehen in eine lokale Datei, nicht ins Repo.

Aufruf: classify_fixups.py <DEMO.elf> <insns.tsv> <invalid_fixups.txt> <ausgabeverz> [beleg.txt]
"""
import bisect
import collections
import json
import os
import re
import subprocess
import sys


def main():
    elf, insns, invalid, outdir = sys.argv[1:5]
    beleg = sys.argv[5] if len(sys.argv) > 5 else None
    fx = json.load(open(elf + ".fixups.json"))["fixups"]
    ghidra = {}
    for l in open(insns, encoding="utf-8"):
        p = l.rstrip("\n").split("\t")
        ghidra[int(p[0], 16)] = p[-1]
    targets = {int(l.strip()[4:], 16) for l in open(invalid) if l.startswith("loc_")}

    # Befehle per objdump (für die Lage der Fixup-Stelle im Befehl)
    dis = subprocess.run(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", elf],
                         capture_output=True, text=True).stdout
    ins = {}
    for l in dis.splitlines():
        m = re.match(r"\s+([0-9a-f]+):\s+(.*)", l)
        if m:
            ins[int(m.group(1), 16)] = m.group(2).strip()
    # Ghidra-Befehle haben Vorrang (Flussanalyse, kein lineares Durchlaufen)
    starts = sorted(set(ghidra) | set(ins))

    def insn_at(site):
        i = bisect.bisect_right(starts, site) - 1
        a = starts[i]
        return a, ins.get(a) or ghidra.get(a, "?")

    sites = collections.defaultdict(list)
    for f in fx:
        if f["type"] == "off32" and f["target"] in targets and f["obj"] == 1:
            sites[f["target"]].append(f["site"])

    code, data, unclear = [], [], []
    lines = []
    for t in sorted(targets):
        kinds = []
        for s in sites.get(t, []):
            a, txt = insn_at(s)
            hexs = "0x%x" % t
            # "lea r, ds:X" bildet nur die Adresse -> wie ein Direktwert
            mem = (not txt.startswith("lea ")) and re.search(
                r"\[[^\]]*%s[^\]]*\]|[c-gs]s:%s\b" % (hexs, hexs), txt) is not None
            kinds.append("mem" if mem else "imm")
            lines.append("0x%05X <- 0x%05X %s  [%s]" % (t, a, txt, kinds[-1]))
        is_insn = t in ghidra
        if not kinds:
            unclear.append(t)
        elif "mem" in kinds or not is_insn:
            data.append(t)
        elif all(k == "imm" for k in kinds) and is_insn:
            code.append(t)
        else:
            unclear.append(t)

    os.makedirs(outdir, exist_ok=True)
    with open(os.path.join(outdir, "fixup_interpret_as_code.auto"), "w") as w:
        w.write("".join("loc_%X\n" % t for t in code))
    with open(os.path.join(outdir, "fixup_do_not_interpret_as_code.auto"), "w") as w:
        w.write("".join("loc_%X\n" % t for t in data))
    if beleg:
        open(beleg, "w").write("\n".join(lines) + "\n")
    print("Ziele %d: Code %d, Daten %d, unklar %d" % (len(targets), len(code), len(data), len(unclear)))
    for t in unclear:
        print("unklar 0x%05X" % t)


if __name__ == "__main__":
    main()
