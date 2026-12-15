/*
 * boot_log.c - implementacao do log de boot (ver boot_log.h).
 *
 * Abrir e fechar o arquivo a cada linha custa alguns milissegundos no cartao SD.
 * Este modulo comecou so com marcos de boot (dezenas de chamadas), mas passou a
 * receber tambem a linha `perf:` a cada 600 quadros e a linha de sala a cada
 * troca de tela; nesse ritmo o custo entrou no quadro e virou queda de fps.
 * Agora o arquivo abre uma vez e fica aberto, com buffer do proprio stdio, e o
 * laco principal manda o buffer para o cartao de 30 em 30 segundos
 * (boot_log_despeja), que e o unico custo de cartao que sobra no meio do jogo.
 * As primeiras BOOT_LOG_SEMPRE linhas vao na hora, para o boot continuar provando
 * o que faz mesmo se o port travar logo depois.
 */
#include "boot_log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define BOOT_LOG_LINHAS_MAX 400   /* teto de linhas por sessao */
#define BOOT_LOG_TEXTO_MAX  200   /* bytes por mensagem, com o terminador */
#define BOOT_LOG_SEMPRE     40    /* primeiras linhas vao ao cartao na hora */
/* Depois do boot quem manda no cartao e o despejo periodico do laco principal
 * (30 s, ver hud_tick). Este lote so existe para o caso de uma sessao longa sem
 * despejo nenhum: 128 linhas dao uns 70 s no ritmo do port, entao na pratica ele
 * nao dispara no meio do jogo. Com 16 linhas, como era, ele disparava a cada 9 s
 * e cada despejo custa 6 a 16 ms, que derrubam um VBlank inteiro. */
#define BOOT_LOG_LOTE       128   /* e depois uma a cada tantas linhas */

static char              g_caminho[192] = "";
static boot_log_clock_fn g_relogio      = NULL;
static FILE*             g_arquivo      = NULL; /* aberto ate boot_log_fecha */
static int               g_aberto       = 0;   /* arquivo aceitou escrita */
static int               g_desistiu     = 0;   /* falhou: nao tenta de novo */
static unsigned          g_linhas       = 0;

/* Anel na RAM com as ultimas linhas, escritas com ou sem arquivo no cartao. */
static char     g_ram[BOOT_LOG_RAM_LINHAS][BOOT_LOG_RAM_TEXTO];
static unsigned g_ram_total = 0;   /* linhas que entraram desde o boot */

void boot_log_configura(const char* caminho, boot_log_clock_fn relogio)
{
    boot_log_fecha();
    g_relogio  = relogio;
    g_desistiu = 0;
    g_linhas   = 0;
    g_ram_total = 0;
    memset(g_ram, 0, sizeof(g_ram));
    g_caminho[0] = '\0';

    if (!caminho || !*caminho) return;

    snprintf(g_caminho, sizeof(g_caminho), "%s", caminho);

    /* Zera o arquivo agora: assim um cartao sem permissao de escrita (protecao
     * contra gravacao, ou pasta inexistente) aparece na primeira tentativa e o
     * boot segue sem gastar tempo em cada marco depois disso. */
    FILE* f = fopen(g_caminho, "wb");
    if (!f) {
        g_desistiu = 1;
        return;
    }
    fclose(f);
    g_aberto = 1;
}

int boot_log_aberto(void)
{
    return g_aberto;
}

const char* boot_log_caminho(void)
{
    return g_caminho;
}

unsigned boot_log_linhas(void)
{
    return g_linhas;
}

void boot_log(const char* formato, ...)
{
    if (!formato) return;

    /* Formata e guarda na RAM antes de tentar o cartao: o painel da tela de
     * baixo tem que mostrar a linha mesmo quando o arquivo nao abre. */
    char texto[BOOT_LOG_TEXTO_MAX];
    va_list ap;
    va_start(ap, formato);
    vsnprintf(texto, sizeof(texto), formato, ap);
    va_end(ap);

    const unsigned long long ms = g_relogio ? g_relogio() : 0ULL;

    snprintf(g_ram[g_ram_total % BOOT_LOG_RAM_LINHAS], BOOT_LOG_RAM_TEXTO,
             "%llu %s", ms, texto);
    ++g_ram_total;

    if (!g_aberto || g_desistiu || !g_caminho[0]) return;
    if (g_linhas >= BOOT_LOG_LINHAS_MAX) return;

    if (!g_arquivo) {
        g_arquivo = fopen(g_caminho, "ab");
        if (!g_arquivo) {
            g_desistiu = 1;
            g_aberto   = 0;
            return;
        }
        setvbuf(g_arquivo, NULL, _IOFBF, 8192);
    }
    if (fprintf(g_arquivo, "%llu %s\n", ms, texto) <= 0) {
        g_desistiu = 1;
        boot_log_fecha();
        return;
    }
    ++g_linhas;

    /* No boot, e de vez em quando depois: escreve agora, para o cartao nao
     * ficar uma eternidade atras do que ja aconteceu. */
    if (g_linhas <= BOOT_LOG_SEMPRE || (g_linhas % BOOT_LOG_LOTE) == 0) {
        boot_log_despeja();
    }
}

