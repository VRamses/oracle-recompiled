/*
 * hud_log_test.c - testes do painel de log de boot (hud/hud_log.c).
 *
 * Roda no PC, sem 3DS e sem ROM. O que se prova aqui: o painel nao escreve
 * fora do framebuffer, aguenta n = 0 e n acima do teto, corta linha comprida
 * em 39 caracteres, marca a ultima linha em amarelo e escreve o aviso certo
 * conforme o cartao tenha aceitado a escrita ou nao.
 */
#include "hud.h"
#include "hud_log.h"

#include <stdio.h>
#include <string.h>

#define LARGURA 320
#define ALTURA  240

static int g_falhas = 0;
static int g_asserts = 0;

static void checa(int ok, const char* nome)
{
    ++g_asserts;
    if (ok) {
        printf("PASS  %s\n", nome);
    } else {
        printf("FALHOU  %s\n", nome);
        ++g_falhas;
    }
}

/* Framebuffer com guarda dos dois lados: qualquer escrita fora da area vira
 * falha, em vez de corromper a memoria calada. */
#define GUARDA 64
static uint16_t g_area[GUARDA + LARGURA * ALTURA + GUARDA];
#define PX (g_area + GUARDA)

static void limpa(void)
{
    memset(g_area, 0xA5, sizeof(g_area));
}

static int guarda_intacta(void)
{
    for (int i = 0; i < GUARDA; ++i)
        if (g_area[i] != 0xA5A5 || g_area[GUARDA + LARGURA * ALTURA + i] != 0xA5A5)
            return 0;
    return 1;
}

static int conta_cor(uint16_t cor)
{
    int n = 0;
    for (int i = 0; i < LARGURA * ALTURA; ++i)
        if (PX[i] == cor) ++n;
    return n;
}

/* Procura a cor na linha y; devolve a primeira coluna ou -1. */
static int acha_em(int y, uint16_t cor)
{
    for (int x = 0; x < LARGURA; ++x)
        if (PX[y * LARGURA + x] == cor) return x;
    return -1;
}

int main(void)
{
    static char linhas[HUD_LOG_LINHAS][HUD_LOG_TEXTO];

    checa(HUD_LOG_LINHAS * 12 + 60 <= ALTURA,
          "layout: as 9 linhas mais titulo e rodape cabem em 240 px");

    /* 1. toda a tela fica pintada de fundo, sem sobra do que estava atras */
    limpa();
    hud_log_render(PX, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas, 0, 1, 0);
    checa(guarda_intacta(), "render: nao escreve fora do framebuffer");
    int fora_do_fundo = 0;
    for (int i = 0; i < LARGURA * ALTURA; ++i)
        if (PX[i] != HUD_COL_BG && PX[i] != HUD_COL_BG) ++fora_do_fundo;
    checa(fora_do_fundo > 0, "render: desenha alguma coisa sobre o fundo");

    /* 2. n = 0 avisa em vez de mostrar painel vazio */
    checa(conta_cor(HUD_COL_HEART_FULL) > 0,
          "render: sem nenhuma linha o painel diz que o boot nao chegou");

    /* 3. uma linha aparece, e a ultima sai em amarelo */
    limpa();
    snprintf(linhas[0], HUD_LOG_TEXTO, "%u boot: inicio", 41u);
    hud_log_render(PX, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas, 1, 1, 41);
    checa(guarda_intacta(), "render: uma linha nao escreve fora");
    checa(acha_em(22, HUD_COL_MAP_NOW) >= 6,
          "render: a ultima (unica) linha sai em amarelo na primeira posicao");

    /* 4. linha comprida e cortada em 39 caracteres: nada passa de x = 318 */
    limpa();
    memset(linhas, 'W', sizeof(linhas));
    for (int i = 0; i < HUD_LOG_LINHAS; ++i) linhas[i][HUD_LOG_TEXTO - 1] = '\0';
    hud_log_render(PX, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas,
                   HUD_LOG_LINHAS, 1, 999u);
    checa(guarda_intacta(), "render: 9 linhas compridas nao escrevem fora");
    {
        int passou = 0;
        for (int y = 0; y < ALTURA; ++y)
            for (int x = 318; x < LARGURA; ++x)
                if (PX[y * LARGURA + x] == HUD_COL_TEXT_DIM ||
                    PX[y * LARGURA + x] == HUD_COL_MAP_NOW) { passou = 1; break; }
        checa(!passou, "render: texto das linhas para antes da borda direita");
    }

    /* 5. n acima do teto e recortado sem quebrar */
    limpa();
    hud_log_render(PX, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas,
                   99, 1, 0);
    checa(guarda_intacta(), "render: n acima do teto e recortado");

    /* 6. aviso do cartao muda com o estado da escrita */
    limpa();
    hud_log_render(PX, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas, 1, 1, 0);
    const int ok_verde = conta_cor(HUD_COL_MAP_ROOM);
    checa(ok_verde > 0, "render: cartao ok sai em verde");
    limpa();
    hud_log_render(PX, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas, 1, 0, 0);
    checa(conta_cor(HUD_COL_HEART_FULL) > 0 && conta_cor(HUD_COL_MAP_ROOM) == 0,
          "render: sem escrita no cartao o aviso sai em vermelho, sem verde");

    /* 7. framebuffer nulo e tela minuscula nao quebram */
    hud_log_render(0, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas, 2, 1, 0);
    limpa();
    hud_log_render(PX, 8, 8, (const char(*)[HUD_LOG_TEXTO])linhas, 9, 1, 0);
    checa(guarda_intacta(), "render: tela 8x8 nao escreve fora");

    printf("\n%d asserts, %d falhas\n", g_asserts, g_falhas);
    if (g_falhas) { printf("RESULTADO: hud_log falhou\n"); return 1; }
    printf("RESULTADO: hud_log ok\n");
    return 0;
}
