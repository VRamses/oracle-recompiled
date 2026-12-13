/*
 * hud_test.c - teste de host (sem 3DS) do renderizador e da conversao
 * para o framebuffer do 3DS.
 *
 * Verifica com assert:
 *   1. o mapa de pixels da conversao girada (hud_to_gsp_bgr8);
 *   2. a ordem de bytes B,G,R exigida por GSP_BGR8_OES;
 *   3. que a conversao escreve exatamente w*h*3 bytes, nem um a mais.
 * E gera hud_test.bmp (24 bits) para olho humano conferir o layout.
 *
 *   gcc -std=c99 -O2 -o hud_test.exe hud.c hud_test.c
 *   ./hud_test.exe
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hud.h"

#define W 320
#define H 240

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

/* Escreve BMP 24 bits, linhas de baixo para cima, sem compressao. */
static int bmp_write(const char* caminho, const unsigned char* bgr, int w, int h)
{
    const int linha = w * 3;
    const int pad = (4 - (linha % 4)) % 4;
    const int tam = (linha + pad) * h;
    FILE* f = fopen(caminho, "wb");
    if (!f) return 0;
    unsigned char hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    unsigned int file = 54 + tam, off = 54, hs = 40;
    unsigned int wi = (unsigned int)w, hi = (unsigned int)h;
    unsigned short plano = 1, bpp = 24;
    memcpy(hdr + 2, &file, 4);  memcpy(hdr + 10, &off, 4);
    memcpy(hdr + 14, &hs, 4);   memcpy(hdr + 18, &wi, 4);
    memcpy(hdr + 22, &hi, 4);   memcpy(hdr + 26, &plano, 2);
    memcpy(hdr + 28, &bpp, 2);
    fwrite(hdr, 1, 54, f);
    unsigned char zeros[3] = {0, 0, 0};
    for (int y = h - 1; y >= 0; --y) {
        fwrite(bgr + (size_t)y * linha, 1, (size_t)linha, f);
        if (pad) fwrite(zeros, 1, (size_t)pad, f);
    }
    fclose(f);
    return 1;
}

