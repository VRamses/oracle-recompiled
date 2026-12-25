/*
 * hud_ages_test.c - teste de host do menu novo do Ages (sem 3DS, sem ROM).
 *
 * A hierarquia procurada e: CAMPO e o estado de repouso (fora do menu, mapa
 * compacto a esquerda e rupias/X/Y/B a direita); ITEMS e a unica tela de
 * equipar, com X/Y e RINGS no topo e CLOSE; RINGS e subpagina de ITEMS; GEAR
 * e uma visao geral somente leitura com cartoes B/R/X/Y, PROGRESS e RINGS, e
 * CONFIG e subpagina de GEAR; INFO e o mapa detalhado, aberto pelo botao do
 * topo do CAMPO e fechado por CLOSE. O teste nao le WRAM: monta o mesmo
 * hud_itens_state_t sintetico que o renderizador de prova usa e confere o
 * desenho e as areas de toque.
 *
 *   gcc -std=c99 -O2 -I. -o hud_ages_test.exe hud_ages_test.c hud.c \
 *       hud_i18n.c hud_item_names.c hud_ring_names.c hud_ages.c
 *   ./hud_ages_test.exe
 *
 * Se os icones gerados existirem na arvore local, o build-host-tests.sh
 * acrescenta hud_item_icons.c e hud_ring_icons.c; sem eles o HUD usa o
 * fallback de texto e o teste continua valendo.
 */

#include <stdio.h>
#include <string.h>

#include "hud_ages.h"
#include "hud_i18n.h"

#define W 320
#define H 240

/* Cores do corpo das abas, copiadas de hud_ages.c. O teste confere o
 * contraste das duas abas em pixels fora do texto e da borda. */
#define COR_ABA_INATIVA_A 20
#define COR_ABA_ATIVA_A 170
#define COR_ABA_Y 220
#define BASAL_ROSA 0xCA50u
#define BASAL_ROXO 0x694Du
#define BASAL_CREME 0xFF13u
#define BASAL_BRANCO 0xFFDFu
#define BASAL_ROXO_ESC 0x4088u
#define BASAL_DOURADO 0xFE08u
#define BASAL_PRETO 0x1082u
#define BASAL_RUPEIA 0xE843u

/* Centro das areas de toque do rodape e da faixa de cima, em 320x240. */
#define TOQUE_GEAR_X 20
#define TOQUE_ITENS_X 170
#define TOQUE_ABA_Y 220
#define TOQUE_MAPA_X 128
#define TOQUE_MAPA_Y 24
#define TOQUE_TOPO_X 180
#define TOQUE_TOPO_Y 24
#define TOQUE_CLOSE_X 272

static int falhas = 0;
static uint16_t fb[W * H];
static uint16_t fb_campo[W * H];
static uint16_t fb_itens[W * H];
static uint16_t fb_mapa[W * H];
static uint16_t fb_aneis[W * H];
static uint16_t fb_gear[W * H];
static uint16_t fb_gear_cfg[W * H];
static uint16_t fb_vazio[W * H];

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static void base(hud_itens_state_t* st, hud_state_t* hs)
{
    memset(st, 0, sizeof(*st));
    memset(hs, 0, sizeof(*hs));
    st->hud = hs;
    st->jogo = 0;
    st->slot_valido = 1;
    st->selecionado = 1;
    st->item_a = 6;
    st->item_b = 8;
    st->slot[0] = 3;
    st->slot[1] = 5;
    st->slot[2] = 6;
    st->slot[3] = 8;
    st->slot[4] = 9;
    st->slot[5] = 11;
    st->slot[6] = 14;
    st->slot[7] = 15;

    hs->hearts_current = 6;
    hs->hearts_max = 8;
    hs->rupees = 123;
    hs->ring_count = 4;
    hs->ring_id = 3;
    hs->world.valid = 1;
    hs->world.group = 0;
    hs->world.era = 0;
    hs->world.room_id = 0x74;
    hs->world.x = 4;
    hs->world.y = 7;
    hs->world.window_x = 1;
    hs->world.window_y = 4;
    hs->world.visited_total = 9;
    strcpy(hs->world.era_name, "PRESENT");
    hs->world.state[24] = 2;
    hs->world.state[17] = 1;

    st->ages_tela = HUD_AGES_TELA_PADRAO;
    st->ages_anel_ativo = 3;
    st->ages_anel_sel = 2;
    st->ages_total_aneis = 4;
    st->ages_caixa[0] = 3;
    st->ages_caixa[1] = 1;
    st->ages_caixa[2] = 6;
    st->ages_caixa[3] = -1;
    st->ages_caixa[4] = -1;
    st->ages_obtidos[0] = (1u << 0) | (1u << 1) | (1u << 3) | (1u << 6);
    st->ages_espada_nivel = 2;
    st->ages_escudo_nivel = 1;
    st->ages_essencias = 3;
    st->ages_heart_pieces = 2;
    st->audio_qualidade = 1;
    st->audio_pan = 1;
}

