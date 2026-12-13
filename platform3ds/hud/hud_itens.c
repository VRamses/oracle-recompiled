/*
 * hud_itens.c - desenho das tres abas da tela de baixo (ITENS, MAPA, SALVAR).
 *
 * Nada aqui le RAM do jogo nem usa libctru: entra um framebuffer linear
 * RGB565 de 320x240 e o hud_itens_state_t que o platform_3ds.c preencheu.
 * O mesmo arquivo roda no PC (hud_itens_preview.c) e no New 2DS XL.
 *
 * O desenho segue o menu do proprio jogo e a tela de baixo do Zelda Oracle do
 * Virtual Console: contadores no topo, cartoes claros com o icone do item no
 * meio e a barra de abas no rodape. Cada celula e um cartao creme com o icone
 * 16x16 do jogo dobrado em 32x32 (o dobro, sem borrar, porque 2x de 16 da
 * exatamente 32 pixels); o nome do item aparece na linha de status embaixo,
 * so do que esta selecionado, em vez de texto em toda celula.
 *
 * Layout (320x240, 0,0 no canto superior esquerdo):
 *
 *   y   0.. 21  topo: coracoes, gemas, aneis, FPS e quadros perdidos do audio
 *   y  24..190  conteudo da aba
 *   y 194..206  status do item selecionado (esquerda) e toque cru (direita)
 *   y 208..237  barra de abas: ITENS / MAPA / SALVAR
 *
 * Aba ITENS: grade 4x4 de cartoes 60x40 (os 16 slots de wInventoryStorage) e
 * dois circulos de 44 px a direita, os botoes A e B com o item equipado.
 * Aba MAPA: grade 8x8 (dungeon) ou janela 7x7 (overworld) mais a coluna de
 * texto a direita.
 * Aba SALVAR: estado do SRAM e o cartao grande de gravar no cartao SD.
 *
 * Os icones vem de hud_item_icons.c, gerado a partir da desmontagem do jogo
 * por tools/extrai-icones.mjs. Enquanto esse arquivo nao existe (ou para um
 * id sem icone), a celula cai no nome em texto: o layout nao depende dele.
 */

#include "hud_itens.h"

#include <stdio.h>
#include <string.h>

#include "hud_i18n.h"
#include "hud_item_names.h"
#include "hud_ring_names.h"

#if defined(__has_include)
#  if __has_include("hud_item_icons.h")
#    include "hud_item_icons.h"
#    define HUD_TEM_ICONES 1
#  endif
#endif
#ifndef HUD_TEM_ICONES
#  define HUD_TEM_ICONES 0
#endif

/* --- Cores do menu -------------------------------------------------------
 * O RGB888 de origem esta no comentario. Sao mais claras que as do hud.c
 * porque aqui o fundo dos cartoes e creme, como no jogo. */
#define COR_CARTAO       0xFF58u  /* (248,232,196) creme, igual a cor 0 dos icones */
#define COR_CARTAO_BORDA 0x7B08u  /* (120, 96, 64) borda do cartao                */
#define COR_ESCURO       0x2903u  /* ( 40, 32, 24) texto em cima do cartao        */

/* --- Utilidades de texto ------------------------------------------------- */

/* Copia ate n caracteres para dst, em maiuscula, trocando o que a fonte 8x8
 * embutida nao tem (parenteses, ponto, acento) por espaco. A fonte do hud.c
 * so conhece 0-9 A-Z espaco dois-pontos hifen barra. */
static void texto_normaliza(char* dst, int n, const char* src)
{
    int i = 0;

    if (n <= 0) return;
    for (; src && *src && i < n - 1; ++src) {
        char c = *src;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (c == '_') c = ' ';
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              c == ' ' || c == ':' || c == '-' || c == '/'))
            c = ' ';
        dst[i++] = c;
    }
    dst[i] = '\0';
}

static void texto(uint16_t* fb, int w, int h, int x, int y, const char* s,
                  uint16_t cor)
{
    hud_text(fb, w, h, x, y, s, cor, 1);
}

/* Centraliza dentro de uma caixa (x, largura), nao na tela inteira: e o que
 * faz cada rotulo de aba cair dentro da sua aba. */
static void texto_centrado_em(uint16_t* fb, int w, int h, int x, int largura,
                              int y, const char* s, uint16_t cor, int escala)
{
    int tinta = hud_text_width(s, escala);

    hud_text(fb, w, h, x + (largura - tinta) / 2, y, s, cor, escala);
}

static void texto_centrado(uint16_t* fb, int w, int h, int y, const char* s,
                           uint16_t cor, int escala)
{
    texto_centrado_em(fb, w, h, 0, w, y, s, cor, escala);
}

/* Nome do item cortado em `largura` caracteres, pronto para caber na celula. */
static const char* nome_curto(char* dst, int tam, int id)
{
    texto_normaliza(dst, tam, hud_item_nome(id));
    return dst;
}

/* --- Primativas de desenho do menu --------------------------------------- */

static int raiz_int(int v)
{
    int r = 0;

    if (v <= 0) return 0;
    while ((r + 1) * (r + 1) <= v) ++r;
    return r;
}

static void circulo_cheio(uint16_t* fb, int w, int h, int cx, int cy, int r,
                          uint16_t cor)
{
    if (r <= 0) return;
    for (int dy = -r; dy <= r; ++dy) {
        const int largura = raiz_int(r * r - dy * dy);
        hud_fill_rect(fb, w, h, cx - largura, cy + dy, largura * 2 + 1, 1, cor);
    }
}

