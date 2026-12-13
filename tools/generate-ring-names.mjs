// Gera hud_ring_names.c/.h com os 64 nomes de anel dos dois jogos.
// Fonte: blocos de texto TX_3040..TX_307F de text/ages/text.yaml e
// text/seasons/text.yaml do desmonte Stewmath/oracles-disasm, na mesma ordem do
// enum de constants/common/rings.s (FRIENDSHIP_RING $00 ate PROTECTION_RING $3F).
// Nada e decodificado da ROM: o desmonte ja tem o texto em ASCII.
import { readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const RAIZ = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const PRIMEIRO = 0x3040;
const QUANTOS = 0x40;
const DISASM = process.env.ORACLES_DISASM || path.join(RAIZ, 'oracles-disasm');
const FONTE = path.join(DISASM, 'text');

// Caracteres que o hud_text sabe desenhar (hud_font_chars em hud.c, mais o
// apostrofo e o ponto que foram acrescentados para os nomes de anel).
const FONTE_CHARS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ :-/'.";

function leNomes(caminho) {
  const linhas = readFileSync(caminho, 'utf8').split(/\r?\n/);
  const mapa = new Map();
  for (let i = 0; i < linhas.length; i++) {
    const m = linhas[i].match(/^\s*-\s+name:\s*TX_([0-9a-fA-F]{4})\s*$/);
    if (!m) continue;
    const idx = parseInt(m[1], 16);
    if (idx < PRIMEIRO || idx >= PRIMEIRO + QUANTOS) continue;
    let j = i + 1;
    while (j < linhas.length && !/^\s+text:\s*\|-/.test(linhas[j])) j++;
    if (j >= linhas.length) continue;
    const partes = [];
    for (let k = j + 1; k < linhas.length; k++) {
      const l = linhas[k];
      if (l.trim() === '') break;
      if (!/^\s{4,}/.test(l)) break;
      partes.push(l.trim());
    }
    mapa.set(idx, partes.join(' ').trim());
  }
  return mapa;
}

let falhas = 0;
const jogos = {};
for (const nome of ['ages', 'seasons']) {
  const t = leNomes(`${FONTE}/${nome}/text.yaml`);
  const faltando = [];
  for (let i = 0; i < QUANTOS; i++) if (!t.has(PRIMEIRO + i)) faltando.push('TX_' + (PRIMEIRO + i).toString(16));
  if (faltando.length) { console.log(`${nome}: FALTOU ${faltando.join(',')}`); falhas++; }
  jogos[nome] = Array.from({ length: QUANTOS }, (_, i) => (t.get(PRIMEIRO + i) || '').toUpperCase());
  console.log(`${nome}: ${QUANTOS - faltando.length}/64 nomes de anel`);
}

// Confere que todo caractere dos 128 nomes cabe na fonte do HUD.
const usados = new Set();
for (const nome of Object.keys(jogos)) for (const n of jogos[nome]) for (const c of n) usados.add(c);
const fora = [...usados].filter((c) => !FONTE_CHARS.includes(c));
console.log(`caracteres usados nos nomes: ${[...usados].sort().join('')}`);
if (fora.length) { console.log(`FALHOU: fora da fonte do HUD: ${JSON.stringify(fora.join(''))}`); falhas++; }

const maior = Object.values(jogos).flat().reduce((a, b) => (b.length > a.length ? b : a), '');
console.log(`nome mais longo: "${maior}" (${maior.length} chars)`);

// O unico nome que difere de verdade entre os dois jogos: 0x32. No Ages e
// "Dbl. Edged Ring", no Seasons e "Dbl. Edge Ring" (conferido no texto dos
// dois desmontes). O resto da tabela e igual.
const esperados = [
  [0x00, { ages: 'Friendship Ring', seasons: 'Friendship Ring' }],
  [0x01, { ages: 'Power Ring L-1', seasons: 'Power Ring L-1' }],
  [0x0b, { ages: "Expert's Ring", seasons: "Expert's Ring" }],
  [0x32, { ages: 'Dbl. Edged Ring', seasons: 'Dbl. Edge Ring' }],
  [0x38, { ages: '100th Ring', seasons: '100th Ring' }],
  [0x3f, { ages: 'Protection Ring', seasons: 'Protection Ring' }],
];
for (const [i, porJogo] of esperados) {
  for (const nome of Object.keys(jogos)) {
    const v = jogos[nome][i];
    const esperado = porJogo[nome].toUpperCase();
    if (v !== esperado) {
      console.log(`FALHOU ${nome} 0x${i.toString(16)}: "${v}" != "${esperado}"`);
      falhas++;
    }
  }
}

const linhasC = (lista) => lista.map((n, i) => `    "${n}",   /* $${i.toString(16).toUpperCase().padStart(2, '0')} */`).join('\n');

const h = `/*
 * hud_ring_names.h - nome de cada um dos 64 aneis, por jogo.
 *
 * GERADO por tools/generate-ring-names.mjs. Fonte: blocos de texto
 * TX_3040..TX_307F de text/<jogo>/text.yaml do desmonte Stewmath/oracles-disasm,
 * na ordem do enum de constants/common/rings.s. Nao le ROM.
 *
 * Uma diferenca real entre os jogos foi preservada: 0x32 e "DBL. EDGED RING"
 * no Ages e "DBL. EDGE RING" no Seasons.
 */

#ifndef HUD_RING_NAMES_H
#define HUD_RING_NAMES_H

#define HUD_ANEL_TOTAL 64

/* jogo: 0 = Ages, 1 = Seasons. Nome do anel 0..63; nunca devolve NULL. */
const char* hud_anel_nome(int jogo, int id);

#endif /* HUD_RING_NAMES_H */
`;

const c = `/*
 * hud_ring_names.c - tabela gerada por tools/generate-ring-names.mjs.
 * Fonte: text/ages/text.yaml e text/seasons/text.yaml do desmonte
 * Stewmath/oracles-disasm (TX_3040..TX_307F).
 */

#include "hud_ring_names.h"

static const char* const hud_aneis_ages[HUD_ANEL_TOTAL] = {
${linhasC(jogos.ages)}
};

static const char* const hud_aneis_seasons[HUD_ANEL_TOTAL] = {
${linhasC(jogos.seasons)}
};

const char* hud_anel_nome(int jogo, int id)
{
    static const char vazio[] = "?";
    const char* const* tabela;

    if (id < 0 || id >= HUD_ANEL_TOTAL) return vazio;
    if (jogo == 0) tabela = hud_aneis_ages;
    else if (jogo == 1) tabela = hud_aneis_seasons;
    else return vazio;
    return tabela[id];
}
`;

writeFileSync(path.join(RAIZ, 'platform3ds/hud/hud_ring_names.c'), c, 'utf8');
writeFileSync(path.join(RAIZ, 'platform3ds/hud/hud_ring_names.h'), h, 'utf8');
console.log(`escrito hud_ring_names.c (${Buffer.byteLength(c)} B) e hud_ring_names.h (${Buffer.byteLength(h)} B)`);
console.log(falhas ? `RESULTADO: falhou (${falhas})` : 'RESULTADO: 64 nomes por jogo, todos na fonte do HUD');
process.exit(falhas ? 1 : 0);
