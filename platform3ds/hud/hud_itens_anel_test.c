/*
 * hud_itens_anel_test.c - teste de host (sem 3DS, sem ROM) do nome do anel no HUD.
 *
 * Verifica com contagem de PASS/FALHA, sem depender de framework:
 *   1. a tabela gerada (hud_ring_names.c): 64 nomes por jogo, nada vazio,
 *      id fora da faixa devolve "?";
 *   2. a diferenca real entre os jogos no anel 0x32 (Ages "Dbl. Edged Ring",
 *      Seasons "Dbl. Edge Ring");
 *   3. que TODO caractere dos 128 nomes e desenhavel pela fonte 8x8 do HUD
 *      (o apostrofo e o ponto foram acrescentados por causa dos nomes);
 *   4. que o nome cabe na coluna de texto, sem passar da borda direita;
 *   5. fumaca do render: a linha (134,182) "ANEL <nome>" sai igual ao texto
 *      de referencia, muda com o jogo, e mostra NENHUM quando wActiveRing e
 *      $FF (ring_id = -1).
 *
 *   gcc -std=c99 -O2 -o hud_itens_anel_test.exe hud.c hud_ring_names.c hud_anel_test.c
 *   ./hud_itens_anel_test.exe
 */

#include <stdio.h>
#include <string.h>

#include "hud.h"
#include "hud_i18n.h"
#include "hud_ring_names.h"

#define W 320
#define H 240

/* Posicao da linha do anel, igual a hud.c. */
#define ANEL_Y 182
#define ANEL_ROTULO_X 134
#define ANEL_NOME_X 172

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static uint16_t g_fb[W * H];
static uint16_t g_ref[W * H];

/* Pixels diferentes do fundo (HUD_COL_BG) dentro de um retangulo. */
static int conta_nao_fundo(const uint16_t* fb, int x0, int y0, int x1, int y1)
{
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (fb[y * W + x] != HUD_COL_BG) ++n;
    return n;
}

/* Preenche um framebuffer com o fundo do HUD. */
static void limpa(uint16_t* fb)
{
    for (int i = 0; i < W * H; ++i) fb[i] = HUD_COL_BG;
}

static void estado_base(hud_state_t* st, int jogo, int ring_id)
{
    memset(st, 0, sizeof(*st));
    st->hearts_max = 8;
    st->hearts_current = 6;
    st->rupees = 123;
    st->item_id = 5;
    st->ring_count = 12;
    st->ring_id = ring_id;
    st->jogo = jogo;
    st->room_id = 0x55;
    st->fps = -1;
    strcpy(st->area_name, "AGES GRUPO 1");
    st->map.layout_bank = -1;
    st->map.layout_offset = -1;
    st->world.window_x = -1;
    st->world.window_y = -1;
}

/* Compara a faixa do nome com um texto de referencia desenhado na mesma
 * posicao sobre o mesmo fundo. */
static int faixa_igual_referencia(const char* texto, uint16_t cor)
{
    limpa(g_ref);
    hud_text(g_ref, W, H, ANEL_NOME_X, ANEL_Y, texto, cor, 1);
    for (int y = ANEL_Y; y < ANEL_Y + 8; ++y)
        for (int x = ANEL_NOME_X; x < W - 8; ++x)
            if (g_fb[y * W + x] != g_ref[y * W + x]) return 0;
    return 1;
}

