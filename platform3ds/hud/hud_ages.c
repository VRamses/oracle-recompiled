/*
 * hud_ages.c - tela de baixo do Oracle of Ages.
 *
 * O visual replica a paleta e os motivos do menu START original do Ages
 * (medidos em C:\dev\out\ages-start): fundo branco, faixa creme, borda de
 * corrente roxa com elos rosa, texto preto/roxo, gema vermelha de rupees
 * (tile nativo 0x09) e dourado. A organizacao dos botoes segue o ALBW: fora
 * do menu aparece o CAMPO, com mapa compacto, rupias e cartoes X/Y/B; no
 * rodape, GEAR fica a esquerda e e uma visao geral somente leitura
 * (equipamento, progresso e aneis, sem equipar nada); ITENS fica a direita e
 * e a tela de equipar. RINGS e subpagina de ITENS (botao no topo ou Select),
 * nao uma aba de rodape; o mapa detalhado e o INFO, botao no topo do campo.
 * A pausa (Start) so oferece CONTINUAR e SAIR.
 *
 * Nada aqui le RAM do jogo nem usa libctru: entra o framebuffer linear
 * RGB565 de 320x240 e o hud_itens_state_t que o platform_3ds.c preencheu.
 */

#include "hud_ages.h"

#include <stdio.h>
#include <string.h>

#include "hud_i18n.h"
#include "hud_item_names.h"
#include "hud_ring_names.h"

#if defined(__has_include)
#  if __has_include("hud_item_icons.h")
#    include "hud_item_icons.h"
#    define AG_TEM_ICONES 1
#  endif
#  if __has_include("hud_ring_icons.h")
#    include "hud_ring_icons.h"
#    define AG_TEM_ANEIS_ICONES 1
#  endif
#endif
#ifndef AG_TEM_ICONES
#  define AG_TEM_ICONES 0
#endif
#ifndef AG_TEM_ANEIS_ICONES
#  define AG_TEM_ANEIS_ICONES 0
#endif

/* --- Paleta medida do menu START do Ages (RGB565) ------------------------ */
#define AG_BRANCO       0xFFDFu  /* (248,248,248) fundo do campo            */
#define AG_CREME        0xFF13u  /* (248,224,152) faixa de cima e cartoes   */
#define AG_CREME_CLARO  0xFF9Au  /* (248,240,208) realce de cartao          */
#define AG_PRETO        0x1082u  /* ( 16, 16, 16) texto                     */
#define AG_ROSA         0xCA50u  /* (200, 72,128) elo, destaque e selecao   */
#define AG_ROXO         0x694Du  /* (104, 40,104) borda externa e texto     */
#define AG_ROXO_ESC     0x4088u  /* ( 64, 16, 64) fundo e sombra            */
#define AG_DOURADO      0xFE08u  /* (248,192, 64) filete e contorno         */
#define AG_VERDE        0x25CAu  /* ( 32,184, 80) anel de fallback           */
#define AG_RUPEIA       0xE843u  /* (232,  8, 24) gema vermelha do tile 0x09 */
#define AG_LARANJA      0xFC43u  /* (248,136, 24) anel de fallback          */
#define AG_AZUL         0x2C9Fu  /* ( 40,144,248) detalhe                   */
#define AG_LAVANDA      0xB59Eu  /* (176,176,240) anel de fallback          */

/* --- Geometria (320x240) -------------------------------------------------- */
#define BORDA_W         8
#define TOPO_Y          8
#define TOPO_H          32
#define CONTEUDO_Y      40
#define CONTEUDO_FIM    198
#define BARRA_Y         198
#define BARRA_FIM       232
#define ABA_GEAR_X      12
#define ABA_ITENS_X     162
#define ABA_Y           202
#define ABA_W           146
#define ABA_H           28
/* Botoes da faixa de cima (22 px de altura, 2 px de contorno). */
#define TOPO_BOTAO_Y    15
#define TOPO_BOTAO_H    22
#define INFO_BOTAO_X    248
#define INFO_BOTAO_W    56
#define RINGS_BOTAO_X   176
#define RINGS_BOTAO_W   56
#define CFG_BOTAO_X     168
#define CFG_BOTAO_W     64
#define FECHAR_BOTAO_X  240
#define FECHAR_BOTAO_W  64

/* CAMPO (mapa compacto, fora do menu) */
#define CAMPO_PAINEL_X  20
#define CAMPO_PAINEL_Y  44
#define CAMPO_PAINEL_W  160
#define CAMPO_PAINEL_H  148
#define CAMPO_MAPA_D_X  32
#define CAMPO_MAPA_D_Y  50
#define CAMPO_MAPA_D_PASSO 17
#define CAMPO_MAPA_D_LADO 16
#define CAMPO_MAPA_W_X  35
#define CAMPO_MAPA_W_Y  53
#define CAMPO_MAPA_W_PASSO 19
#define CAMPO_MAPA_W_LADO 17
#define CAMPO_VAZIO_Y   108
#define CAMPO_RUPIA_X   224
#define CAMPO_RUPIA_Y   44
#define CAMPO_CARTAO_X  224
#define CAMPO_CARTAO_W  80
#define CAMPO_CARTAO_H  40
#define CAMPO_CARTAO_Y  62
#define CAMPO_CARTAO_PASSO 44

/* ITENS */
#define GRADE_X         20
#define GRADE_Y         42
#define CEL_W           40
#define CEL_H           32
#define GRADE_COLS      4
#define GRADE_ROWS      4
#define CARTAO_X        204
#define CARTAO_W        100
#define CARTAO_H        56
#define CARTAO_X_Y      44
#define CARTAO_Y_Y      104
#define INFO_Y          170

/* ANEIS */
#define CAIXA_Y         40
#define CAIXA_H         54
#define CAIXA_SLOT_X    20
#define CAIXA_SLOT_PASSO 56
#define CAIXA_SLOT_W    52
#define CAIXA_SLOT_Y    44
#define CAIXA_SLOT_H    46
/* Lista 6x2 com a arte em dobro (32x32), como o grid de itens. Sao 12 por
 * pagina; a tela toda e 2x a resolucao do GBC, entao o icone de 16 px
 * original vira 32 px aqui e continua legivel no aparelho. */
#define LISTA_X         18
#define LISTA_Y         98
#define LISTA_CEL_W     34
#define LISTA_CEL_H     34
#define LISTA_COLS      6
#define LISTA_ROWS      2
#define LISTA_POR_PAG   (LISTA_COLS * LISTA_ROWS)
#define ANEIS_PG_X      232
#define ANEIS_PG_Y0     124
#define ANEIS_PG_W      68
#define ANEIS_PG_H      22
#define ANEIS_SEM_X     232
#define ANEIS_SEM_Y     174
#define ANEIS_SEM_W     72
#define ANEIS_SEM_H     20

/* GEAR (visao geral somente leitura; sem alvos de toque no conteudo) */
#define GEAR_SECAO_Y    43
#define GEAR_CARTAO_X   15
#define GEAR_CARTAO_Y   54
#define GEAR_CARTAO_W   68
#define GEAR_CARTAO_H   64
#define GEAR_CARTAO_PASSO 74
#define GEAR_PAINEL_Y   122
#define GEAR_PAINEL_H   72
#define GEAR_ESQ_X      15
#define GEAR_ESQ_W      136
#define GEAR_DIR_X      159
#define GEAR_DIR_W      146
#define GEAR_ITEM_ESCUDO   0x01
#define GEAR_ITEM_ESPADA   0x05
#define GEAR_ITEM_CORACAO  0x2A
#define GEAR_ITEM_PECA     0x2B
#define GEAR_ITEM_ESSENCIA 0x40

/* CFG (subpagina de GEAR) */
#define CFG_ROW0        76
#define CFG_ROW1        112
#define CFG_ROW2        148
#define CFG_BTN0_X      148
#define CFG_BTN1_X      200
#define CFG_BTN_W       48
#define CFG_BTN_H       24

/* MAPA */
#define MAPA_D_X        20
#define MAPA_D_Y        44
#define MAPA_D_PASSO    17
#define MAPA_D_LADO     16
#define MAPA_W_X        22
#define MAPA_W_Y        48
#define MAPA_W_PASSO    19
#define MAPA_W_LADO     17
#define MAPA_INFO_X     164
#define MAPA_INFO_Y     44
#define MAPA_INFO_W     140
#define MAPA_INFO_H     146

/* PAUSA */
#define PAUSA_PANEL_X   40
#define PAUSA_PANEL_Y   40
#define PAUSA_PANEL_W   240
#define PAUSA_PANEL_H   160
#define PAUSA_BTN_X     72
#define PAUSA_BTN_W     176
#define PAUSA_BTN_H     28
#define PAUSA_CONT_Y    88
#define PAUSA_SAIR_Y    124

/* --- Utilidades de texto ------------------------------------------------- */

/* Copia em maiuscula trocando o que a fonte 8x8 nao tem (parenteses, &,
 * acento) por espaco. A fonte cobre 0-9 A-Z espaco : - / ' . +. */
static void normaliza(char* dst, int n, const char* src)
{
    int i = 0;

    if (n <= 0) return;
    for (; src && *src && i < n - 1; ++src) {
        char c = *src;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (c == '_') c = ' ';
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              c == ' ' || c == ':' || c == '-' || c == '/' ||
              c == '\'' || c == '.' || c == '+'))
            c = ' ';
        dst[i++] = c;
    }
    dst[i] = '\0';
}

static void limita(char* s, int max)
{
    int n = (int)strlen(s);

    if (max < 0) max = 0;
    if (n > max) s[max] = '\0';
}

static void texto(uint16_t* fb, int w, int h, int x, int y, const char* s,
                  uint16_t cor)
{
    hud_text(fb, w, h, x, y, s, cor, 1);
}

static void texto_centrado_em(uint16_t* fb, int w, int h, int x, int largura,
                              int y, const char* s, uint16_t cor, int escala)
{
    int tinta = hud_text_width(s, escala);

    hud_text(fb, w, h, x + (largura - tinta) / 2, y, s, cor, escala);
}

static const char* nome_item(char* dst, int tam, int id)
{
    if (id <= 0) {
        normaliza(dst, tam, hud_str(HUD_T_EMPTY));
        return dst;
    }
    normaliza(dst, tam, hud_item_nome(id));
    return dst;
}

static const char* nome_anel(char* dst, int tam, int id)
{
    const char* n = hud_anel_nome(0, id);

    if (!n || !*n) {
        snprintf(dst, (size_t)tam, "RING %d", id);
        return dst;
    }
    normaliza(dst, tam, n);
    return dst;
}

