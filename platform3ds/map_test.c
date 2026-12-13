/*
 * map_test.c - teste de host (sem 3DS) da leitura do mapa da dungeon.
 *
 * O teste fabrica um GBContext cujo ctx->wram contem o que o jogo teria em
 * RAM ao andar por uma dungeon: o bloco de 0x40 bytes do andar em
 * w2DungeonLayout (WRAM banco 2, $dc00), os bytes de wDungeonIndex/Floor/
 * NumFloors/MapBaseFloor/FlagsAddress, wActiveRoom e os bits de sala
 * visitada em wGroup4/5RoomFlags.
 *
 * Os blocos de andar usados como dado real vieram do desmonte:
 *   Ages    data/ages/dungeonLayouts.s    dungeon01Layout (1 andar, 22 salas)
 *   Seasons data/seasons/dungeonLayouts.s dungeon06Layout (5 andares; o 3o,
 *                                         salas $c8-$d0, com 9 salas)
 * e os metadados (andares, base, vetor de flags) de data/<jogo>/dungeonData.s.
 *
 * O que ele prova: achar o bloco no banco certo, o cache de banco, a
 * auto-correcao quando o bloco nao esta no banco esperado, o estado de cada
 * sala (atual/vista/nova), o nome do andar e os portoes de sanidade.
 * O que ele NAO prova: que o jogo de verdade grava isso nesses enderecos -
 * isso so o aparelho prova, com o print da tela de baixo.
 *
 *   gcc -std=c99 -O2 -o map_test_ages.exe map_test.c oracle_state.c
 *   gcc -std=c99 -O2 -DORACLE_GAME_SEASONS=1 -o map_test_seasons.exe ...
 *   ./map_test_ages.exe && ./map_test_seasons.exe
 */

#include <stdio.h>
#include <string.h>
#include "gbrt.h"
#include "oracle_state.h"
#include "hud/hud.h"

#if defined(ORACLE_GAME_SEASONS)
/* ---------------- Seasons ---------------- */
#define A_DUNGEON   0xCC55
#define A_FLOOR     0xCC57
#define A_FLAGSH    0xCC59
#define A_FLOORS    0xCC5C
#define A_BASE      0xCC5D
#define A_MAPS      0xC67E
#define A_ROOM      0xCC4C
#define A_GROUP     0xCC49
#define A_HEARTS_CUR 0xC6A2
#define A_HEARTS_MAX 0xC6A3
#define ERA0        "MUNDO"
#define ERA1        "SUBROSIA"
#define NOME_JOGO   "SEASONS"

