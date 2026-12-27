#!/bin/sh
# Build the proof plugin and test it in Tsuki's real Windows presenter.
# Needs MSYS2 UCRT64 with gcc, python, pkgconf, SDL2 and FFmpeg. run.cmd starts this for you.
set -e
cd "$(dirname "$0")"
TSUKI="${TSUKI:-../../Tsuki}"
[ -f "$TSUKI/sdk/runtime/native/dxgi.c" ] || { echo "Tsuki not found at $TSUKI"; exit 1; }
[ -f "$TSUKI/sdk/client/include/draw_provider.h" ] || { echo "Tsuki's sdk submodule is missing"; exit 1; }
[ -d ../../moonlight-qt-cui/app/shaders ] || { echo "moonlight-qt-cui not found beside tsuki-plugins"; exit 1; }
mkdir -p build
python -I make_harness.py "$TSUKI/sdk/runtime/native/tests/dxgi_draw.c" build/harness.c test_main.c
F="-O2 -std=gnu11 -Wall -I$TSUKI/sdk/client/include -I$TSUKI/sdk/runtime/native"
gcc $F -shared plugin.c -o build/scaler.dll -ld3d11 -ld3dcompiler_47 -ldxguid
gcc $F -Wno-unused-function -Wno-unused-variable -DM7_SESSION_HOOKS $(pkg-config --cflags sdl2 libswscale libavutil) -Umain build/harness.c -o build/harness.exe -ld3d11 -ld3dcompiler_47 -ldxguid -ldwrite -lgdi32 -luser32 -lswscale
# Picture checks run together. Timing runs alone so nothing disturbs it.
jobs=; names="upscale-10bit upscale-8bit grain-10bit grain-8bit effects-10bit effects-8bit"
run() { ./build/harness.exe "$2" "$3" > "build/$1.txt" 2> "build/$1.log" & jobs="$jobs $!"; }
run upscale-10bit u 0; run upscale-8bit u 1; run grain-10bit g 0; run grain-8bit g 1; run effects-10bit d 0; run effects-8bit d 1
failed=0; for j in $jobs; do wait "$j" || failed=1; done
./build/harness.exe c 0 > build/timing.txt 2> build/timing.log || failed=1
for n in $names timing; do cat "build/$n.txt"; done
[ $failed = 0 ] && echo "All parts finished." || { echo "A part FAILED, see build/*.log"; exit 1; }
