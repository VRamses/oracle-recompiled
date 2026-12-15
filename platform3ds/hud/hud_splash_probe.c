/*
 * hud_splash_probe.c - conta quantos pixels do splash saem do preto em cada
 * instante da linha do tempo, no PC.
 *
 * Existe para responder a uma pergunta que o preview em BMP nao responde de
 * olho: no instante que o aparelho congela na tela de baixo, o quadro esta com
 * a triforce ou esta preto? O platform_3ds.c redesenha a tela de baixo uma vez
 * no fim da abertura e deixa aquele quadro parado ate o jogo comecar, entao se
 * o quadro do fim for preto, a tela fica preta.
 *
 * Uso: ./hud_splash_probe.exe
 */

#include "hud_splash.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define W 320
#define H 240

static uint16_t g_fb[W * H];

/* Desenha a tela de baixo no instante pedido e devolve quantos pixels nao sao
 * pretos, o maior canal vermelho encontrado e o brilho total. */
static void mede(int t, unsigned* fora_do_preto, unsigned* maior_r,
                 unsigned long long* brilho)
{
    *fora_do_preto = 0;
    *maior_r = 0;
    *brilho = 0;

    hud_splash_baixo(g_fb, W, H, t);

    for (int i = 0; i < W * H; ++i) {
        const uint16_t p = g_fb[i];
        const unsigned r = (unsigned)((p >> 11) & 0x1Fu);
        const unsigned g = (unsigned)((p >> 5) & 0x3Fu);
        const unsigned b = (unsigned)(p & 0x1Fu);
        if (p) ++(*fora_do_preto);
        if (r > *maior_r) *maior_r = r;
        *brilho += r + g + b;
    }
}

int main(void)
{
    /* Os instantes que importam: o zero, o meio da entrada, o quadro que o
     * aparelho congela (HUD_SPLASH_PARADO_MS), o meio do splash, o comeco da
     * saida e o fim. O fim entra na lista de proposito: e o valor que o
     * platform_3ds.c usava para congelar a tela de baixo ate 13/12/2026. */
    static const int tempos[] = { 0, 100, 200, HUD_SPLASH_PARADO_MS, 1200, 2000,
                                  2200, 2400 };
    const int n = (int)(sizeof tempos / sizeof tempos[0]);
    unsigned congelado = 0;

    printf("hud_splash_probe: tela de baixo %dx%d, HUD_SPLASH_MS = %d ms, "
           "quadro congelado em %d ms\n",
           W, H, HUD_SPLASH_MS, HUD_SPLASH_PARADO_MS);
    printf("  %-9s %-14s %-8s %s\n", "t (ms)", "pixels acesos", "maior R",
           "brilho total");

    for (int i = 0; i < n; ++i) {
        unsigned fora = 0, maior_r = 0;
        unsigned long long brilho = 0;

        mede(tempos[i], &fora, &maior_r, &brilho);
        if (tempos[i] == HUD_SPLASH_PARADO_MS) congelado = fora;
        printf("  %-9d %-14u %-8u %llu%s\n", tempos[i], fora, maior_r, brilho,
               fora == 0 ? "   <- PRETO" : "");
    }

    /* O teste que interessa: o quadro que fica parado na tela de baixo nao pode
     * ser preto. Era exatamente esse o defeito do aparelho em 13/12/2026. */
    printf("quadro congelado: %u pixels acesos\n", congelado);
    if (congelado == 0) {
        printf("FALHA: a tela de baixo ficaria preta na abertura\n");
        return 1;
    }
    printf("OK: a tela de baixo fica na triforce acesa\n");
    return 0;
}
