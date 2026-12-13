/*
 * hud_log_preview.c - main de teste: grava hud_log.bmp com as linhas reais de
 * um boot do port, para conferir o painel no PC antes de ir para o aparelho.
 *
 *   bash platform3ds/build-host-tests.sh   (roda este preview junto)
 */
#include "hud.h"
#include "hud_log.h"

#include <stdio.h>
#include <string.h>

#define LARGURA 320
#define ALTURA  240

static uint16_t g_px[LARGURA * ALTURA];

/* Grava BMP 24 bits, sem compressao, linha de baixo para cima. */
static int grava_bmp(const char* caminho, const uint16_t* px, int w, int h)
{
    const int linha = (w * 3 + 3) & ~3;
    const int dados = linha * h;
    unsigned char cab[54];
    FILE* f;

    memset(cab, 0, sizeof(cab));
    cab[0] = 'B'; cab[1] = 'M';
    const unsigned total = (unsigned)(54 + dados);
    cab[2] = (unsigned char)(total & 0xFF);
    cab[3] = (unsigned char)((total >> 8) & 0xFF);
    cab[4] = (unsigned char)((total >> 16) & 0xFF);
    cab[5] = (unsigned char)((total >> 24) & 0xFF);
    cab[10] = 54;
    cab[14] = 40;
    cab[18] = (unsigned char)(w & 0xFF);
    cab[19] = (unsigned char)((w >> 8) & 0xFF);
    cab[22] = (unsigned char)(h & 0xFF);
    cab[23] = (unsigned char)((h >> 8) & 0xFF);
    cab[26] = 1;
    cab[28] = 24;
    cab[34] = (unsigned char)(dados & 0xFF);
    cab[35] = (unsigned char)((dados >> 8) & 0xFF);
    cab[36] = (unsigned char)((dados >> 16) & 0xFF);
    cab[37] = (unsigned char)((dados >> 24) & 0xFF);

    f = fopen(caminho, "wb");
    if (!f) { printf("falhou abrir %s\n", caminho); return 1; }
    fwrite(cab, 1, sizeof(cab), f);
    for (int y = h - 1; y >= 0; --y) {
        for (int x = 0; x < w; ++x) {
            const uint16_t c = px[y * w + x];
            const unsigned char r = (unsigned char)(((c >> 11) & 0x1F) * 255 / 31);
            const unsigned char g = (unsigned char)(((c >> 5) & 0x3F) * 255 / 63);
            const unsigned char b = (unsigned char)((c & 0x1F) * 255 / 31);
            const unsigned char bgr[3] = { b, g, r };
            fwrite(bgr, 1, 3, f);
        }
        for (int p = w * 3; p < linha; ++p) fputc(0, f);
    }
    fclose(f);
    return 0;
}

int main(void)
{
    /* As mesmas linhas que um boot de verdade grava, na ordem do
     * platform_3ds.c, incluindo o perf: dos 600 quadros. */
    static const char* roteiro[] = {
        "preinit: crt0 chegou no backend, heap livre 81920 KB",
        "boot: inicio (Dec 11 2026, 10:20:01)",
        "boot: osSetSpeedupEnable, cpu do New 3DS pedido",
        "video: 160x144 na tela 400x240 em (80,12)",
        "boot: audio ndsp OK",
        "ctx: rom 1048576 B, eram 8192 B, audio 32768 Hz x4",
        "rom: \"ZELDA NAYRU\" [AZ8E] (0x143=c0 0x147=1b 0x149=02, 1024 KB)",
        "video: primeiro quadro do jogo",
        "perf: 600 quadros em 10018 ms, 59.8 fps, drop 0",
    };
    char linhas[HUD_LOG_LINHAS][HUD_LOG_TEXTO];
    const int n = (int)(sizeof(roteiro) / sizeof(roteiro[0]));
    int i, falhas = 0;

    for (i = 0; i < n && i < HUD_LOG_LINHAS; ++i)
        snprintf(linhas[i], HUD_LOG_TEXTO, "%u %s", (unsigned)(i * 137 + 41), roteiro[i]);

    memset(g_px, 0, sizeof(g_px));
    hud_log_render(g_px, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas,
                   i, 1, 1187);
    if (grava_bmp("hud_log.bmp", g_px, LARGURA, ALTURA) != 0) falhas = 1;

    /* Segundo quadro: o caso ruim, cartao sem escrita e log com tres linhas,
     * que e o que aparece se o cartao estiver protegido. */
    memset(g_px, 0, sizeof(g_px));
    hud_log_render(g_px, LARGURA, ALTURA, (const char(*)[HUD_LOG_TEXTO])linhas,
                   3, 0, 274);
    if (grava_bmp("hud_log_sem_cartao.bmp", g_px, LARGURA, ALTURA) != 0) falhas = 1;

    printf("hud_log.bmp: %d linhas, cartao ok\n", i);
    printf("hud_log_sem_cartao.bmp: 3 linhas, sem escrita no cartao\n");
    printf("cada BMP: %d bytes\n", 54 + ((LARGURA * 3 + 3) & ~3) * ALTURA);
    return falhas;
}