static int raiz_int(int v)
{
    int r = 0;

    if (v <= 0) return 0;
    while ((r + 1) * (r + 1) <= v) ++r;
    return r;
}

static void caixa_arredondada(uint16_t* fb, int w, int h, int x, int y,
                              int cw, int ch, int raio, uint16_t cor)
{
    if (cw <= 0 || ch <= 0) return;
    if (raio > cw / 2) raio = cw / 2;
    if (raio > ch / 2) raio = ch / 2;
    hud_fill_rect(fb, w, h, x, y + raio, cw, ch - raio, cor);
    for (int i = 0; i < raio; ++i) {
        const int dy = raio - i;
        const int recuo = raio - raiz_int(raio * raio - dy * dy);
        hud_fill_rect(fb, w, h, x + recuo, y + i, cw - recuo * 2, 1, cor);
    }
}

/* Canto em L preto do cursor, como o do menu START original. */
static void bracket(uint16_t* fb, int w, int h, int x, int y, int cw, int ch,
                    int t, uint16_t cor)
{
    const int braco = 8;

    hud_fill_rect(fb, w, h, x, y, braco, t, cor);
    hud_fill_rect(fb, w, h, x, y, t, braco, cor);
    hud_fill_rect(fb, w, h, x + cw - braco, y, braco, t, cor);
    hud_fill_rect(fb, w, h, x + cw - t, y, t, braco, cor);
    hud_fill_rect(fb, w, h, x, y + ch - t, braco, t, cor);
    hud_fill_rect(fb, w, h, x, y + ch - braco, t, braco, cor);
    hud_fill_rect(fb, w, h, x + cw - braco, y + ch - t, braco, t, cor);
    hud_fill_rect(fb, w, h, x + cw - t, y + ch - braco, t, braco, cor);
}

/* --- Borda de corrente ----------------------------------------------------
 * A borda original tem 8 px: fundo roxo escuro, elos rosa de 6x6 a cada 8 px
 * com brilho branco em cima/esquerda e sombra embaixo/direita. */

static void elo_corrente(uint16_t* fb, int w, int h, int x, int y)
{
    hud_fill_rect(fb, w, h, x, y, 6, 6, AG_ROSA);
    hud_fill_rect(fb, w, h, x, y, 6, 1, AG_BRANCO);
    hud_fill_rect(fb, w, h, x, y, 1, 6, AG_BRANCO);
    hud_fill_rect(fb, w, h, x, y + 5, 6, 1, AG_ROXO_ESC);
    hud_fill_rect(fb, w, h, x + 5, y, 1, 6, AG_ROXO_ESC);
    hud_fill_rect(fb, w, h, x + 2, y + 2, 2, 2, AG_CREME_CLARO);
}

static void moldura(uint16_t* fb, int w, int h)
{
    hud_fill_rect(fb, w, h, 0, 0, w, h, AG_ROXO_ESC);
    for (int x = 1; x + 6 < w; x += 8) {
        elo_corrente(fb, w, h, x, 1);
        elo_corrente(fb, w, h, x, h - 7);
    }
    for (int y = 1; y + 6 < h; y += 8) {
        elo_corrente(fb, w, h, 1, y);
        elo_corrente(fb, w, h, w - 7, y);
    }
}

/* --- Icones dos itens ----------------------------------------------------- */

static const hud_icone_t* icone_com_irmao(int id, int* origem)
{
#if AG_TEM_ICONES
    const hud_icone_t* ic;

    if (origem) *origem = 0;
    ic = hud_item_icone(0, id);
    if (ic && ic->pal < HUD_ICONE_PALETAS) return ic;
    ic = hud_item_icone(1, id);
    if (ic && ic->pal < HUD_ICONE_PALETAS) {
        if (origem) *origem = 1;
        return ic;
    }
#else
    (void)id;
    if (origem) *origem = 0;
#endif
    return 0;
}

/* Desenha o icone 16x16 dobrado `escala`. Devolve 0 quando nao ha arte. */
static int icone_item(uint16_t* fb, int w, int h, int x, int y, int id,
                      int escala)
{
#if AG_TEM_ICONES
    int origem = 0;
    const hud_icone_t* ic;
    const unsigned short (*pal)[4];

    if (id <= 0) return 0;
    ic = icone_com_irmao(id, &origem);
    if (!ic) return 0;
    pal = (origem == 1) ? hud_icone_paletas_seasons : hud_icone_paletas_ages;
    for (int py = 0; py < HUD_ICONE_LADO; ++py) {
        for (int px = 0; px < HUD_ICONE_LADO; ++px) {
            const int c = ic->pix[py * HUD_ICONE_LADO + px];
            if (c <= 0 || c > 3) continue;
            hud_fill_rect(fb, w, h, x + px * escala, y + py * escala,
                          escala, escala, pal[ic->pal][c]);
        }
    }
    return 1;
#else
    (void)fb; (void)w; (void)h; (void)x; (void)y; (void)id; (void)escala;
    return 0;
#endif
}

/* Sem arte: cartao creme pequeno com as primeiras letras do nome, para o
 * encaixe do layout ficar visivel e o item continuar identificavel. */
static void fallback_item(uint16_t* fb, int w, int h, int x, int y, int cw,
                          int ch, int id)
{
    char buf[32];

    hud_fill_rect(fb, w, h, x, y, cw, ch, AG_CREME);
    hud_stroke_rect(fb, w, h, x, y, cw, ch, 1, AG_ROXO);
    nome_item(buf, sizeof(buf), id);
    limita(buf, 4);
    texto_centrado_em(fb, w, h, x, cw, y + (ch - 8) / 2, buf, AG_PRETO, 1);
}

/* --- Anel de fallback ----------------------------------------------------
 * Usado so quando hud_ring_icons.c nao foi gerado (a arte e do jogo e nao vai
 * no repo). Este desenho de aro com gema segue o formato de anel e usa a cor
 * do id so para diferenciar; o nome vem de hud_ring_names.c. */
static const uint16_t ag_cores_anel[8] = {
    AG_DOURADO, AG_ROSA, AG_VERDE, AG_AZUL,
    AG_LARANJA, AG_LAVANDA, AG_ROXO, AG_ROXO_ESC
};

static void anel_glyph(uint16_t* fb, int w, int h, int x, int y, int size,
                       int id)
{
    const int cx = x + size / 2;
    const int cy = y + size / 2;
    const int r = size / 2 - 1;
    const int t = (size < 24) ? 4 : 6;
    const int r_in = r - t;
    const uint16_t cor = ag_cores_anel[(id < 0 ? 0 : id) & 7];
    const int g = (size < 24) ? 4 : 6;

    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            const int d2 = dx * dx + dy * dy;
            if (d2 > r * r || d2 < r_in * r_in) continue;
            /* 1 px de contorno roxo na borda externa e na interna */
            if (d2 > (r - 1) * (r - 1) || d2 < (r_in + 1) * (r_in + 1))
                hud_fill_rect(fb, w, h, cx + dx, cy + dy, 1, 1, AG_ROXO_ESC);
            else
                hud_fill_rect(fb, w, h, cx + dx, cy + dy, 1, 1, cor);
        }
    }
    /* gema no topo do aro */
    hud_fill_rect(fb, w, h, cx - g / 2, cy - r + 1, g, g, AG_BRANCO);
    hud_fill_rect(fb, w, h, cx - 1, cy - r + 2, 2, 2, AG_ROSA);
}

/* --- Arte real dos aneis (hud_ring_icons.c) --------------------------------
 * A arte 16x16 veio do proprio jogo, com o branco #F8F8F8 das bordas removido
 * por flood fill; o branco interno do aro continua opaco. O fundo do slot
 * precisa ser claro, senao os aneis de corpo preto somem. `escala` 2 desenha
 * 32x32 na caixa; 1 desenha 16x16 na lista. Sem a tabela, cai no aro de
 * fallback acima. */
static int icone_anel(uint16_t* fb, int w, int h, int x, int y, int escala,
                      int id)
{
#if AG_TEM_ANEIS_ICONES
    if (id < 0 || id >= 64) return 0;
    for (int py = 0; py < HUD_ANEL_LADO; ++py) {
        for (int px = 0; px < HUD_ANEL_LADO; ++px) {
            unsigned short cor;

            if (!hud_anel_pixel(id, px, py, &cor)) continue;
            hud_fill_rect(fb, w, h, x + px * escala, y + py * escala,
                          escala, escala, cor);
        }
    }
    return 1;
#else
    (void)fb; (void)w; (void)h; (void)x; (void)y; (void)escala; (void)id;
    return 0;
#endif
}

static void desenha_anel(uint16_t* fb, int w, int h, int x, int y, int lado,
                         int id)
{
    if (lado == 32) {
        if (!icone_anel(fb, w, h, x, y, 2, id))
            anel_glyph(fb, w, h, x, y, lado, id);
    } else {
        if (!icone_anel(fb, w, h, x, y, 1, id))
            anel_glyph(fb, w, h, x - 2, y - 2, 20, id);
    }
}

/* --- Gema de rupees -------------------------------------------------------
 * Tile nativo 0x09 do HUD do Ages (8x8, ampliado 2x para 16x16): contorno
 * preto e corpo vermelho, como no contador do menu START. O tile original
 * esta em gfx_hud.png do desasm; '.' e transparente, 'o' e preto e '#' e o
 * vermelho da gema. */
static void gema_rupee(uint16_t* fb, int w, int h, int x, int y)
{
    static const char* const px[8] = {
        "........",
        "....oooo",
        "...o...o",
        "..o...#o",
        ".o..###o",
        ".o####o.",
        ".oo##o..",
        ".oooo..."
    };

    for (int py = 0; py < 8; ++py) {
        for (int i = 0; i < 8; ++i) {
            const char c = px[py][i];
            if (c == '.') continue;
            hud_fill_rect(fb, w, h, x + i * 2, y + py * 2, 2, 2,
                          c == '#' ? AG_RUPEIA : AG_PRETO);
        }
    }
}

/* --- Botoes e abas -------------------------------------------------------- */

static void botao_pequeno(uint16_t* fb, int w, int h, int x, int y, int bw,
                          int bh, const char* rotulo, int ativo)
{
    hud_fill_rect(fb, w, h, x, y, bw, bh,
                  ativo ? AG_ROSA : AG_BRANCO);
    hud_stroke_rect(fb, w, h, x, y, bw, bh, 2,
                    ativo ? AG_DOURADO : AG_ROXO);
    texto_centrado_em(fb, w, h, x, bw, y + (bh - 8) / 2, rotulo,
                      ativo ? AG_BRANCO : AG_ROXO_ESC, 1);
}

