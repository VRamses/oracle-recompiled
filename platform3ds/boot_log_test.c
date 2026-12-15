/*
 * boot_log_test.c - teste de host do log de boot (sem devkitPro, sem 3DS).
 *
 * O que ele prova: o formato das linhas ("<ms> <texto>\n"), o corte de uma
 * mensagem comprida, o teto de linhas, a leitura do cabecalho do cartucho
 * (boot_log_rom: titulo, MBC, tamanho da RAM, buffer curto e buffer nulo), e
 * que caminho invalido, caminho vazio, relogio NULL e fechar duas vezes nao
 * quebram o boot.
 *
 * Uso: build-host-tests.sh compila e roda a partir de platform3ds/.
 */
#include "boot_log.h"

#include <stdio.h>
#include <string.h>

static int g_falhas = 0;
static int g_asserts = 0;

static void conf(int condicao, const char* o_que)
{
    ++g_asserts;
    if (!condicao) {
        printf("FALHOU: %s\n", o_que);
        ++g_falhas;
    }
}

static unsigned long long relogio_1234(void) { return 1234ULL; }

/* Le o arquivo inteiro. Devolve 0 se nao conseguir abrir. */
static int le_arquivo(const char* caminho, char* buf, size_t n)
{
    FILE* f = fopen(caminho, "rb");
    if (!f) return 0;
    size_t lido = fread(buf, 1, n - 1, f);
    fclose(f);
    buf[lido] = '\0';
    return 1;
}

static int conta_linhas(const char* buf)
{
    int n = 0;
    for (const char* p = buf; *p; ++p)
        if (*p == '\n') ++n;
    return n;
}

