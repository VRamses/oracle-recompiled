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
 *      compilado (AGES por padrao; -DORACLE_GAME_SEASONS=1 para Seasons);
 *   7. wGameState em $C2EE, o portao que solta a tela de baixo da triforce,
 *      e lido e aparece no diagnostico da abertura.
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
#define ADDR_ITEM_B     0xC680
#define ADDR_HEART_PIECES 0xC6A4
#define ADDR_SHIELD_LEVEL 0xC6A9
#define ADDR_SWORD_LEVEL  0xC6AC
#define ADDR_ESSENCES   0xC6BB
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
#define ADDR_ITEM_B     0xC688
#define ADDR_HEART_PIECES 0xC6AC
#define ADDR_SHIELD_LEVEL 0xC6AF
#define ADDR_SWORD_LEVEL  0xC6B2
#define ADDR_ESSENCES   0xC6BF
#define ADDR_ROOM       0xCC30
#define ADDR_GROUP      0xCC2D
#define ADDR_DUNGEON    0xCC39
#define ADDR_RING_ACTIVE 0xC6CB
#define ADDR_RING_BOX    0xC6C6
#define NOME            "Ages"
#endif

#define ADDR_RINGS      0xC616
#define ADDR_GAME_STATE 0xC2EE   /* wGameState, mesmo endereco nos dois jogos */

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

    /* --- 5c. Anel equipado: wActiveRing e o ID cru, nao posicao da caixa - */
    /* Reconferido no disassembly em 13/12/2026: @checkEquipRing
     * (code__bank2.s:4539) le wActiveRing cru e compara com o ID em
     * wRingBoxContents[slot]; @bPressed (code__bank2.s:9830) limpa para $FF
     * quando o ID ativo nao esta em nenhuma das 5 posicoes. O byte $FF e
     * "sem anel"; bit 6 ligado desliga o efeito sem apagar o ID. */
    wr(&ctx, ADDR_RING_ACTIVE, 0x0B);
    wr(&ctx, ADDR_RING_BOX + 0, 0x0B);   /* EXPERT'S RING na caixa */
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == 0x0B, "ativo 0x0B = ID 0x0B lido cru, nao posicao da caixa");

    wr(&ctx, ADDR_RING_ACTIVE, 0x00);
    wr(&ctx, ADDR_RING_BOX + 0, 0x0B);
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == 0x00,
          "ativo 0 fora da caixa e lido como ID 0 (o jogo nao saneia no boot)");

    wr(&ctx, ADDR_RING_ACTIVE, 0xFF);
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == -1, "ativo 0xFF = nenhum anel equipado");

    wr(&ctx, ADDR_RING_ACTIVE, 0x83);
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == -1, "ativo com bit 6 (0x83) = anel desligado");

    wr(&ctx, ADDR_RING_ACTIVE, 0x2D);
    wr(&ctx, ADDR_RING_BOX + 3, 0x2D);
    memset(&st, 0, sizeof(st));
    oracle_read_hud_state(&ctx, &st);
    checa(st.ring_id == 0x2D, "ativo 0x2D = ID 0x2D lido cru, nao posicao 3");
    wr(&ctx, ADDR_RING_ACTIVE, 0x00);
    wr(&ctx, ADDR_RING_BOX + 0, 0x00);

    /* --- wGameState: o portao da abertura le $C2EE ---------------------- */
    wr(&ctx, ADDR_GAME_STATE, 0);
    checa(oracle_estado_jogo(&ctx) == 0,
          "wGameState 0 no logotipo e no seletor de arquivo");
    wr(&ctx, ADDR_GAME_STATE, 2);
    checa(oracle_estado_jogo(&ctx) == 2,
          "wGameState 2 = standardGameState, jogo normal");
    wr(&ctx, ADDR_GAME_STATE, 3);
    checa(oracle_estado_jogo(&ctx) == 3,
          "wGameState 3 = linkSummonedCutscene, jogo ja comecou");
    {
        oracle_diag_t d;

        memset(&d, 0, sizeof d);
        oracle_diag_abertura(&ctx, &d);
        checa(d.estado_jogo == 3, "diagnostico da abertura expoe wGameState");
    }
    checa(oracle_estado_jogo(NULL) == 0, "wGameState sem WRAM devolve 0, nao lixo");
    wr(&ctx, ADDR_GAME_STATE, 2);
    checa(oracle_write_estado_jogo(&ctx, 0) == 1 && oracle_estado_jogo(&ctx) == 0,
          "escrita do reset zera wGameState para 0");
    checa(oracle_write_estado_jogo(&ctx, 4) == 0 && oracle_estado_jogo(&ctx) == 0,
          "escrita rejeita estado fora de 0..3");
    checa(oracle_write_estado_jogo(NULL, 0) == 0,
          "escrita de wGameState sem WRAM devolve 0");

    /* --- GEAR: leitura do que esta equipado e do progresso ----------- */
    {
        oracle_gear_t g;

        wr(&ctx, ADDR_ITEM_A, 5);
        wr(&ctx, ADDR_ITEM_B, 0);
        wr(&ctx, ADDR_SWORD_LEVEL, 2);
        wr(&ctx, ADDR_SHIELD_LEVEL, 1);
        wr(&ctx, ADDR_HEART_PIECES, 2);
        wr(&ctx, ADDR_ESSENCES, (1u << 0) | (1u << 3) | (1u << 7));
        memset(&g, 0, sizeof(g));
        checa(oracle_read_gear(&ctx, &g) == 1, "GEAR le o WRAM e devolve 1");
        checa(g.item_a == 5 && g.item_b == 0,
              "GEAR le item A (5) e item B vazio (0), sem trocar de botao");
        checa(g.espada_nivel == 2 && g.escudo_nivel == 1,
              "GEAR le nivel de espada 2 e escudo 1");
        checa(g.heart_pieces == 2,
              "GEAR le 2 pecas de coracao (0..3, a quarta vira coracao)");
        checa(g.essencias == 3,
              "GEAR conta 3 essencias nos bits 0, 3 e 7 de wEssencesObtained");

        /* Valores fora da faixa nao viram "L9", "4/4" nem item inexistente. */
        wr(&ctx, ADDR_ITEM_A, 0xFF);
        wr(&ctx, ADDR_ITEM_B, 0x68);
        wr(&ctx, ADDR_SWORD_LEVEL, 9);
        wr(&ctx, ADDR_SHIELD_LEVEL, 4);
        wr(&ctx, ADDR_HEART_PIECES, 4);
        wr(&ctx, ADDR_ESSENCES, 0xFF);
        memset(&g, 0, sizeof(g));
        checa(oracle_read_gear(&ctx, &g) == 1, "GEAR aceita o retrato com valores fora da faixa");
        checa(g.item_a == -1 && g.item_b == -1,
              "GEAR marca item A/B fora de 0..0x67 como ilegivel, nao como equipado");
        checa(g.espada_nivel == -1 && g.escudo_nivel == -1,
              "GEAR marca nivel de espada/escudo maior que 3 como ilegivel");
        checa(g.heart_pieces == -1,
              "GEAR marca contador de pecas de coracao 4 como ilegivel");
        checa(g.essencias == 8, "GEAR nunca conta mais que 8 essencias");

        /* Sem WRAM: devolve 0 e nao inventa leitura. */
        memset(&g, 0x55, sizeof(g));
        checa(oracle_read_gear(NULL, &g) == 0 && g.item_a == -1 &&
              g.espada_nivel == -1 && g.essencias == -1,
              "GEAR sem WRAM devolve 0 com campos ilegiveis, sem lixo");
        checa(oracle_read_gear(&ctx, NULL) == 0,
              "GEAR sem destino devolve 0");
    }

    /* --- HUD do topo: portao do overlay X/Y (so no Ages) -------------- */
