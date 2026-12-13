/*
 * harness.c - headless APU harness for the gbrt runtime.
 *
 * Purpose: render the *unmodified* runtime APU (gbrecomp/runtime/src/audio.c)
 * from deterministic register-write sequences into 16-bit PCM mono WAV files,
 * so audio changes can be measured instead of judged by ear.
 *
 * No ROM, no PPU, no window, no audio device. The only runtime state touched by
 * audio.c is ctx->apu plus the platform audio callback, so a stack GBContext
 * with .apu and .callbacks.on_audio_sample is enough.
 *
 * Build: see build-harness.sh (MinGW-w64 gcc 16.2.0).
 *
 * Facts taken from the runtime sources (read, not guessed):
 *   runtime/src/audio.c:166   apu->sample_period = 95;
 *   runtime/src/audio.c:178   apu->sample_period = 95;   (in gb_audio_reset)
 *   runtime/src/audio.c:505   "4194304 Hz / 44100 Hz = 95.1 cycles/sample"
 *   runtime/src/audio.c:576   one sample is emitted per gb_audio_step() call
 *                             that brings sample_timer over sample_period, so
 *                             stepping by 95 cycles yields exactly 1 sample.
 *   nm -u audio.o -> calloc, free, gb_audio_callback (only these three).
 */

#include "audio.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GB_CYCLES_PER_SECOND 4194304u
#define APU_SAMPLE_PERIOD 95u /* audio.c:166 / audio.c:178 */

/* Real DSP rate is 4194304 / 95 = 44150.57 Hz; the WAV header needs an
 * integer, so it stores the nearest one (44151). */
#define WAV_SAMPLE_RATE                                     \
    ((uint32_t)(((uint64_t)GB_CYCLES_PER_SECOND +           \
                 APU_SAMPLE_PERIOD / 2) /                   \
                APU_SAMPLE_PERIOD))

#define DURATION_SECONDS 2u
#define TOTAL_SAMPLES                                                \
    ((uint32_t)(((uint64_t)GB_CYCLES_PER_SECOND * DURATION_SECONDS) / \
                APU_SAMPLE_PERIOD))

/* ============================================================================
 * PCM sink
 * ========================================================================== */

static int16_t* g_pcm;
static int16_t* g_esq;   /* terminal esquerdo, cru */
static int16_t* g_dir;   /* terminal direito, cru */
static uint32_t g_pcm_count;
static uint32_t g_pcm_capacity = TOTAL_SAMPLES;

static void on_audio_sample(GBContext* ctx, int16_t left, int16_t right) {
    (void)ctx;
    if (g_pcm_count < g_pcm_capacity) {
        /* Runtime is stereo; deliverable is mono: average the two terminals. */
        int32_t mono = ((int32_t)left + (int32_t)right) / 2;
        g_pcm[g_pcm_count] = (int16_t)mono;
        if (g_esq && g_dir) {
            g_esq[g_pcm_count] = left;
            g_dir[g_pcm_count] = right;
        }
        g_pcm_count++;
    }
}

/*
 * audio.c calls exactly one symbol that is not defined inside audio.c:
 * gb_audio_callback (plus calloc/free from libc). The body below is identical
 * to runtime/src/gbrt.c:1485-1489, so the synthesis path is untouched; only
 * the dispatch target (our WAV writer) differs, which is exactly what the
 * platform callback exists for.
 */
void gb_audio_callback(GBContext* ctx, int16_t l, int16_t r) {
    if (ctx && ctx->callbacks.on_audio_sample) {
        ctx->callbacks.on_audio_sample(ctx, l, r);
    }
}

/* ============================================================================
 * Deterministic register-write schedule
 * ========================================================================== */

typedef struct {
    uint32_t sample; /* sample index at which the write happens */
    uint16_t addr;   /* 0xFF10..0xFF3F */
    uint8_t value;
} RegWrite;

typedef struct {
    RegWrite e[256];
    size_t n;
} Schedule;

static void w(Schedule* s, uint32_t sample, uint16_t addr, uint8_t value) {
    if (s->n >= sizeof(s->e) / sizeof(s->e[0])) {
        fprintf(stderr, "error: schedule overflow\n");
        exit(3);
    }
    s->e[s->n].sample = sample;
    s->e[s->n].addr = addr;
    s->e[s->n].value = value;
    s->n++;
}

