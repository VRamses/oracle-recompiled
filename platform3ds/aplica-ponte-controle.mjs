#!/usr/bin/env node
/*
 * aplica-ponte-controle.mjs - injeta as duas chamadas da ponte no C gerado.
 *
 * O C gerado pelo gbrecomp nao vai para o git. Em vez de mexer no recompilador,
 * este script acha a funcao checkUseItems do Ages (06:48b3) e chama a ponte:
 *   - no inicio, antes de o jogo ler wInventoryA/B e criar os itens nativos;
 *   - no fim (loc_4932), depois de o jogo ter limpado e atualizado os pais.
 *
 * Uso: node platform3ds/aplica-ponte-controle.mjs <arquivo .c> <ages|seasons>
 *
 * O patch e idempotente e falha alto se o C gerado nao tiver os pontos
 * esperados, para nunca compilar um binario achando que a ponte entrou.
 */
import { readFileSync, writeFileSync } from 'node:fs'

const [, , arquivo, jogo] = process.argv

if (!arquivo || !jogo) {
    console.error('uso: node aplica-ponte-controle.mjs <arquivo.c> <ages|seasons>')
    process.exit(2)
}

if (jogo === 'seasons') {
    console.log('ponte-controle: Seasons fica no modelo antigo; nada a injetar')
    process.exit(0)
}
if (jogo !== 'ages') {
    console.error(`jogo desconhecido: ${jogo}`)
    process.exit(2)
}

const marcador = '/* ponte-controle: ages v1 */'
let texto = readFileSync(arquivo, 'utf8')
const eol = texto.includes('\r\n') ? '\r\n' : '\n'

if (texto.includes(marcador)) {
    console.log(`ponte-controle: ${arquivo} ja estava com o patch do Ages`)
    process.exit(0)
}

const inicio = texto.indexOf('/* Function at 06:48b3 */')
if (inicio < 0) {
    console.error('ponte-controle: nao achei a funcao 06:48b3 (checkUseItems) no C gerado')
    process.exit(1)
}
const seguinte = texto.indexOf('/* Function at ', inicio + 1)
const fim = seguinte < 0 ? texto.length : seguinte
let bloco = texto.slice(inicio, fim)

if (!bloco.includes('static void func_06_48b3(GBContext* ctx)')) {
    console.error('ponte-controle: 06:48b3 nao e func_06_48b3 no C gerado')
    process.exit(1)
}

const antes = `${eol}loc_48b3:${eol}`
const depois = `${eol}loc_4932:${eol}`
if (!bloco.includes(antes) || !bloco.includes(depois)) {
    console.error('ponte-controle: rotulos loc_48b3/loc_4932 ausentes no C gerado')
    process.exit(1)
}

const chamadaAntes =
    antes +
    '#if defined(GB_PLATFORM_3DS)' + eol +
    '    oracle_control_bridge_before_items(ctx);' + eol +
    '#endif' + eol
const chamadaDepois =
    depois +
    '#if defined(GB_PLATFORM_3DS)' + eol +
    '    oracle_control_bridge_after_items(ctx);' + eol +
    '#endif' + eol

bloco = bloco.replace(antes, chamadaAntes)
bloco = bloco.replace(depois, chamadaDepois)
texto = texto.slice(0, inicio) + bloco + texto.slice(fim)

const include = '#include "gbrt.h"' + eol
if (!texto.includes(include)) {
    console.error('ponte-controle: include "gbrt.h" ausente no C gerado')
    process.exit(1)
}
texto = texto.replace(
    include,
    include +
        '#if defined(GB_PLATFORM_3DS)' + eol +
        '#include "control_bridge.h"' + eol +
        '#endif' + eol +
        `${marcador}${eol}`
)

writeFileSync(arquivo, texto, 'utf8')
console.log(`ponte-controle: patch do Ages aplicado em ${arquivo}`)
