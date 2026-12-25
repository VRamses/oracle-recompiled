/*
 * hud_itens.h - tela de baixo com abas: ITENS, MAPA e SALVAR.
 *
 * Por que existe: o menu START do Oracle (Grade 4x4 de 16 itens + os dois
 * itens equipados) mora em RAM no proprio jogo, entao da para espelhar e
 * editar essa grade de fora, na tela de baixo, sem tocar no codigo do jogo.
 * Enderecos (banco 0 fixo, ver oracle_state.h):
 *
 *   wInventoryStorage  16 bytes, 4x4 (INVENTORY_CAPACITY = $10)
 *   wInventoryA        id do item do botao A
 *   wInventoryB        id do item do botao B
 *
 * O jogo le esses bytes na hora de usar o item (code/parentItemUsage.s),
 * entao escrever neles vale no uso seguinte, sem reiniciar.
 *
 * Este arquivo nao conhece libctru nem a ROM: recebe um framebuffer linear
 * RGB565 e o estado abaixo, e devolve qual retangulo foi tocado. O chamador
 * (platform_3ds.c) e quem le o WRAM e quem grava de volta.
 *
 * Layout (320x240, coordenada logica com 0,0 no canto superior esquerdo):
 *
 *   y   0.. 21   topo: coracoes, gemas, aneis, e a telemetria FPS/DROP
 *   y  24..190   conteudo da aba (grade 4x4 de cartoes na aba ITENS)
 *   y 194..206   linha de status: item selecionado a esquerda, toque a direita
 *   y 208..237   barra de abas no rodape (ITENS / MAPA / SALVAR)
 *
 * A barra de abas fica no rodape, como no menu do proprio jogo e como na tela
 * do Zelda Oracle do Virtual Console; L e R tambem trocam de aba, entao mesmo
 * que o painel resistivo nao entregue toque abaixo de y=191 as abas continuam
 * acessiveis. O valor cru do toque aparece na linha de status justamente para
 * provar no aparelho qual e a faixa util do painel.
 */

#ifndef HUD_ITENS_H
#define HUD_ITENS_H

#include <stdint.h>

#include "hud.h"

#define HUD_ITENS_SLOTS 16

/* Abas, na ordem em que aparecem no rodape. */
#define HUD_ABA_ITENS  0
#define HUD_ABA_MAPA   1
#define HUD_ABA_SALVAR 2
#define HUD_ABA_CONFIG 3
#define HUD_ABA_TOTAL  4

/* O que foi tocado. indice = aba (0..3) ou slot (0..15); nos alvos A e B
 * o indice e -1. */
#define HUD_ALVO_NENHUM 0
#define HUD_ALVO_ABA    1
#define HUD_ALVO_SLOT   2
#define HUD_ALVO_A      3
#define HUD_ALVO_B      4
#define HUD_ALVO_GRAVAR 5
#define HUD_ALVO_IDIOMA 6

typedef struct {
    int tipo;
    int indice;
} hud_itens_alvo_t;

/* Telas do menu novo do Ages (hud_ages.c). O Seasons continua nas abas
 * antigas; estes valores so valem quando jogo == 0. */
#define HUD_AGES_MAPA   0
#define HUD_AGES_ITENS  1
#define HUD_AGES_ANEIS  2    /* subpagina RINGS, dentro de ITENS */
#define HUD_AGES_PAUSA  3
#define HUD_AGES_GEAR   4    /* visao geral somente leitura */
#define HUD_AGES_CAMPO  5    /* tela de campo, fora do menu */