static void circulo_borda(uint16_t* fb, int w, int h, int cx, int cy, int r,
                          int t, uint16_t cor)
{
    for (int dy = -r; dy <= r; ++dy) {
        const int fora = raiz_int(r * r - dy * dy);
        const int dentro = raiz_int((r - t) * (r - t) - dy * dy);
        if (dentro <= 0) {
            hud_fill_rect(fb, w, h, cx - fora, cy + dy, fora * 2 + 1, 1, cor);
        } else {
            hud_fill_rect(fb, w, h, cx - fora, cy + dy, fora - dentro, 1, cor);
            hud_fill_rect(fb, w, h, cx + dentro + 1, cy + dy, fora - dentro, 1, cor);
        }
    }
}

/* Caixa com os cantos de cima arredondados: corpo reto mais o arco do topo,
 * linha por linha. E o formato das abas no rodape e do cartao de gravar. */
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

/* Coracao de 8x7 da linha de vida: duas cabecas em cima, bico embaixo. */
static void coracao(uint16_t* fb, int w, int h, int x, int y, uint16_t cor)
{
    static const unsigned char forma[7] = {
        0x66, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C, 0x18
    };

    for (int r = 0; r < 7; ++r)
        for (int c = 0; c < 8; ++c)
            if (forma[r] & (0x80 >> c))
                hud_fill_rect(fb, w, h, x + c, y + r, 1, 1, cor);
}

/* --- Icones dos itens ---------------------------------------------------- */

/* Icone do id, com recurso ao jogo irmao.
 *
 * As tabelas geradas tem 47 ids sem icone no Ages e 55 no Seasons, porque o
 * extrator nao achou o ponteiro de graficos daquele item no desmonte daquele
 * jogo. Onze desses buracos do Seasons existem no Ages (entre eles o 0x11, a
 * harpa, que ele equipa o jogo inteiro) e tres do Ages existem no Seasons
 * (0x08, 0x13, 0x47). Os dois jogos sao o mesmo motor e o mesmo conjunto de
 * desenho para os itens comuns, entao o buraco e falha de extracao, nao
 * ausencia de arte: usar o icone do jogo irmao mostra o item de verdade, e o
 * cartao com o nome escrito fica so para os 44 ids que nao tem arte em jogo
 * nenhum (ids internos como 0x30 a 0x40, que nao entram na grade).
 *
 * `origem` devolve de qual tabela o icone veio: o indice de paleta e do jogo
 * que desenhou a arte, nao do jogo que esta rodando. */
static const hud_icone_t* icone_com_irmao(int jogo, int id, int* origem)
{
#if HUD_TEM_ICONES
    const hud_icone_t* ic;

    if (origem) *origem = jogo;
    if (jogo != 0 && jogo != 1) return 0;

    ic = hud_item_icone(jogo, id);
    if (ic && ic->pal < HUD_ICONE_PALETAS) return ic;

    ic = hud_item_icone(1 - jogo, id);
    if (ic && ic->pal < HUD_ICONE_PALETAS) {
        if (origem) *origem = 1 - jogo;
        return ic;
    }
    return 0;
#else
    (void)jogo; (void)id;
    if (origem) *origem = jogo;
    return 0;
#endif
}

static int tem_icone(int jogo, int id)
{
    return icone_com_irmao(jogo, id, 0) != 0;
}

/* Desenha o icone 16x16 do id, dobrado `escala` vezes. A cor 0 da paleta e o
 * fundo do icone no jogo (branco), entao fica transparente e mostra o cartao
 * creme atras, que e exatamente o que o jogo faz com o fundo claro da celula. */
static void icone_item(uint16_t* fb, int w, int h, int x, int y, int jogo,
                       int id, int escala)
{
#if HUD_TEM_ICONES
    int origem = jogo;
    const hud_icone_t* ic = icone_com_irmao(jogo, id, &origem);

    if (ic) {
        const unsigned short (*pal)[4] =
            (origem == 1) ? hud_icone_paletas_seasons : hud_icone_paletas_ages;

        for (int py = 0; py < HUD_ICONE_LADO; ++py) {
            for (int px = 0; px < HUD_ICONE_LADO; ++px) {
                const int c = ic->pix[py * HUD_ICONE_LADO + px];
                if (c <= 0 || c > 3) continue;
                hud_fill_rect(fb, w, h, x + px * escala, y + py * escala,
                              escala, escala, pal[ic->pal][c]);
            }
        }
        return;
    }
#else
    (void)jogo; (void)id;
    /* Sem o arquivo de icones (preview antes de gera-los): xadrez no lugar,
     * para conferir o encaixe dos cartoes sem inventar desenho. */
    for (int py = 0; py < 16; ++py)
        for (int px = 0; px < 16; ++px)
            if (((px >> 2) + (py >> 2)) & 1)
                hud_fill_rect(fb, w, h, x + px * escala, y + py * escala,
                              escala, escala, HUD_COL_BORDER);
#endif
}

/* --- Topo: contadores ---------------------------------------------------- */

/* Distancia entre os quatro contadores da faixa de cima. */
#define HUD_TOPO_GAP 6

/* 1 quando o texto ainda cabe na faixa, com a margem direita de 6 px. */
static int cabe_no_topo(int x, const char* s, int w)
{
    return x + hud_text_width(s, 1) <= w - 6;
}

