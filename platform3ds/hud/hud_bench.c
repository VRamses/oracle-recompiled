/*
 * hud_bench.c - mede no PC quanto custa desenhar cada aba da tela de baixo.
 *
 * Mede em microssegundos por chamada, com o relogio de alta resolucao do
 * Windows, para responder a pergunta que o emulador levantou: a aba MAPA custa
 * quadros de verdade? Se custar, o numero aparece aqui, sem precisar de aparelho
 * nem de ROM.
 *
 * Uso: ./hud_bench.exe
 */

#include "hud.h"
#include "hud_cena.h"
#include "hud_itens.h"
#include "hud_log.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define W 320
#define H 240
#define VOLTAS 200

static uint16_t g_fb[W * H];

static double agora_us(void)
{
    static LARGE_INTEGER freq;
    static int pronto = 0;
    LARGE_INTEGER t;
    if (!pronto) {
        QueryPerformanceFrequency(&freq);
        pronto = 1;
    }
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1e6 / (double)freq.QuadPart;
}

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
    st->item_a = 0x05;
    st->item_b = 0x20;
    st->selecionado = 6;
    st->sram_bytes = 8192;
    st->save_ok = 1;
    st->save_hora[0] = '2'; st->save_hora[1] = '1';
    st->save_hora[2] = ':'; st->save_hora[3] = '3';
    st->save_hora[4] = '4'; st->save_hora[5] = 0;
}

/* Mede uma aba: zera o framebuffer uma vez, desenha VOLTAS vezes. */
static void mede_aba(const char* nome, hud_itens_state_t* st)
{
    double t0, t1, us;

    hud_itens_render(g_fb, W, H, st);          /* aquece o cache */
    t0 = agora_us();
    for (int i = 0; i < VOLTAS; ++i) hud_itens_render(g_fb, W, H, st);
    t1 = agora_us();
    us = (t1 - t0) / (double)VOLTAS;
    printf("  %-34s %8.1f us  (%.2f ms)\n", nome, us, us / 1000.0);
}

int main(void)
{
    hud_itens_state_t st;
    hud_state_t hud_d, hud_m;
    char linhas[HUD_LOG_LINHAS][HUD_LOG_TEXTO];
    double t0, t1;

    int tem_d = hud_cena_dungeon(&hud_d);
    int tem_m = hud_cena_mundo(&hud_m);

    printf("hud_bench: custo de desenho no PC, %d voltas por medida\n", VOLTAS);
    printf("  cena de dungeon %s, cena de mundo %s\n\n",
           tem_d ? "ok" : "ausente", tem_m ? "ok" : "ausente");

    cena_inventario(&st);
    st.hud = &hud_d;

    /* Aba ITENS com a cena de dungeon */
    st.aba = HUD_ABA_ITENS;
    mede_aba("ITENS (cena de dungeon)", &st);

    /* Aba MAPA, caminho de dungeon: 64 celulas possiveis */
    st.aba = HUD_ABA_MAPA;
    mede_aba("MAPA dungeon", &st);

    /* Aba MAPA, caminho de overworld: janela de 5x5 em volta da sala atual */
    st.hud = &hud_m;
    mede_aba("MAPA mundo", &st);

    /* Aba SALVAR */
    st.aba = HUD_ABA_SALVAR;
    mede_aba("SALVAR", &st);

    /* Rodape da faixa de cima, isolado: e o que toda aba desenha */
    st.hud = &hud_d;
    st.aba = HUD_ABA_ITENS;
    t0 = agora_us();
    for (int i = 0; i < VOLTAS; ++i) hud_itens_render(g_fb, W, H, &st);
    t1 = agora_us();
    printf("\n  faixa de cima incluida em toda aba: ver acima\n");

    /* O HUD antigo de linha unica, para comparar */
    hud_render(g_fb, W, H, &hud_d);
    t0 = agora_us();
    for (int i = 0; i < VOLTAS; ++i) hud_render(g_fb, W, H, &hud_d);
    t1 = agora_us();
    printf("  %-34s %8.1f us  (%.2f ms)\n", "hud_render antigo (1 linha)",
           (t1 - t0) / VOLTAS, (t1 - t0) / VOLTAS / 1000.0);

    /* Painel do log de boot, com 14 linhas */
    memset(linhas, 0, sizeof(linhas));
    for (int i = 0; i < HUD_LOG_LINHAS; ++i) {
        const char* txt = "boot: linha de exemplo do painel de log";
        size_t n = strlen(txt);
        if (n > HUD_LOG_TEXTO - 1) n = HUD_LOG_TEXTO - 1;
        memcpy(linhas[i], txt, n);
        linhas[i][n] = 0;
    }
    hud_log_render(g_fb, W, H, linhas, HUD_LOG_LINHAS, 1, 4200u);
    t0 = agora_us();
    for (int i = 0; i < VOLTAS; ++i)
        hud_log_render(g_fb, W, H, linhas, HUD_LOG_LINHAS, 1, 4200u);
    t1 = agora_us();
    printf("  %-34s %8.1f us  (%.2f ms)\n", "painel do log (14 linhas)",
           (t1 - t0) / VOLTAS, (t1 - t0) / VOLTAS / 1000.0);

    return 0;
}
