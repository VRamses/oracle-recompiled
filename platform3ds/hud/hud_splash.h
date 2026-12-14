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

/* Instante em que a tela de baixo para de animar: o fim da entrada de 400 ms.
 * Dali ate o fim do splash a tela de baixo fica parada e acesa, e o aparelho
 * congela exatamente este quadro ate o jogo comecar. A tela de baixo nao
 * participa da saida para o preto: quem sai e so a de cima, que entrega o
 * lugar ao jogo. Medido no PC em 13/12/2026 (hud_splash_probe): no quadro do
 * fim do splash (t = HUD_SPLASH_MS) a tela de baixo sai com ZERO pixel aceso,
 * e era esse preto que ficava congelado ate o jogo comecar. */
#define HUD_SPLASH_PARADO_MS 400

/* Desenha um quadro do splash no instante t_ms, de 0 a HUD_SPLASH_MS.
 * A tela de baixo leva a triforce com o credito do port. A tela de cima nao
 * leva nada: hud_splash_topo() existe so para as previas no PC (e para
 * conferir o desenho grande), o platform_3ds.c nao chama mais. */
void hud_splash_topo(uint16_t* fb, int w, int h, int t_ms);
void hud_splash_baixo(uint16_t* fb, int w, int h, int t_ms);

#endif /* HUD_SPLASH_H */