static void desenha_topo(uint16_t* fb, int w, int h,
                         const hud_itens_state_t* st)
{
    const hud_state_t* hs = st->hud;
    char buf[24];
    int x = 6;

    hud_fill_rect(fb, w, h, 0, 0, w, HUD_TOPO_H, HUD_COL_BG);

    if (hs->hearts_max > 0 && hs->hearts_max <= 10) {
        for (int i = 0; i < hs->hearts_max; ++i)
            coracao(fb, w, h, x + i * 9, 7,
                    i < hs->hearts_current ? HUD_COL_HEART_FULL
                                           : HUD_COL_HEART_EMPTY);
        x += hs->hearts_max * 9 + HUD_TOPO_GAP;
    } else {
        /* Estado ainda nao lido: -1 quer dizer "nao sei", e mostrar "-1/-1"
         * na tela parecia defeito. Traco duplo diz a mesma coisa sem parecer
         * numero. Acontece na introducao do jogo, antes de o WRAM carregar. */
        if (hs->hearts_max >= 0)
            snprintf(buf, sizeof(buf), hud_str(HUD_T_HEARTS),
                     hs->hearts_current, hs->hearts_max);
        else
            snprintf(buf, sizeof(buf), hud_str(HUD_T_HEARTS_NONE));
        texto(fb, w, h, x, 7, buf, HUD_COL_HEART_FULL);
        x += hud_text_width(buf, 1) + HUD_TOPO_GAP;
    }

    /* Rupees: o campo hs->rupees vem de wRupees (BCD) e o HUD do GBC mostra
     * esses mesmos digitos ao lado do icone de rupee. "GEMAS" era nome errado:
     * as Essencias/joias sao outra variavel e nao aparecem nesse contador. */
    if (hs->rupees >= 0)
        snprintf(buf, sizeof(buf), hud_str(HUD_T_RUPEES), hs->rupees);
    else
        snprintf(buf, sizeof(buf), hud_str(HUD_T_RUPEES_UNREAD));
    if (cabe_no_topo(x, buf, w)) {
        texto(fb, w, h, x, 7, buf, HUD_COL_RUPEE);
        x += hud_text_width(buf, 1) + HUD_TOPO_GAP;
    }

    /* Anel: "ANEIS" no plural porque o numero e a quantidade de aneis que ele
     * tem, nao o anel equipado (esse aparece pelo nome na faixa de baixo do
     * MAPA). O x vem do contador anterior, e nao de uma posicao fixa: com o
     * texto maior do portugues, a posicao fixa encostava o numero de gemas no
     * de aneis e os dois numeros saiam colados na tela. */
    if (hs->ring_count >= 0)
        snprintf(buf, sizeof(buf), hud_str(HUD_T_RINGS), hs->ring_count);
    else
        snprintf(buf, sizeof(buf), hud_str(HUD_T_RINGS_UNREAD));
    if (cabe_no_topo(x, buf, w)) {
        texto(fb, w, h, x, 7, buf, HUD_COL_RING);
        x += hud_text_width(buf, 1) + HUD_TOPO_GAP;
    }

    /* Mesmo rotulo que o hud.c usa na tela de status, para as duas telas
     * falarem a mesma lingua. fps < 0 = sem telemetria, nao desenha nada.
     * Buffer de audio descartado pinta o texto de vermelho: o numero exato
     * esta na linha perf: do log, aqui o que importa e o aviso. */
    if (hs->fps >= 0) {
        snprintf(buf, sizeof(buf), hud_str(HUD_T_FPS), hs->fps);
        if (cabe_no_topo(x, buf, w))
            texto(fb, w, h, x, 7, buf,
                  hs->audio_dropped > 0 ? HUD_COL_HEART_FULL : HUD_COL_TEXT_DIM);
    }

    hud_fill_rect(fb, w, h, 0, HUD_TOPO_H, w, 1, HUD_COL_BORDER);
}

/* --- Rodape: barra de abas ----------------------------------------------- */

/* Id de texto de cada aba, na mesma ordem da barra; o texto sai do hud_i18n
 * para a barra inteira trocar de idioma junto com o resto da tela. */
static const int hud_abas_ids[HUD_ABA_TOTAL] = {
    HUD_T_TAB_ITEMS, HUD_T_TAB_MAP, HUD_T_TAB_SAVE, HUD_T_TAB_CONFIG,
};

static int aba_x(int aba) { return HUD_ABA_X0 + aba * HUD_ABA_PASSO; }

static void desenha_barra(uint16_t* fb, int w, int h,
                          const hud_itens_state_t* st)
{
    for (int a = 0; a < HUD_ABA_TOTAL; ++a) {
        const int ativa = (a == st->aba);
        const int x = aba_x(a);
        const int y = HUD_ABA_Y + (ativa ? 0 : 3);
        const int ch = HUD_ABA_H - (ativa ? 0 : 3);

        caixa_arredondada(fb, w, h, x, y, HUD_ABA_LARG, ch, 6,
                          ativa ? COR_CARTAO : HUD_COL_PANEL);
        hud_stroke_rect(fb, w, h, x, y, HUD_ABA_LARG, ch, 1,
                        ativa ? HUD_COL_RUPEE : HUD_COL_BORDER);
        if (ativa)
            hud_fill_rect(fb, w, h, x + 8, y + 1, HUD_ABA_LARG - 16, 2,
                          HUD_COL_RUPEE);
        texto_centrado_em(fb, w, h, x, HUD_ABA_LARG, y + (ch - 8) / 2,
                          hud_str(hud_abas_ids[a]),
                          ativa ? COR_ESCURO : HUD_COL_TEXT_DIM, 1);
    }
}