static void aba_rodape(uint16_t* fb, int w, int h, int x, const char* rotulo,
                       int ativa)
{
    /* Ativo usa rosa e texto branco, a mesma convencao da pausa e dos botoes
     * pequenos; o roxo fica sempre com o inativo. Contorno dourado de 2 px. */
    caixa_arredondada(fb, w, h, x, ABA_Y, ABA_W, ABA_H, 4, AG_DOURADO);
    caixa_arredondada(fb, w, h, x + 2, ABA_Y + 2, ABA_W - 4, ABA_H - 2, 3,
                      ativa ? AG_ROSA : AG_ROXO);
    if (ativa)
        hud_fill_rect(fb, w, h, x + 8, ABA_Y + 4, ABA_W - 16, 1, AG_BRANCO);
    texto_centrado_em(fb, w, h, x, ABA_W, ABA_Y + 6, rotulo,
                      ativa ? AG_BRANCO : AG_CREME, 2);
}

/* --- Faixa de cima -------------------------------------------------------- */

static void desenha_topo(uint16_t* fb, int w, int h, const hud_itens_state_t* st)
{
    const hud_state_t* hs = st->hud;
    const hud_map_t* dm = hs ? &hs->map : 0;
    const hud_world_t* wm = hs ? &hs->world : 0;
    int tid;
    char rotulo[24];

    hud_fill_rect(fb, w, h, BORDA_W, TOPO_Y, w - 2 * BORDA_W, TOPO_H,
                  AG_CREME);
    hud_fill_rect(fb, w, h, BORDA_W, TOPO_Y + TOPO_H - 1, w - 2 * BORDA_W, 1,
                  AG_DOURADO);
    hud_fill_rect(fb, w, h, BORDA_W, CONTEUDO_Y, w - 2 * BORDA_W, 1,
                  AG_ROXO_ESC);

    rotulo[0] = '\0';
    switch (st->ages_tela) {
    case HUD_AGES_MAPA:
        tid = HUD_T_AGES_INFO;
        break;
    case HUD_AGES_ITENS:
        tid = HUD_T_TAB_ITEMS;
        break;
    case HUD_AGES_ANEIS:
        tid = HUD_T_AGES_RINGS;
        break;
    case HUD_AGES_GEAR:
        tid = HUD_T_AGES_GEAR;
        break;
    default: /* CAMPO */
        tid = HUD_T_TAB_MAP;
        if (dm && dm->valid && dm->layout_bank >= 0)
            snprintf(rotulo, sizeof(rotulo), hud_str(HUD_T_FLOOR),
                     dm->floor_name);
        else if (wm && wm->valid)
            normaliza(rotulo, sizeof(rotulo), wm->era_name);
        break;
    }
    hud_text(fb, w, h, 16, 17, hud_str(tid), AG_PRETO, 2);
    if (rotulo[0])
        hud_text(fb, w, h, 16 + hud_text_width(hud_str(tid), 2) + 12, 22,
                 rotulo, AG_ROXO, 1);

    switch (st->ages_tela) {
    case HUD_AGES_MAPA:
        botao_pequeno(fb, w, h, FECHAR_BOTAO_X, TOPO_BOTAO_Y,
                      FECHAR_BOTAO_W, TOPO_BOTAO_H,
                      hud_str(HUD_T_AGES_CLOSE), 0);
        break;
    case HUD_AGES_ITENS:
        botao_pequeno(fb, w, h, RINGS_BOTAO_X, TOPO_BOTAO_Y, RINGS_BOTAO_W,
                      TOPO_BOTAO_H, hud_str(HUD_T_AGES_RINGS), 0);
        botao_pequeno(fb, w, h, FECHAR_BOTAO_X, TOPO_BOTAO_Y,
                      FECHAR_BOTAO_W, TOPO_BOTAO_H,
                      hud_str(HUD_T_AGES_CLOSE), 0);
        break;
    case HUD_AGES_ANEIS:
        botao_pequeno(fb, w, h, RINGS_BOTAO_X, TOPO_BOTAO_Y, RINGS_BOTAO_W,
                      TOPO_BOTAO_H, hud_str(HUD_T_TAB_ITEMS), 0);
        botao_pequeno(fb, w, h, FECHAR_BOTAO_X, TOPO_BOTAO_Y,
                      FECHAR_BOTAO_W, TOPO_BOTAO_H,
                      hud_str(HUD_T_AGES_CLOSE), 0);
        break;
    case HUD_AGES_GEAR:
        botao_pequeno(fb, w, h, CFG_BOTAO_X, TOPO_BOTAO_Y, CFG_BOTAO_W,
                      TOPO_BOTAO_H, hud_str(HUD_T_TAB_CONFIG), st->ages_cfg);
        botao_pequeno(fb, w, h, FECHAR_BOTAO_X, TOPO_BOTAO_Y,
                      FECHAR_BOTAO_W, TOPO_BOTAO_H,
                      hud_str(HUD_T_AGES_CLOSE), 0);
        break;
    default: /* CAMPO */
        botao_pequeno(fb, w, h, INFO_BOTAO_X, TOPO_BOTAO_Y, INFO_BOTAO_W,
                      TOPO_BOTAO_H, hud_str(HUD_T_AGES_INFO), 0);
        break;
    }
}

/* --- Barra GEAR / ITENS --------------------------------------------------- */

static void desenha_barra(uint16_t* fb, int w, int h,
                          const hud_itens_state_t* st)
{
    hud_fill_rect(fb, w, h, BORDA_W, BARRA_Y, w - 2 * BORDA_W,
                  BARRA_FIM - BARRA_Y, AG_ROXO_ESC);
    hud_fill_rect(fb, w, h, BORDA_W, BARRA_Y, w - 2 * BORDA_W, 2, AG_DOURADO);
    aba_rodape(fb, w, h, ABA_GEAR_X, hud_str(HUD_T_AGES_GEAR),
               st->ages_tela == HUD_AGES_GEAR);
    aba_rodape(fb, w, h, ABA_ITENS_X, hud_str(HUD_T_TAB_ITEMS),
               st->ages_tela == HUD_AGES_ITENS ||
                   st->ages_tela == HUD_AGES_ANEIS);
}

/* --- Tela ITENS ----------------------------------------------------------- */

/* Nome do cartao X/Y: cabe em uma linha de ate 11 caracteres (88 px, de
 * x+6 a x+93). Acima disso quebra em duas linhas, com a primeira em ate 7
 * para nao invadir o icone em x+62; o espaco e preservado quando as duas
 * metades cabem. Nome sem corte valido, como GRAVEYARD KEY, fica em uma
 * linha de 11 (o nome completo aparece no rodape ao selecionar o item). */
static int quebra_cartao(char* l1, int t1, char* l2, int t2, const char* s)
{
    int n = (int)strlen(s);
    int i;

    if (n <= 11) {
        snprintf(l1, (size_t)t1, "%s", s);
        if (t2 > 0) l2[0] = '\0';
        return 1;
    }
    for (i = 1; i < n - 1; ++i) {
        if (s[i] != ' ') continue;
        if (i > 7 || n - i - 1 > 11) continue;
        snprintf(l1, (size_t)t1, "%.*s", i, s);
        snprintf(l2, (size_t)t2, "%s", s + i + 1);
        return 2;
    }
    snprintf(l1, (size_t)t1, "%.*s", 11, s);
    if (t2 > 0) l2[0] = '\0';
    return 1;
}

static void cartao_botao(uint16_t* fb, int w, int h, int x, int y,
                         const char* letra, int id)
{
    char buf[32], l1[32], l2[32];
    int linhas;

    hud_fill_rect(fb, w, h, x, y, CARTAO_W, CARTAO_H, AG_CREME);
    hud_stroke_rect(fb, w, h, x, y, CARTAO_W, CARTAO_H, 2, AG_ROXO);
    hud_stroke_rect(fb, w, h, x + 4, y + 4, CARTAO_W - 8, CARTAO_H - 8, 1,
                    id > 0 ? AG_DOURADO : AG_CREME_CLARO);
    hud_text(fb, w, h, x + 8, y + 5, letra, AG_ROXO_ESC, 2);

    if (id > 0) {
        if (!icone_item(fb, w, h, x + 62, y + 6, id, 2))
            fallback_item(fb, w, h, x + 62, y + 6, 32, 32, id);
    }
    nome_item(buf, sizeof(buf), id);
    linhas = quebra_cartao(l1, (int)sizeof(l1), l2, (int)sizeof(l2), buf);
    if (linhas == 1) {
        texto(fb, w, h, x + 6, y + 42, l1, id > 0 ? AG_PRETO : AG_ROXO);
    } else {
        texto(fb, w, h, x + 6, y + 34, l1, id > 0 ? AG_PRETO : AG_ROXO);
        texto(fb, w, h, x + 6, y + 42, l2, id > 0 ? AG_PRETO : AG_ROXO);
    }
}

static void desenha_itens(uint16_t* fb, int w, int h,
                          const hud_itens_state_t* st)
{
    const int sel = (st->selecionado >= 0 && st->selecionado < 16)
                        ? st->selecionado : 0;
    char buf[32];

    hud_fill_rect(fb, w, h, BORDA_W, CONTEUDO_Y, w - 2 * BORDA_W,
                  CONTEUDO_FIM - CONTEUDO_Y, AG_BRANCO);

    for (int i = 0; i < 16; ++i) {
        const int cx = GRADE_X + (i % GRADE_COLS) * CEL_W;
        const int cy = GRADE_Y + (i / GRADE_COLS) * CEL_H;
        const int id = st->slot[i];

        if (i == sel) hud_fill_rect(fb, w, h, cx, cy, CEL_W, CEL_H, AG_CREME);
        if (id > 0 && !icone_item(fb, w, h, cx + 4, cy, id, 2))
            fallback_item(fb, w, h, cx + 4, cy, 32, 32, id);
        if (i == sel) bracket(fb, w, h, cx, cy, CEL_W, CEL_H, 2, AG_PRETO);
    }

    cartao_botao(fb, w, h, CARTAO_X, CARTAO_X_Y, "X", st->item_a);
    cartao_botao(fb, w, h, CARTAO_X, CARTAO_Y_Y, "Y", st->item_b);

    hud_fill_rect(fb, w, h, 16, INFO_Y, w - 32, 1, AG_ROXO);
    nome_item(buf, sizeof(buf), st->slot[sel]);
    limita(buf, 18);
    hud_text(fb, w, h, 16, INFO_Y + 2, buf, AG_PRETO, 2);
    texto_centrado_em(fb, w, h, 8, w - 16, INFO_Y + 20,
                      hud_str(HUD_T_AGES_ITEM_HINT), AG_ROXO, 1);
}

