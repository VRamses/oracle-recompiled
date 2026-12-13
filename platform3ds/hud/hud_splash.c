/*
 * hud_splash.c - a triforce que aparece antes do jogo comecar.
 *
 * Desenho puro sobre um framebuffer linear RGB565: nao le ROM, nao le WRAM e
 * nao conhece o libctru, entao hud_splash_preview.c gera os mesmos quadros no
 * PC e a comparacao com o aparelho e pixel por pixel.
 *
 * A triforce sao tres triangulos equilateros apontando para cima: um em cima,
 * dois embaixo. Cada triangulo e preenchido por linha (o topo tem largura zero,
 * a base tem o lado inteiro), com degrade vertical de dourado claro para
 * dourado escuro e uma borda mais escura. Atras deles vao tres triangulos um
 * pouco maiores e bem escuros, que fazem o papel de halo, e esse halo pulsa.
 * Nada de texto: so a triforce, centralizada nas duas telas.
 *
 * A linha do tempo e a mesma nas duas telas: entra em preto a partir de 400 ms,
 * fica parada no meio e volta ao preto nos ultimos 400 ms, para a troca para o
 * jogo nao ter corte seco.
 */

#include "hud_splash.h"

#include <stdint.h>
#include <string.h>

/* Dourado do degrade: claro no alto do triangulo, escuro na base. */
#define OURO_CLARO 0xFF34u   /* (255,228,160) */
#define OURO_BASE  0xC443u   /* (192,138, 24) */
#define OURO_BORDA 0x71C2u   /* (112, 56, 16) */
#define OURO_HALO  0x2940u   /* ( 40, 40,  0) */

#define FADE_MS 400          /* entrada e saida, cada uma */

/* --- Cores --------------------------------------------------------------- */

/* Interpola dois RGB565 canal por canal; t vai de 0 (cor a) a 255 (cor b). */
static uint16_t mistura(uint16_t a, uint16_t b, int t)
{
    unsigned r, g, bl;

    if (t <= 0) return a;
    if (t >= 255) return b;

    r = (unsigned)(((((int)((a >> 11) & 0x1Fu) * (255 - t))
                     + ((int)((b >> 11) & 0x1Fu) * t)) / 255));
    g = (unsigned)(((((int)((a >> 5) & 0x3Fu) * (255 - t))
                     + ((int)((b >> 5) & 0x3Fu) * t)) / 255));
    bl = (unsigned)(((((int)(a & 0x1Fu) * (255 - t))
                      + ((int)(b & 0x1Fu) * t)) / 255));

    return (uint16_t)((r << 11) | (g << 5) | bl);
}

/* Escurece a cor rumo ao preto; e assim que o splash entra e sai. */
static uint16_t escurece(uint16_t c, int alfa)
{
    unsigned r, g, bl;

    if (alfa <= 0) return 0;
    if (alfa >= 255) return c;

    r  = (unsigned)((((c >> 11) & 0x1Fu) * (unsigned)alfa) / 255u);
    g  = (unsigned)((((c >> 5) & 0x3Fu) * (unsigned)alfa) / 255u);
    bl = (unsigned)(((c & 0x1Fu) * (unsigned)alfa) / 255u);

    return (uint16_t)((r << 11) | (g << 5) | bl);
}

/* --- Geometria ----------------------------------------------------------- */

/* Triangulo equilatero apontando para cima, centrado em (cx, cy), lado s.
 * Preenchido linha a linha, com degrade de c_topo ate c_base e a borda em
 * OURO_BORDA. Tudo recortado contra w x h. */
static void triangulo(uint16_t* fb, int w, int h, int cx, int cy, int s,
                      uint16_t c_topo, uint16_t c_base, int alfa)
{
    int ht, y_topo, y, dy;

    if (!fb || s < 4 || w <= 0 || h <= 0) return;

    ht = (s * 866) / 1000;            /* altura = lado * raiz(3) / 2 */
    if (ht < 2) return;
    y_topo = cy - ht / 2;

    for (y = y_topo; y <= y_topo + ht; ++y) {
        int meia, x0, x1, x;
        uint16_t cor, borda;

        if (y < 0 || y >= h) continue;
        dy = y - y_topo;
        meia = (s * dy) / (2 * ht);   /* 0 no apice, s/2 na base */

        x0 = cx - meia;
        x1 = cx + meia;
        if (x1 < 0 || x0 >= w) continue;
        if (x0 < 0) x0 = 0;
        if (x1 >= w) x1 = w - 1;

        cor   = escurece(mistura(c_topo, c_base, (dy * 255) / ht), alfa);
        borda = escurece(OURO_BORDA, alfa);

        for (x = x0; x <= x1; ++x) {
            /* Nas duas colunas da ponta e na base fica a borda. */
            if (x <= x0 + 1 || x >= x1 - 1 || y >= y_topo + ht - 1)
                fb[(size_t)y * (size_t)w + (size_t)x] = borda;
            else
                fb[(size_t)y * (size_t)w + (size_t)x] = cor;
        }
    }
}

