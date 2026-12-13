/*
 * video_test.c - teste das duas telas E do som do port, sem ROM.
 *
 * Nao existe jogo aqui: os quadros de video sao sinteticos, mas passam pelo
 * MESMO caminho do port (gb_platform_render_frame para a tela de cima e
 * gb_platform_show_hud para a de baixo). No aparelho isso valida de uma vez:
 *   1. orientacao do framebuffer da tela de cima (giro e espelhamento);
 *   2. ordem de cor (vermelho nao pode aparecer como azul);
 *   3. escala 1,5x (240x216 dentro de 400x240) e centralizacao;
 *   4. orientacao, cor e tamanho da tela de baixo com o HUD de verdade
 *      (hud_render + hud_cena, os mesmos arquivos do port);
 *   5. legibilidade de texto na tela de cima e na de baixo;
 *   6. que o ndsp sobe, recebe amostra e nao perde quadro (DROP);
 *   7. que cada canal do som cai no lado certo do fone (panorama);
 *   8. que o backend sobe e sai com START;
 *   9. que existe um segundo nucleo de verdade para a thread do desenho
 *      (estado 11 mede, porque disso depende o quadro de 60 Hz do port).
 *
 * Doze estados, L e R trocam, START sai:
 *   0 tela de cima com o quadro de teste + HUD de dungeon na de baixo
 *   1 quadro de teste + HUD de overworld
 *   2 tela de baixo: menu de itens (aba ITENS)
 *   3 tela de baixo: menu de mapa (aba MAPA)
 *   4 tela de baixo: menu de salvar (aba SALVAR, botao GRAVAR)
 *   5 som: 440 Hz nos dois lados
 *   6 som: 440 Hz so na esquerda
 *   7 som: 440 Hz so na direita
 *   8 som: 1000 Hz nos dois lados
 *   9 som: varredura de um lado para o outro a cada 1 s
 *  10 som: silencio (controle: DROP continua contando)
 *  11 nucleos: quantos nucleos o aparelho entrega de verdade ao port
 *
 * Quadro de teste da tela de cima (160x144 do GBC):
 *   - xadrez de blocos de 8x8 px (viram 12x12 na tela);
 *   - "L" branco no canto superior ESQUERDO;
 *   - quadrados de canto: VD sup.direita, VR inf.esquerda, AZ inf.direita;
 *   - mira vermelha no centro;
 *   - barra R G B W no rodape.
 *
 * Nos estados de som a tela de cima mostra o nome do modo em escala 2
 * (16x16 por caractere, 24x24 na tela), que e o teste de nitidez do texto.
 *
 * Tela de baixo, HUD de 320x240:
 *   - cena de dungeon: mapa 8x8, coracoes 13/20, 123 rupees, item 15,
 *     anel 12, sala 0x1C, "ANCIENT RUINS";
 *   - cena de overworld: janela 7x7, sala 0x74 em X 4 Y 7, "LYNNA CITY".
 *   As duas cenas saem de hud_cena.c, o mesmo arquivo que gera
 *   hud_preview.bmp e hud_mundo.bmp no PC: o print pode ser comparado com
 *   essas imagens.
 */

#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "gbrt.h"
#include "platform_sdl.h"

#include "hud.h"
#include "hud_cena.h"
#include "hud_itens.h"
#include "boot_log.h"

#define GB_W 160
#define GB_H 144

#define BOT_W 320
#define BOT_H 240

/* Cores RGB565 usadas na tela de som. */
#define COR_FUNDO  0x1082u
#define COR_TITULO 0xFFFFu
#define COR_MODO   0xFFE0u
#define COR_OK     0x07E0u
#define COR_ERRO   0xF800u
#define COR_DIM    0xAD57u
#define COR_CAIXA  0x4208u

static uint32_t g_fb[GB_W * GB_H];      /* tela de cima, 0xRRGGBB */
static uint16_t g_hud[BOT_W * BOT_H];   /* tela de baixo, RGB565 linear */
static uint16_t g_top16[GB_W * GB_H];   /* texto da tela de cima, RGB565 */

/* Definido em platform_3ds.c: manda um framebuffer RGB565 320x240 para a tela
 * de baixo pelo mesmo caminho que o HUD do jogo usa. */
