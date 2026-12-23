/* generate-ring-icons.mjs
 *
 * Gera a arte 16x16 dos 64 aneis de Oracle of Ages para o HUD do port 3DS a
 * partir do JSON da lista de aneis do Vasu (aneis_64.json).
 *
 * Uso:
 *   node tools/generate-ring-icons.mjs <aneis_64.json>
 *   node tools/generate-ring-icons.mjs <aneis_64.json> --out-hud <dir>
 *   node tools/generate-ring-icons.mjs <aneis_64.json> --provas <dir>
 *
 * Sem --out-hud, grava em platform3ds/hud/ (relativo a este script). Com
 * --provas, grava tambem as duas folhas de contato 8x8 dos 64 icones, 3x,
 * numerados, uma sobre creme (#F8E098) e outra sobre roxo escuro (#401040).
 *
 * Sem caminho absoluto fixo: o JSON e os diretorios vem da linha de comando.
 * Saida deterministica, sem data nem hora. Node puro (zlib para o PNG).
 *
 * Regras da arte:
 *   - O fundo real e o branco #F8F8F8 da paleta, nao necessariamente o
 *     indice 0: no Victory Ring (id 54) o indice 0 e preto e o branco e o 1.
 *   - Transparente e so o branco #F8F8F8 conectado as quatro bordas (flood
 *     fill); brancos internos do aro e a arte preta sao preservados.
 *   - Transparencia e marcada com o nibble 0xF; os demais nibbles sao o
 *     indice original na paleta do icone. 4 bpp, nibble alto primeiro.
 *   - RGB565: (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3).
 *
 * A arte e do jogo, extraida como dado, e nao desenhada por nos; o repositorio
 * nao guarda ROM. Mesma precedencia dos icones de item (hud_item_icons.c).
 */

import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { deflateSync } from "node:zlib";
import path from "node:path";
import { fileURLToPath } from "node:url";

const RAIZ = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const HUD_PADRAO = path.join(RAIZ, "platform3ds", "hud");

const LADO = 16;
const TOTAL = 64;
const CORES = 8; /* HUD_ANEL_CORES: cabem ate 7 cores + o nibble 0xF */
const TRANSPARENTE = 0xf;
const LADO_BYTES = (LADO * LADO) / 2;
const BRANCO_FUNDO = "#F8F8F8";
const CORES_MIN = 1;
const CORES_MAX = CORES - 1;

/* Creme e roxo escuro medidos no HUD do Ages (hud_ages.c: AG_CREME e
 * AG_ROXO_ESC). O creme tambem e a cor #F8E098 que aparece nas paletas. */
const FUNDO_CREME = "#F8E098";
const FUNDO_ROXO = "#401040";
const CREME = [248, 224, 152];
const ROXO = [64, 16, 64];

/* Conferencia da formula RGB565 contra a paleta medida do HUD. */
const ANCORAS_RGB565 = [
  ["#F8F8F8", 0xffdf],
  ["#101010", 0x1082],
  ["#F8E098", 0xff13],
  ["#C84880", 0xca50],
  ["#682868", 0x694d],
  ["#401040", 0x4088],
  ["#F8C040", 0xfe08],
  ["#20B850", 0x25ca],
  ["#F88818", 0xfc43],
  ["#2890F8", 0x2c9f],
];

function falha(msg) {
  console.error("erro: " + msg);
  process.exit(1);
}

/* ---------- argumentos -------------------------------------------------- */
function leArgs(argv) {
  const opcoes = { json: null, outHud: HUD_PADRAO, provas: null };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === "--out-hud" || a === "--provas") {
      const valor = argv[++i];
      if (!valor) falha(a + " precisa de um diretorio");
      const destino = path.resolve(process.cwd(), valor);
      if (a === "--out-hud") opcoes.outHud = destino;
      else opcoes.provas = destino;
    } else if (a === "--ajuda" || a === "-h") {
      console.log(
        "uso: node tools/generate-ring-icons.mjs <aneis_64.json> " +
          "[--out-hud <dir>] [--provas <dir>]"
      );
      process.exit(0);
    } else if (a.startsWith("--")) {
      falha("opcao desconhecida: " + a);
    } else if (opcoes.json === null) {
      opcoes.json = path.resolve(process.cwd(), a);
    } else {
      falha("argumento sobrando: " + a);
    }
  }
  if (opcoes.json === null) {
    falha("informe o JSON de entrada (aneis_64.json)");
  }
  return opcoes;
}

