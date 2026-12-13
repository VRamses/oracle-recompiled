/*
 * hud_preview.c - PC test harness for the bottom-screen HUD.
 *
 * As duas cenas vem de hud_cena.c, que e o MESMO arquivo que o teste do
 * aparelho (test/video_test.c) usa. Renderiza em um framebuffer 320x240 RGB565
 * e escreve hud_preview.bmp (dungeon) e hud_mundo.bmp (overworld): BMP 24 bits
 * sem compressao, linhas de baixo para cima, cabecalho de 54 bytes, sem
 * enchimento (320 * 3 = 960, ja multiplo de 4).
 *
 * Tamanho esperado de cada arquivo: 54 + 320 * 240 * 3 = 230454 bytes.
 */

#include "hud.h"
#include "hud_cena.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PREVIEW_W 320
#define PREVIEW_H 240

static uint16_t g_fb[PREVIEW_W * PREVIEW_H];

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

static void rgb565_to_rgb888(uint16_t c,
                             unsigned char* r,
                             unsigned char* g,
                             unsigned char* b)
{
    unsigned r5 = (unsigned)((c >> 11) & 0x1Fu);
    unsigned g6 = (unsigned)((c >> 5) & 0x3Fu);
    unsigned b5 = (unsigned)(c & 0x1Fu);

    *r = (unsigned char)((r5 << 3) | (r5 >> 2));
    *g = (unsigned char)((g6 << 2) | (g6 >> 4));
    *b = (unsigned char)((b5 << 3) | (b5 >> 2));
}

static int write_bmp24(const char* path, const uint16_t* fb, int w, int h)
{
    unsigned char hdr[54];
    unsigned char row[PREVIEW_W * 3 + 4];
    const int row_bytes = w * 3;
    const int pad = (4 - (row_bytes % 4)) % 4;
    const uint32_t image_size = (uint32_t)(row_bytes + pad) * (uint32_t)h;
    const uint32_t file_size = 54u + image_size;
    FILE* f;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    put_u32le(hdr + 2, file_size);      /* bfSize                  */
    put_u32le(hdr + 6, 0);              /* bfReserved1 + 2         */
    put_u32le(hdr + 10, 54u);           /* bfOffBits               */
    put_u32le(hdr + 14, 40u);           /* biSize                  */
    put_u32le(hdr + 18, (uint32_t)w);   /* biWidth                 */
    put_u32le(hdr + 22, (uint32_t)h);   /* biHeight, positive=up   */
    put_u16le(hdr + 26, 1u);            /* biPlanes                */
    put_u16le(hdr + 28, 24u);           /* biBitCount              */
    put_u32le(hdr + 30, 0u);            /* BI_RGB, no compression  */
    put_u32le(hdr + 34, image_size);    /* biSizeImage             */
    put_u32le(hdr + 38, 2835u);         /* 72 dpi                  */
    put_u32le(hdr + 42, 2835u);
    put_u32le(hdr + 46, 0u);            /* biClrUsed               */
    put_u32le(hdr + 50, 0u);            /* biClrImportant          */

    f = fopen(path, "wb");
    if (!f) return 0;

    if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) { fclose(f); return 0; }

    for (int y = h - 1; y >= 0; --y) {
        const uint16_t* src = fb + (size_t)y * (size_t)w;
        for (int x = 0; x < w; ++x) {
            unsigned char r, g, b;
            rgb565_to_rgb888(src[x], &r, &g, &b);
            row[x * 3 + 0] = b;   /* BMP is B, G, R */
            row[x * 3 + 1] = g;
            row[x * 3 + 2] = r;
        }
        if (pad) memset(row + row_bytes, 0, (size_t)pad);
        if (fwrite(row, 1, (size_t)(row_bytes + pad), f)
            != (size_t)(row_bytes + pad)) {
            fclose(f);
            return 0;
        }
    }

    if (fclose(f) != 0) return 0;
    return 1;
}

int main(void)
{
    hud_state_t st;

    /* --- Primeiro quadro: dungeon -------------------------------------- */
    if (!hud_cena_dungeon(&st))
        fprintf(stderr, "aviso: sem mapa, o preview vai mostrar MAPA --\n");

    hud_render(g_fb, PREVIEW_W, PREVIEW_H, &st);

    printf("mapa: valid %d, banco %d, offset 0x%04X, andar %s %d/%d, "
           "mapa obtido %d\n",
           st.map.valid, st.map.layout_bank, st.map.layout_offset,
           st.map.floor_name, st.map.floor_index + 1, st.map.floor_count,
           st.map.has_map_item);

    if (!write_bmp24("hud_preview.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_preview.bmp\n");
        return 1;
    }

    printf("hud_render: %dx%d RGB565 (fb linear, %u pixels)\n",
           PREVIEW_W, PREVIEW_H, (unsigned)(PREVIEW_W * PREVIEW_H));
    printf("hud_preview.bmp: 24 bits, sem compressao, %u bytes\n",
           54u + (uint32_t)PREVIEW_W * (uint32_t)PREVIEW_H * 3u);

    /* --- Segundo quadro: a mesma tela de baixo no overworld ------------- */
    if (!hud_cena_mundo(&st))
        fprintf(stderr, "aviso: sem janela do mundo, vai mostrar MAPA --\n");

    hud_render(g_fb, PREVIEW_W, PREVIEW_H, &st);

    printf("mundo: valid %d, %s, grupo %d, sala 0x%02X em X %d Y %d, "
           "vistas %d, janela %d,%d\n",
           st.world.valid, st.world.era_name, st.world.group, st.world.room_id,
           st.world.x, st.world.y, st.world.visited_total,
           st.world.window_x, st.world.window_y);

    if (!write_bmp24("hud_mundo.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_mundo.bmp\n");
        return 1;
    }
    printf("hud_mundo.bmp: 24 bits, sem compressao, %u bytes\n",
           54u + (uint32_t)PREVIEW_W * (uint32_t)PREVIEW_H * 3u);
    return 0;
}