void boot_log_despeja(void)
{
    if (!g_arquivo) return;
    if (fflush(g_arquivo) != 0) {
        g_desistiu = 1;
        boot_log_fecha();
    }
}

unsigned boot_log_ram(char dst[][BOOT_LOG_RAM_TEXTO], unsigned max)
{
    unsigned total, quantas, primeira, i;

    if (!dst || max == 0 || g_ram_total == 0) return 0;

    total = (g_ram_total < BOOT_LOG_RAM_LINHAS) ? g_ram_total : BOOT_LOG_RAM_LINHAS;
    quantas = (max < total) ? max : total;
    /* Pede as mais novas: anda para tras no anel e copia na ordem do log. */
    primeira = (g_ram_total - quantas) % BOOT_LOG_RAM_LINHAS;
    for (i = 0; i < quantas; ++i) {
        const unsigned idx = (primeira + i) % BOOT_LOG_RAM_LINHAS;
        snprintf(dst[i], BOOT_LOG_RAM_TEXTO, "%s", g_ram[idx]);
    }
    return quantas;
}

void boot_log_rom(const void* dados, unsigned tamanho)
{
    /* O cabecalho do cartucho vai ate 0x14F; abaixo disso nao ha o que ler. */
    if (!dados) {
        boot_log("rom: buffer nulo");
        return;
    }
    if (tamanho < 0x150u) {
        boot_log("rom: cabecalho curto (%u bytes)", tamanho);
        return;
    }

    const unsigned char* r = (const unsigned char*)dados;
    /* Regra do CGB: quando 0x143 tem o bit 7 ligado (0x80 ou 0xC0), aquele byte e a
     * flag de cor e o campo de titulo termina em 0x13E, com 11 letras. Os quatro
     * bytes seguintes (0x13F a 0x142) sao o codigo do jogo, "AZ8E" no Ages e "AZ7E"
     * no Seasons, que nao e titulo. Sem essa separacao o painel imprimia
     * "ZELDA NAYRUAZ8E". Cartucho sem a flag continua com 16 bytes de titulo. */
    const int cgb = (r[0x143] & 0x80u) != 0;
    const int letras = cgb ? 11 : 16;
    char titulo[17];
    for (int i = 0; i < 16; ++i) {
        const unsigned char c = r[0x134 + i];
        /* Fora de ASCII imprimivel vira espaco: o titulo e preenchido com 0x00
         * e alguns cartuchos usam byte alto. */
        titulo[i] = (c >= 0x20 && c < 0x7F) ? (char)c : ' ';
    }
    titulo[letras] = '\0';
    for (int i = letras - 1; i >= 0 && titulo[i] == ' '; --i) titulo[i] = '\0';

    char codigo[5];
    for (int i = 0; i < 4; ++i) {
        const unsigned char c = r[0x13F + i];
        codigo[i] = (c >= 0x20 && c < 0x7F) ? (char)c : ' ';
    }
    codigo[4] = '\0';
    for (int i = 3; i >= 0 && codigo[i] == ' '; --i) codigo[i] = '\0';

    if (cgb && codigo[0]) {
        boot_log("rom: \"%s\" [%s] (0x143=%02x 0x147=%02x 0x149=%02x, %u KB)",
                 titulo, codigo, (unsigned)r[0x143], (unsigned)r[0x147],
                 (unsigned)r[0x149], tamanho / 1024u);
    } else {
        boot_log("rom: \"%s\" (0x143=%02x 0x147=%02x 0x149=%02x, %u KB)",
                 titulo, (unsigned)r[0x143], (unsigned)r[0x147],
                 (unsigned)r[0x149], tamanho / 1024u);
    }
}

void boot_log_fecha(void)
{
    if (g_arquivo) {
        fflush(g_arquivo);
        fclose(g_arquivo);
        g_arquivo = NULL;
    }
    g_aberto = 0;
}