static int iguais(const uint16_t* a, const uint16_t* b)
{
    return memcmp(a, b, sizeof(fb)) == 0;
}

static int conta_diferentes(const uint16_t* a, const uint16_t* b)
{
    int n = 0;

    for (int i = 0; i < W * H; ++i)
        if (a[i] != b[i]) ++n;
    return n;
}

/* Conta os pixels de uma cor numa janela, para conferir a tinta do rotulo
 * ativo e do inativo sem depender de um ponto exato de glifo. */
static int conta_cor(const uint16_t* a, int x0, int y0, int x1, int y1,
                     uint16_t cor)
{
    int n = 0;

    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (a[y * W + x] == cor) ++n;
    return n;
}

/* Percorre o conteudo da tela (faixa entre topo e rodape) e confere que
 * nenhum ponto e alvo de toque. Prova que GEAR e o mapa sao somente leitura. */
static int conteudo_sem_alvos(const hud_itens_state_t* st)
{
    for (int y = 40; y < 198; ++y) {
        for (int x = 8; x < W - 8; ++x) {
            int indice = 99;
            const hud_ages_alvo_t alvo = hud_ages_hit(st, x, y, &indice);

            if (alvo != HUD_AGES_ALVO_NENHUM || indice != -1) return 0;
        }
    }
    return 1;
}