/* --- Linha de status ----------------------------------------------------- */

static void desenha_status(uint16_t* fb, int w, int h,
                           const hud_itens_state_t* st)
{
    char esq[24], dir[24];
    uint16_t cor = HUD_COL_TEXT_DIM;

    hud_fill_rect(fb, w, h, 0, HUD_STATUS_Y - 1, w, 1, HUD_COL_BORDER);

    if (st->hud->status[0]) {
        snprintf(esq, sizeof(esq), "%s", st->hud->status);
        cor = HUD_COL_RUPEE;
    } else if (st->aba == HUD_ABA_ITENS) {
        const int id = (st->selecionado >= 0 && st->slot_valido)
                           ? st->slot[st->selecionado] : 0;
        if (st->selecionado < 0) {
            snprintf(esq, sizeof(esq), hud_str(HUD_T_PICK_ITEM));
        } else if (!id) {
            snprintf(esq, sizeof(esq), hud_str(HUD_T_SLOT_EMPTY), st->selecionado);
        } else {
            char nome[24];
            snprintf(esq, sizeof(esq), "%s",
                     nome_curto(nome, (int)sizeof(nome), id));
            cor = HUD_COL_TEXT;
        }
    } else if (st->aba == HUD_ABA_MAPA) {
        snprintf(esq, sizeof(esq), hud_str(HUD_T_LR_CHANGES));
    } else if (st->aba == HUD_ABA_CONFIG) {
        snprintf(esq, sizeof(esq), hud_str(HUD_T_CFG_TAP_LANG));
    } else {
        snprintf(esq, sizeof(esq), hud_str(HUD_T_TAP_SAVE));
    }
    esq[20] = '\0';
    texto(fb, w, h, 6, HUD_STATUS_Y + 2, esq, cor);

    if (st->toque_contagem == 0)
        snprintf(dir, sizeof(dir), hud_str(HUD_T_NO_TOUCH));
    else
        snprintf(dir, sizeof(dir), "T%d %d C%d %d", st->toque_x, st->toque_y,
                 st->cru_max_x, st->cru_max_y);
    dir[18] = '\0';
    texto(fb, w, h, w - 6 - hud_text_width(dir, 1), HUD_STATUS_Y + 2, dir,
          HUD_COL_TEXT_DIM);
}

/* --- Aba ITENS ----------------------------------------------------------- */

static void desenha_celula(uint16_t* fb, int w, int h,
                           const hud_itens_state_t* st, int i)
{
    const int col = i % 4, row = i / 4;
    const int x = HUD_GRADE_X + col * HUD_CELULA_PASSO_X;
    const int y = HUD_GRADE_Y + row * HUD_CELULA_PASSO_Y;
    const int id = st->slot_valido ? st->slot[i] : 0;
    const int sel = (i == st->selecionado);

    hud_fill_rect(fb, w, h, x, y, HUD_CELULA_W, HUD_CELULA_H,
                  id ? COR_CARTAO : HUD_COL_PANEL);

    if (!id) {
        texto_centrado_em(fb, w, h, x, HUD_CELULA_W, y + 16,
                          st->slot_valido ? hud_str(HUD_T_EMPTY) : "----",
                          HUD_COL_TEXT_DIM, 1);
    } else if (tem_icone(st->jogo, id)) {
        const int lado = 16 * HUD_ICONE_ESCALA;
        icone_item(fb, w, h, x + (HUD_CELULA_W - lado) / 2,
                   y + (HUD_CELULA_H - lado) / 2, st->jogo, id,
                   HUD_ICONE_ESCALA);
    } else {
        /* id sem icone: nome curto no meio do cartao, em duas linhas de 6 */
        char nome[14], l1[8], l2[8];
        int n;

        nome_curto(nome, (int)sizeof(nome), id);
        n = (int)strlen(nome);
        if (n > 6) {
            memcpy(l1, nome, 6);
            l1[6] = '\0';
            snprintf(l2, sizeof(l2), "%s", nome + 6);
            texto_centrado_em(fb, w, h, x, HUD_CELULA_W, y + 10, l1, COR_ESCURO, 1);
            texto_centrado_em(fb, w, h, x, HUD_CELULA_W, y + 22, l2, COR_ESCURO, 1);
        } else {
            texto_centrado_em(fb, w, h, x, HUD_CELULA_W, y + 16, nome, COR_ESCURO, 1);
        }
    }

    /* Ponto dourado no canto: este item esta equipado no A ou no B. */
    if (id && (id == st->item_a || id == st->item_b))
        hud_fill_rect(fb, w, h, x + HUD_CELULA_W - 9, y + 4, 6, 6,
                      HUD_COL_RUPEE);

    hud_stroke_rect(fb, w, h, x, y, HUD_CELULA_W, HUD_CELULA_H, sel ? 2 : 1,
                    sel ? HUD_COL_MAP_NOW : COR_CARTAO_BORDA);
}

