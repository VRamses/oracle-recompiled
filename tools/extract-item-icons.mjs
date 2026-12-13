/* extract-item-icons.mjs
 *
 * Extrai os icones 16x16 dos itens de The Legend of Zelda: Oracle of Ages e
 * Oracle of Seasons a partir do disassembly (oracles-disasm), sem ROM, sem
 * emulador e sem compilar o jogo.
 *
 * Gera:
 *   - <hud>/hud_item_icons.h
 *   - <hud>/hud_item_icons.c
 *   - <out>/contato_ages.png        (104 icones, 4x, grade 13x8, id em hex)
 *   - <out>/contato_seasons.png     (idem)
 *   - <out>/contato_ages_zoom.png   (primeiros 16 icones, 8x)
 *
 * Uso:
 *   node tools/extract-item-icons.mjs
 *   node tools/extract-item-icons.mjs --debug
 *
 * Tudo em Node puro (zlib para PNG). Re-executavel e deterministico.
 */

import fs from "node:fs";
import path from "node:path";
import zlib from "node:zlib";
import { fileURLToPath } from "node:url";

/* ------------------------------------------------------------------ */
/* configuracao                                                        */
/* ------------------------------------------------------------------ */

const RAIZ = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const DISASM = process.env.ORACLES_DISASM || path.join(RAIZ, "oracles-disasm");
const OUT_ICONES = process.env.OUT_ICONES || path.join(RAIZ, "out", "icones");
const OUT_HUD = path.join(RAIZ, "platform3ds", "hud");

const NUM_IDS = 104; /* ids 0x00..0x67 */
const LADO = 16;
const NPAL = 6;

/* Folhas que nao contem arte de item: o fundo do menu e a tela de save.
 * Linhas que apontam para elas sao placeholders e nao viram icone. */
const SECOES_IGNORADAS = new Set(["gfx_inventory_hud_1", "gfx_save"]);

const DEBUG = process.argv.includes("--debug");

/* ------------------------------------------------------------------ */
/* PNG: leitura                                                        */
/* ------------------------------------------------------------------ */

const CRC_TABLE = (() => {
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
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function pngChunk(tipo, dados) {
  const len = Buffer.alloc(4);
  len.writeUInt32BE(dados.length, 0);
  const corpo = Buffer.concat([Buffer.from(tipo, "ascii"), dados]);
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(corpo), 0);
  return Buffer.concat([len, corpo, crc]);
}

const PNG_SIG = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);

/* Decodifica PNG indexado (color type 3) sem interlace.
 * Retorna { w, h, depth, pixels: Uint8Array com o indice da paleta }.
 * O PNG do disassembly guarda o indice do tile (0..3), nao a cor. */
function decodePNG(caminho) {
  const buf = fs.readFileSync(caminho);
  let off = 8;
  let w = 0;
  let h = 0;
  let depth = 0;
  let colorType = 0;
  let interlace = 0;
  const idat = [];
  while (off < buf.length) {
    const len = buf.readUInt32BE(off);
    const tipo = buf.toString("ascii", off + 4, off + 8);
    const dados = buf.subarray(off + 8, off + 8 + len);
    if (tipo === "IHDR") {
      w = dados.readUInt32BE(0);
      h = dados.readUInt32BE(4);
      depth = dados[8];
      colorType = dados[9];
      interlace = dados[12];
    } else if (tipo === "IDAT") {
      idat.push(dados);
    } else if (tipo === "IEND") {
      break;
    }
    off += 12 + len;
  }
  if (interlace !== 0) throw new Error("PNG entrelacado nao suportado: " + caminho);
  if (colorType !== 3) throw new Error("PNG nao indexado (tipo " + colorType + "): " + caminho);
  if (![1, 2, 4, 8].includes(depth)) throw new Error("profundidade nao suportada: " + caminho);

  const bruto = zlib.inflateSync(Buffer.concat(idat));
  const stride = Math.ceil((w * depth) / 8);
  const bpp = 1;
  const pixels = new Uint8Array(w * h);
  let ant = Buffer.alloc(stride);

  for (let y = 0; y < h; y++) {
    const base = y * (stride + 1);
    const filtro = bruto[base];
    const linha = Buffer.from(bruto.subarray(base + 1, base + 1 + stride));
    for (let i = 0; i < stride; i++) {
      const a = i >= bpp ? linha[i - bpp] : 0;
      const b = ant[i];
      const c = i >= bpp ? ant[i - bpp] : 0;
      let v = linha[i];
      switch (filtro) {
        case 0:
          break;
        case 1:
          v = (v + a) & 0xff;
          break;
        case 2:
          v = (v + b) & 0xff;
          break;
        case 3:
          v = (v + ((a + b) >> 1)) & 0xff;
          break;
        case 4: {
          const p = a + b - c;
          const pa = Math.abs(p - a);
          const pb = Math.abs(p - b);
          const pc = Math.abs(p - c);
          const pr = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
          v = (v + pr) & 0xff;
          break;
        }
        default:
          throw new Error("filtro PNG invalido " + filtro + " em " + caminho);
      }
      linha[i] = v;
    }
    ant = linha;

    const porByte = 8 / depth;
    const mascara = (1 << depth) - 1;
    for (let x = 0; x < w; x++) {
      const byte = linha[Math.floor(x / porByte)];
      const pos = x % porByte;
      const shift = 8 - depth * (pos + 1);
      pixels[y * w + x] = (byte >> shift) & mascara;
    }
  }
  return { w, h, depth, pixels };
}

