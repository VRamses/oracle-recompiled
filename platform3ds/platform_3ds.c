/*
 * platform_3ds.c - Nintendo 3DS backend for the gb-recompiled runtime.
 *
 * Implements the platform_sdl.h contract + the GBPlatformCallbacks struct
 * from gbrt.h, against libctru (devkitARM toolchain). Plain C.
 *
 * libctru subsystems used:
 *   <3ds.h> umbrella - gfx (top-screen framebuffer), hid (buttons),
 *   ndsp (audio), apt (app lifecycle), sdmc (file I/O via newlib stdio).
 *
 * The 3DS top screen is 400x240. Its framebuffer is stored rotated 90°
 * (column-major, 240 tall in memory) - see fb_plot() below. The GB image is
 * blitted scaled to the top screen: 240x216 at (80,12) for the native 160-wide
 * window (3/2), or 400x240 at (0,0) for the wide 240-wide window (5/3).
 */

#include "platform_sdl.h"   /* the contract */
#include "gbrt.h"           /* GBContext + GBPlatformCallbacks */
#include "ppu.h"            /* GBPPU for save-state */
#include "audio.h"          /* gb_audio_configure: filtro e taxa de saida */
#include "hud/hud.h"        /* HUD da tela de baixo */
#include "hud/hud_i18n.h"   /* idioma do texto do painel */
#include "hud/hud_itens.h"  /* abas ITENS/MAPA/SALVAR com toque */
#include "hud/hud_ages.h"   /* tela de baixo nova do Ages (ALBW) */
#include "hud/hud_item_names.h" /* nome do item pelo id, vindo do disassembly */
#include "hud/hud_item_icons.h" /* icones 16x16 autenticos do HUD do topo */
#include "hud/hud_log.h"    /* painel do log de boot na tela de baixo */
#include "hud/hud_splash.h" /* triforce da tela de abertura */
#include "oracle_state.h"   /* leitura do WRAM para o HUD */
#include "sram.h"           /* save de bateria no cartao SD */
#include "boot_log.h"       /* marcos do boot em sdmc:/gbrt-boot.log */
#include "control_bridge.h" /* modelo de controle ALBW do Ages */

#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>   /* mkdir */
#include <time.h>       /* gmtime_r: hora do ultimo save no cartao SD */

/* A tela de baixo tem dois desenhos possiveis, escolhidos em tempo de
 * compilacao: o Ages usa a tela nova (hud_ages.c, estilo ALBW com a paleta do
 * menu Start do Ages); o Seasons continua com as quatro abas antigas. */
static void baixo_desenha(uint16_t* fb, int w, int h,
                          const hud_itens_state_t* st)
{
#if ORACLE_JOGO
    hud_itens_render(fb, w, h, st);
#else
    hud_ages_render(fb, w, h, st);
#endif
}

#include <3ds.h>
#include <3ds/services/ptmsysm.h>   /* RTC do aparelho em ms desde 2000 */

/* --- Joypad globals required by the contract --------------------------- */
uint8_t g_joypad_buttons = 0xFF;  /* active low: Start, Select, B, A */
uint8_t g_joypad_dpad    = 0xFF;  /* active low: Down, Up, Left, Right */

#define GB_W GBRT_VIEW_W
#define GB_H 144
#define TOP_W 400
#define TOP_H 240

/* Geometria da tela de cima. A tela de cima e 400x240 e o GBC tem pixel de 1:1;
 * as duas janelas usam a mesma razao nos dois eixos, entao nao ha distorcao
 * geometrica. O pixel nativo vira blocos de 2 ou 1 px por eixo nas duas janelas
 * (nativa 3/2 e larga 5/3): nao da para dizer que todo pixel sai quadrado.
 *
 * Janela nativa (GBRT_VIEW_W=160): 3/2 = 240x216 em (80,12), com borda preta dos
 * dois lados (80 px nas laterais e 12 px em cima e embaixo).
 *
 * Janela larga (GBRT_VIEW_W=240): 5/3 = 400x240 exatos, tela cheia. 240 colunas
 * do PPU viram 400 de destino e as 144 linhas viram 240; e a unica razao que
 * enche 400x240 sem distorcer: 160 colunas a 2,5x dariam 400 de largura mas 360
 * de altura. */
#if GB_W == 240
#define SCALE_NUM 5
#define SCALE_DEN 3
#else
#define SCALE_NUM 3
#define SCALE_DEN 2
#endif
#define DST_W (GB_W * SCALE_NUM / SCALE_DEN)   /* 240 ou 400 */
#define DST_H (GB_H * SCALE_NUM / SCALE_DEN)   /* 216 ou 240 */
#if (DST_W > TOP_W) || (DST_H > TOP_H)
#error "geometria da tela de cima nao cabe em 400x240"
#endif

static GBContext* g_ctx   = NULL;
static int        g_off_x = (TOP_W - DST_W) / 2;   /* 80 ou 0 */
static int        g_off_y = (TOP_H - DST_H) / 2;   /* 12 ou 0 */
static int        g_quit  = 0;

/* Tabelas de amostragem: destino -> pixel de origem. Construidas uma vez. */
static int16_t g_lut_x[DST_W];
static int16_t g_lut_y[DST_H];
static int     g_lut_ready = 0;

/* Estado da tela de baixo. Declarado aqui porque o loop de video usa. */
static unsigned g_frame_count = 0;
static void hud_tick(void);

/* Cartoes X/Y da tela de cima. O HUD nativo e desenhado pelo jogo no
 * framebuffer de 240x216; o port cobre so a regiao dos cartoes B/A e desenha
 * X/Y por cima, sem tocar no coracao, na rupia nem no contador nativos.
 * Preparar e desenhar ficam separados porque o caminho com thread desenha o
 * topo na thread de blit: quem prepara le o WRAM e o estado do HUD na thread
 * principal; a thread so recebe o retrato ja resolvido. */
static void hud_topo_xy_prepara(void);
static void hud_topo_xy_desenha(uint8_t* fb);

static void build_lut(void)
{
    for (int i = 0; i < DST_W; ++i) g_lut_x[i] = (int16_t)(i * SCALE_DEN / SCALE_NUM);
    for (int i = 0; i < DST_H; ++i) g_lut_y[i] = (int16_t)(i * SCALE_DEN / SCALE_NUM);
    g_lut_ready = 1;
}

/* --- Audio (ndsp) -------------------------------------------------------
 * The runtime synthesizes at SR * AOS and hands us filtered stereo frames at
 * SR. We stage samples in a ring, then each frame copy ready chunks into one of
 * two ndsp wave buffers in linear memory.
 *
 * Escolha da taxa: o DSP do 3DS toca fixo em 32728,5 Hz (SYSCLOCK_SOC / 512) e
 * esta versao da libctru nao expoe ajuste de taxa de saida. O APU gera em
 * 32768 Hz (4194304 / 128 = 128 ciclos por amostra, afinacao exata). Mas o
 * port roda 1 quadro do GBC (70224 ciclos = 16,743 ms) por vblank (~59,83 Hz
 * = 16,713 ms), entao a emulacao anda 0,18% rapida e produz 70224/128 * 59,83
 * ~= 32824 amostras por segundo real. O canal do ndsp consome na taxa passada
 * ao ndspChnSetRate: com 32768 ele consome menos do que se produz, o anel
 * enche ~56 amostras/s (1,7 ms/s) e o som vai ficando cada vez mais atrasado
 * em relacao ao video (dessincronizado). SR_CANAL e a taxa que casa producao
 * com consumo no calculo, e o regulador do anel (audio_regula_anel) ajeita o
 * resto: no aparelho o anel ainda perdia ~46 amostras por segundo com a taxa
 * fixa, e com o anel raso isso vira corte de som. */

#define SR          32768                 /* taxa de geracao do APU (emulado) */
#define SR_CANAL    32824.0f              /* taxa entregue ao canal do ndsp */
#define AOS         4                     /* sobreamostragem interna = 131072 Hz */
#define ARING       8192                  /* stereo frames */
/* 512 x 3, e nao 1024 x 2. Medido na sonda de host (audio simulado, 900 a 1200
 * quadros, teto de 70224 ciclos): com 1024 x 2 a fila do DSP fica em 1040
 * amostras (32 ms) e o anel em 514 (16 ms), latencia media 47 ms; com 512 x 3
 * a fila fica em 839 (26 ms), o anel em 257 (8 ms) e a latencia cai para 33 ms
 * sem nenhum corte depois do boot. 512 x 2 nao serve: a fila esvazia (60
 * cortes em 900 quadros) porque cada volta do laco so consegue empurrar um
 * buffer e o DSP consome 548 amostras por quadro. */
#define AWBUF_FR    512                   /* frames per wave buffer */
#define AWBUF_N     3

static int          g_audio_ok = 0;
static int          g_aos_on   = 1;       /* filtro de qualidade ligado (botao Y) */
static int          g_pan_on   = 0;       /* panorama por canal ligado (botao X) */
static int          g_lr_swap  = 0;       /* aparelho entrega L/R invertidos */
static int          g_extra_lock = 0;     /* solta X/Y/R depois do menu, antes de usar */
static char         g_status_text[20] = ""; /* ultima tecla de audio, 3 s no rodape */
static uint64_t     g_status_until_ms = 0;  /* ate quando o recado fica na tela */
static int16_t      g_aring[ARING * 2];
static volatile int g_aw = 0, g_ar = 0;
static ndspWaveBuf  g_wbuf[AWBUF_N];
static int16_t*     g_wbuf_mem[AWBUF_N];
static int          g_audio_primeiro = 1;  /* ainda nao mandou buffer ao DSP */

/* Marco do boot: grava no cartao SD e, quando o HUD ja existe, tambem deixa a
 * frase no rodape da tela de baixo por 6 s. Se o port travar num marco, o
 * ultimo marco fica visivel na tela e no arquivo, sem precisar de terminal.
 * Texto ASCII curto: a fonte do HUD nao tem acento. */
static void boot_passo(const char* formato, ...)
{
    char msg[80];
    va_list ap;
    va_start(ap, formato);
    vsnprintf(msg, sizeof(msg), formato, ap);
    va_end(ap);
    boot_log("%s", msg);
    snprintf(g_status_text, sizeof(g_status_text), "%s", msg);
    g_status_until_ms = osGetTime() + 6000;
}

static void audio_init(void)
{
    if (ndspInit() != 0) {
        /* Sem dspfirm (ou sem permissao do DSP) o aparelho nao toca nada, mas o
         * jogo tem de subir do mesmo jeito: o som e um dos objetivos, nao um
         * pre-requisito. O motivo fica no log e no rodape da tela de baixo. */
        g_audio_ok = 0;
        boot_passo("SOM OFF dsp");
        return;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    /* O DSP toca em 32728,5 Hz e o port entrega 32768, entao ele reamostra. A
     * interpolacao linear atenua o agudo conforme a fracao entre amostras
     * vizinhas: medido no host com tom de 10 kHz, 0,00 dB na fracao 0,00 e
     * -4,81 dB na fracao 0,50 (a fracao anda devagar, entao o agudo ondula).
     * A polifasica fica plana dentro de 0,03 dB. Custo: nenhum, e do DSP. */
    ndspChnSetInterp(0, NDSP_INTERP_POLYPHASE);
    ndspChnSetRate(0, SR_CANAL);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);

    const size_t bytes = AWBUF_FR * 2 * sizeof(int16_t);
    for (int i = 0; i < AWBUF_N; ++i) {
        g_wbuf_mem[i] = (int16_t*)linearAlloc(bytes);
        memset(&g_wbuf[i], 0, sizeof(ndspWaveBuf));
        if (!g_wbuf_mem[i]) {
            /* Sem os dois buffers lineares o canal ficaria apontando para o
             * endereco zero. Melhor desligar o som e avisar do que mandar o DSP
             * ler memoria que nao e nossa. */
            for (int j = 0; j < i; ++j) {
                linearFree(g_wbuf_mem[j]);
                g_wbuf_mem[j] = NULL;
            }
            ndspExit();
            g_audio_ok = 0;
            boot_passo("SOM OFF mem");
            return;
        }
        memset(g_wbuf_mem[i], 0, bytes);
        g_wbuf[i].data_vaddr = g_wbuf_mem[i];
        g_wbuf[i].nsamples   = AWBUF_FR;
        g_wbuf[i].status     = NDSP_WBUF_DONE;
    }
    g_audio_ok = 1;
}

/* Move ready samples from the ring into any free wave buffer. */
static void audio_regula_anel(void);

static void audio_update(void)
{
    if (!g_audio_ok) return;
    audio_regula_anel();
    for (int i = 0; i < AWBUF_N; ++i) {
        if (g_wbuf[i].status != NDSP_WBUF_DONE && g_wbuf[i].status != NDSP_WBUF_FREE)
            continue;
        int avail = (g_aw - g_ar) & (ARING - 1);
        if (avail < AWBUF_FR) return;     /* wait for a full buffer's worth */

        for (int f = 0; f < AWBUF_FR; ++f) {
            int rp = (g_ar + f) & (ARING - 1);
            g_wbuf_mem[i][f * 2 + 0] = g_aring[rp * 2 + 0];
            g_wbuf_mem[i][f * 2 + 1] = g_aring[rp * 2 + 1];
        }
        g_ar = (g_ar + AWBUF_FR) & (ARING - 1);

        DSP_FlushDataCache(g_wbuf_mem[i], AWBUF_FR * 2 * sizeof(int16_t));
        g_wbuf[i].nsamples = AWBUF_FR;
        ndspChnWaveBufAdd(0, &g_wbuf[i]);
        if (g_audio_primeiro) {
            g_audio_primeiro = 0;
            boot_passo("SOM OK %d Hz", SR);
        }
    }
}

static void xb_on_audio_sample(GBContext* ctx, int16_t left, int16_t right)
{
    (void)ctx;
    int nw = (g_aw + 1) & (ARING - 1);
    if (nw == g_ar) return;               /* ring full - drop */
    g_aring[g_aw * 2 + 0] = left;
    g_aring[g_aw * 2 + 1] = right;
    g_aw = nw;
}

/* Quantas amostras estao no anel esperando o DSP. Cada 32,8 amostras sao 1 ms
 * de som que ja foi gerado e ainda nao foi tocado, entao este numero e a
 * latencia de audio que o port tem naquele instante: anel grande quer dizer som
 * atrasado em relacao ao que aparece na tela. */
static int audio_anel_nivel(void)
{
    return (g_aw - g_ar) & (ARING - 1);
}

/* Regulador do anel.
 *
 * A producao do APU e o consumo do canal do DSP nunca casam no ultimo
 * decimal: o APU entrega 70224/128 = 548,625 amostras por quadro e o canal
 * consome taxa_do_canal / 59,826 por vblank. Medido no aparelho, o anel perdia
 * ~46 amostras por segundo (1,4 ms/s) com a taxa fixa em 32824 Hz. Com o anel
 * raso (que o teto de ciclos agora permite), essa sobra vira corte de som a
 * cada poucos minutos; com o anel fundo vira o atraso que o Ramses ouviu.
 * A saida e mexer na taxa do canal: +-0,5% no maximo (8 cents, so em
 * transiente) e milesimos de por cento no regime, o suficiente para segurar o
 * anel no alvo. A taxa so muda quando o valor muda de 1 Hz para cima, para nao
 * ficar cutucando o DSP a cada vblank. */
#define ANEL_ALVO     1024      /* amostras: 31 ms de folga entre producao e saida */
#define ANEL_ERRO_MAX 3000      /* erro que ja pede a correcao maxima */
#define ANEL_TAXA_MAX 0.005f    /* 0,5% = 8 cents */

static float g_taxa_atual = SR_CANAL;

static void audio_regula_anel(void)
{
    int erro = audio_anel_nivel() - ANEL_ALVO;
    if (erro >  ANEL_ERRO_MAX) erro =  ANEL_ERRO_MAX;
    if (erro < -ANEL_ERRO_MAX) erro = -ANEL_ERRO_MAX;
    const float taxa = SR_CANAL * (1.0f + ANEL_TAXA_MAX * (float)erro / (float)ANEL_ERRO_MAX);
    float dif = taxa - g_taxa_atual;
    if (dif < 0) dif = -dif;
    if (dif >= 1.0f) {
        g_taxa_atual = taxa;
        ndspChnSetRate(0, taxa);
    }
}

/* Amostras ja entregues ao DSP e ainda nao tocadas: os wave buffers na fila do
 * canal. Esta libctru nao expoe quanto do buffer que esta tocando ja saiu, entao a
 * conta pega o buffer inteiro e o numero sai por cima (teto, nao media). Somado ao
 * anel, e o atraso de audio do port: anel + fila do DSP + o proprio DSP. */
static int audio_no_dsp(void)
{
    int total = 0;
    for (int i = 0; i < AWBUF_N; ++i) {
        const uint8_t st = g_wbuf[i].status;
        if (st == NDSP_WBUF_QUEUED || st == NDSP_WBUF_PLAYING)
            total += (int)g_wbuf[i].nsamples;
    }
    return total;
}

/* --- Tom sintetico: teste de som sem ROM -------------------------------
 * Com g_tom_modo != 0 o backend ignora a APU do jogo e enche o mesmo anel com
 * uma senoide gerada aqui. Serve para provar no aparelho, sem ROM nenhuma, que
 * o ndsp inicializou, que o anel nao perde quadro (DROP) e que cada canal cai
 * na caixa certa do fone. O jogo nunca chama isto: g_tom_modo fica 0.
 *
 * Frequencia exata: a fase e um acumulador de 32 bits e 2^32 / SR = 131072,
 * entao 440 Hz anda 57.671.680 por amostra, sem erro de arredondamento. */

static int      g_tom_modo     = 0;
static uint64_t g_tom_inicio   = 0;
static unsigned long long g_tom_geradas = 0;
static uint32_t g_tom_fase     = 0;

/* Seno de 64 pontos, amplitude 8192 = 1/4 do fundo de escala. */
static const int16_t g_seno[64] = {
         0,    803,   1598,   2378,   3135,   3862,   4551,   5197,
      5793,   6333,   6811,   7225,   7568,   7839,   8035,   8153,
      8192,   8153,   8035,   7839,   7568,   7225,   6811,   6333,
      5793,   5197,   4551,   3862,   3135,   2378,   1598,    803,
         0,   -803,  -1598,  -2378,  -3135,  -3862,  -4551,  -5197,
     -5793,  -6333,  -6811,  -7225,  -7568,  -7839,  -8035,  -8153,
     -8192,  -8153,  -8035,  -7839,  -7568,  -7225,  -6811,  -6333,
     -5793,  -5197,  -4551,  -3862,  -3135,  -2378,  -1598,   -803,
};

/* modo: 0 desliga, 1 ambos 440, 2 so esquerda, 3 so direita, 4 ambos 1000,
 * 5 varredura de um lado para o outro a cada segundo, 6 silencio. */
void gb_platform_tom(int modo)
{
    g_tom_modo = modo;
    g_tom_fase = 0;
    g_tom_inicio = 0;
    g_tom_geradas = 0;
}

int gb_platform_audio_ok(void) { return g_audio_ok; }

unsigned gb_platform_audio_dropped(void)
{
    return g_audio_ok ? (unsigned)ndspGetDroppedFrames() : 0u;
}

static void audio_gera_tom(void)
{
    if (!g_tom_modo || !g_audio_ok) return;

    uint64_t agora = osGetTime();
    if (!g_tom_inicio) { g_tom_inicio = agora; g_tom_geradas = 0; }
    unsigned long long quer = (agora - g_tom_inicio) * (unsigned long long)SR / 1000u;
    if (quer <= g_tom_geradas) return;
    unsigned long long falta = quer - g_tom_geradas;

    int livre = (ARING - 1) - ((g_aw - g_ar) & (ARING - 1));
    if (falta > (unsigned long long)livre) falta = (unsigned long long)livre;
    if (!falta) return;

    int freq = 440, esq = 1, dir = 1;
    if (g_tom_modo == 2)      dir = 0;
    else if (g_tom_modo == 3) esq = 0;
    else if (g_tom_modo == 4) freq = 1000;
    else if (g_tom_modo == 6) { esq = 0; dir = 0; }

    const uint32_t inc = (uint32_t)freq * 131072u;
    for (unsigned long long i = 0; i < falta; ++i) {
        if (g_tom_modo == 5) {
            unsigned long long t = g_tom_geradas + i;
            int lado = (int)((t / (unsigned long long)SR) & 1ULL);
            esq = lado ? 0 : 1;
            dir = lado ? 1 : 0;
        }
        g_tom_fase += inc;
        int16_t v = g_seno[(g_tom_fase >> 26) & 63u];
        xb_on_audio_sample(NULL, esq ? v : 0, dir ? v : 0);
    }
    g_tom_geradas += falta;
}

/* --- Battery RAM (SRAM) - <save_dir>/<rom>.sav ------------------------- */

static char g_save_dir[192] = "sdmc:/3ds/oracle";
static sram_t g_sram;                      /* ~66 KB em .bss */

void gb_platform_set_save_dir(const char* path)
{
    if (!path || !*path) return;
    snprintf(g_save_dir, sizeof(g_save_dir), "%s", path);
}

/* Recado curto no rodape do HUD: e a prova visivel no aparelho de que o save
 * foi lido ou gravado, sem precisar de terminal. */
static void sram_recado(const char* texto)
{
    snprintf(g_status_text, sizeof(g_status_text), "%s", texto);
    g_status_until_ms = osGetTime() + 3000;
}

/* Os callbacks do runtime existem para o gb_context_destroy() gravar a RAM na
 * saida. O caminho do arquivo vem do g_sram, que ja foi montado com o nome
 * fixo do jogo, e nao do titulo do cabecalho (que tem byte invalido). */
