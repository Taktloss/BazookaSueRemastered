#!/bin/sh
# DEMO.EXE -> ELF -> Ghidra-Projekt (headless, Ghidra-Flatpak). Alle Ausgaben außerhalb des Repos.
#   sh tools/exe/ghidra/import_demo.sh [DEMO.EXE] [Ausgabeverzeichnis]
# Voraussetzung (einmalig, macht sonst der Flatpak-Starter beim ersten GUI-Start):
#   flatpak run --command=sh org.ghidra_sre.Ghidra -c \
#     '[ -f /var/config/ghidra.properties ] || cp /app/lib/ghidra/support/launch.properties.orig /var/config/ghidra.properties'
set -e
EXE=${1:-$HOME/dumps/BazookaSue_extracted/DEMO.EXE}
OUT=${2:-$HOME/dumps/BazookaSue_re}
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$OUT/ghidra"
python3 "$HERE/../le2elf.py" "$EXE" "$OUT/DEMO.elf"
python3 "$HERE/../le2elf_verify.py" "$EXE" "$OUT/DEMO.elf"
J="$OUT/DEMO.elf.fixups.json"
flatpak run --filesystem=home --command=/app/lib/ghidra/support/analyzeHeadless org.ghidra_sre.Ghidra \
    "$OUT/ghidra" BazookaSue -import "$OUT/DEMO.elf" -overwrite -scriptPath "$HERE" \
    -preScript LEFixups.java "$J" pre \
    -postScript LEFixups.java "$J" post \
    -postScript LEReport.java "$J" "$OUT/functions.tsv" \
    -postScript WatcallSetup.java .text \
    -postScript DecompStats.java watcall .text "$OUT/decomp.tsv" \
    > "$OUT/headless.log" 2>&1
grep -E 'LEFixups\[|LEReport.java> REPORT|WATCALL|DECOMP\[|ERROR' "$OUT/headless.log" | sed 's/ *(GhidraScript) *$//; s/^INFO  //'