/* Codifica PNG RGBA (color type 6, 8 bits). */
function encodePNG(w, h, rgba) {
  const stride = w * 4;
  const bruto = Buffer.alloc((stride + 1) * h);
  for (let y = 0; y < h; y++) {
    bruto[y * (stride + 1)] = 0;
    Buffer.from(rgba.buffer, rgba.byteOffset + y * stride, stride).copy(bruto, y * (stride + 1) + 1);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8;
  ihdr[9] = 6;
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;
  return Buffer.concat([
    PNG_SIG,
    pngChunk("IHDR", ihdr),
    pngChunk("IDAT", zlib.deflateSync(bruto, { level: 9 })),
    pngChunk("IEND", Buffer.alloc(0)),
  ]);
}

/* ------------------------------------------------------------------ */
/* imagem RGBA auxiliar                                                */
/* ------------------------------------------------------------------ */

function novaImagem(w, h, cor) {
  const rgba = new Uint8Array(w * h * 4);
  for (let i = 0; i < w * h; i++) {
    rgba[i * 4 + 0] = cor[0];
    rgba[i * 4 + 1] = cor[1];
    rgba[i * 4 + 2] = cor[2];
    rgba[i * 4 + 3] = 255;
  }
  return { w, h, rgba };
}

function porPixel(img, x, y, cor) {
  if (x < 0 || y < 0 || x >= img.w || y >= img.h) return;
  const o = (y * img.w + x) * 4;
  img.rgba[o + 0] = cor[0];
  img.rgba[o + 1] = cor[1];
  img.rgba[o + 2] = cor[2];
  img.rgba[o + 3] = 255;
}

function retangulo(img, x, y, w, h, cor) {
  for (let yy = 0; yy < h; yy++) for (let xx = 0; xx < w; xx++) porPixel(img, x + xx, y + yy, cor);
}

function contorno(img, x, y, w, h, cor) {
  for (let xx = 0; xx < w; xx++) {
    porPixel(img, x + xx, y, cor);
    porPixel(img, x + xx, y + h - 1, cor);
  }
  for (let yy = 1; yy < h - 1; yy++) {
    porPixel(img, x, y + yy, cor);
    porPixel(img, x + w - 1, y + yy, cor);
  }
}

/* fonte 5x7 para os rotulos hex */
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
        if (glifo[gy][gx] !== "1") continue;
        retangulo(img, cx + gx * escala, y + gy * escala, escala, escala, cor);
      }
    }
    cx += 6 * escala;
  }
  return cx;
}

/* ------------------------------------------------------------------ */
/* leitura do assembly                                                 */
/* ------------------------------------------------------------------ */

/* Le um .s e devolve um mapa rotulo -> linhas de dados (comentarios fora). */
function leLabelsAsm(caminho) {
  const labels = new Map();
  const ordem = [];
  let atual = null;
  const linhas = fs.readFileSync(caminho, "utf8").split(/\r?\n/);
  for (const bruta of linhas) {
    const semComentario = bruta.replace(/;.*$/, "").trim();
    const m = /^([A-Za-z_][A-Za-z0-9_]*):/.exec(semComentario);
    if (m) {
      atual = m[1];
      labels.set(atual, []);
      ordem.push(atual);
      continue;
    }
    if (!atual || !semComentario) continue;
    if (!/^(\.(db|dw)|m_RGB16)\b/.test(semComentario)) continue;
    labels.get(atual).push(semComentario);
  }
  return { labels, ordem };
}