static void desenha_botao_ab(uint16_t* fb, int w, int h,
                             const hud_itens_state_t* st, int y,
                             const char* letra, int id)
{
    const int cx = HUD_ALVO_X + HUD_ALVO_LADO / 2;
    const int cy = y + HUD_ALVO_LADO / 2;
    const int r = HUD_ALVO_LADO / 2;

    circulo_cheio(fb, w, h, cx, cy, r, COR_CARTAO);
    circulo_borda(fb, w, h, cx, cy, r, 2, HUD_COL_BORDER);

    if (id && tem_icone(st->jogo, id)) {
        const int lado = 16 * 2;
        icone_item(fb, w, h, cx - lado / 2, cy - lado / 2, st->jogo, id, 2);
    } else if (id) {
        /* id sem icone: cabe 5 caracteres dentro do circulo de 44 px */
        char nome[6];
        nome_curto(nome, (int)sizeof(nome), id);
        texto_centrado_em(fb, w, h, cx - r, r * 2, cy - 4, nome, COR_ESCURO, 1);
    } else {
        texto_centrado_em(fb, w, h, cx - r, r * 2, cy - 4, hud_str(HUD_T_EMPTY),
                          COR_CARTAO_BORDA, 1);
    }

    /* Letra do botao num selo no canto de baixo do circulo. */
    circulo_cheio(fb, w, h, cx + r - 6, cy + r - 6, 9, HUD_COL_BG);
    circulo_cheio(fb, w, h, cx + r - 6, cy + r - 6, 8, HUD_COL_RUPEE);
    texto_centrado_em(fb, w, h, cx + r - 14, 16, cy + r - 10, letra, COR_ESCURO, 1);
}

static void desenha_aba_itens(uint16_t* fb, int w, int h,
                              const hud_itens_state_t* st)
{
    for (int i = 0; i < HUD_ITENS_SLOTS; ++i)
        desenha_celula(fb, w, h, st, i);

    desenha_botao_ab(fb, w, h, st, HUD_ALVO_Y_A, "A", st->item_a);
    desenha_botao_ab(fb, w, h, st, HUD_ALVO_Y_B, "B", st->item_b);

    /* Legenda centrada embaixo do circulo do B, na coluna da direita: em cima
     * da grade ela encostaria na ultima coluna de cartoes. */
    texto_centrado_em(fb, w, h, HUD_ALVO_X, HUD_ALVO_LADO,
                      HUD_ALVO_Y_B + HUD_ALVO_LADO + 6, hud_str(HUD_T_EQUIP),
                      HUD_COL_TEXT_DIM, 1);
}

/* --- Aba MAPA ------------------------------------------------------------ */

static void desenha_legenda(uint16_t* fb, int w, int h, int x, int y)
{
    hud_fill_rect(fb, w, h, x, y, 10, 10, HUD_COL_MAP_ROOM);
    texto(fb, w, h, x + 14, y + 1, hud_str(HUD_T_LEGEND_SEEN), HUD_COL_TEXT_DIM);
    hud_fill_rect(fb, w, h, x, y + 14, 10, 10, HUD_COL_MAP_NOVA);
    hud_stroke_rect(fb, w, h, x, y + 14, 10, 10, 1, HUD_COL_MAP_DIM);
    texto(fb, w, h, x + 14, y + 15, hud_str(HUD_T_LEGEND_NEW), HUD_COL_TEXT_DIM);
    hud_fill_rect(fb, w, h, x, y + 28, 10, 10, HUD_COL_MAP_NOW);
    texto(fb, w, h, x + 14, y + 29, hud_str(HUD_T_LEGEND_YOU), HUD_COL_TEXT_DIM);
}

static void desenha_aba_mapa_dungeon(uint16_t* fb, int w, int h,
                                     const hud_itens_state_t* st)
{
    const hud_map_t* m = &st->hud->map;
    const int ox = 8, oy = 26, passo = 19, lado = 17;
    const int tx = 172;
    char buf[28];
    int vistas = 0, total = 0;

    for (int i = 0; i < 64; ++i) {
        const int cx = ox + (i % 8) * passo;
        const int cy = oy + (i / 8) * passo;

        if (!m->cells[i]) continue;
        ++total;
        if (m->state[i] == 2) {
            hud_fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_NOW);
            ++vistas;
        } else if (m->state[i] == 1) {
            hud_fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_ROOM);
            ++vistas;
        } else {
            hud_fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_NOVA);
            hud_stroke_rect(fb, w, h, cx, cy, lado, lado, 1, HUD_COL_MAP_DIM);
        }
    }

    snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOOR), m->floor_name);
    texto(fb, w, h, tx, oy, buf, HUD_COL_TEXT);
    snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOMS_COUNT), vistas, total);
    texto(fb, w, h, tx, oy + 16, buf, HUD_COL_MAP_ROOM);
    if (m->floor_count == 1)
        snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOORS_ONE));
    else
        snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOORS_MANY), m->floor_count);
    texto(fb, w, h, tx, oy + 32, buf, HUD_COL_TEXT_DIM);
    snprintf(buf, sizeof(buf), hud_str(HUD_T_MAP),
             hud_str(m->has_map_item ? HUD_T_YES : HUD_T_NO));
    texto(fb, w, h, tx, oy + 48, buf,
          m->has_map_item ? HUD_COL_TEXT : HUD_COL_TEXT_DIM);
    snprintf(buf, sizeof(buf), "BNK %d", m->layout_bank);
    texto(fb, w, h, tx, oy + 64, buf, HUD_COL_TEXT_DIM);

    desenha_legenda(fb, w, h, tx, oy + 88);
}