/* wActiveRing guarda o ID do anel (0..63), nao a posicao na caixa. */
static int anel_ativo_id(const hud_itens_state_t* st)
{
    const int id = st->ages_anel_ativo;

    if (id < 0 || id >= 64) return -1;
    return id;
}

/* --- Tela GEAR (somente leitura) ------------------------------------------ */

/* O nome do item nao cabe em uma linha de 8 caracteres no cartao de 68 px.
 * Quebra em duas linhas no espaco quando as duas metades cabem; nome unico
 * maior que 8 e dividido no meio (BOOMERANG vira BOOME/RANG). */
static int quebra_nome(char* l1, int t1, char* l2, int t2, const char* s)
{
    int n = (int)strlen(s);
    int corte = -1;
    int i, k;

    if (n <= 8) {
        snprintf(l1, (size_t)t1, "%s", s);
        if (t2 > 0) l2[0] = '\0';
        return 1;
    }
    for (i = 1; i < n - 1; ++i) {
        if (s[i] == ' ' && i <= 8 && n - i - 1 <= 8) {
            corte = i;
            break;
        }
    }
    if (corte < 0) {
        corte = (n + 1) / 2;
        if (corte > 8) corte = 8;
        if (n - corte > 8) corte = n - 8;
    }
    k = 0;
    for (i = 0; i < corte && k < t1 - 1; ++i)
        if (s[i] != ' ') l1[k++] = s[i];
    l1[k] = '\0';
    k = 0;
    i = corte;
    while (i < n && s[i] == ' ') ++i;
    for (; i < n && k < t2 - 1; ++i)
        if (s[i] != ' ') l2[k++] = s[i];
    l2[k] = '\0';
    return 2;
}

/* Selo de 10 px de altura: o cartao de 64 px precisa do resto para o icone
 * de 32 px e o nome. O do slot e roxo com letra creme; o de nivel e rosa com
 * letra branca, como no mockup. */
static void selo_gear(uint16_t* fb, int w, int h, int x, int y, int bw,
                      const char* selo, int rosa)
{
    hud_fill_rect(fb, w, h, x, y, bw, 10, rosa ? AG_ROSA : AG_ROXO_ESC);
    hud_stroke_rect(fb, w, h, x, y, bw, 10, 1, AG_DOURADO);
    texto_centrado_em(fb, w, h, x, bw, y + 1, selo,
                      rosa ? AG_BRANCO : AG_CREME, 1);
}

static void cartao_gear(uint16_t* fb, int w, int h, int x, int y,
                        const char* slot, const char* nivel, const char* nome,
                        int id, int tem_arte)
{
    char l1[16], l2[16];
    int linhas;

    hud_fill_rect(fb, w, h, x, y, GEAR_CARTAO_W, GEAR_CARTAO_H, AG_CREME);
    hud_stroke_rect(fb, w, h, x, y, GEAR_CARTAO_W, GEAR_CARTAO_H, 2,
                    AG_ROXO);
    hud_stroke_rect(fb, w, h, x + 3, y + 3, GEAR_CARTAO_W - 6,
                    GEAR_CARTAO_H - 6, 1, AG_DOURADO);
    selo_gear(fb, w, h, x + 4, y + 3, 18, slot, 0);
    if (nivel && nivel[0])
        selo_gear(fb, w, h, x + 44, y + 3, 20, nivel, 1);

    if (tem_arte) {
        if (!icone_item(fb, w, h, x + 18, y + 13, id, 2))
            fallback_item(fb, w, h, x + 18, y + 13, 32, 32, id);
    } else {
        texto_centrado_em(fb, w, h, x + 2, GEAR_CARTAO_W - 4, y + 27, "-",
                          AG_ROXO, 2);
    }

    linhas = quebra_nome(l1, (int)sizeof(l1), l2, (int)sizeof(l2), nome);
    if (linhas == 1) {
        texto_centrado_em(fb, w, h, x + 2, GEAR_CARTAO_W - 4, y + 49,
                          l1, tem_arte ? AG_PRETO : AG_ROXO, 1);
    } else {
        texto_centrado_em(fb, w, h, x + 2, GEAR_CARTAO_W - 4, y + 45,
                          l1, tem_arte ? AG_PRETO : AG_ROXO, 1);
        texto_centrado_em(fb, w, h, x + 2, GEAR_CARTAO_W - 4, y + 53,
                          l2, tem_arte ? AG_PRETO : AG_ROXO, 1);
    }
}

static void valor_gear(uint16_t* fb, int w, int h, int y, int direita,
                       const char* valor)
{
    texto(fb, w, h, direita - hud_text_width(valor, 1), y, valor,
          AG_ROXO_ESC);
}

static void desenha_gear(uint16_t* fb, int w, int h,
                         const hud_itens_state_t* st)
{
    static const int icones[3] = {
        GEAR_ITEM_CORACAO, GEAR_ITEM_ESSENCIA, GEAR_ITEM_PECA
    };
    static const int rotulos[3] = {
        HUD_T_AGES_HEARTS, HUD_T_AGES_ESSENCES, HUD_T_AGES_HEART_PIECES
    };
    const hud_state_t* hs = st->hud;
    char buf[32], nome[32], selo[8];
    int ativo = anel_ativo_id(st);
    int espada = st->ages_espada_nivel;
    int escudo = st->ages_escudo_nivel;
    int total = st->ages_total_aneis;

    hud_fill_rect(fb, w, h, BORDA_W, CONTEUDO_Y, w - 2 * BORDA_W,
                  CONTEUDO_FIM - CONTEUDO_Y, AG_BRANCO);

    texto(fb, w, h, 16, GEAR_SECAO_Y, hud_str(HUD_T_AGES_EQUIPMENT),
          AG_ROXO_ESC);

    /* B e R sao fixos no Ages (espada e escudo); X e Y vem da ponte. */
    if (espada >= 1 && espada <= 3)
        snprintf(selo, sizeof(selo), "L%d", espada);
    else
        snprintf(selo, sizeof(selo), "%s", espada < 0 ? "?" : "");
    cartao_gear(fb, w, h, GEAR_CARTAO_X, GEAR_CARTAO_Y, "B", selo,
                hud_str(HUD_T_AGES_SWORD), GEAR_ITEM_ESPADA,
                espada >= 1 && espada <= 3);

    if (escudo >= 1 && escudo <= 3)
        snprintf(selo, sizeof(selo), "L%d", escudo);
    else
        snprintf(selo, sizeof(selo), "%s", escudo < 0 ? "?" : "");
    cartao_gear(fb, w, h, GEAR_CARTAO_X + GEAR_CARTAO_PASSO, GEAR_CARTAO_Y,
                "R", selo, hud_str(HUD_T_AGES_SHIELD), GEAR_ITEM_ESCUDO,
                escudo >= 1 && escudo <= 3);

    nome_item(nome, sizeof(nome), st->item_a);
    cartao_gear(fb, w, h, GEAR_CARTAO_X + 2 * GEAR_CARTAO_PASSO,
                GEAR_CARTAO_Y, "X", "", nome, st->item_a, st->item_a > 0);
    nome_item(nome, sizeof(nome), st->item_b);
    cartao_gear(fb, w, h, GEAR_CARTAO_X + 3 * GEAR_CARTAO_PASSO,
                GEAR_CARTAO_Y, "Y", "", nome, st->item_b, st->item_b > 0);

    /* painel esquerdo: progresso (coracoes, essencias, pecas) */
    hud_fill_rect(fb, w, h, GEAR_ESQ_X, GEAR_PAINEL_Y, GEAR_ESQ_W,
                  GEAR_PAINEL_H, AG_CREME);
    hud_stroke_rect(fb, w, h, GEAR_ESQ_X, GEAR_PAINEL_Y, GEAR_ESQ_W,
                    GEAR_PAINEL_H, 2, AG_ROXO);
    hud_stroke_rect(fb, w, h, GEAR_ESQ_X + 3, GEAR_PAINEL_Y + 3,
                    GEAR_ESQ_W - 6, GEAR_PAINEL_H - 6, 1, AG_DOURADO);
    texto(fb, w, h, GEAR_ESQ_X + 8, GEAR_PAINEL_Y + 5,
          hud_str(HUD_T_AGES_PROGRESS), AG_ROXO_ESC);

    for (int i = 0; i < 3; ++i) {
        const int ry = GEAR_PAINEL_Y + 18 + i * 16;

        (void)icone_item(fb, w, h, GEAR_ESQ_X + 8, ry, icones[i], 1);
        texto(fb, w, h, GEAR_ESQ_X + 28, ry + 4, hud_str(rotulos[i]),
              AG_PRETO);

        if (i == 0) {
            if (hs && hs->hearts_current >= 0 && hs->hearts_max > 0)
                snprintf(buf, sizeof(buf), "%d/%d", hs->hearts_current,
                         hs->hearts_max);
            else
                snprintf(buf, sizeof(buf), "--");
        } else if (i == 1) {
            if (st->ages_essencias >= 0 && st->ages_essencias <= 8)
                snprintf(buf, sizeof(buf), "%d/8", st->ages_essencias);
            else
                snprintf(buf, sizeof(buf), "--");
        } else {
            if (st->ages_heart_pieces >= 0 && st->ages_heart_pieces <= 3)
                snprintf(buf, sizeof(buf), "%d/4", st->ages_heart_pieces);
            else
                snprintf(buf, sizeof(buf), "--");
        }
        valor_gear(fb, w, h, ry + 4, GEAR_ESQ_X + GEAR_ESQ_W - 8, buf);
    }

    /* painel direito: anel ativo e caixa, so leitura */
    hud_fill_rect(fb, w, h, GEAR_DIR_X, GEAR_PAINEL_Y, GEAR_DIR_W,
                  GEAR_PAINEL_H, AG_ROXO_ESC);
    hud_stroke_rect(fb, w, h, GEAR_DIR_X, GEAR_PAINEL_Y, GEAR_DIR_W,
                    GEAR_PAINEL_H, 2, AG_DOURADO);
    hud_stroke_rect(fb, w, h, GEAR_DIR_X + 3, GEAR_PAINEL_Y + 3,
                    GEAR_DIR_W - 6, GEAR_PAINEL_H - 6, 1, AG_ROSA);
    texto(fb, w, h, GEAR_DIR_X + 8, GEAR_PAINEL_Y + 5,
          hud_str(HUD_T_AGES_RINGS), AG_CREME);
    if (total >= 0 && total <= 64)
        snprintf(buf, sizeof(buf), "%d/64", total);
    else
        snprintf(buf, sizeof(buf), "--");
    texto(fb, w, h, GEAR_DIR_X + GEAR_DIR_W - 8 - hud_text_width(buf, 1),
          GEAR_PAINEL_Y + 5, buf, AG_DOURADO);

    texto(fb, w, h, GEAR_DIR_X + 28, GEAR_PAINEL_Y + 22,
          hud_str(HUD_T_AGES_ACTIVE), AG_CREME);
    if (ativo >= 0)
        desenha_anel(fb, w, h, GEAR_DIR_X + 8, GEAR_PAINEL_Y + 18, 16,
                     ativo);
    if (ativo >= 0) {
        nome_anel(buf, sizeof(buf), ativo);
        limita(buf, 16);
        texto(fb, w, h, GEAR_DIR_X + 8, GEAR_PAINEL_Y + 36, buf,
              AG_BRANCO);
    } else {
        texto(fb, w, h, GEAR_DIR_X + 8, GEAR_PAINEL_Y + 36,
              hud_str(HUD_T_AGES_NO_RING), AG_CREME);
    }

    texto(fb, w, h, GEAR_DIR_X + 8, GEAR_PAINEL_Y + 53,
          hud_str(HUD_T_AGES_BOX), AG_DOURADO);
    for (int i = 0; i < 5; ++i) {
        const int sx = GEAR_DIR_X + 50 + i * 18;
        const int sy = GEAR_PAINEL_Y + 49;
        const int id = st->ages_caixa[i];

        hud_fill_rect(fb, w, h, sx, sy, 16, 16, AG_CREME);
        hud_stroke_rect(fb, w, h, sx, sy, 16, 16, 1, AG_DOURADO);
        if (id >= 0)
            desenha_anel(fb, w, h, sx, sy, 16, id);
        if (ativo >= 0 && id == ativo)
            hud_stroke_rect(fb, w, h, sx, sy, 16, 16, 2, AG_ROSA);
    }
}