function numAsm(txt) {
  const s = txt.trim();
  const m = /^\$([0-9a-fA-F]+)$/.exec(s);
  if (!m) throw new Error("valor nao numerico no asm: " + txt);
  return parseInt(m[1], 16);
}

function camposDaLinha(linha) {
  const semDiretiva = linha.replace(/^\.(db|dw)\b/, "");
  return semDiretiva.split(",").map((s) => s.trim());
}

/* Constantes TREASURE_* do disassembly: "TREASURE_BOMBS  db ; $03" */
function leConstantesTreasure() {
  const caminho = path.join(DISASM, "constants/common/treasure.s");
  const mapa = new Map();
  let ultimo = -1;
  for (const linha of fs.readFileSync(caminho, "utf8").split(/\r?\n/)) {
    const m = /^\s*(TREASURE_[A-Z0-9_]+)\s+\w+\s*(?:;\s*\$([0-9a-fA-F]+))?/.exec(linha);
    if (!m) continue;
    let valor;
    if (m[2] !== undefined) valor = parseInt(m[2], 16);
    else valor = ultimo + 1;
    mapa.set(m[1], valor);
    ultimo = valor;
  }
  if (mapa.size < 90) throw new Error("poucas constantes TREASURE_* lidas: " + mapa.size);
  return mapa;
}

/* Estrutura de treasureDisplayData de um jogo. */
function leTreasureDisplay(jogo) {
  const caminho = path.join(DISASM, "data", jogo, "treasureDisplayData.s");
  const { labels } = leLabelsAsm(caminho);

  const lerTabela = (rotulo) =>
    labels.get(rotulo).map((linha) => {
      const c = camposDaLinha(linha);
      return {
        b0: c[0],
        b1: numAsm(c[1]),
        b2: numAsm(c[2]),
        b3: numAsm(c[3]),
        b4: numAsm(c[4]),
        b5: numAsm(c[5]),
        texto: c[6] || "",
      };
    });

  const standard = lerTabela("treasureDisplayData_standard");

  const tabela2 = labels
    .get("treasureDisplayData2")
    .map((linha) => camposDaLinha(linha)[0].replace(/\s*-\s*\d+$/, "").trim());

  const tabela1 = [];
  for (const linha of labels.get("treasureDisplayData1")) {
    const c = camposDaLinha(linha);
    if (!/^TREASURE_/.test(c[0])) continue;
    tabela1.push({ nome: c[0], sub: numAsm(c[2]) });
  }

  const subs = new Map();
  for (const rotulo of labels.keys()) {
    if (!rotulo.startsWith("treasureDisplayData_")) continue;
    if (rotulo === "treasureDisplayData_standard") continue;
    subs.set(rotulo, lerTabela(rotulo));
  }

  return { standard, tabela1, tabela2, subs };
}

/* Escolhe a linha de exibicao (nivel 1) de cada id de treasure. */
function linhasPorId(jogo, treasure, consts, numIds) {
  const porId = new Map();
  for (const { nome, sub } of treasure.tabela1) {
    const id = consts.get(nome);
    if (id === undefined) throw new Error(jogo + ": constante ausente para " + nome);
    if (porId.has(id)) continue;
    const rotulo = treasure.tabela2[sub];
    if (!rotulo) throw new Error(jogo + ": sub-tabela " + sub + " inexistente (" + nome + ")");
    const rows = treasure.subs.get(rotulo);
    if (!rows || !rows.length) throw new Error(jogo + ": sub-tabela vazia " + rotulo);
    /* Primeira linha que tenha desenho: a linha 0 nem sempre e a do nivel 1.
     * Na harpa do Ages a linha 0 e "No song?" (vazia) e as cancoes vem depois. */
    porId.set(id, { rows, origem: rotulo, nome });
  }
  return porId;
}

