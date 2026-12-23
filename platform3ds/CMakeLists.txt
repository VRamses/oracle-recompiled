cmake_minimum_required(VERSION 3.20)

# Build do port 3DS de um dos Zeldas Oracle.
#
#   cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=platform3ds/3ds-toolchain.cmake \
#         -DGAME=ages -B build-3ds-ages
#
# Os arquivos do jogo (oracle_of_<game>.c, _rom.c, _main.c) sao gerados pelo
# recompilador a partir do ROM e nao entram no git.

project(oracle_3ds C)

if(NOT DEFINED GAME)
    set(GAME "ages" CACHE STRING "ages ou seasons")
endif()

set(ROOT      "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(GBRT      "${ROOT}/gbrecomp/runtime")
set(GAMEDIR   "${ROOT}/${GAME}")
set(PREFIX    "oracle_of_${GAME}")

foreach(f "${PREFIX}.c" "${PREFIX}_rom.c" "${PREFIX}_main.c")
    if(NOT EXISTS "${GAMEDIR}/${f}")
        message(FATAL_ERROR
            "Falta ${GAMEDIR}/${f}.\n"
            "Rode o recompilador com o ROM antes de configurar este build:\n"
            "  gbrecomp roms/${GAME}.gbc -o ${GAMEDIR}")
    endif()
endforeach()

add_executable(${PREFIX}.elf
    "${GAMEDIR}/${PREFIX}_main.c"
    "${GAMEDIR}/${PREFIX}.c"
    "${GAMEDIR}/${PREFIX}_rom.c"
    "${GBRT}/src/gbrt.c"
    "${GBRT}/src/ppu.c"
    "${GBRT}/src/audio.c"
    "${GBRT}/src/interpreter.c"
    "${GBRT}/src/hwtrace.c"
    "${GBRT}/src/platform_3ds.c"
    "${GBRT}/src/menu_gui_stubs.c"
    "${GBRT}/src/asset_viewer_stubs.c"
    "${ROOT}/platform3ds/hud/hud.c"
    "${ROOT}/platform3ds/hud/hud_i18n.c"
    "${ROOT}/platform3ds/hud/hud_itens.c"
    "${ROOT}/platform3ds/hud/hud_ages.c"
    "${ROOT}/platform3ds/hud/hud_item_names.c"
    "${ROOT}/platform3ds/hud/hud_ring_names.c"
    "${ROOT}/platform3ds/hud/hud_log.c"
    "${ROOT}/platform3ds/hud/hud_splash.c"
    "${ROOT}/platform3ds/oracle_state.c"
    "${ROOT}/platform3ds/sram.c"
    "${ROOT}/platform3ds/boot_log.c"
    "${ROOT}/platform3ds/control_bridge.c"
)

# As tabelas de icones sao arte do jogo, geradas por tools/*.mjs e ignoradas pelo
# git (nao vao no repo). Sem elas o HUD cai no texto/aro desenhado; por isso so
# entram no build quando existem, e um clone limpo compila sem extrair nada.
foreach(icone "hud_item_icons.c" "hud_ring_icons.c")
    if(EXISTS "${ROOT}/platform3ds/hud/${icone}")
        target_sources(${PREFIX}.elf PRIVATE "${ROOT}/platform3ds/hud/${icone}")
        message(STATUS "icones: ${icone}")
    else()
        message(STATUS "icones: ${icone} ausente, HUD usa o desenho de reserva")
    endif()
endforeach()

target_include_directories(${PREFIX}.elf PRIVATE
    "${GBRT}/include"
    "${GBRT}/src"
    "${GAMEDIR}"
    "${ROOT}/platform3ds"
)

# Largura da janela do PPU: 160 e a tela nativa do GBC (1,5x em 240x216, com
# borda preta); 240 e a janela larga, que a tela de cima mostra a 5/3 em 400x240
# exatos. A flag tem de chegar a TODO arquivo que inclui ppu.h, porque
# sizeof(GBPPU) e GB_FRAMEBUFFER_SIZE mudam com ela, e a mais nenhum: o oraculo
# AOT (91 MB) nao inclui ppu.h, entao a definicao vai por fonte e nao no alvo,
# para nao recompilar o AOT inteiro cada vez que a largura muda.
# Largura e opcao de build, nao de usuario: o padrao 160 e o que sai no cartao.
set(GBRT_VIEW_W "160" CACHE STRING "Largura da janela do PPU (160 ou 240)")
if(NOT GBRT_VIEW_W MATCHES "^(160|240)$")
    message(FATAL_ERROR "GBRT_VIEW_W: use 160 ou 240 (recebido: ${GBRT_VIEW_W})")
endif()
message(STATUS "janela do PPU: ${GBRT_VIEW_W} colunas")
set_property(SOURCE
    "${GBRT}/src/gbrt.c"
    "${GBRT}/src/ppu.c"
    "${GBRT}/src/interpreter.c"
    "${GBRT}/src/hwtrace.c"
    "${GBRT}/src/platform_3ds.c"
    APPEND PROPERTY COMPILE_DEFINITIONS "GBRT_VIEW_W=${GBRT_VIEW_W}")

# Nivel de otimizacao do codigo do GBC, ajustavel por -DGBRT_OPT=... na linha do
# cmake. Fica em variavel porque o nucleo do Game Boy e o que come o quadro: medir
# -O2 contra -O3 e uma comparacao de uma variavel so, sem editar este arquivo.
if(NOT GBRT_OPT)
    set(GBRT_OPT "-O2")
endif()
message(STATUS "otimizacao do nucleo: ${GBRT_OPT}")
target_compile_options(${PREFIX}.elf PRIVATE ${GBRT_OPT} -ffast-math)

# LTO entre o codigo gerado do GBC e o runtime: o ganho esperado nao esta no jogo e
# sim nas funcoes curtas do runtime (leitura/escrita de RAM, banco de registradores)
# que o compilador so consegue embutir se enxergar as duas partes juntas.
option(GBRT_LTO "Liga LTO no alvo do jogo" OFF)
if(GBRT_LTO)
    message(STATUS "LTO: ligado")
    target_compile_options(${PREFIX}.elf PRIVATE -flto)
    target_link_options(${PREFIX}.elf PRIVATE -flto)
    # Excecao: o backend da 3DS fica fora do LTO de proposito. Com LTO a chamada
    # gb_platform_poll_events e embutida em main() e o objdump do build.sh deixa de
    # achar o simbolo, derrubando a trava que protege contra o .cia que volta para a
    # tela inicial. Nao custa nada: esse arquivo roda uma vez por quadro.
    set_source_files_properties("${GBRT}/src/platform_3ds.c"
        PROPERTIES COMPILE_OPTIONS "-fno-lto")
endif()

# O main() gerado pelo recompilador so monta o laco do jogo quando existe
# plataforma. No desktop a macro e GB_HAS_SDL2; aqui e esta, e sem ela o build
# cai no ramo de teste: roda uma vez, imprime e volta para o menu inicial.
target_compile_definitions(${PREFIX}.elf PRIVATE GB_PLATFORM_3DS=1)

# Medicao por fase (CPU do GBC, linha do PPU, conversao RGB). O runtime so
# chama os ganchos gbrt_profile_now/gbrt_profile_add com esta macro definida;
# sem ela o custo e zero, por isso os alvos de desktop nao a definem.
# No aparelho a medicao custa caro: cada leitura de relogio do sistema leva uns
# 1,5 us no 3DS e o laco le o relogio milhares de vezes por quadro, o que infla
# o tempo de quadro medido. Por isso a instrumentacao e opcional e desligada por
# padrao; a linha "perf: ... fps" continua saindo no build limpo.
option(GBRT_PROFILE_BUILD "Instrumentacao de perfil por fase (infla o tempo)" OFF)
if(GBRT_PROFILE_BUILD)
    target_compile_definitions(${PREFIX}.elf PRIVATE GBRT_PROFILE=1)
endif()

# Medicao leve: so o tempo de desenhar o fundo e os sprites de cada linha do PPU,
# sem nenhum contador por instrucao. Custa umas 0,65 ms de quadro (tres leituras de
# relogio por linha), o que mantem o port perto da velocidade real, ao contrario do
# GBRT_PROFILE_BUILD, que o derruba para uns 30 fps. Serve para medir o PPU no
# aparelho sem a medicao virar a causa do problema.
option(GBRT_PPU_TIME_BUILD "Mede fundo e sprites do PPU por linha (custo baixo)" OFF)
if(GBRT_PPU_TIME_BUILD)
    target_compile_definitions(${PREFIX}.elf PRIVATE GBRT_PPU_TIME=1)
endif()

# Medicao de quadro lento sem medir o PPU por linha. O bloco `lento:` e o
# `lento-pior:` so precisam dos acumuladores de fase, que o build de entrega ja
# mantem; aqui eles passam a ser comparados com o orcamento a cada quadro e o
# pior do bloco vai para o log. O custo e uma comparacao por quadro e uma linha
# a cada 300 quadros, entao o pico medido e o do jogo, sem a medicao virar a
# causa. Serve para medir o pior quadro no aparelho; o `ppu:` continua exigindo
# o GBRT_PPU_TIME_BUILD.
option(GBRT_LENTO_BUILD "Registra quadro lento e pior quadro por bloco (custo desprezivel)" OFF)
if(GBRT_LENTO_BUILD)
    target_compile_definitions(${PREFIX}.elf PRIVATE GBRT_LENTO=1)
endif()

# Os dois jogos guardam os mesmos valores em enderecos diferentes de WRAM
# (ex.: vida atual em 0xC6AA no Ages e 0xC6A2 no Seasons). O oracle_state.c
# escolhe a tabela por esta macro; sem ela, assume Ages.
if(GAME STREQUAL "seasons")
    target_compile_definitions(${PREFIX}.elf PRIVATE ORACLE_GAME_SEASONS=1)
    message(STATUS "oracle_state.c: tabela de RAM do Oracle of Seasons")
else()
    message(STATUS "oracle_state.c: tabela de RAM do Oracle of Ages")
endif()
