/*
 * control_bridge_test.c - teste de host da ponte de controle Ages, sem 3DS.
 *
 * Prova:
 *   1. o save antigo migra A/B regulares para X/Y e os bytes nativos viram as
 *      sentinelas 0xFD/0xFE;
 *   2. a espada fixa no B ocupa o pai de item 2 com var03 = BTN_B;
 *   3. Biggoron obtido troca a espada do B por ITEM_BIGGORON_SWORD;
 *   4. X e Y usam os bits virtuais de Select/Start e respectivos pais;
 *   5. R seta wUsingShield no fim, mas nao nada ou usa outro pai/raio;
 *   6. X/Y sobrevivem no cabecalho da SRAM e recusam espada/escudo.
 */
#include <stdio.h>
#include <string.h>

#include "control_bridge.h"

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static uint8_t wram[0x8000];
static uint8_t eram[0x2000];
static uint8_t hram[0x80];
static uint8_t rom[0x20000];

static void wr0(GBContext* ctx, unsigned addr, unsigned val)
{
    ctx->wram[addr - 0xC000] = (unsigned char)val;
}

static void wr1(GBContext* ctx, unsigned addr, unsigned val)
{
    ctx->wram[0x1000u + (addr - 0xD000u)] = (unsigned char)val;
}

static uint8_t rd1(GBContext* ctx, unsigned addr)
{
    return ctx->wram[0x1000u + (addr - 0xD000u)];
}

static void tabela(unsigned id, unsigned param, unsigned fonte)
{
    const unsigned off = 0x195BEu + id * 2u;
    rom[off] = (uint8_t)param;
    rom[off + 1u] = (uint8_t)fonte;
}

static void limpa(GBContext* ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    memset(wram, 0, sizeof(wram));
    memset(eram, 0, sizeof(eram));
    memset(hram, 0, sizeof(hram));
    ctx->wram = wram;
    ctx->eram = eram;
    ctx->eram_size = sizeof(eram);
    ctx->hram = hram;
    ctx->rom = rom;
    ctx->rom_size = sizeof(rom);
    oracle_control_bridge_set_extra(0, 0);
}

/* Cabecalho da ponte com o arquivo 0 ja migrado e os itens dados. */
static void cabecalho_migrado(unsigned x, unsigned y)
{
    unsigned soma = 0;

    memset(eram, 0, sizeof(eram));
    eram[0] = 'O'; eram[1] = 'R'; eram[2] = 'X'; eram[3] = 'Y';
    eram[4] = 1;
    eram[6] = 1;                /* arquivo 0 ja migrado */
    eram[8] = (uint8_t)x;
    eram[9] = (uint8_t)y;
    for (unsigned i = 0; i < 14; ++i) soma += eram[i];
    eram[14] = (uint8_t)(soma ^ 0x5A);
}