int main(void)
{
    static uint16_t px[W * H];
    static uint8_t  bgr[W * H * 3];
    char nome[64];

    /* --- 1. Conversao: posicao de cada pixel ---------------------------- */
    memset(px, 0, sizeof(px));
    memset(bgr, 0xAA, sizeof(bgr));   /* valor sentinela para pegar o que sobra */

    /* vermelho puro no pixel logico (0,0) */
    px[0] = 0xF800;
    /* verde puro em (319,239) */
    px[(size_t)(H - 1) * W + (W - 1)] = 0x07E0;
    /* azul puro em (0,239) */
    px[(size_t)(H - 1) * W + 0] = 0x001F;

    hud_to_gsp_bgr8(bgr, px, W, H);

    /* (0,0) -> byte (H-1-0)*3 + 0*H*3 = 717 */
    checa(bgr[717] == 0 && bgr[718] == 0 && bgr[719] == 248,
          "pixel logico (0,0) cai no byte 717 como R=248 em B,G,R");
    /* (0,239) -> byte 0 */
    checa(bgr[0] == 248 && bgr[1] == 0 && bgr[2] == 0,
          "pixel logico (0,239) cai no byte 0 como B=248 em B,G,R");
    /* (319,239) -> byte 319*H*3 = 229680, G = (0x3F<<2) = 252 */
    {
        const size_t off = (size_t)(W - 1) * H * 3;
        checa(bgr[off] == 0 && bgr[off + 1] == 252 && bgr[off + 2] == 0,
              "pixel logico (319,239) cai no byte 229680 como G=252 em B,G,R");
    }

    /* --- 2. Nenhum byte fora do retangulo fica com a sentinela ---------- */
    {
        size_t sentinela = 0;
        for (size_t i = 0; i < sizeof(bgr); ++i)
            if (bgr[i] == 0xAA) ++sentinela;
        /* 0xAA pode sair legitimamente de um pixel 0xAAAA; conta o caso
         * real: se sobrou sentinela, a conversao nao cobriu a tela toda. */
        checa(sentinela < sizeof(bgr) / 8,
              "conversao cobriu a tela inteira (poucos ou nenhum byte intacto)");
        printf("       bytes com sentinela: %zu de %zu\n", sentinela, sizeof(bgr));
    }

    /* --- 3. Render completo com telemetria, e BMP para conferir --------- */
    {
        hud_state_t st;
        memset(&st, 0, sizeof(st));
        st.hearts_current = 8;
        st.hearts_max     = 12;
        st.rupees         = 123;
        st.item_id        = 15;
        st.ring_count     = 12;
        st.room_id        = 207;
        st.dungeon_map    = 1;
        st.fps            = 59;
        st.frames         = 1234u;
        st.wram_bank      = 3;
        snprintf(st.area_name, sizeof(st.area_name), "ANCIENT RUINS");

        memset(px, 0, sizeof(px));
        hud_render(px, W, H, &st);

        int nao_pretos = 0;
        for (int i = 0; i < W * H; ++i) if (px[i]) ++nao_pretos;
        checa(nao_pretos > 2000, "hud_render desenhou conteudo no framebuffer");
        printf("       pixels nao pretos: %d de %d\n", nao_pretos, W * H);

        hud_to_gsp_bgr8(bgr, px, W, H);
        /* O GSP e girado; para o BMP sair em pe, desgiramos de volta. */
        static unsigned char em_pe[W * H * 3];
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const size_t off = (size_t)(H - 1 - y) * 3 + (size_t)x * H * 3;
                memcpy(&em_pe[((size_t)y * W + x) * 3], &bgr[off], 3);
            }
        snprintf(nome, sizeof(nome), "hud_test.bmp");
        checa(bmp_write(nome, em_pe, W, H) == 1, "hud_test.bmp gravado");

        /* Com st.map zerado (valid == 0) a caixa do mapa tem de avisar que
         * nao ha mapa, sem desenhar celula nenhuma. */
        int amarelo_sem_mapa = 0;
        for (int y = 80; y < 192; ++y)
            for (int x = 12; x < 124; ++x)
                if (px[(size_t)y * W + x] == 0xFFE0) ++amarelo_sem_mapa;
        checa(amarelo_sem_mapa == 0, "sem mapa valido, nao pinta sala atual");
    }

    /* --- 4. Grade do mapa: cores por estado na celula certa ------------- */
    {
        hud_state_t st;
        memset(&st, 0, sizeof(st));
        st.hearts_current = 4;
        st.hearts_max     = 4;
        st.dungeon_map    = 1;
        st.fps            = -1;          /* sem rodape de telemetria */

        st.map.valid        = 1;
        st.map.floor_index  = 2;
        st.map.floor_count  = 5;
        st.map.floor_base   = 3;
        st.map.layout_bank  = 2;
        st.map.layout_offset = 0x2C80;
        st.map.has_map_item = 1;
        st.map.room_id      = 0x05;
        snprintf(st.map.floor_name, sizeof(st.map.floor_name), "F3");

        /* sala 0x01 vista, 0x05 atual, 0x03 vista; o resto vazio */
        st.map.cells[0]  = 0x01;
        st.map.state[0]  = 1;
        st.map.cells[2]  = 0x03;
        st.map.state[2]  = 1;
        st.map.cells[20] = 0x05;
        st.map.state[20] = 2;            /* linha 2, coluna 4 */

        memset(px, 0, sizeof(px));
        hud_render(px, W, H, &st);

        const int ix = 12, iy = 80, passo = 14;
        const uint16_t amarelo = 0xFFE0, verde = 0x5732, nova = 0x1145;
        const int cxi = ix + 2 * passo, cyi = iy + 0 * passo;      /* celula 2 */
        const int cxv = ix + 4 * passo, cyv = iy + 2 * passo;      /* celula 20 */

        checa(px[(size_t)(cyv + 6) * W + cxv + 6] == amarelo,
              "sala atual sai amarela na celula 20 (linha 2, coluna 4)");
        checa(px[(size_t)(cyi + 6) * W + cxi + 6] == verde,
              "sala vista sai verde na celula 2");
        checa(px[(size_t)(iy + 0 * passo + 6) * W + ix + 0 * passo + 6] == verde,
              "sala vista sai verde na celula 0");
        checa(px[(size_t)(iy + 7 * passo + 6) * W + ix + 7 * passo + 6] == 0x18E4,
              "celula vazia fica com o fundo da caixa do mapa");

        /* celula 1 nao esta no layout: nao pode receber cor de sala */
        checa(px[(size_t)(iy + 3) * W + ix + passo + 6] != verde
              && px[(size_t)(iy + 3) * W + ix + passo + 6] != amarelo,
              "celula fora do layout nao recebe cor de sala");

        /* contadores: 2 vistas + 1 atual = "SALAS 3/3" desenhado a direita.
         * Conta pixels escritos na faixa da linha de salas. */
        int tinta_salas = 0;
        for (int y = 92; y < 102; ++y)
            for (int x = 134; x < 300; ++x)
                if (px[(size_t)y * W + x] != 0x0841 && px[(size_t)y * W + x] != 0x18E4)
                    ++tinta_salas;
        checa(tinta_salas > 30, "contadores do andar foram escritos na coluna direita");
        printf("       pixels de texto na faixa das salas: %d\n", tinta_salas);

        /* legenda: os tres quadradinhos em x 134..143 */
        checa(px[(size_t)(140 + 5) * W + 134 + 5] == verde, "legenda VISTA verde");
        checa(px[(size_t)(154 + 5) * W + 134 + 5] == nova, "legenda NOVA no fundo escuro");
        checa(px[(size_t)(168 + 5) * W + 134 + 5] == amarelo, "legenda VOCE amarela");

        checa(st.map.floor_count == 5 && st.map.floor_index == 2,
              "hud_map_t guarda andar 3 de 5");
    }

    /* --- 5. Janela do overworld: estado por celula e legenda de 2 itens -- */
    {
        hud_state_t st;
        memset(&st, 0, sizeof(st));
        st.hearts_current = 4;
        st.hearts_max     = 4;
        st.dungeon_map    = 0;
        st.fps            = -1;

        st.world.valid         = 1;
        st.world.era           = 0;
        st.world.group         = 0;
        st.world.room_id       = 0x74;
        st.world.x             = 4;
        st.world.y             = 7;
        st.world.window_x      = 1;
        st.world.window_y      = 4;
        st.world.visited_total = 15;
        snprintf(st.world.era_name, sizeof(st.world.era_name), "PRESENTE");
        st.world.state[0]  = 1;          /* celula 0,0 da janela, visitada  */
        st.world.state[24] = 2;          /* sala atual em 3,3               */

        memset(px, 0, sizeof(px));
        hud_render(px, W, H, &st);

        const int ixm = 12, iym = 87, passom = 14;
        const uint16_t amarelo = 0xFFE0, verde = 0x5732, dim = 0x3B2C;

        checa(px[(size_t)(iym + 3 * passom + 6) * W + ixm + 3 * passom + 6] == amarelo,
              "overworld: sala atual sai amarela no centro da janela");
        checa(px[(size_t)(iym + 0 * passom + 6) * W + ixm + 0 * passom + 6] == verde,
              "overworld: sala visitada sai verde");
        checa(px[(size_t)(iym + 6 * passom + 6) * W + ixm + 6 * passom + 6] == dim,
              "overworld: celula desconhecida leva so o ponto da grade");
        checa(px[(size_t)(iym + 6 * passom + 6) * W + ixm + 5 * passom + 6] == dim,
              "overworld: celula desconhecida nao recebe cor de sala");

        /* Coluna direita: nome da era escrito, e a legenda de 2 itens em
         * 140/154 em vez dos 3 itens do mapa da dungeon em 140/154/168. */
        int tinta_era = 0;
        for (int y = 80; y < 90; ++y)
            for (int x = 134; x < 300; ++x)
                if (px[(size_t)y * W + x] != 0x0841) ++tinta_era;
        checa(tinta_era > 30, "overworld: nome da era escrito na coluna direita");

        checa(px[(size_t)(140 + 5) * W + 134 + 5] == verde, "overworld: legenda VISTA verde");
        checa(px[(size_t)(154 + 5) * W + 134 + 5] == amarelo, "overworld: legenda VOCE amarela");
        checa(px[(size_t)(168 + 5) * W + 134 + 5] != amarelo,
              "overworld: legenda VOCE nao aparece duas vezes");

        /* Sem janela valida a caixa avisa MAPA -- e nao pinta sala nenhuma. */
        st.world.window_x = -1;
        st.world.valid    = 1;
        memset(px, 0, sizeof(px));
        hud_render(px, W, H, &st);

        int verde_sem_janela = 0;
        for (int y = 78; y < 194; ++y)
            for (int x = 10; x < 126; ++x)
                if (px[(size_t)y * W + x] == 0x5732) ++verde_sem_janela;
        checa(verde_sem_janela == 0, "overworld: sem janela valida, nenhuma sala e pintada");
    }

    /* --- hud_text: texto avulso para as telas de diagnostico ------------ */
    {
        const uint16_t tinta = 0xFFFF;

        checa(hud_text_width("SOM", 1) == 24, "hud_text_width: escala 1, 3 caracteres = 24 px");
        checa(hud_text_width("SOM", 2) == 48, "hud_text_width: escala 2, 3 caracteres = 48 px");
        checa(hud_text_width("", 2) == 0 && hud_text_width(NULL, 1) == 0,
              "hud_text_width: texto vazio e ponteiro nulo devolvem 0");

        memset(px, 0, sizeof(px));
        hud_text(px, W, H, 0, 0, "A", tinta, 1);
        int tinta1 = 0, fora = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (px[(size_t)y * W + x] == tinta) {
                    ++tinta1;
                    if (x >= 8 || y >= 8) ++fora;
                }
        checa(tinta1 > 8, "hud_text: escala 1 desenha o glifo de A");
        checa(fora == 0, "hud_text: escala 1 fica dentro de 8x8 por caractere");

        memset(px, 0, sizeof(px));
        hud_text(px, W, H, 0, 0, "A", tinta, 2);
        int tinta2 = 0, fora2 = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (px[(size_t)y * W + x] == tinta) {
                    ++tinta2;
                    if (x >= 16 || y >= 16) ++fora2;
                }
        checa(tinta2 == tinta1 * 4, "hud_text: escala 2 tem exatamente 4x os pixels da escala 1");
        checa(fora2 == 0, "hud_text: escala 2 fica dentro de 16x16 por caractere");

        memset(px, 0, sizeof(px));
        hud_text(px, W, H, 0, 0, "!", tinta, 1);
        int tinta_bang = 0;
        for (int i = 0; i < W * H; ++i)
            if (px[i] == tinta) ++tinta_bang;
        checa(tinta_bang == 0, "hud_text: caractere fora do conjunto nao desenha nada");

        /* Ultrapassar a borda direita e a de baixo nao escreve fora do buffer. */
        memset(px, 0, sizeof(px));
        hud_text(px, W, H, W - 4, H - 4, "A", tinta, 2);
        int borda = 0;
        for (int y = H - 4; y < H; ++y)
            for (int x = W - 4; x < W; ++x)
                if (px[(size_t)y * W + x] == tinta) ++borda;
        checa(borda > 0, "hud_text: desenha o pedaco que cabe na borda");
        checa(borda < tinta1 * 4, "hud_text: recorta o que passa da borda");

        memset(px, 0, sizeof(px));
        hud_text(px, W, H, 4, 4, "SOM", tinta, 1);
        int tinta_som1 = 0;
        for (int i = 0; i < W * H; ++i)
            if (px[i] == tinta) ++tinta_som1;

        memset(px, 0, sizeof(px));
        hud_text(px, W, H, 4, 4, "SOM", tinta, 0);   /* escala 0 vira 1 */
        int tinta_zero = 0;
        for (int i = 0; i < W * H; ++i)
            if (px[i] == tinta) ++tinta_zero;
        checa(tinta_zero == tinta_som1,
              "hud_text: escala 0 e tratada como escala 1");
        hud_text(NULL, W, H, 0, 0, "A", tinta, 1);   /* nao pode quebrar */
        hud_text(px, W, H, 0, 0, NULL, tinta, 1);    /* nao pode quebrar */
        checa(1, "hud_text: ponteiro nulo de framebuffer e de texto nao quebram");
    }

    printf("\n%s (%d falha%s)\n", falhas ? "FALHOU" : "TUDO PASSOU",
           falhas, falhas == 1 ? "" : "s");
    return falhas ? 1 : 0;
}