void gb_platform_show_hud(const uint16_t* px);

/* Definido em platform_3ds.c: desliga o HUD automatico, para o teste mandar
 * nas duas telas. */
void gb_platform_set_hud_auto(int on);

/* Definido em platform_3ds.c: liga um tom sintetico no anel do ndsp, sem APU.
 * modo 0 desliga. */
void gb_platform_tom(int modo);

/* Definido em platform_3ds.c: 1 se o ndsp inicializou. */
int gb_platform_audio_ok(void);

/* Definido em platform_3ds.c: quadros perdidos do DSP desde o boot. */
unsigned gb_platform_audio_dropped(void);

static inline void px(int x, int y, uint32_t rgb)
{
    if (x < 0 || x >= GB_W || y < 0 || y >= GB_H) return;
    g_fb[y * GB_W + x] = rgb;
}

static void rect(int x0, int y0, int w, int h, uint32_t rgb)
{
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x)
            px(x, y, rgb);
}

static void build_test_frame(void)
{
    const uint32_t dark = 0x282828, light = 0xC8C8C8;
    const uint32_t white = 0xFFFFFF, red = 0xFF0000, green = 0x00FF00, blue = 0x0000FF;

    for (int y = 0; y < GB_H; ++y)
        for (int x = 0; x < GB_W; ++x)
            g_fb[y * GB_W + x] = (((x >> 3) + (y >> 3)) & 1) ? dark : light;

    /* "L" no canto superior esquerdo. */
    rect(0, 0, 2, 24, white);
    rect(0, 0, 24, 2, white);

    /* Cantos coloridos: identificam qualquer giro ou espelho. */
    rect(GB_W - 10, 0, 10, 10, red);
    rect(0, GB_H - 10, 10, 10, green);
    rect(GB_W - 10, GB_H - 10, 10, 10, blue);

    /* Mira no centro. */
    rect(GB_W / 2 - 1, GB_H / 2 - 15, 2, 30, red);
    rect(GB_W / 2 - 15, GB_H / 2 - 1, 30, 2, red);

    /* Barra de cor no rodape: R, G, B, W. */
    rect(0,   GB_H - 4, 40, 4, red);
    rect(40,  GB_H - 4, 40, 4, green);
    rect(80,  GB_H - 4, 40, 4, blue);
    rect(120, GB_H - 4, 40, 4, white);
}

/* --- Tela de baixo: cenas do HUD ---------------------------------------- */

/* Desenha uma das cenas de hud_cena.c na tela de baixo. */
static void mostra_cena(int dungeon)
{
    hud_state_t st;
    if (dungeon) {
        if (!hud_cena_dungeon(&st))
            printf("aviso: cena de dungeon sem mapa (vai mostrar MAPA --)\n");
    } else {
        if (!hud_cena_mundo(&st))
            printf("aviso: cena de mundo sem janela (vai mostrar MAPA --)\n");
    }
    hud_render(g_hud, BOT_W, BOT_H, &st);
    gb_platform_show_hud(g_hud);
    printf("tela de baixo: cena de %s\n", dungeon ? "dungeon" : "overworld");
}

/* --- Tela de baixo: menu de abas (o mesmo do port) ---------------------- */

/* Definido em platform_3ds.c: e o estado que o toque edita. Sem ROM o port nao
 * desenha esta tela (hud_auto = 0), entao quem desenha e este teste, mas o
 * toque continua passando pelo mesmo codigo que roda com o jogo: assim da para
 * conferir no aparelho, sem ROM, se a conta de coordenada do painel esta certa
 * e se a troca de item chega no lugar. */
hud_itens_state_t* gb_platform_itens_state(void);

static hud_state_t g_menu_hud;