typedef struct {
    int aba;                        /* HUD_ABA_* */
    int jogo;                       /* 0 = Ages, 1 = Seasons (escolhe os icones) */
    uint8_t slot[HUD_ITENS_SLOTS];  /* id do item por slot, 0 = vazio */
    int slot_valido;                /* 1 = grade lida do WRAM com sanidade */
    uint8_t item_a, item_b;         /* Ages: itens X/Y da ponte; Seasons: A/B */
    int selecionado;                /* slot em foco, -1 = nenhum */

    /* Tudo que a aba MAPA mostra vem do hud_state_t que o HUD ja usa. */
    const hud_state_t* hud;

    /* Aba SALVAR. */
    int save_ok;                    /* 1 = o ultimo flush do SRAM deu certo */
    int save_pendente;              /* 1 = ha SRAM alterado ainda nao gravado */
    int sram_bytes;                 /* tamanho do SRAM em bytes, 0 = desconhecido */
    char save_hora[8];              /* "21:34" do ultimo flush, "" = nenhum */
    unsigned save_contagem;         /* quantos flushes desde o boot */

    /* Aba CONFIG. O idioma em si mora no hud_i18n (hud_lang_get), que e o que
     * o desenho consulta; aqui fica so o que o chamador sabe e o desenho nao. */
    int audio_qualidade;            /* 1 = audio de qualidade alta (tecla Y) */
    int audio_pan;                  /* 1 = pan ligado (tecla X)      */
    int cfg_ok;                     /* 1 gravou, 0 falhou, -1 nao tentou */
    char cfg_caminho[44];           /* "SDMC:/3DS/ORACLE/HUD.CFG" ou ""  */

    /* Rodape de diagnostico do toque. toque_x < 0 = nenhum toque ainda.
     * Serve para conferir no aparelho se a minha conta de coordenada da tela
     * de baixo esta certa: o dedo encostado no canto mostra o que eu recebi.
     * cru_* e o valor como o painel entregou, sem conversao nenhuma; cru_max_*
     * e a maior coordenada ja vista, que revela a faixa util do painel. */
    int toque_x, toque_y;
    unsigned toque_contagem;
    int cru_x, cru_y;
    int cru_max_x, cru_max_y;

    /* --- Menu novo do Ages (hud_ages.c) ---------------------------------
     * O Seasons nao usa nada daqui. tela = HUD_AGES_*; pausa e uma sobreposicao
     * modal por cima da tela atual. caixa/obtidos/ativo sao os aneis lidos do
     * WRAM (ver oracle_read_rings); anel_sel e o indice na lista de aneis
     * obtidos (0..total-1), nao o id.
     *
     * GEAR e somente leitura: item_a/item_b (itens X/Y lidos para os cartoes)
     * e os quatro campos abaixo sao o que ela mostra, alem dos aneis. Espada e
     * escudo usam 0 = ainda nao tem, 1..3 = nivel, -1 = valor ilegivel;
     * essencias = 0..8; heart_pieces = 0..3 pecas (a quarta vira coracao). */
    int ages_tela;                  /* HUD_AGES_* */
    int ages_pausa;                 /* 1 = menu de pausa na tela de baixo  */
    int ages_pausa_sel;             /* 0 = CONTINUAR, 1 = SAIR             */
    int ages_confirma_sair;         /* 1 = pedindo confirmacao do SAIR     */
    int ages_cfg;                   /* 1 = subpagina de configuracao       */
    int ages_cfg_sel;               /* 0 = idioma, 1 = audio, 2 = stereo   */
    int ages_caixa[5];              /* ids 0..63, ou -1 = vazio            */
    uint8_t ages_obtidos[8];        /* bitfield dos 64 aneis               */
    int ages_total_aneis;
    int ages_anel_ativo;            /* id do anel (0..63), -1 = nenhum      */
    int ages_anel_sel;              /* indice na lista de obtidos           */
    int ages_anel_pagina;
    int ages_espada_nivel;          /* 0 = sem espada, 1..3, -1 = ilegivel  */
    int ages_escudo_nivel;          /* 0 = sem escudo, 1..3, -1 = ilegivel  */
    int ages_essencias;             /* 0..8, -1 = ilegivel                  */
    int ages_heart_pieces;          /* 0..3 pecas, -1 = ilegivel            */
} hud_itens_state_t;

/* Qual retangulo esta em (x,y), nas coordenadas logicas de 320x240 com (0,0)
 * no canto superior esquerdo como o jogador ve. A aba entra na conta porque
 * o botao GRAVAR e a grade 4x4 ocupam a mesma faixa de y em abas diferentes. */
hud_itens_alvo_t hud_itens_hit(int aba, int x, int y);

