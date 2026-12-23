/*
 * hud.c - HUD renderer for the bottom screen of the New 2DS XL.
 *
 * Target surface: 320x240 RGB565, linear (fb[y * w + x]).
 * Only libc is used. No image library, no libctru, no stdio for drawing.
 *
 * Layout (designed for 320x240; right edge and bottom edge follow w/h so a
 * smaller framebuffer clips instead of reading out of bounds):
 *
 *   (10,10)  hearts, 8x7 each, 10 per row, up to 2 rows  (hearts_max)
 *   (w-34,10) rupees, 3 digits, right aligned
 *   (8,34, w-16 x 14) area strip with area_name
 *   (12,54)  "ROOM: nnn"      (w-12,54) right aligned "RINGS: nn"
 *   (12,66)  telemetria ou st->status
 *   (10,78)  caixa 116x116 do mapa: dentro de dungeon, grade 8x8 de 12px por
 *            sala; no overworld, janela 7x7 em volta da sala atual. A coluna
 *            de texto em (134,80) muda junto.
 *   (134,182) "ANEL" e o nome do anel equipado (wActiveRing), ou NENHUM
 *   (12, h-40) item box 24x24 with item_id drawn inside
 *
 * Colors are RGB565. The RGB888 value each one came from is in the comment.
 */

#include "hud.h"
#include "hud_i18n.h"
#include "hud_ring_names.h"

#include <stdio.h>
#include <string.h>

/* --- Palette (RGB565) ---------------------------------------------------
 * A paleta agora mora no hud.h (HUD_COL_*), porque hud_itens.c desenha as
 * abas com as mesmas cores.
 */

/* --- Primitives --------------------------------------------------------- */

static void put_px(uint16_t* fb, int w, int h, int x, int y, uint16_t c)
{
    if (!fb) return;
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    fb[(size_t)y * (size_t)w + (size_t)x] = c;
}

static void fill_rect(uint16_t* fb, int w, int h,
                      int x, int y, int rw, int rh, uint16_t c)
{
    int x0, x1, y0, y1;

    if (rw <= 0 || rh <= 0) return;
    x0 = (x < 0) ? 0 : x;
    y0 = (y < 0) ? 0 : y;
    x1 = x + rw; if (x1 > w) x1 = w;
    y1 = y + rh; if (y1 > h) y1 = h;

    for (int yy = y0; yy < y1; ++yy) {
        uint16_t* row = fb + (size_t)yy * (size_t)w;
        for (int xx = x0; xx < x1; ++xx) row[xx] = c;
    }
}

/* Outline of thickness t, drawn inside the given rectangle. */
static void stroke_rect(uint16_t* fb, int w, int h,
                        int x, int y, int rw, int rh, int t, uint16_t c)
{
    if (t <= 0) return;
    fill_rect(fb, w, h, x, y, rw, t, c);                 /* top    */
    fill_rect(fb, w, h, x, y + rh - t, rw, t, c);        /* bottom */
    fill_rect(fb, w, h, x, y, t, rh, c);                 /* left   */
    fill_rect(fb, w, h, x + rw - t, y, t, rh, c);        /* right  */
}

/* Versoes publicas: quem monta layout proprio (hud_itens.c) usa as mesmas
 * primitivas, sem copiar o codigo de recorte. */
void hud_fill_rect(uint16_t* fb, int w, int h,
                   int x, int y, int rw, int rh, uint16_t color)
{
    fill_rect(fb, w, h, x, y, rw, rh, color);
}

void hud_stroke_rect(uint16_t* fb, int w, int h,
                     int x, int y, int rw, int rh, int t, uint16_t color)
{
    stroke_rect(fb, w, h, x, y, rw, rh, t, color);
}

/* --- Embedded 8x8 bitmap font -------------------------------------------
 * Only the characters the HUD needs: 0-9, A-Z, space, colon, hyphen, slash,
 * plus (for START+SELECT). One byte per row, bit 7 = leftmost pixel. Glyphs
 * occupy columns 1..6 and rows 0..6; row 7 is the blank line that separates
 * text lines.
 */

static const char hud_font_chars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ :-/'+.?";

