#!/bin/sh
# Rendert aus den SVGs in docs/logo die Bitmaps: PNGs für Paket und GitHub-Vorschau, das Fenstersymbol
# (src/platform/app_icon.inc, PNG-Bytes) und das Windows-Programmsymbol (src/platform/bazookasue.ico).
# Braucht Inkscape und ImageMagick. Vorher: python3 tools/logo/make_logo.py … docs/logo
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
L="$ROOT/docs/logo"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

inkscape "$L/social.svg" -o "$L/social.png" -w 1280 2>/dev/null
inkscape "$L/icon.svg" -o "$L/icon-256.png" -w 256 2>/dev/null
for s in 16 24 32 48 64 128; do inkscape "$L/icon.svg" -o "$T/i$s.png" -w $s 2>/dev/null; done
magick "$T/i16.png" "$T/i24.png" "$T/i32.png" "$T/i48.png" "$T/i64.png" "$T/i128.png" "$L/icon-256.png" \
    "$ROOT/src/platform/bazookasue.ico"
python3 - "$T/i128.png" "$ROOT/src/platform/app_icon.inc" <<'E'
import sys
d = open(sys.argv[1], "rb").read()
with open(sys.argv[2], "w") as f:
    f.write("// Erzeugt von tools/logo/render.sh aus docs/logo/icon.svg (128×128 PNG), nicht bearbeiten.\n")
    for i in range(0, len(d), 20):
        f.write("    " + ", ".join("0x%02X" % b for b in d[i:i + 20]) + ",\n")
E
ls -la "$L"/*.png "$ROOT/src/platform/bazookasue.ico" "$ROOT/src/platform/app_icon.inc"
