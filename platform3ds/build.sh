#!/bin/bash
# Build do port 3DS. Uso:
#   platform3ds/build.sh test      -> video_test.3dsx (nao precisa de ROM)
#   platform3ds/build.sh ages      -> oracle_of_ages.3dsx  (precisa do ROM gerado)
#   platform3ds/build.sh seasons   -> oracle_of_seasons.3dsx
#
# Requer: C:/msys64/opt/devkitpro (devkitARM + libctru), CMake nativo do Windows,
# ninja. Roda de dentro do MSYS (o cmake do Windows e o que esta no PATH).
set -e

# PATH antes de qualquer comando: este script tambem roda chamado direto pelo
# bash.exe do MSYS, que sozinho nao herda /usr/bin.
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITARM="$DEVKITPRO/devkitARM"
export PATH="/c/Program Files/CMake/bin:/mingw32/bin:$DEVKITPRO/tools/bin:$DEVKITARM/bin:/usr/bin:$PATH"
NODE="${NODE:-/c/Program Files/nodejs/node.exe}"

TARGET="${1:-test}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${OUT_3DS:-/c/dev/out/3ds}"
TOOLCHAIN="$ROOT/platform3ds/3ds-toolchain.cmake"

# Versao do pacote .cia, em um lugar so: 1.0.2 foi a leva 2, 1.0.3 a leva 4
# (menu da tela de baixo desenhado na thread), 1.0.4 o app de teste de video e
# 1.0.5 a leva 5 (interpolacao polifasica no DSP e coracao truncado como no jogo),
# 1.0.6 a leva 6 (traco no lugar de numero negativo enquanto o WRAM nao carrega),
# 1.0.7 a leva 7 (halt salta direto ao proximo evento do PPU ou do timer, em vez
# de girar de 32 em 32 ciclos), 1.0.8 a leva 8 (a aba MAPA decide mundo x dungeon
# pelo grupo, entao a abertura do jogo nao fica sem mapa), 1.0.15 a taxa do canal
# do ndsp casada com a producao (fim da deriva de audio), 1.1.0 a quarta aba
# CONFIG com o seletor de idioma e o hud.cfg no cartao SD e 1.2.0 a tela de
# abertura com a triforce, no lugar do painel de log dos 10 s iniciais.
# O makerom recusa micro acima de 15, entao a leva que passa do 1.0.15 sobe o
# minor: 1.1.0 e o port com o seletor de idioma, 1.2.0 a abertura com a triforce, 1.4.0 a triforce que fica ate o jogo comecar e 1.5.0 a triforce acesa na tela de baixo ate o jogador escolher o arquivo.
# 1.5.7 a correcao do artefato da transicao (emissor do recompilador) e 1.5.8 o
# ritmo de quadro (um quadro por VBlank, com o LCD ligado ou desligado) com o
# atraso de som cortado de 176 ms para ~33 ms. 1.5.9 e a janela larga opcional
# (GBRT_VIEW_W=240, ver abaixo). 1.6.0 e o menu novo do Ages: rodape GEAR/ITEMS,
# GEAR como visao geral somente leitura, RINGS como subpagina de ITEMS e CONFIG
# dentro de GEAR. 1.6.1 acrescenta lr_swap no hud.cfg para aparelhos que entregam
# L e R invertidos, e registra no log cada pressao de L/R com o bit cru do HID.
# O numero aparece em Ajustes do aparelho e serve para saber qual build esta
# instalado sem abrir o jogo. A versao que aparece la e o u16 do TMD, no formato
# 3DS (major<<10 | minor<<4 | micro); o makerom 0.19 grava so (major<<10 | micro)
# e descarta o minor, entao o .cia e corrigido depois de empacotado por
# tools/cia_versao.mjs (senao todo build aparece como 1.0.x).
VERSAO_MINOR="${VERSAO_MINOR:-6}"
VERSAO_MICRO="${VERSAO_MICRO:-1}"

mkdir -p "$OUT"

# O backend de 3DS e mantido em platform3ds/platform_3ds.c (o runtime e um
# submodulo do projeto upstream). Copia antes de compilar.
cp "$ROOT/platform3ds/platform_3ds.c" "$ROOT/gbrecomp/runtime/src/platform_3ds.c"

if [ "$TARGET" = "test" ]; then
    SRC="$ROOT/platform3ds/test"
    BUILD="$SRC/build"
    ELF="video_test.elf"
    NAME="video_test"
    TITLE="Oracle test"
    DESC="Teste de tela do port Oracle"
    ICONE_ARQ="icon-test.png"