/* --- Tela ANEIS (subpagina RINGS) ----------------------------------------- */

static int monta_lista_aneis(const hud_itens_state_t* st, int ids[64])
{
    int n = 0;

    for (int id = 0; id < 64; ++id) {
        if (st->ages_obtidos[id / 8] & (uint8_t)(1u << (id % 8)))
            ids[n++] = id;
    }
    return n;
}

static void desenha_caixa_aneis(uint16_t* fb, int w, int h,
                                const hud_itens_state_t* st, int anel_sel)
{
    for (int i = 0; i < 5; ++i) {
        const int x = CAIXA_SLOT_X + i * CAIXA_SLOT_PASSO;
        const int y = CAIXA_SLOT_Y;
        const int id = st->ages_caixa[i];
        const int ativo = (id >= 0 && id == anel_ativo_id(st));
        const int selecionado = (id >= 0 && id == anel_sel);

        hud_fill_rect(fb, w, h, x, y, CAIXA_SLOT_W, CAIXA_SLOT_H, AG_ROXO_ESC);
        hud_stroke_rect(fb, w, h, x, y, CAIXA_SLOT_W, CAIXA_SLOT_H, 1,
                        AG_DOURADO);
        if (ativo)
            hud_stroke_rect(fb, w, h, x, y, CAIXA_SLOT_W, CAIXA_SLOT_H, 2,
                            AG_BRANCO);
        if (selecionado)
            hud_stroke_rect(fb, w, h, x + 3, y + 3, CAIXA_SLOT_W - 6,
                            CAIXA_SLOT_H - 6, 2, AG_DOURADO);

        if (id >= 0) {
            /* O branco da arte e transparente, mas o corpo dos aneis e
             * preto: sem um quadrado claro atras o aro some no roxo. */
            hud_fill_rect(fb, w, h, x + 10, y + 1, 32, 32, AG_BRANCO);
            hud_stroke_rect(fb, w, h, x + 10, y + 1, 32, 32, 1, AG_ROXO);
            desenha_anel(fb, w, h, x + 10, y + 1, 32, id);
            if (ativo) {
                hud_fill_rect(fb, w, h, x, y + 33, CAIXA_SLOT_W, 13, AG_ROSA);
                texto_centrado_em(fb, w, h, x, CAIXA_SLOT_W, y + 36,
                                  hud_str(HUD_T_AGES_ACTIVE), AG_BRANCO, 1);
            }
        } else {
            texto_centrado_em(fb, w, h, x, CAIXA_SLOT_W, y + 18, "-",
                              AG_CREME, 1);
        }
    }
}

static void botao_aneis(uint16_t* fb, int w, int h, int x, int y, int bw,
                        int bh, const char* rotulo, int ativo)
{
    hud_fill_rect(fb, w, h, x, y, bw, bh,
                  ativo ? AG_BRANCO : AG_CREME);
    hud_stroke_rect(fb, w, h, x, y, bw, bh, 2, AG_ROXO);
    texto_centrado_em(fb, w, h, x, bw, y + (bh - 8) / 2, rotulo,
                      ativo ? AG_PRETO : AG_ROXO_ESC, 1);
}

static void desenha_cfg(uint16_t* fb, int w, int h,
                        const hud_itens_state_t* st)
{
    static const int rows[3] = { CFG_ROW0, CFG_ROW1, CFG_ROW2 };
    const int lang = hud_lang_get();
    char buf[32];

    hud_fill_rect(fb, w, h, BORDA_W, CONTEUDO_Y, w - 2 * BORDA_W,
                  CONTEUDO_FIM - CONTEUDO_Y, AG_BRANCO);
    hud_text(fb, w, h, 20, 48, hud_str(HUD_T_TAB_CONFIG), AG_ROXO_ESC, 2);

    for (int i = 0; i < 3; ++i) {
        const int row = rows[i];
        const int sel = (st->ages_cfg_sel == i);
        const char* rot;
        const char* b0;
        const char* b1;
        int on0;

        if (i == 0) {
            rot = hud_str(HUD_T_CFG_LANGUAGE);
            b0 = hud_lang_code(HUD_LANG_EN);
            b1 = hud_lang_code(HUD_LANG_PT);
            on0 = (lang == HUD_LANG_EN);
        } else if (i == 1) {
            rot = hud_str(HUD_T_CFG_AUDIO);
            b0 = hud_str(HUD_T_CFG_ON);
            b1 = hud_str(HUD_T_CFG_OFF);
            on0 = st->audio_qualidade;
        } else {
            rot = hud_str(HUD_T_CFG_PAN);
            b0 = hud_str(HUD_T_CFG_ON);
            b1 = hud_str(HUD_T_CFG_OFF);
            on0 = st->audio_pan;
        }

        if (sel) {
            hud_fill_rect(fb, w, h, 12, row - 4, w - 24, 32, AG_CREME);
            hud_stroke_rect(fb, w, h, 12, row - 4, w - 24, 32, 1, AG_ROXO);
        }
        normaliza(buf, sizeof(buf), rot);
        limita(buf, 15);   /* 15 x 8 px = 120 px: x 24..144, botao comeca em 148 */
        texto(fb, w, h, 24, row + 8, buf, AG_PRETO);

        botao_aneis(fb, w, h, CFG_BTN0_X, row, CFG_BTN_W, CFG_BTN_H, b0, on0);
        botao_aneis(fb, w, h, CFG_BTN1_X, row, CFG_BTN_W, CFG_BTN_H, b1, !on0);
    }

    texto_centrado_em(fb, w, h, 8, w - 16, 180,
                      hud_str(HUD_T_AGES_CFG_HINT), AG_ROXO, 1);
}

static void desenha_aneis(uint16_t* fb, int w, int h,
                          const hud_itens_state_t* st)
{
    int ids[64];
    int n;
    int sel;
    int pagina;
    int paginas;
    int ativo;
    int ativo_id;
    char buf[48];

    hud_fill_rect(fb, w, h, BORDA_W, CONTEUDO_Y, w - 2 * BORDA_W,
                  CONTEUDO_FIM - CONTEUDO_Y, AG_BRANCO);

    /* faixa da caixa de aneis */
    hud_fill_rect(fb, w, h, BORDA_W, CAIXA_Y, w - 2 * BORDA_W, CAIXA_H,
                  AG_ROXO);
    hud_fill_rect(fb, w, h, BORDA_W, CAIXA_Y + CAIXA_H - 2, w - 2 * BORDA_W,
                  2, AG_DOURADO);

    n = monta_lista_aneis(st, ids);
    sel = st->ages_anel_sel;
    if (sel < 0) sel = 0;
    if (n > 0 && sel >= n) sel = n - 1;
    if (n == 0) sel = 0;
    paginas = (n + LISTA_POR_PAG - 1) / LISTA_POR_PAG;
    if (paginas < 1) paginas = 1;
    pagina = sel / LISTA_POR_PAG;
    if (pagina >= paginas) pagina = paginas - 1;

    ativo = (n > 0) ? ids[sel] : -1;
    ativo_id = anel_ativo_id(st);
    desenha_caixa_aneis(fb, w, h, st, ativo);

    /* lista de aneis obtidos, 6x2 por pagina, arte real em 32x32 */
    for (int k = 0; k < LISTA_POR_PAG; ++k) {
        const int idx = pagina * LISTA_POR_PAG + k;
        const int col = k % LISTA_COLS;
        const int row = k / LISTA_COLS;
        const int cx = LISTA_X + col * LISTA_CEL_W;
        const int cy = LISTA_Y + row * LISTA_CEL_H;

        if (idx >= n) break;
        if (idx == sel)
            hud_fill_rect(fb, w, h, cx, cy, LISTA_CEL_W, LISTA_CEL_H,
                          AG_CREME);
        desenha_anel(fb, w, h, cx + 1, cy + 1, 32, ids[idx]);
        if (ids[idx] == ativo_id) {
            /* O "E" marca o anel no dedo, como no menu START original. A caixa
             * usa a faixa ATIVO; na lista de obtidos o selo fica no canto para
             * o anel ativo aparecer mesmo quando a selecao esta em outro. */
            hud_fill_rect(fb, w, h, cx + LISTA_CEL_W - 11, cy + 1, 10, 10,
                          AG_ROSA);
            hud_stroke_rect(fb, w, h, cx + LISTA_CEL_W - 11, cy + 1, 10, 10,
                            1, AG_BRANCO);
            texto_centrado_em(fb, w, h, cx + LISTA_CEL_W - 11, 10, cy + 2,
                              "E", AG_BRANCO, 1);
        }
        if (idx == sel)
            bracket(fb, w, h, cx, cy, LISTA_CEL_W, LISTA_CEL_H, 2, AG_PRETO);
    }
    if (n == 0)
        texto_centrado_em(fb, w, h, 20, 200, 120,
                          hud_str(HUD_T_AGES_NO_RINGS), AG_ROXO, 1);

    /* coluna da direita: contagem, pagina e botoes */
    snprintf(buf, sizeof(buf), hud_str(HUD_T_AGES_RING_COUNT), n);
    texto(fb, w, h, 230, 98, buf, AG_PRETO);
    snprintf(buf, sizeof(buf), hud_str(HUD_T_AGES_PAGE), pagina + 1, paginas);
    texto(fb, w, h, 230, 110, buf, AG_ROXO);

    botao_aneis(fb, w, h, ANEIS_PG_X, ANEIS_PG_Y0,
                ANEIS_PG_W, ANEIS_PG_H, hud_str(HUD_T_AGES_PREV),
                pagina > 0);
    botao_aneis(fb, w, h, ANEIS_PG_X, ANEIS_PG_Y0 + 24,
                ANEIS_PG_W, ANEIS_PG_H, hud_str(HUD_T_AGES_NEXT),
                pagina + 1 < paginas);

    /* faixa de baixo: nome do anel selecionado, dicas e botoes */
    hud_fill_rect(fb, w, h, 16, INFO_Y, w - 32, 1, AG_ROXO);
    if (n > 0) {
        nome_anel(buf, sizeof(buf), ids[sel]);
        if (ids[sel] == anel_ativo_id(st)) {
            int len = (int)strlen(buf);
            if (len <= 15) strcat(buf, " ATIVO");
        }
        limita(buf, 22);
        texto(fb, w, h, 16, INFO_Y + 2, buf,
              ids[sel] == anel_ativo_id(st) ? AG_ROSA : AG_PRETO);
    } else {
        texto(fb, w, h, 16, INFO_Y + 2, hud_str(HUD_T_AGES_NO_RING), AG_PRETO);
    }
    texto(fb, w, h, 16, INFO_Y + 15, hud_str(HUD_T_AGES_HINT), AG_ROXO);
    botao_aneis(fb, w, h, ANEIS_SEM_X, ANEIS_SEM_Y, ANEIS_SEM_W, ANEIS_SEM_H,
                hud_str(HUD_T_AGES_NO_RING), 1);
}