int main(void)
{
    hud_itens_state_t st, st2;
    hud_state_t hs, hs2;
    int indice;

    checa(HUD_AGES_TELA_PADRAO == HUD_AGES_CAMPO,
          "padrao e CAMPO: o estado de repouso e o campo, fora do menu");
    checa(HUD_AGES_CAMPO == 5 && HUD_AGES_GEAR == 4 && HUD_AGES_ANEIS == 2,
          "CAMPO e tela propria (5), GEAR e tela propria (4) e RINGS segue subpagina (2)");

    base(&st, &hs);
    hud_ages_render(fb, W, H, &st);

    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_CAMPO;
    hud_ages_render(fb_campo, W, H, &st2);
    checa(iguais(fb, fb_campo),
          "o render padrao e identico ao render explicito de CAMPO");

    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_ITENS;
    hud_ages_render(fb_itens, W, H, &st2);
    checa(conta_diferentes(fb, fb_itens) > 1000,
          "ITENS e uma tela diferente do CAMPO, nao um alias do estado inicial");

    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_MAPA;
    hud_ages_render(fb_mapa, W, H, &st2);
    checa(conta_diferentes(fb, fb_mapa) > 1000,
          "INFO (mapa detalhado) e uma tela diferente do CAMPO");

    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_ANEIS;
    hud_ages_render(fb_aneis, W, H, &st2);
    checa(conta_diferentes(fb_itens, fb_aneis) > 1000,
          "RINGS e uma tela diferente de ITENS, e nao a tela inicial");

    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_GEAR;
    hud_ages_render(fb_gear, W, H, &st2);
    checa(conta_diferentes(fb_itens, fb_gear) > 1000,
          "GEAR e uma tela diferente de ITENS");
    checa(conta_diferentes(fb_gear, fb_aneis) > 1000,
          "GEAR e uma tela diferente de RINGS");

    /* Rodape: no CAMPO as duas abas ficam inativas (roxo); ITEMS ativo em
     * ITENS e na subpagina RINGS; GEAR ativo so em GEAR; no INFO nenhum.
     * Ativo e rosa com texto branco; inativo e roxo com texto creme. */
    checa(fb[COR_ABA_Y * W + COR_ABA_INATIVA_A] == BASAL_ROXO &&
          fb[COR_ABA_Y * W + COR_ABA_ATIVA_A] == BASAL_ROXO,
          "no CAMPO as duas abas do rodape ficam inativas em roxo");
    checa(fb_itens[COR_ABA_Y * W + COR_ABA_INATIVA_A] == BASAL_ROXO &&
          fb_itens[COR_ABA_Y * W + COR_ABA_ATIVA_A] == BASAL_ROSA,
          "em ITENS o rodape mostra GEAR inativo em roxo e ITEMS ativo em rosa");
    checa(fb_aneis[COR_ABA_Y * W + COR_ABA_INATIVA_A] == BASAL_ROXO &&
          fb_aneis[COR_ABA_Y * W + COR_ABA_ATIVA_A] == BASAL_ROSA,
          "em RINGS (subpagina) ITEMS continua ativo em rosa no rodape");
    checa(fb_gear[COR_ABA_Y * W + COR_ABA_INATIVA_A] == BASAL_ROSA &&
          fb_gear[COR_ABA_Y * W + COR_ABA_ATIVA_A] == BASAL_ROXO,
          "em GEAR o rodape inverte o destaque: GEAR ativo em rosa, ITEMS inativo em roxo");
    checa(fb_mapa[COR_ABA_Y * W + COR_ABA_INATIVA_A] == BASAL_ROXO &&
          fb_mapa[COR_ABA_Y * W + COR_ABA_ATIVA_A] == BASAL_ROXO,
          "no INFO nenhum dos dois botoes aparece ativo");
    checa(conta_cor(fb_itens, 190, 210, 280, 222, BASAL_BRANCO) > 20 &&
          conta_cor(fb_itens, 35, 210, 135, 222, BASAL_CREME) > 20,
          "ITENS ativo usa texto branco e GEAR inativo usa texto creme");
    checa(conta_cor(fb_gear, 35, 210, 135, 222, BASAL_BRANCO) > 20 &&
          conta_cor(fb_gear, 190, 210, 280, 222, BASAL_CREME) > 20,
          "GEAR ativo usa texto branco e ITEMS inativo usa texto creme");
    checa(conta_cor(fb, 35, 210, 135, 222, BASAL_BRANCO) == 0 &&
          conta_cor(fb, 190, 210, 280, 222, BASAL_BRANCO) == 0,
          "no CAMPO as abas inativas nao tem texto branco nem faixa de ativo");

    /* CAMPO: titulo MAP com rotulo, INFO no topo, mapa real, rupia nativa e
     * a coluna X/Y/B. */
    checa(fb[17 * W + 20] != BASAL_CREME &&
          conta_cor(fb, 16, 17, 64, 33, BASAL_PRETO) > 20,
          "CAMPO escreve o titulo MAP em preto na faixa de cima");
    checa(conta_cor(fb, 76, 22, 132, 30, BASAL_ROXO) > 10,
          "CAMPO mostra o rotulo de era ao lado do titulo");
    checa(fb[17 * W + 250] == BASAL_BRANCO && fb[15 * W + 248] == BASAL_ROXO &&
          fb[24 * W + 270] == BASAL_ROXO_ESC,
          "CAMPO desenha o botao INFO como botao branco de borda roxa no topo");
    checa(fb[44 * W + 20] == BASAL_ROXO && fb[48 * W + 24] == BASAL_DOURADO,
          "CAMPO desenha o painel do mapa com borda roxa e filete dourado");
    checa(fb[114 * W + 96] == BASAL_ROSA,
          "CAMPO desenha a sala atual do mapa-mundi na janela 7x7");
    checa(fb[52 * W + 226] == BASAL_PRETO && fb[52 * W + 232] == BASAL_RUPEIA,
          "CAMPO desenha a gema de rupia nativa 2x com contorno preto e corpo vermelho");
    checa(conta_cor(fb, 246, 45, 300, 61, BASAL_PRETO) > 10,
          "CAMPO escreve o contador de rupias ao lado da gema");
    checa(fb[70 * W + 250] == BASAL_CREME &&
          fb[114 * W + 250] == BASAL_CREME &&
          fb[158 * W + 250] == BASAL_CREME,
          "CAMPO desenha os tres cartoes X, Y e B em creme na coluna direita");
    checa(conta_cor(fb, 230, 66, 250, 82, BASAL_ROXO_ESC) > 10,
          "CAMPO marca a letra do cartao X");
    checa(conta_cor(fb, 230, 174, 260, 182, BASAL_ROXO) > 10,
          "CAMPO mostra o nivel L2 da espada no cartao B");

    /* CAMPO sem mapa: duas linhas curtas dentro do painel, sem sumir. */
    base(&st2, &hs2);
    hs2.map.valid = 0;
    hs2.world.valid = 0;
    hud_ages_render(fb_vazio, W, H, &st2);
    checa(conta_cor(fb_vazio, 24, 100, 176, 132, BASAL_ROXO) > 20 &&
          conta_cor(fb_vazio, 24, 50, 176, 100, BASAL_ROXO) == 0,
          "CAMPO sem mapa escreve NO MAP / IN THIS ROOM dentro do painel");
    checa(conta_cor(fb_vazio, 76, 22, 132, 30, BASAL_ROXO) == 0,
          "CAMPO sem mapa nao inventa rotulo de era");

    /* CAMPO com mapa de masmorra: usa as 64 celulas e rotula FLOOR. */
    base(&st2, &hs2);
    hs2.map.valid = 1;
    hs2.map.layout_bank = 1;
    hs2.map.cells[0] = 1;
    hs2.map.state[0] = 2;
    strcpy(hs2.map.floor_name, "1F");
    hud_ages_render(fb_vazio, W, H, &st2);
    checa(fb_vazio[54 * W + 36] == BASAL_ROSA &&
          conta_cor(fb_vazio, 76, 22, 132, 30, BASAL_ROXO) > 10,
          "CAMPO com mapa de masmorra desenha as celulas e rotula o andar");

    /* CAMPO sem rupias validas: contador mostra --. */
    base(&st2, &hs2);
    hs2.rupees = -1;
    hud_ages_render(fb_vazio, W, H, &st2);
    checa(conta_cor(fb_vazio, 246, 45, 280, 61, BASAL_PRETO) > 5,
          "CAMPO sem rupias validas ainda escreve o contador com --");

    /* CAMPO com X/Y vazios: rodape EMPTY nos dois cartoes. */
    base(&st2, &hs2);
    st2.item_a = 0;
    st2.item_b = 0;
    hud_ages_render(fb_vazio, W, H, &st2);
    checa(conta_cor(fb_vazio, 230, 86, 270, 94, BASAL_ROXO) > 5 &&
          conta_cor(fb_vazio, 230, 130, 270, 138, BASAL_ROXO) > 5,
          "CAMPO com X/Y vazios escreve EMPTY no rodape dos dois cartoes");

    /* Toque no CAMPO: INFO abre o mapa, painel abre o mapa, coluna abre
     * ITENS, e as abas continuam como atalho. */
    base(&st, &hs);
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM,
          "no CAMPO a posicao do antigo MAPA nao tem area fantasma");
    checa(hud_ages_hit(&st, 270, 24, &indice) == HUD_AGES_ALVO_MAPA &&
          hud_ages_hit(&st, 100, 100, &indice) == HUD_AGES_ALVO_MAPA,
          "no CAMPO o botao INFO e o painel do mapa abrem o mapa detalhado");
    checa(hud_ages_hit(&st, 250, 120, &indice) ==
          HUD_AGES_ALVO_CAMPO_ITENS,
          "no CAMPO a coluna X/Y/B responde como alvo dos itens");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_ABA_ITENS,
          "no CAMPO as abas do rodape continuam tocaveis como atalho");

    /* ITENS: RINGS e CLOSE no topo, grade, cartoes X/Y; sem A/B. */
    checa(fb_itens[17 * W + 178] == BASAL_BRANCO &&
          fb_itens[17 * W + 242] == BASAL_BRANCO,
          "ITENS desenha RINGS e CLOSE como botoes brancos no topo");
    checa(fb_itens[42 * W + 60] == BASAL_PRETO &&
          fb_itens[44 * W + 62] == BASAL_CREME,
          "ITENS marca a celula selecionada com colchete preto sobre creme");
    checa(fb_itens[170 * W + 100] == BASAL_ROXO,
          "ITENS separa a grade da faixa de nome com uma linha roxa");
    checa(conta_cor(fb_itens, 16, 172, 100, 188, BASAL_PRETO) > 20 &&
          conta_cor(fb_itens, 8, 190, 312, 197, BASAL_ROXO) > 20,
          "ITENS escreve o nome do item selecionado e a dica na faixa de baixo");

    base(&st, &hs);
    st.ages_tela = HUD_AGES_ITENS;
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_SUBPAGINA,
          "ITENS: o botao RINGS no topo abre a subpagina");
    checa(hud_ages_hit(&st, TOQUE_CLOSE_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_FECHAR,
          "ITENS: o botao CLOSE no topo fecha a tela");
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM,
          "ITENS: nao ha mais botao MAPA no topo");
    checa(hud_ages_hit(&st, 220, 60, &indice) == HUD_AGES_ALVO_X &&
          hud_ages_hit(&st, 220, 120, &indice) == HUD_AGES_ALVO_Y,
          "ITENS: os cartoes X e Y sao tocaveis, sem rotulo A/B");
    checa(hud_ages_hit(&st, 30, 60, &indice) == HUD_AGES_ALVO_SLOT &&
          indice == 0,
          "ITENS: a grade de itens continua tocavel");

    /* RINGS: ITEMS e CLOSE no topo, sem CONFIG proprio; rodape e listas. */
    base(&st, &hs);
    st.ages_tela = HUD_AGES_ANEIS;
    checa(fb_aneis[17 * W + 178] == BASAL_BRANCO &&
          fb_aneis[17 * W + 242] == BASAL_BRANCO,
          "RINGS desenha ITEMS e CLOSE como botoes brancos no topo");
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_SUBPAGINA,
          "RINGS: o botao ITEMS no topo volta para ITENS");
    checa(hud_ages_hit(&st, TOQUE_CLOSE_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_FECHAR,
          "RINGS: o botao CLOSE no topo fecha a tela");
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM,
          "RINGS: nao ha mais botao MAPA no topo");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_ABA_ITENS,
          "RINGS: os dois botoes do rodape continuam tocaveis");
    checa(hud_ages_hit(&st, 30, 60, &indice) ==
          HUD_AGES_ALVO_ANEL_CAIXA && indice == 0 &&
          hud_ages_hit(&st, 24, 104, &indice) == HUD_AGES_ALVO_ANEL &&
          indice == 0,
          "RINGS: caixa e lista de aneis continuam tocaveis");

    /* Paginacao: com 25 aneis obtidos e selecao na pagina 2, as duas setas e
     * o botao NO RING respondem. */
    base(&st, &hs);
    st.ages_tela = HUD_AGES_ANEIS;
    for (int i = 0; i < 25; ++i)
        st.ages_obtidos[i / 8] |= (uint8_t)(1u << (i % 8));
    st.ages_total_aneis = 25;
    st.ages_anel_sel = 12;
    checa(hud_ages_hit(&st, 266, 134, &indice) == HUD_AGES_ALVO_PAG_ANT &&
          hud_ages_hit(&st, 266, 158, &indice) == HUD_AGES_ALVO_PAG_PROX &&
          hud_ages_hit(&st, 268, 184, &indice) == HUD_AGES_ALVO_SEM_ANEL,
          "RINGS: setas de pagina e NO RING respondem");

    /* GEAR: cartoes B/R/X/Y com selos, PROGRESS e RINGS; topo CONFIG/CLOSE;
     * conteudo inerte. */
    checa(fb_gear[64 * W + 50] == BASAL_CREME &&
          fb_gear[64 * W + 124] == BASAL_CREME &&
          fb_gear[64 * W + 198] == BASAL_CREME &&
          fb_gear[64 * W + 272] == BASAL_CREME,
          "GEAR desenha os quatro cartoes B, R, X e Y em creme");
    checa(fb_gear[58 * W + 20] == BASAL_ROXO_ESC &&
          fb_gear[58 * W + 60] == BASAL_ROSA &&
          fb_gear[58 * W + 94] == BASAL_ROXO_ESC &&
          fb_gear[58 * W + 134] == BASAL_ROSA,
          "GEAR poe selo de slot roxo e selo de nivel rosa so em B e R");
    checa(fb_gear[58 * W + 168] == BASAL_ROXO_ESC &&
          fb_gear[58 * W + 208] == BASAL_CREME &&
          fb_gear[58 * W + 242] == BASAL_ROXO_ESC &&
          fb_gear[58 * W + 282] == BASAL_CREME,
          "GEAR poe selo de slot em X e Y sem inventar nivel");
    checa(conta_cor(fb_gear, 170, 45, 220, 111, BASAL_PRETO) > 20,
          "GEAR escreve o nome do item X no cartao");
    checa(conta_cor(fb_gear, 16, 43, 90, 51, BASAL_ROXO_ESC) > 10,
          "GEAR escreve a secao EQUIPMENT");
    checa(fb_gear[130 * W + 20] == BASAL_CREME &&
          fb_gear[130 * W + 165] == BASAL_ROXO_ESC,
          "GEAR desenha o painel de progresso em creme e o de aneis em roxo escuro");
    checa(conta_cor(fb_gear, 23, 127, 100, 135, BASAL_ROXO_ESC) > 10,
          "GEAR renomeia o painel esquerdo para PROGRESS");
    checa(conta_cor(fb_gear, 240, 43, 304, 51, BASAL_ROSA) == 0,
          "GEAR nao escreve mais VIEW ONLY na faixa de cima");
    checa(fb_gear[174 * W + 266] == BASAL_CREME &&
          conta_cor(fb_gear, 264, 172, 278, 186, BASAL_ROXO) == 0,
          "GEAR desenha o slot vazio da caixa em creme, sem hifen");
    checa(fb_gear[171 * W + 209] == BASAL_ROSA,
          "GEAR marca o anel ativo da caixa com contorno rosa");

    base(&st, &hs);
    st.ages_tela = HUD_AGES_GEAR;
    checa(hud_ages_hit(&st, 200, 24, &indice) == HUD_AGES_ALVO_CFG,
          "GEAR: o botao CONFIG no topo e o unico atalho para CONFIG");
    checa(hud_ages_hit(&st, TOQUE_CLOSE_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_FECHAR,
          "GEAR: o botao CLOSE no topo fecha a tela");
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM,
          "GEAR: nao ha mais botao MAPA no topo");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_ABA_ITENS,
          "GEAR: os dois botoes do rodape continuam tocaveis");
    checa(conteudo_sem_alvos(&st),
          "GEAR: o conteudo nao tem nenhum alvo de toque, somente leitura");

    /* GEAR com X vazio: nome EMPTY em roxo e sem arte, no lugar do cartao. */
    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_GEAR;
    st2.item_a = 0;
    hud_ages_render(fb_vazio, W, H, &st2);
    checa(conta_diferentes(fb_gear, fb_vazio) > 100 &&
          conta_cor(fb_vazio, 170, 103, 220, 111, BASAL_ROXO) > 5,
          "GEAR com X vazio escreve EMPTY em roxo no cartao, sem arte");

    /* CONFIG presa a GEAR e modal: so o proprio botao, CLOSE e as linhas. */
    base(&st, &hs);
    st.ages_tela = HUD_AGES_GEAR;
    st.ages_cfg = 1;
    checa(hud_ages_hit(&st, 200, 24, &indice) == HUD_AGES_ALVO_CFG &&
          hud_ages_hit(&st, TOQUE_CLOSE_X, TOQUE_TOPO_Y, &indice) ==
              HUD_AGES_ALVO_FECHAR,
          "com CONFIG aberta, CONFIG continua alternando e CLOSE fecha");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM,
          "com CONFIG aberta, rodape e topo ficam inertes");
    checa(hud_ages_hit(&st, 150, 80, &indice) == HUD_AGES_ALVO_CFG_LANG &&
          indice == 0,
          "CONFIG: botao esquerdo da lingua responde");
    checa(hud_ages_hit(&st, 200, 80, &indice) == HUD_AGES_ALVO_CFG_LANG &&
          indice == 1,
          "CONFIG: botao direito da lingua responde");
    checa(hud_ages_hit(&st, 150, 116, &indice) == HUD_AGES_ALVO_CFG_AUDIO &&
          hud_ages_hit(&st, 150, 152, &indice) == HUD_AGES_ALVO_CFG_PAN,
          "CONFIG: linhas de audio e panorama respondem");
    checa(hud_ages_hit(&st, 60, 60, &indice) == HUD_AGES_ALVO_NENHUM,
          "CONFIG: area fora das linhas nao responde");

    hud_ages_render(fb_gear_cfg, W, H, &st);
    checa(conta_diferentes(fb_gear, fb_gear_cfg) > 1000,
          "CONFIG desenha por cima do conteudo de GEAR");
    checa(fb_gear_cfg[COR_ABA_Y * W + COR_ABA_INATIVA_A] == BASAL_ROSA &&
          fb_gear_cfg[COR_ABA_Y * W + COR_ABA_ATIVA_A] == BASAL_ROXO,
          "CONFIG mantem o rodape de GEAR: GEAR ativo em rosa, ITEMS inativo");

    /* A configuracao nunca aparece em ITENS/RINGS/CAMPO; o port so a abre em
     * GEAR, mas o hit-test tambem se protege contra esse estado. */
    base(&st, &hs);
    st.ages_cfg = 1;
    checa(hud_ages_hit(&st, 200, 24, &indice) == HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM,
          "estado de CONFIG vazado no CAMPO nao deixa alvos fantasmas");
    base(&st, &hs);
    st.ages_tela = HUD_AGES_ITENS;
    st.ages_cfg = 1;
    checa(hud_ages_hit(&st, 200, 24, &indice) == HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM,
          "estado de CONFIG vazado em ITENS nao deixa alvos fantasmas");

    /* INFO: mapa detalhado com CLOSE, sem botoes de tela e conteudo inerte. */
    checa(fb_mapa[17 * W + 242] == BASAL_BRANCO &&
          fb_mapa[17 * W + 178] == BASAL_CREME,
          "INFO desenha so o botao CLOSE no topo, sem RINGS nem CONFIG");
    base(&st, &hs);
    st.ages_tela = HUD_AGES_MAPA;
    checa(hud_ages_hit(&st, TOQUE_CLOSE_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_FECHAR,
          "INFO: o botao CLOSE fecha a tela");
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM,
          "INFO: nao ha botao MAPA nem subpagina no topo");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_ABA_ITENS,
          "INFO: os dois botoes do rodape continuam tocaveis");
    checa(conteudo_sem_alvos(&st),
          "INFO: o conteudo do mapa detalhado e somente leitura");

    /* INFO sem mapa: NO MAP / IN THIS ROOM e o numero da sala, sem sumir. */
    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_MAPA;
    hs2.map.valid = 0;
    hs2.world.valid = 0;
    hud_ages_render(fb_vazio, W, H, &st2);
    checa(conta_cor(fb_vazio, 40, 82, 280, 122, BASAL_PRETO) > 20 ||
          conta_cor(fb_vazio, 40, 82, 280, 122, BASAL_ROXO) > 20,
          "INFO sem mapa escreve NO MAP / IN THIS ROOM no lugar do mapa");

    /* A pausa cobre tudo, inclusive o rodape. */
    base(&st, &hs);
    st.ages_pausa = 1;
    checa(hud_ages_hit(&st, 100, 100, &indice) ==
          HUD_AGES_ALVO_PAUSA_CONT &&
          hud_ages_hit(&st, 100, 136, &indice) ==
              HUD_AGES_ALVO_PAUSA_SAIR,
          "a pausa intercepta os botoes CONTINUAR e SAIR");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM,
          "com a pausa aberta o rodape fica inerte");

    if (falhas) {
        printf("FALHAS: %d\n", falhas);
        return 1;
    }
    printf("PASS: CAMPO como estado inicial, ITENS/GEAR com CLOSE, INFO e RINGS/CONFIG como subpaginas\n");
    return 0;
}