/* standardSpritePaletteData -> 6 paletas de 4 cores RGB565. */
function lePaletas(jogo) {
  const caminho = path.join(DISASM, "data", jogo, "paletteData.s");
  const { labels } = leLabelsAsm(caminho);
  const linhas = labels.get("standardSpritePaletteData");
  if (!linhas) throw new Error(jogo + ": standardSpritePaletteData nao encontrado");
  const cores = [];
  for (const linha of linhas) {
    const m = /^m_RGB16\s+\$([0-9a-fA-F]{2})\s+\$([0-9a-fA-F]{2})\s+\$([0-9a-fA-F]{2})$/.exec(linha);
    if (!m) continue;
    cores.push([parseInt(m[1], 16), parseInt(m[2], 16), parseInt(m[3], 16)]);
  }
  if (cores.length !== NPAL * 4) {
    throw new Error(jogo + ": esperava " + NPAL * 4 + " cores, achei " + cores.length);
  }
  const paletas = [];
  for (let p = 0; p < NPAL; p++) {
    const pal = [];
    for (let c = 0; c < 4; c++) {
      const [r, g, b] = cores[p * 4 + c];
      /* RGB565, como o HUD do port espera (r nos bits 11..15) */
      const g6 = (g << 1) | (g >> 4);
      pal.push(((r << 11) | (g6 << 5) | b) & 0xffff);
    }
    paletas.push(pal);
  }
  return paletas;
}

/* Secoes de VRAM do GFXH_INVENTORY_SCREEN do jogo. */
function leSecoesInventario(jogo) {
  const caminho = path.join(DISASM, "data", jogo, "gfxHeaders.s");
  const linhas = fs.readFileSync(caminho, "utf8").split(/\r?\n/);
  const ini = linhas.findIndex((l) => l.includes("GFXH_INVENTORY_SCREEN"));
  if (ini < 0) throw new Error(jogo + ": GFXH_INVENTORY_SCREEN nao encontrado");
  const secoes = [];
  for (let i = ini + 1; i < linhas.length; i++) {
    const linha = linhas[i].replace(/;.*$/, "").trim();
    if (/^m_GfxHeaderStart/.test(linha)) break;
    const m = /^m_GfxHeader\s+([A-Za-z0-9_]+)\s*,\s*\$([0-9a-fA-F]{4})$/.exec(linha);
    if (!m) continue;
    const nome = m[1];
    const addr = parseInt(m[2], 16);
    if (addr < 0x8000 || addr > 0x8fff) continue;
    const banco = addr & 0xff;
    if (banco !== 0x00 && banco !== 0x01) continue;
    secoes.push({ nome, addr, banco: banco === 0x01 ? 1 : 0, base: (addr - 0x8000) >> 4 });
  }
  if (!secoes.length) throw new Error(jogo + ": nenhuma secao de VRAM lida");
  return secoes;
}

/* Caminho do PNG de um gfx (procura nas pastas de gfx do disassembly). */
function achaPNG(jogo, nome) {
  const candidatos = [
    path.join(DISASM, "gfx", jogo, nome + ".png"),
    path.join(DISASM, "gfx", "common", nome + ".png"),
    path.join(DISASM, "gfx_compressible", jogo, nome + ".png"),
    path.join(DISASM, "gfx_compressible", "common", nome + ".png"),
  ];
  for (const c of candidatos) if (fs.existsSync(c)) return c;
  return null;
}

/* Folha de tiles: indexa tiles 8x8 e entrega tiles 8x16 (coluna).
 *
 * As folhas "sprite" (altura 16) guardam pares de tiles empilhados: o tile t
 * fica na coluna floor(t/2) e na linha t%2. Assim os tiles T e T+1 formam a
 * metade superior e inferior do icone. As demais folhas (HUD, gfx_save) sao
 * tiles soltos em ordem de leitura, e nao servem de icone. */
function carregaFolha(caminho) {
  const png = decodePNG(caminho);
  const tiles = Math.floor((png.w * png.h) / 64);
  const layout = png.h === 16 && png.w % 8 === 0 ? "sprite" : "linear";
  return { ...png, tiles, layout };
}

function pixelDoTile(folha, tileGlobal, x, y) {
  const tile = tileGlobal - folha.base;
  let px;
  let py;
  if (folha.layout === "sprite") {
    const col = Math.floor(tile / 2);
    const lin = tile % 2;
    px = col * 8 + x;
    py = lin * 8 + y;
  } else {
    const porLinha = folha.w / 8;
    px = (tile % porLinha) * 8 + x;
    py = Math.floor(tile / porLinha) * 8 + y;
  }
  if (px < 0 || py < 0 || px >= folha.w || py >= folha.h) return 0;
  return folha.pixels[py * folha.w + px];
}

/* Mapa tile (0..255) -> folha, por banco de VRAM. Entradas posteriores
 * sobrescrevem as anteriores, como no carregamento real. */
