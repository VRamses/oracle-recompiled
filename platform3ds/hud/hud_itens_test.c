/*
 * hud_itens_test.c - teste de host (sem 3DS, sem ROM) da tela de abas.
 *
 * Verifica com contagem de PASS/FALHA, sem depender de framework:
 *   1. o hit-test das quatro abas no rodape, dos 16 slots, dos alvos A e B, do
 *      cartao GRAVAR e da linha do idioma na aba CONFIG;
 *   2. que a aba entra na conta do hit-test (GRAVAR e grade dividem a faixa);
 *   3. o que fica fora da tela e os vaos entre celulas;
 *   4. a navegacao pela grade com volta pelas bordas (hud_itens_move);
 *   5. a regra de equipar (hud_itens_equipa) e a confirmacao (confirma);
 *   6. a tabela de nomes (hud_item_nome);
 *   7. fumaca do render: filete dourado na aba ativa, cartoes pintados, as duas
 *      caixas de idioma da aba CONFIG, e nao quebrar com ponteiro nulo nem com
 *      hud == NULL.
 *
 *   gcc -std=c99 -O2 -o hud_itens_test.exe hud.c hud_itens.c hud_item_names.c
 *       hud_i18n.c hud_itens_test.c
 *   ./hud_itens_test.exe
 */

#include <stdio.h>
#include <string.h>

#include "hud.h"
#include "hud_i18n.h"
#include "hud_item_names.h"
#include "hud_itens.h"

#define W 320
#define H 240

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static uint16_t g_fb[W * H];

static int conta_cor(uint16_t cor)
{
    int n = 0;
    for (int i = 0; i < W * H; ++i)
        if (g_fb[i] == cor) ++n;
    return n;
}

/* Pixels diferentes do fundo dentro de um retangulo: os cartoes da grade tem
 * que aparecer, seja com icone, seja com o nome em texto. */
static int conta_nao_fundo(int x0, int y0, int x1, int y1)
{
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (g_fb[y * W + x] != HUD_COL_BG) ++n;
    return n;
}

/* Extremos de coluna em que uma cor aparece numa faixa de linhas. Serve para
 * saber onde cada contador da faixa de cima comecou e terminou de desenhar. */
static void colunas_cor(int y0, int y1, uint16_t cor, int* menor, int* maior)
{
    *menor = W;
    *maior = -1;
    for (int y = y0; y < y1; ++y)
        for (int x = 0; x < W; ++x)
            if (g_fb[y * W + x] == cor) {
                if (x < *menor) *menor = x;
                if (x > *maior) *maior = x;
            }
}

static void base_inventario(hud_itens_state_t* st)
{
    memset(st, 0, sizeof(*st));
    for (int i = 0; i < HUD_ITENS_SLOTS; ++i) st->slot[i] = (uint8_t)(i + 1);
    st->slot_valido = 1;
    st->item_a = 1;
    st->item_b = 2;
    st->selecionado = 0;
    st->aba = HUD_ABA_ITENS;
    st->sram_bytes = 8192;
}

