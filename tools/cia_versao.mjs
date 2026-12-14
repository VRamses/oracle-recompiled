#!/usr/bin/env node
// Grava a versao do titulo (major/minor/micro) no .cia gerado pelo makerom.
//
// Por que existe: o makerom 0.19 que o build usa aceita -major/-minor/-micro,
// mas grava o campo de versao do TMD (e do ticket) como (major << 10) | micro,
// descartando o minor. Todo build saia como 1.0.x ("1.0.7" para o 1.5.7) e nao
// dava para saber no aparelho qual versao estava instalada.
//
// O formato de versao do titulo no 3DS e um u16 big-endian:
//   bits 10..15 major, bits 4..9 minor, bits 0..3 micro
// (para 1.5.7: 0x0457). O ctrtool decodifica assim: "TitleVersion: 1.5.7 (1111)".
//
// O .cia gerado aqui e assinado com as chaves de teste do makerom (o ctrtool
// -y ja acusa Ticket/TMD/ExHeader INVALIDO antes e depois), entao trocar os
// bytes de versao nao muda nada do que o aparelho confere: o TMD continua com
// a mesma assinatura que ja nao validava. O tamanho do arquivo nao muda.
//
// Uso: node tools/cia_versao.mjs <arquivo.cia> <major> <minor> <micro>

import { readFileSync, writeFileSync } from "node:fs";

const [arq, aMajor, aMinor, aMicro] = process.argv.slice(2);
if (!arq || aMajor === undefined || aMinor === undefined || aMicro === undefined) {
  console.error("uso: node tools/cia_versao.mjs <arquivo.cia> <major> <minor> <micro>");
  process.exit(2);
}
const major = Number(aMajor), minor = Number(aMinor), micro = Number(aMicro);
if (![major, minor, micro].every((n) => Number.isInteger(n) && n >= 0) ||
    major > 63 || minor > 63 || micro > 15) {
  console.error("versao fora do formato 3DS (major<=63, minor<=63, micro<=15)");
  process.exit(2);
}

const b = readFileSync(arq);
const txt = b.toString("latin1");
const posTmd = txt.indexOf("Root-CA00000003-CP0000000b");
const posTkt = txt.indexOf("Root-CA00000003-XS0000000c");
if (posTmd < 0 || posTkt < 0) {
  console.error("nao achei o emissor do TMD/ticket: o layout do CIA mudou, nao mexo");
  process.exit(1);
}
// O emissor fica em 0x140 dentro do TMD e do ticket.
const tmd = posTmd - 0x140;
const tkt = posTkt - 0x140;

// Confere a identidade antes de escrever: title id em TMD+0x18c e o sig type
// do TMD em tmd+0. Se nao bater, o layout nao e o esperado.
const sigTmd = b.subarray(tmd, tmd + 4).toString("hex");
const titleId = b.subarray(tmd + 0x18c, tmd + 0x194).toString("hex");
const conhecidos = ["000400000f0a1500", "000400000f0a1600", "000400000f0a1700"];
if (sigTmd !== "00010004" || !conhecidos.includes(titleId)) {
  console.error(`layout inesperado (sig=${sigTmd}, title_id=${titleId}): nao mexo`);
  process.exit(1);
}

const v = ((major & 0x3f) << 10) | ((minor & 0x3f) << 4) | (micro & 0xf);
const offTmd = tmd + 0x1dc;      // u16 BE, campo de versao do TMD
const offTkt = tkt + 0x1e6;      // u16 BE, campo de versao do ticket
const antesTmd = b.readUInt16BE(offTmd);
const antesTkt = b.readUInt16BE(offTkt);
b.writeUInt16BE(v, offTmd);
b.writeUInt16BE(v, offTkt);
writeFileSync(arq, b);

const dec = (x) => `${(x >> 10) & 0x3f}.${(x >> 4) & 0x3f}.${x & 0xf}`;
console.log(`versao do CIA: TMD ${dec(antesTmd)} -> ${dec(v)} | ticket ${dec(antesTkt)} -> ${dec(v)} (${v})`);