static const uint8_t hud_font_bits[][8] = {
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* 0 */
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, /* 1 */
    {0x3C,0x66,0x06,0x0C,0x18,0x30,0x7E,0x00}, /* 2 */
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, /* 3 */
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, /* 4 */
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, /* 5 */
    {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0x00}, /* 6 */
    {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}, /* 7 */
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, /* 8 */
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, /* 9 */
    {0x3C,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, /* A */
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, /* B */
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, /* C */
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, /* D */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, /* E */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, /* F */
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}, /* G */
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, /* H */
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* I */
    {0x1E,0x0C,0x0C,0x0C,0x0C,0x6C,0x38,0x00}, /* J */
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, /* K */
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, /* L */
    {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}, /* M */
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, /* N */
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* O */
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, /* P */
    {0x3C,0x66,0x66,0x66,0x6A,0x3C,0x06,0x00}, /* Q */
    {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}, /* R */
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, /* S */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* T */
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* U */
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, /* V */
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, /* W */
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, /* X */
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, /* Y */
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, /* Z */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /*   */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, /* : */
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* - */
    {0x06,0x0C,0x0C,0x18,0x30,0x30,0x60,0x00}, /* / */
    {0x18,0x18,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' */
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* + */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, /* . */
    {0x3C,0x66,0x06,0x0C,0x18,0x00,0x18,0x00}  /* ? */
};

#define HUD_FONT_COUNT ((int)(sizeof(hud_font_bits) / sizeof(hud_font_bits[0])))

static const uint8_t* font_lookup(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    for (int i = 0; i < HUD_FONT_COUNT; ++i)
        if (hud_font_chars[i] == ch) return hud_font_bits[i];
    return NULL;   /* character outside the embedded set: draws nothing */
}

static void draw_char_escala(uint16_t* fb, int w, int h, int x, int y,
                             char ch, uint16_t color, int escala)
{
    const uint8_t* g = font_lookup(ch);
    if (!g || escala < 1) return;
    for (int row = 0; row < 8; ++row) {
        uint8_t bits = g[row];
        for (int col = 0; col < 8; ++col) {
            if (!(bits & (uint8_t)(0x80u >> col))) continue;
            for (int dy = 0; dy < escala; ++dy)
                for (int dx = 0; dx < escala; ++dx)
                    put_px(fb, w, h, x + col * escala + dx,
                           y + row * escala + dy, color);
        }
    }
}

static void draw_char(uint16_t* fb, int w, int h, int x, int y,
                      char ch, uint16_t color)
{
    draw_char_escala(fb, w, h, x, y, ch, color, 1);
}

/* Largura do texto com a fonte 8x8 na escala pedida. */
int hud_text_width(const char* s, int escala)
{
    if (!s || !*s) return 0;
    if (escala < 1) escala = 1;
    return (int)strlen(s) * 8 * escala;
}

/* Desenho de texto para telas de diagnostico no aparelho (mesma fonte 8x8 do
 * HUD). Fora do hud_render de proposito: quem monta uma tela propria nao
 * precisa de um hud_state_t. */
void hud_text(uint16_t* fb, int w, int h, int x, int y, const char* s,
              uint16_t color, int escala)
{
    if (!fb || !s) return;
    if (escala < 1) escala = 1;
    for (; *s; ++s, x += 8 * escala)
        draw_char_escala(fb, w, h, x, y, *s, color, escala);
}

static void draw_text(uint16_t* fb, int w, int h, int x, int y,
                      const char* s, uint16_t color)
{
    if (!s) return;
    for (; *s; ++s, x += 8) draw_char(fb, w, h, x, y, *s, color);
}

static int text_width(const char* s)
{
    return (s && *s) ? (int)strlen(s) * 8 : 0;
}

/* Text whose last pixel column ends at x_right. */
static void draw_text_right(uint16_t* fb, int w, int h, int x_right, int y,
                            const char* s, uint16_t color)
{
    draw_text(fb, w, h, x_right - text_width(s), y, s, color);
}

/* --- Hearts ------------------------------------------------------------
 * 8x7 sprite. Full heart is solid; empty heart is the outline only, so the
 * background shows through the middle.
 */

static const uint8_t heart_full[7] = {
    0x66, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C, 0x18
};

static const uint8_t heart_outline[7] = {
    0x66, 0x99, 0x81, 0x81, 0x42, 0x24, 0x18
};

static void draw_heart(uint16_t* fb, int w, int h, int x, int y, int full)
{
    const uint8_t* rows = full ? heart_full : heart_outline;
    uint16_t color = full ? HUD_COL_HEART_FULL : HUD_COL_HEART_EMPTY;

    for (int row = 0; row < 7; ++row) {
        uint8_t bits = rows[row];
        for (int col = 0; col < 8; ++col) {
            if (bits & (uint8_t)(0x80u >> col))
                put_px(fb, w, h, x + col, y + row, color);
        }
    }
}

/* --- Panels ------------------------------------------------------------- */

static void draw_area_strip(uint16_t* fb, int w, int h,
                            const char* name, uint16_t color)
{
    char area[25];
    int i;

    /* Copy at most 23 characters; the struct field is not trusted to be
     * NUL terminated. Lowercase is folded up because the font is A-Z. */
    for (i = 0; i < 24; ++i) {
        char c = name[i];
        if (!c) break;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        area[i] = c;
    }
    area[i] = '\0';

    fill_rect(fb, w, h, 8, 34, w - 16, 14, HUD_COL_PANEL);
    stroke_rect(fb, w, h, 8, 34, w - 16, 14, 1, HUD_COL_BORDER);
    draw_text(fb, w, h, 12, 37, area, color);
}

static void draw_item_box(uint16_t* fb, int w, int h, int item_id)
{
    const int size = 24;
    const int x = 12;
    const int y = h - 40;
    char buf[4];

    fill_rect(fb, w, h, x, y, size, size, HUD_COL_PANEL);
    stroke_rect(fb, w, h, x, y, size, size, 2, HUD_COL_BORDER);

    if (item_id >= 10) {
        snprintf(buf, sizeof(buf), "%02d", item_id);
        draw_text(fb, w, h, x + 4, y + 8, buf, HUD_COL_TEXT);
    } else {
        snprintf(buf, sizeof(buf), "%d", item_id);
        draw_text(fb, w, h, x + 8, y + 8, buf, HUD_COL_TEXT);
    }
}

/* Mapa da dungeon: grade de 8x8 celulas de 12px com 2px de respiro, dentro
 * de uma caixa de 116x116. Cada celula e uma sala do andar atual; a cor diz
 * o estado (vista, nova, voce). A coluna da direita mostra andar, contagem
 * de salas vistas e legenda. */
static void draw_dungeon_map(uint16_t* fb, int w, int h, const hud_map_t* m)
{
    const int bx = 10, by = 78, bw = 116, bh = 116;
    const int ix = bx + 2, iy = by + 2;      /* 12, 80 */
    const int passo = 14, lado = 12;
    const int tx = bx + bw + 8;              /* 134 */
    char buf[24];
    int vistas = 0, total = 0;

    fill_rect(fb, w, h, bx, by, bw, bh, HUD_COL_PANEL);
    stroke_rect(fb, w, h, bx, by, bw, bh, 2, HUD_COL_BORDER);

    if (!m || !m->valid || m->layout_bank < 0) {
        draw_text(fb, w, h, ix + 4, iy + 52, hud_str(HUD_T_MAP_NONE),
                  HUD_COL_TEXT_DIM);
        return;
    }

    for (int i = 0; i < 64; ++i) {
        const int cx = ix + (i % 8) * passo;
        const int cy = iy + (i / 8) * passo;

        if (!m->cells[i]) continue;
        ++total;
        if (m->state[i] == 2) {
            fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_NOW);
            ++vistas;
        } else if (m->state[i] == 1) {
            fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_ROOM);
            ++vistas;
        } else {
            /* sala ainda nao visitada: fundo escuro e contorno, para o
             * formato do andar aparecer sem entregar o conteudo */
            fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_NOVA);
            stroke_rect(fb, w, h, cx, cy, lado, lado, 1, HUD_COL_MAP_DIM);
        }
    }

    snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOOR), m->floor_name);
    draw_text(fb, w, h, tx, 80, buf, HUD_COL_TEXT);

    snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOMS_COUNT), vistas, total);
    draw_text(fb, w, h, tx, 94, buf, HUD_COL_MAP_ROOM);

    snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOOR_COUNT), m->floor_index + 1,
             m->floor_count);
    draw_text(fb, w, h, tx, 108, buf, HUD_COL_TEXT_DIM);

    snprintf(buf, sizeof(buf), hud_str(HUD_T_MAP),
             hud_str(m->has_map_item ? HUD_T_YES : HUD_T_NO));
    draw_text(fb, w, h, tx, 122, buf,
              m->has_map_item ? HUD_COL_TEXT : HUD_COL_TEXT_DIM);

    fill_rect(fb, w, h, tx, 140, 10, 10, HUD_COL_MAP_ROOM);
    draw_text(fb, w, h, tx + 16, 141, hud_str(HUD_T_LEGEND_SEEN),
              HUD_COL_TEXT_DIM);
    fill_rect(fb, w, h, tx, 154, 10, 10, HUD_COL_MAP_NOVA);
    stroke_rect(fb, w, h, tx, 154, 10, 10, 1, HUD_COL_MAP_DIM);
    draw_text(fb, w, h, tx + 16, 155, hud_str(HUD_T_LEGEND_NEW),
              HUD_COL_TEXT_DIM);
    fill_rect(fb, w, h, tx, 168, 10, 10, HUD_COL_MAP_NOW);
    draw_text(fb, w, h, tx + 16, 169, hud_str(HUD_T_LEGEND_YOU),
              HUD_COL_TEXT_DIM);
}

