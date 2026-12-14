#!/usr/bin/env node
/*
 * dump_decode.mjs - le os quadros gravados pelo diagnostico do ppu.c
 * (sdmc:/gbrt-dump/qNNN.bin, formato "GBDP" versao 2; a versao 3 acrescenta a
 * tabela de rolagem por linha no fim do arquivo, que este script ignora) e
 * mostra, fora do aparelho, quem pintou cada pixel do quadro.
 *
 * Uso:
 *   node tools/dump_decode.mjs <pasta> [--png]
 *   node tools/dump_decode.mjs <pasta> --tile <indice-oam> [--png]
 *
 * Sem --png so imprime o relatorio (rapido). Com --png escreve, para cada
 * quadro, a imagem remontada, o mapa de camadas e o mapa de referencias, em
 * <pasta>/decodificado/.
 *
 * O arquivo nao tem o RGB: a cor sai do indice de cor do framebuffer mais a
 * paleta (do sprite, lida do OAM, ou do fundo, lida do atributo do tile e dos
 * registradores de rolagem). Se a rolagem mudar no meio do quadro, a cor do
 * fundo pode sair trocada em algumas linhas; a camada e a referencia, que sao
 * o que interessa para achar artefato, nao dependem disso.
 */
import { readFileSync, writeFileSync, readdirSync, mkdirSync, existsSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { join, basename } from 'node:path';

const LARG = 160;
const ALT = 144;
const NPIX = LARG * ALT;
const CABECALHO = 23 * 4;

/* ---------------------------------------------------------------- PNG cru */

const TABELA_CRC = (() => {
    const t = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
        let c = n;
        for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
        t[n] = c >>> 0;
    }
    return t;
})();

function crc32(buf) {
    let c = 0xFFFFFFFF;
    for (let i = 0; i < buf.length; i++) c = TABELA_CRC[(c ^ buf[i]) & 0xFF] ^ (c >>> 8);
    return (c ^ 0xFFFFFFFF) >>> 0;
}

function bloco(tipo, dados) {
    const cab = Buffer.alloc(8);
    cab.writeUInt32BE(dados.length, 0);
    cab.write(tipo, 4, 'latin1');
    const crc = Buffer.alloc(4);
    crc.writeUInt32BE(crc32(Buffer.concat([cab.subarray(4), dados])), 0);
    return Buffer.concat([cab, dados, crc]);
}

/* rgba: Buffer de larg*alt*4; escala amplia com vizinho mais proximo. */
function png(rgba, larg, alt, escala) {
    const l = larg * escala;
    const a = alt * escala;
    const linhas = Buffer.alloc(a * (1 + l * 4));
    for (let y = 0; y < a; y++) {
        const base = y * (1 + l * 4);
        linhas[base] = 0;
        const sy = (y / escala) | 0;
        for (let x = 0; x < l; x++) {
            const sx = (x / escala) | 0;
            const o = (sy * larg + sx) * 4;
            const d = base + 1 + x * 4;
            linhas[d] = rgba[o];
            linhas[d + 1] = rgba[o + 1];
            linhas[d + 2] = rgba[o + 2];
            linhas[d + 3] = rgba[o + 3];
        }
    }
    const ihdr = Buffer.alloc(13);
    ihdr.writeUInt32BE(l, 0);
    ihdr.writeUInt32BE(a, 4);
    ihdr[8] = 8;   /* bits por canal */
    ihdr[9] = 6;   /* RGBA */
    return Buffer.concat([
        Buffer.from([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]),
        bloco('IHDR', ihdr),
        bloco('IDAT', deflateSync(linhas, { level: 9 })),
        bloco('IEND', Buffer.alloc(0)),
    ]);
}

/* -------------------------------------------------------------- leitura */

