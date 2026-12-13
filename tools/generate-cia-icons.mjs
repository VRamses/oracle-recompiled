/* generate-cia-icons.mjs
 *
 * Monta o icone 48x48 do SMDH (o que aparece na tela inicial do 3DS e no FBI)
 * a partir dos sprites 16x16 que o proprio jogo usa no menu de itens, que ja
 * estao em platform3ds/hud/hud_item_icons.c.
 *
 * Idade e Seasons usam o mesmo desenho em card creme com moldura dourada, que
 * e o desenho do nosso menu da tela de baixo: espada no Ages, cajado das
 * estacoes no Seasons, harpa no build de teste.
 *
 * Saida: platform3ds/cia/icon-ages.png, icon-seasons.png, icon-test.png.
 * PNG 8 bits RGB escrito a mao (zlib do node + CRC32), sem dependencia externa.
 */

import { readFileSync, writeFileSync } from "node:fs";
import { deflateSync } from "node:zlib";
import path from "node:path";
import { fileURLToPath } from "node:url";

const RAIZ = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const FONTE = path.join(RAIZ, "platform3ds", "hud", "hud_item_icons.c");
const SAIDA = path.join(RAIZ, "platform3ds", "cia");

const src = readFileSync(FONTE, "utf8");

/* ---------- paletas ---------------------------------------------------- */
function paletas(jogo) {
  const ini = src.indexOf(`hud_icone_paletas_${jogo}[HUD_ICONE_PALETAS][4] = {`);
  const fim = src.indexOf("};", ini);
  const bloco = src.slice(ini, fim);
  const lista = [];
  for (const m of bloco.matchAll(/\{([^}]*)\}/g)) {
    const cores = m[1]
      .split(",")
      .map((s) => s.trim())
      .filter((s) => s.length > 0)
      .map((s) => parseInt(s, 16));
    if (cores.length === 4) lista.push(cores);
  }
  return lista;
}

/* ---------- icones ---------------------------------------------------- */
function icones(jogo) {
  const ini = src.indexOf(`hud_icones_${jogo}[104] = {`);
  const fim = src.indexOf("\n};", ini);
  const bloco = src.slice(ini, fim);
  const lista = [];
  for (const m of bloco.matchAll(/\{\s*0x([0-9A-Fa-f]{2})\s*,\s*\{([^}]*)\}/g)) {
    const pal = parseInt(m[1], 16);
    const pix = m[2]
      .split(",")
      .map((s) => s.trim())
      .filter((s) => s.length > 0)
      .map((s) => Number(s));
    if (pix.length !== 256) {
      throw new Error(`${jogo}: entrada com ${pix.length} pixels`);
    }
    lista.push({ pal, pix });
  }
  return lista;
}

/* ---------- cor ------------------------------------------------------- */
function rgb565(c) {
  const r = ((c >> 11) & 0x1f) * 255 / 31;
  const g = ((c >> 5) & 0x3f) * 255 / 63;
  const b = (c & 0x1f) * 255 / 31;
  return [Math.round(r), Math.round(g), Math.round(b)];
}

/* card creme e moldura dourada do nosso menu (mesmos valores do hud_itens.c) */
const CREME = rgb565(0xff58);
const DOURADO = rgb565(0xeea8);
const ESCURO = rgb565(0x2903);

/* ---------- PNG ------------------------------------------------------- */
const TABELA_CRC = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; ++n) {
    let c = n;
    for (let k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (const b of buf) c = TABELA_CRC[(c ^ b) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function chunk(tipo, dados) {
  const tam = Buffer.alloc(4);
  tam.writeUInt32BE(dados.length);
  const corpo = Buffer.concat([Buffer.from(tipo, "ascii"), dados]);
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(corpo));
  return Buffer.concat([tam, corpo, crc]);
}

function escrevePng(caminho, largura, altura, pixels) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(largura, 0);
  ihdr.writeUInt32BE(altura, 4);
  ihdr[8] = 8; /* bits por canal */
  ihdr[9] = 2; /* RGB */
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;
  const linhas = [];
  for (let y = 0; y < altura; ++y) {
    const linha = Buffer.alloc(1 + largura * 3);
    linha[0] = 0; /* filtro nenhum */
    for (let x = 0; x < largura; ++x) {
      const p = pixels[y * largura + x];
      linha[1 + x * 3] = p[0];
      linha[2 + x * 3] = p[1];
      linha[3 + x * 3] = p[2];
    }
    linhas.push(linha);
  }
  const idat = deflateSync(Buffer.concat(linhas), { level: 9 });
  const png = Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk("IHDR", ihdr),
    chunk("IDAT", idat),
    chunk("IEND", Buffer.alloc(0)),
  ]);
  writeFileSync(caminho, png);
  return png.length;
}

