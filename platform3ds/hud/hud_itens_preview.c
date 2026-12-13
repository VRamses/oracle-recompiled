/*
 * hud_itens_preview.c - gera as quatro abas da tela de baixo como BMP no PC.
 *
 * Mesmo caminho do hud_preview.c: framebuffer linear RGB565 de 320x240, BMP
 * 24 bits sem compressao. Serve para ver o desenho sem aparelho e sem ROM.
 *
 * Saidas: hud_itens.bmp (aba ITENS com inventario de mentira),
 *         hud_itens_seasons.bmp (a mesma aba com os icones do Seasons),
 *         hud_itens_mapa.bmp (aba MAPA com a cena de dungeon do hud_cena.c),
 *         hud_itens_salvar.bmp (aba SALVAR),
 *         hud_itens_config.bmp (aba CONFIG em ingles),
 *         hud_itens_config_pt.bmp (aba CONFIG em portugues).
 *
 * Cada arquivo tem 54 + 320 * 240 * 3 = 230454 bytes.
 */

#include "hud.h"
#include "hud_cena.h"
#include "hud_i18n.h"
#include "hud_itens.h"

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
    FILE* f;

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
    if (!f) return 0;
    if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) { fclose(f); return 0; }

    for (int y = h - 1; y >= 0; --y) {
        const uint16_t* src = fb + (size_t)y * (size_t)w;
        for (int x = 0; x < w; ++x) {
            unsigned char r, g, b;
            rgb565_to_rgb888(src[x], &r, &g, &b);
            row[x * 3 + 0] = b;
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
    return fclose(f) == 0;
}

/* Inventario de mentira com ids reais do desmonte: espada, bombas, boomerang,
 * bracelete, pena, satchel, quatro sementes, flauta, pa, harpa, switch hook,
 * bombchus, tres slots vazios. */
static void cena_inventario(hud_itens_state_t* st)
{
    static const uint8_t ids[HUD_ITENS_SLOTS] = {
        0x05, 0x03, 0x06, 0x16,
        0x17, 0x19, 0x20, 0x21,
        0x22, 0x23, 0x24, 0x0e,
        0x15, 0x11, 0x0a, 0x0d,
    };

    memset(st, 0, sizeof(*st));
    for (int i = 0; i < HUD_ITENS_SLOTS; ++i) st->slot[i] = ids[i];
    st->slot_valido = 1;
    st->item_a = 0x05;      /* espada no A */
    st->item_b = 0x20;      /* sementes de brasa no B */
    st->selecionado = 6;    /* sementes de brasa em foco, para ver o realce */
    st->aba = HUD_ABA_ITENS;
    st->sram_bytes = 8192;
    st->save_ok = 1;
    st->save_pendente = 0;
    st->save_contagem = 3;
    strcpy(st->save_hora, "21:34");
    st->toque_x = 133;
    st->toque_y = 91;
    st->toque_contagem = 7;
    /* Leitura crua do painel: os mesmos valores do toque logico, com o maximo
     * que o painel resistivo costuma entregar em py. E o que aparece no
     * rodape do aparelho, e serve para conferir a conta de coordenada. */
    st->cru_x = 133;
    st->cru_y = 91;
    st->cru_max_x = 319;
    st->cru_max_y = 191;
}

int main(void)
{
    hud_itens_state_t st;
    hud_state_t hud;

    /* --- Aba ITENS ------------------------------------------------------ */
    cena_inventario(&st);
    /* A faixa de cima (coracoes, gemas, anel) vem do hud_state_t, a mesma cena
     * de dungeon que o HUD do jogo usa, para o preview mostrar a tela inteira. */
    if (!hud_cena_dungeon(&hud))
        fprintf(stderr, "aviso: sem cena de dungeon, a faixa de cima vem zerada\n");
    st.hud = &hud;
    hud_itens_render(g_fb, PREVIEW_W, PREVIEW_H, &st);
    if (!write_bmp24("hud_itens.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_itens.bmp\n");
        return 1;
    }
    printf("hud_itens.bmp: aba ITENS, 16 slots, A=0x%02X B=0x%02X, sel %d\n",
           st.item_a, st.item_b, st.selecionado);

    /* --- Aba ITENS com os icones do Seasons ----------------------------- */
    cena_inventario(&st);
    st.jogo = 1;
    st.hud = &hud;
    /* Ids que so existem no Seasons (luvas magneticas, estilingue, cajado das
     * estacoes) no lugar de alguns do Ages: e o que prova que a tabela de
     * icones trocou de jogo, e nao que as duas desenham o mesmo. */
    st.slot[3] = 0x08;
    st.slot[4] = 0x13;
    st.slot[11] = 0x07;
    hud_itens_render(g_fb, PREVIEW_W, PREVIEW_H, &st);
    if (!write_bmp24("hud_itens_seasons.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_itens_seasons.bmp\n");
        return 1;
    }
    printf("hud_itens_seasons.bmp: aba ITENS com a paleta e os icones do Seasons\n");

    /* --- Aba MAPA (cena de dungeon do hud_cena.c) ----------------------- */
    cena_inventario(&st);
    st.aba = HUD_ABA_MAPA;
    if (!hud_cena_dungeon(&hud))
        fprintf(stderr, "aviso: sem mapa na cena, a aba MAPA vai dizer SEM MAPA\n");
    st.hud = &hud;
    hud_itens_render(g_fb, PREVIEW_W, PREVIEW_H, &st);
    if (!write_bmp24("hud_itens_mapa.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_itens_mapa.bmp\n");
        return 1;
    }
    printf("hud_itens_mapa.bmp: andar %s %d/%d, %d celulas com sala\n",
           hud.map.floor_name, hud.map.floor_index + 1, hud.map.floor_count,
           hud.map.valid ? 1 : 0);

    /* --- Aba SALVAR ----------------------------------------------------- */
    cena_inventario(&st);
    st.aba = HUD_ABA_SALVAR;
    st.hud = &hud;
    hud_itens_render(g_fb, PREVIEW_W, PREVIEW_H, &st);
    if (!write_bmp24("hud_itens_salvar.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_itens_salvar.bmp\n");
        return 1;
    }
    printf("hud_itens_salvar.bmp: aba SALVAR, %d bytes de SRAM, hora \"%s\"\n",
           st.sram_bytes, st.save_hora);

    /* --- Aba CONFIG nos dois idiomas ------------------------------------ */
    cena_inventario(&st);
    st.aba = HUD_ABA_CONFIG;
    st.hud = &hud;
    st.audio_qualidade = 1;
    st.audio_pan = 0;
    st.cfg_ok = 1;
    strcpy(st.cfg_caminho, "SDMC:/3DS/ORACLE/HUD.CFG");

    hud_lang_set(HUD_LANG_EN);
    hud_itens_render(g_fb, PREVIEW_W, PREVIEW_H, &st);
    if (!write_bmp24("hud_itens_config.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_itens_config.bmp\n");
        return 1;
    }
    printf("hud_itens_config.bmp: aba CONFIG em ingles, caixa EN cheia\n");

    hud_lang_set(HUD_LANG_PT);
    hud_itens_render(g_fb, PREVIEW_W, PREVIEW_H, &st);
    if (!write_bmp24("hud_itens_config_pt.bmp", g_fb, PREVIEW_W, PREVIEW_H)) {
        fprintf(stderr, "erro: nao consegui escrever hud_itens_config_pt.bmp\n");
        return 1;
    }
    printf("hud_itens_config_pt.bmp: a mesma aba em portugues, caixa PT cheia\n");
    hud_lang_set(HUD_LANG_EN);

    printf("cada BMP: %u bytes\n",
           54u + (uint32_t)PREVIEW_W * (uint32_t)PREVIEW_H * 3u);
    return 0;
}