/* Move a selecao pela grade 4x4 (dx/dy = -1, 0 ou 1), com volta pelas bordas.
 * Devolve o novo indice selecionado. */
int hud_itens_move(hud_itens_state_t* st, int dx, int dy);

/* Equipa o item do slot selecionado no botao A (alvo == HUD_ALVO_A) ou B.
 * Nao escreve no jogo: preenche *id_escrito com o id a gravar no WRAM e
 * devolve 1. Devolve 0 quando nao ha o que equipar (slot vazio, sem selecao
 * ou slot_valido == 0) e *id_escrito fica -1. */
int hud_itens_equipa(hud_itens_state_t* st, int alvo, int* id_escrito);

/* Aplica no estado a troca ja feita no WRAM (o chamador grava e depois
 * confirma aqui, para a tela nao mostrar um item que nao foi para o jogo). */
void hud_itens_confirma(hud_itens_state_t* st, int alvo, int id);

void hud_itens_render(uint16_t* fb, int w, int h, const hud_itens_state_t* st);

/* --- Geometria publica ------------------------------------------------
 * Fica aqui, e nao solta dentro do .c, para o teste conferir o hit-test sem
 * numero magico e para o preview desenhar do mesmo tamanho que o aparelho. */

#define HUD_TOPO_H        22   /* faixa dos contadores, sempre visivel    */
#define HUD_CONTEUDO_Y    24   /* primeira linha do conteudo das abas     */
#define HUD_STATUS_Y      194  /* linha unica de status e calibracao      */
#define HUD_ABA_Y         208  /* barra de abas no rodape                 */
#define HUD_ABA_H         30
#define HUD_ABA_X0        4    /* x da primeira aba                       */
#define HUD_ABA_PASSO     79   /* distancia entre as abas                 */
#define HUD_ABA_LARG      76   /* largura de uma aba (4 cabem em 320)     */

/* Aba CONFIG: as duas caixas de idioma, EN a esquerda e PT a direita. A caixa
 * inteira da linha e o alvo de toque (HUD_ALVO_IDIOMA), nao so o texto. */
#define HUD_CFG_LINHA_Y   28
#define HUD_CFG_LINHA_H   34
#define HUD_CFG_CAIXA_W   66
#define HUD_CFG_CAIXA_H   26
#define HUD_CFG_EN_X      148
#define HUD_CFG_PT_X      218

/* Grade 4x4 da aba ITENS: cartao de 60x40 com o icone 16x16 dobrado (32x32)
 * em cima e o nome so na linha de status, para o icone ficar grande. */
#define HUD_GRADE_X       6
#define HUD_GRADE_Y       24
#define HUD_CELULA_W      60
#define HUD_CELULA_H      40
#define HUD_CELULA_PASSO_X 62
#define HUD_CELULA_PASSO_Y 42
#define HUD_ICONE_ESCALA  2

/* Botoes A e B: circulos de 44 px na coluna da direita, como os botoes de
 * item da tela do Virtual Console. A caixa de toque e quadrada e envolve o
 * circulo, para o dedo nao precisar acertar a curva. HUD_ALVO_X e a borda
 * esquerda da caixa: 268 deixa 16 px de folga depois da ultima coluna da
 * grade (que termina em 252) e 8 px de margem na direita da tela. */
#define HUD_ALVO_X        268
#define HUD_ALVO_Y_A      36
#define HUD_ALVO_Y_B      100
#define HUD_ALVO_LADO     44

/* Aba SALVAR: o botao grande de gravar no cartao. */
#define HUD_GRAVAR_X      40
#define HUD_GRAVAR_Y      64
#define HUD_GRAVAR_W      240
#define HUD_GRAVAR_H      56

/* Ultima linha da tela que ainda vale como alvo de toque. O painel resistivo
 * do 3DS pode nao entregar a faixa de baixo; o valor real aparece no campo
 * cru da linha de status e este numero e ajustado quando o aparelho responder. */
#define HUD_TOQUE_Y_MAX   239

/* Uma celula da grade 4x4 que contem o ponto? -1 quando nao. */
int hud_itens_slot_em(int x, int y);

#endif /* HUD_ITENS_H */
