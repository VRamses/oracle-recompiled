/* Save de bateria (SRAM) do cartucho no cartao SD.
 *
 * Sem a libctru: o mesmo codigo compila no PC para o teste (sram_test.c) e no
 * devkitARM para o port. Os tamanhos cabem em SRAM_MAX_BYTES, que e o maior
 * cartucho de Game Boy Color com RAM (32 KB); os Zeldas Oracle tem 8 KB.
 */
#ifndef ORACLE_SRAM_H
#define ORACLE_SRAM_H

#include <stddef.h>
#include <stdint.h>

#define SRAM_MAX_BYTES (32 * 1024)
#define SRAM_SETTLE_MS 1000

typedef struct {
    char     path[256];                  /* <dir>/<nome>.sav */
    char     name[24];
    size_t   size;                       /* 0 = cartucho sem RAM: nao grava */
    uint8_t  shadow[SRAM_MAX_BYTES];     /* ultimo conteudo gravado */
    uint8_t  cand[SRAM_MAX_BYTES];       /* retrato a espera de sossegar */
    uint64_t cand_ms;
    unsigned writes;
    int      loaded;
} sram_t;

/* Tamanho da RAM externa e nome de arquivo deduzidos do cabecalho do ROM. */
size_t sram_size_from_header(const uint8_t* rom, size_t rom_size);
void   sram_name_from_header(const uint8_t* rom, size_t rom_size, char* out, size_t out_size);

/* Preenche a estrutura com o caminho do .sav. Devolve 1 se o cartucho tem RAM
 * que este backend saiba gravar. */
int sram_setup(sram_t* s, const char* dir, const uint8_t* rom, size_t rom_size);

/* Le o .sav para a RAM do jogo. Devolve 1 se leu o arquivo inteiro. */
int sram_load(sram_t* s, uint8_t* eram, size_t eram_size);

/* Grava se a RAM mudou e ficou SRAM_SETTLE_MS parada. Devolve 1 se gravou.
 * now_ms e o relogio do chamador (no 3DS, osGetTime()). */
int sram_tick(sram_t* s, const uint8_t* eram, size_t eram_size, uint64_t now_ms);

/* Grava agora, sem esperar sossegar. Usado na saida normal do app. */
int sram_flush(sram_t* s, const uint8_t* eram, size_t eram_size);

#endif /* ORACLE_SRAM_H */