function leQuadro(caminho) {
    const b = readFileSync(caminho);
    const magic = b.readUInt32LE(0);
    if (magic !== 0x50444247) throw new Error(`${basename(caminho)}: sem "GBDP"`);
    const versao = b.readUInt32LE(4);
    if (versao !== 2 && versao !== 3) throw new Error(`${basename(caminho)}: versao ${versao}, esperava 2 ou 3`);
    const h = [];
    for (let i = 0; i < 23; i++) h.push(b.readUInt32LE(i * 4));
    let o = CABECALHO;
    const pega = (n) => { const s = b.subarray(o, o + n); o += n; return s; };
    const q = {
        indice: h[2], lcdc: h[3], scy: h[4], scx: h[5], wy: h[6], wx: h[7], ly: h[8],
        janelaLinha: h[9], janelaAtiva: h[10], cgb: h[11], bgp: h[12], obp0: h[13],
        obp1: h[14], hdmaSrc: h[15], hdmaDst: h[16], hdmaLen: h[17], hdmaAtivo: h[18],
        pc: h[19], ciclos: h[20], bancoVram: h[21], bancoWram: h[22],
    };
    q.oam = pega(160);
    q.palFundo = pega(64);
    q.palObj = pega(64);
    q.vram = pega(16384);
    q.tipo = pega(NPIX);
    q.ref = pega(NPIX);
    q.fb = pega(NPIX);
    /* v3 traz no fim a tabela por linha do quadro (SCY, SCX, LCDC e a marca de
     * linha suja). E ela que diz onde o jogo cortou a rolagem no meio da tela,
     * entao a paleta de fundo de cada pixel passa a ser a da linha certa. */
    if (versao >= 3) {
        q.linhaScy = pega(144);
        q.linhaScx = pega(144);
        q.linhaLcdc = pega(144);
        q.linhaSuja = pega(144);
    }
    if (o !== b.length) throw new Error(`${basename(caminho)}: ${b.length - o} B sobrando`);
    q.nome = basename(caminho);
    return q;
}

function rgb555(pal, i) {
    const v = pal[i * 2] | (pal[i * 2 + 1] << 8);
    return [(v & 31) << 3, ((v >> 5) & 31) << 3, ((v >> 10) & 31) << 3];
}

/* Paleta de fundo do pixel, pelo atributo do tile no mapa, como faz
 * render_bg_scanline_cgb (LCDC bit 3 escolhe o mapa de fundo). */
function paletaFundo(q, x, y) {
    const mapa = (q.lcdc & 0x08) ? 0x1C00 : 0x1800;
    /* Cada linha pode ter sido desenhada com uma rolagem diferente (status bar
     * em cima, cena embaixo); a tabela do v3 guarda a de cada linha. */
    const sx = q.linhaScx ? q.linhaScx[y] : q.scx;
    const sy = q.linhaScy ? q.linhaScy[y] : q.scy;
    const mapX = (x + sx) & 0xFF;
    const mapY = (y + sy) & 0xFF;
    const off = mapa + ((mapY >> 3) * 32) + (mapX >> 3);
    return q.vram[0x2000 + off] & 0x07;
}

function oam(q, i) {
    const o = i * 4;
    return { i, y: q.oam[o], x: q.oam[o + 1], tile: q.oam[o + 2], flags: q.oam[o + 3] };
}

/* ------------------------------------------------------------- relatorio */

function relatorio(q) {
    const linhas = [];
    const p = (s) => linhas.push(s);
    const conta = [0, 0, 0];
    for (let i = 0; i < NPIX; i++) conta[q.tipo[i] & 3]++;
    p(`${q.nome}: lcdc=${hex2(q.lcdc)} scx=${q.scx} scy=${q.scy} wy=${q.wy} wx=${q.wx} ` +
      `ly=${q.ly} janela=${q.janelaAtiva ? 'sim linha ' + q.janelaLinha : 'nao'} ` +
      `cgb=${q.cgb} hdma=${q.hdmaAtivo ? `${hex4(q.hdmaSrc)}>${hex4(q.hdmaDst)} ${q.hdmaLen}` : 'nao'} ` +
      `pc=${hex4(q.pc)} ciclos=${q.ciclos}`);
    p(`  camadas: fundo ${conta[0]}, janela ${conta[1]}, sprite ${conta[2]} pixels`);

    /* Sprites que pintaram algo: bbox e quantos pixels. */
    const vistos = new Map();
    for (let y = 0; y < ALT; y++) {
        for (let x = 0; x < LARG; x++) {
            const i = y * LARG + x;
            if (q.tipo[i] !== 2) continue;
            const n = q.ref[i] - 1;
            let v = vistos.get(n);
            if (!v) { v = { n, x0: x, x1: x, y0: y, y1: y, px: 0, paletas: new Set() }; vistos.set(n, v); }
            if (x < v.x0) v.x0 = x;
            if (x > v.x1) v.x1 = x;
            if (y < v.y0) v.y0 = y;
            if (y > v.y1) v.y1 = y;
            v.px++;
            v.paletas.add(oam(q, n).flags & 0x07);
        }
    }
    const alto = (q.lcdc & 0x04) ? 16 : 8;
    const lista = [...vistos.values()].sort((a, b) => a.n - b.n);
    if (!lista.length) p('  nenhum sprite pintou pixel');
    for (const v of lista) {
        const s = oam(q, v.n);
        const banco = (s.flags & 0x08) ? 1 : 0;
        const flip = `${s.flags & 0x20 ? 'X' : '-'}${s.flags & 0x40 ? 'Y' : '-'}`;
        p(`  sprite #${String(v.n).padStart(2)} oam=(y=${s.y} x=${s.x}) tile=${hex2(s.tile)} ` +
          `flags=${hex2(s.flags)} pal=${[...v.paletas].join(',')} bancoVram=${banco} flip=${flip} ` +
          `atras=${s.flags & 0x80 ? 'sim' : 'nao'} tela=(${v.x0},${v.y0})-(${v.x1},${v.y1}) ` +
          `${v.px}px altura=${alto}`);
    }
    /* Ordem do OAM na faixa da tela: quem o jogo colocou primeiro. */
    return linhas.join('\n');
}

