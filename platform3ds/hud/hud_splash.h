/*
 * hud_splash.h - tela de abertura do port: a triforce antes do jogo.
 *
 * Fica fora do libctru pelo mesmo motivo do hud.c: recebe apenas um
 * framebuffer linear RGB565 (w x h, row 0 = topo, um uint16_t por pixel),
 * entao o mesmo desenho roda no PC (hud_splash_preview.c) e no aparelho.
 * O platform_3ds.c e o unico que sabe converter isso para o GSP e trocar o
 * buffer da tela.
 */

#ifndef HUD_SPLASH_H
#define HUD_SPLASH_H

#include <stdint.h>

/* Tempo total do splash, do primeiro pixel ao ultimo quadro preto. O jogo so
 * comeca a rodar depois disso; qualquer tecla de acao encurta a espera. */
#define HUD_SPLASH_MS 2400

/* Desenha um quadro do splash no instante t_ms, de 0 a HUD_SPLASH_MS.
 * A tela de cima leva a triforce grande com o nome do jogo; a de baixo leva a
 * mesma triforce menor com o credito do port. */
void hud_splash_topo(uint16_t* fb, int w, int h, int t_ms);
void hud_splash_baixo(uint16_t* fb, int w, int h, int t_ms);

#endif /* HUD_SPLASH_H */
