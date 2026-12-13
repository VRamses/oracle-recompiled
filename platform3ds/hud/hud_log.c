/*
 * hud_log.c - painel de diagnostico do boot (ver hud_log.h).
 *
 * Desenha so com as primitivas do hud.c (retangulo e fonte 8x8 embutida), sem
 * libctru, para o mesmo desenho poder ser conferido no PC antes de ir para o
 * aparelho. O texto do log e ASCII puro, que e o que a fonte cobre.
 *
 * A fonte e 8x8 e a tela tem 320 px, entao cabem 39 caracteres por linha; as
 * mensagens do log tem ate 60. Em vez de cortar o fim (que e onde ficam os
 * numeros), a mensagem e quebrada em duas ou tres linhas. Se nao couber tudo,
 * entram as mensagens mais novas: quando o port morre, a ultima e a que diz
 * onde morreu.
 */
#include "hud_log.h"
#include "hud.h"
#include "hud_i18n.h"

#include <stdio.h>
#include <string.h>

#define COL_TITULO  HUD_COL_RUPEE
#define COL_FUNDO   HUD_COL_BG
#define COL_ANTIGA  HUD_COL_TEXT_DIM
#define COL_ULTIMA  HUD_COL_MAP_NOW
#define COL_OK      HUD_COL_MAP_ROOM
#define COL_NAO     HUD_COL_HEART_FULL

#define COLUNAS   39            /* 39 caracteres * 8 px = 312 px em 320 */
#define LINHA_ALT 12

typedef char linha_t[COLUNAS + 1];

/* Copia para `dst` os primeiros `n` bytes de `src`, trocando o que nao for
 * ASCII imprimivel por '?': acento em UTF-8 viraria dois simbolos na fonte. */
static void copia_ascii(char* dst, const char* src, int n)
{
    int i;

    for (i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)src[i];
        dst[i] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    dst[i] = '\0';
}

/* Quebra `s` em linhas de no maximo COLUNAS, cortando em espaco quando da.
 * Devolve quantas linhas gravou (0..max). */
static int quebra(const char* s, linha_t* out, int max)
{
    int n = 0;
    const char* p = s;

    if (!s || max <= 0) return 0;
    while (*p && n < max) {
        const int total = (int)strlen(p);

        if (total <= COLUNAS) {
            copia_ascii(out[n], p, total);
            ++n;
            break;
        }
        int corte = COLUNAS;
        while (corte > 1 && p[corte] != ' ') --corte;
        if (corte <= 1) corte = COLUNAS;   /* palavra maior que a linha */
        copia_ascii(out[n], p, corte);
        ++n;
        p += corte;
        while (*p == ' ') ++p;
    }
    return n;
}

void hud_log_render(uint16_t* fb, int w, int h,
                    const char linhas[][HUD_LOG_TEXTO], int n,
                    int cartao_ok, unsigned ms)
{
    linha_t* tela;
    linha_t  temp[HUD_LOG_LINHAS];
    int      primeira = 0;    /* indice da primeira mensagem que entra */
    int      ocupadas = 0;
    char     buf[24];

    if (!fb || w <= 0 || h <= 0) return;
    if (n < 0) n = 0;
    if (n > HUD_LOG_LINHAS) n = HUD_LOG_LINHAS;
    if (linhas == 0) n = 0;

    /* Fundo opaco: o painel cobre o menu de abas nos primeiros segundos, entao
     * nada de transparencia por cima de dois desenhos diferentes. */
    hud_fill_rect(fb, w, h, 0, 0, w, h, COL_FUNDO);

    hud_text(fb, w, h, 4, 4, hud_str(HUD_T_LOG_TITLE), COL_TITULO, 1);
    snprintf(buf, sizeof(buf), "T %u MS", ms);
    hud_text(fb, w, h, w - 4 - hud_text_width(buf, 1), 4, buf, HUD_COL_TEXT_DIM, 1);

    /* Escolhe do fim para o comeco quantas mensagens cabem, ja quebradas. */
    if (n > 0) {
        static linha_t reserva[HUD_LOG_LINHAS];
        int i;

        tela = reserva;
        for (i = n - 1; i >= 0; --i) {
            const int r = quebra(linhas[i], temp, HUD_LOG_LINHAS);
            if (r == 0) continue;
            if (ocupadas + r > HUD_LOG_LINHAS) break;
            ocupadas += r;
            primeira = i;
        }
        if (ocupadas == 0) {
            /* Nem uma mensagem inteira cabe: entra o comeco da ultima. */
            const int len = (int)strlen(linhas[n - 1]);
            copia_ascii(tela[0], linhas[n - 1], len < COLUNAS ? len : COLUNAS);
            ocupadas = 1;
            primeira = n - 1;
        } else {
            /* Grava so as mensagens selecionadas, na ordem do log. */
            ocupadas = 0;
            for (i = primeira; i < n; ++i) {
                const int r = quebra(linhas[i], temp, HUD_LOG_LINHAS - ocupadas);
                for (int j = 0; j < r; ++j) {
                    memcpy(tela[ocupadas + j], temp[j], sizeof(linha_t));
                }
                ocupadas += r;
            }
        }
    } else {
        tela = 0;
    }

    hud_stroke_rect(fb, w, h, 2, 18, w - 4, ocupadas * LINHA_ALT + 8, 1,
                    HUD_COL_BORDER);

    for (int i = 0; i < ocupadas; ++i)
        hud_text(fb, w, h, 6, 22 + i * LINHA_ALT, tela[i],
                 (i == ocupadas - 1) ? COL_ULTIMA : COL_ANTIGA, 1);

    if (ocupadas == 0)
        hud_text(fb, w, h, 6, 22, hud_str(HUD_T_LOG_EMPTY), COL_NAO, 1);

    {
        const int y_fim = 22 + HUD_LOG_LINHAS * LINHA_ALT + 6;

        if (cartao_ok)
            hud_text(fb, w, h, 4, y_fim, hud_str(HUD_T_LOG_CARD_OK),
                     COL_OK, 1);
        else
            hud_text(fb, w, h, 4, y_fim, hud_str(HUD_T_LOG_CARD_FAIL),
                     COL_NAO, 1);

        /* Rodape: e o que explica por que a tela mudou sozinha.
         * Cabe em 39 caracteres, que e o maximo antes da borda direita. */
        hud_text(fb, w, h, 4, y_fim + 16, hud_str(HUD_T_LOG_GOES_AWAY),
                 HUD_COL_TEXT_DIM, 1);
    }
}
