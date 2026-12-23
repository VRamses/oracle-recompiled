#!/usr/bin/env bash
# build-host-tests.sh - compila e roda todos os testes de host do HUD e do mapa,
# e regenera o preview da tela de baixo. Nao precisa de devkitPro nem ROM.
#
# Uso: bash platform3ds/build-host-tests.sh
set -uo pipefail

export PATH="/usr/bin:/mingw64/bin:$PATH"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$HERE"

ROOT="$(cd .. && pwd)"
GBRT="$ROOT/gbrecomp/runtime"
GCC="${GCC:-C:/msys64/mingw64/bin/gcc.exe}"
INC=(-I"$GBRT/include" -I"$GBRT/src" -I"$HERE")
# hud/hud.c, hud/hud_itens.c e hud/hud_log.c puxam o hud_i18n; entra em todo
# link para nao ter que repetir em cada linha de compila().
I18N="hud/hud_i18n.c"

falhou=0
compila() {   # compila <saida> <fontes...>
    local out="$1"; shift
    rm -f "$out"
    if ! "$GCC" -std=c99 -O2 -Wall -Wextra "${INC[@]}" -o "$out" "$@" "$I18N"; then
        echo "FALHOU compilar $out"
        falhou=1
        return 1
    fi
    if [ ! -f "$out" ]; then
        echo "FALHOU: $out nao foi gerado"
        falhou=1
        return 1
    fi
    echo "ok: $out ($(wc -c < "$out") bytes)"
}

echo "gcc: $("$GCC" -dumpversion)"
echo
echo "=== teste do renderizador (hud_test) ==="
if compila hud/hud_test.exe hud/hud.c hud/hud_ring_names.c hud/hud_test.c; then
    ( cd hud && ./hud_test.exe ) || falhou=1
fi

echo
echo "=== teste do leitor de mapa (Ages) ==="
if compila map_test_ages.exe map_test.c oracle_state.c; then
    ./map_test_ages.exe || falhou=1
fi

echo
echo "=== teste do leitor de mapa (Seasons) ==="
if compila map_test_seasons.exe map_test.c oracle_state.c -DORACLE_GAME_SEASONS=1; then
    ./map_test_seasons.exe || falhou=1
fi

echo
echo "=== teste do save no cartao SD (sram_test) ==="
if compila sram_test.exe sram.c sram_test.c; then
    ( cd "$HERE" && mkdir -p sram_tmp && ./sram_test.exe ) || falhou=1
fi

echo
echo "=== teste do inventario (Ages) ==="
if compila inv_test_ages.exe inv_test.c oracle_state.c; then
    ./inv_test_ages.exe || falhou=1
fi

echo
echo "=== teste do inventario (Seasons) ==="
if compila inv_test_seasons.exe inv_test.c oracle_state.c -DORACLE_GAME_SEASONS=1; then
    ./inv_test_seasons.exe || falhou=1
fi

echo
echo "=== teste da ponte de controle Ages (control_bridge_test) ==="
if compila control_bridge_test.exe control_bridge.c control_bridge_test.c boot_log.c; then
    ./control_bridge_test.exe || falhou=1
fi

echo
echo "=== teste do mapa de RAM do HUD (Ages) ==="
if compila oracle_state_test_ages.exe oracle_state.c oracle_state_test.c; then
    ./oracle_state_test_ages.exe || falhou=1
fi

echo
echo "=== teste do mapa de RAM do HUD (Seasons) ==="
if compila oracle_state_test_seasons.exe oracle_state.c oracle_state_test.c -DORACLE_GAME_SEASONS=1; then
    ./oracle_state_test_seasons.exe || falhou=1
fi

echo
echo "=== preview da tela de baixo ==="
if compila hud/hud_preview.exe hud/hud.c hud/hud_ring_names.c hud/hud_cena.c hud/hud_preview.c oracle_state.c; then
    ( cd hud && ./hud_preview.exe ) || falhou=1
fi

echo
echo "=== teste do nome do anel (hud_itens_anel_test) ==="
if compila hud/hud_itens_anel_test.exe hud/hud.c hud/hud_ring_names.c hud/hud_itens_anel_test.c; then
    ( cd hud && ./hud_itens_anel_test.exe ) || falhou=1