/* Base setup shared by every scenario: power on, max master volume, then the
 * per-scenario output routing (NR51). */
static void w_power(Schedule* s, uint8_t nr51) {
    w(s, 0, 0xFF26, 0x80); /* NR52: APU on */
    w(s, 0, 0xFF24, 0x77); /* NR50: left=7 right=7 (max) */
    w(s, 0, 0xFF25, nr51); /* NR51: routing */
}

/* 32-byte wave pattern (NR30=0 required, i.e. DAC off while writing RAM). */
static void w_wave_ram(Schedule* s) {
    for (uint32_t i = 0; i < 32; i++) {
        w(s, 0, (uint16_t)(0xFF30 + i), (uint8_t)((i * 8u) & 0xFFu));
    }
}

/* --- pulse: NR10..NR14, sweep + duty + envelope + frequency retriggers --- */
static void scenario_pulse(Schedule* s) {
    w_power(s, 0x11); /* ch1 on both terminals */

    w(s, 0, 0xFF10, 0x27); /* NR10: sweep period 2, add, shift 7 (slow rise) */
    w(s, 0, 0xFF11, 0x80); /* NR11: duty 50%, length load 0 */
    w(s, 0, 0xFF12, 0xF3); /* NR12: vol 15, envelope add, period 3 */
    w(s, 0, 0xFF13, 0x00); /* NR13: freq lo */
    w(s, 0, 0xFF14, 0x82); /* NR14: trigger, freq hi 2 -> 512 (686 Hz) */

    w(s, 22076, 0xFF10, 0x2D); /* NR10: sweep sub, shift 5 (negative sweep) */
    w(s, 22076, 0xFF13, 0x80);
    w(s, 22076, 0xFF14, 0x84); /* retrigger, freq 0x480 = 1152 */

    w(s, 33000, 0xFF12, 0xA5); /* NR12: vol 10, envelope sub, period 5 */
    w(s, 33000, 0xFF14, 0x84); /* retrigger reloads the envelope */

    w(s, 44151, 0xFF12, 0xC2); /* NR12: vol 12, envelope sub, period 2 */
    w(s, 44151, 0xFF14, 0x84);

    w(s, 55188, 0xFF11, 0x40); /* NR11: duty 25% */
    w(s, 55188, 0xFF14, 0x84);

    w(s, 66227, 0xFF12, 0xF1); /* NR12: vol 15, envelope add, period 1 */
    w(s, 66227, 0xFF14, 0x84);

    w(s, 77264, 0xFF13, 0xF0); /* freq 0x5F0 = 1520 */
    w(s, 77264, 0xFF14, 0x85);
    w(s, 85000, 0xFF10, 0x00); /* NR10: sweep off */
}

/* --- wave: NR30..NR34 with a 32-byte pattern, level changes --- */
static void scenario_wave(Schedule* s) {
    w_power(s, 0x44); /* ch3 on both terminals */

    /* audio.c blocks Wave RAM writes while ch3 is enabled, and gb_audio_reset
     * leaves NR30 = 0x7F (DAC off), so the pattern is written first. */
    w_wave_ram(s);

    w(s, 10, 0xFF1A, 0x80); /* NR30: DAC on */
    w(s, 10, 0xFF1B, 0x00); /* NR31: length load 0 */
    w(s, 10, 0xFF1C, 0x20); /* NR32: 100% */
    w(s, 10, 0xFF1D, 0x00); /* NR33: freq lo */
    w(s, 10, 0xFF1E, 0x87); /* NR34: trigger, freq 0x700 = 1792 -> 256 Hz */

    w(s, 30000, 0xFF1C, 0x40); /* NR32: 50% */
    w(s, 50000, 0xFF1C, 0x60); /* NR32: 25% */
    w(s, 65000, 0xFF1C, 0x20); /* NR32: 100% again */
    w(s, 65000, 0xFF1D, 0x00);
    w(s, 65000, 0xFF1E, 0x86); /* retrigger, freq 0x600 = 1536 -> 128 Hz */
}

