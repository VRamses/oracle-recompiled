// Gera hud_item_names.c/.h a partir do enum de treasures do desmonte
// (Stewmath/oracles-disasm). Os nomes saem do identificador (CANE_OF_SOMARIA ->
// "CANE OF SOMARIA"); nada e decodificado da ROM.
import { readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const RAIZ = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const DISASM = process.env.ORACLES_DISASM || path.join(RAIZ, 'oracles-disasm');
const ORIGEM = path.join(DISASM, 'constants/common/treasure.s');
const saidaC = path.join(RAIZ, 'platform3ds/hud/hud_item_names.c');
const saidaH = path.join(RAIZ, 'platform3ds/hud/hud_item_names.h');

const linhas = readFileSync(ORIGEM, 'utf8').split(/\r?\n/);
const itens = new Map();

for (const l of linhas) {
    const m = l.match(/^\s*TREASURE_([A-Za-z0-9_]+)\s+db\s*;\s*\$([0-9a-fA-F]{2})/);
    if (!m) continue;
    const id = parseInt(m[2], 16);
    if (itens.has(id)) continue;
    itens.set(id, m[1]);
}

const ids = [...itens.keys()].sort((a, b) => a - b);
console.log(`achados ${ids.length} ids, de ${Math.min(...ids)} a ${Math.max(...ids)}`);

// Nome curto e legivel: identificador sem prefixo, sublinhado vira espaco,
// e os nomes "numericos" (TREASURE_10, TREASURE_1a) viram o id em hexadecimal.
function nomeCurto(ident, id) {
    if (/^[0-9a-f]{2}$/i.test(ident)) return `ITEM ${id.toString(16).toUpperCase().padStart(2, '0')}`;
    const mapa = {
        SWITCH_HOOK_HELPER: 'HOOK HELPER',
        SWITCH_HOOK_CHAIN: 'HOOK CHAIN',
        MINECART_COLLISION: 'MINECART',
        CANE_OF_SOMARIA: 'CANE SOMARIA',
        ROD_OF_SEASONS: 'ROD SEASONS',
        MAGNET_GLOVES: 'MAGNET GLOVE',
        BIGGORON_SWORD: 'BIGGORON SW',
        SEED_SATCHEL: 'SATCHEL',
        TUNE_OF_ECHOES: 'ECHOES TUNE',
        TUNE_OF_CURRENTS: 'CURRENTS TN',
        TUNE_OF_AGES: 'AGES TUNE',
        EMBER_SEEDS: 'EMBER SEED',
        SCENT_SEEDS: 'SCENT SEED',
        PEGASUS_SEEDS: 'PEGASUS SD',
        GALE_SEEDS: 'GALE SEED',
        MYSTERY_SEEDS: 'MYSTERY SD',
        FOOLS_ORE: 'FOOLS ORE',
        PIECE_OF_HEART: 'HEART PIECE',
        HEART_CONTAINER: 'HEART CONT',
        MAP: 'DUNGEON MAP',
        COMPASS: 'COMPASS',
        SMALL_KEY: 'SMALL KEY',
        BOSS_KEY: 'BOSS KEY',
        FIRST_KEY: 'FIRST KEY',
    };
    if (mapa[ident]) return mapa[ident];
    return ident.replace(/_/g, ' ');
}

const maxId = Math.max(...ids);
const total = maxId + 1;
const nomes = new Array(total).fill(null).map((_, i) => (itens.has(i) ? nomeCurto(itens.get(i), i) : `ITEM ${i.toString(16).toUpperCase().padStart(2, '0')}`));

const maior = nomes.reduce((a, b) => (b.length > a.length ? b : a), '');
const naoNomeados = ids.filter((i) => /^[0-9a-f]{2}$/i.test(itens.get(i))).length;
console.log(`ids nomeados de verdade: ${ids.length - naoNomeados}, sem nome no desmonte: ${naoNomeados}`);
console.log(`nome mais longo: "${maior}" (${maior.length} chars)`);

const h = `/*
 * hud_item_names.h - nome curto de cada id de treasure do inventario.
 *
 * GERADO a partir do enum TREASURE_* de constants/common/treasure.s do
 * desmonte Stewmath/oracles-disasm (comentario ";\$xx" de cada linha da o id).
 * Nao le ROM: o desmonte e a fonte. Rodar de novo:
 *   node tools/generate-item-names.mjs
 *
 * Ids sem nome no desmonte (TREASURE_10, TREASURE_1a, ...) aparecem como
 * "ITEM xx", para a tela nunca mentir sobre o que nao se sabe.
 */

#ifndef HUD_ITEM_NAMES_H
#define HUD_ITEM_NAMES_H

#define HUD_ITEM_ID_MAX ${maxId}

/* Nome do id 0..HUD_ITEM_ID_MAX; nunca devolve NULL. */
const char* hud_item_nome(int id);

#endif /* HUD_ITEM_NAMES_H */
`;

const linhasC = nomes.map((n, i) => `    "${n}",   /* $${i.toString(16).toUpperCase().padStart(2, '0')} */`);
const c = `/*
 * hud_item_names.c - tabela gerada por tools/generate-item-names.mjs.
 * Fonte: constants/common/treasure.s do desmonte Stewmath/oracles-disasm.
 */

#include "hud_item_names.h"

static const char* const hud_item_nomes[] = {
${linhasC.join('\n')}
};

static const int hud_item_nomes_total =
    (int)(sizeof(hud_item_nomes) / sizeof(hud_item_nomes[0]));

const char* hud_item_nome(int id)
{
    static const char vazio[] = "VAZIO";
    if (id < 0 || id >= hud_item_nomes_total) return vazio;
    if (id == 0) return vazio;          /* TREASURE_NONE */
    return hud_item_nomes[id];
}
`;

writeFileSync(saidaC, c, 'utf8');
writeFileSync(saidaH, h, 'utf8');
console.log(`escrito ${saidaC} (${Buffer.byteLength(c)} B) e ${saidaH}`);
