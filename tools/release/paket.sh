#!/bin/sh
# Baut die Auslieferungspakete für Linux und Windows, ohne Spielcode.
#
# Aufruf: tools/release/paket.sh <Version> <DEMO.EXE> [<nasm-3.02-win64.zip>]
#
# Die Pakete enthalten nur den Port (eigener Code und Bibliotheken) und die Werkzeuge, mit denen die
# Einrichtung beim Nutzer den Spielcode aus dessen DEMO.EXE erzeugt (Ordner „rekompilierer“: SR,
# NASM, die eigenen .sci/.inc und die SR-Makros). Die DEMO.EXE hier dient nur dazu, die Adressen der
# Symbole festzulegen (recomp/symbols.py); ihr Rekompilat landet nicht im Paket, das Script prüft das.
# NASM muss beim Nutzer dieselbe Version haben wie hier (3.02), sonst passt das Objekt nicht.
set -eu

VER=${1:?Version fehlt}
EXE=${2:?Pfad zu DEMO.EXE fehlt}
NASM_ZIP=${3:-}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT="$ROOT/build-paket"
NAME="BazookaSueRemastered-$VER"
[ "$(nasm -v | cut -d' ' -f3)" = "3.02" ] || { echo "NASM 3.02 gebraucht" >&2; exit 1; }
# Das Linux-Paket wird in einem Container mit AlmaLinux 8 (glibc 2.28) gebaut, damit es auch auf
# älteren Systemen läuft (tools/release/linux.Containerfile). BS_LINUX_HOST=1 baut es stattdessen hier.
IMAGE=bs-paket-linux

if [ -z "${BS_IM_CONTAINER:-}" ]; then rm -rf "${OUT:?}"; mkdir -p "$OUT"; fi
cd "$ROOT"

# Werkzeugordner (gleich für beide Systeme bis auf SR und NASM)
tools_common() {
    d="$1/rekompilierer"
    mkdir -p "$d/x64" "$d/x64-support"
    cp recomp/SR.cfg "$d/"
    cp recomp/x64/*.sci recomp/x64/*.inc "$d/x64/"
    cp external/SR/SR/x64-support/*.inc "$d/x64-support/"
    mkdir -p "$1/Lizenzen"
    cp LICENSE "$1/Lizenzen/GPL-3.0.txt"
    sed -n '/MIT license/,$p' external/SR/README.md > "$1/Lizenzen/SR.txt"
    cp external/ymfm/LICENSE "$1/Lizenzen/ymfm.txt"
    cp external/imgui/LICENSE.txt "$1/Lizenzen/imgui.txt"
    cp external/xbrz/License.txt "$1/Lizenzen/xbrz.txt"
    cp src/ui/OFL.txt "$1/Lizenzen/noto-sans.txt"
    cp tools/release/LIESMICH.txt "$1/"
}

# SR mit OUTPUT_TYPE = OUT_X64 (wie recomp/build-x64.sh) für einen Compiler bauen
build_sr() {  # <cc> <cxx> <Ausgabe> [Linkeroptionen]
    t="$OUT/sr-$(basename "$3")"
    rm -rf "$t"; mkdir -p "$t"; cp -r external/SR/SR/. "$t/"
    sed -i 's/^#define OUTPUT_TYPE .*/#define OUTPUT_TYPE  OUT_X64/' "$t/SR_defs.h"
    (cd "$t" && "$1" -O2 -w -I./udis86-1.6 -c *.c udis86-1.6/libudis86/*.c &&
        "$2" -O2 -std=c++20 -I./udis86-1.6 -c *.cpp && "$2" -o "$3" *.o ${4:-})
}

# --- Linux ---------------------------------------------------------------------------------------
linux_paket() {
cmake -B "$OUT/linux" -DCMAKE_BUILD_TYPE=Release -DBS_RELEASE=ON -DBS_DEMO_EXE="$EXE" > /dev/null
cmake --build "$OUT/linux" -j > /dev/null
L="$OUT/$NAME-linux"
mkdir -p "$L/rekompilierer"
cp "$OUT/linux/bazookasue" "$L/"
strip "$L/bazookasue"
cp -L "$(ldd "$L/bazookasue" | awk '/libSDL3/{print $3}')" "$L/libSDL3.so.0"
build_sr gcc g++ "$L/rekompilierer/SR"
cp "$(command -v nasm)" "$L/rekompilierer/nasm"
tools_common "$L"
lic() { for f in "/usr/local/share/licenses/$1" "/usr/share/licenses/$1"; do [ -f "$f" ] && { echo "$f"; return; }; done; }
cp "$(lic nasm/LICENSE)" "$L/Lizenzen/nasm.txt"
cp "$(lic SDL3/LICENSE.txt)" "$L/Lizenzen/SDL3.txt"
}

if [ -n "${BS_IM_CONTAINER:-}" ]; then linux_paket; exit 0; fi
if [ -n "${BS_LINUX_HOST:-}" ]; then
    linux_paket
else
    podman image exists "$IMAGE" ||
        podman build -q -t "$IMAGE" -f tools/release/linux.Containerfile tools/release > /dev/null
    podman run --rm --security-opt label=disable -v "$ROOT:/src" -v "$(cd "$(dirname "$EXE")" && pwd):/exe:ro" \
        -e BS_IM_CONTAINER=1 "$IMAGE" bash /src/tools/release/paket.sh "$VER" "/exe/$(basename "$EXE")"
fi

# --- Windows -------------------------------------------------------------------------------------
if [ -n "$NASM_ZIP" ]; then
    cmake -B "$OUT/win" -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release \
        -DBS_RELEASE=ON -DBS_DEMO_EXE="$EXE" > /dev/null
    cmake --build "$OUT/win" -j > /dev/null
    W="$OUT/$NAME-windows"
    mkdir -p "$W/rekompilierer"
    cp "$OUT/win/bazookasue.exe" /usr/x86_64-w64-mingw32/sys-root/mingw/bin/SDL3.dll "$W/"
    x86_64-w64-mingw32-strip "$W/bazookasue.exe"
    build_sr x86_64-w64-mingw32-gcc x86_64-w64-mingw32-g++ "$W/rekompilierer/SR.exe" "-static"
    unzip -qj "$NASM_ZIP" "*/nasm.exe" "*/LICENSE" -d "$OUT/nasm-win"
    cp "$OUT/nasm-win/nasm.exe" "$W/rekompilierer/"
    tools_common "$W"
    cp "$OUT/nasm-win/LICENSE" "$W/Lizenzen/nasm.txt"
    cp /usr/share/licenses/SDL3/LICENSE.txt "$W/Lizenzen/SDL3.txt"
fi

# --- Prüfen: kein Spielcode, keine DEMO.EXE im Paket ---------------------------------------------
python3 "$ROOT/tools/release/pruefe_paket.py" "$OUT/linux/recomp/DEMO.o" "$EXE" "$OUT"/$NAME-*

cd "$OUT"
tar czf "$NAME-linux-x86_64.tar.gz" "$NAME-linux"
[ -d "$NAME-windows" ] && zip -qr "$NAME-windows-x86_64.zip" "$NAME-windows"
ls -la "$OUT"/*.tar.gz "$OUT"/*.zip 2>/dev/null