static void desenha_aba_mapa_mundo(uint16_t* fb, int w, int h,
                                   const hud_itens_state_t* st)
{
    const hud_world_t* wm = &st->hud->world;
    const int passo = 19, lado = 17;
    const int ox = 8;
    const int oy = 30;
    const int tx = 172;
    char buf[28];

    for (int i = 0; i < HUD_WORLD_JANELA * HUD_WORLD_JANELA; ++i) {
        const int col = i % HUD_WORLD_JANELA, row = i / HUD_WORLD_JANELA;
        const int cx = ox + col * passo;
        const int cy = oy + row * passo;

        if (wm->state[i] == 2) {
            hud_fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_NOW);
        } else if (wm->state[i] == 1) {
            hud_fill_rect(fb, w, h, cx, cy, lado, lado, HUD_COL_MAP_ROOM);
        }
    }

    /* cruz dourada no centro da janela: a sala atual fica no meio */
    {
        const int centro = (HUD_WORLD_JANELA / 2) * passo;
        hud_stroke_rect(fb, w, h, ox + centro, oy + centro, lado, lado, 1,
                        HUD_COL_RUPEE);
    }

    texto(fb, w, h, tx, oy, wm->era_name, HUD_COL_TEXT);
    snprintf(buf, sizeof(buf), hud_str(HUD_T_COL_ROW), wm->x, wm->y);
    texto(fb, w, h, tx, oy + 16, buf, HUD_COL_TEXT_DIM);
    snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOMS_SEEN), wm->visited_total);
    texto(fb, w, h, tx, oy + 32, buf, HUD_COL_MAP_ROOM);
    snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOM), wm->room_id);
    texto(fb, w, h, tx, oy + 48, buf, HUD_COL_TEXT_DIM);

    desenha_legenda(fb, w, h, tx, oy + 72);
}

/* Anel equipado, por nome: fica na faixa livre abaixo da grade do mapa, que
 * e a unica area da tela de baixo com largura para 15 caracteres. wActiveRing
 * ($C6CB Ages, $C6C5 Seasons) guarda o id 0..63 e $FF quando nao ha anel. */
static void desenha_anel(uint16_t* fb, int w, int h,
                         const hud_itens_state_t* st, int y)
{
    const hud_state_t* hs = st->hud;
    const char* nome;

    if (hs->ring_id >= 0) {
        nome = hud_anel_nome(hs->jogo, hs->ring_id);
        texto(fb, w, h, 10, y, hud_str(HUD_T_RING), HUD_COL_TEXT_DIM);
        texto(fb, w, h, 50, y, nome, HUD_COL_RING);
    } else {
        texto(fb, w, h, 10, y, hud_str(HUD_T_RING), HUD_COL_TEXT_DIM);
        texto(fb, w, h, 50, y, hud_str(HUD_T_NONE), HUD_COL_TEXT_DIM);
    }
}

static void desenha_aba_mapa(uint16_t* fb, int w, int h,
                             const hud_itens_state_t* st)
{
    const hud_state_t* hs = st->hud;
    char buf[28];

    if (hs->dungeon_map && hs->map.valid) {
        desenha_aba_mapa_dungeon(fb, w, h, st);
    } else if (hs->world.valid) {
        desenha_aba_mapa_mundo(fb, w, h, st);
    } else {
        texto_centrado(fb, w, h, 96, hud_str(HUD_T_NO_MAP_HERE),
                       HUD_COL_TEXT_DIM, 1);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOM), hs->room_id);
        texto_centrado(fb, w, h, 114, buf, HUD_COL_TEXT, 1);
    }

    /* Faixa livre: a grade da dungeon termina em y=175 e a do mundo em y=160. */
    desenha_anel(fb, w, h, st, 178);
}

/* --- Aba SALVAR ---------------------------------------------------------- */

static void desenha_aba_salvar(uint16_t* fb, int w, int h,
                               const hud_itens_state_t* st)
{
    static const int notas_ids[4] = {
        HUD_T_SAVE_NOTE_1, HUD_T_SAVE_NOTE_2, HUD_T_SAVE_NOTE_3, HUD_T_SAVE_NOTE_4,
    };
    char buf[36];

    if (st->sram_bytes > 0)
        snprintf(buf, sizeof(buf), hud_str(HUD_T_SRAM_BYTES), st->sram_bytes);
    else
        snprintf(buf, sizeof(buf), hud_str(HUD_T_SRAM_UNKNOWN));
    texto(fb, w, h, 10, 26, buf, HUD_COL_TEXT);

    if (st->save_hora[0])
        snprintf(buf, sizeof(buf), hud_str(HUD_T_LAST_SAVE), st->save_hora);
    else
        snprintf(buf, sizeof(buf), hud_str(HUD_T_LAST_SAVE_NONE));
    texto(fb, w, h, 10, 38, buf,
          st->save_ok ? HUD_COL_MAP_ROOM : HUD_COL_TEXT_DIM);

    snprintf(buf, sizeof(buf), hud_str(HUD_T_SAVED_PENDING), st->save_contagem,
             st->save_pendente ? 1 : 0);
    texto(fb, w, h, 10, 50, buf,
          st->save_pendente ? HUD_COL_RUPEE : HUD_COL_TEXT_DIM);

    caixa_arredondada(fb, w, h, HUD_GRAVAR_X, HUD_GRAVAR_Y, HUD_GRAVAR_W,
                      HUD_GRAVAR_H, 8, COR_CARTAO);
    hud_stroke_rect(fb, w, h, HUD_GRAVAR_X, HUD_GRAVAR_Y, HUD_GRAVAR_W,
                    HUD_GRAVAR_H, 2, HUD_COL_RUPEE);
    texto_centrado_em(fb, w, h, HUD_GRAVAR_X, HUD_GRAVAR_W,
                      HUD_GRAVAR_Y + 12, hud_str(HUD_T_SAVE_NOW), COR_ESCURO, 2);
    texto_centrado_em(fb, w, h, HUD_GRAVAR_X, HUD_GRAVAR_W,
                      HUD_GRAVAR_Y + 38, hud_str(HUD_T_TO_SD_CARD),
                      COR_CARTAO_BORDA, 1);

    for (int i = 0; i < 4; ++i)
        texto_centrado(fb, w, h, HUD_GRAVAR_Y + HUD_GRAVAR_H + 12 + i * 14,
                       hud_str(notas_ids[i]), HUD_COL_TEXT_DIM, 1);
}

