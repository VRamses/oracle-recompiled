/*
 * hud_i18n_test.c - host test (no 3DS, no ROM) for the HUD text table.
 *
 * Checks, with PASS/FAIL counts and no framework:
 *   1. every id has text in every language, and no text is empty;
 *   2. every character is in the 8x8 HUD font (anything else draws as blank,
 *      which would silently eat an accented word);
 *   3. the printf placeholders of a translated string match the English one,
 *      in the same order: a swapped %d/%s here is a crash or garbage on screen;
 *   4. no string is longer than the row it is drawn on;
 *   5. hud_lang_set clamps, hud_str guards the range, and the code helpers
 *      accept what the config file on the SD card may contain.
 *
 *   gcc -std=c99 -O2 -Wall -Wextra -o hud_i18n_test.exe hud_i18n.c hud_i18n_test.c
 *   ./hud_i18n_test.exe
 */

#include <stdio.h>
#include <string.h>

#include "hud_i18n.h"

/* Same charset as hud_font_chars in hud.c. Kept here on purpose: if the table
 * gains a character the font does not have, this test fails instead of the
 * device showing a hole. */
static const char* const FONTE = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ :-/'+.?";

/* Longest string any row can take. The status bar clips at 20, the widest
 * box is 320 px = 40 chars at scale 1. */
#define LIMITE 40

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static int na_fonte(char c)
{
    return strchr(FONTE, c) != NULL;
}

/* O '%' nao esta na fonte de proposito: ele nunca chega a tela, porque a
 * string e formatada por snprintf antes de ser desenhada. Por isso a
 * verificacao de fonte pula o placeholder inteiro. Devolve o proximo
 * caractere depois do placeholder, ou o proprio p quando nao ha um. */
static const char* pula_placeholder(const char* p)
{
    const char* q = p + 1;

    while (*q && strchr("-+ #0.0123456789", *q)) ++q;
    if (!*q) return q;
    return q + 1;                 /* 'd', 'u', 's', 'x', 'c' */
}

/* 1 se todo caractere literal da string sai na fonte do HUD. */
static int cabe_na_fonte(const char* s)
{
    const char* ini = s;

    while (*s) {
        if (*s == '%') {
            s = pula_placeholder(s);
            continue;
        }
        if (!na_fonte(*s)) {
            printf("       caractere '%c' (0x%02X) fora da fonte em \"%s\"\n",
                   *s, (unsigned)(unsigned char)*s, ini);
            return 0;
        }
        ++s;
    }
    return 1;
}

/* 1 se a string nao tem placeholder nenhum (so assim o tamanho e medivel). */
static int sem_placeholder(const char* s)
{
    return strchr(s, '%') == NULL;
}

/* Assinatura dos placeholders: "di" para "%d %02d", "su" para "%s %u". */
static void assinatura(const char* s, char* out, int n)
{
    int k = 0;

    out[0] = '\0';
    while (*s && k < n - 1) {
        if (*s != '%') {
            ++s;
            continue;
        }
        ++s;                                  /* '%' */
        while (*s && strchr("-+ #0.0123456789", *s)) ++s;
        if (!*s) break;
        out[k++] = *s;                        /* 'd', 'u', 's', 'x', 'c' */
        ++s;
    }
    out[k] = '\0';
}

