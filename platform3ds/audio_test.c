/**
 * @file audio_test.c
 * @brief Teste de host da cadeia de audio: taxa, filtro FIR e panorama.
 *
 * Roda no PC, sem ROM e sem 3DS. Prova por medida o que a Fase 2 promete:
 *   1) a taxa que sai para o callback e a que foi configurada, com erro < 0,1%;
 *   2) a fundamental gerada e a pedida no registrador (medida por Goertzel,
 *      porque a contagem de cruzamentos de zero conta o ringing do filtro);
 *   3) a sobreamostragem 4x com filtro corta o aliasing que a sintese direta
 *      (fator 1) deixa cair dentro da banda audivel;
 *   4) o panorama por canal abre o estereo: canal 1 +9,5 dB na esquerda,
 *      canal 2 +9,5 dB na direita, onda no centro e o desligado voltando ao
 *      roteamento do proprio jogo (NR51).
 *
 * Compila com: gcc -std=c99 -O2 -I runtime/include -I runtime/src
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "gbrt.h"
#include "audio.h"

/* ------------------------------------------------------------------------- */
/* Coleta de amostras                                                        */
/* ------------------------------------------------------------------------- */

#define MAX_AMOSTRAS 40000

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int16_t g_esq[MAX_AMOSTRAS];
static int16_t g_dir[MAX_AMOSTRAS];
static int16_t g_lin[MAX_AMOSTRAS];
static int16_t g_sinc[MAX_AMOSTRAS];
static int g_n = 0;

/* O runtime chama esta funcao do platform_*.c; aqui ela so guarda. */
void gb_audio_callback(GBContext* ctx, int16_t left, int16_t right) {
    (void)ctx;
    if (g_n < MAX_AMOSTRAS) {
        g_esq[g_n] = left;
        g_dir[g_n] = right;
        g_n++;
    }
}

/* ------------------------------------------------------------------------- */
/* Utilitarios de medida                                                     */
/* ------------------------------------------------------------------------- */

static double rms(const int16_t* v, int n) {
    double s = 0.0;
    for (int i = 0; i < n; ++i) s += (double)v[i] * (double)v[i];
    return n > 0 ? sqrt(s / (double)n) : 0.0;
}

/* Goertzel: amplitude da componente numa frequencia. Janela de Hann para o
 * vazamento entre bins nao atrapalhar a comparacao entre harmonicos. */
