/*
 * control_bridge.h - ponte do modelo de controle ALBW do Ages.
 *
 * A ponte troca os dois slots nativos de item (wInventoryA/B) por dois itens
 * sentinela fixos: espada no B e escudo no R. Os itens de X e Y ficam em
 * canais proprios, guardados nos 16 bytes livres do inicio da SRAM (A000).
 * O jogo continua rodando o codigo original; so a criacao dos itens e a
 * leitura do escudo passam por aqui.
 *
 * O C gerado do jogo chama oracle_control_bridge_before_items() no inicio de
 * checkUseItems (06:48b3) e oracle_control_bridge_after_items() no fim
 * (loc_4932). A entrada do port chama set_extra() uma vez por quadro.
 */
#ifndef ORACLE_CONTROL_BRIDGE_H
#define ORACLE_CONTROL_BRIDGE_H

#include <stdint.h>

#include "gbrt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Botoes extras do port, ativos em nivel alto. X e Y usam os mesmos bits dos
 * canais nativos Select (0x04) e Start (0x08), que a ponte injeta em
 * wGameKeysPressed/wGameKeysJustPressed. R nao entra em wGameKeysPressed: o
 * escudo e escrito direto em wUsingShield. */
#define ORACLE_EXTRA_B 0x01u
#define ORACLE_EXTRA_R 0x02u
#define ORACLE_EXTRA_X 0x04u
#define ORACLE_EXTRA_Y 0x08u

extern uint8_t g_extra_buttons;
extern uint8_t g_extra_buttons_just;

/* Chamado pela entrada do port uma vez por quadro. just sao os botoes que
 * desceram neste quadro. */
void oracle_control_bridge_set_extra(uint8_t held, uint8_t just);

/* Chamado pelo C gerado do Ages. */
void oracle_control_bridge_before_items(GBContext* ctx);
void oracle_control_bridge_after_items(GBContext* ctx);

/* Le os itens de X e Y do arquivo ativo. Devolve 1 quando o save foi lido. */
int oracle_control_bridge_get_xy(GBContext* ctx, int* x, int* y);

/* Grava o item de X (slot 0) ou Y (slot 1) no arquivo ativo. Aceita 0 para
 * esvaziar; espada, escudo, Biggoron e itens sem uso direto sao recusados. */
int oracle_control_bridge_set_xy(GBContext* ctx, int slot, int id);

#ifdef __cplusplus
}
#endif

#endif /* ORACLE_CONTROL_BRIDGE_H */
