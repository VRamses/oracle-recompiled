#!/usr/bin/env bash
# build-harness.sh - build and run the headless APU harness (MinGW-w64 gcc).
#
# Run from this directory:
#   C:\msys64\usr\bin\bash.exe C:\dev\oracle-recompiled\platform3ds\audio\build-harness.sh
#
# Compiles the unmodified runtime APU (runtime/src/audio.c) plus harness.c and
# renders the deterministic scenarios to pulse.wav / wave.wav / noise.wav /
# mix.wav, the aliasing comparison and the stereo pan measurements.

set -euo pipefail

# MSYS2 needs its own bin dirs on PATH: gcc.exe is called by absolute path, but
# the compiler driver spawns cc1.exe which loads its DLLs from /mingw64/bin.
export PATH="/mingw64/bin:/usr/bin:$PATH"

HERE="$(cd "$(dirname "$0")" && pwd)"
GBRT="$HERE/../../gbrecomp/runtime"
GCC="/c/msys64/mingw64/bin/gcc.exe"

[ -d "$GBRT" ] || { echo "error: runtime not found at $GBRT" >&2; exit 1; }
[ -x "$GCC" ] || { echo "error: gcc not found at $GCC" >&2; exit 1; }

cd "$HERE"

echo "gcc: $("$GCC" --version | head -n 1)"
echo "runtime: $GBRT"

"$GCC" -O2 -std=c11 -Wall -Wextra \
    -I"$GBRT/include" -I"$GBRT/src" \
    -o harness.exe \
    harness.c "$GBRT/src/audio.c" -lm

echo "built: $HERE/harness.exe"
echo

for scenario in pulse wave noise mix; do
    ./harness.exe "$scenario"
    echo
done

echo "=== aliasing: quadrada de 7085 Hz, tres configuracoes ==="
echo "--- A: como o 3DS tocava antes (44100 Hz, sem filtro)"
./harness.exe alias alias_44k_os1.wav 44100 1
echo
echo "--- B: taxa do DSP do 3DS, ainda sem filtro (32768 Hz, os 1)"
./harness.exe alias alias_32768_os1.wav 32768 1
echo
echo "--- C: taxa do DSP do 3DS com sobreamostragem 4x e FIR"
./harness.exe alias alias_32768_os4.wav 32768 4
echo

echo "=== panorama por canal: cada canal sozinho, 32768 Hz com 4x, pan 1 ==="
for c in p1 p2 p3 p4; do
    ./harness.exe "$c" "pan_$c.wav" 32768 4 1 | grep -E "^(scenario|pan|rms_l|rms_r|razao_lr_db|peak_l|peak_r)="
    echo
done

echo "=== mix com panorama desligado e ligado (checa pico e largura) ==="
./harness.exe mix pan_mix_off.wav 32768 4 0 | grep -E "^(pan|rms|peak|rms_l|rms_r|razao_lr_db|peak_l|peak_r)="
echo
./harness.exe mix pan_mix_on.wav 32768 4 1 | grep -E "^(pan|rms|peak|rms_l|rms_r|razao_lr_db|peak_l|peak_r)="
echo

echo "wav sizes (bytes):"
for f in pulse.wav wave.wav noise.wav mix.wav alias_44k_os1.wav alias_32768_os1.wav alias_32768_os4.wav pan_p1.wav pan_p2.wav pan_p3.wav pan_p4.wav pan_mix_off.wav pan_mix_on.wav; do
    [ -s "$f" ] || { echo "error: $f missing or empty" >&2; exit 1; }
    echo "  $f $(stat -c %s "$f")"
done
