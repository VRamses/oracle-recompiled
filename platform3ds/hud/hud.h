/*
 * hud.h - HUD renderer for the New 2DS XL BOTTOM screen (320x240, RGB565).
 *
 * Isolated from libctru on purpose: hud.c only knows a uint16_t framebuffer
 * and the state below, so it builds and runs on the PC without a ROM and
 * without a console. hud_preview.c dumps that framebuffer as a 24-bit BMP.
 *
 * Linear layout expected: fb[y * w + x], one RGB565 pixel per uint16_t,
 * row 0 = top of the image. The 3DS backend is the one that translates
 * between this linear form and the rotated GSP framebuffer, plus RGB565
 * byte order (GSP_RGB565_OES).
 */

#ifndef HUD_H
#define HUD_H

#include <stdint.h>

/* --- Paleta (RGB565) -----------------------------------------------------
 * Fica aqui, e nao dentro do hud.c, porque a tela de abas (hud_itens.c)
 * desenha com as mesmas cores. O RGB888 de origem esta no comentario. */
#define HUD_COL_BG          0x0841u  /* ( 10, 10, 14) quase preto          */
#define HUD_COL_PANEL       0x18E4u  /* ( 28, 28, 36) painel escuro        */
#define HUD_COL_BORDER      0x630Eu  /* ( 96, 96,112) moldura cinza        */
#define HUD_COL_TEXT        0xFFFFu  /* (255,255,255) branco               */
#define HUD_COL_TEXT_DIM    0xAD57u  /* (170,170,186) cinza claro          */
#define HUD_COL_HEART_FULL  0xD986u  /* (224, 48, 48) vermelho             */
#define HUD_COL_HEART_EMPTY 0x7BCFu  /* (120,120,120) contorno de coracao  */
#define HUD_COL_RUPEE       0xEEEAu  /* (245,215, 80) dourado              */
#define HUD_COL_RING        0xC51Fu  /* (200,160,255) violeta             */
#define HUD_COL_MAP_ROOM    0x5732u  /* ( 82,230,148) verde, sala vista    */
#define HUD_COL_MAP_NOW     0xFFE0u  /* (255,255,  0) amarelo, sala atual  */
#define HUD_COL_MAP_DIM     0x3B2Cu  /* ( 57,101, 98) contorno de sala nova*/
#define HUD_COL_MAP_NOVA    0x1145u  /* ( 16, 40, 40) fundo de sala nova   */

/* Mapa da dungeon: a grade de 8x8 salas do andar atual, lida do proprio
 * jogo (w2DungeonLayout, WRAM banco 2) e nao de tabela de ROM. */
typedef struct {
  int valid;               /* 1 = desenhar o mapa */
  int dungeon;             /* indice da dungeon (0..15), so para log */
  int floor_index;         /* 0 = primeiro andar do layout */
  int floor_count;         /* wDungeonNumFloors, 1..8 */
  int floor_base;          /* wDungeonMapBaseFloor: 0 faz o primeiro andar se chamar B3 */
  int has_map_item;        /* 1 = o jogo ja deu o mapa desta dungeon */
  int layout_bank;         /* banco de WRAM onde o bloco foi achado, -1 = nao achou */
  int layout_offset;       /* offset linear dentro do WRAM */
  int room_id;             /* wActiveRoom */
  uint8_t cells[64];       /* 0 = sem sala; senao o numero da sala na celula */
  uint8_t state[64];       /* 0 nao visitada, 1 visitada, 2 sala atual */
  char floor_name[4];      /* "B3".."B1", "F1".."F8" */
} hud_map_t;

/* Mapa do overworld (ou Subrosia): janela de 7x7 salas em volta da sala
 * atual, dentro da grade de 16 colunas que o proprio jogo usa (indice da
 * sala = linha * 16 + coluna). Tambem vem do WRAM: bit 4 (visitada) do byte
 * da sala em wGroup0RoomFlags ($C700) ou wGroup1RoomFlags ($C800).
 * No overworld nao se sabe quais celulas tem sala, so quais ja foram
 * visitadas, entao celula desconhecida nao e desenhada. */
#define HUD_WORLD_JANELA 7

typedef struct {
  int valid;               /* 1 = desenhar o mapa */
  int group;               /* wActiveGroup, 0..3, so para log */
  int era;                 /* 0 = presente/mundo, 1 = passado/subrosia */
  int room_id;             /* wActiveRoom */
  int x, y;                /* coluna 0..15 e linha 0..15 na grade */
  int window_x, window_y;  /* canto superior esquerdo da janela 7x7 */
  int visited_total;       /* salas marcadas como visitadas nesta era */
  char era_name[10];       /* "PRESENTE", "PASSADO", "MUNDO", "SUBROSIA" */
  /* 0 desconhecida (nao desenha), 1 visitada, 2 sala atual */
  uint8_t state[HUD_WORLD_JANELA * HUD_WORLD_JANELA];
} hud_world_t;

typedef struct {
  int hearts_current;      /* 0..20 */
  int hearts_max;          /* 1..20 */
  int rupees;              /* 0..999 */
  int item_id;             /* 0..15 */
  int ring_count;          /* 0..99 */
  int ring_id;             /* 0..63 = wActiveRing; -1 = nenhum ($FF) */
  int jogo;                /* 0 = Ages, 1 = Seasons (tabela de nomes) */
  int room_id;             /* 0..255 */
  int dungeon_map;         /* 0 ou 1 */
  char area_name[24];      /* ASCII */
  hud_map_t map;           /* grade do andar atual; map.valid diz se desenha */
  hud_world_t world;       /* janela do overworld; world.valid diz se desenha */

  /* Linha de telemetria do rodape. fps < 0 e status vazio = nao desenha. */
  int fps;
  unsigned frames;
  int wram_bank;
  unsigned audio_dropped;   /* quadros perdidos do DSP desde o boot */
  char status[20];
} hud_state_t;

void hud_render(uint16_t* fb, int w, int h, const hud_state_t* st);

/* Primitivas publicas, para telas que montam layout proprio (hud_itens.c).
 * Recortam contra w/h; retangulo de espessura t desenhado por dentro. */
void hud_fill_rect(uint16_t* fb, int w, int h,
                   int x, int y, int rw, int rh, uint16_t color);
void hud_stroke_rect(uint16_t* fb, int w, int h,
                     int x, int y, int rw, int rh, int t, uint16_t color);

/* Texto avulso com a mesma fonte 8x8 do HUD, em escala 1 (8x8 por caractere)
 * ou maior. Serve para telas de diagnostico no aparelho, que nao tem
 * hud_state_t (teste de video e som). Caractere fora do conjunto embutido
 * desenha nada; nao quebra linha. */
void hud_text(uint16_t* fb, int w, int h, int x, int y, const char* s,
              uint16_t color, int escala);

/* Largura em pixels de hud_text para a escala pedida. */
int hud_text_width(const char* s, int escala);

/* Converte o framebuffer linear RGB565 do hud_render para o formato do
 * framebuffer do 3DS (GSP_BGR8_OES): 3 bytes por pixel, B,G,R, imagem
 * girada 90 graus, com a largura na memoria igual a altura logica (h).
 * Pixel logico (x,y) cai no byte (h - 1 - y) * 3 + x * h * 3. */
void hud_to_gsp_bgr8(uint8_t* fb, const uint16_t* px, int w, int h);

#endif /* HUD_H */
