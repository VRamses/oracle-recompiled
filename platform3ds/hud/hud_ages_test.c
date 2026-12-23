/*
 * hud_ages_test.c - teste de host do menu novo do Ages (sem 3DS, sem ROM).
 *
 * A hierarquia procurada e: ITEMS e a face principal, o estado inicial e a
 * unica tela de equipar; RINGS e uma subpagina de ITEMS (botao no topo ou
 * Select); GEAR e uma visao geral somente leitura a esquerda no rodape; MAPA
 * continua sendo tela propria. O teste nao le WRAM: monta o mesmo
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
 * contraste das duas abas em dois pixels fora do texto e da borda. */
#define COR_ABA_INATIVA_A 20
#define COR_ABA_ATIVA_A 170
#define COR_ABA_Y 220
#define BASAL_ROSA 0xCA50u
#define BASAL_ROXO 0x694Du
#define BASAL_CREME 0xFF13u
#define BASAL_BRANCO 0xFFDFu
#define BASAL_ROXO_ESC 0x4088u

/* Centro das areas de toque do rodape e da faixa de cima, em 320x240. */
#define TOQUE_GEAR_X 20
#define TOQUE_ITENS_X 170
#define TOQUE_ABA_Y 220
#define TOQUE_MAPA_X 128
#define TOQUE_MAPA_Y 24
#define TOQUE_TOPO_X 180
#define TOQUE_TOPO_Y 24