static bool xb_load_battery_ram(GBContext* ctx, const char* rom, void* data, size_t size)
{
    (void)ctx; (void)rom;
    if (!g_sram.size) return false;
    return sram_load(&g_sram, (uint8_t*)data, size) != 0;
}

static bool xb_save_battery_ram(GBContext* ctx, const char* rom, const void* data, size_t size)
{
    (void)ctx; (void)rom;
    if (!g_sram.size) return false;
    return sram_flush(&g_sram, (const uint8_t*)data, size) != 0;
}

/* Monta o caminho do .sav e carrega o que ja estiver no cartao SD. Chamado
 * depois do ROM ser montado, porque o runtime tentou ler a RAM cedo demais:
 * no main gerado, oracle_*_init() (que carrega o ROM) roda antes de
 * gb_platform_register_context(), entao os callbacks ainda nao existiam. */
static void sram_inicia(GBContext* ctx)
{
    if (!ctx || !ctx->rom || !ctx->eram) return;
    if (!sram_setup(&g_sram, g_save_dir, ctx->rom, ctx->rom_size)) {
        boot_log("sav: sram_setup falhou (pasta %s)", g_save_dir);
        return;
    }

    printf("gbrt/3ds: sav: %s, %u bytes de RAM\n",
           g_sram.path, (unsigned)g_sram.size);

    if (sram_load(&g_sram, ctx->eram, ctx->eram_size)) {
        printf("gbrt/3ds: sav: carregado\n");
        boot_log("sav: %s carregado (%u bytes)", g_sram.path, (unsigned)g_sram.size);
        sram_recado("SAV LIDO");
    } else {
        printf("gbrt/3ds: sav: sem arquivo, comecando zerado\n");
        boot_log("sav: %s ainda nao existe (%u bytes)", g_sram.path, (unsigned)g_sram.size);
    }
}

/* Grava depois de a RAM ficar 1 s sem mudar. Roda no hud_tick(), a 10 Hz.
 * Devolve 1 se foi ao cartao nesta chamada: o tempo dessa ida e o que interessa
 * medir, porque roda dentro do quadro. */
static int sram_batida(void)
{
    if (!g_sram.size || !g_ctx) return 0;
    if (sram_tick(&g_sram, g_ctx->eram, g_ctx->eram_size, osGetTime())) {
        printf("gbrt/3ds: sav: gravado (%u escritas)\n", g_sram.writes);
        sram_recado("SAVE OK");
        return 1;
    }
    return 0;
}

/* --- Video -------------------------------------------------------------- */

/* O framebuffer da tela de cima e girado: na memoria tem 240 de largura
 * (uma coluna por linha de tela), a linha y fica no deslocamento (239 - y),
 * e o formato e GSP_BGR8_OES (3 bytes, B,G,R). O desenho em si e feito em
 * gb_platform_render_frame, com as tabelas de escala. */

/* --- Medicao por fase do quadro -----------------------------------------
 * No emulador o jogo rendeu 600 quadros em 30.134 ms (19,9 fps) com o audio
 * desligado, e o relogio do proprio port e o relogio emulado, entao o numero e
 * do codigo, nao da hospedeira. Sem saber qual trecho come o tempo, otimizar
 * seria chute. Cada quadro passa por quatro trechos medidos aqui com o tick do
 * ARM (268,123480 MHz): CPU+PPU do GBC (gb_run_frame, que roda antes de
 * gb_platform_poll_events), o audio do port, o desenho da tela de cima e a
 * espera do VBlank. A cada 600 quadros uma linha "fases:" diz a media de cada
 * trecho em microssegundos. */
#define TIQUE_HZ 268123480ull
static uint64_t g_f_cpu, g_f_audio, g_f_desenho, g_f_espera, g_f_quadros;
/* O trecho que sobra entre o fim do desenho e a espera do VBlank (tela de baixo,
 * hud_tick, giro do laco) e quantos redesenhos da tela de baixo couberam no
 * periodo. Sem esse numero a soma das quatro fases nao fecha com o tempo real do
 * quadro e nao da para saber se sobrou trabalho no laco. */
static uint64_t g_f_resto, g_f_redraws;
/* Dentro do `resto` ha duas coisas muito diferentes: o hud_tick, que le o WRAM e
 * desenha a tela de baixo, e o giro do laco, que e poll de eventos e volta para o
 * gb_run_frame. Medir os dois separados diz se vale mover o desenho da tela de
 * baixo para a thread (se o custo estiver em hud_tick) ou se o gargalo e outro. */
static uint64_t g_f_hud_ler, g_f_hud_desenho;
/* A apresentacao do quadro da tela de cima: flush de cache e troca de buffer.
 * Desde 1.0.13 ela sai depois da espera do vsync, entao virou fase propria e
 * nao polui mais o `desenho`. */
static uint64_t g_f_swap;
static uint64_t g_ultimo_fim_render;
static uint64_t g_marco_fim_vsync;

static inline uint64_t agora_tique(void) { return (uint64_t)svcGetSystemTick(); }

static inline unsigned us_tique(uint64_t t)
{
    return (unsigned)((t * 1000000ull) / TIQUE_HZ);
}

#if (defined(GBRT_PPU_TIME) || defined(GBRT_LENTO)) && !defined(GBRT_PROFILE)
/* O cartao SD dentro do quadro. O save grava quando a RAM do jogo sossega, e o
 * log so vai ao cartao no L+R (e no shutdown); os dois rodam no hud_tick, ou
 * seja, dentro do quadro. No aparelho um open/write/close no SD custa
 * milissegundos, e o log do bloco nao mostra isso: some na media. Aqui cada ida
 * ao cartao e cronometrada, para o quadro lento ter culpado com nome. */
static unsigned g_sd_despejo_n, g_sd_despejo_pior, g_sd_despejo_ultimo, g_sd_despejo_soma;
static unsigned g_sd_save_n, g_sd_save_pior, g_sd_save_ultimo, g_sd_save_soma;

static void sd_mede_despejo(void)
{
    const uint64_t t0 = agora_tique();
    boot_log_despeja();
    const unsigned us = us_tique(agora_tique() - t0);
    ++g_sd_despejo_n;
    g_sd_despejo_soma += us;
    g_sd_despejo_ultimo = us;
    if (us > g_sd_despejo_pior) g_sd_despejo_pior = us;
}

static void sd_mede_save(void)
{
    const uint64_t t0 = agora_tique();
    const int gravou = sram_batida();
    const unsigned us = us_tique(agora_tique() - t0);
    ++g_sd_save_n;
    g_sd_save_soma += us;
    g_sd_save_ultimo = us;
    if (us > g_sd_save_pior) g_sd_save_pior = us;
    /* Uma linha por escrita: quantas vezes o port vai ao cartao gravar o save
     * enquanto o jogo roda, e quanto custou cada ida. */
    if (gravou) boot_log("sav: escrita %u no cartao em %u us", g_sram.writes, us);
}

static void sd_zera(void)
{
    g_sd_despejo_n = g_sd_despejo_pior = g_sd_despejo_ultimo = g_sd_despejo_soma = 0;
    g_sd_save_n = g_sd_save_pior = g_sd_save_ultimo = g_sd_save_soma = 0;
}

/* Definido mais abaixo, junto das outras contagens do runtime: quantas
 * instrucoes passaram pelo interpretador. A declaracao aqui existe porque o
 * quadro lento quer esse numero e a definicao fica depois. */
static uint64_t g_p_interp;

/* Quadros lentos. A media do bloco esconde o engasgo: 600 quadros a 59,7 fps
 * podem ter dez quadros de 33 ms no meio e a media quase nao se mexe. Aqui cada
 * quadro e comparado com o orcamento usando numeros que ja foram medidos, sem
 * leitura de relogio nova, e os piores de cada bloco vao para o log com a fase
 * que estourou. E o unico jeito de saber o que estava acontecendo no momento em
 * que o jogo engasga, porque o log de bloco chega depois. */
#define LENTO_TOTAL_US 18500u   /* 16,68 ms mais 11%: ja perdeu pelo menos um VBlank */
#define LENTO_RESTO_US  2500u   /* trabalho fora do gb_run_frame, que e o resto */
static uint64_t g_lento_cpu, g_lento_audio, g_lento_desenho, g_lento_espera;
static uint64_t g_lento_resto, g_lento_hud, g_lento_interp, g_lento_swap;
static unsigned g_lento_n, g_lento_pior, g_lento_logados;
/* 1.0.14: guarda o PIOR quadro do bloco, e nao os oito primeiros. Em 1.0.13 o
 * aparelho fechou blocos com 101 a 104 quadros acima do orcamento e o log
 * mostrava so os oito primeiros, todos parecidos e nenhum deles o pior. Uma
 * linha por bloco com o pior quadro diz o que estoura de verdade. */
static unsigned g_lento_w_total = 0;
static unsigned g_lento_w_cpu, g_lento_w_audio, g_lento_w_desenho, g_lento_w_swap;
static unsigned g_lento_w_espera, g_lento_w_resto, g_lento_w_hud, g_lento_w_interp;

static void checa_quadro_lento(void)
{
    const uint64_t cpu = g_f_cpu - g_lento_cpu;
    const uint64_t aud = g_f_audio - g_lento_audio;
    const uint64_t des = g_f_desenho - g_lento_desenho;
    const uint64_t esp = g_f_espera - g_lento_espera;
    const uint64_t res = g_f_resto - g_lento_resto;
    const uint64_t swp = g_f_swap - g_lento_swap;
    const uint64_t hud = g_f_hud_desenho - g_lento_hud;
    const uint64_t itp = g_p_interp - g_lento_interp;
    g_lento_cpu = g_f_cpu;
    g_lento_audio = g_f_audio;
    g_lento_desenho = g_f_desenho;
    g_lento_espera = g_f_espera;
    g_lento_resto = g_f_resto;
    g_lento_swap = g_f_swap;
    g_lento_hud = g_f_hud_desenho;
    g_lento_interp = g_p_interp;
    const unsigned total = us_tique(cpu + aud + des + esp + res + swp);
    if (total > g_lento_pior) g_lento_pior = total;
    if (total < LENTO_TOTAL_US && us_tique(res) < LENTO_RESTO_US) return;
    g_lento_n++;
    if (total <= g_lento_w_total) return;
    g_lento_w_total  = total;
    g_lento_w_cpu    = us_tique(cpu);
    g_lento_w_audio  = us_tique(aud);
    g_lento_w_desenho = us_tique(des);
    g_lento_w_swap   = us_tique(swp);
    g_lento_w_espera = us_tique(esp);
    g_lento_w_resto  = us_tique(res);
    g_lento_w_hud    = us_tique(hud);
    g_lento_w_interp = (unsigned)itp;
}

/* Chamado no fim do bloco, junto com a zeragem das fases: sem isso as diferencas
 * do proximo quadro sairiam negativas. */
static void lento_zera(void)
{
    /* Antes de zerar: o pior quadro do bloco, com a fase que estourou. */
    if (g_lento_w_total) {
        boot_log("lento-pior: total %u us, cpu %u, audio %u, desenho %u, swap %u, espera %u, resto %u, hud %u, interp %u",
                 g_lento_w_total, g_lento_w_cpu, g_lento_w_audio, g_lento_w_desenho,
                 g_lento_w_swap, g_lento_w_espera, g_lento_w_resto, g_lento_w_hud,
                 g_lento_w_interp);
        /* A sala do pior quadro: e o que liga o numero a cena que ele estava
         * vendo, sem depender de ele lembrar depois. */
        if (g_ctx) {
            oracle_diag_t d;
            oracle_diag_abertura(g_ctx, &d);
            boot_log("lento-sala: sala %d do grupo %d, dungeon %d",
                     d.sala, d.grupo, d.dungeon);
        }
    }
    g_lento_cpu = g_lento_audio = g_lento_desenho = g_lento_espera = 0;
    g_lento_resto = g_lento_hud = g_lento_interp = g_lento_swap = 0;
    g_lento_n = g_lento_pior = g_lento_logados = 0;
    g_lento_w_total = 0;
    sd_zera();
}
#endif

/* --- Blit da tela de cima, fora do laco principal ------------------------
 * Medido com o build -O2 que esta no cartao: o nucleo do GBC mais o PPU gastam
 * 15,0 ms por quadro e o blit da tela de cima (51.840 pixels escritos a mao)
 * 2,5 ms. Com o audio, sao 17,6 ms contra os 16,68 ms de um quadro de 60 Hz: o
 * laco perdia um VBlank, o jogo rodava a 30 quadros por segundo e o som saia uma
 * oitava abaixo, porque a APU entrega 548 amostras por quadro do GBC e o DSP
 * consome 32.728 por segundo.
 *
 * Aqui o blit passa para uma thread: o laco principal copia o quadro do GBC
 * (92 KB, a APU nao mexe nele enquanto a thread desenha) e segue para o proximo
 * quadro enquanto a escala roda no outro nucleo. O preco e um quadro de atraso
 * na imagem, 16,7 ms, que nao muda jogabilidade. GBRT_BLIT_THREAD=0 no GBRT_OPT
 * volta ao caminho sincrono, para comparar os dois no mesmo aparelho.
 *
 * Medido no New 2DS em 1.0.11: o aparelho gasta 7,3 ms de um quadro de 16,7 ms,
 * ou seja 44% parado. Nesse regime a thread nao compra nada e cobra 16,7 ms de
 * atraso na imagem mais uma cadencia irregular, porque a troca de buffer cai em
 * fase aleatoria em relacao ao vsync. Entao o padrao passou a ser o caminho
 * sincrono; -DGBRT_BLIT_THREAD=1 reconstroi o antigo para comparar. */
#ifndef GBRT_BLIT_THREAD
#define GBRT_BLIT_THREAD 0
#endif

static void blit_escala(uint8_t* fb, const uint32_t* origem)
{
    /* A moldura preta em volta da area do jogo nunca muda, entao o memset roda
     * uma vez por buffer. */
    static const uint8_t* fb_limpo[2] = { NULL, NULL };
    if (fb != fb_limpo[0] && fb != fb_limpo[1]) {
        memset(fb, 0, (size_t)TOP_W * TOP_H * 3);
        if (!fb_limpo[0]) fb_limpo[0] = fb; else fb_limpo[1] = fb;
    }

    /* A tela do 3DS e girada: a linha L da tela guarda uma COLUNA da imagem do
     * GBC, e as colunas ficam uma atras da outra na memoria. Escrever coluna por
     * coluna (laco de dy dentro de dx) faz cada pixel cair 3 bytes depois do
     * anterior, tudo dentro da mesma linha de cache; o laco antigo pulava 720
     * bytes por pixel. */
    for (int dx = 0; dx < DST_W; ++dx) {
        const int coluna = (g_off_x + dx) * TOP_H;
        const int x_fonte = g_lut_x[dx];
        /* topo da area do jogo na tela = dy = DST_H-1; daqui em diante, +3 */
        int idx = (coluna + (TOP_H - 1 - (g_off_y + DST_H - 1))) * 3;
        for (int dy = DST_H - 1; dy >= 0; --dy) {
            const uint32_t p = origem[(size_t)g_lut_y[dy] * GB_W + x_fonte];
            fb[idx + 0] = (uint8_t)(p      );   /* B */
            fb[idx + 1] = (uint8_t)(p >>  8);   /* G */
            fb[idx + 2] = (uint8_t)(p >> 16);   /* R */
            idx += 3;
        }
    }
}

/* --- Retrato da tela de cima, pedido junto com o despejo do PPU -----------
 *
 * O despejo do ppu.c guarda o framebuffer do GBC: 160x144 indices de cor. Uma
 * mancha que nasce depois dele (ampliacao, formato de pixel, painel) nao
 * aparece em comparacao de pixel nenhuma. Aqui, no mesmo pedido de L+R, os 12
 * quadros seguintes gravam tambem o buffer inteiro da tela de cima, na forma
 * exata em que ele vai para o painel: 400 x 240 com 3 bytes por pixel, 288.000
 * bytes por quadro. Serve para dizer, sem duvida, se a mancha esta no que o
 * port mandou desenhar ou depois disso.
 *
 * So o caminho sincrono grava (o build que sai usa GBRT_BLIT_THREAD 0). */
static int g_painel_restam = 0;

static void painel_grava(const uint8_t* fb)
{
    char caminho[64];
    FILE* f;
    int idx = 12 - g_painel_restam;

    snprintf(caminho, sizeof(caminho), "sdmc:/gbrt-dump/topo%03d.bin", idx);
    f = fopen(caminho, "wb");
    if (!f) {
        g_painel_restam = 0;
        return;
    }
    (void)fwrite(fb, 1, (size_t)TOP_W * TOP_H * 3, f);
    fclose(f);
}

#if !GBRT_BLIT_THREAD
/* A tela de cima fica preta enquanto o LCD do GBC esta desligado. O PPU
 * emulado nao levanta frame_done nesse estado, entao o laco passa voltas sem
 * quadro fechado e, sem isto, a ultima imagem ficava congelada na tela durante
 * a copia de VRAM da abertura e das trocas de sala (0,436 s por copia). O GBC
 * real apaga a tela nesse intervalo; aqui o buffer de cima e apagado uma vez
 * por intervalo e o primeiro quadro fechado depois disso volta a aparecer.
 * So o caminho sincrono, que e o do build que sai, faz isso. */
static int g_topo_apagado = 0;
#if defined(GBRT_LENTO)
static uint64_t g_topo_apagado_desde = 0;
#endif
#endif

#if GBRT_BLIT_THREAD
static Thread      g_blit_thread;
static LightEvent  g_blit_tem_servico;   /* laco -> thread */
static LightEvent  g_blit_pronto;        /* thread -> laco */
static uint32_t    g_blit_origem[GB_W * GB_H];
static uint8_t*    g_blit_destino;
static volatile int g_blit_sair;
static volatile int g_blit_ligado;
static volatile int g_blit_nucleo = -1;
static uint64_t    g_blit_ticks;         /* tempo da thread, so para o log */
static uint64_t    g_f_espera_blit;      /* quanto o laco esperou a thread */

/* A tela de baixo tambem sai do laco principal. Ela e redesenhada 10 vezes por
 * segundo e custava 6,9 ms a cada redesenho (memset do estado, leitura do WRAM,
 * desenho das abas, conversao para BGR e troca de buffer): 1,37 ms por quadro
 * em media, que era o que faltava para o quadro fechar. Agora o laco so copia
 * os pixels ja prontos para um dos dois buffers e avisa a thread.
 *
 * Dois buffers porque a thread pode estar lendo um enquanto o laco prepara o
 * proximo redesenho, 100 ms depois: o laco sempre escreve no buffer que a
 * thread nao pegou, e a troca de indice e o proprio aviso. */
#define BAIXO_W 320
#define BAIXO_H 240
static uint16_t    g_baixo_buf[2][BAIXO_W * BAIXO_H];
static volatile int g_baixo_idx;
static volatile int g_baixo_novo;
static volatile int g_topo_pend;

/* Terceiro trabalho da thread: desenhar o menu da tela de baixo. O `hud:` do log
 * mostrou onde estava o custo que sobrava no laco: 649 us por quadro dos 696 us
 * do `resto`, e dentro dele o desenho das abas custava 3,2 ms a cada redesenho
 * (10 por segundo), contra 120 us de leitura de WRAM. Ou seja: o gargalo nao era
 * ler o estado do jogo, era pintar 320x240 pixels de menu no meio do quadro.
 *
 * Agora o laco le o WRAM (barato e seguro, e a unica parte que toca o estado do
 * jogo), copia o resultado para um retrato da thread e avisa. Quem desenha, faz a
 * conversao para BGR e troca o buffer da tela de baixo e a thread.
 *
 * Sem trava e sem espera: `g_hud_ocupado` so sobe quando a thread esta livre para
 * receber o retrato, entao o laco nunca fica preso e nunca escreve no retrato que
 * a thread esta lendo. Se a thread estiver no meio do desenho, o laco pula esse
 * redesenho e tenta no quadro seguinte, 16,7 ms depois. */
static uint16_t    g_baixo_px[BAIXO_W * BAIXO_H];   /* buffer de desenho da thread */
static hud_itens_state_t g_itens_retrato;           /* o que a thread desenha    */
static hud_state_t       g_hud_retrato;             /* para onde ele aponta      */
static volatile int      g_hud_novo;
static volatile int      g_hud_ocupado;
static uint64_t          g_hud_ticks;               /* desenho na thread, p/ log */

static void blit_worker(void* arg)
{
    (void)arg;

    while (!g_blit_sair) {
        LightEvent_Wait(&g_blit_tem_servico);
        LightEvent_Clear(&g_blit_tem_servico);
        if (g_blit_sair) break;
        const uint64_t t0 = agora_tique();
        /* Dois trabalhos possiveis, e o de cima vem primeiro porque o laco
         * troca o buffer da tela de cima logo depois de acordar. */
        if (g_topo_pend) {
            g_topo_pend = 0;
            blit_escala(g_blit_destino, g_blit_origem);
            hud_topo_xy_desenha(g_blit_destino);
        }
        if (g_baixo_novo) {
            const int idx = g_baixo_idx;
            g_baixo_novo = 0;
            uint8_t* fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
            if (fb) {
                hud_to_gsp_bgr8(fb, g_baixo_buf[idx], BAIXO_W, BAIXO_H);
                gfxFlushBuffers();
                gfxScreenSwapBuffers(GFX_BOTTOM, false);
            }
        }
        if (g_hud_novo) {
            g_hud_novo = 0;
            const uint64_t t_hud = agora_tique();
            baixo_desenha(g_baixo_px, BAIXO_W, BAIXO_H, &g_itens_retrato);
            uint8_t* fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
            if (fb) {
                hud_to_gsp_bgr8(fb, g_baixo_px, BAIXO_W, BAIXO_H);
                gfxFlushBuffers();
                gfxScreenSwapBuffers(GFX_BOTTOM, false);
            }
            g_hud_ticks += agora_tique() - t_hud;
            g_hud_ocupado = 0;      /* retrato liberado para o laco */
        }
        g_blit_ticks += agora_tique() - t0;
        LightEvent_Signal(&g_blit_pronto);
    }
}
#endif