/* Mapa do overworld: janela de 7x7 celulas de 12px (passo 14) dentro da
 * mesma caixa do mapa da dungeon. So sala visitada (verde) e sala atual
 * (amarelo) sao desenhadas; celula desconhecida leva apenas um ponto no
 * centro, porque no overworld o jogo nao diz quais celulas tem sala. */
static void draw_world_map(uint16_t* fb, int w, int h, const hud_world_t* wm)
{
    const int bx = 10, by = 78, bw = 116, bh = 116;
    const int passo = 14, lado = 12;
    const int ix = bx + 2;                                   /* 12 */
    const int iy = by + (bh - HUD_WORLD_JANELA * passo) / 2; /* 87 */
    const int tx = bx + bw + 8;                              /* 134 */
    char buf[24];

    fill_rect(fb, w, h, bx, by, bw, bh, HUD_COL_PANEL);
    stroke_rect(fb, w, h, bx, by, bw, bh, 2, HUD_COL_BORDER);

    if (!wm || !wm->valid || wm->window_x < 0) {
        draw_text(fb, w, h, ix + 4, iy + 40, hud_str(HUD_T_MAP_NONE),
                  HUD_COL_TEXT_DIM);
        return;
    }

    for (int j = 0; j < HUD_WORLD_JANELA; ++j) {
        for (int i = 0; i < HUD_WORLD_JANELA; ++i) {
            const int cx = ix + i * passo;
            const int cy = iy + j * passo;
            const uint8_t s = wm->state[j * HUD_WORLD_JANELA + i];

            if (s == 2) {
                fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_NOW);
            } else if (s == 1) {
                fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_ROOM);
            } else {
                /* referencia de grade, nao sala: 2x2 no centro da celula */
                fill_rect(fb, w, h, cx + lado / 2 - 1, cy + lado / 2 - 1,
                          2, 2, HUD_COL_MAP_DIM);
            }
        }
    }

    draw_text(fb, w, h, tx, 80, wm->era_name, HUD_COL_TEXT);

    snprintf(buf, sizeof(buf), "X %02d Y %02d", wm->x, wm->y);
    draw_text(fb, w, h, tx, 94, buf, HUD_COL_TEXT_DIM);

    snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOMS_SEEN), wm->visited_total);
    draw_text(fb, w, h, tx, 108, buf, HUD_COL_MAP_ROOM);

    fill_rect(fb, w, h, tx, 140, 10, 10, HUD_COL_MAP_ROOM);
    draw_text(fb, w, h, tx + 16, 141, hud_str(HUD_T_LEGEND_SEEN),
              HUD_COL_TEXT_DIM);
    fill_rect(fb, w, h, tx, 154, 10, 10, HUD_COL_MAP_NOW);
    draw_text(fb, w, h, tx + 16, 155, hud_str(HUD_T_LEGEND_YOU),
              HUD_COL_TEXT_DIM);
}