/* ---------- montagem --------------------------------------------------- */
const LADO = 48;
const MIOLO = LADO - 6; /* area util entre a moldura e a linha escura: 42 */

function monta(jogo, id, arquivo) {
  const pals = paletas(jogo);
  const itens = icones(jogo);
  const item = itens[id];
  if (!item || item.pal === 0xff) throw new Error(`${jogo}: id ${id} sem icone`);
  const pal = pals[item.pal];
  if (!pal) throw new Error(`${jogo}: paleta ${item.pal} inexistente`);

  /* caixa do desenho dentro do tile de 16x16 */
  let x0 = 16, y0 = 16, x1 = -1, y1 = -1;
  for (let y = 0; y < 16; ++y) {
    for (let x = 0; x < 16; ++x) {
      if (item.pix[y * 16 + x] === 0) continue;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      if (y > y1) y1 = y;
    }
  }
  if (x1 < 0) throw new Error(`${jogo}: id ${id} sem pixel desenhado`);
  const cx = (x0 + x1 + 1) / 2;
  const cy = (y0 + y1 + 1) / 2;

  /* maior zoom inteiro que ainda deixa o desenho inteiro dentro do miolo */
  const larg = x1 - x0 + 1;
  const alt = y1 - y0 + 1;
  let ZOOM = 1;
  for (const s of [4, 3, 2]) {
    if (larg * s <= MIOLO && alt * s <= MIOLO) {
      ZOOM = s;
      break;
    }
  }
  console.log(
    `   caixa do sprite: x ${x0}..${x1}, y ${y0}..${y1}, centro ${cx} x ${cy}, ` +
      `${larg} x ${alt} px em ${ZOOM}x`
  );

  const px = [];
  for (let y = 0; y < LADO; ++y) {
    for (let x = 0; x < LADO; ++x) {
      /* moldura dourada de 2 px, linha escura de 1 px, miolo creme */
      const borda = x < 2 || y < 2 || x >= LADO - 2 || y >= LADO - 2;
      const linha = x === 2 || y === 2 || x === LADO - 3 || y === LADO - 3;
      if (borda) {
        px.push(DOURADO);
      } else if (linha) {
        px.push(ESCURO);
      } else {
        /* sprite centralizado pela caixa do desenho (o sprite do jogo nem
         * sempre ocupa os 16x16 inteiros: a espada, por exemplo, fica encostada
         * na esquerda) e cortado pelo miolo creme. */
        const sx = Math.floor(cx + (x + 0.5 - LADO / 2) / ZOOM);
        const sy = Math.floor(cy + (y + 0.5 - LADO / 2) / ZOOM);
        if (sx >= 0 && sx < 16 && sy >= 0 && sy < 16) {
          const idx = item.pix[sy * 16 + sx];
          px.push(idx === 0 ? CREME : rgb565(pal[idx]));
        } else {
          px.push(CREME);
        }
      }
    }
  }
  const bytes = escrevePng(arquivo, LADO, LADO, px);
  console.log(`${arquivo.split("\\").pop()}: 48x48, ${bytes} B, ${jogo} id 0x${id.toString(16).padStart(2, "0")} paleta ${item.pal}`);
}

const nomes = {};
for (const m of readFileSync(`${RAIZ}\\platform3ds\\hud\\hud_item_names.c`, "utf8").matchAll(
  /"([^"]*)",\s*\/\* \$([0-9A-Fa-f]{2})/g
)) {
  nomes[parseInt(m[2], 16)] = m[1];
}

for (const [jogo, id, alvo] of [
  ["ages", 0x05, "icon-ages.png"],
  ["seasons", 0x07, "icon-seasons.png"],
  ["ages", 0x11, "icon-test.png"],
]) {
  monta(jogo, id, `${SAIDA}\\${alvo}`);
  console.log(`   item: ${nomes[id]}`);
}