/* --- noise: NR41..NR44, divisor/shift changes and 7-bit mode --- */
static void scenario_noise(Schedule* s) {
    w_power(s, 0x88); /* ch4 on both terminals */

    w(s, 0, 0xFF20, 0x00); /* NR41: length load 0 */
    w(s, 0, 0xFF21, 0xF3); /* NR42: vol 15, envelope add, period 3 */
    w(s, 0, 0xFF22, 0x33); /* NR43: shift 3, divisor 3 -> 384 cycles */
    w(s, 0, 0xFF23, 0x80); /* NR44: trigger */

    w(s, 20000, 0xFF22, 0x5F); /* shift 5, 7-bit mode, divisor 7 */
    w(s, 35000, 0xFF22, 0x1F); /* shift 1, 7-bit mode, divisor 7 */
    w(s, 50000, 0xFF21, 0xA5); /* NR42: vol 10, envelope sub, period 5 */
    w(s, 50000, 0xFF23, 0x80); /* retrigger */
    w(s, 65000, 0xFF22, 0x71); /* shift 7, 15-bit mode, divisor 1 */
    w(s, 80000, 0xFF21, 0xF7); /* NR42: vol 15, envelope add, period 7 */
    w(s, 80000, 0xFF23, 0x80); /* retrigger */
}

/* --- mix: all four channels at once --- */
static void scenario_mix(Schedule* s) {
    w_power(s, 0xFF); /* all four on both terminals */

    /* ch1 */
    w(s, 0, 0xFF10, 0x27);
    w(s, 0, 0xFF11, 0x80);
    w(s, 0, 0xFF12, 0xF3);
    w(s, 0, 0xFF13, 0x00);
    w(s, 0, 0xFF14, 0x82); /* freq 512 */

    /* ch2 */
    w(s, 0, 0xFF16, 0x40); /* duty 25% */
    w(s, 0, 0xFF17, 0xF2); /* vol 15, envelope add, period 2 */
    w(s, 0, 0xFF18, 0x80);
    w(s, 0, 0xFF19, 0x85); /* freq 0x580 = 1408 */

    /* ch3: pattern first (DAC still off), then enable/trigger */
    w_wave_ram(s);
    w(s, 0, 0xFF1A, 0x80);
    w(s, 0, 0xFF1B, 0x00);
    w(s, 0, 0xFF1C, 0x20);
    w(s, 0, 0xFF1D, 0x00);
    w(s, 0, 0xFF1E, 0x87); /* freq 0x700 = 1792 */

    /* ch4 */
    w(s, 0, 0xFF20, 0x00);
    w(s, 0, 0xFF21, 0xF3);
    w(s, 0, 0xFF22, 0x33);
    w(s, 0, 0xFF23, 0x80);

    /* second section: every channel changes */
    w(s, 29434, 0xFF12, 0xA2); /* ch1 envelope down */
    w(s, 29434, 0xFF13, 0x80);
    w(s, 29434, 0xFF14, 0x84); /* ch1 freq 0x480, retrigger */
    w(s, 29434, 0xFF18, 0xF0);
    w(s, 29434, 0xFF19, 0x86); /* ch2 freq 0x6F0, retrigger */
    w(s, 29434, 0xFF1C, 0x40); /* ch3 50% */
    w(s, 29434, 0xFF22, 0x71); /* ch4 shift 7 */

    /* third section: retrigger everything */
    w(s, 60000, 0xFF10, 0x2D);
    w(s, 60000, 0xFF13, 0x00);
    w(s, 60000, 0xFF14, 0x84);
    w(s, 60000, 0xFF19, 0x86);
    w(s, 60000, 0xFF1C, 0x20);
    w(s, 60000, 0xFF1D, 0x40);
    w(s, 60000, 0xFF1E, 0x86); /* ch3 freq 0x640 = 1600 */
    w(s, 60000, 0xFF21, 0xF7);
    w(s, 60000, 0xFF23, 0x80);
}

/* --- p1..p4: um canal sozinho, com NR51 = 0xFF (os dois terminais ligados).
 * Serve para medir em que ponto do campo estereo o runtime colocou o canal:
 * a energia de cada terminal e medida separadamente em `run`. */
