#!/bin/sh
# Rekompiliert DEMO.EXE des Nutzers mit SR (external/SR, Backend x64) nach build/recomp/.
#
# Aufruf: recomp/build-x64.sh <Pfad zu DEMO.EXE> [--nur-sr]
#   --nur-sr  nur SR laufen lassen (ohne NASM), z. B. beim Erstellen der .sci-Dateien
#
# Ins Repo gehören nur dieses Script, SR.cfg und x64/*.sci. Alles, was hier entsteht (SR.exe,
# DEMO.asm, Protokolle), liegt unter build/ und wird nie eingecheckt.
set -eu

EXE=${1:?Pfad zu DEMO.EXE fehlt}
ONLY_SR=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
SRC="$ROOT/external/SR/SR"
TOOL="$ROOT/build/sr-tool-x64"
OUT="$ROOT/build/recomp"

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
grep -c '^Warning' sr_err.log | sed 's/^/SR-Warnungen: /'
[ "$ONLY_SR" = "--nur-sr" ] && exit 0

# 3. NASM (folgt in Phase 1.3)
echo "NASM-Schritt noch nicht eingerichtet (Phase 1.3)" >&2