/* ---------- cor --------------------------------------------------------- */
function hexParaRgb(hex, onde) {
  const m = /^#([0-9A-Fa-f]{6})$/.exec(String(hex));
  if (!m) falha(`${onde}: cor invalida "${hex}" (esperava #RRGGBB)`);
  return [
    parseInt(m[1].slice(0, 2), 16),
    parseInt(m[1].slice(2, 4), 16),
    parseInt(m[1].slice(4, 6), 16),
  ];
}

function rgb565(rgb) {
  return ((rgb[0] >> 3) << 11) | ((rgb[1] >> 2) << 5) | (rgb[2] >> 3);
}

function hex565(hex, onde) {
  return rgb565(hexParaRgb(hex, onde));
}

function rgb565Para888(v) {
  const r5 = (v >> 11) & 0x1f;
  const g6 = (v >> 5) & 0x3f;
  const b5 = v & 0x1f;
  return [
    Math.round((r5 * 255) / 31),
    Math.round((g6 * 255) / 63),
    Math.round((b5 * 255) / 31),
  ];
}

function cor565Texto(v) {
  return "0x" + v.toString(16).toUpperCase().padStart(4, "0");
}

/* ---------- leitura e derivacao dos icones ------------------------------ */
function derivaIcone(item, id) {
  const onde = `anel ${id}`;
  if (!item || typeof item !== "object") falha(`${onde}: item invalido`);
  if (!Array.isArray(item.paleta)) falha(`${onde}: paleta ausente`);
  const n = item.paleta.length;
  if (n < CORES_MIN || n > CORES_MAX) {
    falha(`${onde}: paleta com ${n} cores (esperava ${CORES_MIN}..${CORES_MAX})`);
  }

  const paleta = [];
  const contagem = new Array(n).fill(0);
  const vistas = new Set();
  for (let i = 0; i < n; i++) {
    const entrada = item.paleta[i];
    if (!Array.isArray(entrada) || entrada.length !== 2) {
      falha(`${onde}: paleta[${i}] deve ser [hex, contagem]`);
    }
    const hex = String(entrada[0]).toUpperCase();
    const rgb = hexParaRgb(hex, `${onde} paleta[${i}]`);
    if (vistas.has(hex)) falha(`${onde}: cor repetida ${hex}`);
    vistas.add(hex);
    const quantidade = entrada[1];
    if (!Number.isInteger(quantidade) || quantidade < 0) {
      falha(`${onde}: contagem invalida em paleta[${i}]`);
    }
    paleta.push({ hex, rgb, quantidade });
  }

  if (!Array.isArray(item.pixels) || item.pixels.length !== LADO) {
    falha(`${onde}: pixels deve ter ${LADO} linhas`);
  }
  const pix = new Uint8Array(LADO * LADO);
  const contado = new Array(n).fill(0);
  for (let y = 0; y < LADO; y++) {
    const linha = item.pixels[y];
    if (!Array.isArray(linha) || linha.length !== LADO) {
      falha(`${onde}: pixels[${y}] deve ter ${LADO} colunas`);
    }
    for (let x = 0; x < LADO; x++) {
      const v = linha[x];
      if (!Number.isInteger(v) || v < 0 || v >= n) {
        falha(`${onde}: pixels[${y}][${x}] = ${v} fora da paleta (0..${n - 1})`);
      }
      pix[y * LADO + x] = v;
      contado[v]++;
    }
  }
  for (let i = 0; i < n; i++) {
    if (contado[i] !== paleta[i].quantidade) {
      falha(
        `${onde}: paleta[${i}] (${paleta[i].hex}) promete ${paleta[i].quantidade} ` +
          `pixels, mas pixels tem ${contado[i]}`
      );
    }
  }

  /* O fundo e o branco #F8F8F8, onde quer que ele esteja na paleta. */
  const idxFundo = paleta.findIndex((c) => c.hex === BRANCO_FUNDO);
  if (idxFundo < 0) {
    falha(`${onde}: paleta sem o fundo ${BRANCO_FUNDO}`);
  }

  /* Flood fill 4-conectado a partir de todas as bordas, so no indice do
   * fundo. O que sobrar do fundo e branco interno e permanece opaco. */
  const transparente = new Uint8Array(LADO * LADO);
  const visitado = new Uint8Array(LADO * LADO);
  const pilha = [];
  const empilha = (x, y) => {
    if (x < 0 || y < 0 || x >= LADO || y >= LADO) return;
    const p = y * LADO + x;
    if (visitado[p] || pix[p] !== idxFundo) return;
    visitado[p] = 1;
    transparente[p] = 1;
    pilha.push([x, y]);
  };
  for (let i = 0; i < LADO; i++) {
    empilha(i, 0);
    empilha(i, LADO - 1);
    empilha(0, i);
    empilha(LADO - 1, i);
  }
  while (pilha.length > 0) {
    const [x, y] = pilha.pop();
    empilha(x - 1, y);
    empilha(x + 1, y);
    empilha(x, y - 1);
    empilha(x, y + 1);
  }

  let removidos = 0;
  let brancosInternos = 0;
  for (let p = 0; p < LADO * LADO; p++) {
    if (transparente[p]) removidos++;
    else if (pix[p] === idxFundo) brancosInternos++;
  }
  if (removidos === 0) {
    falha(`${onde}: nenhum pixel de fundo conectado a borda`);
  }
  if (removidos + brancosInternos !== contado[idxFundo]) {
    falha(`${onde}: contagem de fundo inconsistente`);
  }

  /* 4 bpp, nibble alto primeiro: x par no bit 7..4, x impar no bit 3..0. */
  const pix4bpp = new Uint8Array(LADO_BYTES);
  for (let y = 0; y < LADO; y++) {
    for (let x = 0; x < LADO; x += 2) {
      const a = transparente[y * LADO + x] ? TRANSPARENTE : pix[y * LADO + x];
      const b = transparente[y * LADO + x + 1] ? TRANSPARENTE : pix[y * LADO + x + 1];
      if (
        (a !== TRANSPARENTE && a > CORES_MAX) ||
        (b !== TRANSPARENTE && b > CORES_MAX)
      ) {
        falha(`${onde}: nibble fora da faixa`);
      }
      pix4bpp[y * (LADO / 2) + x / 2] = (a << 4) | b;
    }
  }

  /* Paleta RGB565 na ordem original do JSON; posicoes livres ficam 0. */
  const pal565 = new Array(CORES).fill(0);
  for (let i = 0; i < n; i++) pal565[i] = rgb565(paleta[i].rgb);

  return {
    id,
    nome: String(item.nome ?? ""),
    n,
    idxFundo,
    paleta,
    pal565,
    pix4bpp,
    opacos: LADO * LADO - removidos,
    removidos,
    brancosInternos,
  };
}