static int falhas = 0;
static uint16_t fb[W * H];
static uint16_t fb_itens[W * H];
static uint16_t fb_mapa[W * H];
static uint16_t fb_aneis[W * H];
static uint16_t fb_gear[W * H];
static uint16_t fb_gear_cfg[W * H];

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
    st->item_a = 5;
    st->item_b = 6;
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
 * nenhum ponto e alvo de toque. Prova que GEAR e somente leitura. */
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

    checa(HUD_AGES_TELA_PADRAO == HUD_AGES_ITENS,
          "padrao e ITENS: a face principal e o estado inicial");
    checa(HUD_AGES_GEAR == 4 && HUD_AGES_ANEIS == 2,
          "GEAR e tela propria (4) e RINGS continua sendo a subpagina (2)");

    base(&st, &hs);
    hud_ages_render(fb, W, H, &st);

    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_ITENS;
    hud_ages_render(fb_itens, W, H, &st2);
    checa(iguais(fb, fb_itens),
          "o render padrao e identico ao render explicito de ITENS");

    base(&st2, &hs2);
    st2.ages_tela = HUD_AGES_MAPA;
    hud_ages_render(fb_mapa, W, H, &st2);
    checa(conta_diferentes(fb, fb_mapa) > 1000,
          "o mapa e uma tela diferente do padrao, nao um alias de ITENS");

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

    /* Rodape: ITEMS ativo em ITENS e na subpagina RINGS; GEAR ativo so em
     * GEAR; no mapa nenhum dos dois. O ativo e rosa com texto branco; o roxo
     * e sempre o inativo, com texto creme. */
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
          "no mapa nenhum dos dois botoes aparece ativo");
    checa(conta_cor(fb_itens, 190, 210, 280, 222, BASAL_BRANCO) > 20 &&
          conta_cor(fb_itens, 35, 210, 135, 222, BASAL_CREME) > 20,
          "ITENS ativo usa texto branco e GEAR inativo usa texto creme");
    checa(conta_cor(fb_gear, 35, 210, 135, 222, BASAL_BRANCO) > 20 &&
          conta_cor(fb_gear, 190, 210, 280, 222, BASAL_CREME) > 20,
          "GEAR ativo usa texto branco e ITEMS inativo usa texto creme");

    /* GEAR: cartao e paineis usam a paleta do START. */
    checa(fb_gear[60 * W + 70] == BASAL_CREME,
          "GEAR desenha os cartoes de equipamento em creme");
    checa(fb_gear[130 * W + 20] == BASAL_CREME,
          "GEAR desenha o painel esquerdo de progresso em creme");
    checa(fb_gear[130 * W + 165] == BASAL_ROXO_ESC,
          "GEAR desenha o painel direito de aneis em roxo escuro");

    /* Toque a partir de ITENS. */
    base(&st, &hs);
    indice = 7;
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR && indice == -1,
          "toque em GEAR no rodape atinge a tela GEAR");
    checa(hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_ITENS && indice == -1,
          "toque em ITEMS no rodape atinge a tela ITEMS");
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_MAPA,
          "o botao MAPA continua alcancavel com ITENS aberto");
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_SUBPAGINA,
          "o botao RINGS no topo de ITENS abre a subpagina");
    checa(hud_ages_hit(&st, 220, 60, &indice) == HUD_AGES_ALVO_X &&
          hud_ages_hit(&st, 220, 120, &indice) == HUD_AGES_ALVO_Y,
          "os cartoes A e B de ITENS continuam tocaveis");
    checa(hud_ages_hit(&st, 30, 60, &indice) == HUD_AGES_ALVO_SLOT &&
          indice == 0,
          "a grade de ITENS continua tocavel");

    /* Toque a partir de RINGS: subpagina e rodape, sem CONFIG proprio. */
    base(&st, &hs);
    st.ages_tela = HUD_AGES_ANEIS;
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_SUBPAGINA,
          "o botao ITEMS no topo de RINGS volta para ITENS");
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_MAPA,
          "MAPA continua alcancavel a partir de RINGS");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_ABA_ITENS,
          "os dois botoes do rodape continuam tocaveis a partir de RINGS");
    checa(hud_ages_hit(&st, 30, 60, &indice) ==
          HUD_AGES_ALVO_ANEL_CAIXA && indice == 0 &&
          hud_ages_hit(&st, 24, 104, &indice) == HUD_AGES_ALVO_ANEL &&
          indice == 0,
          "caixa e lista de aneis continuam tocaveis em RINGS");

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
          "setas de pagina e NO RING respondem em RINGS");

    /* GEAR: botoes de topo e rodape, conteudo inerte. */
    base(&st, &hs);
    st.ages_tela = HUD_AGES_GEAR;
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_CFG,
          "em GEAR o botao do topo e CONFIG, nao uma subpagina");
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_MAPA,
          "MAPA continua alcancavel a partir de GEAR");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_ABA_ITENS,
          "os dois botoes do rodape continuam tocaveis a partir de GEAR");
    checa(conteudo_sem_alvos(&st),
          "o conteudo de GEAR nao tem nenhum alvo de toque: somente leitura");

    /* CONFIG presa a GEAR e modal: so o proprio botao e as linhas respondem. */
    base(&st, &hs);
    st.ages_tela = HUD_AGES_GEAR;
    st.ages_cfg = 1;
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_CFG,
          "com CONFIG aberta, o botao CONFIG continua fechando a subpagina");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM,
          "com CONFIG aberta, rodape e MAPA ficam inertes");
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

    /* A configuracao nunca aparece em ITENS/RINGS; o port so a abre em GEAR,
     * mas o hit-test tambem se protege contra esse estado. */
    base(&st, &hs);
    st.ages_cfg = 1;
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_NENHUM,
          "estado de CONFIG vazado em ITENS nao deixa alvos fantasmas");

    /* MAPA: botao some, rodape continua alcancavel e o conteudo e inerte. */
    base(&st, &hs);
    st.ages_tela = HUD_AGES_MAPA;
    checa(hud_ages_hit(&st, TOQUE_MAPA_X, TOQUE_MAPA_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM,
          "o botao MAPA some na propria tela, sem area fantasma");
    checa(hud_ages_hit(&st, TOQUE_TOPO_X, TOQUE_TOPO_Y, &indice) ==
          HUD_AGES_ALVO_NENHUM,
          "MAPA nao ganha botao de subpagina ou CONFIG no topo");
    checa(hud_ages_hit(&st, TOQUE_GEAR_X, TOQUE_ABA_Y, &indice) ==
          HUD_AGES_ALVO_ABA_GEAR &&
          hud_ages_hit(&st, TOQUE_ITENS_X, TOQUE_ABA_Y, &indice) ==
              HUD_AGES_ALVO_ABA_ITENS,
          "os dois botoes do rodape continuam tocaveis a partir do mapa");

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
    printf("PASS: menu Ages com ITEMS/GEAR no rodape, RINGS como subpagina e GEAR somente leitura\n");
    return 0;
}