/* Os tres triangulos da triforce, centrados em (cx, cy) e ocupando 2*s de
 * largura por 2*ht de altura. */
static void triforce(uint16_t* fb, int w, int h, int cx, int cy, int s,
                     uint16_t c_topo, uint16_t c_base, int alfa)
{
    const int ht = (s * 866) / 1000;

    triangulo(fb, w, h, cx,           cy - ht / 2, s, c_topo, c_base, alfa);
    triangulo(fb, w, h, cx - s / 2,   cy + ht / 2, s, c_topo, c_base, alfa);
    triangulo(fb, w, h, cx + s / 2,   cy + ht / 2, s, c_topo, c_base, alfa);
}

/* Triforce com halo: tres camadas maiores e escuras atras do desenho. O halo
 * fica mais forte no meio do splash, que e o pulso. */
static void triforce_com_halo(uint16_t* fb, int w, int h, int cx, int cy,
                              int s, int alfa, int pulso)
{
    int camada;
    int halo_alfa = (alfa * (40 + (pulso * 70) / 255)) / 255;

    for (camada = 3; camada >= 1; --camada) {
        const int passo = camada * (s / 14 + 2);
        const int a = (halo_alfa * (4 - camada)) / 8;
        triforce(fb, w, h, cx, cy, s + passo * 2, OURO_HALO, OURO_HALO, a);
    }

    triforce(fb, w, h, cx, cy, s, OURO_CLARO, OURO_BASE, alfa);
}

/* --- Tempo --------------------------------------------------------------- */

/* Alfa do quadro: sobe em FADE_MS, fica em 255 e desce nos ultimos FADE_MS. */
static int alfa_de(int t)
{
    if (t <= 0) return 0;
    if (t < FADE_MS) return (t * 255) / FADE_MS;
    if (t > HUD_SPLASH_MS - FADE_MS) {
        int d = HUD_SPLASH_MS - t;
        if (d < 0) d = 0;
        return (d * 255) / FADE_MS;
    }
    return 255;
}

/* Onda triangular de 0 a 255 num periodo de 1200 ms, para o halo respirar. */
static int pulso_de(int t)
{
    int p = t % 1200;

    if (p < 0) p = -p;
    if (p > 600) p = 1200 - p;
    return (p * 255) / 600;
}

/* --- Telas --------------------------------------------------------------- */

void hud_splash_topo(uint16_t* fb, int w, int h, int t_ms)
{
    int alfa, pulso, lado;

    if (!fb || w <= 0 || h <= 0) return;

    memset(fb, 0, (size_t)w * (size_t)h * sizeof(fb[0]));

    alfa  = alfa_de(t_ms);
    pulso = pulso_de(t_ms);
    if (alfa <= 0) return;

    /* 115 px de lado em 240 de altura: a triforce ocupa 83% da tela na vertical */
    lado = (h * 48) / 100;

    triforce_com_halo(fb, w, h, w / 2, h / 2, lado, alfa, pulso);
}

void hud_splash_baixo(uint16_t* fb, int w, int h, int t_ms)
{
    int alfa, pulso, lado;

    if (!fb || w <= 0 || h <= 0) return;

    memset(fb, 0, (size_t)w * (size_t)h * sizeof(fb[0]));

    alfa  = alfa_de(t_ms);
    pulso = pulso_de(t_ms);
    if (alfa <= 0) return;

    /* 100 px de lado em 240 de altura: 72% na vertical, 62% na horizontal */
    lado = (h * 42) / 100;

    triforce_com_halo(fb, w, h, w / 2, h / 2, lado, alfa, pulso);
}
