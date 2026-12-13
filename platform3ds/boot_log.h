/*
 * boot_log.h - linha de diagnostico gravada no cartao SD durante o boot.
 *
 * Num .cia nao existe terminal: printf() nao aparece em lugar nenhum. Se o
 * port travar ou voltar para a tela inicial sozinho, sem este arquivo nao ha
 * nenhuma evidencia de ate onde o boot chegou. Cada marco vira uma linha em
 * sdmc:/gbrt-boot.log, aberta e fechada na hora, para que a ultima linha
 * sobreviva a uma queda.
 *
 * O relogio e injetado (osGetTime no aparelho, valor falso no teste de host),
 * entao este modulo compila e e testado no PC sem devkitPro.
 */
#ifndef BOOT_LOG_H
#define BOOT_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

/* Milissegundos desde o boot; o teste passa um valor fixo. */
typedef unsigned long long (*boot_log_clock_fn)(void);

/* Abre (zerando) o arquivo de log e guarda o relogio. caminho vazio ou NULL
 * desliga o log sem quebrar o boot; sem permissao de escrita ele desiste na
 * primeira tentativa e para de tentar. */
void boot_log_configura(const char* caminho, boot_log_clock_fn relogio);

/* 1 se o arquivo esta sendo escrito, 0 se o log esta desligado ou desistiu. */
int  boot_log_aberto(void);

/* Caminho em uso ("" quando desligado). */
const char* boot_log_caminho(void);

/* Quantas linhas foram gravadas desde o ultimo boot_log_configura. */
unsigned boot_log_linhas(void);

/* --- Espelho na RAM ------------------------------------------------------
 * Num cartao protegido contra escrita (ou leitor que nao montou) o arquivo
 * nunca abre e o .cia fica sem nenhum rastro. Por isso toda linha, inclusive
 * as que nao conseguiram ir para o arquivo, fica tambem nas ultimas
 * BOOT_LOG_RAM_LINHAS posicoes de um anel na RAM, ja com o "<ms> " na frente.
 * E esse anel que a tela de baixo desenha nos primeiros segundos de boot. */
#define BOOT_LOG_RAM_LINHAS 14
#define BOOT_LOG_RAM_TEXTO  96

/* Copia ate `max` linhas, da mais velha para a mais nova, para `dst` (cada uma
 * com no maximo BOOT_LOG_RAM_TEXTO bytes). Devolve quantas copiou. */
unsigned boot_log_ram(char dst[][BOOT_LOG_RAM_TEXTO], unsigned max);

/* Grava "<ms> <mensagem>\n". Texto so em ASCII: a fonte do HUD nao tem
 * acento, e a mesma frase tambem aparece no rodape da tela de baixo. */
void boot_log(const char* formato, ...);

/* Grava qual ROM o .cia carregou, lendo o cabecalho do cartucho: titulo em
 * 0x134..0x143, tipo de MBC em 0x147 e tamanho da RAM em 0x149. E a prova de
 * que o build de Ages carrega o Zelda Nayru e o de Seasons o Zelda Din, sem
 * depender de olhar a tela. Buffer menor que o cabecalho so registra o erro. */
void boot_log_rom(const void* dados, unsigned tamanho);

/* Para de gravar (fecha o arquivo). Chamar duas vezes, ou sem nunca ter
 * configurado, e seguro. */
void boot_log_fecha(void);

/* Manda para o cartao o que esta no buffer do arquivo. Chamar uma vez por
 * segundo, do laco principal, e antes de sair.
 *
 * Por que existe: ate 11/12/2026 cada linha abria, escrevia e FECHAVA o arquivo,
 * o que custa alguns milissegundos no cartao SD. Enquanto o log so tinha marcos
 * de boot (dezenas de linhas) isso era irrelevante; com as linhas de `perf:` a
 * cada 600 quadros e as de sala a cada troca de tela, o custo caiu dentro do
 * quadro e apareceu como queda de fps. Agora o arquivo fica aberto e as linhas
 * se acumulam; as primeiras BOOT_LOG_SEMPRE linhas e uma a cada 16 continuam
 * indo na hora, para um travamento no boot nao levar o rastro junto. */
void boot_log_despeja(void);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_LOG_H */