/* Dentro de gb_run_frame o tempo se divide em tres: a CPU do GBC (uma
 * instrucao por chamada de gb_dispatch), o desenho de cada linha do PPU e a
 * conversao do quadro inteiro para RGB no VBlank. O runtime chama estes dois
 * ganchos quando GBRT_PROFILE esta definido, e so aqui no 3DS isso acontece. */
static uint64_t g_p_cpu, g_p_ppu, g_p_rgb, g_p_interp, g_p_recomp;
static uint64_t g_p_tick, g_p_loop, g_p_irq, g_p_halt;
static uint64_t g_p_bg, g_p_spr;   /* dentro do PPU: fundo e sprites */

/* Onde o jogo entra no interpretador (o caminho lento): guarda os primeiros
 * enderecos diferentes de cada janela, porque um unico buraco no recompilador
 * pode ser responsavel por todos os quadros. */
#define LOG_INTERP_MAX 8
static uint16_t g_interp_pc[LOG_INTERP_MAX];
static uint8_t  g_interp_bank[LOG_INTERP_MAX];
static uint32_t g_interp_vezes[LOG_INTERP_MAX];   /* quantas entradas em cada um */
static int      g_interp_n;

uint32_t gbrt_profile_now(void) { return (uint32_t)svcGetSystemTick(); }

void gbrt_profile_interp(uint16_t addr, uint8_t bank)
{
    for (int i = 0; i < g_interp_n; i++) {
        if (g_interp_pc[i] == addr && g_interp_bank[i] == bank) {
            /* Contar, e nao so listar: um endereco que aparece 4000 vezes no
             * bloco e o buraco que engasga o quadro; um que aparece duas vezes
             * e frio e nao justifica mexer em nada. */
            g_interp_vezes[i]++;
            return;
        }
    }
    if (g_interp_n < LOG_INTERP_MAX) {
        g_interp_pc[g_interp_n] = addr;
        g_interp_bank[g_interp_n] = bank;
        g_interp_vezes[g_interp_n] = 1;
        g_interp_n++;
    }
}

void gbrt_profile_add(int fase, uint32_t tiques)
{
    if (fase == GBRT_FASE_CPU)         g_p_cpu    += tiques;
    else if (fase == GBRT_FASE_PPU)    g_p_ppu    += tiques;
    else if (fase == GBRT_FASE_RGB)    g_p_rgb    += tiques;
    else if (fase == GBRT_FASE_INTERP) g_p_interp += tiques;   /* conta instrucoes */
    else if (fase == GBRT_FASE_RECOMP) g_p_recomp += tiques;   /* conta instrucoes */
    else if (fase == GBRT_FASE_TICK)   g_p_tick   += tiques;
    else if (fase == GBRT_FASE_LOOP)   g_p_loop   += tiques;   /* conta voltas */
    else if (fase == GBRT_FASE_IRQ)    g_p_irq    += tiques;
    else if (fase == GBRT_FASE_HALT)   g_p_halt   += tiques;
    else if (fase == GBRT_FASE_BG)     g_p_bg     += tiques;
    else if (fase == GBRT_FASE_SPR)    g_p_spr    += tiques;
}

#if !GBRT_BLIT_THREAD
/* Apaga a tela de cima inteira (area do jogo e moldura) e registra o buffer
 * preto para o proximo VBlank. Devolve 1 se o framebuffer veio; o chamador so
 * marca o estado de apagado nesse caso. Nao mexe no painel_grava: se o pedido
 * de L+R estiver pendente, o retrato da tela de cima continua esperando o
 * proximo quadro de verdade. */
static int topo_apaga(void)
{
    uint8_t* fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    if (!fb) return 0;
    memset(fb, 0, (size_t)TOP_W * TOP_H * 3);
    gfxFlushBuffers();
    gfxScreenSwapBuffers(GFX_TOP, true);
    return 1;
}
#endif

void gb_platform_render_frame(const uint32_t* framebuffer)
{
    const uint64_t t_ini = agora_tique();
    if (!framebuffer) return;
    audio_gera_tom();
    audio_update();
    const uint64_t t_audio = agora_tique();
    g_f_audio += t_audio - t_ini;
    if (!g_lut_ready) build_lut();
    if (g_frame_count == 0) boot_log("video: primeiro quadro do jogo");

#if GBRT_BLIT_THREAD
    /* Caminho com thread: um quadro de atraso. Aqui se apresenta o que a thread
     * desenhou para o quadro anterior e se entrega a ela o quadro atual. O
     * framebuffer tem de ser pedido DEPOIS do swap: o gfxGetFramebuffer devolve o
     * buffer de tras, e o que estava em maos antes do swap vira o da frente, ou
     * seja, a thread estaria desenhando no que o olho ja esta vendo. Se a thread
     * nao subiu, cai no caminho sincrono logo abaixo. */
    if (g_blit_ligado) {
        const uint64_t t_espera = agora_tique();
        LightEvent_Wait(&g_blit_pronto);
        LightEvent_Clear(&g_blit_pronto);
        const uint64_t t_liberou = agora_tique();
        g_f_espera_blit += t_liberou - t_espera;

        gfxFlushBuffers();
        gfxScreenSwapBuffers(GFX_TOP, true);

        uint8_t* fb_thread = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
        if (!fb_thread) {
            static int avisou_thread = 0;
            if (!avisou_thread) {
                avisou_thread = 1;
                boot_log("video: gfxGetFramebuffer voltou NULL na thread");
            }
            g_f_desenho += agora_tique() - t_audio;
            return;
        }

        hud_topo_xy_prepara();
        memcpy(g_blit_origem, framebuffer, sizeof g_blit_origem);
        g_blit_destino = fb_thread;
        g_topo_pend = 1;
        LightEvent_Signal(&g_blit_tem_servico);

        const uint64_t t_fim = agora_tique();
        g_f_desenho += t_fim - t_audio;
        g_ultimo_fim_render = t_fim;
        ++g_frame_count;
        hud_tick();
        return;
    }
#endif

    uint8_t* fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    if (!fb) {
        /* Sem framebuffer a tela de cima fica preta: registra uma vez para nao
         * encher o log a 60 quadros por segundo. */
        static int avisou = 0;
        if (!avisou) { avisou = 1; boot_log("video: gfxGetFramebuffer voltou NULL"); }
        g_f_desenho += agora_tique() - t_audio;
        return;
    }

    /* Caminho sincrono: limpa a moldura (so na primeira vez que o buffer
     * aparece) e desenha a area do jogo com a escala da janela (3/2 na nativa,
     * 5/3 na larga) por vizinho mais proximo, que mantem a borda dura do pixel
     * do GBC.
     *
     * A troca de buffer fica AQUI, o mais cedo possivel dentro do quadro, e nao
     * depois da espera do vsync. Medido no New 2DS em 1.0.13: com a troca depois
     * do vblank o laco gastava 8,7 ms de trabalho e o buffer so era registrado no
     * vblank seguinte, ou seja, a imagem aparecia um quadro inteiro (16,7 ms)
     * depois do necessario. Isso e atraso de saida, e o aparelho ficou com o
     * mesmo lag de antes. Aqui o laco acorda no vblank, trabalha, registra o
     * buffer em ~8,7 ms e a varredura o pega no vblank de 16,7 ms: 8 ms de folga,
     * fase sempre igual. */
    hud_topo_xy_prepara();
    blit_escala(fb, framebuffer);
    hud_topo_xy_desenha(fb);

    /* O retrato da tela de cima sai do mesmo pedido de L+R e no mesmo quadro do
     * despejo do PPU: q000.bin e topo000.bin sao o mesmo quadro. */
    if (g_painel_restam > 0) {
        painel_grava(fb);
        g_painel_restam--;
    }

    uint64_t t_fase = agora_tique();
    gfxFlushBuffers();
    gfxScreenSwapBuffers(GFX_TOP, true);
    g_f_swap += agora_tique() - t_fase;

    const uint64_t t_fim = agora_tique();
    g_f_desenho += t_fim - t_audio;
    g_ultimo_fim_render = t_fim;

#if !GBRT_BLIT_THREAD
    if (g_topo_apagado) {
        g_topo_apagado = 0;
#if defined(GBRT_LENTO)
        boot_log("video: LCD religado, tela de cima voltou apos %u ms",
                 (unsigned)(us_tique(t_fim - g_topo_apagado_desde) / 1000u));
#endif
    }
#endif

    ++g_frame_count;
    hud_tick();
}

/* --- Tela de baixo: HUD -------------------------------------------------
 * Mesmo framebuffer girado da tela de cima. O lado logico e 320x240, entao
 * a memoria tem 240 de largura e a linha y cai em (239 - y); o passo por
 * coluna e 240*3 = 720 bytes. Formato GSP_BGR8_OES (3 bytes, B,G,R), e o
 * hud.c entrega RGB565 linear. */

#define BOT_W     320
#define BOT_H     240
#define HUD_HZ    10                       /* redesenhos por segundo */
#define HUD_PERIOD_MS (1000 / HUD_HZ)

static uint16_t g_hud_px[BOT_W * BOT_H];   /* 153.600 B em .bss */
static unsigned g_fps_frames  = 0;
static uint64_t g_fps_last_ms = 0;
static uint64_t g_hud_last_ms = 0;
static int      g_fps = 0;
/* 1 = o HUD do jogo desenha a tela de baixo (normal). 0 = nao desenha, e quem
 * manda na tela de baixo e quem chamou gb_platform_set_hud_auto(0): e o caso
 * do teste de video, que poe as proprias cenas. */
static int      g_hud_auto = 1;

/* --- Tela de baixo com abas (ITENS / MAPA / SALVAR) ----------------------
 *
 * O menu START do Oracle (grade 4x4 de 16 itens + o item de A e o de B) mora
 * em RAM do proprio jogo, entao da para espelhar e editar de fora. O jogo le
 * wInventoryA/wInventoryB na hora de usar o item (code/parentItemUsage.s),
 * entao a troca vale no uso seguinte, sem reiniciar.
 *
 * Como se usa: toca na aba, toca num slot, toca no A ou no B. L e R trocam de
 * aba sem tocar, para quem preferir botao. A aba SALVAR tem o botao GRAVAR,
 * que manda a RAM para o .sav no cartao SD na hora. */
static hud_itens_state_t g_itens;
static hud_state_t       g_hud_st;      /* o que a tela desenha e a aba MAPA le */
static hud_state_t       g_hud_teste;   /* so para saber se o jogo ja comecou */
static int               g_hud_forcar;  /* 1 = redesenha no proximo tick */

/* Ultimo retrato que foi para a tela de baixo. O HUD e estatico entre
 * mudancas: nao ha animacao dependente de tempo. Redesenhar a 10 Hz mesmo
 * quando nada mudou custava 0,44 a 0,82 ms por quadro no Azahar e derrubava
 * o menu de 60 para ~20 fps (o desenho de um quadro de HUD custa ~8 ms e cai
 * sempre no mesmo ponto do laco). Agora so desenha quando o estado muda; fps,
 * status, toque, selecao e lingua entram na comparacao. */
static int               g_hud_ultimo_valido;
static int               g_hud_ultima_lingua;
static hud_itens_state_t g_hud_ultimo_itens;
static hud_state_t       g_hud_ultimo_hud;

/* Preenche os retratos comparaveis e diz se a tela de baixo precisa ser
 * redesenhada. frames muda todo quadro e nao aparece na tela; o ponteiro hud
 * e o mesmo objeto sempre, entao os dois ficam de fora. forcar vem de
 * g_hud_forcar (troca de tela, idioma, fim do painel de log). */
static int hud_estado_mudou(int forcar, hud_itens_state_t* itens, hud_state_t* hud)
{
    *itens = g_itens;
    itens->hud = NULL;
    *hud = g_hud_st;
    hud->frames = 0;

    if (forcar || !g_hud_ultimo_valido)
        return 1;
    if (hud_lang_get() != g_hud_ultima_lingua)
        return 1;
    return memcmp(itens, &g_hud_ultimo_itens, sizeof(*itens)) != 0 ||
           memcmp(hud, &g_hud_ultimo_hud, sizeof(*hud)) != 0;
}

static void hud_estado_gravado(const hud_itens_state_t* itens,
                               const hud_state_t* hud)
{
    g_hud_ultimo_itens = *itens;
    g_hud_ultimo_hud = *hud;
    g_hud_ultima_lingua = hud_lang_get();
    g_hud_ultimo_valido = 1;
}

/* 1 = a tela de baixo ainda e da triforce da abertura. O jogo do Oracle gasta
 * os primeiros segundos em logotipo, tela de titulo e escolha de arquivo, e
 * nessa fase a RAM do jogo nao tem vida, sala nem inventario: mostrar o painel
 * ali e mostrar numero que nao existe. A triforce sai quando a RAM fica
 * plausivel E o jogo entra em wGameState >= 2 (o arquivo foi escolhido e
 * initializeGame rodou). Depois que o jogo ja rodou, a triforce volta se o
 * wGameState voltar a 0: e o reset do proprio jogo (Save & Quit) ou o QUIT do
 * port. Durante o jogo normal os estados sao 1, 2 e 3; so o reset zera. */
static int               g_baixo_triforce = 0;
static int               g_ja_esteve_no_jogo = 0; /* ja viu wGameState 2/3 */
static uint64_t          g_ok_desde_ms = 0;    /* desde quando a RAM esta plausivel */
static uint64_t          g_abertura_prox_ms = 0; /* proximo retrato do WRAM no log */
static void ages_entra_titulo(void);

/* Diagnostico de artefato de tela: quantos quadros o ppu.c ainda tem de gravar
 * em sdmc:/gbrt-dump/ e a trava que impede pedir de novo com L+R segurados. */
extern volatile int      gbrt_dump_pedido;
static int               g_dump_pediu = 0;
static int               g_sala_antes = -1;    /* sala da ultima troca vista */
static int               g_grupo_antes = -1;   /* grupo da ultima troca vista */
static int               g_dumps_auto = 0;     /* quantas trocas ja renderam despejo */

/* --- Painel do log de boot na tela de baixo ------------------------------
 *
 * Nos primeiros segundos a tela de baixo mostra as ultimas linhas do log de
 * boot em vez do menu de abas. Sem isso, o unico canal de diagnostico do .cia
 * era o arquivo sdmc:/gbrt-boot.log, e um cartao que nao aceita escrita
 * deixava o port sem nenhum rastro. Com o painel, um print do celular ja diz
 * ate onde o boot chegou. Sai sozinho em 10 s, ou no primeiro toque/tecla. */
#define LOG_TELA_MS 10000

static uint64_t g_log_tela_ini = 0;   /* ms do boot em que o painel comecou */
static int      g_log_tela_on  = 0;   /* 1 = a tela de baixo e do painel */
static void log_tela_desenha(void);

void gb_platform_set_hud_auto(int on)
{
    g_hud_auto = on ? 1 : 0;
    /* Quem desliga o HUD automatico tem tela propria (teste de video): o
     * painel de log sai de cena junto, senao ele comeria a primeira tecla. */
    if (!g_hud_auto) g_log_tela_on = 0;
}

/* O SRAM do cartao mudou desde a ultima gravacao? Compara com a sombra do
 * sram.c, que guarda exatamente o que esta no arquivo. */
static int sram_pendente(void)
{
    if (!g_sram.size || !g_ctx || !g_ctx->eram) return 0;
    return memcmp(g_ctx->eram, g_sram.shadow, g_sram.size) != 0;
}

/* Hora do relogio do aparelho, em HH:MM, do jeito que o dono ve no menu do
 * 3DS. PTMSYSM_GetRtcTime devolve ms desde 01/01/2000 no fuso ja configurado,
 * entao somar a epoca de 2000 e ler com gmtime_r cai no mesmo horario. */