/* --- Tela MAPA ------------------------------------------------------------ */

static void celula_mapa(uint16_t* fb, int w, int h, int x, int y, int lado,
                        int estado)
{
    if (estado == 2) {
        hud_fill_rect(fb, w, h, x, y, lado, lado, AG_ROSA);
        hud_stroke_rect(fb, w, h, x, y, lado, lado, 2, AG_DOURADO);
    } else if (estado == 1) {
        hud_fill_rect(fb, w, h, x, y, lado, lado, AG_ROXO);
        hud_stroke_rect(fb, w, h, x, y, lado, lado, 1, AG_ROXO_ESC);
    } else {
        hud_fill_rect(fb, w, h, x, y, lado, lado, AG_BRANCO);
        hud_stroke_rect(fb, w, h, x, y, lado, lado, 1, AG_ROXO);
    }
}

static void legenda_mapa(uint16_t* fb, int w, int h, int x, int y)
{
    hud_fill_rect(fb, w, h, x, y, 10, 10, AG_ROXO);
    hud_stroke_rect(fb, w, h, x, y, 10, 10, 1, AG_ROXO_ESC);
    texto(fb, w, h, x + 16, y + 1, hud_str(HUD_T_LEGEND_SEEN), AG_ROXO_ESC);
    y += 14;
    hud_fill_rect(fb, w, h, x, y, 10, 10, AG_BRANCO);
    hud_stroke_rect(fb, w, h, x, y, 10, 10, 1, AG_ROXO);
    texto(fb, w, h, x + 16, y + 1, hud_str(HUD_T_LEGEND_NEW), AG_ROXO_ESC);
    y += 14;
    hud_fill_rect(fb, w, h, x, y, 10, 10, AG_ROSA);
    hud_stroke_rect(fb, w, h, x, y, 10, 10, 2, AG_DOURADO);
    texto(fb, w, h, x + 16, y + 1, hud_str(HUD_T_LEGEND_YOU), AG_ROXO_ESC);
}

static void cartao_mapa(uint16_t* fb, int w, int h)
{
    hud_fill_rect(fb, w, h, MAPA_INFO_X, MAPA_INFO_Y, MAPA_INFO_W,
                  MAPA_INFO_H, AG_CREME);
    hud_stroke_rect(fb, w, h, MAPA_INFO_X, MAPA_INFO_Y, MAPA_INFO_W,
                    MAPA_INFO_H, 2, AG_ROXO);
    hud_stroke_rect(fb, w, h, MAPA_INFO_X + 4, MAPA_INFO_Y + 4,
                    MAPA_INFO_W - 8, MAPA_INFO_H - 8, 1, AG_DOURADO);
}

/* O nome do anel ativo vai em linha propria: o rotulo mais "RING: " ocupava
 * 6 dos 15 caracteres e cortava Friendship ou Green Luck Ring no meio. O
 * campo do cartao tem 140 px; o nome cabe inteiro (o maior tem 15 letras). */
static void linha_anel_mapa(uint16_t* fb, int w, int h,
                            const hud_itens_state_t* st, int x, int y)
{
    char nome[32];
    char buf[24];
    const int id = anel_ativo_id(st);

    if (id >= 0)
        nome_anel(nome, sizeof(nome), id);
    else
        normaliza(nome, sizeof(nome), hud_str(HUD_T_NONE));
    limita(nome, 15);
    snprintf(buf, sizeof(buf), "%s:", hud_str(HUD_T_RING));
    texto(fb, w, h, x, y, buf, AG_ROXO_ESC);
    texto(fb, w, h, x, y + 12, nome, AG_PRETO);
}

/* --- Tela CAMPO (mapa compacto, fora do menu) ----------------------------- */

/* Cartao do trilho X/Y/B: letra no canto, arte 32x32 a direita e, quando faz
 * falta, o nivel da espada (L1..L3) ou o aviso de vazio. O campo nao repete o
 * nome do item: o espaco e curto e o icone ja identifica. */
static void cartao_campo(uint16_t* fb, int w, int h, int y, const char* letra,
                         int id, const char* rodape)
{
    const int x = CAMPO_CARTAO_X;
    const int vazio = (id <= 0);

    hud_fill_rect(fb, w, h, x, y, CAMPO_CARTAO_W, CAMPO_CARTAO_H, AG_CREME);
    hud_stroke_rect(fb, w, h, x, y, CAMPO_CARTAO_W, CAMPO_CARTAO_H, 2,
                    AG_ROXO);
    hud_stroke_rect(fb, w, h, x + 3, y + 3, CAMPO_CARTAO_W - 6,
                    CAMPO_CARTAO_H - 6, 1,
                    vazio ? AG_CREME_CLARO : AG_DOURADO);
    hud_text(fb, w, h, x + 6, y + 4, letra, AG_ROXO_ESC, 2);
    if (id > 0) {
        if (!icone_item(fb, w, h, x + 40, y + 4, id, 2))
            fallback_item(fb, w, h, x + 40, y + 4, 32, 32, id);
    }
    if (rodape && rodape[0])
        texto(fb, w, h, x + 6, y + 24, rodape, AG_ROXO);
}

/* A tela de campo e o estado de repouso: mapa compacto a esquerda, rupias e
 * o trilho X/Y/B a direita. Nao depende das abas do rodape (que ficam
 * inativas aqui); Select abre ITENS e L abre GEAR no jogo. Sem mapa valido, o
 * painel mostra duas linhas curtas em vez de sumir. */
static void desenha_campo(uint16_t* fb, int w, int h,
                          const hud_itens_state_t* st)
{
    const hud_state_t* hs = st->hud;
    const hud_map_t* dm = hs ? &hs->map : 0;
    const hud_world_t* wm = hs ? &hs->world : 0;
    char buf[32];
    char rodape[8];
    int nivel;

    hud_fill_rect(fb, w, h, BORDA_W, CONTEUDO_Y, w - 2 * BORDA_W,
                  CONTEUDO_FIM - CONTEUDO_Y, AG_BRANCO);

    hud_fill_rect(fb, w, h, CAMPO_PAINEL_X, CAMPO_PAINEL_Y, CAMPO_PAINEL_W,
                  CAMPO_PAINEL_H, AG_BRANCO);
    hud_stroke_rect(fb, w, h, CAMPO_PAINEL_X, CAMPO_PAINEL_Y, CAMPO_PAINEL_W,
                    CAMPO_PAINEL_H, 2, AG_ROXO);
    hud_stroke_rect(fb, w, h, CAMPO_PAINEL_X + 4, CAMPO_PAINEL_Y + 4,
                    CAMPO_PAINEL_W - 8, CAMPO_PAINEL_H - 8, 1, AG_DOURADO);

    if (dm && dm->valid && dm->layout_bank >= 0) {
        for (int i = 0; i < 64; ++i) {
            if (!dm->cells[i]) continue;
            celula_mapa(fb, w, h,
                        CAMPO_MAPA_D_X + (i % 8) * CAMPO_MAPA_D_PASSO,
                        CAMPO_MAPA_D_Y + (i / 8) * CAMPO_MAPA_D_PASSO,
                        CAMPO_MAPA_D_LADO, dm->state[i]);
        }
    } else if (wm && wm->valid) {
        for (int i = 0; i < HUD_WORLD_JANELA * HUD_WORLD_JANELA; ++i) {
            if (wm->state[i] == 0) continue;
            celula_mapa(fb, w, h,
                        CAMPO_MAPA_W_X +
                            (i % HUD_WORLD_JANELA) * CAMPO_MAPA_W_PASSO,
                        CAMPO_MAPA_W_Y +
                            (i / HUD_WORLD_JANELA) * CAMPO_MAPA_W_PASSO,
                        CAMPO_MAPA_W_LADO, wm->state[i]);
        }
    } else {
        texto_centrado_em(fb, w, h, CAMPO_PAINEL_X + 4, CAMPO_PAINEL_W - 8,
                          CAMPO_VAZIO_Y, hud_str(HUD_T_AGES_NO_MAP), AG_ROXO,
                          1);
        texto_centrado_em(fb, w, h, CAMPO_PAINEL_X + 4, CAMPO_PAINEL_W - 8,
                          CAMPO_VAZIO_Y + 12, hud_str(HUD_T_AGES_IN_ROOM),
                          AG_ROXO, 1);
    }

    gema_rupee(fb, w, h, CAMPO_RUPIA_X, CAMPO_RUPIA_Y);
    if (hs && hs->rupees >= 0 && hs->rupees <= 999)
        snprintf(buf, sizeof(buf), "%03d", hs->rupees);
    else
        snprintf(buf, sizeof(buf), "--");
    hud_text(fb, w, h, CAMPO_RUPIA_X + 22, CAMPO_RUPIA_Y + 1, buf, AG_PRETO, 2);

    cartao_campo(fb, w, h, CAMPO_CARTAO_Y, "X", st->item_a,
                 st->item_a > 0 ? 0 : hud_str(HUD_T_EMPTY));
    cartao_campo(fb, w, h, CAMPO_CARTAO_Y + CAMPO_CARTAO_PASSO, "Y",
                 st->item_b, st->item_b > 0 ? 0 : hud_str(HUD_T_EMPTY));
    nivel = st->ages_espada_nivel;
    if (nivel >= 1 && nivel <= 3) {
        snprintf(rodape, sizeof(rodape), "L%d", nivel);
        cartao_campo(fb, w, h, CAMPO_CARTAO_Y + 2 * CAMPO_CARTAO_PASSO, "B",
                     GEAR_ITEM_ESPADA, rodape);
    } else if (nivel < 0) {
        cartao_campo(fb, w, h, CAMPO_CARTAO_Y + 2 * CAMPO_CARTAO_PASSO, "B",
                     0, "?");
    } else {
        cartao_campo(fb, w, h, CAMPO_CARTAO_Y + 2 * CAMPO_CARTAO_PASSO, "B",
                     0, hud_str(HUD_T_EMPTY));
    }
}