/* --- Aba CONFIG ---------------------------------------------------------- */

/* Caixa de um idioma: a do idioma em uso fica cheia, a outra fica vazada. */
static void caixa_idioma(uint16_t* fb, int w, int h, int x, int lang, int atual)
{
    const int ativa = (lang == atual);
    const int y = HUD_CFG_LINHA_Y + (HUD_CFG_LINHA_H - HUD_CFG_CAIXA_H) / 2;

    caixa_arredondada(fb, w, h, x, y, HUD_CFG_CAIXA_W, HUD_CFG_CAIXA_H, 6,
                      ativa ? COR_CARTAO : HUD_COL_PANEL);
    hud_stroke_rect(fb, w, h, x, y, HUD_CFG_CAIXA_W, HUD_CFG_CAIXA_H, 1,
                    ativa ? HUD_COL_RUPEE : HUD_COL_BORDER);
    texto_centrado_em(fb, w, h, x, HUD_CFG_CAIXA_W, y + (HUD_CFG_CAIXA_H - 16) / 2,
                      hud_lang_code(lang), ativa ? COR_ESCURO : HUD_COL_TEXT_DIM, 2);
}

static void desenha_aba_config(uint16_t* fb, int w, int h,
                               const hud_itens_state_t* st)
{
    const int atual = hud_lang_get();

    texto(fb, w, h, 12, HUD_CFG_LINHA_Y + 9, hud_str(HUD_T_CFG_LANGUAGE),
          HUD_COL_TEXT);
    caixa_idioma(fb, w, h, HUD_CFG_EN_X, HUD_LANG_EN, atual);
    caixa_idioma(fb, w, h, HUD_CFG_PT_X, HUD_LANG_PT, atual);

    /* Audio: aqui so aparece o estado; quem troca sao as teclas Y e X, que ja
     * funcionam em qualquer aba. */
    texto(fb, w, h, 12, 78, hud_str(HUD_T_CFG_AUDIO), HUD_COL_TEXT_DIM);
    texto_centrado_em(fb, w, h, HUD_CFG_PT_X, HUD_CFG_CAIXA_W, 78,
                      hud_str(st->audio_qualidade ? HUD_T_CFG_ON : HUD_T_CFG_OFF),
                      st->audio_qualidade ? HUD_COL_MAP_ROOM : HUD_COL_TEXT_DIM,
                      1);

    texto(fb, w, h, 12, 100, hud_str(HUD_T_CFG_PAN), HUD_COL_TEXT_DIM);
    texto_centrado_em(fb, w, h, HUD_CFG_PT_X, HUD_CFG_CAIXA_W, 100,
                      hud_str(st->audio_pan ? HUD_T_CFG_ON : HUD_T_CFG_OFF),
                      st->audio_pan ? HUD_COL_MAP_ROOM : HUD_COL_TEXT_DIM, 1);

    /* Onde o idioma fica gravado, e se a ultima gravacao deu certo. */
    texto(fb, w, h, 12, 132, hud_str(HUD_T_CFG_FILE), HUD_COL_TEXT_DIM);
    if (st->cfg_caminho[0])
        texto(fb, w, h, 12, 144, st->cfg_caminho, HUD_COL_TEXT_DIM);
    if (st->cfg_ok > 0)
        texto(fb, w, h, 12, 160, hud_str(HUD_T_CFG_SAVED), HUD_COL_MAP_ROOM);
    else if (st->cfg_ok == 0)
        texto(fb, w, h, 12, 160, hud_str(HUD_T_CFG_NOT_SAVED), HUD_COL_HEART_FULL);

    /* As teclas de audio valem em qualquer aba; aqui e onde a tela conta isso. */
    texto(fb, w, h, 12, HUD_STATUS_Y - 14, hud_str(HUD_T_CFG_KEYS),
          HUD_COL_TEXT_DIM);
}

/* --- Hit-test ------------------------------------------------------------ */