int main(void)
{
    int jogo, id;

    /* 1. Tabela completa nos dois jogos. */
    {
        int vazios = 0, longos = 0, maior = 0;
        for (jogo = 0; jogo < 2; ++jogo) {
            for (id = 0; id < HUD_ANEL_TOTAL; ++id) {
                const char* n = hud_anel_nome(jogo, id);
                if (!n || !n[0]) ++vazios;
                else {
                    const int t = (int)strlen(n);
                    if (t > maior) maior = t;
                    if (t > 15) ++longos;
                }
            }
        }
        printf("INFO   maior nome de anel: %d chars\n", maior);
        checa(vazios == 0, "os 128 nomes (64 por jogo) existem, nenhum vazio");
        checa(longos == 0, "nenhum nome passa de 15 chars");
    }

    /* 2. Nomes conhecidos e a diferenca entre os jogos. */
    checa(strcmp(hud_anel_nome(0, 0x00), "FRIENDSHIP RING") == 0,
          "ages $00 e FRIENDSHIP RING");
    checa(strcmp(hud_anel_nome(1, 0x00), "FRIENDSHIP RING") == 0,
          "seasons $00 e FRIENDSHIP RING");
    checa(strcmp(hud_anel_nome(0, 0x0B), "EXPERT'S RING") == 0,
          "ages $0b e EXPERT'S RING (apostrofo na tabela)");
    checa(strcmp(hud_anel_nome(0, 0x3F), "PROTECTION RING") == 0,
          "ages $3f e PROTECTION RING");
    checa(strcmp(hud_anel_nome(0, 0x32), "DBL. EDGED RING") == 0,
          "ages $32 e DBL. EDGED RING");
    checa(strcmp(hud_anel_nome(1, 0x32), "DBL. EDGE RING") == 0,
          "seasons $32 e DBL. EDGE RING (unica diferenca entre os jogos)");
    checa(strcmp(hud_anel_nome(0, 0x38), "100TH RING") == 0,
          "ages $38 e 100TH RING (nome comecando por digito)");
    checa(strcmp(hud_anel_nome(0, HUD_ANEL_TOTAL), "?") == 0 &&
              strcmp(hud_anel_nome(0, -1), "?") == 0 &&
              strcmp(hud_anel_nome(2, 5), "?") == 0,
          "id fora da faixa ou jogo invalido devolve ?");

    /* 3. Todo caractere dos 128 nomes sai na fonte do HUD. */
    {
        int sem_desenho = 0;
        for (jogo = 0; jogo < 2; ++jogo) {
            for (id = 0; id < HUD_ANEL_TOTAL; ++id) {
                limpa(g_fb);
                hud_text(g_fb, W, H, 0, 0, hud_anel_nome(jogo, id),
                         HUD_COL_RING, 1);
                if (conta_nao_fundo(g_fb, 0, 0, W, 16) == 0) ++sem_desenho;
            }
        }
        checa(sem_desenho == 0,
              "todo nome desenha pixels (apostrofo e ponto entraram na fonte)");
        /* Controle: caractere fora do conjunto nao desenha nada, senao o
         * teste acima passaria a toa. */
        limpa(g_fb);
        hud_text(g_fb, W, H, 0, 0, "@@@", HUD_COL_RING, 1);
        checa(conta_nao_fundo(g_fb, 0, 0, W, 16) == 0,
              "controle: @ fora da fonte nao desenha nada");
    }

    /* 4. O nome cabe na coluna de texto, sem invadir a borda direita. */
    {
        int passa = 0;
        for (jogo = 0; jogo < 2; ++jogo) {
            for (id = 0; id < HUD_ANEL_TOTAL; ++id) {
                const int fim = ANEL_NOME_X + hud_text_width(hud_anel_nome(jogo, id), 1);
                if (fim > W - 8) ++passa;
            }
        }
        checa(passa == 0, "nenhum nome passa de x=312 na tela de 320");
    }

    /* 5. Render: rotulo, nome, troca de jogo e ausencia de anel. */
    {
        hud_state_t st;

        estado_base(&st, 0, 0x32);
        memset(g_fb, 0, sizeof(g_fb));
        hud_render(g_fb, W, H, &st);
        checa(conta_nao_fundo(g_fb, ANEL_ROTULO_X, ANEL_Y, ANEL_NOME_X - 4, ANEL_Y + 8) > 0,
              "render: rotulo ANEL aparece em (134,182)");
        checa(conta_nao_fundo(g_fb, ANEL_NOME_X, ANEL_Y, W - 8, ANEL_Y + 8) > 0,
              "render: nome do anel aparece na coluna de texto");
        checa(faixa_igual_referencia("DBL. EDGED RING", HUD_COL_RING),
              "render ages: pixels sao DBL. EDGED RING na cor do HUD");

        estado_base(&st, 1, 0x32);
        memset(g_fb, 0, sizeof(g_fb));
        hud_render(g_fb, W, H, &st);
        checa(faixa_igual_referencia("DBL. EDGE RING", HUD_COL_RING),
              "render seasons: pixels sao DBL. EDGE RING na cor do HUD");

        estado_base(&st, 0, 0x0B);
        memset(g_fb, 0, sizeof(g_fb));
        hud_render(g_fb, W, H, &st);
        checa(faixa_igual_referencia("EXPERT'S RING", HUD_COL_RING),
              "render ages $0b: EXPERT'S RING com apostrofo");

        estado_base(&st, 0, 0x00);
        memset(g_fb, 0, sizeof(g_fb));
        hud_render(g_fb, W, H, &st);
        checa(faixa_igual_referencia("FRIENDSHIP RING", HUD_COL_RING),
              "render ages $00: FRIENDSHIP RING");

        /* Sem anel: o texto depende do idioma do HUD (padrao ingles). */
        estado_base(&st, 0, -1);
        hud_lang_set(HUD_LANG_EN);
        memset(g_fb, 0, sizeof(g_fb));
        hud_render(g_fb, W, H, &st);
        checa(faixa_igual_referencia("NONE", HUD_COL_TEXT_DIM),
              "render sem anel ($FF) em ingles: escreve NONE em cor apagada");

        hud_lang_set(HUD_LANG_PT);
        memset(g_fb, 0, sizeof(g_fb));
        hud_render(g_fb, W, H, &st);
        checa(faixa_igual_referencia("NENHUM", HUD_COL_TEXT_DIM),
              "render sem anel ($FF) em portugues: escreve NENHUM");
        hud_lang_set(HUD_LANG_EN);

        estado_base(&st, 1, 0x3F);
        memset(g_fb, 0, sizeof(g_fb));
        hud_render(g_fb, W, H, &st);
        checa(faixa_igual_referencia("PROTECTION RING", HUD_COL_RING),
              "render seasons $3f: PROTECTION RING");
    }

    printf("\n%s (%d falhas)\n", falhas ? "FALHOU" : "TUDO PASSOU", falhas);
    return falhas ? 1 : 0;
}