static void menu_preenche_falso(hud_itens_state_t* st)
{
    static const uint8_t ids[16] = {
        0x05, 0x03, 0x06, 0x16, 0x17, 0x19, 0x20, 0x21,
        0x22, 0x23, 0x24, 0x0E, 0x15, 0x11, 0x0A, 0x0D
    };

    memcpy(st->slot, ids, sizeof(ids));
    st->slot_valido   = 1;
    st->item_a        = 0x05;
    st->item_b        = 0x20;
    if (st->selecionado < 0) st->selecionado = 6;
    st->save_ok       = 1;
    st->save_pendente = 0;
    st->sram_bytes    = 8192;
    snprintf(st->save_hora, sizeof(st->save_hora), "21:34");
    st->save_contagem = 3;
    hud_cena_dungeon(&g_menu_hud);      /* a aba MAPA le daqui */
    st->hud = &g_menu_hud;
}

static void mostra_menu(int aba)
{
    hud_itens_state_t* st = gb_platform_itens_state();

    if (!st) return;
    if (!st->slot_valido) menu_preenche_falso(st);
    /* aba < 0 = so redesenha, sem forcar a aba: senao o toque do jogador na
     * aba seria desfeito no proximo redesenho. */
    if (aba >= 0) st->aba = aba;
    hud_itens_render(g_hud, BOT_W, BOT_H, st);
    gb_platform_show_hud(g_hud);
    printf("tela de baixo: menu na aba %d (toque na aba, no slot e no A ou B)\n",
           st->aba);
}

/* --- Estados ------------------------------------------------------------- */

typedef enum { TV_DUNGEON, TV_MUNDO, TV_MENU, TV_SOM, TV_NUCLEOS } tv_tipo_t;

typedef struct {
    tv_tipo_t   tipo;
    int         modo;       /* modo do tom em platform_3ds.c, 0 = sem som */
    const char* titulo;     /* tela de baixo, escala 2 (ate 18 caracteres) */
    const char* curto;      /* tela de cima, escala 2 (ate 9 caracteres) */
    const char* dica;       /* tela de baixo, escala 1 */
} tv_estado_t;

static const tv_estado_t ESTADOS[] = {
    { TV_DUNGEON, 0, "HUD DUNGEON",     "DUNGEON",  "MAPA 8X8, CORACOES 13/20, RUPEES 123" },
    { TV_MUNDO,   0, "HUD MUNDO",       "MUNDO",    "JANELA 7X7 EM VOLTA DA SALA ATUAL" },
    { TV_MENU,    HUD_ABA_ITENS,  "MENU ITENS",  "ITENS",  "TOQUE NO SLOT E DEPOIS NO A OU B" },
    { TV_MENU,    HUD_ABA_MAPA,   "MENU MAPA",   "MAPA",   "TOQUE NA ABA ITENS OU SALVAR" },
    { TV_MENU,    HUD_ABA_SALVAR, "MENU SALVAR", "SALVAR", "TOQUE EM GRAVAR: GRAVA O SRAM NO SD" },
    { TV_SOM,     1, "SOM AMBOS 440",   "AMBOS",    "440 HZ NOS DOIS LADOS DO FONE" },
    { TV_SOM,     2, "SOM SO ESQUERDA", "ESQ",      "440 HZ SO NO LADO ESQUERDO" },
    { TV_SOM,     3, "SOM SO DIREITA",  "DIR",      "440 HZ SO NO LADO DIREITO" },
    { TV_SOM,     4, "SOM AMBOS 1000",  "1000HZ",   "AGUDO NOS DOIS LADOS: CHECA ATENUACAO" },
    { TV_SOM,     5, "SOM VARREDURA",   "VARRER",   "TROCA DE LADO A CADA 1 SEGUNDO" },
    { TV_SOM,     6, "SOM SILENCIO",    "SILENCIO", "CONTROLE: MUDO, DROP CONTINUA CONTANDO" },
    { TV_NUCLEOS, 0, "NUCLEOS",         "NUCLEOS",  "IDEAL 2.00X, MINIMO 1.60X" },
};

#define N_ESTADOS ((int)(sizeof(ESTADOS) / sizeof(ESTADOS[0])))

static int g_estado = 0;

static void fundo(uint16_t cor)
{
    for (int i = 0; i < BOT_W * BOT_H; ++i) g_hud[i] = cor;
}

/* Quais lados do fone devem estar tocando neste modo. */
static void lados_do_modo(int modo, int* esq, int* dir)
{
    *esq = *dir = 0;
    switch (modo) {
    case 1: case 4: *esq = *dir = 1; break;
    case 2:         *esq = 1;        break;
    case 3:                *dir = 1; break;
    case 5:         *esq = *dir = 1; break;
    default:                         break;   /* 6 = silencio */
    }
}

