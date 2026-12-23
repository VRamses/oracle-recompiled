/*
 * hud_ages.h - tela de baixo do Oracle of Ages no estilo do menu START do
 * proprio jogo, com a orientacao de botoes do ALBW.
 *
 * O rodape tem GEAR (a esquerda) e ITENS (a direita). GEAR e uma visao geral
 * somente leitura de equipamento, progresso e aneis, como o Gear do ALBW:
 * nao equipa nada. ITENS e a face principal, o estado inicial e a unica tela
 * de equipar; RINGS e uma subpagina dela (botao no topo ou Select), nao uma
 * aba de rodape. O mapa continua acessivel pelo botao MAPA. O desenho usa a
 * paleta medida do menu START original do Ages: branco, creme, rosa, roxo,
 * dourado e preto. Nada aqui le RAM nem usa libctru: entra o framebuffer
 * linear RGB565 e o hud_itens_state_t preenchido pelo platform_3ds.c.
 */

#ifndef HUD_AGES_H
#define HUD_AGES_H

#include "hud_itens.h"

/* Tela que aparece fora do menu e para onde o menu fecha. ITENS e a cara
 * principal; RINGS e uma subpagina dela e GEAR nao pode virar o padrao. */
#define HUD_AGES_TELA_PADRAO HUD_AGES_ITENS

typedef enum {
    HUD_AGES_ALVO_NENHUM = 0,
    HUD_AGES_ALVO_ABA_GEAR,    /* botao GEAR no rodape                   */
    HUD_AGES_ALVO_ABA_ITENS,   /* botao ITENS no rodape                  */
    HUD_AGES_ALVO_SUBPAGINA,   /* botao ITENS/RINGS na faixa de cima      */
    HUD_AGES_ALVO_MAPA,        /* botao MAPA na faixa de cima            */
    HUD_AGES_ALVO_CFG,         /* botao CFG na faixa de cima             */
    HUD_AGES_ALVO_SLOT,        /* celula 0..15 da grade de itens        */
    HUD_AGES_ALVO_X,           /* cartao do botao X (slot A)             */
    HUD_AGES_ALVO_Y,           /* cartao do botao Y (slot B)             */
    HUD_AGES_ALVO_ANEL,        /* anel 0..(total-1) da lista de obtidos  */
    HUD_AGES_ALVO_ANEL_CAIXA,  /* posicao 0..4 da caixa de aneis         */
    HUD_AGES_ALVO_SEM_ANEL,    /* botao SEM ANEL                         */
    HUD_AGES_ALVO_PAG_ANT,     /* pagina anterior da lista de aneis      */
    HUD_AGES_ALVO_PAG_PROX,    /* pagina seguinte da lista de aneis      */
    HUD_AGES_ALVO_CFG_LANG,    /* botao de idioma; indice 0 EN, 1 PT     */
    HUD_AGES_ALVO_CFG_AUDIO,   /* botao de audio; indice 0 ON, 1 OFF     */
    HUD_AGES_ALVO_CFG_PAN,     /* botao de stereo; indice 0 ON, 1 OFF    */
    HUD_AGES_ALVO_PAUSA_CONT,  /* botao CONTINUAR da pausa              */
    HUD_AGES_ALVO_PAUSA_SAIR   /* botao SAIR da pausa                   */
} hud_ages_alvo_t;

/* Retorna o alvo tocado em (x,y) e, quando faz sentido, o indice em *indice
 * (slot 0..15, anel, posicao da caixa, 0/1 do botao). Em pausa so os botoes
 * da pausa respondem. Devolve HUD_AGES_ALVO_NENHUM quando nada foi tocado. */
hud_ages_alvo_t hud_ages_hit(const hud_itens_state_t* st, int x, int y,
                             int* indice);

/* Desenha a tela inteira (ou a pausa por cima) em fb[w*h]. */
void hud_ages_render(uint16_t* fb, int w, int h,
                     const hud_itens_state_t* st);

#endif /* HUD_AGES_H */