function mapeiaTiles(jogo, secoes) {
  const mapas = [new Array(256).fill(null), new Array(256).fill(null)];
  const resumo = [];
  for (const secao of secoes) {
    const caminho = achaPNG(jogo, secao.nome);
    if (!caminho) {
      resumo.push({ ...secao, caminho: null, tiles: 0, layout: "-" });
      continue;
    }
    const folha = carregaFolha(caminho);
    folha.nome = secao.nome;
    folha.base = secao.base;
    for (let t = 0; t < folha.tiles && secao.base + t < 256; t++) {
      mapas[secao.banco][secao.base + t] = folha;
    }
    resumo.push({ ...secao, caminho, tiles: folha.tiles, layout: folha.layout });
  }
  return { mapas, resumo };
}

/* ------------------------------------------------------------------ */
/* montagem dos icones                                                 */
/* ------------------------------------------------------------------ */

/* Escreve uma metade 8x16 do icone (com flip vertical/horizontal). */
function desenhaMetade(destino, mapas, idx, attr, baseX, folhas) {
  if (idx === 0) return true;
  const banco = idx >= 0x80 ? 1 : 0;
  const mapaTiles = mapas[banco];
  const tile0 = (idx & 0x7f) * 2;
  const folha0 = mapaTiles[tile0];
  const folha1 = mapaTiles[tile0 + 1];
  if (!folha0 || !folha1) return false;
  if (folhas) folhas.push(folha0.nome);
  if (SECOES_IGNORADAS.has(folha0.nome)) return false;
  const flipH = (attr & 0x20) !== 0;
  const flipV = (attr & 0x40) !== 0;
  for (let y = 0; y < 16; y++) {
    const yf = flipV ? 15 - y : y;
    const tile = yf < 8 ? tile0 : (tile0 + 1) & 0xff;
    for (let x = 0; x < 8; x++) {
      const xf = flipH ? 7 - x : x;
      destino[y * LADO + baseX + x] = pixelDoTile(folha0, tile, xf, yf % 8);
    }
  }
  return true;
}

/* ------------------------------------------------------------------ */
/* geracao dos arquivos C                                              */
/* ------------------------------------------------------------------ */

function geraHeader() {
  return [
    "/* hud_item_icons.h",
    " * Icones 16x16 dos itens de Oracle of Ages e Oracle of Seasons.",
    " * Gerado por tools/extract-item-icons.mjs a partir do disassembly. Nao editar.",
    " */",
    "#ifndef HUD_ITEM_ICONS_H",
    "#define HUD_ITEM_ICONS_H",
    "",
    "#define HUD_ICONE_LADO 16",
    "#define HUD_ICONE_PALETAS 6          /* paletas de 4 cores usadas pelos icones */",
    "",
    "typedef struct { unsigned char pal; unsigned char pix[HUD_ICONE_LADO * HUD_ICONE_LADO]; } hud_icone_t;",
    "",
    "extern const hud_icone_t hud_icones_ages[104];      /* indexado pelo id do item 0x00..0x67 */",
    "extern const hud_icone_t hud_icones_seasons[104];",
    "extern const unsigned short hud_icone_paletas_ages[HUD_ICONE_PALETAS][4];",
    "extern const unsigned short hud_icone_paletas_seasons[HUD_ICONE_PALETAS][4];",
    "",
    "/* Retorna o icone do id (0..103) ou NULL se nao houver. */",
    "const hud_icone_t* hud_item_icone(int jogo, int id);   /* jogo: 0 = Ages, 1 = Seasons */",
    "",
    "#endif",
    "",
  ].join("\n");
}

function hex2(v) {
  return "0x" + v.toString(16).padStart(2, "0").toUpperCase();
}

function geraTabela(nome, icones) {
  const out = [];
  out.push("const hud_icone_t " + nome + "[104] = {");
  icones.forEach((icone, id) => {
    if (icone.pal === 0xff) {
      out.push("  /* " + hex2(id) + " sem icone */");
      out.push("  { 0xFF, { " + new Array(LADO * LADO).fill("0").join(",") + " } },");
      return;
    }
    out.push("  /* " + hex2(id) + " */");
    out.push("  { " + hex2(icone.pal) + ", {");
    for (let y = 0; y < LADO; y++) {
      const linha = [];
      for (let x = 0; x < LADO; x++) linha.push(String(icone.pix[y * LADO + x]));
      out.push("    " + linha.join(",") + (y === LADO - 1 ? "" : ","));
    }
    out.push("  } },");
  });
  out.push("};");
  out.push("");
  return out;
}