static void mostra_som(void)
{
    const tv_estado_t* e = &ESTADOS[g_estado];
    char buf[48];
    int ok = gb_platform_audio_ok();
    int esq = 0, dir = 0;
    lados_do_modo(e->modo, &esq, &dir);

    fundo(COR_FUNDO);
    hud_text(g_hud, BOT_W, BOT_H, 12, 10, "TESTE DE SOM", COR_TITULO, 2);
    hud_text(g_hud, BOT_W, BOT_H, 12, 40, e->titulo, COR_MODO, 2);

    hud_text(g_hud, BOT_W, BOT_H, 12, 74, ok ? "NDSP OK" : "NDSP FALHOU",
             ok ? COR_OK : COR_ERRO, 1);
    snprintf(buf, sizeof(buf), "DROP %u", gb_platform_audio_dropped());
    hud_text(g_hud, BOT_W, BOT_H, 120, 74, buf, COR_TITULO, 1);
    snprintf(buf, sizeof(buf), "MODO %d DE %d", g_estado + 1, N_ESTADOS);
    hud_text(g_hud, BOT_W, BOT_H, 200, 74, buf, COR_DIM, 1);

    /* Duas caixas: o lado que deve soar fica destacado. */
    const int cx[2] = { 20, 180 };
    const int ativo[2] = { esq, dir };
    const char* rot[2] = { "ESQUERDA", "DIREITA" };
    for (int i = 0; i < 2; ++i) {
        uint16_t cor = ativo[i] ? COR_MODO : COR_CAIXA;
        for (int x = cx[i]; x < cx[i] + 120; ++x) {
            for (int y = 100; y < 170; ++y) {
                int borda = (x < cx[i] + 2 || x >= cx[i] + 118 ||
                             y < 102 || y >= 168);
                g_hud[y * BOT_W + x] = borda ? cor : COR_FUNDO;
            }
        }
        if (ativo[i]) {
            /* Tres barras dentro da caixa: "tem som deste lado". */
            for (int b = 0; b < 3; ++b) {
                int y0 = 128 + b * 12;
                for (int y = y0; y < y0 + 6; ++y)
                    for (int x = cx[i] + 16; x < cx[i] + 104; ++x)
                        g_hud[y * BOT_W + x] = COR_MODO;
            }
        }
        hud_text(g_hud, BOT_W, BOT_H, cx[i] + 20, 152, rot[i],
                 ativo[i] ? COR_MODO : COR_DIM, 1);
    }

    hud_text(g_hud, BOT_W, BOT_H, 12, 180, e->dica, COR_TITULO, 1);
    hud_text(g_hud, BOT_W, BOT_H, 12, 200, "L E R: TROCA DE TELA   START: SAI",
             COR_DIM, 1);
    hud_text(g_hud, BOT_W, BOT_H, 12, 216, "Y E X: SO VALEM NO JOGO",
             COR_DIM, 1);

    gb_platform_show_hud(g_hud);
}

/* RGB565 -> 0xRRGGBB, para a tela de cima. */
static uint32_t c565(uint16_t v)
{
    uint32_t r = (v >> 11) & 0x1Fu, g = (v >> 5) & 0x3Fu, b = v & 0x1Fu;
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    return (r << 16) | (g << 8) | b;
}

/* Tela de cima dos estados de som: nome do modo em escala 2, centrado. */
static void topo_do_som(void)
{
    const int cor_fundo = 0x1082, cor_texto = 0xFFFF, cor_som = 0xFFE0;
    const char* s = ESTADOS[g_estado].curto;
    const int escala = 2;
    int larg = hud_text_width(s, escala);
    int alt = 8 * escala;
    int x = (GB_W - larg) / 2;
    int y = (GB_H - alt) / 2 - 20;

    for (int i = 0; i < GB_W * GB_H; ++i) g_top16[i] = (uint16_t)cor_fundo;
    hud_text(g_top16, GB_W, GB_H, x, y, s, (uint16_t)cor_texto, escala);
    hud_text(g_top16, GB_W, GB_H, (GB_W - hud_text_width("SOM", 2)) / 2,
             y - 24, "SOM", (uint16_t)cor_som, 2);
    hud_text(g_top16, GB_W, GB_H, (GB_W - hud_text_width("440 HZ", 1)) / 2,
             y + alt + 12,
             ESTADOS[g_estado].modo == 4 ? "1000 HZ" : "440 HZ",
             (uint16_t)cor_som, 1);

    for (int i = 0; i < GB_W * GB_H; ++i) g_fb[i] = c565(g_top16[i]);
}