/* dungeon06Layout, 3o andar (indice 2 de 5) */
static const unsigned char ANDAR[64] = {
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0xC8,0xC9,0xCA,0x00,0x00,0x00,
    0x00,0x00,0xCB,0xCC,0xCD,0x00,0x00,0x00,
    0x00,0x00,0xCE,0xCF,0xD0,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
#define DUNGEON_IDX  0x06
#define SALA_ATUAL   0xCC         /* linha 3, coluna 3 */
#define SALA_ATUAL_I 27
#define VISITADAS    0xC8, 0xCA, 0xD0
#define VISITADAS_I  18, 20, 36
#define SALAS_TOTAL  9
#define ANDAR_INDICE 2
#define ANDAR_TOTAL  5
#define ANDAR_BASE   3
#define NOME_ANDAR   "F3"
#else
/* ---------------- Ages ---------------- */
#define A_DUNGEON   0xCC39
#define A_FLOOR     0xCC3B
#define A_FLAGSH    0xCC3D
#define A_FLOORS    0xCC40
#define A_BASE      0xCC41
#define A_MAPS      0xC686
#define A_ROOM      0xCC30
#define A_GROUP     0xCC2D
#define A_HEARTS_CUR 0xC6AA
#define A_HEARTS_MAX 0xC6AB
#define ERA0        "PRESENTE"
#define ERA1        "PASSADO"
#define NOME_JOGO   "AGES"

/* dungeon01Layout, unico andar */
static const unsigned char ANDAR[64] = {
    0x10,0x00,0x00,0x11,0x00,0x00,0x00,0x00,
    0x00,0x00,0x12,0x13,0x00,0x00,0x00,0x00,
    0x00,0x00,0x14,0x15,0x16,0x00,0x00,0x00,
    0x00,0x17,0x18,0x19,0x1A,0x00,0x00,0x00,
    0x00,0x1B,0x00,0x1C,0x1D,0x1E,0x00,0x00,
    0x00,0x1F,0x00,0x00,0x20,0x21,0x00,0x00,
    0x00,0x22,0x23,0x24,0x25,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};
#define DUNGEON_IDX  0x01
#define SALA_ATUAL   0x1C         /* linha 4, coluna 3 */
#define SALA_ATUAL_I 35
#define VISITADAS    0x10, 0x12, 0x25
#define VISITADAS_I  0, 10, 52
#define SALAS_TOTAL  22
#define ANDAR_INDICE 0
#define ANDAR_TOTAL  1
#define ANDAR_BASE   3
#define NOME_ANDAR   "F1"
#endif

#define WRAM_SIZE 0x8000
/* Onde o bloco do andar cai no vetor linear: banco 2 + $dc00-relative +
 * andar * 0x40, que e o que getDungeonLayoutAddress faz. */
#define OFF_ANDAR (0x2C00 + ANDAR_INDICE * 0x40)

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static void w8(unsigned char* wram, int addr, int val)
{
    wram[addr - 0xC000] = (unsigned char)val;
}

static void vr(unsigned char* wram, int addr, int val)
{
    wram[addr - 0xC000] |= (unsigned char)val;
}

int main(void)
{
    static unsigned char wram[WRAM_SIZE];
    static const int visitadas[] = { VISITADAS };
    static const int visitadas_i[] = { VISITADAS_I };
    GBContext ctx;
    hud_map_t m;

    printf("== %s ==\n", NOME_JOGO);
    memset(&ctx, 0, sizeof(ctx));

    /* --- Cenario normal ------------------------------------------------- */
    memset(wram, 0, sizeof(wram));
    memcpy(wram + OFF_ANDAR, ANDAR, sizeof(ANDAR));
    w8(wram, A_DUNGEON, DUNGEON_IDX);
    w8(wram, A_FLOOR,   ANDAR_INDICE);
    w8(wram, A_FLOORS,  ANDAR_TOTAL);
    w8(wram, A_BASE,    ANDAR_BASE);
    w8(wram, A_FLAGSH,  0xC9);
    w8(wram, A_ROOM,    SALA_ATUAL);
    for (unsigned i = 0; i < sizeof(visitadas) / sizeof(visitadas[0]); ++i)
        vr(wram, 0xC900 + visitadas[i], 0x10);
    vr(wram, A_MAPS, 1 << DUNGEON_IDX);
    ctx.wram = wram;

    checa(oracle_read_map(&ctx, &m) == 1, "leu o mapa do andar");
    checa(m.valid == 1, "hud_map_t.valid == 1");
    checa(m.layout_bank == 2, "achou o bloco no banco 2 de WRAM");
    checa(m.layout_offset == OFF_ANDAR, "offset linear do bloco do andar no banco 2");
    checa(m.floor_index == ANDAR_INDICE, "indice do andar");
    checa(m.floor_count == ANDAR_TOTAL, "total de andares");
    checa(strcmp(m.floor_name, NOME_ANDAR) == 0, "nome do andar " NOME_ANDAR);
    checa(m.room_id == SALA_ATUAL, "sala atual");
    checa(m.has_map_item == 1, "mapa obtido (bit em wDungeonMaps)");
    checa(m.cells[SALA_ATUAL_I] == SALA_ATUAL, "grade tem a sala atual na celula");

    {
        int total = 0, atuais = 0, vistas = 0, novas = 0, vazias_com_estado = 0;
        for (int i = 0; i < 64; ++i) {
            if (!m.cells[i]) {
                if (m.state[i] != 0) ++vazias_com_estado;
                continue;
            }
            ++total;
            if (m.state[i] == 2) ++atuais;
            else if (m.state[i] == 1) ++vistas;
            else ++novas;
        }
        printf("       salas: %d, vistas: %d, atuais: %d, novas: %d\n",
               total, vistas, atuais, novas);
        checa(total == SALAS_TOTAL, "contagem de salas do andar");
        checa(atuais == 1, "exatamente uma sala marcada como atual");
        checa(vistas == 3, "tres salas visitadas");
        checa(novas == total - 4, "o resto fica como nao visitada");
        checa(vazias_com_estado == 0, "celula vazia nunca tem estado");
    }
    for (unsigned i = 0; i < sizeof(visitadas_i) / sizeof(visitadas_i[0]); ++i) {
        char txt[64];
        snprintf(txt, sizeof(txt), "sala 0x%02X na celula %d tem estado >= 1",
                 visitadas[i], visitadas_i[i]);
        checa(m.state[visitadas_i[i]] >= 1, txt);
    }

    /* --- Sala visitada no vetor wGroup5RoomFlags ($ca00) ---------------- */
    w8(wram, A_FLAGSH, 0xCA);
    w8(wram, 0xC900 + visitadas[0], 0x00);       /* limpa o C9 */
    w8(wram, 0xCA00 + visitadas[0], 0x10);       /* marca no CA */
    checa(oracle_read_map(&ctx, &m) == 1, "leu o mapa com flags em $ca00");
    checa(m.state[visitadas_i[0]] == 1, "sala vista em wGroup5RoomFlags");
    w8(wram, A_FLAGSH, 0xC9);
    w8(wram, 0xCA00 + visitadas[0], 0x00);
    vr(wram, 0xC900 + visitadas[0], 0x10);

    /* --- cache + auto-correcao: bloco muda de banco -------------------- */
    memset(wram + OFF_ANDAR, 0, sizeof(ANDAR));
    memcpy(wram + 4 * 0x1000 + 0xC00 + ANDAR_INDICE * 0x40, ANDAR, sizeof(ANDAR));
    checa(oracle_read_map(&ctx, &m) == 1, "achou o bloco depois de mudar de banco");
    checa(m.layout_bank == 4, "reportou o banco novo (4), nao o do cache");
    checa(m.layout_offset == 4 * 0x1000 + 0xC00 + ANDAR_INDICE * 0x40, "offset linear do banco 4");
    memcpy(wram + OFF_ANDAR, ANDAR, sizeof(ANDAR));   /* volta ao normal */
    memset(wram + 4 * 0x1000 + 0xC00 + ANDAR_INDICE * 0x40, 0, sizeof(ANDAR));
    checa(oracle_read_map(&ctx, &m) == 1 && m.layout_bank == 2,
          "volta ao banco 2 quando o bloco esta la");

    /* --- Portoes de sanidade ------------------------------------------ */
    checa(oracle_read_map(NULL, &m) == 0, "ctx nulo nao entra em panico");
    checa(m.valid == 0, "ctx nulo deixa valid == 0");
    checa(oracle_read_map(&ctx, NULL) == 0, "hud_map_t nulo devolve 0");

    w8(wram, A_DUNGEON, 0xFF);
    checa(oracle_read_map(&ctx, &m) == 0, "overworld (indice 0xFF) nao tem mapa");
    w8(wram, A_DUNGEON, DUNGEON_IDX);

    w8(wram, A_FLOORS, 9);
    checa(oracle_read_map(&ctx, &m) == 0, "9 andares e recusado");
    w8(wram, A_FLOORS, ANDAR_TOTAL);

    w8(wram, A_FLAGSH, 0x77);
    checa(oracle_read_map(&ctx, &m) == 0, "vetor de flags estranho e recusado");
    w8(wram, A_FLAGSH, 0xC9);

    w8(wram, A_FLOOR, 7);
    checa(oracle_read_map(&ctx, &m) == 0, "andar fora da faixa e recusado");
    w8(wram, A_FLOOR, ANDAR_INDICE);

    /* --- WRAM de lixo: nao pode inventar mapa -------------------------- */
    {
        static unsigned char lixo[WRAM_SIZE];
        memset(lixo, 0xAA, sizeof(lixo));
        w8(lixo, A_DUNGEON, DUNGEON_IDX);
        w8(lixo, A_FLOOR, ANDAR_INDICE);
        w8(lixo, A_FLOORS, ANDAR_TOTAL);
        w8(lixo, A_BASE, ANDAR_BASE);
        w8(lixo, A_FLAGSH, 0xC9);
        w8(lixo, A_ROOM, SALA_ATUAL);
        GBContext c2;
        memset(&c2, 0, sizeof(c2));
        c2.wram = lixo;
        checa(oracle_read_map(&c2, &m) == 0, "WRAM de lixo nao vira mapa");
    }

    /* --- Mapa do overworld: janela 7x7 em volta da sala atual -----------
     * O indice da sala anda em passo 16 (linha * 16 + coluna) em qualquer
     * era, dimensao de mundo so limita quais celulas existem. A sala 0x53
     * e coluna 3, linha 5; a janela de 7x7 comeca em X 0, Y 2. */
    {
        static unsigned char w2[WRAM_SIZE];
        GBContext c3;
        hud_world_t wm;
        hud_state_t stw;

        memset(&c3, 0, sizeof(c3));
        memset(w2, 0, sizeof(w2));
        c3.wram = w2;

        w8(w2, A_DUNGEON, 0xFF);        /* overworld */
        w8(w2, A_GROUP, 0);
        w8(w2, A_ROOM, 0x53);
        w8(w2, 0xC700 + 0x33, 0x10);    /* coluna 3, linha 3 */
        w8(w2, 0xC700 + 0x43, 0x12);    /* linha 4, com outro bit ligado */
        w8(w2, 0xC700 + 0x53, 0x10);    /* a propria sala */

        checa(oracle_read_worldmap(&c3, &wm) == 1, "leu a janela do overworld");
        checa(wm.valid == 1, "hud_world_t.valid == 1");
        checa(wm.era == 0 && wm.group == 0, "grupo par e era 0");
        checa(strcmp(wm.era_name, ERA0) == 0, "nome da era " ERA0);
        checa(wm.room_id == 0x53, "guardou o numero da sala");
        checa(wm.x == 3 && wm.y == 5, "sala 0x53 cai na coluna 3, linha 5");
        checa(wm.window_x == 0 && wm.window_y == 2, "janela ancorada em 0,2");
        checa(wm.visited_total == 3, "tres salas visitadas na era");
        checa(wm.state[3 * HUD_WORLD_JANELA + 3] == 2, "sala atual no centro da janela");
        checa(wm.state[1 * HUD_WORLD_JANELA + 3] == 1, "sala de cima visitada");
        checa(wm.state[2 * HUD_WORLD_JANELA + 3] == 1, "sala do meio visitada");
        checa(wm.state[0] == 0, "celula fora da trilha fica desconhecida");

        /* Estado completo: o HUD recebe a janela no lugar do mapa de dungeon. */
        w8(w2, A_HEARTS_MAX, 0x20);
        w8(w2, A_HEARTS_CUR, 0x20);
        checa(oracle_read_hud_state(&c3, &stw) != 0, "oracle_read_hud_state roda no overworld");
        checa(stw.dungeon_map == 0 && stw.map.valid == 0,
              "overworld nao inventa mapa de dungeon");
        checa(stw.world.valid == 1 && stw.world.visited_total == 3,
              "janela do mundo chega preenchida no hud_state_t");

        /* Era pelo grupo impar: vetor $C800, e o $C700 nao pode vazar. */
        w8(w2, A_GROUP, 1);
        checa(oracle_read_worldmap(&c3, &wm) == 1, "leu a janela na era 1");
        checa(wm.era == 1, "grupo impar e era 1");
        checa(strcmp(wm.era_name, ERA1) == 0, "nome da era " ERA1);
        checa(wm.visited_total == 0, "flags da outra era nao vazam");

        w8(w2, 0xC800 + 0x53, 0x10);
        checa(oracle_read_worldmap(&c3, &wm) == 1 && wm.visited_total == 1,
              "flag em $C800 conta na era 1");

#if !defined(ORACLE_GAME_SEASONS)
        /* Ages: no passado, $C8F0-$C8F5 sao posicoes de vinha, nao flags. */
        w8(w2, 0xC800 + 0xF0, 0x10);
        w8(w2, 0xC800 + 0xF5, 0x10);
        checa(oracle_read_worldmap(&c3, &wm) == 1 && wm.visited_total == 1,
              "posicoes de vinha do passado nao contam como sala visitada");
#endif

        /* Cantos da grade: a janela encosta e nao sai do mapa. */
        w8(w2, A_GROUP, 0);
        w8(w2, A_ROOM, 0x00);
        checa(oracle_read_worldmap(&c3, &wm) == 1 && wm.window_x == 0 && wm.window_y == 0,
              "sala 0x00 ancorada em 0,0");
        checa(wm.x == 0 && wm.y == 0 && wm.state[0] == 2,
              "sala 0x00 no canto superior esquerdo da janela");

        w8(w2, A_ROOM, 0xFF);
        checa(oracle_read_worldmap(&c3, &wm) == 1 && wm.window_x == 9 && wm.window_y == 9,
              "sala 0xFF ancorada em 9,9");
        checa(wm.x == 15 && wm.y == 15 &&
              wm.state[6 * HUD_WORLD_JANELA + 6] == 2,
              "sala 0xFF no canto inferior direito da janela");

        /* Grade inteira visitada: a contagem vai ate 256, sem portao falso. */
        for (int i = 0; i < 256; ++i) w8(w2, 0xC700 + i, 0x10);
        w8(w2, A_ROOM, 0x80);
        checa(oracle_read_worldmap(&c3, &wm) == 1 && wm.visited_total == 256,
              "256 salas visitadas contam 256");

        /* Portoes de sanidade do overworld. */
        w8(w2, A_DUNGEON, 0x03);
        checa(oracle_read_worldmap(&c3, &wm) == 0, "dentro de dungeon nao tem janela do mundo");
        w8(w2, A_DUNGEON, 0xFF);

        w8(w2, A_GROUP, 4);
        checa(oracle_read_worldmap(&c3, &wm) == 0, "grupo 4 (dungeon) e recusado");
        w8(w2, A_GROUP, 0);

        checa(oracle_read_worldmap(NULL, &wm) == 0, "mundo: ctx nulo devolve 0");
        checa(oracle_read_worldmap(&c3, NULL) == 0, "mundo: hud_world_t nulo devolve 0");
    }

    /* --- Abertura do jogo: dungeon em $00 ainda e mundo -----------------
     * Medido no PyBoy em 11/12/2026: o jogo comeca com wDungeonIndex em $00 e
     * so escreve $FF quando a cena inicial termina. Com o portao antigo (so
     * $FF valia como mundo) a aba MAPA dizia "SEM MAPA NESTA SALA" em ROOM 138,
     * que e sala de mundo, nos primeiros minutos do Ages. */
    {
        static unsigned char w3[WRAM_SIZE];
        GBContext c4;
        hud_world_t wm;
        hud_state_t stw;

        memset(&c4, 0, sizeof(c4));
        memset(w3, 0, sizeof(w3));
        c4.wram = w3;

        w8(w3, A_DUNGEON, 0x00);
        w8(w3, A_GROUP, 0);
        w8(w3, A_ROOM, 0x8A);
        w8(w3, 0xC700 + 0x8A, 0x10);

        checa(oracle_read_worldmap(&c4, &wm) == 1, "abertura com dungeon $00 ainda e mundo");
        checa(wm.valid == 1 && wm.room_id == 0x8A && wm.x == 10 && wm.y == 8,
              "sala 0x8A cai na coluna 10, linha 8");
        checa(wm.visited_total == 1, "a propria sala conta como visitada");

        w8(w3, A_HEARTS_MAX, 0x20);
        w8(w3, A_HEARTS_CUR, 0x20);
        checa(oracle_read_hud_state(&c4, &stw) != 0, "estado do HUD roda na abertura");
        checa(stw.dungeon_map == 0 && stw.world.valid == 1,
              "abertura cai no ramo do mundo, nao no mapa de dungeon");

        /* Dentro de dungeon de verdade (grupo 4 a 7) o ramo tem de ser o outro,
         * mesmo com o byte de dungeon em $00. */
        w8(w3, A_GROUP, 4);
        checa(oracle_read_hud_state(&c4, &stw) != 0 && stw.dungeon_map == 1,
              "grupo 4 e dungeon mesmo com o byte em $00");
    }

    /* --- Estado chega no hud_state_t completo -------------------------- */
    checa(oracle_read_hud_state(&ctx, &(hud_state_t){0}) != 0,
          "oracle_read_hud_state roda sem quebrar");

    printf("\n%s (%d falha%s)\n", falhas ? "FALHOU" : "TUDO PASSOU",
           falhas, falhas == 1 ? "" : "s");
    return falhas ? 1 : 0;
}