function hex2(v) { return '0x' + v.toString(16).padStart(2, '0'); }
function hex4(v) { return '0x' + v.toString(16).padStart(4, '0'); }

/* ---------------------------------------------------------------- saidas */

function imagem(q) {
    const rgba = Buffer.alloc(NPIX * 4);
    for (let y = 0; y < ALT; y++) {
        for (let x = 0; x < LARG; x++) {
            const i = y * LARG + x;
            const idx = q.fb[i] & 3;
            const t = q.tipo[i];
            let c;
            if (t === 2) {
                const s = oam(q, q.ref[i] - 1);
                c = rgb555(q.palObj, (s.flags & 0x07) * 4 + idx);
            } else {
                c = rgb555(q.palFundo, paletaFundo(q, x, y) * 4 + idx);
            }
            rgba[i * 4] = c[0];
            rgba[i * 4 + 1] = c[1];
            rgba[i * 4 + 2] = c[2];
            rgba[i * 4 + 3] = 255;
        }
    }
    return rgba;
}

function mapaCamadas(q) {
    const cores = [[40, 40, 40], [0, 160, 0], [220, 0, 0]];
    const rgba = Buffer.alloc(NPIX * 4);
    for (let i = 0; i < NPIX; i++) {
        const c = cores[q.tipo[i] & 3];
        rgba[i * 4] = c[0]; rgba[i * 4 + 1] = c[1]; rgba[i * 4 + 2] = c[2]; rgba[i * 4 + 3] = 255;
    }
    return rgba;
}

/* Cada referencia distinta com uma cor viva, para ver o limite dos tiles. */
function mapaRefs(q) {
    const rgba = Buffer.alloc(NPIX * 4);
    const cor = (n, t) => {
        const h = (n * 2654435761) >>> 0;
        const r = 60 + (h & 0x9F);
        const g = 60 + ((h >> 8) & 0x9F);
        const b = 60 + ((h >> 16) & 0x9F);
        return t === 2 ? [r, g, b] : [r >> 1, g, b >> 1];
    };
    for (let i = 0; i < NPIX; i++) {
        const c = cor(q.ref[i], q.tipo[i]);
        rgba[i * 4] = c[0]; rgba[i * 4 + 1] = c[1]; rgba[i * 4 + 2] = c[2]; rgba[i * 4 + 3] = 255;
    }
    return rgba;
}