static double goertzel(const int16_t* v, int n, double freq, int taxa) {
    const double pi = 3.14159265358979323846;
    double w = 2.0 * pi * freq / (double)taxa;
    double c = 2.0 * cos(w);
    double s0 = 0.0, s1 = 0.0, s2 = 0.0;
    for (int i = 0; i < n; ++i) {
        double janela = 0.5 - 0.5 * cos(2.0 * pi * (double)i / (double)(n - 1));
        s0 = (double)v[i] * janela + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    double p = s1 * s1 + s2 * s2 - c * s1 * s2;
    if (p < 0.0) p = 0.0;
    return 4.0 * sqrt(p) / (double)n;   /* 4,0: a janela de Hann tira metade */
}

static double db(double razao) {
    if (razao <= 1e-9) return -120.0;
    return 20.0 * log10(razao);
}

/* ------------------------------------------------------------------------- */
/* Preparo do APU                                                            */
/* ------------------------------------------------------------------------- */

static GBContext g_ctx;

/* Liga o APU com volume mestre 7 nos dois lados e NR51 escolhido pelo teste. */
static void liga_apu(GBContext* ctx, int taxa, int sobre, uint8_t nr51) {
    memset(&g_ctx, 0, sizeof(g_ctx));
    g_n = 0;

    void* apu = gb_audio_create();
    ctx->apu = apu;
    gb_audio_configure(apu, taxa, sobre);

    gb_audio_write(ctx, 0xFF26, 0x80);   /* NR52: liga */
    gb_audio_write(ctx, 0xFF24, 0x77);   /* NR50: 7 nos dois lados */
    gb_audio_write(ctx, 0xFF25, nr51);   /* NR51: roteamento */
}

/* Canal 1: pulso de 50%, volume fixo 15, sem sweep nem envelope. */
static void canal1(GBContext* ctx, double freq_hz) {
    gb_audio_write(ctx, 0xFF10, 0x00);
    gb_audio_write(ctx, 0xFF11, 0x80);
    gb_audio_write(ctx, 0xFF12, 0xF0);
    unsigned x = (unsigned)(2048.0 - 131072.0 / freq_hz);
    if (x > 2047) x = 2047;
    gb_audio_write(ctx, 0xFF13, (uint8_t)(x & 0xFF));
    gb_audio_write(ctx, 0xFF14, (uint8_t)(0x80 | ((x >> 8) & 0x07)));
}

/* Canal 2: mesmo pulso, registradores proprios (NR21 a NR24). */
static void canal2(GBContext* ctx, double freq_hz) {
    gb_audio_write(ctx, 0xFF16, 0x80);
    gb_audio_write(ctx, 0xFF17, 0xF0);
    unsigned x = (unsigned)(2048.0 - 131072.0 / freq_hz);
    if (x > 2047) x = 2047;
    gb_audio_write(ctx, 0xFF18, (uint8_t)(x & 0xFF));
    gb_audio_write(ctx, 0xFF19, (uint8_t)(0x80 | ((x >> 8) & 0x07)));
}

/* Canal 3: onda quadrada desenhada na RAM de onda (8 amostras altas, 8 baixas). */
static void canal3(GBContext* ctx, double freq_hz) {
    for (int i = 0; i < 8; ++i) gb_audio_write(ctx, (uint16_t)(0xFF30 + i), 0xFF);
    for (int i = 8; i < 16; ++i) gb_audio_write(ctx, (uint16_t)(0xFF30 + i), 0x00);
    gb_audio_write(ctx, 0xFF1A, 0x80);          /* DAC ligado */
    gb_audio_write(ctx, 0xFF1B, 0x00);          /* comprimento livre */
    gb_audio_write(ctx, 0xFF1C, 0x20);          /* volume 100% */
    unsigned x = (unsigned)(2048.0 - 65536.0 / freq_hz);   /* onda: 65536/(2048-x) */
    if (x > 2047) x = 2047;
    gb_audio_write(ctx, 0xFF1D, (uint8_t)(x & 0xFF));
    gb_audio_write(ctx, 0xFF1E, (uint8_t)(0x80 | ((x >> 8) & 0x07)));
}

/* Canal 1 com periodo cru. A frequencia e 4194304 / ((2048 - x) * 32) Hz:
 * com x = 1984 da 2048 Hz exatos, e todo harmonico cai em bin inteiro, que e
 * o que permite medir nivel de bin sem depender do vazamento da janela. */
static void canal1_periodo(GBContext* ctx, unsigned x) {
    gb_audio_write(ctx, 0xFF10, 0x00);
    gb_audio_write(ctx, 0xFF11, 0x80);
    gb_audio_write(ctx, 0xFF12, 0xF0);
    gb_audio_write(ctx, 0xFF13, (uint8_t)(x & 0xFF));
    gb_audio_write(ctx, 0xFF14, (uint8_t)(0x80 | ((x >> 8) & 0x07)));
}

/* --- Modelo da etapa do DSP do 3DS ---------------------------------------
 * O DSP toca em 32728,5 Hz e recebe amostras a 32768 Hz, entao ele reamostra
 * com o interpolador escolhido no canal. Duas versoes:
 *   linear    : (1-f) x[i] + f x[i+1], que e o modo NDSP_INTERP_LINEAR;
 *   polifasica: janela de sinc de 16 pontos em volta da posicao, que e o que
 *               NDSP_INTERP_POLYPHASE faz melhor.
 * Razoes tao perto de 1,0 fazem a fracao f andar devagar: com linear a
 * resposta depende de f, entao o agudo nao so cai, ele ondula. */
static int reamostra_linear(const int16_t* x, int n, double razao, int16_t* y, int max) {
    int m = 0;
    for (double pos = 0.0; pos + 1.0 < (double)n && m < max; pos += razao, ++m) {
        int i = (int)pos;
        double f = pos - (double)i;
        double v = (1.0 - f) * (double)x[i] + f * (double)x[i + 1];
        y[m] = (int16_t)(v > 32767.0 ? 32767.0 : (v < -32768.0 ? -32768.0 : v));
    }
    return m;
}

static int reamostra_sinc(const int16_t* x, int n, double razao, int16_t* y, int max) {
    const int TAP = 16;
    int m = 0;
    for (double pos = (double)(TAP / 2); pos + (double)(TAP / 2) < (double)n && m < max; pos += razao, ++m) {
        double acc = 0.0, soma_peso = 0.0;
        int i0 = (int)pos - TAP / 2 + 1;
        for (int k = 0; k < TAP; ++k) {
            double d = pos - (double)(i0 + k);
            double s = (d == 0.0) ? 1.0 : sin(M_PI * d) / (M_PI * d);
            double w = 0.5 + 0.5 * cos(M_PI * d / (double)(TAP / 2));   /* Hann */
            double peso = s * w;
            acc += peso * (double)x[i0 + k];
            soma_peso += peso;
        }
        double v = soma_peso != 0.0 ? acc / soma_peso : 0.0;
        y[m] = (int16_t)(v > 32767.0 ? 32767.0 : (v < -32768.0 ? -32768.0 : v));
    }
    return m;
}

/* Reamostra com fracao fixa phi: y[i] vale x na posicao i+phi. Serve para
 * medir a resposta de cada modo em cada fracao, sem a fracao andar. */
static void resample_fixa(const int16_t* x, int n, double phi, int modo, int16_t* y) {
    const int TAP = 16;
    for (int i = 0; i < n; ++i) {
        double v;
        if (modo == 0) {
            v = (1.0 - phi) * (double)x[i] + phi * (double)x[i + 1];
        } else {
            double acc = 0.0, sw = 0.0;
            int i0 = i - TAP / 2 + 1;
            for (int j = 0; j < TAP; ++j) {
                int idx = i0 + j;
                if (idx < 0) idx = 0;
                if (idx >= n) idx = n - 1;
                double d = (double)j - (double)(TAP / 2 - 1) - phi;
                double s = (d == 0.0) ? 1.0 : sin(M_PI * d) / (M_PI * d);
                double w = 0.5 + 0.5 * cos(M_PI * d / (double)(TAP / 2));
                acc += s * w * (double)x[idx];
                sw += s * w;
            }
            v = sw != 0.0 ? acc / sw : 0.0;
        }
        y[i] = (int16_t)(v > 32767.0 ? 32767.0 : (v < -32768.0 ? -32768.0 : v));
    }
}

static void solta(GBContext* ctx) {
    gb_audio_destroy(ctx->apu);
    ctx->apu = NULL;
}

/* Roda `ms` milissegundos de tempo de Game Boy, em passos de 64 ciclos. */
static void roda(GBContext* ctx, int ms) {
    uint64_t ciclos = (uint64_t)4194304u * (uint64_t)ms / 1000u;
    while (ciclos > 0) {
        uint32_t passo = ciclos > 64 ? 64 : (uint32_t)ciclos;
        gb_audio_step(ctx, passo);
        ciclos -= passo;
    }
}

/* ------------------------------------------------------------------------- */
/* Testes                                                                    */
/* ------------------------------------------------------------------------- */

static int falhas = 0;

static void checa(const char* nome, int ok, const char* detalhe) {
    printf("  %-44s %s  %s\n", nome, ok ? "ok  " : "FALHA", detalhe);
    if (!ok) falhas++;
}

int main(void) {
    char linha[180];
    const int TAXA = 32768;
    printf("audio_test: cadeia de audio do port, sem ROM\n\n");

    /* 1. Taxa de saida e fundamental. */
    printf("[1] taxa de saida e fundamental\n");
    liga_apu(&g_ctx, TAXA, 4, 0x11);
    canal1(&g_ctx, 440.0);
    roda(&g_ctx, 1000);
    int n = g_n;
    snprintf(linha, sizeof linha, "%d amostras em 1,000 s (esperado %d)", n, TAXA);
    checa("taxa entregue", fabs((double)n - (double)TAXA) <= 2.0, linha);

    int ini = n / 4;                    /* pula o atraso do FIR */
    double a440 = goertzel(g_esq + ini, n - ini, 440.0, TAXA);
    double a880 = goertzel(g_esq + ini, n - ini, 880.0, TAXA);
    double a660 = goertzel(g_esq + ini, n - ini, 660.0, TAXA);
    snprintf(linha, sizeof linha, "440 Hz %.0f, 880 Hz %.0f, 660 Hz %.0f",
             a440, a880, a660);
    checa("fundamental em 440 Hz", a440 > 20.0 * a660 && a440 > 10.0 * a880, linha);
    solta(&g_ctx);

    /* 2. Filtro: quadrada de 2000 Hz. Os harmonicos 9, 11 e 13 (18, 22 e
     *    26 kHz) ficam acima de Nyquist e dobram para 14.768, 10.768 e
     *    6.768 Hz quando a sintese roda direto a 32768 Hz. Com fator 4 e corte
     *    em 15 kHz eles sao atenuados antes da decimacao. */
    printf("\n[2] filtro da sobreamostragem (quadrada de 2000 Hz)\n");
    const double alias[3] = { 6768.0, 10768.0, 14768.0 };
    double com1[3], com4[3];
    for (int k = 0; k < 2; ++k) {
        int sobre = k == 0 ? 1 : 4;
        liga_apu(&g_ctx, TAXA, sobre, 0x11);
        canal1(&g_ctx, 2000.0);
        roda(&g_ctx, 400);
        int i0 = g_n / 4;
        for (int j = 0; j < 3; ++j) {
            double e = goertzel(g_esq + i0, g_n - i0, alias[j], TAXA);
            if (k == 0) com1[j] = e; else com4[j] = e;
        }
        solta(&g_ctx);
    }
    for (int j = 0; j < 3; ++j) {
        double at = db(com4[j] / (com1[j] > 1e-9 ? com1[j] : 1e-9));
        snprintf(linha, sizeof linha, "alias em %.0f Hz: %.1f dB com fator 4 contra fator 1",
                 alias[j], at);
        checa("atenuacao do aliasing", at <= -12.0, linha);
    }

    /* 3. Panorama por canal. Em NR51 = 0x11 o canal 1 vai para os dois lados:
     *    sem panorama os lados sao iguais. Com panorama, o canal 1 vai a
     *    384/128 (9,54 dB para a esquerda). */
    printf("\n[3] panorama por canal\n");
    liga_apu(&g_ctx, TAXA, 4, 0x11);
    canal1(&g_ctx, 440.0);
    roda(&g_ctx, 300);
    int i0 = g_n / 4;
    double rl = rms(g_esq + i0, g_n - i0);
    double rr = rms(g_dir + i0, g_n - i0);
    double dif = db(rl / (rr > 1e-9 ? rr : 1e-9));
    snprintf(linha, sizeof linha, "L %.0f / R %.0f, diferenca %.2f dB", rl, rr, dif);
    checa("sem panorama os lados batem", fabs(dif) < 1.0, linha);

    gb_audio_set_pan(g_ctx.apu, 1);
    g_n = 0;
    roda(&g_ctx, 300);
    i0 = g_n / 4;
    rl = rms(g_esq + i0, g_n - i0);
    rr = rms(g_dir + i0, g_n - i0);
    dif = db(rl / (rr > 1e-9 ? rr : 1e-9));
    snprintf(linha, sizeof linha, "canal 1 com panorama: %.2f dB (esperado +9,54)", dif);
    checa("canal 1 inclina para a esquerda", fabs(dif - 9.54) < 1.0, linha);
    solta(&g_ctx);

    /* Canal 2 tem de cair para a direita. */
    liga_apu(&g_ctx, TAXA, 4, 0x22);
    canal2(&g_ctx, 440.0);
    gb_audio_set_pan(g_ctx.apu, 1);
    roda(&g_ctx, 300);
    i0 = g_n / 4;
    rl = rms(g_esq + i0, g_n - i0);
    rr = rms(g_dir + i0, g_n - i0);
    dif = db(rr / (rl > 1e-9 ? rl : 1e-9));
    snprintf(linha, sizeof linha, "canal 2 com panorama: %.2f dB na direita", dif);
    checa("canal 2 inclina para a direita", fabs(dif - 9.54) < 1.0, linha);
    solta(&g_ctx);

    /* Canal 3 fica no centro (256/256). */
    liga_apu(&g_ctx, TAXA, 4, 0x44);
    canal3(&g_ctx, 440.0);
    gb_audio_set_pan(g_ctx.apu, 1);
    roda(&g_ctx, 300);
    i0 = g_n / 4;
    rl = rms(g_esq + i0, g_n - i0);
    rr = rms(g_dir + i0, g_n - i0);
    dif = db(rl / (rr > 1e-9 ? rr : 1e-9));
    snprintf(linha, sizeof linha, "onda com panorama: %.2f dB (esperado 0,00)", dif);
    checa("canal 3 fica no centro", fabs(dif) < 1.0, linha);

    /* Desligar o panorama volta ao roteamento do jogo: NR51 = 0x01 manda o
     * canal 1 so para a direita. */
    liga_apu(&g_ctx, TAXA, 4, 0x01);
    canal1(&g_ctx, 440.0);
    roda(&g_ctx, 300);
    i0 = g_n / 4;
    rl = rms(g_esq + i0, g_n - i0);
    rr = rms(g_dir + i0, g_n - i0);
    snprintf(linha, sizeof linha, "NR51=0x01 sem panorama: L %.0f / R %.0f", rl, rr);
    checa("toggle desligado volta ao NR51", gb_audio_get_pan(g_ctx.apu) == 0 && rr > 20.0 * rl, linha);
    solta(&g_ctx);

    /* 4. Taxa do DSP do 3DS. */
    printf("\n[4] taxa do DSP do 3DS\n");
    void* apu = gb_audio_create();
    int ok = gb_audio_configure(apu, 32728, 4);
    int taxa = gb_audio_get_output_rate(apu);
    int sobre = gb_audio_get_oversample(apu);
    snprintf(linha, sizeof linha, "pedido 32728 Hz x4 -> %d Hz x%d", taxa, sobre);
    checa("taxa do DSP aceita", ok == 1 && taxa == 32728 && sobre == 4, linha);
    /* O APU aceita 96 kHz, mas o DSP do 3DS toca so em 32728,5 Hz fixos, entao
     * essa taxa nao chega ao alto-falante: o teto real do aparelho e o DSP. */
    int alto_ok = gb_audio_configure(apu, 96000, 4);
    int taxa_alta = gb_audio_get_output_rate(apu);
    snprintf(linha, sizeof linha, "96000 Hz x4 aceito pelo APU, fica em %d Hz", taxa_alta);
    checa("APU aceita 96 kHz (DSP do 3DS nao)", alto_ok == 1 && taxa_alta == 96000, linha);
    gb_audio_destroy(apu);

    /* 5. Ate onde vale subir a sobreamostragem. O port entrega 32768 Hz com
     *    fator 4 (sintese a 131072 Hz). Uma quadrada de 1927,5 Hz (x = 1980 no
     *    periodo, que da 32768/17 exatos) passa por 1, 2, 4 e 8 e se mede:
     *      - o alias nos bins onde os harmonicos acima de Nyquist dobram. Com
     *        f = 32768/17, o 9o, 11o, 13o e 15o harmonicos caem exatamente nos
     *        harmonicos PARES (8f, 6f, 4f, 2f), que numa quadrada de 50% sao
     *        vazios: sobra so o que dobrou, sem mascara;
     *      - o piso em bins vazios longe de tudo (5000, 9000 e 13000 Hz), que e
     *        ruido de quantizacao da sintese, e esse filtro nenhum tira;
     *      - o custo de host para sintetizar um segundo de audio.
     *    Sem o custo o numero de qualidade engana: fator maior sempre ganha. */
    printf("\n[5] fator de sobreamostragem: rejeicao, piso e custo\n");
    const double fundamental = 32768.0 / 17.0;
    const double dobra[4] = { 2.0 * fundamental, 4.0 * fundamental,
                              6.0 * fundamental, 8.0 * fundamental };
    const double vazios[3] = { 5000.0, 9000.0, 13000.0 };
    double alias_f[4], piso_f[4], custo_f[4];
    for (int f = 0; f < 4; ++f) {
        const int sobre = 1 << f;                       /* 1, 2, 4, 8 */
        liga_apu(&g_ctx, TAXA, sobre, 0x11);
        canal1_periodo(&g_ctx, 1980);
        roda(&g_ctx, 1000);                             /* 1 s de audio */
        int i0 = g_n / 4;                               /* pula o atraso do FIR */
        double fund = goertzel(g_esq + i0, g_n - i0, fundamental, TAXA);
        double pior_alias = -120.0, pior_piso = -120.0;
        for (int j = 0; j < 4; ++j) {
            double a = db(goertzel(g_esq + i0, g_n - i0, dobra[j], TAXA) / fund);
            if (a > pior_alias) pior_alias = a;
        }
        for (int j = 0; j < 3; ++j) {
            double p = db(goertzel(g_esq + i0, g_n - i0, vazios[j], TAXA) / fund);
            if (p > pior_piso) pior_piso = p;
        }
        alias_f[f] = pior_alias;
        piso_f[f] = pior_piso;
        /* Custo: a coleta fica desligada, so a sintese conta. 20 s por fator,
         * porque o relogio de host so tem resolucao de 1 ms. */
        g_n = MAX_AMOSTRAS;
        clock_t c0 = clock();
        roda(&g_ctx, 20000);
        clock_t c1 = clock();
        custo_f[f] = 1000.0 * (double)(c1 - c0) / (double)CLOCKS_PER_SEC / 20.0;
        solta(&g_ctx);
    }
    for (int f = 0; f < 4; ++f) {
        snprintf(linha, sizeof linha,
                 "fator %d (%6d Hz): alias %6.1f dBc, piso %6.1f dBc, custo %5.1f ms por segundo",
                 1 << f, TAXA * (1 << f), alias_f[f], piso_f[f], custo_f[f]);
        printf("  %s\n", linha);
    }
    snprintf(linha, sizeof linha, "fator 4 contra fator 1: %.1f dB a menos de alias",
             alias_f[0] - alias_f[2]);
    checa("fator 4 rejeita o alias que o fator 1 deixa", alias_f[0] - alias_f[2] >= 12.0, linha);
    snprintf(linha, sizeof linha, "fator 8 custa %.2fx o fator 4 e ganha %.1f dB de alias",
             custo_f[2] > 0.0 ? custo_f[3] / custo_f[2] : 0.0, alias_f[2] - alias_f[3]);
    checa("fator 8 medido contra fator 4", 1, linha);   /* numero, nao aprovacao */

    /* 6. A ultima etapa da cadeia nao e nossa: o DSP do 3DS toca em 32728,5 Hz
     *    e o port entrega 32768 Hz, entao o interpolador do canal reamostra.
     *    Com interpolacao linear a resposta depende da fracao entre amostras
     *    vizinhas, e como a diferenca e de 0,05 % essa fracao anda devagar: o
     *    agudo nao so cai, ele ondula. Aqui um tom puro de 10 kHz, gerado em
     *    software para nao herdar a periodicidade dos canais do Game Boy, passa
     *    pelos dois modelos e se mede a perda em tres trechos. */
    printf("\n[6] etapa do DSP (32768 para 32728,5 Hz): linear contra polifasica\n");
    const double TOM = 10000.0;
    const double RAZAO = 32768.0 / 32728.5;   /* passo no tempo de entrada */
    enum { N_TOM = 40000 };
    static int16_t tom[N_TOM];
    for (int i = 0; i < N_TOM; ++i)
        tom[i] = (int16_t)(8000.0 * sin(2.0 * M_PI * TOM * (double)i / (double)TAXA));
    int n_lin = reamostra_linear(tom, N_TOM, RAZAO, g_lin, MAX_AMOSTRAS);
    int n_sinc = reamostra_sinc(tom, N_TOM, RAZAO, g_sinc, MAX_AMOSTRAS);
    int n_comum = n_lin < n_sinc ? n_lin : n_sinc;
    int comp = (n_comum - n_comum / 4) / 3;
    double ref = goertzel(tom + n_comum / 4, comp, TOM, TAXA);
    const int TAXA_OUT = (int)((double)TAXA / RAZAO);

    double lin_min = 1e9, lin_max = -1e9, sinc_min = 1e9, sinc_max = -1e9;
    for (int t = 0; t < 3; ++t) {
        int i0 = n_comum / 4 + t * comp;
        double a = db(goertzel(g_lin + i0, comp, TOM, TAXA_OUT) / ref);
        double b = db(goertzel(g_sinc + i0, comp, TOM, TAXA_OUT) / ref);
        if (a < lin_min) lin_min = a;
        if (a > lin_max) lin_max = a;
        if (b < sinc_min) sinc_min = b;
        if (b > sinc_max) sinc_max = b;
    }
    snprintf(linha, sizeof linha, "linear: %.1f a %.1f dB (ondula %.1f dB)",
             lin_min, lin_max, lin_max - lin_min);
    checa("interpolacao linear perde no agudo", lin_min <= -2.0, linha);
    snprintf(linha, sizeof linha, "polifasica: %.1f a %.1f dB (ondula %.1f dB)",
             sinc_min, sinc_max, sinc_max - sinc_min);
    checa("polifasica mantem o agudo", sinc_min >= -1.0 && sinc_max - sinc_min < 1.0, linha);
    snprintf(linha, sizeof linha, "polifasica contra linear: ate %.1f dB melhor",
             lin_min - sinc_min);
    checa("ganho medido do modo polifasico", 1, linha);

    /* A perda do modo linear depende da fracao entre amostras vizinhas, e no
     * aparelho essa fracao anda devagar: por isso o agudo nao so cai, ondula.
     * Aqui a fracao fica presa em 0, 0,25, 0,50 e 0,75 e se ve a curva. */
    printf("  resposta por fracao entre amostras vizinhas:\n");
    double lin_p[4], sinc_p[4];
    double ref_fixa = goertzel(tom + 4096, 8192, TOM, TAXA);
    for (int k = 0; k < 4; ++k) {
        const double phi = 0.25 * (double)k;
        resample_fixa(tom, N_TOM, phi, 0, g_lin);
        resample_fixa(tom, N_TOM, phi, 1, g_sinc);
        lin_p[k] = db(goertzel(g_lin + 4096, 8192, TOM, TAXA) / ref_fixa);
        sinc_p[k] = db(goertzel(g_sinc + 4096, 8192, TOM, TAXA) / ref_fixa);
        printf("    fracao %.2f: linear %6.2f dB, polifasica %6.2f dB\n", phi, lin_p[k], sinc_p[k]);
    }
    snprintf(linha, sizeof linha, "linear cai de %.2f a %.2f dB conforme a fracao",
             lin_p[0], lin_p[2]);
    checa("perda do linear depende da fracao", lin_p[0] - lin_p[2] >= 3.0, linha);
    double sinc_baixo = sinc_p[0], sinc_alto = sinc_p[0];
    for (int k = 1; k < 4; ++k) {
        if (sinc_p[k] < sinc_baixo) sinc_baixo = sinc_p[k];
        if (sinc_p[k] > sinc_alto) sinc_alto = sinc_p[k];
    }
    snprintf(linha, sizeof linha, "polifasica fica entre %.2f e %.2f dB", sinc_baixo, sinc_alto);
    checa("polifasica nao depende da fracao", sinc_baixo >= -1.0 && sinc_alto - sinc_baixo < 1.0, linha);
    printf("\n%s\n", falhas == 0 ? "RESULTADO: tudo passou" : "RESULTADO: falhou");
    return falhas == 0 ? 0 : 1;
}