int main(void)
{
    hud_itens_state_t st;
    hud_itens_alvo_t alvo;
    int id = -99;

    /* --- 1. Barra de abas no rodape ------------------------------------- */
    alvo = hud_itens_hit(HUD_ABA_ITENS, 4, HUD_ABA_Y);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 0,
          "hit: canto da barra no rodape cai na aba ITENS");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 79, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 0,
          "hit: (79,228) ainda e a aba ITENS");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 80, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: (80,228) cai no vao entre a primeira e a segunda aba");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 83, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 1,
          "hit: (83,228) ja e a aba MAPA");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 158, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 1,
          "hit: (158,228) ainda e a aba MAPA");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 159, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: (159,228) cai no vao entre a segunda e a terceira aba");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 162, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 2,
          "hit: (162,228) ja e a aba SALVAR");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 237, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 2,
          "hit: (237,228) ainda e a aba SALVAR");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 238, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: (238,228) cai no vao entre a terceira e a quarta aba");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 241, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 3,
          "hit: (241,228) ja e a aba CONFIG");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 316, HUD_ABA_Y + 29);
    checa(alvo.tipo == HUD_ALVO_ABA && alvo.indice == 3,
          "hit: fim da barra ainda e a aba CONFIG");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 317, HUD_ABA_Y + 20);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: depois da quarta aba nao ha nada");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 4, HUD_ABA_Y - 1);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: a linha de status acima da barra nao troca de aba");

    /* --- 2. Grade 4x4 --------------------------------------------------- */
    alvo = hud_itens_hit(HUD_ABA_ITENS, HUD_GRADE_X, HUD_GRADE_Y);
    checa(alvo.tipo == HUD_ALVO_SLOT && alvo.indice == 0,
          "hit: canto da grade e o slot 0");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 65, 63);
    checa(alvo.tipo == HUD_ALVO_SLOT && alvo.indice == 0,
          "hit: fim do slot 0 (65,63) ainda e o slot 0");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 66, 30);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: (66,30) cai no vao entre colunas, nao num slot");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 69, 67);
    checa(alvo.tipo == HUD_ALVO_SLOT && alvo.indice == 5,
          "hit: (69,67) e o slot 5 (linha 1, coluna 1)");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 192, 150);
    checa(alvo.tipo == HUD_ALVO_SLOT && alvo.indice == 15,
          "hit: (192,150) e o slot 15");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 251, 189);
    checa(alvo.tipo == HUD_ALVO_SLOT && alvo.indice == 15,
          "hit: canto oposto do slot 15 ainda e o slot 15");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 252, 150);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: (252,150) esta fora da grade");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 100, 200);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: entre a grade e a barra de abas nao ha nada");

    /* --- 3. Alvos A e B (circulos da direita) --------------------------- */
    alvo = hud_itens_hit(HUD_ABA_ITENS, HUD_ALVO_X, HUD_ALVO_Y_A);
    checa(alvo.tipo == HUD_ALVO_A, "hit: canto do alvo A");
    alvo = hud_itens_hit(HUD_ABA_ITENS, HUD_ALVO_X + 43, HUD_ALVO_Y_A + 43);
    checa(alvo.tipo == HUD_ALVO_A, "hit: canto oposto do alvo A ainda e o A");
    alvo = hud_itens_hit(HUD_ABA_ITENS, HUD_ALVO_X + 44, HUD_ALVO_Y_A);
    checa(alvo.tipo == HUD_ALVO_NENHUM, "hit: a direita do alvo A nao ha nada");
    alvo = hud_itens_hit(HUD_ABA_ITENS, HUD_ALVO_X, HUD_ALVO_Y_B);
    checa(alvo.tipo == HUD_ALVO_B, "hit: canto do alvo B");
    alvo = hud_itens_hit(HUD_ABA_ITENS, HUD_ALVO_X + 20, 90);
    checa(alvo.tipo == HUD_ALVO_NENHUM, "hit: vao entre A e B");

    /* --- 4. GRAVAR depende da aba -------------------------------------- */
    alvo = hud_itens_hit(HUD_ABA_SALVAR, HUD_GRAVAR_X, HUD_GRAVAR_Y);
    checa(alvo.tipo == HUD_ALVO_GRAVAR,
          "hit: canto do cartao GRAVAR na aba SALVAR");
    alvo = hud_itens_hit(HUD_ABA_SALVAR, HUD_GRAVAR_X + 100,
                         HUD_GRAVAR_Y + HUD_GRAVAR_H - 1);
    checa(alvo.tipo == HUD_ALVO_GRAVAR,
          "hit: fim do cartao GRAVAR ainda e o GRAVAR");
    alvo = hud_itens_hit(HUD_ABA_SALVAR, HUD_GRAVAR_X - 1, HUD_GRAVAR_Y + 10);
    checa(alvo.tipo == HUD_ALVO_NENHUM, "hit: fora do cartao GRAVAR a esquerda");
    alvo = hud_itens_hit(HUD_ABA_SALVAR, HUD_GRAVAR_X + 10,
                         HUD_GRAVAR_Y + HUD_GRAVAR_H);
    checa(alvo.tipo == HUD_ALVO_NENHUM, "hit: abaixo do cartao GRAVAR");
    alvo = hud_itens_hit(HUD_ABA_ITENS, 100, 80);
    checa(alvo.tipo == HUD_ALVO_SLOT && alvo.indice == 5,
          "hit: na aba ITENS, o mesmo ponto e o slot 5");
    alvo = hud_itens_hit(HUD_ABA_MAPA, 100, 80);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: na aba MAPA, o mesmo ponto nao e nada tocavel");

    /* --- 4b. Aba CONFIG: a linha do idioma inteira e alvo --------------- */
    alvo = hud_itens_hit(HUD_ABA_CONFIG, HUD_CFG_EN_X, HUD_CFG_LINHA_Y + 4);
    checa(alvo.tipo == HUD_ALVO_IDIOMA,
          "hit: caixa EN da aba CONFIG e o alvo do idioma");
    alvo = hud_itens_hit(HUD_ABA_CONFIG, HUD_CFG_PT_X + HUD_CFG_CAIXA_W - 1,
                         HUD_CFG_LINHA_Y + HUD_CFG_LINHA_H - 6);
    checa(alvo.tipo == HUD_ALVO_IDIOMA,
          "hit: canto oposto da caixa PT ainda e o alvo do idioma");
    alvo = hud_itens_hit(HUD_ABA_CONFIG, 141, HUD_CFG_LINHA_Y + 2);
    checa(alvo.tipo == HUD_ALVO_IDIOMA,
          "hit: o vao entre as caixas tambem troca o idioma");
    alvo = hud_itens_hit(HUD_ABA_CONFIG, 100, HUD_CFG_LINHA_Y + 4);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: sobre o rotulo do idioma nao ha alvo");
    alvo = hud_itens_hit(HUD_ABA_CONFIG, 100, 100);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: as linhas de audio da aba CONFIG nao sao tocaveis");
    alvo = hud_itens_hit(HUD_ABA_SALVAR, HUD_CFG_EN_X, HUD_CFG_LINHA_Y + 4);
    checa(alvo.tipo == HUD_ALVO_NENHUM,
          "hit: o alvo do idioma so existe na aba CONFIG");

    /* --- 5. Fora da tela ------------------------------------------------ */
    checa(hud_itens_hit(HUD_ABA_ITENS, -1, 50).tipo == HUD_ALVO_NENHUM &&
          hud_itens_hit(HUD_ABA_ITENS, W, 50).tipo == HUD_ALVO_NENHUM &&
          hud_itens_hit(HUD_ABA_ITENS, 50, -1).tipo == HUD_ALVO_NENHUM &&
          hud_itens_hit(HUD_ABA_ITENS, 50, H).tipo == HUD_ALVO_NENHUM,
          "hit: coordenada fora de 320x240 devolve NENHUM");

    checa(hud_itens_slot_em(66, 30) == -1 && hud_itens_slot_em(69, 67) == 5,
          "slot_em: mesma conta do hit, sem aba");

    /* --- 6. Navegacao pela grade --------------------------------------- */
    base_inventario(&st);
    st.selecionado = 0;
    checa(hud_itens_move(&st, -1, 0) == 3, "move: esquerda no slot 0 volta para 3");
    checa(hud_itens_move(&st, 0, -1) == 15, "move: cima na linha 0 volta para a 3");
    checa(hud_itens_move(&st, 1, 0) == 12, "move: direita no slot 15 volta para 12");
    checa(hud_itens_move(&st, 0, 1) == 0, "move: baixo na linha 3 volta para a 0");
    st.selecionado = 5;
    checa(hud_itens_move(&st, 0, 0) == 5, "move: sem direcao nao muda nada");
    checa(hud_itens_move(&st, 1, 1) == 10, "move: diagonal vai para 10");
    st.selecionado = -1;
    checa(hud_itens_move(&st, 0, 0) == 0, "move: selecao invalida vira o slot 0");

    /* --- 7. Equipar ---------------------------------------------------- */
    base_inventario(&st);
    st.selecionado = 6;
    id = -99;
    checa(hud_itens_equipa(&st, HUD_ALVO_A, &id) == 1 && id == 7,
          "equipa: slot 6 manda o id 7 para o A");
    id = -99;
    checa(hud_itens_equipa(&st, HUD_ALVO_B, &id) == 1 && id == 7,
          "equipa: o mesmo vale para o B");
    id = -99;
    checa(hud_itens_equipa(&st, HUD_ALVO_SLOT, &id) == 0 && id == -1,
          "equipa: alvo que nao e A nem B nao equipa");
    st.slot[6] = 0;
    id = -99;
    checa(hud_itens_equipa(&st, HUD_ALVO_A, &id) == 0 && id == -1,
          "equipa: slot vazio nao equipa");
    base_inventario(&st);
    st.slot_valido = 0;
    checa(hud_itens_equipa(&st, HUD_ALVO_A, &id) == 0,
          "equipa: inventario nao lido nao equipa");
    base_inventario(&st);
    st.selecionado = 99;
    checa(hud_itens_equipa(&st, HUD_ALVO_A, &id) == 0,
          "equipa: selecao fora da grade nao equipa");
    checa(hud_itens_equipa(NULL, HUD_ALVO_A, &id) == 0,
          "equipa: estado nulo nao quebra");

    base_inventario(&st);
    st.item_a = 1;
    hud_itens_confirma(&st, HUD_ALVO_A, 9);
    checa(st.item_a == 9, "confirma: A recebe o id 9");
    hud_itens_confirma(&st, HUD_ALVO_B, 10);
    checa(st.item_b == 10, "confirma: B recebe o id 10");
    hud_itens_confirma(&st, HUD_ALVO_A, 0);
    checa(st.item_a == 9, "confirma: id 0 nao apaga o que estava no A");

    /* --- 8. Tabela de nomes -------------------------------------------- */
    checa(strcmp(hud_item_nome(0), "VAZIO") == 0, "nome: id 0 e VAZIO");
    checa(strcmp(hud_item_nome(1), "SHIELD") == 0, "nome: id 1 e SHIELD");
    checa(strcmp(hud_item_nome(5), "SWORD") == 0, "nome: id 5 e SWORD");
    checa(strcmp(hud_item_nome(0x20), "EMBER SEED") == 0,
          "nome: id 0x20 e EMBER SEED");
    checa(strcmp(hud_item_nome(0x10), "ITEM 10") == 0,
          "nome: id sem nome no desmonte aparece como ITEM xx");
    checa(strcmp(hud_item_nome(-1), "VAZIO") == 0, "nome: id negativo e VAZIO");
    checa(strcmp(hud_item_nome(9999), "VAZIO") == 0, "nome: id alto demais e VAZIO");
    checa(hud_item_nome(HUD_ITEM_ID_MAX) != NULL, "nome: id maximo existe");
    {
        int vazios = 0;
        for (int i = 1; i <= HUD_ITEM_ID_MAX; ++i)
            if (!hud_item_nome(i) || !hud_item_nome(i)[0]) ++vazios;
        checa(vazios == 0, "nome: nenhum id de 1 ao maximo devolve vazio");
    }

    /* --- 9. Fumaca do render ------------------------------------------- */
    base_inventario(&st);
    st.aba = HUD_ABA_ITENS;
    memset(g_fb, 0, sizeof(g_fb));
    hud_itens_render(g_fb, W, H, &st);
    /* Filete dourado no alto da aba ativa (a primeira), em x 12..97. */
    checa(g_fb[(HUD_ABA_Y + 1) * W + 20] == HUD_COL_RUPEE,
          "render: filete dourado no alto da aba ativa ITENS");
    checa(conta_nao_fundo(HUD_GRADE_X, HUD_GRADE_Y,
                          HUD_GRADE_X + 4 * HUD_CELULA_PASSO_X,
                          HUD_GRADE_Y + 4 * HUD_CELULA_PASSO_Y) > 20000,
          "render: as 16 celulas pintam cartoes");

    st.aba = HUD_ABA_MAPA;
    memset(g_fb, 0, sizeof(g_fb));
    hud_itens_render(g_fb, W, H, &st);
    checa(g_fb[(HUD_ABA_Y + 1) * W + 20] != HUD_COL_RUPEE &&
          g_fb[(HUD_ABA_Y + 1) * W + 120] == HUD_COL_RUPEE,
          "render: com a aba MAPA ativa, o filete vai para a segunda aba");

    st.aba = HUD_ABA_SALVAR;
    memset(g_fb, 0, sizeof(g_fb));
    hud_itens_render(g_fb, W, H, &st);
    checa(g_fb[(HUD_ABA_Y + 1) * W + 224] == HUD_COL_RUPEE &&
          g_fb[(HUD_ABA_Y + 1) * W + 20] != HUD_COL_RUPEE,
          "render: com a aba SALVAR ativa, o filete vai para a terceira aba");

    st.aba = HUD_ABA_CONFIG;
    st.audio_qualidade = 1;
    st.audio_pan = 0;
    st.cfg_ok = 1;
    snprintf(st.cfg_caminho, sizeof(st.cfg_caminho), "SDMC:/3DS/ORACLE/HUD.CFG");
    memset(g_fb, 0, sizeof(g_fb));
    hud_itens_render(g_fb, W, H, &st);
    checa(g_fb[(HUD_ABA_Y + 1) * W + 250] == HUD_COL_RUPEE &&
          g_fb[(HUD_ABA_Y + 1) * W + 20] != HUD_COL_RUPEE,
          "render: com a aba CONFIG ativa, o filete vai para a quarta aba");
    {
        const int y0 = HUD_CFG_LINHA_Y, y1 = HUD_CFG_LINHA_Y + HUD_CFG_LINHA_H;

        checa(conta_nao_fundo(HUD_CFG_EN_X, y0, HUD_CFG_EN_X + HUD_CFG_CAIXA_W, y1) > 0 &&
              conta_nao_fundo(HUD_CFG_PT_X, y0, HUD_CFG_PT_X + HUD_CFG_CAIXA_W, y1) > 0,
              "render: as duas caixas de idioma sao desenhadas");
        checa(conta_nao_fundo(12, y0, HUD_CFG_EN_X - 4, y1) > 0,
              "render: o rotulo do idioma sai a esquerda das caixas");
        checa(conta_nao_fundo(12, 126, 312, 168) > 0,
              "render: o caminho do arquivo de configuracao aparece");
    }

    /* O idioma em uso pinta uma caixa cheia e a outra vazada: trocar o idioma
     * muda os pixels das duas. */
    {
        uint16_t en[W * H];
        const int y = HUD_CFG_LINHA_Y + (HUD_CFG_LINHA_H - HUD_CFG_CAIXA_H) / 2;

        /* 0xFF58 e COR_CARTAO em hud_itens.c (creme): a cor e privada do
         * desenho, entao o teste repete o valor. A sonda fica a 4 px da borda
         * esquerda e no meio da altura, longe do canto arredondado e do texto
         * "EN"/"PT" desenhado no centro. */
        const int ymeio = y + HUD_CFG_CAIXA_H / 2;

        hud_lang_set(HUD_LANG_EN);
        memset(g_fb, 0, sizeof(g_fb));
        hud_itens_render(g_fb, W, H, &st);
        memcpy(en, g_fb, sizeof(en));
        checa(en[ymeio * W + HUD_CFG_EN_X + 4] == 0xFF58u &&
              en[ymeio * W + HUD_CFG_PT_X + 4] != 0xFF58u,
              "render: em ingles a caixa EN e a cheia");

        hud_lang_set(HUD_LANG_PT);
        memset(g_fb, 0, sizeof(g_fb));
        hud_itens_render(g_fb, W, H, &st);
        checa(g_fb[ymeio * W + HUD_CFG_PT_X + 4] == 0xFF58u &&
              g_fb[ymeio * W + HUD_CFG_EN_X + 4] != 0xFF58u,
              "render: em portugues a caixa PT e a cheia");
        checa(memcmp(en, g_fb, sizeof(en)) != 0,
              "render: trocar o idioma muda o que foi desenhado");
        hud_lang_set(HUD_LANG_EN);
    }

    /* --- 9c. Faixa do topo: os contadores nao se sobrepoem --------------- */
    {
        hud_state_t hs;
        const int y0 = 7, y1 = 15;

        memset(&hs, 0, sizeof(hs));
        hs.hearts_max = 20;      /* texto, nao icones: e o caso mais largo */
        hs.hearts_current = 13;
        hs.rupees = 999;         /* tres digitos: o pior caso do contador */
        hs.ring_count = 99;
        hs.fps = 60;
        hs.ring_id = -1;
        hs.room_id = 0x28;
        hs.jogo = 0;
        base_inventario(&st);
        st.hud = &hs;
        st.aba = HUD_ABA_CONFIG;

        for (int lang = 0; lang < HUD_LANG_TOTAL; ++lang) {
            int g0, g1, a0, a1, f0, f1;
            const char* idioma = (lang == HUD_LANG_EN) ? "ingles" : "portugues";

            hud_lang_set(lang);
            memset(g_fb, 0, sizeof(g_fb));
            hud_itens_render(g_fb, W, H, &st);
            colunas_cor(y0, y1, HUD_COL_RUPEE, &g0, &g1);
            colunas_cor(y0, y1, HUD_COL_RING, &a0, &a1);
            colunas_cor(y0, y1, HUD_COL_TEXT_DIM, &f0, &f1);

            checa(g1 >= g0 && a1 >= a0 && f1 >= f0,
                  "topo: gemas, aneis e telemetria sao desenhados");
            if (g1 >= g0 && a1 >= a0 && f1 >= f0) {
                char msg[96];
                snprintf(msg, sizeof(msg),
                         "topo em %s: gemas (%d..%d) e aneis (%d..%d) separados",
                         idioma, g0, g1, a0, a1);
                checa(a0 > g1 + 2, msg);
                snprintf(msg, sizeof(msg),
                         "topo em %s: aneis e FPS (%d..%d) separados", idioma,
                         f0, f1);
                checa(f0 > a1 + 2, msg);
                snprintf(msg, sizeof(msg),
                         "topo em %s: telemetria cabe ate a margem direita",
                         idioma);
                checa(f1 <= W - 7, msg);
            }
        }
        hud_lang_set(HUD_LANG_EN);
    }

    /* Linha do anel equipado na faixa livre da aba MAPA (y = 178). */
    {
        hud_state_t hs;
        memset(&hs, 0, sizeof(hs));
        hs.hearts_max = 8;
        hs.hearts_current = 8;
        hs.rupees = 123;
        hs.ring_count = 12;
        hs.room_id = 0x28;
        hs.ring_id = 0x0B;   /* EXPERT'S RING */
        hs.jogo = 0;
        base_inventario(&st);
        st.hud = &hs;
        st.aba = HUD_ABA_MAPA;
        memset(g_fb, 0, sizeof(g_fb));
        hud_itens_render(g_fb, W, H, &st);
        checa(conta_nao_fundo(10, 178, 50, 186) > 0,
              "render: rotulo ANEL na faixa livre da aba MAPA");
        checa(conta_nao_fundo(50, 178, 312, 186) > 0,
              "render: nome do anel ao lado do rotulo");

        hs.ring_id = -1;
        memset(g_fb, 0, sizeof(g_fb));
        hud_itens_render(g_fb, W, H, &st);
        checa(conta_nao_fundo(50, 178, 312, 186) > 0,
              "render: sem anel ($FF) a linha mostra NENHUM");

        /* sem estado do HUD a linha sai em NENHUM, mas nada quebra */
        st.hud = NULL;
        memset(g_fb, 0, sizeof(g_fb));
        hud_itens_render(g_fb, W, H, &st);
        checa(conta_nao_fundo(10, 178, 50, 186) > 0,
              "render: sem estado do HUD a linha sai em NENHUM, sem quebrar");
    }

    /* hud == NULL na aba MAPA: tem que desenhar o aviso, nao quebrar */
    st.hud = NULL;
    st.aba = HUD_ABA_MAPA;
    hud_itens_render(g_fb, W, H, &st);
    checa(1, "render: aba MAPA sem estado do HUD nao quebra");

    /* ponteiros nulos e framebuffer menor que 320x240 */
    hud_itens_render(NULL, W, H, &st);
    hud_itens_render(g_fb, W, H, NULL);
    hud_itens_render(g_fb, 100, 60, &st);
    checa(1, "render: framebuffer nulo, estado nulo e tela pequena nao quebram");

    (void)conta_cor;

    printf("\n%s (%d falha%s)\n", falhas ? "FALHOU" : "TUDO PASSOU",
           falhas, falhas == 1 ? "" : "s");
    return falhas ? 1 : 0;
}