function geraFonte(ages, seasons, paletasAges, paletasSeasons) {
  const out = [];
  out.push("/* hud_item_icons.c");
  out.push(" * Icones 16x16 dos itens de Oracle of Ages e Oracle of Seasons.");
  out.push(" * Gerado por tools/extract-item-icons.mjs a partir do disassembly. Nao editar.");
  out.push(" *");
  out.push(" * pix[y * 16 + x] = indice de cor (0..3) na paleta do icone.");
  out.push(" * Indice 0 e a cor de fundo da celula no jogo.");
  out.push(" */");
  out.push("");
  out.push('#include "hud_item_icons.h"');
  out.push("");
  out.push("const unsigned short hud_icone_paletas_ages[HUD_ICONE_PALETAS][4] = {");
  for (const pal of paletasAges) {
    out.push("  { " + pal.map((v) => "0x" + v.toString(16).padStart(4, "0").toUpperCase()).join(", ") + " },");
  }
  out.push("};");
  out.push("");
  out.push("const unsigned short hud_icone_paletas_seasons[HUD_ICONE_PALETAS][4] = {");
  for (const pal of paletasSeasons) {
    out.push("  { " + pal.map((v) => "0x" + v.toString(16).padStart(4, "0").toUpperCase()).join(", ") + " },");
  }
  out.push("};");
  out.push("");
  out.push(...geraTabela("hud_icones_ages", ages));
  out.push(...geraTabela("hud_icones_seasons", seasons));
  out.push("const hud_icone_t* hud_item_icone(int jogo, int id)");
  out.push("{");
  out.push("  const hud_icone_t* tabela;");
  out.push("");
  out.push("  if (id < 0 || id >= 104) return 0;");
  out.push("  if (jogo == 0) tabela = hud_icones_ages;");
  out.push("  else if (jogo == 1) tabela = hud_icones_seasons;");
  out.push("  else return 0;");
  out.push("");
  out.push("  if (tabela[id].pal == 0xFF) return 0;");
  out.push("  return &tabela[id];");
  out.push("}");
  out.push("");
  return out.join("\n");
}

/* ------------------------------------------------------------------ */
/* folhas de contato                                                   */
/* ------------------------------------------------------------------ */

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

function desenhaIcone(img, x, y, escala, icone, paleta, corFundoCelula) {
  retangulo(img, x, y, LADO * escala, LADO * escala, corFundoCelula);
  if (!icone || icone.pal === 0xff) return;
  const cores = paleta[icone.pal].map(rgb565Para888);
  for (let py = 0; py < LADO; py++) {
    for (let px = 0; px < LADO; px++) {
      const cor = cores[icone.pix[py * LADO + px]];
      retangulo(img, x + px * escala, y + py * escala, escala, escala, cor);
    }
  }
}

/* Folha 13x8 a 4x com o id em hex embaixo de cada icone. */
function folhaContato(nomeArquivo, icones, paleta) {
  const colunas = 13;
  const linhas = 8;
  const escala = 4;
  const lado = LADO * escala;
  const margem = 8;
  const espaco = 4;
  const alturaRotulo = 7 * 2 + 4;
  const celulaW = lado + espaco * 2;
  const celulaH = lado + espaco + alturaRotulo;
  const w = margem * 2 + colunas * celulaW;
  const h = margem * 2 + linhas * celulaH;
  const img = novaImagem(w, h, [255, 255, 255]);
  const branco = [255, 255, 255];
  const preto = [0, 0, 0];
  const borda = [200, 200, 200];

  icones.forEach((icone, id) => {
    const col = id % colunas;
    const lin = Math.floor(id / colunas);
    const x = margem + col * celulaW;
    const y = margem + lin * celulaH;
    desenhaIcone(img, x + espaco, y + espaco, escala, icone, paleta, branco);
    contorno(img, x + espaco - 1, y + espaco - 1, lado + 2, lado + 2, borda);
    const rotulo = id.toString(16).padStart(2, "0").toUpperCase();
    const largura = rotulo.length * 6 * 2 - 2;
    desenhaTexto(img, x + (celulaW - largura) / 2, y + espaco + lado + 3, rotulo, 2, preto);
  });

  fs.writeFileSync(nomeArquivo, encodePNG(w, h, img.rgba));
  return { arquivo: nomeArquivo, w, h };
}

