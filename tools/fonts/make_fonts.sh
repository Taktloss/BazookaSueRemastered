#!/bin/sh
# Menüschriften: Noto Sans (OFL 1.1, src/ui/OFL.txt) auf die nötigen Zeichen verkleinert, als
# src/ui/fonts.inc eingebettet. Braucht fonttools und einen C++-Compiler.
# Aufruf: tools/fonts/make_fonts.sh <NotoSans-CondensedBlack.ttf> <NotoSans-SemiBold.ttf>
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
g++ -O1 -w -o "$T/pack" "$ROOT/external/imgui/misc/fonts/binary_to_compressed_c.cpp"
{
    echo "// Erzeugt von tools/fonts/make_fonts.sh aus Noto Sans (OFL 1.1, src/ui/OFL.txt), nicht bearbeiten."
    for pair in "Title:$1" "Text:$2"; do
        python3 -m fontTools.subset "${pair#*:}" --output-file="$T/f.ttf" --no-hinting --layout-features=kern \
            --unicodes="U+0020-007E,U+00A0-017F,U+2013,U+2014,U+2018-201E,U+2022,U+2026"
        "$T/pack" "$T/f.ttf" "${pair%%:*}"
    done
} > "$ROOT/src/ui/fonts.inc"
ls -la "$ROOT/src/ui/fonts.inc"