elif [ "$TARGET" = "ages" ] || [ "$TARGET" = "seasons" ]; then
    SRC="$ROOT/platform3ds"
    BUILD="$ROOT/build-3ds-$TARGET"
    ELF="oracle_of_${TARGET}.elf"
    NAME="oracle_of_${TARGET}"
    if [ "$TARGET" = "ages" ]; then
        TITLE="Oracle of Ages"
        DESC="Oracle of Ages recompilado para 3DS"
        ICONE_ARQ="icon-ages.png"
    else
        TITLE="Oracle of Seasons"
        DESC="Oracle of Seasons recompilado para 3DS"
        ICONE_ARQ="icon-seasons.png"
    fi
else
    echo "alvo invalido: $TARGET (use test, ages ou seasons)"
    exit 2
fi

# A ponte de controle (B espada, R escudo, X/Y itens) mora em
# platform3ds/control_bridge.c e e chamada de dentro do C gerado. O C gerado
# nao vai para o git, entao o patch e reaplicado a cada build. O script falha
# alto se os pontos esperados sumirem, para nao gerar um binario sem a ponte.
if [ "$TARGET" = "ages" ] || [ "$TARGET" = "seasons" ]; then
    "$NODE" "$ROOT/platform3ds/aplica-ponte-controle.mjs" \
        "$ROOT/$TARGET/oracle_of_$TARGET.c" "$TARGET" || exit 1
fi

# Icone da tela inicial (SMDH, 48x48). Gerado por tools/generate-cia-icons.mjs a
# partir do proprio sprite do jogo; cai no icone padrao do libctru se faltar.
ICONE="$ROOT/platform3ds/cia/$ICONE_ARQ"
if [ ! -f "$ICONE" ]; then
    ICONE="$DEVKITPRO/libctru/default_icon.png"
    echo "aviso: icone proprio ausente, usando o padrao do libctru"
fi

if [ "${SKIP_CLEAN:-0}" = "1" ] && [ -f "$BUILD/build.ninja" ]; then
    echo "SKIP_CLEAN=1: reaproveitando $BUILD (ninja so refaz o que mudou)"
else
    rm -rf "$BUILD"
fi
mkdir -p "$BUILD"
cd "$BUILD" || exit 9

# Largura do PPU: 160 e o port normal (240x216 no centro, escala 3/2) e 240 e a
# janela larga (400x240 inteiros, 240x144 ampliado por 5/3). Vem de GBRT_VIEW_W
# no ambiente ou de -DGBRT_VIEW_W=... no EXTRA_CMAKE. O padrao 160 vai sempre na
# linha do cmake: sem isso o cache do build-3ds-ages guarda o 240 de uma build
# anterior e o proximo build sai largo sem avisar. O EXTRA_CMAKE que fala de
# GBRT_VIEW_W (em qualquer forma) ganha do ambiente.
VIEW_W="${GBRT_VIEW_W:-160}"
case "${EXTRA_CMAKE:-}" in
    *GBRT_VIEW_W*) VIEW_W="" ;;
esac
VIEW_ARG=""
if [ "$TARGET" != "test" ] && [ -n "$VIEW_W" ]; then
    VIEW_ARG="-DGBRT_VIEW_W=$VIEW_W"
fi

# O PPU_TIME fica desligado por padrao. Ligado, ele le o relogio por scanline e
# custa cerca de 1 ms por quadro; no Azahar isso empurra o trabalho de 16,2 ms
# para 17,2 ms, contra um orcamento de 16,68 ms, e o jogo cai de 45-58 fps para
# 30 fps. As linhas "fases:", "quadro:" e "hud:" saem do log com a opcao
# desligada; "ppu:" e "interp:" dependem dela. O pior quadro ("lento:" e
# "lento-pior:") e o tempo de SD pedem PPU_TIME ou o LENTO, que mede so os
# quadros lentos e custa uma comparacao por quadro. Para diagnostico:
# GBRT_PPU_TIME_BUILD=ON ou GBRT_LENTO_BUILD=ON no ambiente, ou
# -DGBRT_PPU_TIME_BUILD=ON / -DGBRT_LENTO_BUILD=ON no EXTRA_CMAKE (o EXTRA_CMAKE
# entra depois e ganha).
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
      -DGAME="$TARGET" \
      -DGBRT_OPT="${GBRT_OPT:--O2}" \
      -DGBRT_LTO="${GBRT_LTO:-OFF}" \
      -DGBRT_PPU_TIME_BUILD="${GBRT_PPU_TIME_BUILD:-OFF}" \
      -DGBRT_LENTO_BUILD="${GBRT_LENTO_BUILD:-OFF}" \
      -DGBRT_PROFILE_BUILD="${GBRT_PROFILE_BUILD:-OFF}" \
      ${EXTRA_CMAKE:-} \
      ${VIEW_ARG} \
      "$SRC" > cfg.log 2>&1 || { echo "FALHOU configurar"; cat cfg.log; exit 1; }

