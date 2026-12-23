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

/* Equipamento e progresso mostrados pela tela GEAR do Ages (somente leitura).
 * Nao e uma segunda tela de equipar: item A/B sao os mesmos bytes que o jogo
 * usa nos botoes, e espada/escudo/essencias/pecas de coracao so sao lidos.
 *
 * Valores:
 *   item_a, item_b   id de treasure 0..0x67; 0 = botao vazio; -1 = ilegivel
 *   espada_nivel     0 = sem espada, 1..3 = nivel; -1 = valor fora da faixa
 *   escudo_nivel     0 = sem escudo, 1..3 = nivel; -1 = valor fora da faixa
 *   essencias        quantas das 8 essencias (bits de wEssencesObtained)
 *   heart_pieces     0..3 pecas guardadas (a quarta vira coracao); -1 = fora da faixa
 *
 * As funcoes de escrita continuam sendo as de inventario/aneis; GEAR nao tem
 * caminho de escrita. Devolve 1 se havia WRAM para ler, 0 se nao. */
typedef struct {
    int item_a;
    int item_b;
    int espada_nivel;
    int escudo_nivel;
    int essencias;
    int heart_pieces;
} oracle_gear_t;

int oracle_read_gear(GBContext* ctx, oracle_gear_t* g);

/* Aneis do Ages: a caixa (wRingBoxContents, 5 posicoes), o bitfield do que o
 * jogador possui (64 bits) e o anel ativo (wActiveRing, id 0..63 ou -1).
 * O id de cada anel e 0..63; 0xFF na caixa quer dizer posicao vazia.
 *
 * wActiveRing guarda o ID do anel, nao a posicao na caixa. O codigo do jogo
 * confirma: em code/bank2.s, @checkEquipRing le wActiveRing, busca a caixa na
 * posicao do cursor e grava o ID encontrado; ringMenu_drawEquippedRingSprite
 * compara o ID ativo com cada byte da caixa. O bit 6 de wActiveRing desliga o
 * anel temporariamente (disableActiveRing); nesse estado ele nao conta como
 * ativo para o E nem para os efeitos. */
#define ORACLE_ANEIS_CAIXA_N 5
typedef struct {
    uint8_t caixa[ORACLE_ANEIS_CAIXA_N];   /* id 0..63, ou 0xFF = vazio   */
    uint8_t obtidos[8];                    /* bitfield de 64 aneis        */
    int ativo;                             /* id do anel, -1 = nenhum     */
    int total;                             /* quantos aneis possui        */
} oracle_aneis_t;

/* Le os aneis. Devolve 1 se a leitura parece valida (ao menos um byte da
 * caixa e id ou 0xFF). */
int oracle_read_rings(GBContext* ctx, oracle_aneis_t* r);

/* Coloca o anel em uma posicao da caixa (0..4). id 0..63; id 0xFF esvazia a
 * posicao. Devolve 1 se escreveu. */
int oracle_write_ring_box(GBContext* ctx, int pos, int id);

/* Equipa o anel de id 0..63 (wActiveRing = id); -1 tira o anel (0xFF).
 * Devolve 0 se o id estiver fora da faixa. */
int oracle_write_ring_active(GBContext* ctx, int id);

/* 1 = algum menu do proprio jogo esta aberto. Le wOpenedMenuType em $CBCB:
 * 0 = jogo normal, 1 = inventario, 2 = mapa, 3 = menu de salvar/sair, ... O
 * $CBB3 NAO serve para isso: e o estado de wSaveQuitMenu, mas divide o
 * endereco com wRingMenu.selectedRing, que guarda o id do anel (0..63) ou
 * $FF e pode ficar com valor antigo depois de fechar. Serve para nao
 * sequestrar Start/Select enquanto o proprio jogo esta com um menu aberto. */
int oracle_menu_original_aberto(GBContext* ctx);

/* 1 = o HUD do proprio jogo esta na tela de campo e visivel. So no Ages: em
 * Seasons o HUD de cima ainda e o original, e a funcao devolve 0. Exigir tudo
 * isto evita desenhar os cartoes X/Y do port sobre o titulo, uma cena, o
 * menu START ou um carregamento:
 *   wGameState ($C2EE) == 2         campo normal, nao LoadingRoom nem cutscene
 *   wDontUpdateStatusBar ($CBE7) == 0  hideStatusBar poe $FF; showStatusBar e
 *                                      a carga de sala voltam para 0
 *   wOpenedMenuType ($CBCB) == 0    nenhum menu do jogo aberto
 * O menu proprio do port nao aparece aqui: a tela de baixo e dele, e o topo
 * continua mostrando o campo com X/Y, como no estudo da tela de baixo. */
int oracle_hud_topo_visivel(GBContext* ctx);

/* Le wGameState em $C2EE (o mesmo endereco nos dois jogos). A tabela que o
 * runGameLogic despacha diz: 0 = initializeGame, 1 = loadingRoom, 2 =
 * standardGameState, 3 = linkSummonedCutscene. No logotipo e no seletor de
 * arquivo o jogo ainda nao passou por initializeGame, entao o byte fica em 0;
 * e a partir de 2 que existe jogo rodando de verdade. O portao da tela de
 * baixo usa >= 2 para esperar a escolha do arquivo, e nao uma tecla qualquer.
 * Devolve 0 quando nao ha WRAM para ler. */
int oracle_estado_jogo(GBContext* ctx);

/* Zera/grava wGameState ($C2EE, so valores 0..3). Usado pelo QUIT do port
 * logo depois de gb_context_reset, porque o reset nao limpa o WRAM e o portao
 * da tela de baixo leria o estado 2 da partida anterior como se o jogo
 * continuasse. Devolve 1 se escreveu. */
int oracle_write_estado_jogo(GBContext* ctx, int estado);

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
    int estado_jogo; /* wGameState, $C2EE */
} oracle_diag_t;

void oracle_diag_abertura(GBContext* ctx, oracle_diag_t* d);

#endif /* ORACLE_STATE_H */