/* Folha 4x4 a 8x dos primeiros 16 icones. */
function folhaZoom(nomeArquivo, icones, paleta) {
  const colunas = 4;
  const linhas = 4;
  const escala = 8;
  const lado = LADO * escala;
  const margem = 8;
  const espaco = 6;
  const celulaW = lado + espaco * 2;
  const celulaH = lado + espaco + 7 * 2 + 4;
  const w = margem * 2 + colunas * celulaW;
  const h = margem * 2 + linhas * celulaH;
  const img = novaImagem(w, h, [255, 255, 255]);
  const branco = [255, 255, 255];
  const preto = [0, 0, 0];
  const borda = [200, 200, 200];
  for (let i = 0; i < 16; i++) {
    const col = i % colunas;
    const lin = Math.floor(i / colunas);
    const x = margem + col * celulaW;
    const y = margem + lin * celulaH;
    desenhaIcone(img, x + espaco, y + espaco, escala, icones[i], paleta, branco);
    contorno(img, x + espaco - 1, y + espaco - 1, lado + 2, lado + 2, borda);
    const rotulo = i.toString(16).padStart(2, "0").toUpperCase();
    const largura = rotulo.length * 6 * 2 - 2;
    desenhaTexto(img, x + (celulaW - largura) / 2, y + espaco + lado + 3, rotulo, 2, preto);
  }
  fs.writeFileSync(nomeArquivo, encodePNG(w, h, img.rgba));
  return { arquivo: nomeArquivo, w, h };
}

/* ------------------------------------------------------------------ */
/* pipeline                                                            */
/* ------------------------------------------------------------------ */

function montaIcones(jogo, mapaTiles, numIds) {
  const consts = leConstantesTreasure();
  const treasure = leTreasureDisplay(jogo);
  const sobrescritas = linhasPorId(jogo, treasure, consts, numIds);
  const icones = [];
  const relatorio = [];
  let semDados = 0;
  let semGrafico = 0;
  let comIcone = 0;

  for (let id = 0; id < numIds; id++) {
    const registro = { id, nome: "", origem: "", b1: 0, b2: 0, b3: 0, b4: 0, pal: 0xff };
    let candidatas = [];
    if (sobrescritas.has(id)) {
      const over = sobrescritas.get(id);
      candidatas = over.rows;
      registro.nome = over.nome;
      registro.origem = over.origem;
    } else if (id < treasure.standard.length) {
      candidatas = [treasure.standard[id]];
      registro.origem = "standard[" + hex2(id) + "]";
    }

    if (!candidatas.length) {
      semDados++;
      icones.push({ pal: 0xff, pix: new Uint8Array(LADO * LADO) });
      registro.motivo = "sem dado de exibicao";
      relatorio.push(registro);
      continue;
    }

    /* Tenta as linhas da sub-tabela em ordem e fica com a primeira que
     * produz um desenho de verdade (alguma folha de arte, algum pixel). */
    let escolhida = -1;
    let pix = null;
    let pal = 0xff;
    let folhas = [];
    let viuLinhaVazia = false;
    let viuFolhaRuim = false;
    for (let k = 0; k < candidatas.length; k++) {
      const row = candidatas[k];
      if (row.b1 === 0 && row.b3 === 0) {
        viuLinhaVazia = true;
        continue;
      }
      const tentativa = new Uint8Array(LADO * LADO);
      const usadas = [];
      const okEsq = desenhaMetade(tentativa, mapaTiles, row.b1, row.b2, 0, usadas);
      const okDir = desenhaMetade(tentativa, mapaTiles, row.b3, row.b4, 8, usadas);
      if (!okEsq || !okDir) {
        viuFolhaRuim = true;
        continue;
      }
      if (!tentativa.some((v) => v !== 0)) {
        viuFolhaRuim = true;
        continue;
      }
      escolhida = k;
      pix = tentativa;
      folhas = usadas;
      pal = row.b1 !== 0 ? row.b2 & 7 : row.b4 & 7;
      registro.b1 = row.b1;
      registro.b2 = row.b2;
      registro.b3 = row.b3;
      registro.b4 = row.b4;
      if (row.b1 !== 0 && row.b3 !== 0 && (row.b2 & 7) !== (row.b4 & 7)) {
        registro.aviso = "metades com paletas diferentes (" + (row.b2 & 7) + " e " + (row.b4 & 7) + ")";
      }
      break;
    }

    if (escolhida < 0) {
      if (viuLinhaVazia && !viuFolhaRuim) {
        registro.motivo = "linha sem icone";
      } else if (viuFolhaRuim) {
        semGrafico++;
        registro.motivo = "folha sem arte de item";
      } else {
        registro.motivo = "linha sem icone";
      }
      icones.push({ pal: 0xff, pix: new Uint8Array(LADO * LADO) });
      relatorio.push(registro);
      continue;
    }

    if (sobrescritas.has(id)) registro.origem += "[" + escolhida + "]";
    registro.folhas = folhas.join(",");
    if (pal >= NPAL) throw new Error(jogo + ": paleta " + pal + " fora das " + NPAL);
    registro.pal = pal;
    registro.motivo = "ok";
    comIcone++;
    icones.push({ pal, pix });
    relatorio.push(registro);
  }

  return { icones, relatorio, semDados, semGrafico, comIcone, treasure };
}