/* --- Estado 11: o segundo nucleo existe mesmo? --------------------------
 * O port inteiro depende de uma coisa que o emulador nao prova: que a thread
 * do desenho roda em OUTRO nucleo no aparelho. Se o segundo nucleo nao vier,
 * os dois trabalhos se revezam no mesmo nucleo e o ganho medido no PC some.
 * Este estado responde com numero, sem achismo:
 *   - pede a fatia do nucleo 1 com APT_SetAppCpuTimeLimit(80), a mesma do port;
 *   - tenta criar uma thread em cada nucleo (0, 1 e 2) com o mesmo
 *     threadCreate do port, e mostra OK ou FALHOU;
 *   - roda o mesmo laco uma vez sozinho e uma vez junto com a thread do
 *     nucleo 1, e compara: 2,00x = dois nucleos de verdade, 1,00x = um so.
 * O laco tem dependencia serial de proposito: nao vetoriza e nao pode ser
 * descartado pelo compilador, entao o tempo medido e trabalho de verdade. */

#define TIQUE_POR_US 268u          /* SYSCLK do 3DS: 268 MHz, 268 tiques por us */

static volatile uint32_t g_nuc_soma;
static volatile uint32_t g_nuc_voltas_worker;
static volatile int g_nuc_comecou;

static uint32_t laco_pesado(uint32_t voltas)
{
    uint32_t x = 0x1234567u;
    for (uint32_t i = 0; i < voltas; ++i)
        x = x * 1664525u + 1013904223u;
    return x;
}

static void worker_nucleo(void* arg)
{
    (void)arg;
    g_nuc_comecou = 1;
    g_nuc_soma = laco_pesado(g_nuc_voltas_worker);
}

/* Cria e fecha uma thread no nucleo pedido. 1 = o nucleo aceitou. */
static int nucleo_aceita(int nucleo)
{
    Thread t = threadCreate(worker_nucleo, NULL, 0x2000, 0x30, nucleo, false);
    if (!t) return 0;
    threadJoin(t, U64_MAX);
    threadFree(t);
    return 1;
}

typedef struct {
    Result   apt;              /* resultado de APT_SetAppCpuTimeLimit(80) */
    int      nucleo_ok[3];     /* threadCreate aceitou o nucleo 0, 1 e 2 */
    uint32_t voltas;           /* iteracoes do laco calibradas */
    uint32_t ms_um;            /* laco sozinho */
    uint32_t ms_dois;          /* laco com a thread do nucleo 1 junto */
    uint32_t acel_x100;        /* 200 = 2,00x */
    uint32_t ritmo_x10;        /* mil iteracoes por ms, vezes 10 */
} nucleos_t;

static nucleos_t g_nucleos;

