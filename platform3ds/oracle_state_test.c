/*
 * oracle_state_test.c - teste de host do mapa de RAM do HUD, sem 3DS.
 *
 * Prova o que o oracle_state.c faz com o WRAM:
 *   1. lixo de WRAM nao vira HUD (portao de sanidade);
 *   2. coracoes em quartos de coracao viram coracoes cheios;
 *   3. rupees em BCD (0x0639 = 639) sao lidos como 639, nao como 0x0639;
 *   4. a contagem de aneis sai do bitfield de 64 bits;
 *   5. dungeon 0xFF e overworld, outro valor liga a caixa de mapa;
 *   6. os enderecos conferem com a tabela do disassembly para o jogo
 *      compilado (AGES por padrao; -DORACLE_GAME_SEASONS=1 para Seasons).
 *
 *   gcc -std=c99 -O2 -I.. -I../../../gbrecomp/runtime/include \
 *       -o oracle_state_test.exe oracle_state.c oracle_state_test.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oracle_state.h"

#if defined(ORACLE_GAME_SEASONS)
#define ADDR_HEARTS_CUR 0xC6A2
#define ADDR_HEARTS_MAX 0xC6A3
#define ADDR_RUPEES_LO  0xC6A5
#define ADDR_ITEM_A     0xC681
#define ADDR_ROOM       0xCC4C
#define ADDR_GROUP      0xCC49
#define ADDR_DUNGEON    0xCC55
#define ADDR_RING_ACTIVE 0xC6C5
#define ADDR_RING_BOX    0xC6C0
#define NOME            "Seasons"
#else
#define ADDR_HEARTS_CUR 0xC6AA
#define ADDR_HEARTS_MAX 0xC6AB
#define ADDR_RUPEES_LO  0xC6AD
#define ADDR_ITEM_A     0xC689
#define ADDR_ROOM       0xCC30
#define ADDR_GROUP      0xCC2D
#define ADDR_DUNGEON    0xCC39
#define ADDR_RING_ACTIVE 0xC6CB
#define ADDR_RING_BOX    0xC6C6
#define NOME            "Ages"
#endif

#define ADDR_RINGS      0xC616

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static void wr(GBContext* ctx, unsigned addr, unsigned val)
{
    ctx->wram[addr - 0xC000] = (unsigned char)val;
}

int main(void)
{
    GBContext ctx;
    hud_state_t st;

    memset(&ctx, 0, sizeof(ctx));
    ctx.wram = (uint8_t*)malloc(0x8000);

    /* --- 1. WRAM com lixo: o HUD nao deve acreditar --------------------- */
    memset(ctx.wram, 0xAA, 0x8000);
    memset(&st, 0, sizeof(st));
    {
        const int r = oracle_read_hud_state(&ctx, &st);
        checa(!(r & ORACLE_HUD_LIDO_OK) && st.hearts_max == -1,
              "WRAM com lixo (vida maxima 0xAA) nao passa no portao de sanidade");
    }

    /* --- 2..5. Estado plausivel ---------------------------------------- */
    memset(ctx.wram, 0, 0x8000);
    wr(&ctx, ADDR_HEARTS_MAX, 0x30);   /* 12 coracoes */
    wr(&ctx, ADDR_HEARTS_CUR, 0x1F);   /* 7,75 coracoes -> 7 cheios, como o jogo */
    wr(&ctx, ADDR_RUPEES_LO,     0x39); /* BCD baixo = duas ultimas casas */
    wr(&ctx, ADDR_RUPEES_LO + 1, 0x06); /* BCD alto: 0x0639 = 639 */
    wr(&ctx, ADDR_ITEM_A, 5);
    wr(&ctx, ADDR_ROOM, 207);
    wr(&ctx, ADDR_GROUP, 1);
    wr(&ctx, ADDR_DUNGEON, 0xFF);
    wr(&ctx, ADDR_RINGS + 0, 0xFF);
    wr(&ctx, ADDR_RINGS + 1, 0x0F);    /* 12 bits ligados = 12 aneis */

    memset(&st, 0, sizeof(st));
    {
        const int r = oracle_read_hud_state(&ctx, &st);
        checa((r & ORACLE_HUD_LIDO_OK) != 0, "estado plausivel e aceito");
        checa(st.hearts_max == 12, "coracoes maximos 12 (0x30 quartos)");
        checa(st.hearts_current == 7, "coracoes atuais 7 (0x1F quartos, divisao inteira como a tela do jogo)");
        checa(st.rupees == 639, "rupees 639 lidos de BCD 0x0639");
        checa(st.item_id == 5, "item do botao A igual a 5");
        checa(st.ring_count == 12, "12 aneis contados do bitfield de 64 bits");
        checa(st.room_id == 207, "sala 207");
        checa(st.dungeon_map == 0, "dungeon 0xFF = overworld, sem caixa de mapa");
        printf("       area_name: \"%s\"\n", st.area_name);
    }

    /* --- 5b. Dentro de dungeon ----------------------------------------- */
    wr(&ctx, ADDR_DUNGEON, 4);
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.dungeon_map == 1, "dungeon 4 liga a caixa de mapa");
    printf("       area_name: \"%s\"\n", st.area_name);

    /* --- 5c. Anel equipado: wActiveRing e POSICAO na caixa, nao id ------- */
    /* Medido no disassembly (code/bank2.s:4555 e 10224) e no jogo rodando no
     * PyBoy em 12/12/2026: o byte aponta para uma das 5 posicoes de
     * wRingBoxContents e $FF quer dizer "sem anel". */
    wr(&ctx, ADDR_RING_ACTIVE, 0x00);
    wr(&ctx, ADDR_RING_BOX + 0, 0x0B);   /* EXPERT'S RING na posicao 0 */
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == 0x0B, "ativo 0 = posicao 0 da caixa, anel lido da caixa");

    wr(&ctx, ADDR_RING_ACTIVE, 0xFF);
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == -1, "ativo 0xFF = nenhum anel equipado");

    wr(&ctx, ADDR_RING_ACTIVE, 0x03);
    wr(&ctx, ADDR_RING_BOX + 3, 0x2D);
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == 0x2D,
          "ativo 3 = posicao 3 da caixa (e nao o byte 3 lido como id)");
    wr(&ctx, ADDR_RING_ACTIVE, 0x00);
    wr(&ctx, ADDR_RING_BOX + 0, 0x00);

    /* --- BCD invalido nao vira numero -------------------------------- */
    wr(&ctx, ADDR_DUNGEON, 0xFF);
    wr(&ctx, ADDR_RUPEES_LO, 0x0F);   /* 0xF nao e digito BCD */
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.rupees == -1, "BCD invalido (0x0F) devolve -1 em vez de numero errado");

    printf("\nJogo: %s\n%s (%d falha%s)\n", NOME,
           falhas ? "FALHOU" : "TUDO PASSOU", falhas, falhas == 1 ? "" : "s");
    free(ctx.wram);
    return falhas ? 1 : 0;
}