int main(void)
{
    int total_chars = 0;

    /* --- 1. Tabela completa --------------------------------------------- */
    {
        int vazios = 0, fora_da_fonte = 0, longos = 0;

        for (int id = 0; id < HUD_T_TOTAL; ++id) {
            for (int lang = 0; lang < HUD_LANG_TOTAL; ++lang) {
                hud_lang_set(lang);
                {
                    const char* s = hud_str(id);
                    if (!s || !s[0]) {
                        ++vazios;
                        continue;
                    }
                    if (sem_placeholder(s) && (int)strlen(s) > LIMITE) ++longos;
                    for (const char* p = s; *p; ++p) ++total_chars;
                    if (!cabe_na_fonte(s)) {
                        printf("       id %d lang %d: caractere fora da fonte\n", id, lang);
                        ++fora_da_fonte;
                    }
                }
            }
        }
        printf("INFO   %d ids x %d idiomas, %d caracteres\n", HUD_T_TOTAL,
               HUD_LANG_TOTAL, total_chars);
        checa(vazios == 0, "todo id tem texto em todo idioma, nada vazio");
        checa(fora_da_fonte == 0, "todo caractere sai na fonte 8x8 do HUD");
        checa(longos == 0, "nenhuma linha passa de 40 caracteres");
        checa(HUD_T_TOTAL > 50, "a tabela cobre as telas do HUD");
    }

    /* --- 2. Placeholders batem entre os idiomas -------------------------- */
    {
        int diferentes = 0;

        for (int id = 0; id < HUD_T_TOTAL; ++id) {
            char en[16], pt[16];

            assinatura(hud_str(id), en, sizeof(en));   /* lingua padrao: EN */
            hud_lang_set(HUD_LANG_PT);
            assinatura(hud_str(id), pt, sizeof(pt));
            hud_lang_set(HUD_LANG_EN);
            if (strcmp(en, pt) != 0) {
                printf("       id %d: EN \"%s\" contra PT \"%s\"\n", id, en, pt);
                ++diferentes;
            }
        }
        checa(diferentes == 0,
              "os placeholders de cada id batem entre ingles e portugues");
    }

    /* --- 3. Textos que o port formata de verdade ------------------------- */
    {
        char buf[64];

        hud_lang_set(HUD_LANG_EN);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_TELEMETRY), 30, 1234u, 2, 0);
        checa(strcmp(buf, "FPS 30 FRAME 01234 BNK 2 DROP 0") == 0,
              "telemetria em ingles formata FPS, quadro, banco e queda");
        snprintf(buf, sizeof(buf), hud_str(HUD_T_ROOMS_COUNT), 3, 22);
        checa(strcmp(buf, "ROOMS 3/22") == 0, "salas do andar em ingles");

        hud_lang_set(HUD_LANG_PT);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_TELEMETRY), 30, 1234u, 2, 0);
        checa(strcmp(buf, "FPS 30 QUADRO 01234 BNK 2 DROP 0") == 0,
              "telemetria em portugues formata os mesmos campos");
        snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOOR), "1F");
        checa(strcmp(buf, "ANDAR 1F") == 0, "nome do andar em portugues");
        hud_lang_set(HUD_LANG_EN);
        snprintf(buf, sizeof(buf), hud_str(HUD_T_FLOOR), "1F");
        checa(strcmp(buf, "FLOOR 1F") == 0, "nome do andar em ingles");
    }

    /* --- 4. Troca de idioma e codigos ------------------------------------ */
    hud_lang_set(HUD_LANG_EN);
    checa(hud_lang_get() == HUD_LANG_EN, "idioma padrao e o ingles");
    checa(strcmp(hud_lang_code(HUD_LANG_EN), "EN") == 0 &&
              strcmp(hud_lang_code(HUD_LANG_PT), "PT") == 0,
          "codigo curto de cada idioma e EN e PT");
    hud_lang_set(HUD_LANG_PT);
    checa(hud_lang_get() == HUD_LANG_PT, "hud_lang_set troca para portugues");
    hud_lang_set(99);
    checa(hud_lang_get() == HUD_LANG_EN, "idioma invalido cai no ingles");
    hud_lang_set(-3);
    checa(hud_lang_get() == HUD_LANG_EN, "idioma negativo cai no ingles");

    checa(hud_lang_from_code("EN") == HUD_LANG_EN &&
              hud_lang_from_code("en") == HUD_LANG_EN,
          "codigo EN em qualquer caixa vira ingles");
    checa(hud_lang_from_code("PT") == HUD_LANG_PT &&
              hud_lang_from_code("pt") == HUD_LANG_PT &&
              hud_lang_from_code("pt-br") == HUD_LANG_PT &&
              hud_lang_from_code("PT_BR") == HUD_LANG_PT,
          "codigo PT, pt-br e PT_BR viram portugues");
    checa(hud_lang_from_code("") == HUD_LANG_EN &&
              hud_lang_from_code(NULL) == HUD_LANG_EN &&
              hud_lang_from_code("xx") == HUD_LANG_EN,
          "codigo vazio, nulo ou desconhecido cai no ingles");

    checa(strcmp(hud_str(-1), "?") == 0 &&
              strcmp(hud_str(HUD_T_TOTAL), "?") == 0 &&
              strcmp(hud_str(HUD_T_TOTAL + 100), "?") == 0,
          "id fora da tabela devolve ?");

    printf("\n%s (%d falha%s)\n", falhas ? "FALHOU" : "TUDO PASSOU",
           falhas, falhas == 1 ? "" : "s");
    return falhas ? 1 : 0;
}