static void hora_do_3ds(char* out, size_t n)
{
    s64 ms = 0;
    time_t t;
    struct tm tm;

    if (out && n) out[0] = '\0';
    if (!out || n < 6) return;
    if (R_FAILED(ptmSysmInit())) return;
    if (R_SUCCEEDED(PTMSYSM_GetRtcTime(&ms))) {
        t = (time_t)(ms / 1000 + 946684800LL);
        if (gmtime_r(&t, &tm))
            snprintf(out, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
    }
    ptmSysmExit();
}

/* Botao GRAVAR da aba SALVAR: leva a RAM do jogo para o .sav no cartao SD
 * agora, sem esperar os 1000 ms de sossego do sram_tick(). */
static void grava_agora(void)
{
    if (!g_sram.size || !g_ctx || !g_ctx->eram) {
        g_itens.save_ok = 0;
        printf("gbrt/3ds: itens: GRAVAR sem SRAM montado\n");
        return;
    }
    if (sram_flush(&g_sram, g_ctx->eram, g_ctx->eram_size)) {
        g_itens.save_ok = 1;
        ++g_itens.save_contagem;
        hora_do_3ds(g_itens.save_hora, sizeof(g_itens.save_hora));
        printf("gbrt/3ds: itens: GRAVAR ok, %u escritas, hora %s\n",
               g_sram.writes, g_itens.save_hora[0] ? g_itens.save_hora : "--");
        sram_recado("SAVE OK");
    } else {
        g_itens.save_ok = 0;
        printf("gbrt/3ds: itens: GRAVAR falhou\n");
    }
}

/* Troca o idioma do painel e grava no cartao SD (definida mais abaixo). */
static void hud_idioma_troca(int lang);

/* Um toque na tela de baixo: escolhe a aba, marca o slot e equipa no A ou B. */
static void toque_processa(void)
{
    touchPosition t;
    hud_itens_alvo_t alvo;

    hidTouchRead(&t);

    /* 1) Tudo que o painel entregou, sem conversao, para o rodape da tela de
     *    baixo mostrar no aparelho: e assim que se descobre a faixa util
     *    (py 0..191 ou 0..239) e se o eixo vem trocado. */
    g_itens.cru_x = (int)t.px;
    g_itens.cru_y = (int)t.py;
    if ((int)t.px > g_itens.cru_max_x) g_itens.cru_max_x = (int)t.px;
    if ((int)t.py > g_itens.cru_max_y) g_itens.cru_max_y = (int)t.py;

    /* 2) Conta 1:1 com o desenho (320x240, origem no canto de cima a esquerda).
     *    Se o primeiro print mostrar o eixo trocado, e esta linha que muda. */
    g_itens.toque_x = (int)t.px;
    g_itens.toque_y = (int)t.py;
    ++g_itens.toque_contagem;

    alvo = hud_itens_hit(g_itens.aba, (int)t.px, (int)t.py);
    switch (alvo.tipo) {
    case HUD_ALVO_ABA:
        g_itens.aba = alvo.indice;
        printf("gbrt/3ds: itens: aba %d\n", alvo.indice);
        break;

    case HUD_ALVO_SLOT:
        g_itens.selecionado = alvo.indice;
        break;

    case HUD_ALVO_A:
    case HUD_ALVO_B: {
        int id = -1;
        if (hud_itens_equipa(&g_itens, alvo.tipo, &id) && id > 0) {
            /* Sem ROM (teste de video) nao ha WRAM para escrever: o toque so
             * muda a tela, que e justamente o que o teste quer provar. */
            int ok = 1;
            if (g_ctx) {
                ok = (alvo.tipo == HUD_ALVO_A)
                   ? oracle_write_item_a(g_ctx, id)
                   : oracle_write_item_b(g_ctx, id);
            }
            if (ok) {
                hud_itens_confirma(&g_itens, alvo.tipo, id);
                printf("gbrt/3ds: itens: %02X %s no botao %s%s\n", id,
                       hud_item_nome(id),
                       alvo.tipo == HUD_ALVO_A ? "A" : "B",
                       g_ctx ? "" : " (sem ROM: so a tela)");
            }
        } else {
            printf("gbrt/3ds: itens: slot vazio, nada para equipar\n");
        }
        break; }

    case HUD_ALVO_GRAVAR:
        grava_agora();
        break;

    case HUD_ALVO_IDIOMA:
        /* A linha inteira e alvo, entao quem decide o idioma e a caixa em que o
         * dedo caiu: da esquerda da caixa PT para a esquerda e ingles. */
        hud_idioma_troca((int)t.px >= HUD_CFG_PT_X ? HUD_LANG_PT : HUD_LANG_EN);
        break;

    default:
        break;
    }

    g_hud_forcar = 1;
}

/* --- Configuracao do painel (idioma e audio) no cartao SD ---------------- */

/* Toda mudanca passa por aqui: marca o arquivo como desatualizado e a gravacao
 * acontece no proximo tique do HUD (10 Hz), nunca no meio de uma tecla. Gravar
 * um arquivo pode custar dezenas de ms no cartao SD, e isso nao cabe no quadro. */
static int g_cfg_sujo = 0;

static void hud_cfg_grava(void);

static void hud_cfg_marca(void)
{
    g_cfg_sujo = 1;
}

static void hud_cfg_pendente(void)
{
    if (g_cfg_sujo) hud_cfg_grava();
}

/* O HUD nao fala com o cartao SD: quem le e grava este arquivo e o backend. Os
 * dois unicos pontos de contato sao hud_lang_get()/hud_lang_set(), aqui embaixo.
 * Formato: uma chave por linha, "chave=valor". Chave desconhecida e ignorada,
 * para o arquivo poder ganhar campo novo sem quebrar a build antiga. */
static void hud_cfg_caminho(char* out, size_t n)
{
    snprintf(out, n, "%s/hud.cfg", g_save_dir);
}

/* O caminho aparece na tela de baixo, e a fonte 8x8 do HUD so tem maiuscula:
 * a copia para o HUD e convertida, o arquivo continua no caminho de verdade. */
static void hud_cfg_caminho_hud(const char* caminho)
{
    size_t i;

    for (i = 0; caminho[i] && i + 1 < sizeof(g_itens.cfg_caminho); ++i) {
        const char c = caminho[i];
        g_itens.cfg_caminho[i] =
            (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
    }
    g_itens.cfg_caminho[i] = '\0';
}

static void hud_cfg_grava(void)
{
    char caminho[256];
    FILE* f;

    g_cfg_sujo = 0;
    mkdir("sdmc:/3ds", 0777);
    mkdir(g_save_dir, 0777);
    hud_cfg_caminho(caminho, sizeof(caminho));
    f = fopen(caminho, "wb");
    if (!f) {
        g_itens.cfg_ok = 0;
        boot_log("cfg: cartao recusou a escrita de %s", caminho);
        return;
    }
    fprintf(f, "# oracle-recompiled: hud.cfg\n");
    fprintf(f, "lang=%s\n", hud_lang_code(hud_lang_get()));
    fprintf(f, "quality=%d\n", g_aos_on ? 1 : 0);
    fprintf(f, "pan=%d\n", g_pan_on ? 1 : 0);
    fprintf(f, "lr_swap=%d\n", g_lr_swap ? 1 : 0);
    if (fclose(f) != 0) {
        g_itens.cfg_ok = 0;
        boot_log("cfg: falha ao fechar %s", caminho);
        return;
    }
    g_itens.cfg_ok = 1;
    boot_log("cfg: gravado %s (lang=%s, lr_swap=%d)", caminho,
             hud_lang_code(hud_lang_get()), g_lr_swap);
}

/* Le o arquivo no boot. Sem arquivo o padrao e ingles, que e o que o hud_i18n
 * ja traz de fabrica; arquivo ilegivel nao e erro, e so o padrao de novo. */
static void hud_cfg_le(void)
{
    char caminho[256], linha[96];
    FILE* f;
    int achou = 0;

    hud_cfg_caminho(caminho, sizeof(caminho));
    hud_cfg_caminho_hud(caminho);
    g_itens.cfg_ok = -1;

    f = fopen(caminho, "rb");
    if (!f) {
        boot_log("cfg: sem %s, ingles de fabrica", caminho);
        return;
    }
    while (fgets(linha, sizeof(linha), f)) {
        char* igual = strchr(linha, '=');
        char* valor;
        char* fim;

        if (!igual) continue;                  /* comentario ou linha vazia */
        *igual = '\0';
        valor = igual + 1;
        while (*valor == ' ' || *valor == '\t') ++valor;
        fim = valor + strlen(valor);
        while (fim > valor && (fim[-1] == '\n' || fim[-1] == '\r' ||
                               fim[-1] == ' ' || fim[-1] == '\t')) {
            --fim;
        }
        *fim = '\0';

        if (strcmp(linha, "lang") == 0) {
            hud_lang_set(hud_lang_from_code(valor));
            ++achou;
        } else if (strcmp(linha, "quality") == 0) {
            g_aos_on = (valor[0] == '1');
            ++achou;
        } else if (strcmp(linha, "pan") == 0) {
            g_pan_on = (valor[0] == '1');
            ++achou;
        } else if (strcmp(linha, "lr_swap") == 0) {
            g_lr_swap = (valor[0] == '1');
            ++achou;
        }
    }
    fclose(f);
#if !ORACLE_JOGO
    /* No Ages o R e o escudo. O lr_swap antigo, que existia so para trocar as
     * duas abas do rodape, nao pode inverter o escudo. O valor continua sendo
     * lido e gravado para o Seasons, mas o Ages ignora. */
    if (g_lr_swap) boot_log("cfg: lr_swap=1 ignorado no Ages (R e escudo)");
    g_lr_swap = 0;
#endif
    boot_log("cfg: lido %s (%d chaves, lang=%s, lr_swap=%d)", caminho, achou,
             hud_lang_code(hud_lang_get()), g_lr_swap);
}

/* Troca o idioma e grava na hora: a escolha tem que sobreviver a fechar o app,
 * senao o seletor nao serve para nada no aparelho. */
static void hud_idioma_troca(int lang)
{
    hud_lang_set(lang);
    hud_cfg_marca();
    g_itens.cfg_ok = -1;
    g_hud_forcar = 1;
    printf("gbrt/3ds: idioma %s\n", hud_lang_code(hud_lang_get()));
}

/* Le do WRAM o que as abas mostram. Roda junto com o desenho (10 Hz). */
static void itens_atualiza(void)
{
    uint8_t slots[HUD_ITENS_SLOTS];
    int a = 0, b = 0;

    g_itens.hud = &g_hud_st;

    if (oracle_read_inventory(g_ctx, slots, &a, &b)) {
        memcpy(g_itens.slot, slots, sizeof(slots));
        g_itens.item_a = (uint8_t)a;
        g_itens.item_b = (uint8_t)b;
        g_itens.slot_valido = 1;
    } else {
        /* Grade vazia e um estado valido. Nao manter os icones antigos: o
         * oracle_read_inventory devolve 0 tanto para grade vazia quanto para
         * WRAM invalida, e o cartao X/Y precisa continuar mostrando a verdade. */
        memset(g_itens.slot, 0, sizeof(g_itens.slot));
        g_itens.slot_valido = 0;
    }

    /* Aneis do Ages (a caixa de 5, o bitfield dos 64 e o id ativo).
     * No Seasons o campo fica zerado e ninguem le. */
    {
        oracle_aneis_t aneis;
        oracle_read_rings(g_ctx, &aneis);
        for (int i = 0; i < ORACLE_ANEIS_CAIXA_N; ++i) {
            const uint8_t v = aneis.caixa[i];
            g_itens.ages_caixa[i] = (v == 0xFF || v >= 64) ? -1 : (int)v;
        }
        memcpy(g_itens.ages_obtidos, aneis.obtidos, sizeof(g_itens.ages_obtidos));
        g_itens.ages_total_aneis = aneis.total;
        g_itens.ages_anel_ativo = aneis.ativo;
        if (g_itens.ages_total_aneis <= 0)
            g_itens.ages_anel_sel = 0;
        else if (g_itens.ages_anel_sel < 0)
            g_itens.ages_anel_sel = 0;
        else if (g_itens.ages_anel_sel >= g_itens.ages_total_aneis)
            g_itens.ages_anel_sel = g_itens.ages_total_aneis - 1;
    }

    /* Equipamento e progresso das telas CAMPO e GEAR (somente leitura). Os
     * itens X/Y vem da ponte; aqui ficam os niveis de espada/escudo e o
     * progresso. */
    {
        oracle_gear_t gear;

        if (oracle_read_gear(g_ctx, &gear)) {
            g_itens.item_a = (uint8_t)(gear.item_a < 0 ? 0 : gear.item_a);
            g_itens.item_b = (uint8_t)(gear.item_b < 0 ? 0 : gear.item_b);
            g_itens.ages_espada_nivel = gear.espada_nivel;
            g_itens.ages_escudo_nivel = gear.escudo_nivel;
            g_itens.ages_essencias = gear.essencias;
            g_itens.ages_heart_pieces = gear.heart_pieces;
        } else {
            g_itens.ages_espada_nivel = -1;
            g_itens.ages_escudo_nivel = -1;
            g_itens.ages_essencias = -1;
            g_itens.ages_heart_pieces = -1;
        }
    }

#if !ORACLE_JOGO
    /* No Ages os dois itens equipados sao os canais X/Y da ponte; os bytes
     * nativos wInventoryA/B sao sentinela (escudo e espada fixos) e nao servem
     * mais de fonte para o cartao. */
    {
        int x = 0, y = 0;

        if (oracle_control_bridge_get_xy(g_ctx, &x, &y)) {
            g_itens.item_a = (uint8_t)(x < 0 ? 0 : x);
            g_itens.item_b = (uint8_t)(y < 0 ? 0 : y);
        }
    }
#endif

    g_itens.sram_bytes    = (int)g_sram.size;
    g_itens.save_pendente = sram_pendente();
    /* A aba CONFIG mostra o que as teclas Y e X deixaram ligado. */
    g_itens.audio_qualidade = g_aos_on ? 1 : 0;
    g_itens.audio_pan       = g_pan_on ? 1 : 0;

    /* Idioma ou audio mudaram: grava o hud.cfg aqui, fora do caminho da tecla. */
    hud_cfg_pendente();
}

/* O estado da tela de abas, para o teste de video desenhar o menu sem ROM e
 * deixar o toque mexer nele. Com o jogo rodando nao precisa ser chamado. */
hud_itens_state_t* gb_platform_itens_state(void)
{
    return &g_itens;
}

/* Publico: o teste de video (test/video_test.c) usa esta mesma funcao para
 * mandar um framebuffer RGB565 320x240 para a tela de baixo. Assim o aparelho
 * testa o caminho de verdade, e nao uma copia dele. */
void gb_platform_show_hud(const uint16_t* px)
{
    if (!px) return;
#if GBRT_BLIT_THREAD
    if (g_blit_ligado) {
        /* Fora do laco principal: copia a imagem pronta para o buffer que a
         * thread nao esta lendo e avisa. 153 KB de copia custam ~100 us, contra
         * 6,9 ms do desenho completo aqui dentro. */
        const int idx = g_baixo_idx ^ 1;
        memcpy(g_baixo_buf[idx], px, sizeof g_baixo_buf[0]);
        g_baixo_idx = idx;
        g_baixo_novo = 1;
        LightEvent_Signal(&g_blit_tem_servico);
        return;
    }
#endif
    uint8_t* fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    if (!fb || !px) return;
    hud_to_gsp_bgr8(fb, px, BOT_W, BOT_H);
    gfxFlushBuffers();
    gfxScreenSwapBuffers(GFX_BOTTOM, false);
}

/* Desenha o painel do log de boot na tela de baixo. Le o anel da RAM, entao
 * funciona mesmo quando o arquivo no cartao nunca abriu. */
static void log_tela_desenha(void)
{
    static char linhas[BOOT_LOG_RAM_LINHAS][BOOT_LOG_RAM_TEXTO];
    unsigned n = boot_log_ram(linhas, BOOT_LOG_RAM_LINHAS);
    const uint64_t now = osGetTime();

    if (n > HUD_LOG_LINHAS) n = HUD_LOG_LINHAS;
    hud_log_render(g_hud_px, BOT_W, BOT_H, linhas, (int)n,
                   boot_log_aberto(),
                   (unsigned)(now >= g_log_tela_ini ? now - g_log_tela_ini : 0));
    gb_platform_show_hud(g_hud_px);
}

/* Tela de abertura: a triforce so na tela de baixo por HUD_SPLASH_MS, antes de o
 * GBC dar o primeiro quadro. A tela de cima fica preta e recebe o jogo no fim.
 * Qualquer tecla de acao encurta a espera. Devolve 1 se o splash rodou, 0 se o
 * modo de diagnostico foi pedido (SELECT apertado no boot), e nesse caso quem
 * chama mantem o painel do log na tela de baixo.
 *
 * O log do boot continua indo para sdmc:/gbrt-boot.log em qualquer dos dois
 * caminhos: o painel e so a copia visivel das mesmas linhas. */
static int splash_roda(void)
{
    /* Um buffer de 400x240 RGB565 = 192 KB. Estatico porque a pilha do laco
     * principal nao tem essa folga, e o splash roda uma vez por sessao. */
    static uint16_t px[TOP_W * TOP_H];
    uint8_t* fb;
    uint64_t ini;
    int t = 0;

    hidScanInput();
    if (hidKeysHeld() & KEY_SELECT) {
        boot_log("boot: SELECT apertado, painel do log no lugar do splash");
        return 0;
    }

    ini = osGetTime();

    /* A triforce e so da tela de baixo. A de cima entra preta e entrega o lugar
     * ao jogo no fim do splash: pinta uma vez, aqui, porque ninguem mais mexe
     * nessa tela ate o GBC dar o primeiro quadro. */
    {
        int i;
        for (i = 0; i < TOP_W * TOP_H; i++) px[i] = 0;
        fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
        if (fb) {
            hud_to_gsp_bgr8(fb, px, TOP_W, TOP_H);
            gfxFlushBuffers();
            gfxScreenSwapBuffers(GFX_TOP, true);
        }
    }

    while (t < HUD_SPLASH_MS) {
        int teclas;

        t = (int)(osGetTime() - ini);
        if (t < 0) t = 0;

        /* Tela de baixo: a triforce com o credito do port. Aqui a conversao e
         * direta, sem passar pelo gb_platform_show_hud, porque a thread do
         * blit nao esta desenhando nada durante a abertura. O tempo fica preso
         * em HUD_SPLASH_PARADO_MS: a tela de baixo nao apaga no fim do splash,
         * ela para acesa e o jogo assume a de cima. */
        hud_splash_baixo(g_hud_px, BOT_W, BOT_H,
                         t < HUD_SPLASH_PARADO_MS ? t : HUD_SPLASH_PARADO_MS);
        fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
        if (fb) {
            hud_to_gsp_bgr8(fb, g_hud_px, BOT_W, BOT_H);
            gfxFlushBuffers();
            gfxScreenSwapBuffers(GFX_BOTTOM, false);
        }

        gspWaitForVBlank();

        hidScanInput();
        teclas = hidKeysDown() & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START);
        if (teclas) {
            boot_log("boot: splash pulado com tecla");
            break;
        }
    }

    /* A tela de baixo nao vai para o painel agora: fica na triforce, parada, ate
     * o jogo comecar (ver g_baixo_triforce). Redesenha uma vez no instante em
     * que a animacao para, e nao no fim do splash: no fim a triforce ja esta
     * apagada (alfa 0, medido no PC com hud_splash_probe), e congelar aquele
     * quadro deixava a tela de baixo preta a abertura inteira. Uma troca de
     * buffer so, entao nao custa nada depois: ninguem mais mexe nessa tela ate
     * o jogo comecar. */
    hud_splash_baixo(g_hud_px, BOT_W, BOT_H, HUD_SPLASH_PARADO_MS);
    fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    if (fb) {
        hud_to_gsp_bgr8(fb, g_hud_px, BOT_W, BOT_H);
        gfxFlushBuffers();
        gfxScreenSwapBuffers(GFX_BOTTOM, false);
    }
    g_baixo_triforce = 1;
    boot_log("boot: triforce na tela de baixo ate o jogo comecar");

    return 1;
}

/* --- Topo com X/Y ---------------------------------------------------------
 *
 * O topo e desenhado pelo jogo (240x216 em (80,12)), nao pelo HUD do port.
 * A regiao dos dois cartoes nativos (B e A) e coberta com o creme medido na
 * captura 1.6.4, e por cima vao os rotulos X/Y, as hastes e os icones 16x16
 * autenticos. Rupia, contador e coracoes nativos ficam como estao: esta
 * camada nao mexe neles.
 *
 * A geometria e a do mockup aprovado em 800x480 dividida por 2:
 *   rotulo X (81,14)  hastes x=89 e x=130  icone x=103
 *   rotulo Y (141,14) hastes x=149 e x=190 icone x=163
 * Os rotulos ficam 1 px a esquerda do mockup para deixar 1 px de creme entre
 * a ultima coluna do glifo e a haste, como no B/A nativo (captura 1.6.4:
 * B em x=82..87 com a haste em x=89; A em x=142..147 com a haste em x=149).
 * As hastes vao de y=14 a y=34 e os icones de y=16 a y=31, como no mockup.
 * O rotulo usa os glifos X/Y do proprio HUD do port (8x8, traco de 2 px),
 * pois o gfx_hud original nao tem tiles de X/Y; os icones sao os mesmos 16x16
 * de hud_item_icons.c, sem esticar, com a paleta RGB565 convertida para BGR8.
 *
 * O portao de visibilidade le o estado do jogo, nao o menu do port: durante
 * o campo o topo continua com X/Y tambem com o painel ITS/GEAR aberto embaixo.
 * Quando o jogo esconde o HUD (cutscene, menu START, transicao) ou muda de
 * estado, a camada sai e o topo nativo volta a aparecer. */
#define TOPO_XY_CREME_R 255
#define TOPO_XY_CREME_G 214
#define TOPO_XY_CREME_B 140

static int g_topo_xy_visivel;
static int g_topo_xy_item_x;
static int g_topo_xy_item_y;

static const uint8_t topo_xy_glifo_x[8] = {
    0x66, 0x66, 0x3C, 0x18, 0x3C, 0x66, 0x66, 0x00
};
static const uint8_t topo_xy_glifo_y[8] = {
    0x66, 0x66, 0x66, 0x3C, 0x18, 0x18, 0x18, 0x00
};

static void topo_xy_pixel(uint8_t* fb, int x, int y,
                          int r, int g, int b)
{
    const size_t i = ((size_t)x * TOP_H + (TOP_H - 1 - y)) * 3;
    fb[i + 0] = (uint8_t)b;
    fb[i + 1] = (uint8_t)g;
    fb[i + 2] = (uint8_t)r;
}

static void topo_xy_retangulo(uint8_t* fb, int x, int y, int w, int h,
                              int r, int g, int b)
{
    for (int dy = 0; dy < h; ++dy)
        for (int dx = 0; dx < w; ++dx)
            topo_xy_pixel(fb, x + dx, y + dy, r, g, b);
}

static void topo_xy_glifo(uint8_t* fb, int x, int y, const uint8_t* bits)
{
    for (int row = 0; row < 7; ++row) {
        const uint8_t b = bits[row];
        for (int col = 0; col < 8; ++col) {
            if (b & (uint8_t)(0x80u >> col))
                topo_xy_pixel(fb, x + col, y + row, 0, 0, 0);
        }
    }
}

static void topo_xy_icone(uint8_t* fb, int x, int y, int id)
{
    const hud_icone_t* ic = hud_item_icone(0, id);
    const unsigned short* pal;

    if (!ic || ic->pal >= HUD_ICONE_PALETAS) return;
    pal = hud_icone_paletas_ages[ic->pal];

    for (int iy = 0; iy < HUD_ICONE_LADO; ++iy) {
        for (int ix = 0; ix < HUD_ICONE_LADO; ++ix) {
            const unsigned char idx = ic->pix[iy * HUD_ICONE_LADO + ix];
            unsigned short c;
            int r, g, b;

            if (idx == 0 || idx >= 4) continue;  /* 0 e o fundo da celula */
            c = pal[idx];
            r = ((c >> 11) & 31) * 255 / 31;
            g = ((c >> 5) & 63) * 255 / 63;
            b = (c & 31) * 255 / 31;
            topo_xy_pixel(fb, x + ix, y + iy, r, g, b);
        }
    }
}

/* Le o que a camada vai mostrar. Roda na thread principal, antes do blit. */
static void hud_topo_xy_prepara(void)
{
    g_topo_xy_visivel = 0;
    g_topo_xy_item_x = 0;
    g_topo_xy_item_y = 0;

    if (!g_hud_auto || !g_ctx || g_baixo_triforce) return;
    if (!oracle_hud_topo_visivel(g_ctx)) return;

    g_topo_xy_visivel = 1;
    g_topo_xy_item_x = g_itens.item_a;
    g_topo_xy_item_y = g_itens.item_b;
}

/* Desenha o retrato preparado. Pode rodar na thread de blit. */
static void hud_topo_xy_desenha(uint8_t* fb)
{
    if (!fb || !g_topo_xy_visivel) return;

    /* Cobre so os cartoes B/A nativos, de x=80 a x=197. A rupia nativa comeca
     * em x=202 e os coracoes em x=236; o contador fica entre os dois. */
    topo_xy_retangulo(fb, 80, 12, 118, 24,
                      TOPO_XY_CREME_R, TOPO_XY_CREME_G, TOPO_XY_CREME_B);

    topo_xy_glifo(fb, 81, 14, topo_xy_glifo_x);
    topo_xy_glifo(fb, 141, 14, topo_xy_glifo_y);

    topo_xy_retangulo(fb, 89, 14, 2, 21, 0, 0, 0);
    topo_xy_retangulo(fb, 130, 14, 2, 21, 0, 0, 0);
    topo_xy_retangulo(fb, 149, 14, 2, 21, 0, 0, 0);
    topo_xy_retangulo(fb, 190, 14, 2, 21, 0, 0, 0);

    if (g_topo_xy_item_x > 0)
        topo_xy_icone(fb, 103, 16, g_topo_xy_item_x);
    if (g_topo_xy_item_y > 0)
        topo_xy_icone(fb, 163, 16, g_topo_xy_item_y);
}

static void hud_tick(void)
{
    const uint64_t now = osGetTime();      /* ms desde o boot */
    int forcar = 0;

    /* No teste de video a tela de baixo e do teste: nao ha jogo para ler, e
     * deixar o HUD automatico aqui apagaria a cena em 100 ms. */
    if (!g_hud_auto) return;

    ++g_fps_frames;
    if (now - g_fps_last_ms >= 1000) {
        g_fps = (int)g_fps_frames;
        g_fps_frames = 0;
        g_fps_last_ms = now;
        /* Nada de escrever o log no cartao aqui. Medido no New 2DS: um despejo
         * custa 6,1 a 16,1 ms dentro do quadro (log de 14/12/2026, linha `sd:
         * despejo`), o quadro inteiro ja gasta ~13 ms, entao o despejo derruba
         * um VBlank (engasgo de 33 ms). De 5 em 5 s era um engasgo a cada 5 s;
         * de 30 em 30 s ainda tirava um VBlank a cada 30 s e, com a fila de
         * 512x3 (26 ms), esvaziava o DSP e cortava o som. A gravacao agora e no
         * shutdown ou no L+R (ver boot_log.c). */
    }

    /* Primeiros 10 s: a tela de baixo e do log de boot, nao do menu de abas. */
    if (g_log_tela_on) {
        if (now - g_log_tela_ini < LOG_TELA_MS) {
            log_tela_desenha();
            return;
        }
        g_log_tela_on = 0;
        g_hud_forcar  = 1;
        boot_log("log: painel da tela de baixo sai, menu de abas assume");
    }

    if (g_hud_forcar) {
        forcar = 1;
        g_hud_forcar = 0;
        g_hud_last_ms = 0;
    }
    if (g_hud_last_ms && now - g_hud_last_ms < HUD_PERIOD_MS) return;
    g_hud_last_ms = now;

    /* A tela de baixo continua na triforce da abertura ate o jogo comecar de
     * verdade. O sinal e wGameState ($C2EE): 0 = initializeGame, 1 =
     * loadingRoom, 2 = standardGameState, 3 = linkSummonedCutscene. No
     * logotipo e no seletor de arquivo o jogo ainda nao chamou initializeGame,
     * entao o byte fica em 0; a RAM pode ficar plausivel ali porque o seletor
     * le o resumo do save para desenhar a lista. Ate 13/12/2026 o portao era
     * so a RAM plausivel; depois virou RAM plausivel + uma tecla de acao + 1 s,
     * e as duas versoes abriam o painel no seletor quando a tecla era START.
     * Agora o portao espera o estado de jogo de verdade, entao so troca a tela
     * de baixo depois que o arquivo foi escolhido e initializeGame rodou.
     *
     * Saida de seguranca: 20 s de RAM plausivel sem wGameState 2/3 tambem solta
     * o painel. Sem isso, um endereco que mudasse numa ROM futura deixaria a
     * tela de baixo na triforce para sempre, e HUD que nao volta e pior que HUD
     * atrasado. */
    if (g_baixo_triforce) {
        const int ok = (oracle_read_hud_state(g_ctx, &g_hud_teste)
                        & ORACLE_HUD_LIDO_OK) != 0;
        const int estado = oracle_estado_jogo(g_ctx);

        /* Uma linha a cada 300 ms enquanto a triforce esta na tela de baixo: e
         * o retrato que mostra, no log, o que o WRAM tem no logotipo, no titulo
         * e no seletor de arquivo. Sem esse retrato qualquer portao e chute. */
        if (!g_abertura_prox_ms || now >= g_abertura_prox_ms) {
            static oracle_diag_t ultimo;
            static int tem_ultimo, ultimo_ok;
            oracle_diag_t d;

            g_abertura_prox_ms = now + 300;
            memset(&d, 0, sizeof d);
            oracle_diag_abertura(g_ctx, &d);
            /* So registra quando o retrato muda. O titulo e o seletor de arquivo
             * ficam segundos com os mesmos bytes, e repetir a linha a cada
             * 300 ms enchia as 40 linhas que vao ao cartao na hora, empurrando
             * para o buffer (que so sai no shutdown) justamente as linhas do
             * jogo que interessam. */
            if (!tem_ultimo || ok != ultimo_ok ||
                memcmp(&d, &ultimo, sizeof d) != 0) {
                boot_log("abertura: vida %02X/%02X, rupees %02X%02X, grupo %02X, "
                         "sala %02X, dun %02X, itens %02X/%02X, anel %02X, ok %d, "
                         "estado %d",
                         (unsigned)d.vida_cur, (unsigned)d.vida_max,
                         (unsigned)d.rupees_hi, (unsigned)d.rupees_lo,
                         (unsigned)d.grupo, (unsigned)d.sala, (unsigned)d.dungeon,
                         (unsigned)d.item_a, (unsigned)d.item_b, (unsigned)d.anel,
                         ok, estado);
                ultimo = d;
                ultimo_ok = ok;
                tem_ultimo = 1;
            }
        }

        if (!ok) {
            g_ok_desde_ms = 0;
            return;
        }
        if (!g_ok_desde_ms) g_ok_desde_ms = now;

        if (estado == 2 || estado == 3) {
            g_baixo_triforce = 0;
            g_ja_esteve_no_jogo = 1;
            forcar = 1;   /* a triforce ocupava a tela de baixo */
            boot_log("boot: jogo comecou (wGameState=%d), a tela de baixo vira o painel",
                     estado);
        } else if (now - g_ok_desde_ms >= 20000) {
            g_baixo_triforce = 0;
            forcar = 1;
            boot_log("abertura: 20 s de RAM plausivel sem wGameState 2/3 (estado %d), "
                     "painel assume", estado);
        }
        if (g_baixo_triforce) return;
    }

    /* Depois que o jogo ja rodou, wGameState 0 e o reset do proprio jogo
     * (opcao Save & Quit do menu START+SELECT) ou o QUIT do port. O estado 1
     * aparece a cada troca de sala e nao pode armar a triforce. */
    if (!g_baixo_triforce && g_ctx) {
        const int estado = oracle_estado_jogo(g_ctx);

        if (estado == 2 || estado == 3) {
            g_ja_esteve_no_jogo = 1;
        } else if (estado == 0 && g_ja_esteve_no_jogo) {
            boot_log("abertura: jogo voltou ao titulo (wGameState=0), triforce de novo");
            ages_entra_titulo();
            return;
        }
    }

    /* Antes de desenhar: se o jogo salvou e a RAM sossegou, grava no SD. */
#if (defined(GBRT_PPU_TIME) || defined(GBRT_LENTO)) && !defined(GBRT_PROFILE)
    sd_mede_save();
#else
    (void)sram_batida();
#endif

    hud_state_t* st = &g_hud_st;
    uint64_t t_parte = agora_tique();
    memset(st, 0, sizeof(*st));
    oracle_read_hud_state(g_ctx, st);
    st->fps       = g_fps;
    st->frames    = g_frame_count;
    st->wram_bank = g_ctx ? (int)g_ctx->wram_bank : 0;
    if (now < g_status_until_ms && g_status_text[0]) {
        snprintf(st->status, sizeof(st->status), "%s", g_status_text);
    }
    st->audio_dropped = g_audio_ok ? (unsigned)ndspGetDroppedFrames() : 0u;

    /* Le o inventario do WRAM e desenha a aba escolhida. */
    itens_atualiza();
    g_f_hud_ler += agora_tique() - t_parte;
    t_parte = agora_tique();

    /* O retrato comparavel e decidido uma vez; o desenho so acontece se o
     * estado mudou (ou se alguem pediu g_hud_forcar), para o menu estatico nao
     * gastar 8 ms a cada 100 ms. */
    hud_itens_state_t cmp_itens;
    hud_state_t cmp_hud;
    const int desenhar = hud_estado_mudou(forcar, &cmp_itens, &cmp_hud);

#if GBRT_BLIT_THREAD
    /* Com a thread, o laco nao desenha nada: copia o estado para o retrato dela.
     * A copia e de struct pequena, custa microssegundos, e a thread faz o desenho
     * de 320x240 enquanto o laco ja esta no proximo quadro do GBC. */
    if (g_blit_ligado) {
        if (!g_hud_ocupado && desenhar) {
            g_hud_retrato  = *st;
            g_itens_retrato = g_itens;
            g_itens_retrato.hud = &g_hud_retrato;
            g_hud_ocupado = 1;
            g_hud_novo    = 1;
            ++g_f_redraws;
            hud_estado_gravado(&cmp_itens, &cmp_hud);
            LightEvent_Signal(&g_blit_tem_servico);
        }
        g_f_hud_desenho += agora_tique() - t_parte;
        t_parte = agora_tique();
        st = &g_hud_retrato;    /* os logs abaixo leem o mesmo estado */
    } else
#endif
    {
        if (desenhar) {
            ++g_f_redraws;
            baixo_desenha(g_hud_px, BOT_W, BOT_H, &g_itens);
        }
        g_f_hud_desenho += agora_tique() - t_parte;
        t_parte = agora_tique();
    }

    /* Uma linha de log por andar/dungeon: e a evidencia de que a leitura da
     * RAM do mapa achou o bloco onde o jogo guarda o layout, e em qual banco. */
    {
        static int ultimo_dungeon = -2, ultimo_andar = -2;
        static int ultimo_valido = -1, ultimo_banco = -1;
        if (st->map.dungeon != ultimo_dungeon || st->map.floor_index != ultimo_andar ||
            st->map.valid != ultimo_valido || st->map.layout_bank != ultimo_banco) {
            ultimo_dungeon  = st->map.dungeon;
            ultimo_andar    = st->map.floor_index;
            ultimo_valido   = st->map.valid;
            ultimo_banco    = st->map.layout_bank;
            printf("gbrt/3ds: mapa: dungeon %d, andar %d/%d (%s), valido %d, "
                   "banco %d, offset 0x%04X, sala 0x%02X\n",
                   st->map.dungeon, st->map.floor_index + 1, st->map.floor_count,
                   st->map.floor_name, st->map.valid, st->map.layout_bank,
                   st->map.layout_offset, st->map.room_id);
        }
    }

    /* Uma linha de log por sala do overworld: e a evidencia de que a leitura
     * dos flags de sala do jogo achou a era certa (grupo par = $C700,
     * impar = $C800) e de que a sala atual caiu na celula esperada. */
    {
        static int ultimo_valido = -1, ultimo_era = -1, ultimo_grupo = -1;
        static int ultimo_sala = -1;
        if (st->world.valid != ultimo_valido || st->world.era != ultimo_era ||
            st->world.group != ultimo_grupo || st->world.room_id != ultimo_sala) {
            ultimo_valido = st->world.valid;
            ultimo_era    = st->world.era;
            ultimo_grupo  = st->world.group;
            ultimo_sala   = st->world.room_id;
            if (st->world.valid) {
                printf("gbrt/3ds: mundo: %s, grupo %d, sala 0x%02X em X %d Y %d, "
                       "vistas %d, janela %d,%d\n",
                       st->world.era_name, st->world.group, st->world.room_id,
                       st->world.x, st->world.y, st->world.visited_total,
                       st->world.window_x, st->world.window_y);
            } else if (st->map.valid) {
                printf("gbrt/3ds: mundo: fora do overworld (dungeon %d)\n",
                       st->map.dungeon);
            }
        }
    }

    g_f_hud_ler += agora_tique() - t_parte;   /* as duas linhas de log, raras */
    t_parte = agora_tique();
#if GBRT_BLIT_THREAD
    if (!g_blit_ligado)
#endif
    {
        if (desenhar) {
            gb_platform_show_hud(g_hud_px);
            g_f_hud_desenho += agora_tique() - t_parte;
            hud_estado_gravado(&cmp_itens, &cmp_hud);
        }
    }
}

/* --- Lifecycle ---------------------------------------------------------- */

/* Primeiro marco do log, antes do main.
 *
 * O main() monta o contexto e copia 1 MB de ROM dos 19 MB de codigo gerado
 * antes de chamar gb_platform_init(). Se o app morrer nesse trecho, sem esta
 * linha o arquivo de log nunca chegaria a existir e nao haveria como separar
 * "morreu antes do port comecar" de "morreu dentro do init". Construtor de C
 * roda no crt0 do libctru, entao esta linha sai antes de qualquer codigo do
 * jogo. Se o cartao ainda nao estiver montado aqui, o fopen falha calado e o
 * gb_platform_init() abre o log normalmente logo depois. */
__attribute__((constructor)) static void primeiro_marco(void)
{
    boot_log_configura("sdmc:/gbrt-boot.log", (boot_log_clock_fn)osGetTime);
    boot_log("preinit: crt0 chegou no backend, heap livre %u KB",
             (unsigned)(osGetMemRegionFree(MEMREGION_APPLICATION) / 1024));
}

bool gb_platform_init(int scale)
{
    (void)scale;                 /* 3DS: escala vem da janela (3/2 ou 5/3) */

    /* Primeira coisa do boot: abre o log no cartao SD. Num .cia o printf nao
     * aparece em lugar nenhum, entao este arquivo e o unico canal de
     * diagnostico se o port travar ou voltar sozinho para a tela inicial.
     * Ja aberto pelo construtor? Nao reabre, para nao apagar a linha dele. */
    if (!boot_log_aberto())
        boot_log_configura("sdmc:/gbrt-boot.log", (boot_log_clock_fn)osGetTime);
    boot_log("boot: inicio (%s, %s)", __DATE__, __TIME__);

    /* Opt into the New 3DS / New 2DS XL faster CPU (804 MHz + extra L2).
     * Without this, homebrew runs at the old-3DS-compatible 268 MHz even
     * on New-series hardware. No-op (and harmless) on original 3DS/2DS. */
    osSetSpeedupEnable(true);
    boot_log("boot: osSetSpeedupEnable, cpu do New 3DS pedido");
#if defined(GBRT_PPU_TIME) && !defined(GBRT_PROFILE)
    /* Marca no log qual build esta rodando. Sem isso nao da para saber se o
     * cartao esta com a build de diagnostico ou com a de entrega: as duas tem a
     * mesma identidade no menu e o log do aparelho nao trazia versao nenhuma. */
    boot_log("boot: build de diagnostico (mede PPU por linha e quadros lentos)");
#elif defined(GBRT_LENTO) && !defined(GBRT_PROFILE)
    boot_log("boot: build de diagnostico (quadros lentos e pior quadro, sem medir PPU por linha)");
#endif

    gfxInitDefault();
    boot_passo("BOOT GFX");
    /* GSP_BGR8_OES is the gfx default; set explicitly for clarity. */
    gfxSetScreenFormat(GFX_TOP, GSP_BGR8_OES);
    gfxSetScreenFormat(GFX_BOTTOM, GSP_BGR8_OES);
#if GBRT_BLIT_THREAD
    /* A thread do blit precisa de um segundo nucleo. O nucleo 1 e o do sistema e
     * so aceita uma thread quando o app pede uma fatia dele. 30% davam 6,9 ms
     * para os 2,5 ms de escala (a fatia e do nucleo inteiro, nao do quadro), e
     * agora ela tambem desenha a tela de baixo: 80% deixam folga para os dois
     * trabalhos caberem no mesmo quadro. Se o pedido ou a criacao falharem, o
     * caminho sincrono continua valendo e o log diz qual dos dois rodou. */
    {
        const Result r_apt = APT_SetAppCpuTimeLimit(80);
        LightEvent_Init(&g_blit_tem_servico, RESET_STICKY);
        LightEvent_Init(&g_blit_pronto, RESET_STICKY);
        LightEvent_Signal(&g_blit_pronto);   /* o primeiro quadro nao espera ninguem */
        g_blit_thread = threadCreate(blit_worker, NULL, 0x4000, 0x30, 1, false);
        g_blit_nucleo = 1;
        if (!g_blit_thread) {
            g_blit_thread = threadCreate(blit_worker, NULL, 0x4000, 0x30, -1, false);
            g_blit_nucleo = -1;
        }
        if (g_blit_thread) {
            g_blit_ligado = 1;
            boot_log("video: blit em thread propria, nucleo %d pedido (apt 0x%08x)",
                     g_blit_nucleo, (unsigned)r_apt);
        } else {
            boot_log("video: thread do blit falhou, blit no laco principal");
        }
    }
#endif
    /* A tela de baixo agora e o menu de abas desenhado a mao; o console de
     * debug saiu porque disputava o mesmo framebuffer. O primeiro quadro
     * mostra a aba ITENS com a grade ainda nao lida ("----"). */
    memset(g_hud_px, 0, sizeof(g_hud_px));
    memset(&g_itens, 0, sizeof(g_itens));
    memset(&g_hud_st, 0, sizeof(g_hud_st));
    g_itens.selecionado = -1;
    g_itens.toque_x = -1;
    g_itens.toque_y = -1;
    g_itens.cru_x = -1;
    g_itens.cru_y = -1;
    g_itens.hud = &g_hud_st;
    /* Qual tabela de icones usar nas celulas: Ages (0) ou Seasons (1). O
     * CMakeLists define ORACLE_GAME_SEASONS no build do Seasons. */
#if defined(ORACLE_GAME_SEASONS) && ORACLE_GAME_SEASONS
    g_itens.jogo = 1;
#else
    g_itens.jogo = 0;
    /* Estado inicial do Ages: CAMPO na tela de baixo (fora do menu), item 0
     * selecionado, sem anel ativo e configuracao fechada. */
    g_itens.selecionado = 0;
    g_itens.ages_tela = HUD_AGES_TELA_PADRAO;
    g_itens.ages_pausa = 0;
    g_itens.ages_pausa_sel = 0;
    g_itens.ages_confirma_sair = 0;
    g_itens.ages_cfg = 0;
    g_itens.ages_cfg_sel = 0;
    g_itens.ages_anel_ativo = -1;
    g_itens.ages_anel_sel = 0;
    g_itens.ages_total_aneis = 0;
    for (int i = 0; i < ORACLE_ANEIS_CAIXA_N; ++i) g_itens.ages_caixa[i] = -1;
#endif
    /* Idioma e audio escolhidos na sessao passada, lidos do cartao SD antes do
     * primeiro desenho: a tela de baixo ja nasce no idioma do jogador. */
    hud_cfg_le();
    g_itens.audio_qualidade = g_aos_on ? 1 : 0;
    g_itens.audio_pan       = g_pan_on ? 1 : 0;
    baixo_desenha(g_hud_px, BOT_W, BOT_H, &g_itens);
    /* Abertura: a triforce nas duas telas, no lugar do painel de texto. O painel
     * do log ficou como modo de diagnostico (SELECT apertado no boot), e o log
     * em arquivo continua valendo nos dois caminhos. */
    if (splash_roda()) {
        g_log_tela_ini = osGetTime();
        g_log_tela_on  = 0;
    } else {
        g_log_tela_ini = osGetTime();
        g_log_tela_on  = 1;
        log_tela_desenha();
    }
    boot_passo("BOOT HUD");
    build_lut();
    printf("gbrt/3ds: init, tela %dx%d, jogo %dx%d em (%d,%d)\n",
           TOP_W, TOP_H, DST_W, DST_H, g_off_x, g_off_y);
    printf("gbrt/3ds: save em %s\n", g_save_dir);
    boot_log("video: %dx%d na tela %dx%d em (%d,%d)",
             DST_W, DST_H, TOP_W, TOP_H, g_off_x, g_off_y);
    audio_init();
    printf("gbrt/3ds: audio %s\n", g_audio_ok ? "ndsp OK" : "desligado");
    boot_log("boot: audio %s", g_audio_ok ? "ndsp OK" : "desligado");
    return true;
}

void gb_platform_shutdown(void)
{
    /* Ultima gravacao do save antes de desmontar: o gb_context_destroy() so
     * grava se a RAM estiver habilitada, e o jogo pode ter saido com ela
     * desligada. */
    if (g_ctx && g_sram.size &&
        sram_flush(&g_sram, g_ctx->eram, g_ctx->eram_size)) {
        printf("gbrt/3ds: sav: gravado na saida (%u escritas)\n", g_sram.writes);
        boot_log("sav: gravado na saida (%u escritas)", g_sram.writes);
    }

    boot_log("fim: %u quadros, %u linhas de log", g_frame_count, boot_log_linhas() + 1);

    /* Ultima chance de gravar idioma e audio: se o app for fechado antes do
     * proximo tique do HUD, a escolha nao pode ficar so na RAM. */
    hud_cfg_pendente();

    if (g_audio_ok) {
        ndspExit();
        for (int i = 0; i < AWBUF_N; ++i)
            if (g_wbuf_mem[i]) linearFree(g_wbuf_mem[i]);
    }
#if GBRT_BLIT_THREAD
    /* Antes do gfxExit: a thread escreve no framebuffer da tela de cima. */
    if (g_blit_thread) {
        g_blit_ligado = 0;
        g_blit_sair = 1;
        LightEvent_Signal(&g_blit_tem_servico);
        threadJoin(g_blit_thread, 1000000000LL);
        threadFree(g_blit_thread);
        g_blit_thread = NULL;
    }
#endif
    gfxExit();
    boot_log_fecha();
    g_ctx = NULL;
}

void gb_platform_register_context(GBContext* ctx)
{
    g_ctx = ctx;
    GBPlatformCallbacks cbs;
    memset(&cbs, 0, sizeof(cbs));
    cbs.on_audio_sample  = xb_on_audio_sample;
    cbs.load_battery_ram = xb_load_battery_ram;
    cbs.save_battery_ram = xb_save_battery_ram;
    gb_set_platform_callbacks(ctx, &cbs);

    /* Teto de ciclos por chamada de gb_run_frame: um quadro do GBC (70224
     * ciclos). O jogo desliga o LCD na abertura e nas trocas de sala, e com o
     * LCD desligado o PPU nao levanta frame_done: sem teto a chamada emendava
     * 12 quadros (1,83 milhao de ciclos) numa tacada, o que dava 150 ms de
     * engasgo e despejava uns 200 ms de som de uma vez no anel do audio. Com o
     * teto, e com o laco do main esperando um VBlank por chamada, o port passa a
     * andar um quadro por VBlank com o LCD ligado ou desligado. */
    if (ctx) ctx->frame_budget = 70224u;

    /* Sem filtro era o comportamento antigo; aqui a sintese roda 4x acima da
     * taxa do DSP e um FIR corta em 15 kHz antes de decimar para 32730 Hz. */
    if (ctx && ctx->apu && gb_audio_configure(ctx->apu, SR, g_aos_on ? AOS : 1)) {
        gb_audio_set_pan(ctx->apu, g_pan_on);
        printf("gbrt/3ds: audio %d Hz, sobreamostragem %dx, panorama %s\n",
               gb_audio_get_output_rate(ctx->apu), gb_audio_get_oversample(ctx->apu),
               g_pan_on ? "ligado" : "desligado");
    }
    /* Prova, no cartao, qual ROM este build carregou: o titulo do cabecalho do
     * cartucho e "ZELDA NAYRU" no Ages e "ZELDA DIN" no Seasons. */
    if (ctx && ctx->rom) boot_log_rom(ctx->rom, (unsigned)ctx->rom_size);

    boot_log("ctx: rom %u B, eram %u B, audio %d Hz x%d",
             ctx ? (unsigned)ctx->rom_size : 0u,
             ctx ? (unsigned)ctx->eram_size : 0u,
             ctx && ctx->apu ? gb_audio_get_output_rate(ctx->apu) : 0,
             ctx && ctx->apu ? gb_audio_get_oversample(ctx->apu) : 0);

    /* O ROM ja esta montado neste ponto (o main chama oracle_*_init antes),
     * entao e aqui que o .sav do cartao SD entra na RAM do jogo. */
    sram_inicia(ctx);
}

/* Liga e desliga o filtro em tempo real, para comparar de ouvido no aparelho. */
static void audio_toggle_quality(void)
{
    if (!g_ctx || !g_ctx->apu) return;
    g_aos_on = !g_aos_on;
    gb_audio_configure(g_ctx->apu, SR, g_aos_on ? AOS : 1);
    snprintf(g_status_text, sizeof(g_status_text), "%s",
             g_aos_on ? hud_str(HUD_T_ST_AUDIO_ON) : hud_str(HUD_T_ST_AUDIO_OFF));
    g_status_until_ms = osGetTime() + 3000;
    hud_cfg_marca();          /* gravado no proximo tique do HUD */
}

/* Liga e desliga o panorama por canal, para comparar de ouvido no aparelho. */
static void audio_toggle_pan(void)
{
    if (!g_ctx || !g_ctx->apu) return;
    g_pan_on = g_pan_on ? 0 : 1;
    gb_audio_set_pan(g_ctx->apu, g_pan_on);
    snprintf(g_status_text, sizeof(g_status_text), "%s",
             g_pan_on ? hud_str(HUD_T_ST_PAN_ON) : hud_str(HUD_T_ST_PAN_OFF));
    g_status_until_ms = osGetTime() + 3000;
    hud_cfg_marca();          /* gravado no proximo tique do HUD */
}

/* --- Menu do Ages -------------------------------------------------------
 * O Start do Ages abre a pausa (CONTINUAR / SAIR), como no ALBW. Fora do menu
 * a tela de baixo mostra ITENS, a face principal; o menu abre nela por R ou
 * SELECT, abre em GEAR por L, ou abre pela regiao tocada (GEAR, ITENS, RINGS
 * ou MAPA). Dentro do menu, L mostra GEAR e R mostra ITENS; SELECT alterna
 * ITENS e RINGS, que e subpagina de ITENS. GEAR e somente leitura e e o unico
 * lugar de onde CONFIG abre; o mapa tem botao proprio na faixa de cima e
 * continua acessivel sem fechar o menu. O Seasons continua no HUD antigo
 * (hud_itens.c), selecionado em tempo de compilacao por ORACLE_JOGO.
 *
 * Tudo aqui roda bloqueado dentro de gb_platform_poll_events: o topo congela,
 * o laco do jogo nao avanca e hud_tick nao roda, entao o desenho da tela de
 * baixo e exclusivo deste laco. O audio deixa de ser alimentado enquanto o
 * menu esta aberto (g_ar = g_aw drena a fila de 3 buffers do DSP, ~26 ms) e
 * volta a ser alimentado quando o jogo retoma. */

static int g_idade_start_pend;   /* Start ja desceu sozinho; esperando soltar */
/* Start/Select que ainda estao pressionados quando um menu nosso fecha. Sem
 * isso, o START que fecha a pausa (ou um SELECT segurado) vaza para o jogo no
 * quadro seguinte e o jogo abre o menu original por cima. Cada tecla fica
 * ignorada ate ser solta. */
static uint32_t g_idade_teclas_ignorar;
/* Teclas dessa mascara que ja foram avisadas no log, para o aviso sair uma vez
 * por fechamento em vez de repetir a cada quadro enquanto a tecla segue presa. */
static uint32_t g_idade_teclas_avisadas;

/* Grade da lista de aneis em hud_ages.c: 6 colunas x 2 linhas, 12 por pagina.
 * O D-pad anda uma coluna por vez e X/Y viram uma pagina inteira. */
#define AGES_ANEIS_COLS     6
#define AGES_ANEIS_POR_PAG  12

/* Redesenha a tela de baixo agora, sem passar pelo hud_tick. */
static void ages_desenha_agora(void)
{
    const uint64_t now = osGetTime();
    hud_state_t* st = &g_hud_st;

    if (!g_ctx) return;
    memset(st, 0, sizeof(*st));
    oracle_read_hud_state(g_ctx, st);
    st->fps       = g_fps;
    st->frames    = g_frame_count;
    st->wram_bank = (int)g_ctx->wram_bank;
    if (now < g_status_until_ms && g_status_text[0])
        snprintf(st->status, sizeof(st->status), "%s", g_status_text);
    st->audio_dropped = g_audio_ok ? (unsigned)ndspGetDroppedFrames() : 0u;

    itens_atualiza();
    hud_ages_render(g_hud_px, BOT_W, BOT_H, &g_itens);
    gb_platform_show_hud(g_hud_px);
    g_hud_forcar = 1;
}

/* Coloca a tela de baixo de volta na triforce e zera o estado dos menus
 * nossos. Chamado quando o jogo volta ao titulo, tanto pelo QUIT do port
 * quanto pela opcao Save & Quit do menu original. */
static void ages_entra_titulo(void)
{
    g_baixo_triforce = 1;
    g_ok_desde_ms    = 0;
    g_abertura_prox_ms = 0;
    g_log_tela_on    = 0;
    g_idade_start_pend = 0;
    g_sala_antes     = -1;
    g_grupo_antes    = -1;

    g_itens.ages_tela          = HUD_AGES_TELA_PADRAO;
    g_itens.ages_pausa         = 0;
    g_itens.ages_pausa_sel     = 0;
    g_itens.ages_confirma_sair = 0;
    g_itens.ages_cfg           = 0;
    g_itens.ages_cfg_sel       = 0;
    g_itens.ages_anel_ativo    = -1;
    g_itens.ages_espada_nivel  = -1;
    g_itens.ages_escudo_nivel  = -1;
    g_itens.ages_essencias     = -1;
    g_itens.ages_heart_pieces  = -1;
    memset(&g_hud_st, 0, sizeof(g_hud_st));

    g_ar = g_aw;
    hud_splash_baixo(g_hud_px, BOT_W, BOT_H, HUD_SPLASH_PARADO_MS);
    gb_platform_show_hud(g_hud_px);
}

/* QUIT do ALBW: volta ao titulo sem salvar. O save de verdade e o do jogo
 * (START+SELECT ou o weathercock); o QUIT so reinicia a maquina do GBC. */
static void ages_volta_titulo(GBContext* ctx)
{
    boot_log("ages: QUIT sem salvar, volta ao titulo");

    if (ctx) {
        gb_context_reset(ctx, true);
        /* O reset nao limpa o WRAM: sem isto o portao le o 2 da partida
         * anterior e reabre o painel no lugar da triforce. */
        oracle_write_estado_jogo(ctx, 0);
    }

    ages_entra_titulo();
    gspWaitForVBlank();
    gspWaitForVBlank();
}

static void ages_cfg_aplica(int linha, int botao)
{
    g_itens.ages_cfg_sel = linha;

    if (linha == 0) {
        const int lang = botao ? HUD_LANG_PT : HUD_LANG_EN;
        if (hud_lang_get() != lang) {
            hud_idioma_troca(lang);
            boot_log("ages: idioma %s", hud_lang_code(lang));
        }
    } else if (linha == 1) {
        const int quer = (botao == 0);
        if ((g_aos_on ? 1 : 0) != quer) {
            audio_toggle_quality();
            boot_log("ages: audio %s", quer ? "ON" : "OFF");
        }
    } else {
        const int quer = (botao == 0);
        if ((g_pan_on ? 1 : 0) != quer) {
            audio_toggle_pan();
            boot_log("ages: panorama %s", quer ? "ON" : "OFF");
        }
    }
}

/* A alterna o valor da linha atual: lingua, audio ou panorama. */
static void ages_cfg_toggle(int linha)
{
    int alvo;

    if (linha == 0)
        alvo = (hud_lang_get() == HUD_LANG_EN) ? 1 : 0;
    else if (linha == 1)
        alvo = g_aos_on ? 1 : 0;
    else
        alvo = g_pan_on ? 1 : 0;

    ages_cfg_aplica(linha, alvo);
}

/* Troca o item do slot selecionado com o cartao de X ou Y, como o @equipItem
 * original: o que estava no cartao volta para a grade. Os canais X/Y do Ages
 * ficam na SRAM (A000), nao em wInventoryA/B, que agora guardam as sentinelas
 * da espada e do escudo fixos. O Seasons continua no modelo antigo. */
static int ages_equipa_item(int botao)
{
#if ORACLE_JOGO
    int sel, id, atual;

    if (!g_ctx || !g_itens.slot_valido) return 0;
    sel = g_itens.selecionado;
    if (sel < 0 || sel >= HUD_ITENS_SLOTS) return 0;

    id = g_itens.slot[sel];
    if (id <= 0) return 0;

    atual = botao ? g_itens.item_b : g_itens.item_a;
    if (atual == id) return 1;   /* ja esta no botao: nada a fazer */

    if (!oracle_write_item_slot(g_ctx, sel, atual) ||
        !(botao ? oracle_write_item_b(g_ctx, id) : oracle_write_item_a(g_ctx, id))) {
        boot_log("ages: falha ao equipar item %02X no botao %s", (unsigned)id,
                 botao ? "B" : "A");
        return 0;
    }
    boot_log("ages: item %02X no botao %s, slot %d recebe %02X",
             (unsigned)id, botao ? "B" : "A", sel, (unsigned)atual);
    itens_atualiza();
    return 1;
#else
    int sel, id, atual;

    if (!g_ctx || !g_itens.slot_valido) return 0;
    sel = g_itens.selecionado;
    if (sel < 0 || sel >= HUD_ITENS_SLOTS) return 0;

    id = g_itens.slot[sel];
    if (id <= 0) return 0;
    if (id == 0x01 || id == 0x02 || id == 0x05 || id == 0x0C) {
        boot_log("ages: item %02X fica fixo em B/R e nao entra em X/Y",
                 (unsigned)id);
        return 0;
    }

    atual = botao ? g_itens.item_b : g_itens.item_a;
    if (atual == id) return 1;
    {
        const int outro = botao ? g_itens.item_a : g_itens.item_b;

        if (id == outro) {
            boot_log("ages: item %02X ja esta no cartao %s; X/Y nao repetem",
                     (unsigned)id, botao ? "X" : "Y");
            return 0;
        }
    }

    if (!oracle_write_item_slot(g_ctx, sel, atual)) {
        boot_log("ages: falha ao devolver item %02X ao slot %d",
                 (unsigned)atual, sel);
        return 0;
    }
    if (!oracle_control_bridge_set_xy(g_ctx, botao, id)) {
        oracle_write_item_slot(g_ctx, sel, id);   /* desfaz */
        boot_log("ages: falha ao equipar item %02X no cartao %s",
                 (unsigned)id, botao ? "Y" : "X");
        return 0;
    }
    boot_log("ages: item %02X no cartao %s, slot %d recebe %02X",
             (unsigned)id, botao ? "Y" : "X", sel, (unsigned)atual);
    itens_atualiza();
    return 1;
#endif
}

/* Lista os aneis obtidos em ordem de id (0..63). Devolve a quantidade. */
static int ages_lista_aneis(int ids[64])
{
    int n = 0;

    for (int id = 0; id < 64; ++id) {
        if (g_itens.ages_obtidos[id >> 3] & (1u << (id & 7)))
            ids[n++] = id;
    }
    return n;
}

/* Equipa (ou tira, se ja for o ativo) o anel de indice idx na lista de
 * obtidos. Se o anel ja estiver na caixa, ativa a posicao dele; senao ocupa a
 * primeira posicao vazia e, com a caixa cheia, troca o anel ativo (ou a
 * posicao 0, se nao houver ativo). wActiveRing recebe o ID, nao a posicao. */
static int ages_equipa_anel_idx(int idx)
{
    int ids[64];
    int n, id, pos = -1, vazia = -1;

    if (!g_ctx) return 0;
    n = ages_lista_aneis(ids);
    if (idx < 0 || idx >= n) return 0;
    id = ids[idx];

    if (g_itens.ages_anel_ativo == id) {
        if (!oracle_write_ring_active(g_ctx, -1)) return 0;
        boot_log("ages: anel %02X desequipado", (unsigned)id);
        itens_atualiza();
        return 1;
    }

    for (int i = 0; i < ORACLE_ANEIS_CAIXA_N; ++i) {
        if (g_itens.ages_caixa[i] == id) { pos = i; break; }
        if (g_itens.ages_caixa[i] < 0 && vazia < 0) vazia = i;
    }
    if (pos < 0) {
        if (vazia >= 0) {
            pos = vazia;
        } else {
            pos = 0;
            for (int i = 0; i < ORACLE_ANEIS_CAIXA_N; ++i) {
                if (g_itens.ages_caixa[i] >= 0 &&
                    g_itens.ages_caixa[i] == g_itens.ages_anel_ativo) {
                    pos = i;
                    break;
                }
            }
        }
        if (!oracle_write_ring_box(g_ctx, pos, id)) return 0;
    }
    if (!oracle_write_ring_active(g_ctx, id)) return 0;
    boot_log("ages: anel %02X ativo na caixa %d", (unsigned)id, pos);
    itens_atualiza();
    return 1;
}

/* Toque numa posicao da caixa: alterna o anel dali (tira se ja for o ativo). */
static int ages_ativa_caixa(int pos)
{
    int id;

    if (!g_ctx || pos < 0 || pos >= ORACLE_ANEIS_CAIXA_N) return 0;
    id = g_itens.ages_caixa[pos];
    if (id < 0 || id >= 64) return 0;

    if (g_itens.ages_anel_ativo == id) {
        oracle_write_ring_active(g_ctx, -1);
        boot_log("ages: anel %02X desequipado (caixa %d)", (unsigned)id, pos);
    } else {
        oracle_write_ring_active(g_ctx, id);
        boot_log("ages: anel %02X ativo na caixa %d (toque)", (unsigned)id, pos);
    }
    itens_atualiza();
    return 1;
}

static int ages_sem_anel(void)
{
    if (!g_ctx) return 0;
    oracle_write_ring_active(g_ctx, -1);
    boot_log("ages: sem anel (ativo FF por escolha no HUD)");
    itens_atualiza();
    return 1;
}

/* Fecha o menu de aneis como o @bPressed original (code__bank2.s:9830): se o
 * ID em wActiveRing nao esta em nenhuma das 5 posicoes de wRingBoxContents, o
 * jogo grava $FF. E assim que o save antigo com ativo 0 (Friendship, fora da
 * caixa) se limpa ao sair do menu; no boot o original nao saneia nada, entao
 * tambem nao saneamos ao abrir. Bit 6 (desligado) e lixo acima de 63 nao sao
 * equipados pelo HUD e ficam como estao, como o jogo os ignora. */
static void ages_valida_anel_ativo(GBContext* ctx)
{
    oracle_aneis_t r;
    int i, achou = 0;

    if (!ctx) return;
    oracle_read_rings(ctx, &r);
    if (r.ativo < 0) return;
    for (i = 0; i < ORACLE_ANEIS_CAIXA_N; ++i) {
        if (r.caixa[i] == r.ativo) {
            achou = 1;
            break;
        }
    }
    if (achou) return;
    oracle_write_ring_active(ctx, -1);
    boot_log("ages: anel ativo %02X fora da caixa: limpa para FF como o B original",
             (unsigned)r.ativo);
    itens_atualiza();
}

/* O @bPressed original roda ao sair do menu de aneis, e nao ao sair da pausa
 * nem das outras telas. No HUD novo, a tela de aneis e a aba RINGS: a limpeza
 * acontece quando o jogador a deixa (fecha o menu, volta para ITENS ou toca em
 * MAPA), nunca por abrir e fechar a pausa ou a tela de itens. */
static void ages_sai_aneis(GBContext* ctx)
{
    if (g_itens.ages_tela == HUD_AGES_ANEIS)
        ages_valida_anel_ativo(ctx);
}

/* Os dois botoes de ombro do Ages. O padrao segue o desenho do rodape: L e a
 * tela da esquerda (GEAR) e R a da direita (ITEMS). Alguns aparelhos entregam
 * os dois bits trocados (o botao impresso L chega como KEY_R); neles o
 * hud.cfg liga lr_swap=1 e a troca fica so na entrada do port, sem mexer no
 * rodape, no toque nem no L+R que despeja o log. */
static uint32_t idade_tecla_esq(void)
{
    return g_lr_swap ? KEY_R : KEY_L;
}

static uint32_t idade_tecla_dir(void)
{
    return g_lr_swap ? KEY_L : KEY_R;
}

/* Nome do que o HID entregou, nao do botao que o jogador acha que apertou:
 * e justamente essa diferenca que o log precisa mostrar. */
static const char* idade_nome_lr(uint32_t bits)
{
    bits &= KEY_L | KEY_R;
    if (bits == (KEY_L | KEY_R)) return "L+R";
    if (bits & KEY_L) return "L";
    if (bits & KEY_R) return "R";
    return "-";
}

static void ages_pausa_abre(void)
{
    g_idade_teclas_ignorar    = KEY_START | KEY_SELECT;
    g_itens.ages_pausa         = 1;
    g_itens.ages_pausa_sel     = 0;
    g_itens.ages_confirma_sair = 0;
    g_ar = g_aw;
    boot_log("ages: pausa aberta");
}

/* Pausa do Ages. Devolve 1 = SAIR confirmado (ja voltou ao titulo), 0 =
 * fechou, -1 = saida do app. */
static int ages_pausa_roda(GBContext* ctx)
{
#if !ORACLE_JOGO
    int dirty = 1;

    g_extra_lock = 1;
    oracle_control_bridge_set_extra(0, 0);
#else
    int dirty = 1;
#endif

    while (1) {
        uint32_t down;
        int indice = -1;
        hud_ages_alvo_t alvo;

        if (dirty) {
            ages_desenha_agora();
            dirty = 0;
        }
        gspWaitForVBlank();
        if (!aptMainLoop()) {
            g_itens.ages_pausa = 0;
            return -1;
        }
        hidScanInput();
        down = hidKeysDown();

        /* O menu de salvar/sair original e aberto por START+SELECT no jogo,
         * nao dentro da pausa: aqui START so fecha a pausa. Com a pausa aberta
         * o jogo esta parado, entao o combo nao teria efeito mesmo. */
        if (down & KEY_START) {
            g_itens.ages_pausa = 0;
            g_itens.ages_confirma_sair = 0;
            g_hud_forcar = 1;
            return 0;
        }
        if (down & KEY_B) {
            if (g_itens.ages_confirma_sair) {
                g_itens.ages_confirma_sair = 0;
            } else {
                g_itens.ages_pausa = 0;
                g_hud_forcar = 1;
                return 0;
            }
            dirty = 1;
            continue;
        }
        if (down & KEY_A) {
            if (g_itens.ages_confirma_sair) {
                g_itens.ages_pausa = 0;
                ages_volta_titulo(ctx);
                return 1;
            }
            if (g_itens.ages_pausa_sel == 1) {
                g_itens.ages_confirma_sair = 1;
            } else {
                g_itens.ages_pausa = 0;
                g_hud_forcar = 1;
                return 0;
            }
            dirty = 1;
            continue;
        }
        if ((down & KEY_DUP) || (down & KEY_DDOWN)) {
            g_itens.ages_pausa_sel = g_itens.ages_pausa_sel ? 0 : 1;
            g_itens.ages_confirma_sair = 0;
            dirty = 1;
            continue;
        }
        if (down & KEY_TOUCH) {
            touchPosition t;

            hidTouchRead(&t);
            alvo = hud_ages_hit(&g_itens, t.px, t.py, &indice);
            if (alvo == HUD_AGES_ALVO_PAUSA_CONT) {
                if (g_itens.ages_confirma_sair) {
                    g_itens.ages_confirma_sair = 0;
                } else {
                    g_itens.ages_pausa = 0;
                    g_hud_forcar = 1;
                    return 0;
                }
            } else if (alvo == HUD_AGES_ALVO_PAUSA_SAIR) {
                if (!g_itens.ages_confirma_sair) {
                    g_itens.ages_pausa_sel = 1;
                    g_itens.ages_confirma_sair = 1;
                } else {
                    g_itens.ages_pausa = 0;
                    ages_volta_titulo(ctx);
                    return 1;
                }
            }
            dirty = 1;
        }
    }
}

/* Deixa a selecao da tela de aneis no anel equipado quando ele esta na lista de
 * obtidos. Sem isso a tela abria sempre no primeiro anel, e o nome com "ATIVO"
 * so aparecia depois de o jogador achar o anel certo andando pela grade. Se o
 * anel ativo nao esta entre os obtidos (save antigo ou estado inconsistente),
 * a selecao fica onde estava. */
static void ages_aneis_foca_ativo(void)
{
    const int ativo = g_itens.ages_anel_ativo;
    int idx = 0;

    if (ativo < 0 || ativo >= 64) return;
    for (int id = 0; id < 64; ++id) {
        if (!(g_itens.ages_obtidos[id / 8] & (uint8_t)(1u << (id % 8))))
            continue;
        if (id == ativo) {
            g_itens.ages_anel_sel = idx;
            return;
        }
        ++idx;
    }
}

/* Menu de itens/aneis do Ages. Devolve 1 = o jogador pediu QUIT (ja voltou ao
 * titulo), 0 = fechou, -1 = saida do app. */
static int ages_menu_roda(GBContext* ctx, int tela_inicial)
{
#if !ORACLE_JOGO
    int dirty = 1;

    g_extra_lock = 1;
    oracle_control_bridge_set_extra(0, 0);
#else
    int dirty = 1;
#endif
    int ret = 0;
    int saiu = 0;

    g_idade_teclas_ignorar = KEY_START | KEY_SELECT;

    /* O menu pode abrir entre dois ticks do HUD; le o WRAM agora para o log, a
     * selecao e o primeiro desenho partirem do mesmo retrato. */
    itens_atualiza();
    if (tela_inicial == HUD_AGES_ANEIS) ages_aneis_foca_ativo();

    boot_log("aneis: tela %d ativo %d total %d caixa %d,%d,%d,%d,%d obt %02X%02X%02X%02X%02X%02X%02X%02X",
             tela_inicial, g_itens.ages_anel_ativo, g_itens.ages_total_aneis,
             g_itens.ages_caixa[0], g_itens.ages_caixa[1],
             g_itens.ages_caixa[2], g_itens.ages_caixa[3],
             g_itens.ages_caixa[4],
             g_itens.ages_obtidos[0], g_itens.ages_obtidos[1],
             g_itens.ages_obtidos[2], g_itens.ages_obtidos[3],
             g_itens.ages_obtidos[4], g_itens.ages_obtidos[5],
             g_itens.ages_obtidos[6], g_itens.ages_obtidos[7]);
    boot_log("gear: X %d Y %d espada %d escudo %d ess %d pecas %d",
             g_itens.item_a, g_itens.item_b, g_itens.ages_espada_nivel,
             g_itens.ages_escudo_nivel, g_itens.ages_essencias,
             g_itens.ages_heart_pieces);

    g_itens.ages_tela    = tela_inicial;
    g_itens.ages_cfg     = 0;
    g_itens.ages_cfg_sel = 0;
    g_ar = g_aw;

    while (!saiu) {
        uint32_t down;
        int indice = -1;
        hud_ages_alvo_t alvo;

        if (dirty) {
            ages_desenha_agora();
            dirty = 0;
        }
        gspWaitForVBlank();
        if (!aptMainLoop()) {
            ret = -1;
            break;
        }
        hidScanInput();
        down = hidKeysDown();

        /* Start, dentro do menu, abre a pausa. O START+SELECT do jogo so vale
         * com o menu fechado, no jogo; aqui Start e o botao da pausa. */
        if (down & KEY_START) {
            int r;

            ages_pausa_abre();
            r = ages_pausa_roda(ctx);
            if (r == 1) {
                ret = 1;
                saiu = 1;
            } else if (r < 0) {
                ret = -1;
                saiu = 1;
            } else {
                dirty = 1;
            }
            continue;
        }

        if (down & KEY_B) {
            if (g_itens.ages_cfg) {
                g_itens.ages_cfg = 0;
                dirty = 1;
                continue;
            }
            ages_sai_aneis(ctx);
            break;
        }

        if (down & KEY_SELECT) {
            if (g_itens.ages_cfg) {
                g_itens.ages_cfg = 0;
            } else if (g_itens.ages_tela == HUD_AGES_ANEIS) {
                ages_sai_aneis(ctx);
                g_itens.ages_tela = HUD_AGES_ITENS;
            } else if (g_itens.ages_tela == HUD_AGES_ITENS) {
                g_itens.ages_tela = HUD_AGES_ANEIS;
                ages_aneis_foca_ativo();
            } else {
                break;
            }
            dirty = 1;
            continue;
        }

        /* L e R sao atalhos para as duas telas irmas: L abre GEAR (a
         * esquerda), R abre ITEMS (a direita), salvo lr_swap no hud.cfg.
         * RINGS e uma subpagina de ITEMS, entao SELECT alterna ITEMS/RINGS.
         * O menu fecha com B, com CLOSE no topo, com SELECT fora de
         * ITEMS/RINGS, ou com START pausa; ao fechar, a tela de baixo volta ao
         * CAMPO. MAPA/INFO tem botao proprio no topo e e uma tela do menu, nao
         * o destino do fechamento. */
        if (down & idade_tecla_dir()) {
            boot_log("tecla: L/R menu %04X (%s) -> ITEMS (swap %d)",
                     (unsigned)(down & (KEY_L | KEY_R)), idade_nome_lr(down),
                     g_lr_swap);
            if (g_itens.ages_tela != HUD_AGES_ITENS) {
                ages_sai_aneis(ctx);
                g_itens.ages_tela = HUD_AGES_ITENS;
                g_itens.ages_cfg = 0;
                dirty = 1;
            }
            continue;
        }
        if (down & idade_tecla_esq()) {
            boot_log("tecla: L/R menu %04X (%s) -> GEAR (swap %d)",
                     (unsigned)(down & (KEY_L | KEY_R)), idade_nome_lr(down),
                     g_lr_swap);
            if (g_itens.ages_tela != HUD_AGES_GEAR) {
                ages_sai_aneis(ctx);
                g_itens.ages_tela = HUD_AGES_GEAR;
                g_itens.ages_cfg = 0;
                dirty = 1;
            }
            continue;
        }

        /* Toque: barra, botoes de topo, e o conteudo da tela atual. */
        if (down & KEY_TOUCH) {
            touchPosition t;

            hidTouchRead(&t);
            alvo = hud_ages_hit(&g_itens, t.px, t.py, &indice);
            if (alvo == HUD_AGES_ALVO_NENHUM) {
                /* nada */
            } else if (alvo == HUD_AGES_ALVO_MAPA) {
                ages_sai_aneis(ctx);
                g_itens.ages_tela = HUD_AGES_MAPA;
                g_itens.ages_cfg = 0;
                dirty = 1;
                continue;
            } else if (alvo == HUD_AGES_ALVO_FECHAR) {
                /* CLOSE fecha a tela atual: com a configuracao aberta, volta
                 * ao GEAR; nas demais, devolve o jogo ao CAMPO. */
                if (g_itens.ages_cfg) {
                    g_itens.ages_cfg = 0;
                    dirty = 1;
                    continue;
                }
                ages_sai_aneis(ctx);
                break;
            } else if (alvo == HUD_AGES_ALVO_CAMPO_ITENS) {
                /* Coluna X/Y/B do CAMPO: abre ITEMS para trocar os itens. */
                ages_sai_aneis(ctx);
                g_itens.ages_tela = HUD_AGES_ITENS;
                g_itens.ages_cfg = 0;
                dirty = 1;
                continue;
            } else if (alvo == HUD_AGES_ALVO_ABA_GEAR) {
                if (g_itens.ages_tela != HUD_AGES_GEAR) {
                    ages_sai_aneis(ctx);
                    g_itens.ages_tela = HUD_AGES_GEAR;
                    g_itens.ages_cfg = 0;
                    dirty = 1;
                }
                continue;
            } else if (alvo == HUD_AGES_ALVO_ABA_ITENS) {
                if (g_itens.ages_tela != HUD_AGES_ITENS) {
                    ages_sai_aneis(ctx);
                    g_itens.ages_tela = HUD_AGES_ITENS;
                    g_itens.ages_cfg = 0;
                    dirty = 1;
                }
                continue;
            } else if (alvo == HUD_AGES_ALVO_SUBPAGINA) {
                if (g_itens.ages_tela == HUD_AGES_ITENS) {
                    g_itens.ages_tela = HUD_AGES_ANEIS;
                    g_itens.ages_cfg = 0;
                    ages_aneis_foca_ativo();
                } else if (g_itens.ages_tela == HUD_AGES_ANEIS) {
                    ages_sai_aneis(ctx);
                    g_itens.ages_tela = HUD_AGES_ITENS;
                    g_itens.ages_cfg = 0;
                }
                dirty = 1;
                continue;
            } else if (alvo == HUD_AGES_ALVO_CFG) {
                g_itens.ages_cfg = g_itens.ages_cfg ? 0 : 1;
                if (g_itens.ages_cfg) g_itens.ages_cfg_sel = 0;
                dirty = 1;
                continue;
            } else if (g_itens.ages_cfg) {
                if (alvo == HUD_AGES_ALVO_CFG_LANG) {
                    g_itens.ages_cfg_sel = 0;
                    ages_cfg_aplica(0, indice);
                } else if (alvo == HUD_AGES_ALVO_CFG_AUDIO) {
                    g_itens.ages_cfg_sel = 1;
                    ages_cfg_aplica(1, indice);
                } else if (alvo == HUD_AGES_ALVO_CFG_PAN) {
                    g_itens.ages_cfg_sel = 2;
                    ages_cfg_aplica(2, indice);
                }
                dirty = 1;
                continue;
            } else if (g_itens.ages_tela == HUD_AGES_ITENS) {
                if (alvo == HUD_AGES_ALVO_SLOT) {
                    g_itens.selecionado = indice;
                } else if (alvo == HUD_AGES_ALVO_X) {
                    ages_equipa_item(0);
                } else if (alvo == HUD_AGES_ALVO_Y) {
                    ages_equipa_item(1);
                }
                dirty = 1;
                continue;
            } else if (g_itens.ages_tela == HUD_AGES_ANEIS) {
                if (alvo == HUD_AGES_ALVO_ANEL) {
                    g_itens.ages_anel_sel = indice;
                    ages_equipa_anel_idx(indice);
                } else if (alvo == HUD_AGES_ALVO_ANEL_CAIXA) {
                    ages_ativa_caixa(indice);
                } else if (alvo == HUD_AGES_ALVO_SEM_ANEL) {
                    ages_sem_anel();
                } else if (alvo == HUD_AGES_ALVO_PAG_ANT) {
                    if (g_itens.ages_anel_sel >= AGES_ANEIS_POR_PAG)
                        g_itens.ages_anel_sel -= AGES_ANEIS_POR_PAG;
                } else if (alvo == HUD_AGES_ALVO_PAG_PROX) {
                    if (g_itens.ages_anel_sel + AGES_ANEIS_POR_PAG <
                        g_itens.ages_total_aneis)
                        g_itens.ages_anel_sel += AGES_ANEIS_POR_PAG;
                }
                dirty = 1;
                continue;
            }
        }

        if (g_itens.ages_cfg) {
            const int linha = g_itens.ages_cfg_sel;

            if ((down & KEY_DUP) && linha > 0) {
                g_itens.ages_cfg_sel = linha - 1;
                dirty = 1;
                continue;
            }
            if ((down & KEY_DDOWN) && linha < 2) {
                g_itens.ages_cfg_sel = linha + 1;
                dirty = 1;
                continue;
            }
            if ((down & KEY_DLEFT) || (down & KEY_DRIGHT)) {
                ages_cfg_aplica(linha, (down & KEY_DLEFT) ? 0 : 1);
                dirty = 1;
                continue;
            }
            if (down & KEY_A) {
                ages_cfg_toggle(linha);
                dirty = 1;
                continue;
            }
            continue;
        }

        if (g_itens.ages_tela == HUD_AGES_ITENS) {
            int sel = g_itens.selecionado;

            if (sel < 0 || sel >= HUD_ITENS_SLOTS) sel = 0;

            if (down & KEY_DLEFT)  sel = (sel + HUD_ITENS_SLOTS - 1) % HUD_ITENS_SLOTS;
            if (down & KEY_DRIGHT) sel = (sel + 1) % HUD_ITENS_SLOTS;
            if (down & KEY_DUP)    sel = (sel + HUD_ITENS_SLOTS - 4) % HUD_ITENS_SLOTS;
            if (down & KEY_DDOWN)  sel = (sel + 4) % HUD_ITENS_SLOTS;
            g_itens.selecionado = sel;

            if (down & KEY_X) ages_equipa_item(0);
            if (down & KEY_Y) ages_equipa_item(1);

            if (down & (KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN |
                        KEY_X | KEY_Y))
                dirty = 1;
            continue;
        }

        if (g_itens.ages_tela == HUD_AGES_ANEIS) {
            const int total = g_itens.ages_total_aneis;
            int sel = g_itens.ages_anel_sel;

            if (sel < 0 || sel >= total) sel = 0;

            if (total > 0) {
                if (down & KEY_DLEFT)  sel = (sel + total - 1) % total;
                if (down & KEY_DRIGHT) sel = (sel + 1) % total;
                if (down & KEY_DUP)
                    sel = (sel + total - AGES_ANEIS_COLS) % total;
                if (down & KEY_DDOWN)
                    sel = (sel + AGES_ANEIS_COLS) % total;
                g_itens.ages_anel_sel = sel;

                if (down & KEY_A) ages_equipa_anel_idx(sel);
                if (down & KEY_X) {
                    if (sel >= AGES_ANEIS_POR_PAG)
                        sel -= AGES_ANEIS_POR_PAG;
                    g_itens.ages_anel_sel = sel;
                }
                if (down & KEY_Y) {
                    if (sel + AGES_ANEIS_POR_PAG < total)
                        sel += AGES_ANEIS_POR_PAG;
                    g_itens.ages_anel_sel = sel;
                }
            }

            if (down & (KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN |
                        KEY_A | KEY_X | KEY_Y))
                dirty = 1;
            continue;
        }
    }

    g_itens.ages_cfg = 0;
    if (ret == 0) g_itens.ages_tela = HUD_AGES_TELA_PADRAO;
    if (ret == 0) g_itens.ages_pausa = 0;
    g_hud_forcar = 1;
    return ret;
}

/* --- Input -------------------------------------------------------------- */

bool gb_platform_poll_events(GBContext* ctx)
{
    /* Chegamos aqui logo depois de gb_run_frame: o intervalo desde o fim do
     * vsync anterior e o custo de CPU+PPU do GBC. */
    if (g_marco_fim_vsync) {
        g_f_cpu += agora_tique() - g_marco_fim_vsync;
        g_marco_fim_vsync = 0;
    }
    if (g_quit) { boot_log("fim: g_quit"); return false; }
    if (!aptMainLoop()) {
        /* HOME ou desligar: o loop acaba e o shutdown grava o save. */
        boot_log("fim: aptMainLoop pediu saida");
        return false;
    }

    hidScanInput();
    uint32_t k = hidKeysHeld();
    uint32_t down = hidKeysDown();

    /* Painel de log na tela de baixo: o primeiro toque ou tecla fecha, e essa
     * entrada nao vai para o jogo (senao o A que fecha o painel tambem pula
     * dialogo do Oracle). A tela redesenha no proximo tick. */
    if (g_log_tela_on &&
        (hidKeysDown() & (KEY_TOUCH | KEY_A | KEY_B | KEY_X | KEY_Y | KEY_L |
                          KEY_R | KEY_START | KEY_SELECT))) {
        g_log_tela_on = 0;
        g_hud_forcar  = 1;
        boot_log("log: painel fechado no botao");
        return true;
    }

#if ORACLE_JOGO
    /* Seasons: Y alterna o filtro de audio (A/B) e X o panorama, como antes.
     * No Ages isso mora na tela de configuracao dos aneis (Select la). */
    if (down & KEY_Y) audio_toggle_quality();
    if (down & KEY_X) audio_toggle_pan();
#endif

    /* Diagnostico de artefato de tela: a troca de sala so vai para o log, sem
     * despejar quadros no cartao. A varredura automatica custa 16 quadros de
     * escrita por troca (pior quadro medido no New 2DS: 401 a 485 ms) e nao
     * pegou o artefato, entao quem manda o despejo agora e o L+R, na hora em
     * que o artefato esta na tela (ver o bloco abaixo). A sala e o grupo ficam
     * no log para casar com o que ele descrever. */
    if (g_ctx && !g_baixo_triforce) {
        oracle_diag_t d;
        oracle_diag_abertura(g_ctx, &d);
        if (d.sala >= 0 && (d.sala != g_sala_antes || d.grupo != g_grupo_antes)) {
            if (g_sala_antes >= 0) {
                g_dumps_auto++;
                boot_log("sala: %d do grupo %d", d.sala, d.grupo);
            }
            g_sala_antes = d.sala;
            g_grupo_antes = d.grupo;
        }
    }

    /* Diagnostico de artefato de tela: L+R segurados juntos gravam 12 quadros em
     * sdmc:/gbrt-dump/ (ver o comentario do topo do ppu.c). A trava solta a
     * gravacao quando as duas teclas sobem, entao da para repetir a vontade.
     * O mesmo L+R manda o log para o cartao: durante o jogo o log so vive na
     * RAM, e esta e a tecla para guardar o que ja aconteceu (o shutdown tambem
     * grava). O despejo do log custa 6 a 16 ms, um VBlank; os 12 quadros de
     * sdmc:/gbrt-dump/ sao outro custo, muito maior (no Azahar de 16/12/2026 o
     * pior quadro do bloco com L+R foi 133819 us, com cpu 75338 e desenho
     * 50166, enquanto `sd: despejo` mediu 185 us so do texto). O custo e
     * escolha de quem apertou, e nao de um relogio. */
    if ((k & (KEY_L | KEY_R)) == (KEY_L | KEY_R)) {
        if (!g_dump_pediu) {
            g_dump_pediu = 1;
            gbrt_dump_pedido = 12;
            g_painel_restam = 12;
            boot_log("despejo: gravando 12 quadros e o log");
#if (defined(GBRT_PPU_TIME) || defined(GBRT_LENTO)) && !defined(GBRT_PROFILE)
            sd_mede_despejo();
#else
            boot_log_despeja();
#endif
        }
    } else {
        g_dump_pediu = 0;
    }

#if ORACLE_JOGO
    /* Seasons: tela de baixo antiga. Toque escolhe aba/slot e equipa; L e R
     * trocam de aba. Com a triforce na tela de baixo nao ha menu visivel para
     * mexer, entao a entrada do painel fica parada. */
    if (!g_baixo_triforce) {
        if (down & KEY_TOUCH) toque_processa();
        if (down & KEY_R) {
            g_itens.aba = (g_itens.aba + 1) % HUD_ABA_TOTAL;
            g_hud_forcar = 1;
        }
        if (down & KEY_L) {
            g_itens.aba = (g_itens.aba + HUD_ABA_TOTAL - 1) % HUD_ABA_TOTAL;
            g_hud_forcar = 1;
        }
    }
#else
    /* Ages: Start abre a pausa; Select e o toque abrem ITEMS; L abre GEAR; R
     * fica para o escudo do jogo. O toque nos botoes do rodape (GEAR/ITEMS),
     * no botao INFO, no painel do mapa e na coluna X/Y/B do CAMPO abre o menu
     * na tela correspondente. Com a triforce na tela de baixo ou com o menu de
     * salvar/sair do proprio jogo aberto, nada e sequestrado: a entrada vai
     * inteira para o jogo. */
    if (g_idade_teclas_ignorar) {
        const uint32_t presas = k & g_idade_teclas_ignorar;

        g_idade_teclas_ignorar = presas;
        k &= ~presas;
        down &= ~presas;
        if (presas) {
            const uint32_t novas = presas & ~g_idade_teclas_avisadas;

            if (novas)
                boot_log("ages: Start/Select segurados depois do menu: ignora ate soltar (%04X)",
                         (unsigned)novas);
            g_idade_teclas_avisadas |= novas;
        } else {
            g_idade_teclas_avisadas = 0;
        }
    }
    if (!g_baixo_triforce && !oracle_menu_original_aberto(ctx)) {
        const int segura_start  = (k & KEY_START) != 0;
        const int segura_select = (k & KEY_SELECT) != 0;
        int abriu = 0;

        /* Start sozinho: a pausa abre quando a tecla solta. Assim o combo
         * START+SELECT (menu de salvar do jogo) passa inteiro, sem abrir a
         * pausa no meio. */
        if (g_idade_start_pend) {
            if (segura_start && segura_select) {
                g_idade_start_pend = 0;   /* combo: segue para o jogo */
                boot_log("ages: combo START+SELECT com Start pendente");
            } else if (!segura_start) {
                int r;

                g_idade_start_pend = 0;
                g_joypad_buttons = 0xFF;
                g_joypad_dpad    = 0xFF;
                ages_pausa_abre();
                r = ages_pausa_roda(ctx);
                if (r < 0) return false;
                return true;
            }
        }

        if (!g_idade_start_pend) {
            if ((down & (KEY_START | KEY_SELECT)) == (KEY_START | KEY_SELECT)) {
                /* START+SELECT: o jogo abre o menu de salvar/sair original. */
                boot_log("ages: combo START+SELECT repassado ao jogo");
            } else if (down & KEY_SELECT) {
                if (!segura_start) {
                    g_joypad_buttons = 0xFF;
                    g_joypad_dpad    = 0xFF;
                    abriu = 1;
                    if (ages_menu_roda(ctx, HUD_AGES_ITENS) < 0) return false;
                }
            } else if (down & KEY_START) {
                g_idade_start_pend = 1;
            } else if ((down & idade_tecla_esq()) && !(k & idade_tecla_dir())) {
                boot_log("tecla: L/R jogo %04X (%s) -> GEAR (swap %d)",
                         (unsigned)(down & (KEY_L | KEY_R)),
                         idade_nome_lr(down), g_lr_swap);
                g_joypad_buttons = 0xFF;
                g_joypad_dpad    = 0xFF;
                abriu = 1;
                if (ages_menu_roda(ctx, HUD_AGES_GEAR) < 0) return false;
            } else if (down & KEY_TOUCH) {
                touchPosition t;
                int idx = -1;
                hud_ages_alvo_t alvo;

                hidTouchRead(&t);
                alvo = hud_ages_hit(&g_itens, t.px, t.py, &idx);
                /* MAPA, GEAR, ITEMS, a subpagina RINGS e a coluna X/Y/B do
                 * CAMPO aparecem na tela de baixo mesmo com o menu fechado; o
                 * toque abre o menu ja na tela correspondente. */
                if (alvo == HUD_AGES_ALVO_ABA_GEAR ||
                    alvo == HUD_AGES_ALVO_ABA_ITENS ||
                    alvo == HUD_AGES_ALVO_SUBPAGINA ||
                    alvo == HUD_AGES_ALVO_MAPA ||
                    alvo == HUD_AGES_ALVO_CAMPO_ITENS) {
                    int nova_tela = HUD_AGES_ITENS;

                    if (alvo == HUD_AGES_ALVO_ABA_GEAR)
                        nova_tela = HUD_AGES_GEAR;
                    else if (alvo == HUD_AGES_ALVO_SUBPAGINA)
                        nova_tela = HUD_AGES_ANEIS;
                    else if (alvo == HUD_AGES_ALVO_MAPA)
                        nova_tela = HUD_AGES_MAPA;
                    g_joypad_buttons = 0xFF;
                    g_joypad_dpad    = 0xFF;
                    abriu = 1;
                    if (ages_menu_roda(ctx, nova_tela) < 0) return false;
                }
            }
        }

        if (abriu) return true;

        /* Enquanto o Start esta sozinho, o jogo nao ve Start: o combo ainda
         * pode virar START+SELECT e a pausa so abre na soltura. */
        if (g_idade_start_pend) k &= ~KEY_START;
    }
#endif

#if !ORACLE_JOGO
    /* Botoes extras do modelo ALBW. R e o escudo, X/Y sao os itens. Depois
     * de um menu aberto pelo port, espera soltar X/Y/R antes de entregar de
     * novo, para o mesmo aperto que escolheu um item nao virar uso no jogo. */
    {
        uint8_t extra = 0, just = 0;

        if (g_extra_lock) {
            if ((k & (KEY_X | KEY_Y | KEY_R)) == 0) g_extra_lock = 0;
        }
        if (!g_extra_lock && !g_baixo_triforce) {
            if (k & KEY_R) extra |= ORACLE_EXTRA_R;
            if (k & KEY_X) extra |= ORACLE_EXTRA_X;
            if (k & KEY_Y) extra |= ORACLE_EXTRA_Y;
            if (down & KEY_R) just |= ORACLE_EXTRA_R;
            if (down & KEY_X) just |= ORACLE_EXTRA_X;
            if (down & KEY_Y) just |= ORACLE_EXTRA_Y;
        }
        oracle_control_bridge_set_extra(extra, just);
    }
#endif

    uint8_t btns = 0xFF, dpad = 0xFF;

    /* D-pad - accept both the +Control Pad and the Circle Pad */
    if (k & (KEY_DUP    | KEY_CPAD_UP))    dpad &= ~0x04;
    if (k & (KEY_DDOWN  | KEY_CPAD_DOWN))  dpad &= ~0x08;
    if (k & (KEY_DLEFT  | KEY_CPAD_LEFT))  dpad &= ~0x02;
    if (k & (KEY_DRIGHT | KEY_CPAD_RIGHT)) dpad &= ~0x01;

    /* Buttons: GB A/B on 3DS A/B; Select/Start direct */
    if (k & KEY_A)      btns &= ~0x01;
    if (k & KEY_B)      btns &= ~0x02;
    if (k & KEY_SELECT) btns &= ~0x04;
    if (k & KEY_START)  btns &= ~0x08;

    g_joypad_buttons = btns;
    g_joypad_dpad    = dpad;
    return true;
}

uint8_t gb_platform_get_joypad(void)
{
    return g_joypad_buttons & g_joypad_dpad;
}

/* --- Perfil de desempenho ------------------------------------------------
 * A cada 600 quadros (uns 10 s a 60 Hz) uma linha no log com o fps medio do
 * trecho e quantos buffers o DSP descartou. No PC eu meco fps com contador;
 * no cartao nao existe terminal, e essa linha e a unica prova de que o jogo
 * roda a 60 quadros por segundo de verdade e sem furo no audio. */
static void perf_marco(void)
{
    static uint64_t t0 = 0;
    static unsigned n = 0;

    if (t0 == 0) { t0 = osGetTime(); return; }   /* primeiro quadro: so marca */
    /* 300 quadros, e nao 600: a cena da Nayru com os outros personagens dura
     * menos que o bloco antigo (600 quadros a 37 fps sao 16 s), e o bloco
     * inteiro caia fora dela. 300 quadros a 60 fps dao 5 s, curto o bastante
     * para uma cena de abertura caber dentro de um bloco so. */
    if (++n < 300) return;

    const uint64_t dt = osGetTime() - t0;
    if (dt > 0) {
        /* fps em decimos, com inteiro: n quadros em dt ms => n * 10000 / dt */
        const unsigned fps10 = (unsigned)(((uint64_t)n * 10000ull) / dt);
        boot_log("perf: %u quadros em %u ms, %u.%u fps, drop %u, anel %d amostras (%u ms de som parado), fila do dsp %d (%u ms), taxa %.0f Hz",
                 n, (unsigned)dt, fps10 / 10, fps10 % 10,
                 g_audio_ok ? (unsigned)ndspGetDroppedFrames() : 0u,
                 audio_anel_nivel(), (unsigned)(audio_anel_nivel() * 1000 / SR),
                 audio_no_dsp(), (unsigned)(audio_no_dsp() * 1000 / SR),
                 (double)g_taxa_atual);
        /* Em que cena o bloco foi fechado. Sem isso o `perf:` de 37 fps nao
         * diz nada: o mesmo port faz 59 numa sala e 37 na cena de abertura, e a
         * diferenca entre os dois blocos tem de aparecer no log, nao na
         * memoria de quem estava jogando. */
        if (g_ctx) {
            oracle_diag_t d;
            oracle_diag_abertura(g_ctx, &d);
            boot_log("cena: sala %d do grupo %d, dungeon %d",
                     d.sala, d.grupo, d.dungeon);
        }
    }
    /* Media por fase do quadro, em microssegundos. A soma dos quatro trechos e
     * o tempo de um quadro. O divisor e a contagem de voltas do laco (feita em
     * gb_platform_vsync), nao a de quadros desenhados: com o LCD desligado o jogo
     * passa voltas sem fechar quadro, e elas contam no `cpu` do mesmo jeito. */
    if (g_f_quadros > 0) {
        const unsigned q = (unsigned)g_f_quadros;
        boot_log("fases: cpu %u us, audio %u us, desenho %u us, swap %u us, espera %u us",
                 us_tique(g_f_cpu) / q, us_tique(g_f_audio) / q,
                 us_tique(g_f_desenho) / q, us_tique(g_f_swap) / q,
                 us_tique(g_f_espera) / q);
#if GBRT_BLIT_THREAD
        /* Custo real do blit: quanto a thread gastou e quanto o laco teve de
         * esperar por ela. Espera perto de zero significa que a thread esta
         * sobrando, que e o que se quer; espera grande quer dizer que ela virou
         * o gargalo e o numero acima (desenho) e mentira. */
        if (g_blit_ligado) {
            boot_log("blit: thread %u us por quadro, laco esperou %u us, nucleo %d",
                     us_tique(g_blit_ticks) / q, us_tique(g_f_espera_blit) / q,
                     g_blit_nucleo);
        }
        g_blit_ticks = 0;
        g_f_espera_blit = 0;
#endif
        /* A conta fechada do quadro: o trecho que nao e CPU, audio nem desenho
         * (tela de baixo, hud_tick, giro do laco) e quantos redesenhos da tela
         * de baixo aconteceram. O periodo do quadro sai do `perf:`; quando ele
         * passa de 16,68 ms o laco perdeu VBlank, e o `resto` diz se a culpa foi
         * de trabalho fora das quatro fases ou do proprio trabalho do laco. */
        boot_log("quadro: resto %u us, %u redraws por 1000 quadros",
                 us_tique(g_f_resto) / q, (unsigned)(g_f_redraws * 1000ull / q));
        /* Dentro dos redraws, o que ficou no laco (ler o WRAM e copiar o estado) e
         * o que foi para a thread (desenho, conversao e troca de buffer). Com a
         * thread do blit desligada, desenho e conversao rodam no proprio laco,
         * entao o custo aparece em `desenho` e a coluna da thread nao existe. */
#if GBRT_BLIT_THREAD
        boot_log("hud: ler %u us, copia %u us, thread %u us por quadro",
                 us_tique(g_f_hud_ler) / q, us_tique(g_f_hud_desenho) / q,
                 us_tique(g_hud_ticks) / q);
        g_hud_ticks = 0;
#else
        boot_log("hud: ler %u us, desenho %u us por quadro",
                 us_tique(g_f_hud_ler) / q, us_tique(g_f_hud_desenho) / q);
#endif
        g_f_resto = 0;
        g_f_redraws = 0;
        g_f_hud_ler = 0;
        g_f_hud_desenho = 0;
        /* Medida leve (GBRT_PPU_TIME_BUILD=ON): so o tempo do fundo e dos sprites
         * de cada linha, sem instrumentar instrucao. Custa tres leituras de relogio
         * por linha, umas 0,65 ms de quadro no total, e esse custo esta dentro do
         * `fases: cpu` medido, entao a CPU pura do GBC sai da diferenca. */
#if defined(GBRT_PPU_TIME) && !defined(GBRT_PROFILE)
        boot_log("ppu: fundo %u us, sprites %u us, soma %u us, de %u us no cpu",
                 us_tique(g_p_bg) / q, us_tique(g_p_spr) / q,
                 (us_tique(g_p_bg) + us_tique(g_p_spr)) / q,
                 us_tique(g_f_cpu) / q);
#endif
#if (defined(GBRT_PPU_TIME) || defined(GBRT_LENTO)) && !defined(GBRT_PROFILE)
        boot_log("lento: %u quadros acima de %u us no bloco, pior %u us",
                 g_lento_n, LENTO_TOTAL_US, g_lento_pior);
#endif
#if defined(GBRT_PPU_TIME) && !defined(GBRT_PROFILE)
        /* O caminho lento do runtime. Se as instrucoes interpretadas passarem de
         * uns 5% do total, o engasgo e buraco do recompilador: o conserto e gerar
         * codigo para esses enderecos, nao micro-otimizar o que ja e recompilado. */
        boot_log("interp: %u instrucoes no bloco, %u entradas diferentes",
                 (unsigned)g_p_interp, (unsigned)g_interp_n);
        if (g_interp_n > 0) {
            char linha[128];
            int pos = 0;
            for (int i = 0; i < g_interp_n && pos < 110; i++) {
                pos += snprintf(linha + pos, sizeof linha - (size_t)pos,
                                "%s%04X/%u x%lu", i ? " " : "",
                                g_interp_pc[i], (unsigned)g_interp_bank[i],
                                (unsigned long)g_interp_vezes[i]);
            }
            boot_log("interp entra: %s", linha);
            g_interp_n = 0;
        }
#endif
#if (defined(GBRT_PPU_TIME) || defined(GBRT_LENTO)) && !defined(GBRT_PROFILE)
        /* As idas ao cartao SD: quantas por bloco, a media e a pior. Se a pior
         * passar de alguns milissegundos, o engasgo tem nome. */
        boot_log("sd: despejo %u (%u us de media, pior %u), save %u (%u us de media, pior %u)",
                 g_sd_despejo_n,
                 g_sd_despejo_n ? g_sd_despejo_soma / g_sd_despejo_n : 0u,
                 g_sd_despejo_pior,
                 g_sd_save_n,
                 g_sd_save_n ? g_sd_save_soma / g_sd_save_n : 0u,
                 g_sd_save_pior);
#endif
#ifdef GBRT_PROFILE
        boot_log("gbc: cpu %u us, ppu %u us, rgb %u us",
                 us_tique(g_p_cpu) / q,
                 (us_tique(g_p_bg) + us_tique(g_p_spr)) / q,
                 us_tique(g_p_rgb) / q);
        /* O que o PPU gasta por dentro: desenhar o fundo da linha e desenhar
         * os sprites da linha. Serve para saber onde cortar. */
        boot_log("ppu parte: fundo %u us, sprites %u us",
                 us_tique(g_p_bg) / q, us_tique(g_p_spr) / q);
        /* Instrucoes por quadro em cada caminho: recompilado e interpretador.
         * Se o interpretador passar de uns 5% do total, a velocidade se resolve
         * com cobertura do recompilador, nao com micro-otimizacao. */
        boot_log("instr: recomp %u, interp %u por quadro",
                 (unsigned)(g_p_recomp / q), (unsigned)(g_p_interp / q));
        boot_log("laco: tick %u us, irq %u us, %u voltas por quadro",
                 us_tique(g_p_tick) / q, us_tique(g_p_irq) / q,
                 (unsigned)(g_p_loop / q));
        boot_log("halt: %u us por quadro", us_tique(g_p_halt) / q);
        if (g_interp_n > 0) {
            char linha[96];
            int pos = 0;
            for (int i = 0; i < g_interp_n && pos < 80; i++) {
                pos += snprintf(linha + pos, sizeof linha - (size_t)pos,
                                "%s%04X/%u", i ? " " : "",
                                g_interp_pc[i], (unsigned)g_interp_bank[i]);
            }
            boot_log("interp entra: %s", linha);
        }
#endif /* GBRT_PROFILE */
    }
    g_f_cpu = g_f_audio = g_f_desenho = g_f_espera = g_f_quadros = 0;
    g_f_swap = 0;
    g_p_cpu = g_p_ppu = g_p_rgb = g_p_interp = g_p_recomp = 0;
    g_p_tick = g_p_loop = g_p_irq = g_p_halt = 0;
    g_p_bg = g_p_spr = 0;
#if (defined(GBRT_PPU_TIME) || defined(GBRT_LENTO)) && !defined(GBRT_PROFILE)
    lento_zera();
#endif
    t0 = osGetTime();
    n = 0;
}

void gb_platform_vsync(void)
{
    const uint64_t t_antes = agora_tique();
    /* O laco do main chama isto em toda volta, com o quadro fechado ou nao (com
     * o LCD desligado o jogo nao fecha quadro). Entao a contagem de quadros das
     * medias de `fases:` e a contagem de voltas do laco, feita aqui, e o `resto`
     * so e somado nas voltas que desenharam: quando nao desenhou,
     * g_ultimo_fim_render esta zerado e o tempo ja foi contado no `cpu`. */
    ++g_f_quadros;
    if (g_ultimo_fim_render) {
        g_f_resto += t_antes - g_ultimo_fim_render;
        g_ultimo_fim_render = 0;
    }

#if !GBRT_BLIT_THREAD
    /* A leitura e do lcdc do PPU, e nao de ctx->io[0x40]: o runtime espelha o
     * LCDC no PPU e nao de volta no io, entao io[0x40] fica no valor inicial
     * 0x91 mesmo depois de o jogo desligar o LCD. Como o laco chama isto em
     * toda volta, inclusive nas que nao fecham quadro, e aqui que a tela de
     * cima e apagada uma vez por intervalo com o LCD desligado. O primeiro
     * quadro fechado religa o estado no caminho sincrono de render. */
    if (g_ctx && g_ctx->ppu &&
        !(((const GBPPU*)g_ctx->ppu)->lcdc & LCDC_LCD_ENABLE)) {
        if (!g_topo_apagado && topo_apaga()) {
            g_topo_apagado = 1;
#if defined(GBRT_LENTO)
            g_topo_apagado_desde = agora_tique();
            boot_log("video: LCD desligado, tela de cima apagada");
#endif
        }
    }
#endif

    audio_update();

    uint64_t t_fase = agora_tique();
    gspWaitForVBlank();          /* 3DS runs at ~59.83 Hz */
    g_f_espera += agora_tique() - t_fase;

    /* 1.0.14: a troca de buffer voltou para o gb_platform_render_frame, logo
     * depois do blit. Aqui ela ficava depois da espera do vblank e custava um
     * quadro de atraso: o buffer registrado logo apos o vblank so entra na
     * varredura seguinte, 16,7 ms depois. Medido no aparelho em 1.0.13: 59,6 fps,
     * drop 0, 52% do quadro ocioso, e ainda assim a sensacao de lag era a mesma,
     * porque o problema era atraso de apresentacao e nao falta de desempenho. */

#if (defined(GBRT_PPU_TIME) || defined(GBRT_LENTO)) && !defined(GBRT_PROFILE)
    checa_quadro_lento();        /* antes do marco, que zera as fases */
#endif
    perf_marco();
    g_marco_fim_vsync = agora_tique();
}

void gb_platform_set_title(const char* title) { (void)title; }

/* --- Save state - <save_dir>/state.bin -------------------------------- */

#define STATE_MAGIC   0x4C413344u   /* "LA3D" */
/* O estado guarda o GBPPU inteiro, cujo tamanho depende de GBRT_VIEW_W: a janela
 * larga (240) e a nativa (160) nao podem ler o arquivo uma da outra. A versao 2
 * marca o estado da janela larga; o 160 continua versao 1 e le os antigos. */
#if GBRT_VIEW_W == 240
#define STATE_VERSION 2u
#else
#define STATE_VERSION 1u
#endif

static void state_path(char* out, size_t n)
{
    snprintf(out, n, "%s/state.bin", g_save_dir);
}

#define SS_WRAM 0x8000
#define SS_VRAM 0x4000
#define SS_OAM  0xA0
#define SS_HRAM 0x7F
#define SS_IO   0x80

void gb_platform_save_state(GBContext* ctx)
{
    if (!ctx) return;
    mkdir("sdmc:/3ds", 0777);
    mkdir(g_save_dir, 0777);
    char spath[256];
    state_path(spath, sizeof(spath));
    FILE* f = fopen(spath, "wb");
    if (!f) return;

    uint32_t magic = STATE_MAGIC, ver = STATE_VERSION;
    fwrite(&magic, 4, 1, f);
    fwrite(&ver,   4, 1, f);
    fwrite(&ctx->af, 2, 1, f);  fwrite(&ctx->bc, 2, 1, f);
    fwrite(&ctx->de, 2, 1, f);  fwrite(&ctx->hl, 2, 1, f);
    fwrite(&ctx->sp, 2, 1, f);  fwrite(&ctx->pc, 2, 1, f);
    fwrite(&ctx->f_z, 1, 1, f); fwrite(&ctx->f_n, 1, 1, f);
    fwrite(&ctx->f_h, 1, 1, f); fwrite(&ctx->f_c, 1, 1, f);
    fwrite(&ctx->ime, 1, 1, f); fwrite(&ctx->halted, 1, 1, f);
    fwrite(&ctx->rom_bank, 2, 1, f);
    fwrite(&ctx->ram_bank, 1, 1, f);
    fwrite(&ctx->wram_bank, 1, 1, f);
    fwrite(&ctx->vram_bank, 1, 1, f);
    fwrite(&ctx->cycles, 4, 1, f);
    if (ctx->wram) fwrite(ctx->wram, 1, SS_WRAM, f);
    if (ctx->vram) fwrite(ctx->vram, 1, SS_VRAM, f);
    if (ctx->oam)  fwrite(ctx->oam,  1, SS_OAM,  f);
    if (ctx->hram) fwrite(ctx->hram, 1, SS_HRAM, f);
    if (ctx->io)   fwrite(ctx->io,   1, SS_IO,   f);
    uint32_t esz = ctx->eram ? (uint32_t)ctx->eram_size : 0;
    fwrite(&esz, 4, 1, f);
    if (ctx->eram && esz) fwrite(ctx->eram, 1, esz, f);
    if (ctx->ppu) fwrite(ctx->ppu, sizeof(GBPPU), 1, f);
    fclose(f);
}

void gb_platform_load_state(GBContext* ctx)
{
    if (!ctx) return;
    char spath[256];
    state_path(spath, sizeof(spath));
    FILE* f = fopen(spath, "rb");
    if (!f) return;
    uint32_t magic = 0, ver = 0;
    fread(&magic, 4, 1, f);
    fread(&ver,   4, 1, f);
    if (magic != STATE_MAGIC || ver != STATE_VERSION) { fclose(f); return; }
    fread(&ctx->af, 2, 1, f);  fread(&ctx->bc, 2, 1, f);
    fread(&ctx->de, 2, 1, f);  fread(&ctx->hl, 2, 1, f);
    fread(&ctx->sp, 2, 1, f);  fread(&ctx->pc, 2, 1, f);
    fread(&ctx->f_z, 1, 1, f); fread(&ctx->f_n, 1, 1, f);
    fread(&ctx->f_h, 1, 1, f); fread(&ctx->f_c, 1, 1, f);
    fread(&ctx->ime, 1, 1, f); fread(&ctx->halted, 1, 1, f);
    fread(&ctx->rom_bank, 2, 1, f);
    fread(&ctx->ram_bank, 1, 1, f);
    fread(&ctx->wram_bank, 1, 1, f);
    fread(&ctx->vram_bank, 1, 1, f);
    fread(&ctx->cycles, 4, 1, f);
    if (ctx->wram) fread(ctx->wram, 1, SS_WRAM, f);
    if (ctx->vram) fread(ctx->vram, 1, SS_VRAM, f);
    if (ctx->oam)  fread(ctx->oam,  1, SS_OAM,  f);
    if (ctx->hram) fread(ctx->hram, 1, SS_HRAM, f);
    if (ctx->io)   fread(ctx->io,   1, SS_IO,   f);
    uint32_t esz = 0;
    fread(&esz, 4, 1, f);
    if (ctx->eram && esz <= ctx->eram_size) fread(ctx->eram, 1, esz, f);
    if (ctx->ppu) fread(ctx->ppu, sizeof(GBPPU), 1, f);
    fclose(f);
}

/* --- Debug / dev no-ops ------------------------------------------------- */
void gb_platform_set_input_script(const char* path)        { (void)path; }
void gb_platform_set_dump_frames(const char* dir)          { (void)dir; }
void gb_platform_set_screenshot_prefix(const char* prefix) { (void)prefix; }