/* --- Tela MAPA (INFO) ----------------------------------------------------- */

static void desenha_mapa(uint16_t* fb, int w, int h,
                         const hud_itens_state_t* st)
{
    const hud_state_t* hs = st->hud;
    const hud_map_t* dm = hs ? &hs->map : 0;
    const hud_world_t* wm = hs ? &hs->world : 0;
    char buf[32];

    hud_fill_rect(fb, w, h, BORDA_W, CONTEUDO_Y, w - 2 * BORDA_W,
                  CONTEUDO_FIM - CONTEUDO_Y, AG_BRANCO);

    if (dm && dm->valid && dm->layout_bank >= 0) {
        int vistas = 0, total = 0;

        for (int i = 0; i < 64; ++i) {
            const int cx = MAPA_D_X + (i % 8) * MAPA_D_PASSO;
            const int cy = MAPA_D_Y + (i / 8) * MAPA_D_PASSO;

            if (!dm->cells[i]) continue;
            ++total;
            if (dm->state[i] == 2) ++vistas;
            else if (dm->state[i] == 1) ++vistas;
            celula_mapa(fb, w, h, cx, cy, MAPA_D_LADO, dm->state[i]);
        }
        cartao_mapa(fb, w, h);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOOR), dm->floor_name);
        texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 10, buf, AG_PRETO);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOMS_COUNT), vistas, total);
        texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 24, buf, AG_ROXO_ESC);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOOR_COUNT),
                 dm->floor_index + 1, dm->floor_count);
        texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 38, buf, AG_PRETO);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_MAP),
                 hud_str(dm->has_map_item ? HUD_T_YES : HUD_T_NO));
        texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 52, buf, AG_PRETO);
        linha_anel_mapa(fb, w, h, st, MAPA_INFO_X + 8, MAPA_INFO_Y + 68);
        legenda_mapa(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 98);
        return;
    }

    if (wm && wm->valid) {
        for (int i = 0; i < HUD_WORLD_JANELA * HUD_WORLD_JANELA; ++i) {
            const int cx = MAPA_W_X + (i % HUD_WORLD_JANELA) * MAPA_W_PASSO;
            const int cy = MAPA_W_Y + (i / HUD_WORLD_JANELA) * MAPA_W_PASSO;

            if (wm->state[i] == 0) continue;
            celula_mapa(fb, w, h, cx, cy, MAPA_W_LADO, wm->state[i]);
        }
        cartao_mapa(fb, w, h);
        normaliza(buf, sizeof(buf), wm->era_name);
        limita(buf, 15);
        texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 10, buf, AG_PRETO);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_COL_ROW), wm->x, wm->y);
        texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 24, buf, AG_ROXO_ESC);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOMS_SEEN),
                 wm->visited_total);
        texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 38, buf, AG_PRETO);
        if (hs) {
            snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOM), hs->room_id);
            texto(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 52, buf, AG_PRETO);
        }
        linha_anel_mapa(fb, w, h, st, MAPA_INFO_X + 8, MAPA_INFO_Y + 68);
        legenda_mapa(fb, w, h, MAPA_INFO_X + 8, MAPA_INFO_Y + 98);
        return;
    }

    texto_centrado_em(fb, w, h, 8, w - 16, 82,
                      hud_str(HUD_T_AGES_NO_MAP), AG_PRETO, 1);
    texto_centrado_em(fb, w, h, 8, w - 16, 96,
                      hud_str(HUD_T_AGES_IN_ROOM), AG_PRETO, 1);
    if (hs) {
        snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOM), hs->room_id);
        texto_centrado_em(fb, w, h, 8, w - 16, 114, buf, AG_ROXO, 1);
    }
    linha_anel_mapa(fb, w, h, st, 150, 126);
}

/* --- Pausa ---------------------------------------------------------------- */

static void desenha_pausa(uint16_t* fb, int w, int h,
                          const hud_itens_state_t* st)
{
    const int cont_sel = (st->ages_pausa_sel == 0);
    const int sair_sel = !cont_sel;

    hud_fill_rect(fb, w, h, 0, 0, w, h, AG_ROXO_ESC);
    moldura(fb, w, h);

    hud_fill_rect(fb, w, h, PAUSA_PANEL_X, PAUSA_PANEL_Y, PAUSA_PANEL_W,
                  PAUSA_PANEL_H, AG_CREME);
    hud_stroke_rect(fb, w, h, PAUSA_PANEL_X, PAUSA_PANEL_Y, PAUSA_PANEL_W,
                    PAUSA_PANEL_H, 3, AG_ROXO);
    hud_stroke_rect(fb, w, h, PAUSA_PANEL_X + 5, PAUSA_PANEL_Y + 5,
                    PAUSA_PANEL_W - 10, PAUSA_PANEL_H - 10, 1, AG_DOURADO);

    texto_centrado_em(fb, w, h, PAUSA_PANEL_X, PAUSA_PANEL_W,
                      PAUSA_PANEL_Y + 14, hud_str(HUD_T_AGES_PAUSE),
                      AG_ROXO_ESC, 2);
    hud_fill_rect(fb, w, h, PAUSA_PANEL_X + 32, PAUSA_PANEL_Y + 38,
                  PAUSA_PANEL_W - 64, 2, AG_DOURADO);
    hud_fill_rect(fb, w, h, PAUSA_PANEL_X + 32, PAUSA_PANEL_Y + 40,
                  PAUSA_PANEL_W - 64, 1, AG_ROXO);

    hud_fill_rect(fb, w, h, PAUSA_BTN_X, PAUSA_CONT_Y, PAUSA_BTN_W,
                  PAUSA_BTN_H, cont_sel ? AG_ROSA : AG_BRANCO);
    hud_stroke_rect(fb, w, h, PAUSA_BTN_X, PAUSA_CONT_Y, PAUSA_BTN_W,
                    PAUSA_BTN_H, cont_sel ? 3 : 2,
                    cont_sel ? AG_DOURADO : AG_ROXO);
    texto_centrado_em(fb, w, h, PAUSA_BTN_X, PAUSA_BTN_W, PAUSA_CONT_Y + 6,
                      hud_str(HUD_T_AGES_CONTINUE),
                      cont_sel ? AG_BRANCO : AG_ROXO_ESC, 2);

    hud_fill_rect(fb, w, h, PAUSA_BTN_X, PAUSA_SAIR_Y, PAUSA_BTN_W,
                  PAUSA_BTN_H, sair_sel ? AG_ROSA : AG_BRANCO);
    hud_stroke_rect(fb, w, h, PAUSA_BTN_X, PAUSA_SAIR_Y, PAUSA_BTN_W,
                    PAUSA_BTN_H, sair_sel ? 3 : 2,
                    sair_sel ? AG_DOURADO : AG_ROXO);
    texto_centrado_em(fb, w, h, PAUSA_BTN_X, PAUSA_BTN_W, PAUSA_SAIR_Y + 6,
                      hud_str(HUD_T_AGES_QUIT),
                      sair_sel ? AG_BRANCO : AG_ROXO_ESC, 2);

    if (st->ages_confirma_sair) {
        texto_centrado_em(fb, w, h, PAUSA_PANEL_X, PAUSA_PANEL_W,
                          PAUSA_PANEL_Y + 120,
                          hud_str(HUD_T_AGES_QUIT_CONF), AG_ROSA, 1);
        texto_centrado_em(fb, w, h, PAUSA_PANEL_X, PAUSA_PANEL_W,
                          PAUSA_PANEL_Y + 132,
                          hud_str(HUD_T_AGES_YES_NO), AG_PRETO, 1);
    } else {
        texto_centrado_em(fb, w, h, PAUSA_PANEL_X, PAUSA_PANEL_W,
                          PAUSA_PANEL_Y + 120,
                          hud_str(HUD_T_AGES_START_SEL), AG_ROXO_ESC, 1);
        texto_centrado_em(fb, w, h, PAUSA_PANEL_X, PAUSA_PANEL_W,
                          PAUSA_PANEL_Y + 132,
                          hud_str(HUD_T_AGES_NO_SAVE), AG_ROXO_ESC, 1);
    }
}

/* --- Render principal ----------------------------------------------------- */

