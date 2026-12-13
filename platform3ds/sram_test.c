/*
 * sram_test.c - teste de host (sem 3DS) do save de bateria no cartao SD.
 *
 * O que este teste cobre, sem aparelho:
 *   1. leitura do cabecalho: tamanho da RAM externa e nome do arquivo;
 *   2. gravar, reler e reencontrar os mesmos 8 KB (ida e volta);
 *   3. a espera de 1 s antes de gravar, que evita pegar o save do jogo
 *      no meio da escrita;
 *   4. arquivo curto e recusado, arquivo maior e aceito pelo comeco;
 *   5. cartucho sem RAM: nunca grava, nunca le, nunca quebra.
 *
 *   gcc -std=c99 -O2 -o sram_test.exe ../sram.c sram_test.c
 *   ./sram_test.exe
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sram.h"

#define DIR_TESTE "sram_tmp"

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

/* Monta um cabecalho de cartucho: titulo em 0x134 e tipo/RAM em 0x147/0x149. */
static void monta_rom(uint8_t* rom, size_t n, const char* titulo, uint8_t tipo, uint8_t ram)
{
    memset(rom, 0, n);
    if (titulo) memcpy(rom + 0x134, titulo, strlen(titulo) > 16 ? 16 : strlen(titulo));
    rom[0x147] = tipo;
    rom[0x149] = ram;
}

static void limpa(const char* nome)
{
    char caminho[256];
    snprintf(caminho, sizeof(caminho), "%s/%s", DIR_TESTE, nome);
    remove(caminho);
}

/* Cria um arquivo de tamanho arbitrario, para testar arquivo curto e maior
 * que a RAM. */
static void cria_arquivo(const char* caminho, size_t n, uint8_t valor)
{
    FILE* f = fopen(caminho, "wb");
    if (!f) return;
    for (size_t i = 0; i < n; ++i) fputc(valor, f);
    fclose(f);
}

static long tamanho_arquivo(const char* caminho)
{
    FILE* f = fopen(caminho, "rb");
    long n;
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fclose(f);
    return n;
}

