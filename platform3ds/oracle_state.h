/*
 * oracle_state.h - le do WRAM do jogo os valores que o HUD mostra.
 *
 * Fica separado do hud.c de proposito: hud.c desenha, este arquivo sabe
 * ONDE cada valor mora. Assim a pesquisa de mapa de RAM nao encosta no
 * desenho, e um endereco errado se conserta aqui, num lugar so.
 */

#ifndef ORACLE_STATE_H
#define ORACLE_STATE_H

#include "gbrt.h"      /* GBContext */
#include "hud/hud.h"   /* hud_state_t */

#define ORACLE_HUD_LIDO    0x01
#define ORACLE_HUD_LIDO_OK 0x02

/* Qual jogo este binario embute, na numeracao das tabelas geradas:
 * 0 = Ages, 1 = Seasons. Vem do -DORACLE_GAME_SEASONS do CMakeLists. */
#if defined(ORACLE_GAME_SEASONS) && ORACLE_GAME_SEASONS
#define ORACLE_JOGO 1
#else
#define ORACLE_JOGO 0
#endif

/* Preenche st a partir do estado do jogo. Campo que nao da para ler
 * com seguranca recebe -1 e o hud.c desenha zero (ou nada) no lugar.
 * Devolve mascara de ORACLE_HUD_LIDO_*. */
int oracle_read_hud_state(GBContext* ctx, hud_state_t* st);

/* Le a grade de 8x8 salas do andar atual da dungeon (hud_map_t).
 * Devolve 1 se conseguiu montar o mapa, 0 se nao (overworld, offsets
 * estranhos, bloco nao achado). st->map ja vem preenchido por
 * oracle_read_hud_state; esta funcao existe para teste isolado. */
int oracle_read_map(GBContext* ctx, hud_map_t* m);

/* Le a janela 7x7 do overworld em volta da sala atual (hud_world_t) e os
 * flags de sala visitada do jogo. Devolve 1 se conseguiu, 0 se esta dentro
 * de dungeon/indoor ou se o mapa nao faz sentido. st->world ja vem
 * preenchido por oracle_read_hud_state; esta funcao existe para teste. */
int oracle_read_worldmap(GBContext* ctx, hud_world_t* wm);

/* Le os 16 slots do inventario (wInventoryStorage) e os itens equipados em A
 * e B. Devolve 1 se o inventario parece valido, 0 se ainda e lixo de boot
 * (nenhum byte fora da faixa de id ou todos zerados). */
int oracle_read_inventory(GBContext* ctx, uint8_t slots[16], int* item_a,
                          int* item_b);

/* Escrevem direto no WRAM. O jogo le wInventoryA / wInventoryB a cada uso do
 * botao, entao a troca vale no proximo toque, sem reiniciar. Devolvem 1 se
 * escreveram (id fora da faixa de tesouro, ou slot fora de 0-15, nao escreve).
 * Nao tocam em wObtainedTreasureFlags: o jogador continua com o que possui. */
int oracle_write_item_a(GBContext* ctx, int id);
int oracle_write_item_b(GBContext* ctx, int id);
int oracle_write_item_slot(GBContext* ctx, int slot, int id);

/* Retrato cru do WRAM que o HUD usa, sem nenhum portao de sanidade: os bytes
 * exatamente como estao. Existe para o log da abertura dizer o que o jogo tem
 * no logotipo, no titulo e no seletor de arquivo, que e o que decide o portao
 * de quando a tela de baixo pode sair da triforce. */
typedef struct {
    int vida_cur;    /* quartos de coracao, $C6AA no Ages e $C6A2 no Seasons */
    int vida_max;
    int rupees_lo;
    int rupees_hi;
    int grupo;       /* wActiveGroup */
    int sala;        /* wActiveRoom */
    int dungeon;     /* wDungeonIndex, 0xFF = overworld */
    int item_a;
    int item_b;
    int anel;        /* wActiveRing */
} oracle_diag_t;

void oracle_diag_abertura(GBContext* ctx, oracle_diag_t* d);

#endif /* ORACLE_STATE_H */