void hud_ages_render(uint16_t* fb, int w, int h,
                     const hud_itens_state_t* st)
{
    if (!fb || !st) return;
    if (st->ages_pausa) {
        desenha_pausa(fb, w, h, st);
        return;
    }

    moldura(fb, w, h);
    hud_fill_rect(fb, w, h, BORDA_W, BORDA_W, w - 2 * BORDA_W,
                  h - 2 * BORDA_W, AG_BRANCO);
    desenha_topo(fb, w, h, st);

    if (st->ages_cfg && st->ages_tela == HUD_AGES_GEAR) {
        desenha_cfg(fb, w, h, st);
    } else {
        switch (st->ages_tela) {
        case HUD_AGES_ITENS:
            desenha_itens(fb, w, h, st);
            break;
        case HUD_AGES_ANEIS:
            desenha_aneis(fb, w, h, st);
            break;
        case HUD_AGES_GEAR:
            desenha_gear(fb, w, h, st);
            break;
        case HUD_AGES_MAPA:
            desenha_mapa(fb, w, h, st);
            break;
        case HUD_AGES_CAMPO:
        default:
            desenha_campo(fb, w, h, st);
            break;
        }
    }
    desenha_barra(fb, w, h, st);
}

/* --- Hit test ------------------------------------------------------------- */

static int dentro(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static hud_ages_alvo_t hit_itens(const hud_itens_state_t* st, int x, int y,
                                 int* indice)
{
    if (dentro(x, y, CARTAO_X, CARTAO_X_Y, CARTAO_W, CARTAO_H)) {
        if (indice) *indice = 0;
        return HUD_AGES_ALVO_X;
    }
    if (dentro(x, y, CARTAO_X, CARTAO_Y_Y, CARTAO_W, CARTAO_H)) {
        if (indice) *indice = 0;
        return HUD_AGES_ALVO_Y;
    }
    for (int i = 0; i < 16; ++i) {
        const int cx = GRADE_X + (i % GRADE_COLS) * CEL_W;
        const int cy = GRADE_Y + (i / GRADE_COLS) * CEL_H;
        if (dentro(x, y, cx, cy, CEL_W, CEL_H)) {
            if (indice) *indice = i;
            return HUD_AGES_ALVO_SLOT;
        }
    }
    (void)st;
    return HUD_AGES_ALVO_NENHUM;
}

static hud_ages_alvo_t hit_cfg(int x, int y, int* indice)
{
    static const int rows[3] = { CFG_ROW0, CFG_ROW1, CFG_ROW2 };

    for (int i = 0; i < 3; ++i) {
        const int ry = rows[i];

        if (dentro(x, y, CFG_BTN0_X, ry, CFG_BTN_W, CFG_BTN_H)) {
            if (indice) *indice = 0;
            if (i == 0) return HUD_AGES_ALVO_CFG_LANG;
            if (i == 1) return HUD_AGES_ALVO_CFG_AUDIO;
            return HUD_AGES_ALVO_CFG_PAN;
        }
        if (dentro(x, y, CFG_BTN1_X, ry, CFG_BTN_W, CFG_BTN_H)) {
            if (indice) *indice = 1;
            if (i == 0) return HUD_AGES_ALVO_CFG_LANG;
            if (i == 1) return HUD_AGES_ALVO_CFG_AUDIO;
            return HUD_AGES_ALVO_CFG_PAN;
        }
    }
    return HUD_AGES_ALVO_NENHUM;
}

static hud_ages_alvo_t hit_aneis(const hud_itens_state_t* st, int x, int y,
                                 int* indice)
{
    int ids[64];
    int n, sel, pagina, paginas;

    for (int i = 0; i < 5; ++i) {
        const int x0 = CAIXA_SLOT_X + i * CAIXA_SLOT_PASSO;
        if (dentro(x, y, x0, CAIXA_SLOT_Y, CAIXA_SLOT_W, CAIXA_SLOT_H)) {
            if (indice) *indice = i;
            return HUD_AGES_ALVO_ANEL_CAIXA;
        }
    }

    n = monta_lista_aneis(st, ids);
    sel = st->ages_anel_sel;
    if (sel < 0) sel = 0;
    if (n > 0 && sel >= n) sel = n - 1;
    if (n == 0) sel = 0;
    paginas = (n + LISTA_POR_PAG - 1) / LISTA_POR_PAG;
    if (paginas < 1) paginas = 1;
    pagina = sel / LISTA_POR_PAG;
    if (pagina >= paginas) pagina = paginas - 1;

    for (int k = 0; k < LISTA_POR_PAG; ++k) {
        const int idx = pagina * LISTA_POR_PAG + k;
        const int col = k % LISTA_COLS;
        const int row = k / LISTA_COLS;
        if (idx >= n) break;
        if (dentro(x, y, LISTA_X + col * LISTA_CEL_W,
                   LISTA_Y + row * LISTA_CEL_H, LISTA_CEL_W, LISTA_CEL_H)) {
            if (indice) *indice = idx;
            return HUD_AGES_ALVO_ANEL;
        }
    }

    if (dentro(x, y, ANEIS_PG_X, ANEIS_PG_Y0, ANEIS_PG_W, ANEIS_PG_H) &&
        pagina > 0)
        return HUD_AGES_ALVO_PAG_ANT;
    if (dentro(x, y, ANEIS_PG_X, ANEIS_PG_Y0 + 24, ANEIS_PG_W, ANEIS_PG_H) &&
        pagina + 1 < paginas)
        return HUD_AGES_ALVO_PAG_PROX;
    if (dentro(x, y, ANEIS_SEM_X, ANEIS_SEM_Y, ANEIS_SEM_W, ANEIS_SEM_H))
        return HUD_AGES_ALVO_SEM_ANEL;
    return HUD_AGES_ALVO_NENHUM;
}

hud_ages_alvo_t hud_ages_hit(const hud_itens_state_t* st, int x, int y,
                             int* indice)
{
    if (!st) return HUD_AGES_ALVO_NENHUM;
    if (indice) *indice = -1;

    if (st->ages_pausa) {
        if (dentro(x, y, PAUSA_BTN_X, PAUSA_CONT_Y, PAUSA_BTN_W, PAUSA_BTN_H))
            return HUD_AGES_ALVO_PAUSA_CONT;
        if (dentro(x, y, PAUSA_BTN_X, PAUSA_SAIR_Y, PAUSA_BTN_W, PAUSA_BTN_H))
            return HUD_AGES_ALVO_PAUSA_SAIR;
        return HUD_AGES_ALVO_NENHUM;
    }

    /* A configuracao so existe dentro de GEAR; qualquer outro estado com ela
     * ligada e tratado como inerte, sem alvos fantasmas. */
    if (st->ages_cfg && st->ages_tela != HUD_AGES_GEAR)
        return HUD_AGES_ALVO_NENHUM;

    /* Faixa de cima: cada tela tem seus botoes. CLOSE fecha a tela atual;
     * na configuracao, CONFIG continua alternando e CLOSE volta ao GEAR. */
    if (y >= TOPO_Y && y < TOPO_Y + TOPO_H) {
        if (st->ages_cfg && st->ages_tela == HUD_AGES_GEAR) {
            if (dentro(x, y, CFG_BOTAO_X, TOPO_BOTAO_Y, CFG_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_CFG;
            if (dentro(x, y, FECHAR_BOTAO_X, TOPO_BOTAO_Y, FECHAR_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_FECHAR;
            return HUD_AGES_ALVO_NENHUM;
        }
        switch (st->ages_tela) {
        case HUD_AGES_CAMPO:
            if (dentro(x, y, INFO_BOTAO_X, TOPO_BOTAO_Y, INFO_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_MAPA;
            break;
        case HUD_AGES_MAPA:
            if (dentro(x, y, FECHAR_BOTAO_X, TOPO_BOTAO_Y, FECHAR_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_FECHAR;
            break;
        case HUD_AGES_ITENS:
            if (dentro(x, y, RINGS_BOTAO_X, TOPO_BOTAO_Y, RINGS_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_SUBPAGINA;
            if (dentro(x, y, FECHAR_BOTAO_X, TOPO_BOTAO_Y, FECHAR_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_FECHAR;
            break;
        case HUD_AGES_ANEIS:
            if (dentro(x, y, RINGS_BOTAO_X, TOPO_BOTAO_Y, RINGS_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_SUBPAGINA;
            if (dentro(x, y, FECHAR_BOTAO_X, TOPO_BOTAO_Y, FECHAR_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_FECHAR;
            break;
        case HUD_AGES_GEAR:
            if (dentro(x, y, CFG_BOTAO_X, TOPO_BOTAO_Y, CFG_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_CFG;
            if (dentro(x, y, FECHAR_BOTAO_X, TOPO_BOTAO_Y, FECHAR_BOTAO_W,
                       TOPO_BOTAO_H))
                return HUD_AGES_ALVO_FECHAR;
            break;
        default:
            break;
        }
        return HUD_AGES_ALVO_NENHUM;
    }

    /* Com a configuracao aberta, so as linhas dela respondem; rodape e
     * conteudo ficam inertes. */
    if (st->ages_cfg) {
        if (st->ages_tela != HUD_AGES_GEAR) return HUD_AGES_ALVO_NENHUM;
        if (y >= CONTEUDO_Y && y < CONTEUDO_FIM)
            return hit_cfg(x, y, indice);
        return HUD_AGES_ALVO_NENHUM;
    }

    if (y >= BARRA_Y && y < BARRA_FIM) {
        if (dentro(x, y, ABA_GEAR_X, ABA_Y, ABA_W, ABA_H))
            return HUD_AGES_ALVO_ABA_GEAR;
        if (dentro(x, y, ABA_ITENS_X, ABA_Y, ABA_W, ABA_H))
            return HUD_AGES_ALVO_ABA_ITENS;
        return HUD_AGES_ALVO_NENHUM;
    }

    switch (st->ages_tela) {
    case HUD_AGES_CAMPO:
        if (dentro(x, y, CAMPO_PAINEL_X, CAMPO_PAINEL_Y, CAMPO_PAINEL_W,
                   CAMPO_PAINEL_H))
            return HUD_AGES_ALVO_MAPA;
        if (dentro(x, y, CAMPO_CARTAO_X, CAMPO_CARTAO_Y, CAMPO_CARTAO_W,
                   2 * CAMPO_CARTAO_PASSO + CAMPO_CARTAO_H))
            return HUD_AGES_ALVO_CAMPO_ITENS;
        return HUD_AGES_ALVO_NENHUM;
    case HUD_AGES_ITENS:
        return hit_itens(st, x, y, indice);
    case HUD_AGES_ANEIS:
        return hit_aneis(st, x, y, indice);
    case HUD_AGES_GEAR:
        /* GEAR e somente leitura: o conteudo nao tem alvos de toque. */
        return HUD_AGES_ALVO_NENHUM;
    default:
        return HUD_AGES_ALVO_NENHUM;
    }
}
