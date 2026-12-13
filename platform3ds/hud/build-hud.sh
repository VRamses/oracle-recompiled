#!/usr/bin/env bash
# build-hud.sh - compila o HUD isolado da tela de baixo, executa e gera o BMP.
#
# Uso: bash platform3ds/hud/build-hud.sh
# Saida: platform3ds/hud/hud_preview.exe e platform3ds/hud/hud_preview.bmp
#
# O preview agora chama o mesmo leitor de mapa do aparelho
# (oracle_read_map), entao o build inclui o oracle_state.c e aponta as
# includes para o runtime do gbrt.
#
# Nao precisa de devkitPro, libctru, ROM nem console: so o gcc do mingw64.

set -euo pipefail

export PATH="/usr/bin:/mingw64/bin:$PATH"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$HERE"

PLAT3DS="$(cd .. && pwd)"
ROOT="$(cd ../.. && pwd)"
GBRT="$ROOT/gbrecomp/runtime"

GCC="${GCC:-C:/msys64/mingw64/bin/gcc.exe}"
OUT="hud_preview.exe"
BMP="hud_preview.bmp"
INC=(-I"$GBRT/include" -I"$GBRT/src" -I"$PLAT3DS")

echo "gcc: $("$GCC" -dumpversion)"
"$GCC" -std=c99 -O2 -Wall -Wextra "${INC[@]}" \
    -o "$OUT" hud.c hud_cena.c hud_i18n.c hud_preview.c "$PLAT3DS/oracle_state.c"

"./$OUT"

echo "bmp: $BMP"
echo "tamanho: $(wc -c < "$BMP") bytes (esperado $((54 + 320 * 240 * 3)))"