static int dentro(int x, int y, int bx, int by, int bw, int bh)
{
    return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static int aba_em(int x, int y)
{
    if (y < HUD_ABA_Y) return -1;
    for (int a = 0; a < HUD_ABA_TOTAL; ++a) {
        const int x0 = aba_x(a);
        if (x >= x0 && x < x0 + HUD_ABA_LARG) return a;
    }
    return -1;
}

int hud_itens_slot_em(int x, int y)
{
    for (int i = 0; i < HUD_ITENS_SLOTS; ++i) {
        const int cx = HUD_GRADE_X + (i % 4) * HUD_CELULA_PASSO_X;
        const int cy = HUD_GRADE_Y + (i / 4) * HUD_CELULA_PASSO_Y;
        if (dentro(x, y, cx, cy, HUD_CELULA_W, HUD_CELULA_H)) return i;
    }
    return -1;
}

hud_itens_alvo_t hud_itens_hit(int aba, int x, int y)
{
    hud_itens_alvo_t r;
    int a, s;

    r.tipo = HUD_ALVO_NENHUM;
    r.indice = -1;

    if (x < 0 || y < 0 || x >= 320 || y > HUD_TOQUE_Y_MAX) return r;

    a = aba_em(x, y);
    if (a >= 0) {
        r.tipo = HUD_ALVO_ABA;
        r.indice = a;
        return r;
    }

    if (aba == HUD_ABA_ITENS) {
        s = hud_itens_slot_em(x, y);
        if (s >= 0) {
            r.tipo = HUD_ALVO_SLOT;
            r.indice = s;
        } else if (dentro(x, y, HUD_ALVO_X, HUD_ALVO_Y_A, HUD_ALVO_LADO,
                          HUD_ALVO_LADO)) {
            r.tipo = HUD_ALVO_A;
        } else if (dentro(x, y, HUD_ALVO_X, HUD_ALVO_Y_B, HUD_ALVO_LADO,
                          HUD_ALVO_LADO)) {
            r.tipo = HUD_ALVO_B;
        }
    } else if (aba == HUD_ABA_SALVAR) {
        if (dentro(x, y, HUD_GRAVAR_X, HUD_GRAVAR_Y, HUD_GRAVAR_W,
                   HUD_GRAVAR_H)) {
            r.tipo = HUD_ALVO_GRAVAR;
        }
    } else if (aba == HUD_ABA_CONFIG) {
        /* A linha inteira do idioma e alvo, nao so as duas caixas: dedo em
         * 320x240 erra caixa de 66 px com facilidade. */
        if (dentro(x, y, 140, HUD_CFG_LINHA_Y - 4, 176, HUD_CFG_LINHA_H))
            r.tipo = HUD_ALVO_IDIOMA;
    }
    return r;
}

/* --- Selecao e equipar --------------------------------------------------- */

int hud_itens_move(hud_itens_state_t* st, int dx, int dy)
{
    int col, row;

    if (!st) return -1;
    if (st->selecionado < 0 || st->selecionado >= HUD_ITENS_SLOTS)
        st->selecionado = 0;
    else {
        col = (st->selecionado % 4 + dx + 4) % 4;
        row = (st->selecionado / 4 + dy + 4) % 4;
        st->selecionado = row * 4 + col;
    }
    return st->selecionado;
}

int hud_itens_equipa(hud_itens_state_t* st, int alvo, int* id_escrito)
{
    int id;

    if (id_escrito) *id_escrito = -1;
    if (!st || !st->slot_valido) return 0;
    if (alvo != HUD_ALVO_A && alvo != HUD_ALVO_B) return 0;
    if (st->selecionado < 0 || st->selecionado >= HUD_ITENS_SLOTS) return 0;

    id = st->slot[st->selecionado];
    if (!id) return 0;

    if (id_escrito) *id_escrito = id;
    return 1;
}

void hud_itens_confirma(hud_itens_state_t* st, int alvo, int id)
{
    if (!st) return;
    /* Id 0 e "nenhum item": nao apaga o que ja estava equipado, porque o
     * equipar (hud_itens_equipa) nunca oferece slot vazio. */
    if (id <= 0) return;
    if (alvo == HUD_ALVO_A) st->item_a = (uint8_t)id;
    else if (alvo == HUD_ALVO_B) st->item_b = (uint8_t)id;
}

/* --- Entrada ------------------------------------------------------------- */

void hud_itens_render(uint16_t* fb, int w, int h, const hud_itens_state_t* st)
{
    hud_itens_state_t copia;
    hud_state_t zero_hud;

    if (!fb || !st || w <= 0 || h <= 0) return;

    /* A aba MAPA le um hud_state_t. No primeiro quadro do port ele ainda nao
     * foi lido do WRAM, entao desenha com zeros em vez de derrubar. */
    if (!st->hud) {
        memset(&zero_hud, 0, sizeof(zero_hud));
        zero_hud.ring_id = -1;   /* zero nao e anel: $00 e o Friendship Ring */
        copia = *st;
        copia.hud = &zero_hud;
        st = &copia;
    }

    hud_fill_rect(fb, w, h, 0, 0, w, h, HUD_COL_BG);
    hud_stroke_rect(fb, w, h, 1, 1, w - 2, h - 2, 2, HUD_COL_BORDER);

    desenha_topo(fb, w, h, st);

    switch (st->aba) {
    case HUD_ABA_MAPA:   desenha_aba_mapa(fb, w, h, st); break;
    case HUD_ABA_SALVAR: desenha_aba_salvar(fb, w, h, st); break;
    case HUD_ABA_CONFIG: desenha_aba_config(fb, w, h, st); break;
    case HUD_ABA_ITENS:
    default:             desenha_aba_itens(fb, w, h, st); break;
    }

    desenha_status(fb, w, h, st);
    desenha_barra(fb, w, h, st);
}
