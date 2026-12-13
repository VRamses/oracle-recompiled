#!/usr/bin/env bash
# build-map-test.sh - compila e roda o teste de host da leitura do mapa.
#
# Uso: bash platform3ds/build-map-test.sh
# Saida: platform3ds/map_test_ages.exe e platform3ds/map_test_seasons.exe
#
# O mesmo map_test.c e compilado duas vezes, uma sem macro (tabela de RAM do
# Ages) e outra com ORACLE_GAME_SEASONS=1 (tabela do Seasons), igual ao
# CMakeLists do build do console. Cada um usa o bloco de andar real do
# desmonte do seu jogo.

set -euo pipefail

export PATH="/usr/bin:/mingw64/bin:$PATH"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$HERE"

ROOT="$(cd .. && pwd)"
GBRT="$ROOT/gbrecomp/runtime"
GCC="${GCC:-C:/msys64/mingw64/bin/gcc.exe}"
INC=(-I"$GBRT/include" -I"$GBRT/src" -I"$HERE")

echo "gcc: $("$GCC" -dumpversion)"

"$GCC" -std=c99 -O2 -Wall -Wextra "${INC[@]}" \
    -o map_test_ages.exe map_test.c oracle_state.c
"$GCC" -std=c99 -O2 -Wall -Wextra "${INC[@]}" -DORACLE_GAME_SEASONS=1 \
    -o map_test_seasons.exe map_test.c oracle_state.c

falhou=0
./map_test_ages.exe    || falhou=1
echo
./map_test_seasons.exe || falhou=1

if [ "$falhou" -ne 0 ]; then
    echo
    echo "RESULTADO: falhou"
    exit 1
fi

echo
echo "RESULTADO: os dois jogos passaram"