static void mede_nucleos(void)
{
    nucleos_t* r = &g_nucleos;
    memset(r, 0, sizeof(*r));

    /* A mesma fatia de nucleo que o port pede. 0 = o sistema deixou. */
    r->apt = APT_SetAppCpuTimeLimit(80);

    /* Calibra sem chutar o clock do aparelho, mirando um laco de uns 100 ms:
     * 200 mil voltas, regra de tres e mais uma passada. Duas passadas porque a
     * primeira paga cache frio (e a traducao do emulador): medindo so a
     * primeira, o laco saiu com 5 ms em vez dos 100 ms pedidos. */
    uint64_t voltas = 200000ull;
    uint64_t t0 = 0;
    for (int passo = 0; passo < 2; ++passo) {
        t0 = svcGetSystemTick();
        g_nuc_soma = laco_pesado((uint32_t)voltas);
        uint64_t us = (svcGetSystemTick() - t0) / TIQUE_POR_US;
        if (us < 1) us = 1;
        voltas = voltas * 100000ull / us;                  /* 100.000 us = 100 ms */
        if (voltas < 100000ull)   voltas = 100000ull;
        if (voltas > 40000000ull) voltas = 40000000ull;
    }
    r->voltas = (uint32_t)voltas;

    /* Nucleo por nucleo, com o mesmo threadCreate do port. */
    for (int i = 0; i < 3; ++i) r->nucleo_ok[i] = nucleo_aceita(i);

    /* Sozinho: quanto custa o laco. */
    t0 = svcGetSystemTick();
    g_nuc_soma = laco_pesado(r->voltas);
    const uint64_t us_um = (svcGetSystemTick() - t0) / TIQUE_POR_US;

    /* Em paralelo: o laco aqui no nucleo 0 e a mesma conta na thread do 1. */
    g_nuc_voltas_worker = r->voltas;
    g_nuc_comecou = 0;
    Thread t = threadCreate(worker_nucleo, NULL, 0x4000, 0x30, 1, false);
    uint64_t us_dois = 0;
    if (t) {
        while (!g_nuc_comecou) svcSleepThread(1000000ull);   /* espera 1 ms */
        t0 = svcGetSystemTick();
        g_nuc_soma = laco_pesado(r->voltas);
        us_dois = (svcGetSystemTick() - t0) / TIQUE_POR_US;
        threadJoin(t, U64_MAX);
        threadFree(t);
    }

    r->ms_um   = (uint32_t)(us_um / 1000u);
    r->ms_dois = (uint32_t)(us_dois / 1000u);
    if (us_dois > 0) r->acel_x100 = (uint32_t)(us_um * 100u / us_dois);
    if (us_um > 0)
        /* Mil iteracoes por ms com uma casa decimal: 1000 us = 1 ms, entao
         * K iter/ms e o mesmo numero de iteracoes por us. E a regua de
         * trabalho por tempo, a mesma conta em qualquer aparelho. */
        r->ritmo_x10 = (uint32_t)((uint64_t)r->voltas * 10u / us_um);

    boot_log("nucleos: apt 0x%08x, thread no nucleo 0 %d, no 1 %d, no 2 %d",
             (unsigned)r->apt, r->nucleo_ok[0], r->nucleo_ok[1], r->nucleo_ok[2]);
    boot_log("nucleos: %u voltas, 1 nucleo %u ms, 2 nucleos %u ms, aceleracao %u de 200, ritmo %u.%u K iter por ms",
             r->voltas, r->ms_um, r->ms_dois, r->acel_x100,
             r->ritmo_x10 / 10u, r->ritmo_x10 % 10u);
    printf("nucleos: apt 0x%08x, nucleo 0 %d, 1 %d, 2 %d, aceleracao %u de 200\n",
           (unsigned)r->apt, r->nucleo_ok[0], r->nucleo_ok[1], r->nucleo_ok[2],
           r->acel_x100);
}

/* Tela de cima do estado dos nucleos: o veredito em escala 2, que e o teste
 * de nitidez de texto, mais os dois tempos em escala 1. */
static void topo_dos_nucleos(int vale)
{
    const uint16_t fundo = 0x1082, branco = 0xFFFF, amarelo = 0xFFE0;
    const uint16_t bom = 0x07E0, ruim = 0xF800;
    const nucleos_t* r = &g_nucleos;
    char buf[32];

    for (int i = 0; i < GB_W * GB_H; ++i) g_top16[i] = fundo;
    hud_text(g_top16, GB_W, GB_H, (GB_W - hud_text_width("2 NUCLEOS", 1)) / 2,
             22, "2 NUCLEOS", amarelo, 1);
    hud_text(g_top16, GB_W, GB_H, (GB_W - hud_text_width("NUCLEOS", 2)) / 2,
             38, "NUCLEOS", branco, 2);
    hud_text(g_top16, GB_W, GB_H, (GB_W - hud_text_width(vale ? "VALE" : "NAO VALE", 2)) / 2,
             70, vale ? "VALE" : "NAO VALE", vale ? bom : ruim, 2);

    snprintf(buf, sizeof(buf), "%u.%02uX DE 2.00X",
             r->acel_x100 / 100u, r->acel_x100 % 100u);
    hud_text(g_top16, GB_W, GB_H, (GB_W - hud_text_width(buf, 1)) / 2,
             100, buf, branco, 1);

    for (int i = 0; i < GB_W * GB_H; ++i) g_fb[i] = c565(g_top16[i]);
}