function main() {
  fs.mkdirSync(OUT_ICONES, { recursive: true });
  fs.mkdirSync(OUT_HUD, { recursive: true });

  const resultados = {};
  for (const jogo of ["ages", "seasons"]) {
    const secoes = leSecoesInventario(jogo);
    const { mapas, resumo } = mapeiaTiles(jogo, secoes);
    const paletas = lePaletas(jogo);
    const montado = montaIcones(jogo, mapas, NUM_IDS);
    resultados[jogo] = { ...montado, paletas, resumo };
  }

  const header = geraHeader();
  const fonte = geraFonte(
    resultados.ages.icones,
    resultados.seasons.icones,
    resultados.ages.paletas,
    resultados.seasons.paletas,
  );

  const caminhoH = path.join(OUT_HUD, "hud_item_icons.h");
  const caminhoC = path.join(OUT_HUD, "hud_item_icons.c");
  fs.writeFileSync(caminhoH, header, "utf8");
  fs.writeFileSync(caminhoC, fonte, "utf8");

  const contatoAges = folhaContato(
    path.join(OUT_ICONES, "contato_ages.png"),
    resultados.ages.icones,
    resultados.ages.paletas,
  );
  const contatoSeasons = folhaContato(
    path.join(OUT_ICONES, "contato_seasons.png"),
    resultados.seasons.icones,
    resultados.seasons.paletas,
  );
  const zoomAges = folhaZoom(
    path.join(OUT_ICONES, "contato_ages_zoom.png"),
    resultados.ages.icones,
    resultados.ages.paletas,
  );

  const tamanho = (p) => fs.statSync(p).size;
  console.log("icones: " + caminhoC + " (" + tamanho(caminhoC) + " bytes)");
  console.log("header: " + caminhoH + " (" + tamanho(caminhoH) + " bytes)");
  console.log("contato: " + contatoAges.w + "x" + contatoAges.h + " " + contatoAges.arquivo);
  console.log("contato: " + contatoSeasons.w + "x" + contatoSeasons.h + " " + contatoSeasons.arquivo);
  console.log("zoom:    " + zoomAges.w + "x" + zoomAges.h + " " + zoomAges.arquivo);

  for (const jogo of ["ages", "seasons"]) {
    const r = resultados[jogo];
    console.log(
      jogo +
        ": com icone " +
        r.comIcone +
        ", sem icone " +
        (NUM_IDS - r.comIcone) +
        " (sem dado " +
        r.semDados +
        ", tile nao resolvido " +
        r.semGrafico +
        ")",
    );
  }

  if (DEBUG) {
    for (const jogo of ["ages", "seasons"]) {
      const r = resultados[jogo];
      console.log("=== " + jogo + " secoes VRAM");
      for (const s of r.resumo) {
        console.log(
          "  banco " +
            s.banco +
            " base " +
            hex2(s.base) +
            " " +
            s.nome.padEnd(36) +
            " tiles=" +
            String(s.tiles).padStart(3) +
            " " +
            s.layout,
        );
      }
      console.log("=== " + jogo + " ids");
      for (const reg of r.relatorio) {
        console.log(
          "  " +
            hex2(reg.id) +
            " " +
            (reg.origem || "-").padEnd(26) +
            " b1=" +
            hex2(reg.b1) +
            " b2=" +
            hex2(reg.b2) +
            " b3=" +
            hex2(reg.b3) +
            " b4=" +
            hex2(reg.b4) +
            " pal=" +
            hex2(reg.pal) +
            " " +
            (reg.motivo || "") +
            (reg.aviso ? " AVISO: " + reg.aviso : "") +
            (reg.folhas ? " [" + reg.folhas + "]" : ""),
        );
      }
    }
  }
}

main();
