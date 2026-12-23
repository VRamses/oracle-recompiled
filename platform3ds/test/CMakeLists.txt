cmake_minimum_required(VERSION 3.20)
project(oracle_video_test C)

# Teste de video/entrada do port, sem ROM: usa o mesmo backend do jogo.
set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
set(GBRT "${ROOT}/gbrecomp/runtime")

add_executable(video_test.elf
    video_test.c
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
    "${ROOT}/platform3ds/hud/hud_cena.c"
    "${ROOT}/platform3ds/hud/hud_itens.c"
    "${ROOT}/platform3ds/hud/hud_ages.c"
    "${ROOT}/platform3ds/hud/hud_item_names.c"
    "${ROOT}/platform3ds/hud/hud_item_icons.c"
    "${ROOT}/platform3ds/hud/hud_ring_names.c"
    "${ROOT}/platform3ds/hud/hud_ring_icons.c"
    "${ROOT}/platform3ds/hud/hud_log.c"
"${ROOT}/platform3ds/hud/hud_splash.c"
    "${ROOT}/platform3ds/oracle_state.c"
    "${ROOT}/platform3ds/sram.c"
    "${ROOT}/platform3ds/boot_log.c"
)

target_include_directories(video_test.elf PRIVATE
    "${GBRT}/include"
    "${GBRT}/src"
    "${ROOT}/platform3ds"
    "${ROOT}/platform3ds/hud"
)

target_compile_options(video_test.elf PRIVATE -O2)

# Mesma medicao por fase do build do jogo: o teste de video tambem tem o gancho.
target_compile_definitions(video_test.elf PRIVATE GBRT_PROFILE=1)