int main(void)
{
    GBContext ctx;
    int x, y;

    memset(&ctx, 0, sizeof(ctx));
    memset(rom, 0, sizeof(rom));
    tabela(0x01, 0x05, 0x29);   /* escudo */
    tabela(0x03, 0x23, 0x2A);   /* bomba */
    tabela(0x05, 0x63, 0x2A);   /* espada */
    tabela(0x06, 0x02, 0x2A);   /* bumerangue */
    tabela(0x0C, 0x73, 0x2A);   /* Biggoron */
    tabela(0x16, 0x13, 0x29);   /* bracelete, segura */

    /* --- migracao de save antigo --------------------------------------- */
    limpa(&ctx);
    hram[0x1A] = 0;
    wr0(&ctx, 0xC689, 0x03);    /* A = bomba */
    wr0(&ctx, 0xC688, 0x05);    /* B = espada */
    wr0(&ctx, 0xC6B2, 1);       /* sword level */
    wr0(&ctx, 0xC6AF, 1);       /* shield level */
    wr0(&ctx, 0xCC2A, 0x02);    /* B desceu */
    wr0(&ctx, 0xCC29, 0x02);
    oracle_control_bridge_before_items(&ctx);
    checa(oracle_control_bridge_get_xy(&ctx, &x, &y) == 1,
          "save antigo: cabecalho da SRAM foi lido");
    checa(x == 0x03 && y == 0x00,
          "save antigo: A=bomba vira X e B=espada nao vira Y");
    checa(wram[0xC689 - 0xC000] == 0xFD && wram[0xC688 - 0xC000] == 0xFE,
          "save antigo: A/B recebem as sentinelas 0xFD/0xFE");
    checa(rd1(&ctx, 0xD200) == 0x61 && rd1(&ctx, 0xD201) == 0x05 &&
          rd1(&ctx, 0xD203) == 0x02,
          "B: espada no pai 2 com var03=BTN_B");
    checa((eram[6] & 1u) != 0, "save antigo: arquivo 0 marcado como migrado");

    /* Migrar de novo nao pode sobrescrever X. */
    wr0(&ctx, 0xC689, 0x06);
    oracle_control_bridge_before_items(&ctx);
    oracle_control_bridge_get_xy(&ctx, &x, &y);
    checa(x == 0x03, "migracao nao repete depois de marcada");

    /* --- o mesmo item nao pode ocupar X e Y ---------------------------- */
    limpa(&ctx);
    hram[0x1A] = 0;
    wr0(&ctx, 0xC689, 0x06);
    wr0(&ctx, 0xC688, 0x06);
    wr0(&ctx, 0xC6B2, 1);
    wr0(&ctx, 0xC6AF, 1);
    oracle_control_bridge_before_items(&ctx);
    checa(oracle_control_bridge_get_xy(&ctx, &x, &y) == 1 &&
          x == 0x06 && y == 0x00,
          "save antigo: o mesmo item em A e B fica so em X");

    limpa(&ctx);
    hram[0x1A] = 0;
    cabecalho_migrado(0x06, 0x06);
    oracle_control_bridge_before_items(&ctx);
    checa(oracle_control_bridge_get_xy(&ctx, &x, &y) == 1 &&
          x == 0x06 && y == 0x00,
          "save ja migrado com item repetido limpa Y");

    /* --- X e Y usam bits virtuais e pais proprios ---------------------- */
    limpa(&ctx);
    hram[0x1A] = 0;
    cabecalho_migrado(0x03, 0x06);
    oracle_control_bridge_set_extra(ORACLE_EXTRA_X, ORACLE_EXTRA_X);
    oracle_control_bridge_before_items(&ctx);
    checa((wram[0xCC29 - 0xC000] & 0x0C) == ORACLE_EXTRA_X &&
          (wram[0xCC2A - 0xC000] & 0x0C) == ORACLE_EXTRA_X,
          "X injeta o bit virtual de Select em wGameKeysPressed/JustPressed");
    checa(rd1(&ctx, 0xD200) == 0x21 && rd1(&ctx, 0xD201) == 0x03 &&
          rd1(&ctx, 0xD203) == 0x04,
          "X: bomba no pai 2 com var03=Select");

    limpa(&ctx);
    hram[0x1A] = 0;
    cabecalho_migrado(0x03, 0x06);
    oracle_control_bridge_set_extra(ORACLE_EXTRA_Y, ORACLE_EXTRA_Y);
    oracle_control_bridge_before_items(&ctx);
    checa(rd1(&ctx, 0xD300) == 0x01 && rd1(&ctx, 0xD301) == 0x06 &&
          rd1(&ctx, 0xD303) == 0x08,
          "Y: bumerangue no pai 3 com var03=Start");

    /* --- Biggoron vira a espada do B ----------------------------------- */
    limpa(&ctx);
    hram[0x1A] = 0;
    wr0(&ctx, 0xC6B2, 1);
    wr0(&ctx, 0xC69B, 0x10);    /* TREASURE_BIGGORON_SWORD */
    wr0(&ctx, 0xCC2A, 0x02);
    wr0(&ctx, 0xCC29, 0x02);
    oracle_control_bridge_before_items(&ctx);
    checa(rd1(&ctx, 0xD201) == 0x0C && rd1(&ctx, 0xD200) == 0x71,
          "Biggoron obtido usa ITEM_BIGGORON_SWORD no B");

    /* --- escudo no R --------------------------------------------------- */
    limpa(&ctx);
    hram[0x1A] = 0;
    wr0(&ctx, 0xC6AF, 2);
    oracle_control_bridge_set_extra(ORACLE_EXTRA_R, ORACLE_EXTRA_R);
    oracle_control_bridge_after_items(&ctx);
    checa(wram[0xCC6F - 0xC000] == 2,
          "R ergue o escudo com wUsingShield=2");

    limpa(&ctx);
    hram[0x1A] = 0;
    wr0(&ctx, 0xC6AF, 2);
    wr0(&ctx, 0xCC5D, 1);       /* nadando */
    oracle_control_bridge_set_extra(ORACLE_EXTRA_R, ORACLE_EXTRA_R);
    oracle_control_bridge_after_items(&ctx);
    checa(wram[0xCC6F - 0xC000] == 0, "R nao ergue escudo nadando");

    limpa(&ctx);
    hram[0x1A] = 0;
    wr0(&ctx, 0xC6AF, 2);
    wr1(&ctx, 0xD200, 1);       /* espada em uso */
    oracle_control_bridge_set_extra(ORACLE_EXTRA_R, ORACLE_EXTRA_R);
    oracle_control_bridge_after_items(&ctx);
    checa(wram[0xCC6F - 0xC000] == 0,
          "R nao ergue escudo com outro pai de item ativo");

    limpa(&ctx);
    hram[0x1A] = 0;
    wr0(&ctx, 0xC6AF, 2);
    oracle_control_bridge_after_items(&ctx);
    checa(wram[0xCC6F - 0xC000] == 0, "sem R o escudo fica baixo");

    /* --- X/Y recusam fixos e item repetido ----------------------------- */
    limpa(&ctx);
    hram[0x1A] = 0;
    checa(oracle_control_bridge_set_xy(&ctx, 0, 0x03) == 1,
          "set_xy aceita bomba em X");
    checa(oracle_control_bridge_set_xy(&ctx, 1, 0x06) == 1,
          "set_xy aceita bumerangue em Y");
    checa(oracle_control_bridge_set_xy(&ctx, 0, 0x05) == 0,
          "set_xy recusa espada");
    checa(oracle_control_bridge_set_xy(&ctx, 0, 0x01) == 0,
          "set_xy recusa escudo");
    checa(oracle_control_bridge_set_xy(&ctx, 0, 0x0C) == 0,
          "set_xy recusa Biggoron");
    checa(oracle_control_bridge_get_xy(&ctx, &x, &y) == 1 &&
          x == 0x03 && y == 0x06,
          "get_xy devolve os dois itens gravados");
    checa(oracle_control_bridge_set_xy(&ctx, 1, 0x03) == 0,
          "set_xy recusa repetir em Y o item que ja esta em X");
    checa(oracle_control_bridge_set_xy(&ctx, 0, 0x06) == 0,
          "set_xy recusa repetir em X o item que ja esta em Y");
    checa(oracle_control_bridge_set_xy(&ctx, 0, 0) == 1,
          "set_xy aceita 0 para esvaziar X");

    printf("%s (%d falhas)\n", falhas ? "FALHOU" : "TUDO PASSOU", falhas);
    return falhas ? 1 : 0;
}