static void scenario_canal_unico(Schedule* s, int canal) {
    w_power(s, 0xFF);
    switch (canal) {
    case 1:
        w(s, 0, 0xFF11, 0x80); /* duty 50% */
        w(s, 0, 0xFF12, 0xF0); /* vol 15, sem envelope */
        w(s, 0, 0xFF13, 0xF2);
        w(s, 0, 0xFF14, 0x87); /* freq 0x7F2 */
        break;
    case 2:
        w(s, 0, 0xFF16, 0x80);
        w(s, 0, 0xFF17, 0xF0);
        w(s, 0, 0xFF18, 0xF2);
        w(s, 0, 0xFF19, 0x87);
        break;
    case 3:
        w_wave_ram(s);
        w(s, 0, 0xFF1A, 0x80);
        w(s, 0, 0xFF1B, 0x00);
        w(s, 0, 0xFF1C, 0x20); /* 100% */
        w(s, 0, 0xFF1D, 0x00);
        w(s, 0, 0xFF1E, 0x86); /* freq 0x600 */
        break;
    default:
        w(s, 0, 0xFF20, 0x00);
        w(s, 0, 0xFF21, 0xF0); /* vol 15, sem envelope */
        w(s, 0, 0xFF22, 0x33);
        w(s, 0, 0xFF23, 0x80);
        break;
    }
}

/* ============================================================================
 * WAV writer (16-bit PCM mono, little-endian)
 * ========================================================================== */

static void put_u16le(FILE* f, uint16_t v) {
    fputc((int)(v & 0xFFu), f);
    fputc((int)((v >> 8) & 0xFFu), f);
}

static void put_u32le(FILE* f, uint32_t v) {
    fputc((int)(v & 0xFFu), f);
    fputc((int)((v >> 8) & 0xFFu), f);
    fputc((int)((v >> 16) & 0xFFu), f);
    fputc((int)((v >> 24) & 0xFFu), f);
}

static int write_wav16_mono(const char* path, const int16_t* pcm, uint32_t count,
                            uint32_t rate) {
    FILE* f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "error: cannot open %s for writing\n", path);
        return 0;
    }

    uint32_t data_bytes = count * 2u;

    fwrite("RIFF", 1, 4, f);
    put_u32le(f, 36u + data_bytes);
    fwrite("WAVE", 1, 4, f);

    fwrite("fmt ", 1, 4, f);
    put_u32le(f, 16u);           /* fmt chunk size */
    put_u16le(f, 1u);            /* PCM */
    put_u16le(f, 1u);            /* mono */
    put_u32le(f, rate);          /* sample rate */
    put_u32le(f, rate * 2u);     /* byte rate */
    put_u16le(f, 2u);            /* block align */
    put_u16le(f, 16u);           /* bits per sample */

    fwrite("data", 1, 4, f);
    put_u32le(f, data_bytes);

    /* Host is little-endian (x86_64-w64-mingw32), so int16_t is already LE. */
    fwrite(pcm, sizeof(int16_t), count, f);

    int ok = (ferror(f) == 0);
    fclose(f);
    return ok;
}

/* ============================================================================
 * Runner
 * ========================================================================== */

/* --- alias: uma quadrada fixa e aguda, para medir aliasing ---
 * freq_raw = 0x7F2 (2034) -> f = 131072 / (2048 - 2034) = 131072 / 14 = 9362,3 Hz.
 * Escolhida de proposito:
 *   - acima de 1/4 de Nyquist da saida, entao nenhum harmonico par ou impar
 *     legitimo cai abaixo de 16 kHz (duty 50% cancela os pares);
 *   - n = 14 nao e divisor de 4, entao os aliases NAO caem em cima de harmonicos.
 * Os dois aliases dominantes sem filtro sao o 3o harmonico (28087 Hz -> 4681 Hz)
 * e o 5o (46811 Hz -> 14043 Hz), em -9,5 dB e -14 dB da fundamental.
 * Com o FIR em 15 kHz os dois somem. */