function preparaTodos(dados) {
  if (!dados || typeof dados !== "object") falha("JSON invalido");
  if (!Array.isArray(dados.itens)) falha("JSON sem a lista 'itens'");
  if (dados.total !== undefined && dados.total !== TOTAL) {
    falha(`JSON diz total ${dados.total}; esperava ${TOTAL}`);
  }
  const porId = new Array(TOTAL).fill(null);
  for (const item of dados.itens) {
    const id = item ? item.indice : undefined;
    if (!Number.isInteger(id) || id < 0 || id >= TOTAL) {
      falha(`indice invalido no JSON: ${id}`);
    }
    if (porId[id] !== null) falha(`indice ${id} repetido no JSON`);
    porId[id] = item;
  }
  for (let id = 0; id < TOTAL; id++) {
    if (porId[id] === null) falha(`falta o anel ${id} no JSON`);
  }
  return porId.map((item, id) => derivaIcone(item, id));
}

/* ---------- texto para comentarios C ------------------------------------ */
function textoSeguro(s) {
  return String(s)
    .replace(/\*\//g, "* /")
    .replace(/[^\x20-\x7E]/g, "?")
    .replace(/\s+/g, " ")
    .trim();
}

/* ---------- saida C ----------------------------------------------------- */
function geraHeader() {
  return `/* hud_ring_icons.h
 * Arte 16x16 dos 64 aneis de Oracle of Ages para o HUD do port 3DS.
 *
 * GERADO por tools/generate-ring-icons.mjs a partir de aneis_64.json.
 * Nao editar a mao.
 *
 * Proveniencia: os 64 desenhos sao os icones da propria lista de aneis do
 * Ages (wOpenedMenuType=04, wRingMenu_mode=1), transcritos do framebuffer
 * do jogo para o JSON de entrada (16x16, paleta exata por icone). O gerador
 * nao le ROM, nao usa emulador e nao depende de caminho absoluto.
 *
 * Politica de arte (mesma precedencia dos icones de item, hud_item_icons.c):
 * a arte e extraida do jogo como dado, nao e desenhada por nos; o repositorio
 * nao guarda ROM nem bytes de ROM. O desenho continua (c) Nintendo / Capcom.
 *
 * Formato:
 *   - 4 bpp, nibble alto primeiro: x par no bit 7..4, x impar no bit 3..0.
 *   - nibble 0xF = transparente; 0..7 = indice em hud_anel_paletas[id][i].
 *   - Transparente e so o branco #F8F8F8 conectado a borda (flood fill nas
 *     quatro bordas). Brancos internos do aro e a arte preta permanecem.
 *   - O fundo nao tem indice fixo: no Victory Ring (id 54) o indice 0 e
 *     preto e o branco e o indice 1.
 *   - RGB565: (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3).
 */
#ifndef HUD_RING_ICONS_H
#define HUD_RING_ICONS_H

#define HUD_ANEL_LADO 16
#define HUD_ANEL_CORES 8

extern const unsigned short hud_anel_paletas[64][8];
extern const unsigned char hud_anel_pix[64][128];

/* Le o pixel (x, y) do anel id (0..63).
 * Devolve 1 e grava em *cor a cor RGB565 quando o pixel e opaco.
 * Devolve 0 quando o pixel e transparente ou quando id/x/y esta fora da
 * faixa. cor pode ser NULL quando so interessa saber se o pixel e opaco. */
int hud_anel_pixel(int id, int x, int y, unsigned short* cor);

#endif /* HUD_RING_ICONS_H */
`;
}

function geraC(icones) {
  const linhas = [];

  linhas.push("/* hud_ring_icons.c");
  linhas.push(" * Arte 16x16 dos 64 aneis de Oracle of Ages para o HUD do port 3DS.");
  linhas.push(" *");
  linhas.push(" * GERADO por tools/generate-ring-icons.mjs a partir de aneis_64.json.");
  linhas.push(" * Nao editar a mao.");
  linhas.push(" *");
  linhas.push(" * Proveniencia: icones da lista de aneis do Ages transcritos do");
  linhas.push(" * framebuffer do jogo para o JSON de entrada; o gerador nao le ROM.");
  linhas.push(" * Politica de arte: mesma precedencia dos icones de item");
  linhas.push(" * (hud_item_icons.c) - arte extraida do jogo como dado, sem ROM no");
  linhas.push(" * repositorio. O desenho continua (c) Nintendo / Capcom.");
  linhas.push(" *");
  linhas.push(" * pix[id][y * 8 + x / 2]: 4 bpp, nibble alto primeiro (x par no bit");
  linhas.push(" * 7..4, x impar no bit 3..0). Nibble 0xF = transparente; 0..7 = indice");
  linhas.push(" * na paleta do id. Fundo = branco #F8F8F8 conectado a borda; o indice");
  linhas.push(" * do branco varia (no Victory Ring, id 54, e o indice 1).");
  linhas.push(" */");
  linhas.push("");
  linhas.push('#include "hud_ring_icons.h"');
  linhas.push("");
  linhas.push("const unsigned short hud_anel_paletas[64][8] = {");
  for (const ic of icones) {
    const hexFundo = ic.paleta[ic.idxFundo].hex;
    const valores = ic.pal565.map(cor565Texto).join(", ");
    linhas.push(
      `  /* ${String(ic.id).padStart(2, "0")} ${textoSeguro(ic.nome)} - ` +
        `fundo ${hexFundo} no indice ${ic.idxFundo} */`
    );
    linhas.push(`  { ${valores} },`);
  }
  linhas.push("};");
  linhas.push("");
  linhas.push("const unsigned char hud_anel_pix[64][128] = {");
  for (const ic of icones) {
    linhas.push(
      `  /* ${String(ic.id).padStart(2, "0")} ${textoSeguro(ic.nome)} - ` +
        `${ic.opacos} opacos, ${ic.removidos} transparentes */`
    );
    linhas.push("  {");
    for (let y = 0; y < LADO; y++) {
      const linha = [];
      for (let x = 0; x < LADO; x += 2) {
        const b = ic.pix4bpp[y * (LADO / 2) + x / 2];
        linha.push("0x" + b.toString(16).toUpperCase().padStart(2, "0"));
      }
      linhas.push("    " + linha.join(", ") + ",");
    }
    linhas.push("  },");
  }
  linhas.push("};");
  linhas.push("");
  linhas.push("int hud_anel_pixel(int id, int x, int y, unsigned short* cor) {");
  linhas.push("  unsigned int byte;");
  linhas.push("  unsigned int indice;");
  linhas.push("");
  linhas.push("  if (id < 0 || id >= 64 || x < 0 || x >= HUD_ANEL_LADO || y < 0 ||");
  linhas.push("      y >= HUD_ANEL_LADO) {");
  linhas.push("    return 0;");
  linhas.push("  }");
  linhas.push("  byte = hud_anel_pix[id][y * (HUD_ANEL_LADO / 2) + x / 2];");
  linhas.push("  indice = (x & 1) ? (byte & 0x0Fu) : (byte >> 4);");
  linhas.push("  if (indice == 0x0Fu || indice >= HUD_ANEL_CORES) {");
  linhas.push("    return 0;");
  linhas.push("  }");
  linhas.push("  if (cor != 0) {");
  linhas.push("    *cor = hud_anel_paletas[id][indice];");
  linhas.push("  }");
  linhas.push("  return 1;");
  linhas.push("}");
  linhas.push("");
  return linhas.join("\n");
}

/* ---------- PNG e folhas de contato ------------------------------------- */
const TABELA_CRC = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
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

function novaImagem(w, h, cor) {
  const px = new Uint8Array(w * h * 3);
  for (let i = 0; i < w * h; i++) {
    px[i * 3 + 0] = cor[0];
    px[i * 3 + 1] = cor[1];
    px[i * 3 + 2] = cor[2];
  }
  return { w, h, px };
}

function porPixel(img, x, y, cor) {
  if (x < 0 || y < 0 || x >= img.w || y >= img.h) return;
  const o = (y * img.w + x) * 3;
  img.px[o + 0] = cor[0];
  img.px[o + 1] = cor[1];
  img.px[o + 2] = cor[2];
}

function retangulo(img, x, y, w, h, cor) {
  for (let yy = 0; yy < h; yy++) {
    for (let xx = 0; xx < w; xx++) porPixel(img, x + xx, y + yy, cor);
  }
}

function escrevePng(caminho, img) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(img.w, 0);
  ihdr.writeUInt32BE(img.h, 4);
  ihdr[8] = 8; /* bits por canal */
  ihdr[9] = 2; /* RGB */
  const linhas = [];
  for (let y = 0; y < img.h; y++) {
    const linha = Buffer.alloc(1 + img.w * 3);
    linha[0] = 0; /* filtro nenhum */
    img.px.subarray(y * img.w * 3, (y + 1) * img.w * 3).forEach((b, i) => {
      linha[1 + i] = b;
    });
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

/* fonte 5x7 para titulo e numeros (ASCII) */
const FONTE_5x7 = {
  "0": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
  "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
  "2": ["01110", "10001", "00001", "00010", "00100", "01000", "11111"],
  "3": ["11111", "00010", "00100", "00010", "00001", "10001", "01110"],
  "4": ["00010", "00110", "01010", "10010", "11111", "00010", "00010"],
  "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
  "6": ["00110", "01000", "10000", "11110", "10001", "10001", "01110"],
  "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
  "8": ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
  "9": ["01110", "10001", "10001", "01111", "00001", "00010", "01100"],
  A: ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
  B: ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
  C: ["01110", "10001", "10000", "10000", "10000", "10001", "01110"],
  D: ["11100", "10010", "10001", "10001", "10001", "10010", "11100"],
  E: ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
  F: ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
  G: ["01110", "10001", "10000", "10111", "10001", "10001", "01110"],
  H: ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
  I: ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
  J: ["00111", "00010", "00010", "00010", "00010", "10010", "01100"],
  K: ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
  L: ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
  M: ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
  N: ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
  O: ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
  P: ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
  Q: ["01110", "10001", "10001", "10001", "10101", "10010", "01101"],
  R: ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
  S: ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
  T: ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
  U: ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
  V: ["10001", "10001", "10001", "10001", "10001", "01010", "00100"],
  W: ["10001", "10001", "10001", "10101", "10101", "10101", "01010"],
  X: ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
  Y: ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
  Z: ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
  "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
  "#": ["01010", "01010", "11111", "01010", "11111", "01010", "01010"],
  ".": ["00000", "00000", "00000", "00000", "00000", "01100", "01100"],
  "=": ["00000", "00000", "11111", "00000", "11111", "00000", "00000"],
  "+": ["00000", "00100", "00100", "11111", "00100", "00100", "00000"],
  "/": ["00001", "00010", "00010", "00100", "01000", "01000", "10000"],
  ":": ["00000", "01100", "01100", "00000", "01100", "01100", "00000"],
  "(": ["00010", "00100", "01000", "01000", "01000", "00100", "00010"],
  ")": ["01000", "00100", "00010", "00010", "00010", "00100", "01000"],
  " ": ["00000", "00000", "00000", "00000", "00000", "00000", "00000"],
};

function desenhaTexto(img, x, y, texto, escala, cor) {
  let cx = x;
  for (const ch of texto) {
    const glifo = FONTE_5x7[ch];
    if (!glifo) {
      cx += 6 * escala;
      continue;
    }
    for (let gy = 0; gy < 7; gy++) {
      for (let gx = 0; gx < 5; gx++) {
        if (glifo[gy][gx] === "1") {
          retangulo(img, cx + gx * escala, y + gy * escala, escala, escala, cor);
        }
      }
    }
    cx += 6 * escala;
  }
  return cx;
}

function larguraTexto(texto, escala) {
  return texto.length * 6 * escala - escala;
}

function folhaContato(icones, caminho, fundo, corTexto, hexFundo) {
  const MARGEM = 20;
  const ESCALA = 3;
  const LADO_PX = LADO * ESCALA; /* 48 */
  const GAP_X = 16;
  const GAP_Y = 13;
  const ROTULO_Y = LADO_PX + 5;
  const CELULA_H = ROTULO_Y + 7 * 2; /* 67 */
  const COLUNAS = 8;
  const LINHAS = 8;
  const TOPO = 52;
  const RODAPE_Y = TOPO + LINHAS * CELULA_H + (LINHAS - 1) * GAP_Y + 12;
  const W = MARGEM * 2 + COLUNAS * LADO_PX + (COLUNAS - 1) * GAP_X; /* 536 */
  const H = RODAPE_Y + 7 + MARGEM;
  const img = novaImagem(W, H, fundo);

  const titulo = "ORACLE OF AGES - 64 ANEIS";
  const subtitulo = "LISTA DO VASU - 8X8 - 3X - NUMERO = ID + 1 (01..64)";
  desenhaTexto(img, MARGEM, 18, titulo, 2, corTexto);
  desenhaTexto(img, MARGEM, 39, subtitulo, 1, corTexto);

  for (let id = 0; id < TOTAL; id++) {
    const ic = icones[id];
    const col = id % COLUNAS;
    const lin = Math.floor(id / COLUNAS);
    const x = MARGEM + col * (LADO_PX + GAP_X);
    const y = TOPO + lin * (CELULA_H + GAP_Y);

    /* desenha a partir da tabela gerada (4 bpp), nao do JSON cru */
    for (let py = 0; py < LADO; py++) {
      for (let px = 0; px < LADO; px++) {
        const byte = ic.pix4bpp[py * (LADO / 2) + (px >> 1)];
        const nibble = px & 1 ? byte & 0x0f : byte >> 4;
        if (nibble === TRANSPARENTE) continue;
        if (nibble >= ic.n) falha(`id ${id}: nibble ${nibble} fora da paleta`);
        retangulo(img, x + px * ESCALA, y + py * ESCALA, ESCALA, ESCALA, rgb565Para888(ic.pal565[nibble]));
      }
    }

    /* numero exibido no jogo: indice + 1, com dois digitos */
    const rotulo = String(id + 1).padStart(2, "0");
    const lx = x + Math.floor((LADO_PX - larguraTexto(rotulo, 2)) / 2);
    desenhaTexto(img, lx, y + ROTULO_Y, rotulo, 2, corTexto);
  }

  const rodape = `FUNDO ${hexFundo} - 64 ICONES - 8X8 - 3X`;
  desenhaTexto(img, MARGEM, RODAPE_Y, rodape, 1, corTexto);

  const bytes = escrevePng(caminho, img);
  return { caminho, w: W, h: H, bytes };
}

/* ---------- principal --------------------------------------------------- */
function main() {
  const opcoes = leArgs(process.argv.slice(2));

  for (const [hex, esperado] of ANCORAS_RGB565) {
    if (hex565(hex, "ancora") !== esperado) {
      falha(`ancora RGB565 ${hex}: esperava ${cor565Texto(esperado)}`);
    }
  }

  let dados;
  try {
    dados = JSON.parse(readFileSync(opcoes.json, "utf8"));
  } catch (e) {
    falha(`nao consegui ler o JSON ${opcoes.json}: ${e.message}`);
  }
  const icones = preparaTodos(dados);

  mkdirSync(opcoes.outHud, { recursive: true });
  const caminhoH = path.join(opcoes.outHud, "hud_ring_icons.h");
  const caminhoC = path.join(opcoes.outHud, "hud_ring_icons.c");
  writeFileSync(caminhoH, geraHeader(), "utf8");
  writeFileSync(caminhoC, geraC(icones), "utf8");

  const opacos = icones.reduce((s, i) => s + i.opacos, 0);
  const transparentes = icones.reduce((s, i) => s + i.removidos, 0);
  const internos = icones.reduce((s, i) => s + i.brancosInternos, 0);
  const minCores = Math.min(...icones.map((i) => i.n));
  const maxCores = Math.max(...icones.map((i) => i.n));
  const idxFundo = new Map();
  for (const ic of icones) idxFundo.set(ic.idxFundo, (idxFundo.get(ic.idxFundo) || 0) + 1);
  const foraDoZero = icones.filter((i) => i.idxFundo !== 0);

  console.log(`RGB565: ${ANCORAS_RGB565.length}/${ANCORAS_RGB565.length} ancoras OK`);
  console.log(`aneis: ${icones.length} (paletas de ${minCores} a ${maxCores} cores)`);
  console.log(`pixels: ${opacos} opacos, ${transparentes} transparentes, ${internos} brancos internos preservados`);
  console.log(
    "fundo: " +
      Array.from(idxFundo.entries())
        .map(([idx, qtd]) => `#F8F8F8 no indice ${idx} em ${qtd}`)
        .join(", ")
  );
  for (const ic of foraDoZero) {
    console.log(`  fora do indice 0: id ${ic.id} (${ic.nome}), fundo no indice ${ic.idxFundo}`);
  }
  console.log(`escrito: ${caminhoH}`);
  console.log(`escrito: ${caminhoC}`);

  if (opcoes.provas !== null) {
    mkdirSync(opcoes.provas, { recursive: true });
    const creme = folhaContato(
      icones,
      path.join(opcoes.provas, "contato_8x8_creme.png"),
      CREME,
      ROXO,
      FUNDO_CREME
    );
    const roxo = folhaContato(
      icones,
      path.join(opcoes.provas, "contato_8x8_roxo.png"),
      ROXO,
      CREME,
      FUNDO_ROXO
    );
    for (const f of [creme, roxo]) {
      console.log(`folha: ${f.caminho} (${f.w}x${f.h}, ${f.bytes} B)`);
    }
  }
}

export {
  ANCORAS_RGB565,
  CREME,
  LADO,
  ROXO,
  TRANSPARENTE,
  derivaIcone,
  desenhaTexto,
  escrevePng,
  folhaContato,
  hex565,
  novaImagem,
  porPixel,
  preparaTodos,
  retangulo,
  rgb565,
  rgb565Para888,
};

const EXECUTADO_DIRETO =
  process.argv[1] !== undefined &&
  path.resolve(process.argv[1]).toLowerCase() ===
    fileURLToPath(import.meta.url).toLowerCase();

if (EXECUTADO_DIRETO) main();