/* --- Conversao para o framebuffer do 3DS -------------------------------- */

void hud_to_gsp_bgr8(uint8_t* fb, const uint16_t* px, int w, int h)
{
    if (!fb || !px || w <= 0 || h <= 0) return;

    const int stride = h * 3;      /* largura da memoria = altura logica */
    for (int y = 0; y < h; ++y) {
        const uint16_t* row = px + (size_t)y * (size_t)w;
        int idx = (h - 1 - y) * 3;  /* linha y fica na coluna (h-1-y) */
        for (int x = 0; x < w; ++x) {
            const uint16_t p = row[x];
            fb[idx + 0] = (uint8_t)((p & 0x001Fu) << 3);          /* B */
            fb[idx + 1] = (uint8_t)(((p >> 5) & 0x003Fu) << 2);   /* G */
            fb[idx + 2] = (uint8_t)(((p >> 11) & 0x001Fu) << 3);  /* R */
            idx += stride;
        }
    }
}

/* --- Public entry point ------------------------------------------------- */

void hud_render(uint16_t* fb, int w, int h, const hud_state_t* st)
{
    int hearts_max, hearts_cur, rupees, item_id, rings, room, has_map;
    char buf[48];

    if (!fb || !st || w <= 0 || h <= 0) return;

    hearts_max = st->hearts_max;
    if (hearts_max < 1) hearts_max = 1;
    if (hearts_max > 20) hearts_max = 20;

    hearts_cur = st->hearts_current;
    if (hearts_cur < 0) hearts_cur = 0;
    if (hearts_cur > hearts_max) hearts_cur = hearts_max;

    rupees = st->rupees;
    if (rupees < 0) rupees = 0;
    if (rupees > 999) rupees = 999;

    item_id = st->item_id;
    if (item_id < 0) item_id = 0;
    if (item_id > 31) item_id = 31;   /* id de treasure vai ate 0x1F */

    rings = st->ring_count;
    if (rings < 0) rings = 0;
    if (rings > 99) rings = 99;

    room = st->room_id;
    if (room < 0) room = 0;
    if (room > 255) room = 255;

    has_map = (st->dungeon_map != 0);

    /* 1. Dark panel covering the whole screen. */
    fill_rect(fb, w, h, 0, 0, w, h, HUD_COL_BG);
    stroke_rect(fb, w, h, 1, 1, w - 2, h - 2, 2, HUD_COL_BORDER);

    /* 2. Hearts: hearts_max of them, first hearts_cur full. */
    for (int i = 0; i < hearts_max; ++i) {
        int col = i % 10;
        int row = i / 10;
        draw_heart(fb, w, h, 10 + col * 9, 10 + row * 9, i < hearts_cur);
    }

    /* 3. Rupees: 3 digits, right aligned. */
    snprintf(buf, sizeof(buf), "%03d", rupees);
    draw_text(fb, w, h, w - 10 - 24, 10, buf, HUD_COL_RUPEE);

    /* 4. Area name strip. */
    draw_area_strip(fb, w, h, st->area_name, HUD_COL_TEXT);

    /* 5. Room and rings counters, one line each side. */
    snprintf(buf, sizeof(buf), "ROOM: %03d", room);
    draw_text(fb, w, h, 12, 54, buf, HUD_COL_TEXT);

    snprintf(buf, sizeof(buf), "RINGS: %02d", rings);
    draw_text_right(fb, w, h, w - 12, 54, buf, HUD_COL_RING);

    /* 6. Item box with the item id inside. */
    draw_item_box(fb, w, h, item_id);

    /* 7. Mapa: grade do andar dentro de dungeon, janela do overworld fora. */
    if (has_map) draw_dungeon_map(fb, w, h, &st->map);
    else if (st->world.valid) draw_world_map(fb, w, h, &st->world);

    /* 8. Anel equipado, pelo nome. wActiveRing ($C6CB no Ages, $C6C5 no
     * Seasons) guarda o id 0..63 do anel ativo e $FF quando nao ha nenhum.
     * A tabela de nomes sai do texto do desmonte (TX_3040..TX_307F), nao da
     * ROM. Fica abaixo da legenda do mapa, na mesma coluna de texto. */
    {
        const int ty = 182;
        const char* nome = (st->ring_id >= 0) ? hud_anel_nome(st->jogo, st->ring_id)
                                              : hud_str(HUD_T_NONE);
        draw_text(fb, w, h, 134, ty, hud_str(HUD_T_RING), HUD_COL_TEXT_DIM);
        draw_text(fb, w, h, 172, ty, nome,
                  (st->ring_id >= 0) ? HUD_COL_RING : HUD_COL_TEXT_DIM);
    }

    /* 8. Footer: caller status line, or live telemetry when fps >= 0.
     * Fica logo abaixo da linha de ROOM/RINGS porque o rodape fisico ja
     * tem a caixa de item e a caixa de mapa, e o texto batia nas duas. */
    if (st->status[0]) {
        draw_text(fb, w, h, 12, 66, st->status, HUD_COL_RING);
    } else if (st->fps >= 0) {
        snprintf(buf, sizeof(buf), hud_str(HUD_T_TELEMETRY),
                 st->fps, st->frames, st->wram_bank, st->audio_dropped);
        draw_text(fb, w, h, 12, 66, buf, HUD_COL_RING);
    }
}