int main(void)
{
    const char* arq1 = "boot_log_teste_1.log";
    const char* arq2 = "boot_log_teste_2.log";
    char buf[16384];   /* cabe o arquivo do teste de teto (400 linhas) */

    /* --- 1. formato das linhas --------------------------------------- */
    remove(arq1);
    boot_log_configura(arq1, relogio_1234);
    conf(boot_log_aberto() == 1, "log abre num caminho valido");
    conf(strcmp(boot_log_caminho(), arq1) == 0, "caminho guardado");
    conf(boot_log_linhas() == 0, "contador comeca em zero");

    boot_log("boot: inicio");
    boot_log("ndsp %s em %d Hz", "ok", 32768);
    conf(boot_log_linhas() == 2, "duas linhas contadas");

    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "arquivo existe depois de gravar");
    conf(strstr(buf, "1234 boot: inicio\n") == buf,
         "primeira linha comeca com o relogio e o texto");
    conf(strstr(buf, "\n1234 ndsp ok em 32768 Hz\n") != NULL,
         "segunda linha formatada e terminada em quebra de linha");

    /* --- 2. mensagem comprida e cortada sem estourar ------------------ */
    char comprida[600];
    for (int i = 0; i < 599; ++i) comprida[i] = 'A' + (i % 26);
    comprida[599] = '\0';
    boot_log("%s", comprida);
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "releitura apos linha comprida");
    {
        const char* ultima = strrchr(buf, '\n');
        conf(ultima != NULL, "linha comprida terminou em quebra de linha");
        int tam = 0;
        const char* p = ultima;
        while (p > buf && p[-1] != '\n') { --p; ++tam; }
        conf(tam <= 5 + 200, "linha comprida cortada em no maximo 200 bytes de texto");
        conf(conta_linhas(buf) == 3, "a mensagem comprida virou uma linha so");
    }

    /* --- 3. caminho invalido, vazio e NULL nao quebram ----------------- */
    boot_log_configura("Z:/pasta/que/nao/existe/boot.log", relogio_1234);
    conf(boot_log_aberto() == 0, "caminho invalido deixa o log desligado");
    boot_log("nao deve aparecer");
    conf(boot_log_linhas() == 0, "nada e contado quando o log esta desligado");

    boot_log_configura("", relogio_1234);
    conf(boot_log_aberto() == 0, "caminho vazio desliga o log");
    conf(boot_log_caminho()[0] == '\0', "caminho vazio limpa o nome guardado");

    boot_log_configura(NULL, NULL);
    conf(boot_log_aberto() == 0, "caminho NULL desliga o log");
    boot_log("tambem nao aparece");
    boot_log_fecha();
    boot_log_fecha();
    conf(boot_log_aberto() == 0, "fechar duas vezes e seguro");

    /* --- 4. reconfigurar zera o arquivo e o contador ------------------- */
    remove(arq2);
    boot_log_configura(arq2, relogio_1234);
    boot_log("primeira da segunda sessao");
    conf(boot_log_linhas() == 1, "contador reiniciado na nova sessao");
    boot_log_configura(arq2, relogio_1234);
    conf(boot_log_linhas() == 0, "reconfigurar no mesmo caminho zera o contador");
    conf(le_arquivo(arq2, buf, sizeof(buf)) == 1, "arquivo recriado");
    conf(buf[0] == '\0', "arquivo recriado vazio (modo escrita, nao anexo)");

    /* --- 5. relogio NULL imprime 0 ------------------------------------ */
    boot_log_configura(arq1, NULL);
    boot_log("sem relogio");
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "leitura sem relogio");
    conf(strcmp(buf, "0 sem relogio\n") == 0, "sem relogio o campo de ms e 0");

    /* --- 6. teto de linhas -------------------------------------------- */
    remove(arq2);
    boot_log_configura(arq2, relogio_1234);
    for (int i = 0; i < 450; ++i) boot_log("linha %d", i);
    conf(boot_log_linhas() == 400, "teto de 400 linhas respeitado");
    /* 1.5.8: o cartao so recebe as linhas do boot enquanto o jogo roda; o resto
     * fica no buffer do stdio ate o fechamento (ou o L+R, que chama
     * boot_log_despeja). Ver o comentario do topo de boot_log.c. */
    conf(le_arquivo(arq2, buf, sizeof(buf)) == 1, "arquivo do teto existe");
    conf(conta_linhas(buf) == 40, "no meio do jogo o cartao tem so as 40 do boot");
    boot_log_despeja();
    conf(le_arquivo(arq2, buf, sizeof(buf)) == 1, "leitura depois do despejo");
    conf(conta_linhas(buf) == 400, "o despejo do L+R leva as 400 linhas");
    boot_log_fecha();
    conf(le_arquivo(arq2, buf, sizeof(buf)) == 1, "arquivo do teto depois de fechar");
    conf(conta_linhas(buf) == 400, "arquivo do teto tem exatamente 400 linhas");

    /* --- 7. cabecalho do cartucho (boot_log_rom) ----------------------- */
    /* Buffer do tamanho de um ROM real, com o cabecalho preenchido como nos dois
     * Zeldas: titulo ASCII de 11 letras, codigo do jogo em 0x13F ("AZ8E" no
     * Ages), flag CGB 0xC0 em 0x143, MBC5+RAM+BATTERY (0x1B) e RAM de 8 KB. */
    static unsigned char rom[1048576];
    memset(rom, 0, sizeof(rom));
    memcpy(rom + 0x134, "ZELDA NAYRUAZ8E", 15);
    rom[0x143] = 0xC0;
    rom[0x147] = 0x1B;
    rom[0x149] = 0x02;

    remove(arq1);
    boot_log_configura(arq1, relogio_1234);
    boot_log_rom(rom, (unsigned)sizeof(rom));
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "log do cabecalho gravado");
    conf(strstr(buf, "rom: \"ZELDA NAYRU\" [AZ8E] (0x143=c0 0x147=1b 0x149=02, 1024 KB)\n") != NULL,
         "titulo de 11 letras, codigo do jogo, MBC e tamanho da RAM no log");

    /* Cartucho sem a flag CGB: ai o campo de titulo tem os 16 bytes inteiros e
     * nao existe codigo de jogo separado. */
    rom[0x143] = 0x00;
    boot_log_rom(rom, (unsigned)sizeof(rom));
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "releitura sem flag CGB");
    conf(strstr(buf, "rom: \"ZELDA NAYRUAZ8E\" (0x143=00 0x147=1b 0x149=02, 1024 KB)\n") != NULL,
         "sem CGB o titulo usa os 16 bytes e nao sai codigo de jogo");

    /* Titulo menor que os 11 bytes e preenchido com 0x00: o resto vira espaco
     * e o espaco do fim sai, para a linha nao terminar em branco. */
    memset(rom + 0x134, 0, 16);
    memcpy(rom + 0x134, "ZELDA DIN", 9);
    memcpy(rom + 0x13F, "AZ7E", 4);
    rom[0x143] = 0xC0;
    boot_log_rom(rom, (unsigned)sizeof(rom));
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "releitura com o segundo titulo");
    conf(strstr(buf, "rom: \"ZELDA DIN\" [AZ7E] (0x143=c0 0x147=1b 0x149=02, 1024 KB)\n") != NULL,
         "titulo curto sai sem espaco no fim");

    /* Byte alto dentro do titulo vira espaco, nao quebra o arquivo. */
    rom[0x13D] = 0xFF;
    boot_log_rom(rom, (unsigned)sizeof(rom));
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "releitura com byte alto");
    conf(strstr(buf, "rom: \"ZELDA DI") != NULL,
         "byte nao imprimivel no titulo nao vira lixo");

    boot_log_rom(rom, 0x100);
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "releitura do cabecalho curto");
    conf(strstr(buf, "rom: cabecalho curto (256 bytes)\n") != NULL,
         "buffer menor que o cabecalho e recusado com o tamanho");

    boot_log_rom(NULL, 1048576u);
    conf(le_arquivo(arq1, buf, sizeof(buf)) == 1, "releitura do buffer nulo");
    conf(strstr(buf, "rom: buffer nulo\n") != NULL, "buffer nulo e recusado");

    /* --- 8. espelho na RAM (e o que a tela de baixo desenha) ----------- */
    static char ram[BOOT_LOG_RAM_LINHAS][BOOT_LOG_RAM_TEXTO];

    remove(arq1);
    boot_log_configura(arq1, relogio_1234);
    conf(boot_log_ram(ram, BOOT_LOG_RAM_LINHAS) == 0, "anel comeca vazio");
    boot_log("marco um");
    boot_log("marco dois");
    boot_log("marco tres");
    conf(boot_log_ram(ram, BOOT_LOG_RAM_LINHAS) == 3, "anel devolve as tres linhas");
    conf(strcmp(ram[0], "1234 marco um") == 0, "primeira linha do anel na ordem do log");
    conf(strcmp(ram[2], "1234 marco tres") == 0, "ultima linha do anel e a mais nova");

    /* Pedir menos que o disponivel entrega as mais novas, nao as mais velhas. */
    conf(boot_log_ram(ram, 1) == 1, "pedido de uma linha");
    conf(strcmp(ram[0], "1234 marco tres") == 0, "a linha pedida e a mais nova");

    /* O ponto do espelho: caminho invalido continua aparecendo na tela. */
    boot_log_configura("Z:/pasta/que/nao/existe/boot.log", relogio_1234);
    conf(boot_log_aberto() == 0, "cartao sem escrita para o teste do anel");
    boot_log("preso antes do gfx");
    boot_log("preso no ndsp");
    conf(boot_log_ram(ram, BOOT_LOG_RAM_LINHAS) == 2,
         "sem arquivo no cartao o anel guarda as duas linhas");
    conf(strstr(ram[1], "preso no ndsp") != NULL,
         "a ultima linha sem cartao e a que a tela mostra em amarelo");

    /* Estouro do anel: entram as mais novas que cabem, na ordem. */
    boot_log_configura(arq2, relogio_1234);
    for (int i = 0; i < 40; ++i) boot_log("linha %d", i);
    conf(boot_log_ram(ram, BOOT_LOG_RAM_LINHAS) == BOOT_LOG_RAM_LINHAS,
         "anel cheio devolve o proprio tamanho");
    {
        char alvo[32];
        snprintf(alvo, sizeof(alvo), "%d", 40 - BOOT_LOG_RAM_LINHAS);
        conf(strstr(ram[0], alvo) != NULL, "anel comeca na mais velha que sobrou");
        conf(strstr(ram[BOOT_LOG_RAM_LINHAS - 1], "linha 39") != NULL,
             "anel termina na mais nova");
    }
    conf(boot_log_ram(ram, 0) == 0, "pedido de zero linhas devolve zero");
    conf(boot_log_ram(NULL, 4) == 0, "destino nulo nao quebra");

    /* Reconfigurar zera o anel junto com o contador. */
    boot_log_configura(arq2, relogio_1234);
    conf(boot_log_ram(ram, BOOT_LOG_RAM_LINHAS) == 0, "reconfigurar zera o anel");

    boot_log_fecha();
    remove(arq1);
    remove(arq2);

    printf("%d asserts, %d falhas\n", g_asserts, g_falhas);
    if (g_falhas) {
        printf("RESULTADO: falhou\n");
        return 1;
    }
    printf("RESULTADO: boot_log ok\n");
    return 0;
}
