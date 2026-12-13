/*
 * hud_cena.h - cena sintetica do HUD, para testar a tela de baixo SEM ROM.
 *
 * Preenche um hud_state_t com valores fixos. Quando o mapa importa, fabrica o
 * WRAM com o layout de uma dungeon (ou com os flags de sala visitada do
 * overworld) e chama o MESMO leitor que o port usa em tempo real
 * (oracle_read_map / oracle_read_worldmap). Assim o PC (hud_preview.c) e o
 * aparelho (test/video_test.c) desenham exatamente a mesma tela, e o print do
 * New 2DS pode ser comparado com hud_preview.bmp e hud_mundo.bmp.
 */

#ifndef HUD_CENA_H
#define HUD_CENA_H

#include "hud.h"

/* Devolve 1 se o leitor achou o mapa; 0 se o estado saiu sem mapa (nesse caso
 * o HUD escreve MAPA --, que tambem e informacao). */
int hud_cena_dungeon(hud_state_t* st);
int hud_cena_mundo(hud_state_t* st);

#endif /* HUD_CENA_H */