static void scenario_alias(Schedule* s) {
    w_power(s, 0x11);       /* ch1 nos dois terminais */

    w(s, 0, 0xFF10, 0x00);  /* NR10: sem sweep, f0 nao muda */
    w(s, 0, 0xFF11, 0x80);  /* NR11: duty 50% (so harmonicos impares) */
    w(s, 0, 0xFF12, 0xF0);  /* NR12: volume 15, sem envelope */
    w(s, 0, 0xFF13, 0xF2);  /* NR13: freq lo de 0x7F2 */
    w(s, 0, 0xFF14, 0x87);  /* NR14: trigger, freq hi 7 */
}

/* ============================================================================
 * Analise espectral (para medir aliasing em vez de julgar de ouvido)
 * ========================================================================== */

#define FFT_N 4096

static void fft_magnitude_db(const int16_t* x, uint32_t start, double* magdb) {
    static double re[FFT_N];
    static double im[FFT_N];

    /* Janela Blackman-Harris de 4 termos: lobulos laterais em -92 dB, entao o
     * que aparecer longe da fundamental e sinal de verdade e nao vazamento. */
    for (int i = 0; i < FFT_N; i++) {
        double t = 2.0 * 3.14159265358979323846 * (double)i / (double)(FFT_N - 1);
        double janela = 0.35875 - 0.48829 * cos(t) + 0.14128 * cos(2.0 * t)
                        - 0.01168 * cos(3.0 * t);
        re[i] = (double)x[start + (uint32_t)i] * janela;
        im[i] = 0.0;
    }

    /* Reordenacao bit-reversa */
    for (int i = 1, j = 0; i < FFT_N; i++) {
        int bit = FFT_N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }

    for (int len = 2; len <= FFT_N; len <<= 1) {
        double ang = -2.0 * 3.14159265358979323846 / (double)len;
        double wr = cos(ang), wi = sin(ang);
        for (int i = 0; i < FFT_N; i += len) {
            double cr = 1.0, ci = 0.0;
            for (int k = 0; k < len / 2; k++) {
                double ur = re[i + k], ui = im[i + k];
                double vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci;
                double vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
                re[i + k] = ur + vr;
                im[i + k] = ui + vi;
                re[i + k + len / 2] = ur - vr;
                im[i + k + len / 2] = ui - vi;
                double ncr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = ncr;
            }
        }
    }

    for (int i = 0; i <= FFT_N / 2; i++) {
        double m = sqrt(re[i] * re[i] + im[i] * im[i]) / (double)FFT_N;
        magdb[i] = 20.0 * log10(m + 1e-12);
    }
}

/* Relata a fundamental e os tres maiores picos fora dela. Serve para o cenario
 * "alias", onde a unica componente legitima abaixo de Nyquist e a fundamental:
 * qualquer outro pico e lixo de aliasing. SFDR = distancia em dB entre os dois. */
static void analisa_espectro(const int16_t* pcm, uint32_t count, uint32_t rate) {
    if (count < (uint32_t)(8000 + FFT_N)) {
        printf("espectro=curto\n");
        return;
    }

    static double magdb[FFT_N / 2 + 1];
    fft_magnitude_db(pcm, 8000, magdb);

    const double bin_hz = (double)rate / (double)FFT_N;
    int bin_nyq = FFT_N / 2;

    int b_min = (int)(100.0 / bin_hz);
    if (b_min < 5) b_min = 5;
    int b_fund = b_min;
    for (int b = b_min; b <= bin_nyq; b++) {
        if (magdb[b] > magdb[b_fund]) b_fund = b;
    }
    double fund_db = magdb[b_fund];

    /* Tres maiores picos fora de +-4 bins da fundamental. */
    int b_top[3] = { -1, -1, -1 };
    for (int b = 5; b <= bin_nyq; b++) {
        if (b >= b_fund - 4 && b <= b_fund + 4) continue;
        for (int k = 0; k < 3; k++) {
            if (b_top[k] < 0 || magdb[b] > magdb[b_top[k]]) {
                for (int j = 2; j > k; j--) b_top[j] = b_top[j - 1];
                b_top[k] = b;
                break;
            }
        }
    }

    printf("f0_hz=%.1f\n", (double)b_fund * bin_hz);
    printf("fundamental_db=%.1f\n", fund_db);
    for (int k = 0; k < 3; k++) {
        if (b_top[k] < 0) continue;
        printf("espuria%d_hz=%.1f\n", k + 1, (double)b_top[k] * bin_hz);
        printf("espuria%d_db=%.1f\n", k + 1, magdb[b_top[k]]);
    }
    if (b_top[0] >= 0) printf("sfdr_db=%.1f\n", fund_db - magdb[b_top[0]]);

    /* Sondas nos dois aliases previstos do cenario "alias": 3o harmonico
     * (28087 Hz) dobrado para 4681 Hz e 5o (46811 Hz) para 14043 Hz. */
    const double sondas[2] = { 4681.0, 14043.0 };
    for (int k = 0; k < 2; k++) {
        int bc = (int)(sondas[k] / bin_hz + 0.5);
        double nivel = -400.0;
        for (int b = bc - 1; b <= bc + 1; b++) {
            if (b >= 0 && b <= bin_nyq && magdb[b] > nivel) nivel = magdb[b];
        }
        printf("alias_previsto_hz=%.0f nivel_db=%.1f atenuacao_db=%.1f\n",
               sondas[k], nivel, fund_db - nivel);
    }
}