/* Recorte do par de tiles do sprite pedido, em 8x, com o tile a esquerda. */
function tilesDoSprite(q, n) {
    const s = oam(q, n);
    const alto = (q.lcdc & 0x04) ? 16 : 8;
    const banco = (s.flags & 0x08) ? 0x2000 : 0;
    const base = ((s.tile & (alto === 16 ? 0xFE : 0xFF)) * 16) + banco;
    const larg = 8;
    const rgba = Buffer.alloc(larg * alto * 4);
    for (let y = 0; y < alto; y++) {
        const lo = q.vram[base + y * 2];
        const hi = q.vram[base + y * 2 + 1];
        for (let x = 0; x < larg; x++) {
            const bit = 7 - x;
            const idx = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
            const c = rgb555(q.palObj, (s.flags & 0x07) * 4 + idx);
            const o = (y * larg + x) * 4;
            rgba[o] = c[0]; rgba[o + 1] = c[1]; rgba[o + 2] = c[2]; rgba[o + 3] = 255;
        }
    }
    return { rgba, larg, alt: alto, descricao: `#${n} tile=${hex2(s.tile)} flags=${hex2(s.flags)}` };
}

/* Folha de tiles inteira de um banco de VRAM (384 tiles, 16 por linha). */
function folhaDeTiles(q, banco) {
    const porLinha = 16;
    const linhas = 24;
    const larg = porLinha * 8;
    const alt = linhas * 8;
    const rgba = Buffer.alloc(larg * alt * 4);
    for (let t = 0; t < porLinha * linhas; t++) {
        const tx = (t % porLinha) * 8;
        const ty = ((t / porLinha) | 0) * 8;
        const base = banco * 0x2000 + t * 16;
        for (let y = 0; y < 8; y++) {
            const lo = q.vram[base + y * 2];
            const hi = q.vram[base + y * 2 + 1];
            for (let x = 0; x < 8; x++) {
                const bit = 7 - x;
                const idx = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
                /* cor 0 em cinza escuro, para o vazio nao virar branco */
                const c = idx === 0 ? [50, 50, 50] : rgb555(q.palFundo, idx);
                const o = ((ty + y) * larg + tx + x) * 4;
                rgba[o] = c[0]; rgba[o + 1] = c[1]; rgba[o + 2] = c[2]; rgba[o + 3] = 255;
            }
        }
    }
    return { rgba, larg, alt };
}

/* ------------------------------------------------------------------ main */

function listaArquivos(dir) {
    return readdirSync(dir)
        .filter((f) => /^q\d+\.bin$/.test(f))
        .sort();
}

function main() {
    const args = process.argv.slice(2);
    const dir = args.find((a) => !a.startsWith('--') && !/^\d+$/.test(a));
    const querPng = args.includes('--png');
    const querVram = args.includes('--vram');
    const posTile = args.indexOf('--tile');
    const tileDe = posTile >= 0 ? Number(args[posTile + 1]) : -1;

    if (!dir || !existsSync(dir)) {
        console.error('uso: node tools/dump_decode.mjs <pasta> [--png] [--tile N]');
        process.exit(2);
    }
    const arqs = listaArquivos(dir);
    if (!arqs.length) {
        console.error(`${dir}: nenhum qNNN.bin`);
        process.exit(1);
    }
    const saida = join(dir, 'decodificado');
    if (querPng || querVram) mkdirSync(saida, { recursive: true });

    let primeiro = true;
    for (const a of arqs) {
        const q = leQuadro(join(dir, a));
        console.log(relatorio(q));
        const nome = a.replace(/\.bin$/, '');
        if (querVram && primeiro) {
            for (const b of [0, 1]) {
                const f = folhaDeTiles(q, b);
                writeFileSync(join(saida, `${nome}_vram${b}.png`), png(f.rgba, f.larg, f.alt, 3));
            }
        }
        primeiro = false;
        if (!querPng) continue;
        writeFileSync(join(saida, `${nome}_rgb.png`), png(imagem(q), LARG, ALT, 3));
        writeFileSync(join(saida, `${nome}_camadas.png`), png(mapaCamadas(q), LARG, ALT, 3));
        writeFileSync(join(saida, `${nome}_refs.png`), png(mapaRefs(q), LARG, ALT, 3));
        if (tileDe >= 0) {
            const t = tilesDoSprite(q, tileDe);
            writeFileSync(join(saida, `${nome}_sprite${tileDe}.png`), png(t.rgba, t.larg, t.alt, 8));
        }
    }
    if (querPng) console.log(`\nPNGs em ${saida}`);
    if (tileDe >= 0) {
        const q = leQuadro(join(dir, arqs[0]));
        console.log(`\nsprite #${tileDe}: ${tilesDoSprite(q, tileDe).descricao}`);
    }
}

main();
