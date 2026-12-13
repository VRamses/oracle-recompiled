/*
 * inv_test.c - teste de host (sem 3DS, sem ROM) da leitura e da escrita do
 * inventario do menu START.
 *
 * Fabrica um GBContext com o WRAM que o jogo teria e prova:
 *   1. o endereco de wInventoryStorage e dos itens A/B em cada jogo;
 *   2. que lixo de boot (byte fora da faixa de id, ou inventario todo zero)
 *      nao vira inventario valido;
 *   3. que a escrita grava exatamente o byte do id, no slot certo;
 *   4. que id fora da faixa, slot fora de 0-15 e contexto nulo nao escrevem;
 *   5. que wObtainedTreasureFlags (logo depois do inventario) nao e tocado.
 *
 * O que ele NAO prova: que o jogo de verdade le esses enderecos, nem que a
 * troca aparece no botao do jogador. Isso e print no aparelho.
 *
 *   gcc -std=c99 -O2 -o inv_test_ages.exe inv_test.c oracle_state.c
 *   gcc -std=c99 -O2 -DORACLE_GAME_SEASONS=1 -o inv_test_seasons.exe ...
 */

#include <stdio.h>
#include <string.h>

#include "gbrt.h"
#include "oracle_state.h"

#if defined(ORACLE_GAME_SEASONS)
#define A_INV      0xC682
#define A_ITEM_A   0xC681
#define A_ITEM_B   0xC680
#define A_FLAGS    0xC692   /* wObtainedTreasureFlags */
#define NOME_JOGO  "SEASONS"
#else
#define A_INV      0xC68A
#define A_ITEM_A   0xC689
#define A_ITEM_B   0xC688
#define A_FLAGS    0xC69A
#define NOME_JOGO  "AGES"
#endif

#define WRAM_SIZE 0x8000
#define OFF(a)    ((a) - 0xC000)

static int falhas = 0;

static void checa(int ok, const char* o_que)
{
    printf("%s  %s\n", ok ? "PASS" : "FALHA", o_que);
    if (!ok) ++falhas;
}

static void w8(unsigned char* wram, unsigned addr, unsigned v)
{
    wram[OFF(addr)] = (unsigned char)v;
}

static unsigned r8(const unsigned char* wram, unsigned addr)
{
    return wram[OFF(addr)];
}

int main(void)
{
    static unsigned char wram[WRAM_SIZE];
    GBContext ctx;
    uint8_t slots[16];
    int a = -1, b = -1;

    printf("== %s ==\n", NOME_JOGO);
    memset(&ctx, 0, sizeof(ctx));

    /* --- 1. Inventario valido ------------------------------------------ */
    memset(wram, 0, sizeof(wram));
    for (int i = 0; i < 16; ++i) w8(wram, A_INV + i, i == 0 ? 0x05 : i + 1);
    w8(wram, A_ITEM_A, 0x05);
    w8(wram, A_ITEM_B, 0x20);
    for (int i = 0; i < 16; ++i) w8(wram, A_FLAGS + i, 0xAA);
    ctx.wram = wram;

    checa(oracle_read_inventory(&ctx, slots, &a, &b) == 1,
          "leu o inventario");
    checa(slots[0] == 0x05 && slots[15] == 16, "os 16 slots vieram na ordem");
    checa(a == 0x05, "wInventoryA lido");
    checa(b == 0x20, "wInventoryB lido");

    /* --- 2. Lixo de boot ------------------------------------------------ */
    memset(wram, 0, sizeof(wram));
    checa(oracle_read_inventory(&ctx, slots, &a, &b) == 0,
          "inventario todo zero nao conta como lido");
    memset(wram, 0, sizeof(wram));
    w8(wram, A_INV, 0x05);
    w8(wram, A_INV + 9, 0x99);          /* 0x99 nao e id de tesouro */
    checa(oracle_read_inventory(&ctx, slots, &a, &b) == 0,
          "id fora da faixa no meio dos slots derruba a leitura");
    memset(wram, 0, sizeof(wram));
    for (int i = 0; i < 16; ++i) w8(wram, A_INV + i, 0x67);   /* id maximo */
    checa(oracle_read_inventory(&ctx, slots, &a, &b) == 1,
          "id maximo 0x67 e aceito como valido");

    /* --- 3. Escrita no slot -------------------------------------------- */
    memset(wram, 0, sizeof(wram));
    checa(oracle_write_item_slot(&ctx, 7, 0x15) == 1, "escreveu no slot 7");
    checa(r8(wram, A_INV + 7) == 0x15, "o byte foi para o slot 7");
    checa(r8(wram, A_INV + 6) == 0 && r8(wram, A_INV + 8) == 0,
          "os slots vizinhos continuam intactos");
    checa(oracle_write_item_slot(&ctx, 0, 0) == 1, "id 0 (vazio) e aceito");
    checa(r8(wram, A_INV) == 0, "id 0 grava zero no slot 0");

    /* --- 4. Guardas da escrita ----------------------------------------- */
    checa(oracle_write_item_slot(&ctx, 16, 5) == 0, "slot 16 nao escreve");
    checa(oracle_write_item_slot(&ctx, -1, 5) == 0, "slot negativo nao escreve");
    checa(oracle_write_item_slot(&ctx, 3, 0x68) == 0,
          "id 0x68 (acima do maximo) nao escreve");
    checa(oracle_write_item_slot(&ctx, 3, -1) == 0, "id negativo nao escreve");
    checa(oracle_write_item_slot(NULL, 3, 5) == 0, "contexto nulo nao escreve");
    checa(oracle_write_item_a(&ctx, 0x20) == 1 &&
          r8(wram, A_ITEM_A) == 0x20, "A recebeu 0x20");
    checa(oracle_write_item_b(&ctx, 0x0A) == 1 &&
          r8(wram, A_ITEM_B) == 0x0A, "B recebeu 0x0A");
    checa(oracle_write_item_a(&ctx, 0x99) == 0 &&
          r8(wram, A_ITEM_A) == 0x20, "A nao aceita id fora da faixa");
    checa(oracle_write_item_b(NULL, 3) == 0, "B com contexto nulo nao escreve");

    /* --- 5. Flags de posse intocadas ----------------------------------- */
    memset(wram, 0, sizeof(wram));
    for (int i = 0; i < 16; ++i) w8(wram, A_INV + i, i + 1);
    for (int i = 0; i < 16; ++i) w8(wram, A_FLAGS + i, 0xAA);
    oracle_write_item_slot(&ctx, 0, 0x30);
    oracle_write_item_a(&ctx, 0x30);
    oracle_write_item_b(&ctx, 0x30);
    {
        int intactas = 1;
        for (int i = 0; i < 16; ++i)
            if (r8(wram, A_FLAGS + i) != 0xAA) intactas = 0;
        checa(intactas, "wObtainedTreasureFlags nao foi tocado pela escrita");
    }

    printf("\n%s (%d falha%s)\n", falhas ? "FALHOU" : "TUDO PASSOU",
           falhas, falhas == 1 ? "" : "s");
    return falhas ? 1 : 0;
}