/* Tela de baixo do estado dos nucleos: os numeros que respondem a pergunta. */
static void mostra_nucleos(void)
{
    const nucleos_t* r = &g_nucleos;
    const int vale = r->acel_x100 >= 160;   /* 1,60x: acima disso ha paralelismo */
    char buf[48];

    fundo(COR_FUNDO);
    hud_text(g_hud, BOT_W, BOT_H, 12, 8, "TESTE DE NUCLEOS", COR_TITULO, 2);

    snprintf(buf, sizeof(buf), "APT 80: 0X%08X", (unsigned)r->apt);
    hud_text(g_hud, BOT_W, BOT_H, 12, 34, buf, r->apt ? COR_ERRO : COR_DIM, 1);

    snprintf(buf, sizeof(buf), "T0 %s  T1 %s  T2 %s",
             r->nucleo_ok[0] ? "OK" : "FALHOU",
             r->nucleo_ok[1] ? "OK" : "FALHOU",
             r->nucleo_ok[2] ? "OK" : "FALHOU");
    hud_text(g_hud, BOT_W, BOT_H, 12, 52, buf, COR_TITULO, 1);

    snprintf(buf, sizeof(buf), "1 NUCLEO:  %u MS", r->ms_um);
    hud_text(g_hud, BOT_W, BOT_H, 12, 82, buf, COR_DIM, 1);
    snprintf(buf, sizeof(buf), "2 NUCLEOS: %u MS", r->ms_dois);
    hud_text(g_hud, BOT_W, BOT_H, 12, 100, buf, COR_DIM, 1);

    /* Barras do mesmo trabalho: laco sozinho em cima, laco com a thread
     * embaixo. Se as duas terminam juntas, o segundo nucleo trabalhou. */
    {
        const uint32_t maior = (r->ms_um > r->ms_dois ? r->ms_um : r->ms_dois);
        const int x0 = 232, larg = 80;
        const int y[2] = { 82, 100 };
        const uint32_t v[2] = { r->ms_um, r->ms_dois };
        for (int b = 0; b < 2; ++b) {
            int w = maior ? (int)((uint64_t)v[b] * larg / maior) : 0;
            for (int yy = y[b]; yy < y[b] + 8; ++yy)
                for (int xx = x0; xx < x0 + larg; ++xx)
                    g_hud[yy * BOT_W + xx] = (xx < x0 + w) ? COR_MODO : COR_CAIXA;
        }
    }

    snprintf(buf, sizeof(buf), "ACELERACAO %u DE 200", r->acel_x100);
    hud_text(g_hud, BOT_W, BOT_H, 12, 124, buf, vale ? COR_OK : COR_ERRO, 1);

    snprintf(buf, sizeof(buf), "RITMO %u.%u K ITER POR MS",
             r->ritmo_x10 / 10u, r->ritmo_x10 % 10u);
    hud_text(g_hud, BOT_W, BOT_H, 12, 142, buf, COR_DIM, 1);

    hud_text(g_hud, BOT_W, BOT_H, 12, 168, vale ? "VALE" : "NAO VALE",
             vale ? COR_OK : COR_ERRO, 2);
    hud_text(g_hud, BOT_W, BOT_H, 12, 200,
             "SEGUNDO NUCLEO SO VALE ACIMA DE 1.60X", COR_TITULO, 1);
    hud_text(g_hud, BOT_W, BOT_H, 12, 218, "L E R: TROCA   START: SAI", COR_DIM, 1);

    gb_platform_show_hud(g_hud);
}

