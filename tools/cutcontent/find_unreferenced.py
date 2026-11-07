#!/usr/bin/env python3
"""Sucht Mediendateien, auf die weder die Skripte (CODE, INTRO/CODE) noch DEMO.EXE verweisen.

Vorgehen (rein textuell, bevor das Bytecode-Format bekannt ist):
- Dateinamen werden per Regex aus CODE, INTRO/CODE und DEMO.EXE gezogen. Vor MIDI-Namen steht
  ein Typbyte (z. B. 'C' in 'CTOWNS2.MID'), deshalb wird über das Namensende abgeglichen.
- Schrittgeräusche baut die Engine dynamisch zusammen: Skript-String 'P<NAME>' + 'A.WAV'/'B.WAV'
  (Belege: CODE enthält z. B. 'PSTEIN2', DEMO.EXE die Strings 'A.WAV', 'B.WAV').
- Sprachdateien heißen <Sprecher><Raum 3><Dialog 2><Zeile 2>.WAV und werden nach Raum und Dialog
  gruppiert.
- Zusätzlich: Zuordnung Skript -> referenzierte WAV-Ordner/FLC/MID.

Grenzen: Ein Verweis im Klartext beweist nicht, dass die Stelle im Spiel erreichbar ist. Ein
fehlender Verweis ist ein starkes Indiz, aber kein Beweis (z. B. bei Namen, die zur Laufzeit
erzeugt werden). Ob ein Verweis erreichbar ist, klärt erst Phase 2 (Bytecode).

Aufruf: python3 tools/cutcontent/find_unreferenced.py ~/dumps/BazookaSue_extracted
"""
import collections
import os
import re
import struct
import sys

NAME_RE = rb"[\x21-\x7e\x80-\xa5]{1,40}\.(?:WAV|FLC|MID|PCX|FNT)"
SPEECH_RE = re.compile(r"WAV/(\d{3})/([A-Z])(\d{3})(\d{2})(\d{2})\.WAV$")


def wav_seconds(path):
    d = open(path, "rb").read(4096)
    fl = struct.unpack("<I", d[16:20])[0]
    byterate = struct.unpack("<I", d[28:32])[0]
    dl = struct.unpack("<I", d[20 + fl + 4:20 + fl + 8])[0]
    return dl / byterate


def main():
    base = os.path.expanduser(sys.argv[1])
    blobs = {k: open(os.path.join(base, k), "rb").read() for k in ("CODE", "INTRO/CODE", "DEMO.EXE")}
    refs = set()
    for b in blobs.values():
        for m in re.finditer(NAME_RE, b, re.I):
            refs.add(m.group(0).decode("cp437").upper().replace("\\", "/"))
    step_prefixes = {m.group(1).decode().upper() for m in re.finditer(rb"(?<![A-Za-z])P([A-Z0-9]{2,8})\x00", blobs["CODE"])}

    files = []
    for root, _, fs in os.walk(base):
        for f in fs:
            rel = os.path.relpath(os.path.join(root, f), base).upper()
            top = rel.split("/")[0]
            if (top in ("WAV", "FLC", "MIDI", "INV") or rel.startswith(("INTRO/WAV", "INTRO/FLC"))) \
                    and rel.rsplit(".", 1)[-1] in ("WAV", "FLC", "MID", "PCX", "FNT"):
                files.append(rel)

    def referenced(rel):
        p = rel.split("/")
        if p[0] == "INTRO":
            p = p[1:]
        key = "/".join(p[1:]) if len(p) > 2 else p[-1]
        if any(r.endswith(key) for r in refs):
            return True
        stem = p[-1].rsplit(".", 1)[0]
        return len(p) == 2 and p[0] == "WAV" and stem[-1:] in "AB" and stem[:-1] in step_prefixes

    unref = sorted(f for f in files if not referenced(f))
    print("# Unreferenzierte Mediendateien: %d von %d\n" % (len(unref), len(files)))

    speech = collections.defaultdict(list)
    other = []
    for f in unref:
        m = SPEECH_RE.match(f)
        if m:
            speech[(m.group(1), m.group(4))].append((f, wav_seconds(os.path.join(base, f))))
        else:
            other.append(f)
    total = collections.Counter()
    for root, _, fs in os.walk(os.path.join(base, "WAV")):
        for f in fs:
            m = SPEECH_RE.match(os.path.relpath(os.path.join(root, f), base).upper())
            if m:
                total[(m.group(1), m.group(4))] += 1
    print("## Sprachausgabe (Raum/Dialog: unreferenziert/gesamt)\n")
    for k in sorted(speech):
        v = speech[k]
        print("- Raum %s, Dialog %s: %d/%d, %.1f s: %s" % (
            k[0], k[1], len(v), total[k], sum(s for _, s in v), ", ".join(x.split("/")[-1] for x, _ in v)))
    print("\n## Andere Dateien\n")
    for f in other:
        print("- " + f)

    print("\n## Skripte -> Ressourcen\n")
    code = blobs["CODE"]
    recs = [(m.start() - 3, m.group(1).decode("cp437").strip())
            for m in re.finditer(rb"\x22\x01S([ -~]{8})", code)] + [(len(code), None)]
    for (s, n), (e, _) in zip(recs, recs[1:]):
        blk = code[s:e]
        dirs = sorted({m.group(1).decode() for m in re.finditer(rb"(\d{3})\\[^\x00]{1,12}\.WAV", blk, re.I)})
        flc = sorted({m.group(1).decode().upper() for m in re.finditer(rb"([A-Z0-9_]{2,8}\.FLC)", blk, re.I)})
        print("- %-9s %6d B  WAV %s  FLC %s" % (n, e - s, ",".join(dirs) or "-", ",".join(flc) or "-"))


if __name__ == "__main__":
    main()