ninja > build.log 2>&1 || { echo "FALHOU compilar"; grep -E "error|Error" build.log | head -30; exit 1; }

# Trava contra o bug do build 1.0.0: o main() gerado pelo recompilador so monta
# o laco do jogo quando existe plataforma. Se a macro nao entrar no build (era o
# caso do 3DS, que so definia GB_HAS_SDL2), o binario roda uma vez, imprime e
# volta para a tela inicial do aparelho, sem erro nenhum. Aqui o build falha
# alto em vez de gerar um .cia que nao abre.
if ! "$DEVKITARM/bin/arm-none-eabi-objdump" -d --disassemble=main "$ELF" 2>/dev/null \
        | grep -q 'gb_platform_poll_events'; then
    echo "FALHOU: main() sem laco de plataforma (gb_platform_poll_events ausente)."
    echo "        Confira GB_PLATFORM_3DS / GB_HAS_SDL2 no main gerado."
    exit 1
fi
echo "main: laco do port presente"

smdhtool --create "$TITLE" "$DESC" "dsh" \
    "$ICONE" "$OUT/$NAME.smdh" > /dev/null
3dsxtool "$ELF" "$OUT/$NAME.3dsx" --smdh="$OUT/$NAME.smdh"
ls -l "$OUT/$NAME.3dsx"

# .cia para instalar pelo FBI. makerom nao vem no devkitPro; aponte MAKEROM
# para o seu, ou o script entrega so o .3dsx.
MK="${MAKEROM:-/c/dev/tools/makerom/makerom.exe}"
if [ -f "$MK" ]; then
    mkdir -p romfs
    # Identidade propria por jogo: com o mesmo UniqueId o segundo .cia instalado
    # pelo FBI sobrescreve o primeiro na tela inicial.
    if [ "$TARGET" = "ages" ]; then
        UID_GAME=0xF0A15; PCODE="CTR-P-ORAG"; NOME_LONGO="Oracle of Ages"
    elif [ "$TARGET" = "test" ]; then
        # Identidade propria: com a do Seasons o .cia de teste sobrescreveria o
        # jogo na tela inicial do 3DS.
        UID_GAME=0xF0A17; PCODE="CTR-P-ORTE"; NOME_LONGO="Oracle video test"
    else
        UID_GAME=0xF0A16; PCODE="CTR-P-ORSE"; NOME_LONGO="Oracle of Seasons"
    fi
    RSF="$BUILD/project.rsf"
    sed -E \
        -e "s@^  Title +: .*@  Title                   : \"$NOME_LONGO\"@" \
        -e "s@^  ProductCode +: .*@  ProductCode             : \"$PCODE\"@" \
        -e "s@^  UniqueId +: .*@  UniqueId                : $UID_GAME # $NOME_LONGO@" \
        "$ROOT/platform3ds/cia/project.rsf" > "$RSF"
    grep -E 'UniqueId|ProductCode' "$RSF"
    arm-none-eabi-strip -o "$NAME.stripped.elf" "$ELF"
    "$MK" -f cia -o "$OUT/$NAME.cia" \
          -rsf "$RSF" \
          -target t -exefslogo \
          -elf "$NAME.stripped.elf" \
          -icon "$OUT/$NAME.smdh" \
          -major 1 -minor "$VERSAO_MINOR" -micro "$VERSAO_MICRO" > cia.log 2>&1 \
      || { echo "FALHOU empacotar .cia"; tail -20 cia.log; exit 1; }
    ls -l "$OUT/$NAME.cia"
    # O makerom grava (major << 10) | micro no campo de versao (descarta o
    # minor). Regrava o u16 no TMD e no ticket no formato 3DS de verdade, para
    # Ajustes mostrar 1.5.8 em vez de 1.0.8. Nao mexe em tamanho nem em assinatura.
    NODE="${NODE:-/c/Program Files/nodejs/node.exe}"
    "$NODE" "$ROOT/tools/cia_versao.mjs" "$OUT/$NAME.cia" 1 "$VERSAO_MINOR" "$VERSAO_MICRO" \
        || { echo "FALHOU gravar a versao no .cia"; exit 1; }
    echo "OK: $OUT/$NAME.cia"
else
    echo "aviso: makerom ausente em $MK, so .3dsx foi gerado"
fi

echo "OK: $OUT/$NAME.3dsx"