/* Aplica o estado inteiro: liga ou desliga o tom e redesenha as duas telas. */
static void aplica_estado(int i)
{
    const tv_estado_t* e = &ESTADOS[i];
    g_estado = i;
    if (e->tipo == TV_SOM) {
        gb_platform_tom(e->modo);
        topo_do_som();
        mostra_som();
    } else if (e->tipo == TV_MENU) {
        gb_platform_tom(0);
        build_test_frame();
        mostra_menu(e->modo);
    } else if (e->tipo == TV_NUCLEOS) {
        gb_platform_tom(0);
        /* Avisa antes de medir: a medicao segura o laco por ate meio segundo,
         * e sem este aviso a tela parece travada. */
        fundo(COR_FUNDO);
        hud_text(g_hud, BOT_W, BOT_H, 12, 8, "TESTE DE NUCLEOS", COR_TITULO, 2);
        hud_text(g_hud, BOT_W, BOT_H, 12, 40, "MEDINDO, O LACO PARA POR 1 S", COR_MODO, 1);
        gb_platform_show_hud(g_hud);
        mede_nucleos();
        topo_dos_nucleos(g_nucleos.acel_x100 >= 160);
        mostra_nucleos();
    } else {
        gb_platform_tom(0);
        build_test_frame();
        mostra_cena(e->tipo == TV_DUNGEON);
    }
    printf("estado %d: %s\n", i, e->titulo);
}

int main(int argc, char** argv)
{
    (void)argc; (void)argv;

    if (!gb_platform_init(1)) return 1;
    gb_platform_set_title("oracle video e som");
    gb_platform_set_hud_auto(0);        /* as duas telas sao deste teste */
    /* Num .cia nao ha terminal: esta linha e a unica prova, no cartao, de que
     * o log que esta ali veio do teste e nao do jogo. */
    boot_log("app: teste de video e som, 12 estados");

    printf("\nteste de video e som do port Oracle\n");
    printf("tela de cima: quadro 160x144 -> 240x216 (1,5x)\n");
    printf("  L branco: canto sup. ESQUERDO\n");
    printf("  cantos: VD sup.dir, VR inf.esq, AZ inf.dir\n");
    printf("  mira vermelha no centro, rodape R G B W\n");
    printf("tela de baixo: HUD do port, 320x240\n");
    printf("  estados 0 e 1: cena de dungeon e de overworld\n");
    printf("  estados 2 a 4: menu de itens, mapa e salvar\n");
    printf("  estados 5 a 10: tom sintetico no ndsp, sem APU\n");
    printf("  estado 11: quantos nucleos o aparelho entrega de verdade\n");
    printf("R: proximo estado   L: estado anterior   START sai\n");

    aplica_estado(0);

    uint64_t proximo_som = 0;
    uint32_t anterior = 0;
    while (gb_platform_poll_events(NULL)) {
        /* gb_platform_poll_events ja chamou hidScanInput: aqui so se le o
         * estado. A deteccao de borda e feita na mao porque chamar
         * hidKeysDown() depois de um segundo hidScanInput no mesmo quadro
         * devolveria zero. */
        uint32_t k = hidKeysHeld();
        uint32_t novos = k & ~anterior;
        anterior = k;

        if (novos & KEY_R) {
            aplica_estado((g_estado + 1) % N_ESTADOS);
            proximo_som = 0;
        }
        if (novos & KEY_L) {
            aplica_estado((g_estado + N_ESTADOS - 1) % N_ESTADOS);
            proximo_som = 0;
        }

        /* Nos estados de som a tela de baixo mostra o DROP, que muda: redesenha
         * 5 vezes por segundo. As telas de HUD ficam paradas. Na do menu o
         * redesenho tambem e preciso, porque o toque muda a tela: 10 vezes por
         * segundo, como no port. */
        if (ESTADOS[g_estado].tipo == TV_SOM) {
            uint64_t agora = osGetTime();
            if (agora >= proximo_som) {
                mostra_som();
                proximo_som = agora + 200;
            }
        } else if (ESTADOS[g_estado].tipo == TV_MENU) {
            uint64_t agora = osGetTime();
            if (agora >= proximo_som) {
                mostra_menu(-1);
                proximo_som = agora + 100;
            }
        }

        gb_platform_render_frame(g_fb);
        gb_platform_vsync();
    }

    gb_platform_shutdown();
    return 0;
}
