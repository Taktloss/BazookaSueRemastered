#!/bin/sh
# Rekompiliert DEMO.EXE des Nutzers mit SR (external/SR, Backend x64) nach build/recomp/.
#
# Aufruf: recomp/build-x64.sh <Pfad zu DEMO.EXE> [--nur-sr]
#   --nur-sr  nur SR laufen lassen (ohne NASM), z. B. beim Erstellen der .sci-Dateien
# Umgebung: BS_BUILD_DIR = Build-Verzeichnis (Standard: <Repo>/build); CMake setzt es.
#           BS_NASM_FORMAT = elf64 (Linux, Standard) oder win64 (Windows); CMake setzt es.
#
# Ins Repo gehören nur dieses Script, SR.cfg und x64/*.sci. Alles, was hier entsteht (SR.exe,
# DEMO.asm, Protokolle), liegt im Build-Verzeichnis und wird nie eingecheckt.
set -eu

EXE=${1:?Pfad zu DEMO.EXE fehlt}
ONLY_SR=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
SRC="$ROOT/external/SR/SR"
BUILD=${BS_BUILD_DIR:-$ROOT/build}
FORMAT=${BS_NASM_FORMAT:-elf64}
TOOL="$BUILD/sr-tool-x64"
OUT="$BUILD/recomp"

[ -f "$SRC/SR_main.c" ] || { echo "external/SR fehlt: git submodule update --init" >&2; exit 1; }

# 1. SR.exe mit OUTPUT_TYPE = OUT_X64 bauen. Das Submodul bleibt unverändert: Wir arbeiten auf
#    einer Kopie und setzen den Wert dort per sed. Neu gebaut wird nur, wenn sich der Commit ändert.
REV=$(git -C "$ROOT/external/SR" rev-parse HEAD)
if [ ! -x "$TOOL/SR.exe" ] || [ "$(cat "$TOOL/.rev" 2>/dev/null)" != "$REV" ]; then
    rm -rf "$TOOL"; mkdir -p "$TOOL"
    cp -r "$SRC/." "$TOOL/"
    sed -i 's/^#define OUTPUT_TYPE .*/#define OUTPUT_TYPE  OUT_X64/' "$TOOL/SR_defs.h"
    grep -q '^#define OUTPUT_TYPE  OUT_X64' "$TOOL/SR_defs.h"
    (cd "$TOOL" &&
        gcc -O2 -Wall -w -I./udis86-1.6 -c *.c udis86-1.6/libudis86/*.c &&
        g++ -O2 -std=c++20 -I./udis86-1.6 -c *.cpp &&
        g++ -o SR.exe *.o)
    echo "$REV" > "$TOOL/.rev"
fi

# 2. SR ausführen. Die .sci-Dateien müssen im Arbeitsverzeichnis liegen.
rm -rf "$OUT"; mkdir -p "$OUT"
EXE=$(cd "$(dirname "$EXE")" && pwd)/$(basename "$EXE")
cp "$EXE" "$OUT/DEMO.EXE"
cp "$HERE/SR.cfg" "$OUT/"
for f in "$HERE"/x64/*.sci; do
    python3 "$HERE/expand_sci.py" "$EXE" "$f" "$OUT/$(basename "$f")"
done
cd "$OUT"
if ! "$TOOL/SR.exe" DEMO.EXE DEMO.asm > sr_out.log 2> sr_err.log; then
    echo "SR fehlgeschlagen, siehe $OUT/sr_err.log:" >&2
    grep -E '^(Error|Warning)' sr_err.log | head -20 >&2
    exit 1
fi
echo "SR fertig: $OUT/DEMO.asm"
grep -c '^Warning' sr_err.log | sed 's/^/SR-Warnungen: /' || true
[ "$ONLY_SR" = "--nur-sr" ] && exit 0

# 3. NASM. Includes: zuerst eigene (recomp/x64: misc/macros/extern), dann die allgemeinen
#    SR-Makros (external/SR/SR/x64-support). Kurze Sprünge, die nicht reichen, wandelt
#    repair_short_jumps.py (aus SR-games, MIT) in lange um; dafür sind zwei Durchläufe nötig.
# Verweise auf Daten hinter ersetzten Befehlen (z. B. Zähler hinter iretd) zeigen bei SR auf den
# ersetzten Befehl; fix_data_refs.py biegt sie auf die Datenmarke um (docs/recomp.md §3.3).
python3 "$HERE/fix_data_refs.py" "$HERE/x64/instruction_replacements.sci" "$OUT"

# Die Soundbibliothek legt Variablen in obj1 ab (z. B. 0x3579A–0x357A5, geschrieben bei 0x1116F).
# Laut LE-Kopf ist obj1 nur lesbar/ausführbar, unter DOS/4GW deckt DS aber den ganzen Adressraum
# ab, das Schreiben gelingt also. Deshalb wird cseg01 beschreibbar: im ELF-Format über das
# Abschnittsflag, unter Windows zur Laufzeit (platform/vmem.cpp, COFF kennt kein solches Flag).
sed -i 's/^section cseg01 progbits alloc exec nowrite/section cseg01 progbits alloc exec write/' DEMO.asm
grep -q '^section cseg01 progbits alloc exec write' DEMO.asm
# Marken um den Inhalt von cseg01 für die Laufzeit (Schnappschuss, Schreibschutz aufheben).
sed -i 's/^%include "seg01.inc"$/global bs_code_begin, bs_code_end\nbs_code_begin:\n%include "seg01.inc"\nbs_code_end:/' DEMO.asm
grep -q '^bs_code_end:' DEMO.asm
python3 "$HERE/compact_source.py" "$OUT"
REPAIR="$ROOT/external/SR/SR-games/Albion/SR/repair_short_jumps.py"
nasm_run() {
    nasm -f"$FORMAT" -O1 -w+orphan-labels -w-number-overflow \
        -i"$OUT/" -i"$HERE/x64/" -i"$SRC/x64-support/" DEMO.asm -o DEMO.o 2> a.a
}
for pass in 1 2 3; do
    if nasm_run; then
        echo "NASM fertig: $OUT/DEMO.o (Durchlauf $pass)"
        rm -f a.a
        exit 0
    fi
    if grep -q 'error: short jump is out of range' a.a && \
       ! grep -v 'error: short jump is out of range' a.a | grep -q 'error'; then
        python3 "$REPAIR"
    else
        break
    fi
done
cp a.a nasm_err.log
echo "NASM fehlgeschlagen, siehe $OUT/nasm_err.log:" >&2
grep 'error' nasm_err.log | head -20 >&2
exit 1