fi

echo
echo "=== teste da hierarquia do menu Ages (hud_ages_test) ==="
if compila hud/hud_ages_test.exe hud/hud.c hud/hud_ring_names.c hud/hud_item_names.c \
        hud/hud_ages.c hud/hud_ages_test.c hud/hud_item_icons.c hud/hud_ring_icons.c; then
    ( cd hud && ./hud_ages_test.exe ) || falhou=1
fi

echo
echo "=== teste da tela de abas (hud_itens_test) ==="
if compila hud/hud_itens_test.exe hud/hud.c hud/hud_ring_names.c hud/hud_itens.c hud/hud_item_names.c \
        hud/hud_item_icons.c hud/hud_itens_test.c; then
    ( cd hud && ./hud_itens_test.exe ) || falhou=1
fi

echo
echo "=== preview das quatro abas ==="
if compila hud/hud_itens_preview.exe hud/hud.c hud/hud_ring_names.c hud/hud_cena.c hud/hud_itens.c \
        hud/hud_item_names.c hud/hud_item_icons.c hud/hud_itens_preview.c \
        oracle_state.c; then
    ( cd hud && ./hud_itens_preview.exe ) || falhou=1
fi

echo
echo "=== preview do splash de abertura ==="
if compila hud/hud_splash_preview.exe hud/hud.c hud/hud_ring_names.c hud/hud_splash.c \
        hud/hud_splash_preview.c; then
    ( cd hud && ./hud_splash_preview.exe ) || falhou=1
fi

echo
echo "=== sonda do quadro congelado do splash (hud_splash_probe) ==="
if compila hud/hud_splash_probe.exe hud/hud.c hud/hud_ring_names.c hud/hud_splash.c \
        hud/hud_splash_probe.c; then
    ( cd hud && ./hud_splash_probe.exe ) || falhou=1
fi

echo
echo "=== teste do log de boot (boot_log_test) ==="
if compila boot_log_test.exe boot_log.c boot_log_test.c; then
    ./boot_log_test.exe || falhou=1
fi

echo
echo "=== teste do painel do log na tela (hud_log_test) ==="
if compila hud/hud_log_test.exe hud/hud.c hud/hud_ring_names.c hud/hud_log.c hud/hud_log_test.c; then
    ( cd hud && ./hud_log_test.exe ) || falhou=1
fi

echo
echo "=== preview do painel do log de boot ==="
if compila hud/hud_log_preview.exe hud/hud.c hud/hud_ring_names.c hud/hud_log.c hud/hud_log_preview.c; then
    ( cd hud && ./hud_log_preview.exe ) || falhou=1
fi

echo
echo "=== custo de desenho das abas (hud_bench) ==="
if compila hud/hud_bench.exe hud/hud.c hud/hud_ring_names.c hud/hud_cena.c hud/hud_itens.c \
        hud/hud_item_names.c hud/hud_item_icons.c hud/hud_log.c hud/hud_bench.c \
        oracle_state.c; then
    ( cd hud && ./hud_bench.exe ) || falhou=1
fi

echo
echo "=== teste da cadeia de audio (audio_test) ==="
if compila audio_test.exe audio_test.c "$GBRT/src/audio.c" -lm; then
    ./audio_test.exe || falhou=1
fi

echo
echo "=== teste da tabela de textos do HUD (hud_i18n_test) ==="
# Sem compila(): ele ja acrescenta o hud_i18n.c no link, e aqui ele e o alvo.
rm -f hud/hud_i18n_test.exe
if "$GCC" -std=c99 -O2 -Wall -Wextra "${INC[@]}" -o hud/hud_i18n_test.exe \
        hud/hud_i18n.c hud/hud_i18n_test.c; then
    ( cd hud && ./hud_i18n_test.exe ) || falhou=1
else
    echo "FALHOU compilar hud/hud_i18n_test.exe"
    falhou=1
fi

echo
if [ "$falhou" -ne 0 ]; then
    echo "RESULTADO: falhou"
    exit 1
fi
echo "RESULTADO: tudo passou"