#if ORACLE_JOGO
    checa(oracle_hud_topo_visivel(&ctx) == 0,
          "HUD do topo do port fica desligado no Seasons");
#else
    wr(&ctx, ADDR_GAME_STATE, 2);
    wr(&ctx, 0xCBE7, 0);
    wr(&ctx, 0xCBCB, 0);
    checa(oracle_hud_topo_visivel(&ctx) == 1,
          "campo normal com HUD visivel e sem menu do jogo mostra o topo");
    wr(&ctx, 0xCBE7, 0xFF);
    checa(oracle_hud_topo_visivel(&ctx) == 0,
          "hideStatusBar (wDontUpdateStatusBar=$FF) esconde o topo");
    wr(&ctx, 0xCBE7, 0);
    wr(&ctx, 0xCBCB, 2);
    checa(oracle_hud_topo_visivel(&ctx) == 0,
          "menu do proprio jogo aberto (wOpenedMenuType=2) esconde o topo");
    wr(&ctx, 0xCBCB, 0);
    wr(&ctx, ADDR_GAME_STATE, 3);
    checa(oracle_hud_topo_visivel(&ctx) == 0,
          "wGameState 3 (cutscene) esconde o topo");
    checa(oracle_hud_topo_visivel(NULL) == 0,
          "HUD do topo sem contexto devolve 0");
    wr(&ctx, ADDR_GAME_STATE, 2);
#endif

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
