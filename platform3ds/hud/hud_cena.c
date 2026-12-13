/*
 * hud_cena.c - ver hud_cena.h.
 *
 * Os valores do estado (coracoes 13/20, 123 rupees, item 15, 12 aneis, FPS 59,
 * 1234 quadros) sao os mesmos usados pelo preview do PC. Se mudar aqui, o
 * hud_preview.bmp muda junto: e o que mantem print e imagem de referencia
 * comparaveis.
 *
 * Nada aqui depende da libctru, entao o mesmo arquivo compila no PC e no 3DS.
 */

#include "hud_cena.h"

#include "oracle_state.h"

#include <string.h>

/* WRAM de mentira: 32 KB, o tamanho de um banco do GBC. Estatico porque a
 * pilha do thread principal no 3DS e pequena. */
static unsigned char g_wram[0x8000];
static GBContext     g_ctx;

/* Layout do andar do dungeon01 do Ages, com 22 salas, copiado do desmonte:
 * fica em w2DungeonLayout, no banco 2 do WRAM, em $DC00. */
static const unsigned char andar_dungeon[64] = {
    0x10,0x00,0x00,0x11,0x00,0x00,0x00,0x00,
    0x00,0x00,0x12,0x13,0x00,0x00,0x00,0x00,
    0x00,0x00,0x14,0x15,0x16,0x00,0x00,0x00,
    0x00,0x17,0x18,0x19,0x1A,0x00,0x00,0x00,
    0x00,0x1B,0x00,0x1C,0x1D,0x1E,0x00,0x00,
    0x00,0x1F,0x00,0x00,0x20,0x21,0x00,0x00,
    0x00,0x22,0x23,0x24,0x25,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
};

/* Salas ja visitadas nesse andar. */
static const int salas_vistas[] = { 0x10, 0x12, 0x22, 0x23, 0x24, 0x19, 0x1E, 0x20 };

/* Caminho que o Link teria feito no overworld, so para acender a trilha na
 * janela 7x7: sala atual 0x74 = coluna 4, linha 7. */
static const int caminho_mundo[] = {
    0x11, 0x1F,                             /* fora da janela  */
    0x42, 0x43, 0x44, 0x54, 0x66, 0x67,     /* trilha          */
    0x64, 0x65, 0x73, 0x74, 0x82, 0x83, 0x92
};

static int monta_mapa(hud_map_t* m)
{
    memset(g_wram, 0, sizeof(g_wram));
    memcpy(g_wram + 0x2C00, andar_dungeon, sizeof(andar_dungeon));  /* banco 2, $DC00 */

    g_wram[0xCC39 - 0xC000] = 0x01;   /* wDungeonIndex          */
    g_wram[0xCC3B - 0xC000] = 0x00;   /* wDungeonFloor          */
    g_wram[0xCC3D - 0xC000] = 0xC9;   /* wDungeonFlagsAddressH  */
    g_wram[0xCC40 - 0xC000] = 0x01;   /* wDungeonNumFloors      */
    g_wram[0xCC41 - 0xC000] = 0x03;   /* wDungeonMapBaseFloor   */
    g_wram[0xCC30 - 0xC000] = 0x1C;   /* wActiveRoom            */
    g_wram[0xC686 - 0xC000] = 0x02;   /* wDungeonMaps: dungeon 1 */

    for (unsigned i = 0; i < sizeof(salas_vistas) / sizeof(salas_vistas[0]); ++i)
        g_wram[0xC900 - 0xC000 + salas_vistas[i]] |= 0x10;   /* bit 4 = visitada */

    memset(&g_ctx, 0, sizeof(g_ctx));
    g_ctx.wram = g_wram;
    return oracle_read_map(&g_ctx, m);
}

static int monta_mundo(hud_world_t* wm)
{
    memset(g_wram, 0, sizeof(g_wram));
    g_wram[0xCC39 - 0xC000] = 0xFF;   /* wDungeonIndex: fora de dungeon */
    g_wram[0xCC2D - 0xC000] = 0x00;   /* wActiveGroup 0 = presente      */
    g_wram[0xCC30 - 0xC000] = 0x74;   /* wActiveRoom                    */

    for (unsigned i = 0; i < sizeof(caminho_mundo) / sizeof(caminho_mundo[0]); ++i)
        g_wram[0xC700 - 0xC000 + caminho_mundo[i]] |= 0x10;  /* bit 4 = visitada */

    memset(&g_ctx, 0, sizeof(g_ctx));
    g_ctx.wram = g_wram;
    return oracle_read_worldmap(&g_ctx, wm);
}

/* Coracoes, rupees, item, aneis e telemetria: iguais nos dois quadros. */
static void base(hud_state_t* st)
{
    memset(st, 0, sizeof(*st));
    st->hearts_current = 13;     /* 13 cheios e 7 vazios de 20        */
    st->hearts_max     = 20;     /* forca as duas fileiras de coracoes */
    st->rupees         = 123;
    st->item_id        = 15;     /* dois digitos dentro da caixa 24x24 */
    st->ring_count     = 12;
    st->ring_id        = 0x0B;   /* EXPERT'S RING: mostra o apostrofo na tela */
    st->fps            = 59;     /* rodape de telemetria como no aparelho */
    st->frames         = 1234u;
    st->audio_dropped  = 0;
}

int hud_cena_dungeon(hud_state_t* st)
{
    base(st);
    st->dungeon_map = 1;
    st->wram_bank   = 3;
    strncpy(st->area_name, "ANCIENT RUINS", sizeof(st->area_name) - 1);

    int ok = monta_mapa(&st->map);
    st->room_id = st->map.valid ? st->map.room_id : 0x1C;
    return ok;
}

int hud_cena_mundo(hud_state_t* st)
{
    base(st);
    st->dungeon_map = 0;
    st->wram_bank   = 0;
    strncpy(st->area_name, "LYNNA CITY", sizeof(st->area_name) - 1);

    int ok = monta_mundo(&st->world);
    st->room_id = st->world.valid ? st->world.room_id : 0x74;
    return ok;
}