/* Energia e pico de cada terminal, e a diferenca entre os dois em dB.
 * Positivo significa mais energia na esquerda. */
static void analisa_estereo(const int16_t* l, const int16_t* r, uint32_t n) {
    double sl = 0.0, sr = 0.0;
    int pl = 0, pr = 0;
    for (uint32_t i = 0; i < n; i++) {
        int lv = (int)l[i];
        int rv = (int)r[i];
        sl += (double)lv * (double)lv;
        sr += (double)rv * (double)rv;
        int al = (lv < 0) ? -lv : lv;
        int ar = (rv < 0) ? -rv : rv;
        if (al > pl) pl = al;
        if (ar > pr) pr = ar;
    }
    double rl = n ? sqrt(sl / (double)n) : 0.0;
    double rr = n ? sqrt(sr / (double)n) : 0.0;
    double razao = 20.0 * log10((rl + 1e-9) / (rr + 1e-9));
    printf("rms_l=%.2f\n", rl);
    printf("rms_r=%.2f\n", rr);
    printf("razao_lr_db=%.2f\n", razao);
    printf("peak_l=%d\n", pl);
    printf("peak_r=%d\n", pr);
}

/* ============================================================================
 * Runner
 * ========================================================================== */

static int run(const char* scenario, const Schedule* s, const char* path,
               int rate, int oversample, int pan) {
    GBContext ctx;
    memset(&ctx, 0, sizeof(ctx));

    ctx.apu = gb_audio_create();
    if (!ctx.apu) {
        fprintf(stderr, "error: gb_audio_create failed\n");
        return 1;
    }
    if (!gb_audio_configure(ctx.apu, rate, oversample)) {
        fprintf(stderr, "error: taxa %d Hz com fator %d nao suportada\n", rate, oversample);
        gb_audio_destroy(ctx.apu);
        return 1;
    }
    gb_audio_reset(ctx.apu);
    gb_audio_set_pan(ctx.apu, pan);
    ctx.callbacks.on_audio_sample = on_audio_sample;

    uint32_t total_out = (uint32_t)((uint64_t)rate * DURATION_SECONDS) + 8u;
    g_pcm = (int16_t*)malloc((size_t)total_out * sizeof(int16_t));
    g_esq = (int16_t*)malloc((size_t)total_out * sizeof(int16_t));
    g_dir = (int16_t*)malloc((size_t)total_out * sizeof(int16_t));
    if (!g_pcm || !g_esq || !g_dir) {
        fprintf(stderr, "error: out of memory\n");
        free(g_pcm); free(g_esq); free(g_dir);
        g_pcm = NULL; g_esq = NULL; g_dir = NULL;
        gb_audio_destroy(ctx.apu);
        return 1;
    }
    g_pcm_count = 0;
    g_pcm_capacity = total_out;

    /* Passo fixo de 4 ciclos: o acumulador Q16 do APU distribui as amostras,
     * entao o passo nao precisa coincidir com o periodo de amostragem. */
    const uint32_t passo = 4u;
    uint64_t total_ciclos = (uint64_t)GB_CYCLES_PER_SECOND * DURATION_SECONDS;
    size_t next = 0;

    for (uint64_t cyc = 0; cyc < total_ciclos; cyc += passo) {
        while (next < s->n) {
            uint64_t t = ((uint64_t)s->e[next].sample * (uint64_t)GB_CYCLES_PER_SECOND) / 44100u;
            if (t > cyc) break;
            gb_audio_write(&ctx, s->e[next].addr, s->e[next].value);
            next++;
        }
        gb_audio_step(&ctx, passo);
        if (g_pcm_count >= g_pcm_capacity) break;
    }

    /* Metrics */
    double sum_sq = 0.0;
    int peak = 0;
    for (uint32_t i = 0; i < g_pcm_count; i++) {
        int v = (int)g_pcm[i];
        sum_sq += (double)v * (double)v;
        int a = (v < 0) ? -v : v;
        if (a > peak) peak = a;
    }
    double rms = (g_pcm_count > 0) ? sqrt(sum_sq / (double)g_pcm_count) : 0.0;

    uint32_t usado = (g_pcm_count < total_out) ? g_pcm_count : total_out - 8u;
    int ok = write_wav16_mono(path, g_pcm, usado, (uint32_t)rate);

    printf("scenario=%s\n", scenario);
    printf("pan=%d\n", gb_audio_get_pan(ctx.apu));
    printf("sample_rate_hz=%u\n", (uint32_t)rate);
    printf("oversample=%d\n", oversample);
    printf("samples=%u\n", usado);
    printf("seconds=%.3f\n", (double)usado / (double)rate);
    printf("rms=%.2f\n", rms);
    printf("peak=%d\n", peak);
    analisa_estereo(g_esq, g_dir, usado);
    analisa_espectro(g_pcm, usado, (uint32_t)rate);
    printf("wav=%s\n", path);
    printf("wav_bytes=%u\n", 44u + 2u * usado);
    fflush(stdout);

    free(g_pcm);
    free(g_esq);
    free(g_dir);
    g_pcm = NULL;
    g_esq = NULL;
    g_dir = NULL;
    gb_audio_destroy(ctx.apu);

    if (!ok) {
        fprintf(stderr, "error: failed writing %s\n", path);
        return 1;
    }
    return 0;
}