int main(void)
{
    uint8_t rom[0x150];
    uint8_t eram[8 * 1024];
    uint8_t lido[8 * 1024];
    sram_t s;
    char caminho[300];

    /* --- 1. Cabecalho: tamanho e nome ---------------------------------- */
    {
        monta_rom(rom, sizeof(rom), "ZELDA NAYRU", 0x1B, 0x02);
        checa(sram_size_from_header(rom, sizeof(rom)) == 8 * 1024,
              "cabecalho Ages: cartucho 0x1B com RAM 0x02 da 8192 bytes");

        char nome[24];
        sram_name_from_header(rom, sizeof(rom), nome, sizeof(nome));
        checa(strcmp(nome, "oracle_of_ages") == 0, "cabecalho Ages: nome oracle_of_ages");

        monta_rom(rom, sizeof(rom), "ZELDA DIN", 0x1B, 0x02);
        sram_name_from_header(rom, sizeof(rom), nome, sizeof(nome));
        checa(strcmp(nome, "oracle_of_seasons") == 0,
              "cabecalho Seasons: nome oracle_of_seasons");

        monta_rom(rom, sizeof(rom), "HELLO", 0x1B, 0x02);
        sram_name_from_header(rom, sizeof(rom), nome, sizeof(nome));
        checa(strcmp(nome, "HELLO") == 0, "cabecalho desconhecido: mantem o titulo");

        monta_rom(rom, sizeof(rom), "A/B:C", 0x1B, 0x02);
        sram_name_from_header(rom, sizeof(rom), nome, sizeof(nome));
        checa(strcmp(nome, "A_B_C") == 0,
              "titulo com / e : vira A_B_C (barra e proibida no SD)");

        monta_rom(rom, sizeof(rom), "", 0x1B, 0x02);
        sram_name_from_header(rom, sizeof(rom), nome, sizeof(nome));
        checa(strcmp(nome, "rom") == 0, "titulo vazio vira rom");

        monta_rom(rom, sizeof(rom), "ZELDA NAYRU", 0x1B, 0x00);
        checa(sram_size_from_header(rom, sizeof(rom)) == 0,
              "codigo de RAM 0x00: sem RAM, tamanho 0");

        monta_rom(rom, sizeof(rom), "ZELDA NAYRU", 0x1B, 0x04);
        checa(sram_size_from_header(rom, sizeof(rom)) == 0,
              "RAM de 128 KB: recusada (acima do que este backend guarda)");

        monta_rom(rom, sizeof(rom), "ZELDA NAYRU", 0x05, 0x00);
        checa(sram_size_from_header(rom, sizeof(rom)) == 512,
              "MBC2: 512 bytes fixos");

        monta_rom(rom, sizeof(rom), "ZELDA NAYRU", 0x1B, 0x02);
        checa(sram_size_from_header(rom, 0x100) == 0,
              "ROM curto demais para ter cabecalho: tamanho 0");
        checa(sram_size_from_header(NULL, 0) == 0, "ROM nulo: tamanho 0");
    }

    /* --- 2. Gravar, reler e reencontrar -------------------------------- */
    {
        monta_rom(rom, sizeof(rom), "ZELDA NAYRU", 0x1B, 0x02);
        memset(eram, 0, sizeof(eram));
        for (size_t i = 0; i < sizeof(eram); ++i) eram[i] = (uint8_t)(i * 7 + 3);

        checa(sram_setup(&s, DIR_TESTE, rom, sizeof(rom)) == 1,
              "setup do Ages: aceita gravar");
        checa(s.size == 8 * 1024, "setup do Ages: tamanho 8192");
        snprintf(caminho, sizeof(caminho), "%s/oracle_of_ages.sav", DIR_TESTE);
        checa(strcmp(s.path, caminho) == 0, "setup do Ages: caminho sram_tmp/oracle_of_ages.sav");

        limpa("oracle_of_ages.sav");
        checa(sram_load(&s, eram, sizeof(eram)) == 0,
              "sem arquivo: load devolve 0");

        checa(sram_flush(&s, eram, sizeof(eram)) == 1, "flush grava o arquivo");
        checa(s.writes == 1, "flush conta 1 escrita");
        checa(tamanho_arquivo(caminho) == 8 * 1024, "arquivo tem exatamente 8192 bytes");

        checa(sram_flush(&s, eram, sizeof(eram)) == 0,
              "flush sem mudanca nao grava de novo");
        checa(s.writes == 1, "contador de escritas continua 1");

        sram_t s2;
        memset(lido, 0, sizeof(lido));
        checa(sram_setup(&s2, DIR_TESTE, rom, sizeof(rom)) == 1, "segundo setup");
        checa(sram_load(&s2, lido, sizeof(lido)) == 1, "load acha o arquivo");
        checa(memcmp(lido, eram, sizeof(eram)) == 0, "ida e volta: os 8192 bytes batem");
        checa(s2.loaded == 1, "load marca loaded");
        checa(memcmp(s2.shadow, lido, sizeof(lido)) == 0,
              "load deixa o espelho igual ao que leu");
        checa(sram_tick(&s2, lido, sizeof(lido), 5000) == 0,
              "RAM recem-carregada nao gera escrita");
    }

    /* --- 3. Espera de 1 s (o save do jogo ocupa varios quadros) -------- */
    {
        monta_rom(rom, sizeof(rom), "ZELDA NAYRU", 0x1B, 0x02);
        memset(eram, 0x11, sizeof(eram));
        sram_setup(&s, DIR_TESTE, rom, sizeof(rom));
        sram_flush(&s, eram, sizeof(eram));

        eram[100] = 0x99;
        checa(sram_tick(&s, eram, sizeof(eram), 1000) == 0,
              "logo apos mudar: nao grava, so guarda o retrato");
        checa(sram_tick(&s, eram, sizeof(eram), 1999) == 0,
              "999 ms depois: ainda nao grava");
        checa(sram_tick(&s, eram, sizeof(eram), 2000) == 1,
              "1000 ms depois: grava");
        checa(s.writes == 2, "contador de escritas vai a 2");

        sram_t s3;
        memset(lido, 0, sizeof(lido));
        sram_setup(&s3, DIR_TESTE, rom, sizeof(rom));
        sram_load(&s3, lido, sizeof(lido));
        checa(lido[100] == 0x99, "o byte alterado chegou ao arquivo");

        /* Mudanca no meio da contagem reinicia o relogio do sossego. */
        eram[101] = 0xAA;
        checa(sram_tick(&s, eram, sizeof(eram), 3000) == 0, "nova mudanca em t=3000: nao grava");
        checa(sram_tick(&s, eram, sizeof(eram), 3500) == 0, "t=3500: ainda nao");
        eram[102] = 0xBB;
        checa(sram_tick(&s, eram, sizeof(eram), 3800) == 0,
              "mudou de novo em t=3800: reinicia a contagem");
        checa(sram_tick(&s, eram, sizeof(eram), 4700) == 0,
              "t=4700 (900 ms depois da ultima mudanca): nao grava");
        checa(sram_tick(&s, eram, sizeof(eram), 4800) == 1,
              "t=4800 (1000 ms de sossego): grava");

        /* flush nao espera sossego. */
        eram[103] = 0xCC;
        checa(sram_flush(&s, eram, sizeof(eram)) == 1, "flush grava na hora, sem esperar");
        checa(sram_flush(&s, eram, sizeof(eram)) == 0, "flush repetido sem mudanca nao grava");
    }

    /* --- 4. Arquivo curto e arquivo maior ----------------------------- */
    {
        monta_rom(rom, sizeof(rom), "ZELDA DIN", 0x1B, 0x02);
        sram_setup(&s, DIR_TESTE, rom, sizeof(rom));
        snprintf(caminho, sizeof(caminho), "%s/oracle_of_seasons.sav", DIR_TESTE);

        memset(eram, 0x5A, sizeof(eram));
        cria_arquivo(caminho, 100, 0x77);
        checa(sram_load(&s, eram, sizeof(eram)) == 0,
              "arquivo curto (100 bytes): load recusa");
        checa(eram[0] == 0x5A && eram[99] == 0x5A,
              "arquivo curto: RAM do jogo ficou intacta");

        cria_arquivo(caminho, 9000, 0x42);
        checa(sram_load(&s, eram, sizeof(eram)) == 1, "arquivo maior: load aceita");
        checa(eram[0] == 0x42 && eram[8191] == 0x42,
              "arquivo maior: os 8192 bytes do comeco vieram");
        checa(eram[8192 - 1] == 0x42, "arquivo maior: ultimo byte da RAM veio");
    }

    /* --- 5. Cartucho sem RAM ------------------------------------------ */
    {
        monta_rom(rom, sizeof(rom), "SEM RAM", 0x1B, 0x00);
        memset(eram, 0x33, sizeof(eram));
        checa(sram_setup(&s, DIR_TESTE, rom, sizeof(rom)) == 0,
              "cartucho sem RAM: setup devolve 0");
        checa(s.size == 0, "cartucho sem RAM: tamanho 0");
        checa(sram_load(&s, eram, sizeof(eram)) == 0, "sem RAM: load devolve 0");
        checa(sram_tick(&s, eram, sizeof(eram), 9000) == 0, "sem RAM: tick nao grava");
        checa(sram_flush(&s, eram, sizeof(eram)) == 0, "sem RAM: flush nao grava");
        checa(eram[0] == 0x33, "sem RAM: RAM intocada");

        /* Nulo e tamanho pequeno: nenhum caminho pode estourar. */
        checa(sram_load(NULL, eram, sizeof(eram)) == 0, "load com estrutura nula: 0");
        checa(sram_tick(&s, NULL, 0, 0) == 0, "tick com RAM nula: 0");
        checa(sram_flush(&s, eram, 16) == 0, "flush com RAM menor que o cartucho: 0");
    }

    printf("\n%s (%d falha%s)\n", falhas ? "FALHOU" : "TUDO PASSOU",
           falhas, falhas == 1 ? "" : "s");
    return falhas ? 1 : 0;
}
