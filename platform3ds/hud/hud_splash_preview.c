/*
 * hud_splash_preview.c - PC test harness for the boot splash.
 *
 * Escreve tres BMP 24 bits sem compressao a partir do MESMO hud_splash.c que o
 * aparelho usa: a tela de cima no meio do splash, a tela de baixo no meio e a
 * de cima entrando (para conferir o fade). Linhas de baixo para cima,
 * cabecalho de 54 bytes.
 *
 * Esperado: 54 + w * h * 3 bytes por arquivo (400x240 = 288054, 320x240 =
 * 230454).
 */

#include "hud.h"
#include "hud_splash.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOPO_W 400
#define TOPO_H 240
#define BAIXO_W 320
#define BAIXO_H 240

static void put_u16le(unsigned char* p, unsigned v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
}

static void put_u32le(unsigned char* p, uint32_t v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
    p[2] = (unsigned char)((v >> 16) & 0xFFu);
    p[3] = (unsigned char)((v >> 24) & 0xFFu);
}

static int write_bmp24(const char* path, const uint16_t* fb, int w, int h)
{
    unsigned char hdr[54];
    unsigned char* row;
    const int row_bytes = w * 3;
    const int pad = (4 - (row_bytes % 4)) % 4;
    const uint32_t image_size = (uint32_t)(row_bytes + pad) * (uint32_t)h;
    FILE* f;

    row = (unsigned char*)calloc((size_t)(row_bytes + pad), 1);
    if (!row) return 0;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    put_u32le(hdr + 2, 54u + image_size);
    put_u32le(hdr + 10, 54u);
    put_u32le(hdr + 14, 40u);
    put_u32le(hdr + 18, (uint32_t)w);
    put_u32le(hdr + 22, (uint32_t)h);
    put_u16le(hdr + 26, 1u);
    put_u16le(hdr + 28, 24u);
    put_u32le(hdr + 34, image_size);
    put_u32le(hdr + 38, 2835u);
    put_u32le(hdr + 42, 2835u);

    f = fopen(path, "wb");
    if (!f) { free(row); return 0; }

    if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        free(row);
        return 0;
    }

    for (int y = h - 1; y >= 0; --y) {
        const uint16_t* src = fb + (size_t)y * (size_t)w;
        for (int x = 0; x < w; ++x) {
            const uint16_t c = src[x];
            const unsigned r5 = (unsigned)((c >> 11) & 0x1Fu);
            const unsigned g6 = (unsigned)((c >> 5) & 0x3Fu);
            const unsigned b5 = (unsigned)(c & 0x1Fu);
            row[x * 3 + 0] = (unsigned char)((b5 << 3) | (b5 >> 2));
            row[x * 3 + 1] = (unsigned char)((g6 << 2) | (g6 >> 4));
            row[x * 3 + 2] = (unsigned char)((r5 << 3) | (r5 >> 2));
        }
        if (fwrite(row, 1, (size_t)(row_bytes + pad), f)
            != (size_t)(row_bytes + pad)) {
            fclose(f);
            free(row);
            return 0;
        }
    }

    free(row);
    return fclose(f) == 0;
}

int main(void)
{
    static uint16_t fb[TOPO_W * TOPO_H];
    int falhou = 0;

    struct {
        const char* arquivo;
        int tela;      /* 0 = cima, 1 = baixo */
        int t_ms;
    } quadros[] = {
        { "hud_splash_topo.bmp",  0, HUD_SPLASH_MS / 2 },
        { "hud_splash_baixo.bmp", 1, HUD_SPLASH_MS / 2 },
        { "hud_splash_fade.bmp",  0, 300          },
    };

    for (unsigned i = 0; i < sizeof(quadros) / sizeof(quadros[0]); ++i) {
        const int w = quadros[i].tela ? BAIXO_W : TOPO_W;
        const int h = quadros[i].tela ? BAIXO_H : TOPO_H;

        if (quadros[i].tela)
            hud_splash_baixo(fb, w, h, quadros[i].t_ms);
        else
            hud_splash_topo(fb, w, h, quadros[i].t_ms);

        if (!write_bmp24(quadros[i].arquivo, fb, w, h)) {
            fprintf(stderr, "erro: nao consegui escrever %s\n",
                    quadros[i].arquivo);
            falhou = 1;
            continue;
        }
        printf("%s: %dx%d, t=%d ms, %u bytes\n", quadros[i].arquivo, w, h,
               quadros[i].t_ms, 54u + (unsigned)(w * h * 3));
    }

    /* Uma sanidade: no meio do splash a triforce tem que ter pixel dourado. */
    hud_splash_topo(fb, TOPO_W, TOPO_H, HUD_SPLASH_MS / 2);
    unsigned ouro = 0;
    for (int i = 0; i < TOPO_W * TOPO_H; ++i) {
        const unsigned r = (unsigned)((fb[i] >> 11) & 0x1Fu);
        const unsigned g = (unsigned)((fb[i] >> 5) & 0x3Fu);
        const unsigned b = (unsigned)(fb[i] & 0x1Fu);
        if (r >= 20u && g >= 12u && b <= 12u) ++ouro;
    }
    printf("pixels dourados na tela de cima: %u\n", ouro);
    if (ouro < 2000u) {
        fprintf(stderr, "erro: triforce pequena demais (%u pixels)\n", ouro);
        falhou = 1;
    }

    return falhou;
}