static void usage(const char* argv0) {
    fprintf(stderr,
            "usage: %s <pulse|wave|noise|mix|alias|p1|p2|p3|p4> [out.wav] [rate_hz] [oversample] [pan]\n"
            "renders 2 s of the gbrt runtime APU into 16-bit PCM mono WAV\n"
            "default: rate 44100, oversample 1 (comportamento historico), pan 0\n"
            "pan=1 liga o panorama por canal (pulso A esquerda, pulso B direita)\n",
            argv0);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }

    const char* scenario = argv[1];
    Schedule s;
    memset(&s, 0, sizeof(s));

    if (strcmp(scenario, "pulse") == 0) {
        scenario_pulse(&s);
    } else if (strcmp(scenario, "wave") == 0) {
        scenario_wave(&s);
    } else if (strcmp(scenario, "noise") == 0) {
        scenario_noise(&s);
    } else if (strcmp(scenario, "mix") == 0) {
        scenario_mix(&s);
    } else if (strcmp(scenario, "alias") == 0) {
        scenario_alias(&s);
    } else if (scenario[0] == 'p' && scenario[1] >= '1' && scenario[1] <= '4' && scenario[2] == 0) {
        scenario_canal_unico(&s, scenario[1] - '0');
    } else {
        fprintf(stderr, "error: unknown scenario '%s'\n", scenario);
        usage(argv[0]);
        return 2;
    }

    char default_path[32];
    snprintf(default_path, sizeof(default_path), "%s.wav", scenario);
    const char* path = (argc >= 3) ? argv[2] : default_path;
    int rate = (argc >= 4) ? atoi(argv[3]) : 44100;
    int os  = (argc >= 5) ? atoi(argv[4]) : 1;
    int pan = (argc >= 6) ? atoi(argv[5]) : 0;

    return run(scenario, &s, path, rate, os, pan);
}
