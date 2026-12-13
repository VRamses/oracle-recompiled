/* Save de bateria (SRAM) do cartucho, no cartao SD do 3DS.
 *
 * Os dois Zeldas Oracle usam MBC5 com RAM de 8 KB e bateria (tipo de cartucho
 * 0x1B no cabecalho do ROM). O jogo so escreve nessa RAM quando o jogador
 * salva no menu dele. Para o progresso sobreviver a duas coisas precisam
 * existir no backend:
 *
 * 1) carregar o .sav depois de o ROM ser montado. O runtime tenta ler no
 *    gb_context_load_rom(), mas nessa hora os callbacks do backend ainda nao
 *    existem, porque o main gerado chama oracle_*_init() antes de
 *    gb_platform_init(). Por isso o backend chama sram_load() de novo em
 *    gb_platform_register_context();
 * 2) gravar o .sav durante o jogo, nao so ao fechar. Desligar o aparelho ou
 *    fechar pelo HOME nao passa pelo fim do main, entao sram_tick() grava
 *    assim que a RAM fica SRAM_SETTLE_MS sem mudar, e sram_flush() grava na
 *    saida normal.
 *
 * O nome do arquivo e fixo por jogo ("oracle_of_ages.sav" /
 * "oracle_of_seasons.sav") em vez do titulo do cabecalho, que vem com bytes
 * de controle e espaco no meio ("ZELDA NAYRU" + 0xC0 + "AZ8E").
 *
 * Este arquivo nao inclui nada da libctru: o teste dele roda no PC.
 */
#include "sram.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define sram_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define sram_mkdir(p) mkdir((p), 0777)
#endif

/* "sdmc:" e o dispositivo, nao uma pasta; todo o resto do caminho se cria. */
static void sram_make_dirs(const char* caminho)
{
    char tmp[256];
    size_t i;

    if (!caminho) return;
    snprintf(tmp, sizeof(tmp), "%s", caminho);
    for (i = 1; tmp[i]; ++i) {
        if (tmp[i] != '/') continue;
        tmp[i] = 0;
        if (tmp[i - 1] != ':') sram_mkdir(tmp);
        tmp[i] = '/';
    }
}

/* Tamanho da RAM externa segundo o cabecalho do cartucho. Zero quer dizer
 * "sem RAM" ou "maior do que este backend guarda", e nos dois casos nao ha
 * save: e melhor nao gravar nada do que gravar um arquivo de tamanho errado. */
size_t sram_size_from_header(const uint8_t* rom, size_t rom_size)
{
    uint8_t tipo, codigo;
    size_t bytes;

    if (!rom || rom_size <= 0x149) return 0;

    tipo   = rom[0x147];
    codigo = rom[0x149];

    /* MBC2 tem 512 x 4 bits fixos no proprio chip. */
    if (tipo == 0x05 || tipo == 0x06) return 512;

    switch (codigo) {
        case 0x01: bytes = 2 * 1024;  break;
        case 0x02: bytes = 8 * 1024;  break;
        case 0x03: bytes = 32 * 1024; break;
        case 0x04: bytes = 128 * 1024; break;
        case 0x05: bytes = 64 * 1024; break;
        default:   return 0;
    }
    return bytes <= SRAM_MAX_BYTES ? bytes : 0;
}

static int sram_prefixo(const char* s, const char* prefixo)
{
    while (*prefixo) {
        if (*s++ != *prefixo++) return 0;
    }
    return 1;
}

/* Nome do arquivo: versao limpa do titulo do cabecalho, e dois nomes fixos
 * para os jogos deste port, para o arquivo no SD ter nome que se reconhece. */
void sram_name_from_header(const uint8_t* rom, size_t rom_size, char* out, size_t out_size)
{
    char titulo[17];
    size_t i, n = 0;

    if (!out || out_size == 0) return;
    out[0] = 0;

    memset(titulo, 0, sizeof(titulo));
    if (rom && rom_size >= 0x144) memcpy(titulo, rom + 0x134, 16);
    for (i = 0; i < 16; ++i) {
        unsigned char c = (unsigned char)titulo[i];
        if (c < 0x20 || c > 0x7E) titulo[i] = 0;
    }

    if (sram_prefixo(titulo, "ZELDA NAYRU")) {
        snprintf(out, out_size, "oracle_of_ages");
        return;
    }
    if (sram_prefixo(titulo, "ZELDA DIN")) {
        snprintf(out, out_size, "oracle_of_seasons");
        return;
    }

    /* Sem titulo conhecido: tudo que nao for letra, numero, ponto ou hifen
     * vira "_", para o nome nunca sair com ":" ou "/" (ilegal no SD). */
    for (i = 0; titulo[i] && n + 1 < out_size; ++i) {
        unsigned char c = (unsigned char)titulo[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '-') {
            out[n++] = (char)c;
        } else if (c == ' ') {
            out[n++] = '_';
        } else {
            out[n++] = '_';
        }
    }
    out[n] = 0;
    if (n == 0) snprintf(out, out_size, "rom");
}

int sram_setup(sram_t* s, const char* dir, const uint8_t* rom, size_t rom_size)
{
    if (!s) return 0;
    memset(s, 0, sizeof(*s));

    s->size = sram_size_from_header(rom, rom_size);
    sram_name_from_header(rom, rom_size, s->name, sizeof(s->name));
    snprintf(s->path, sizeof(s->path), "%s/%s.sav",
             (dir && *dir) ? dir : ".", s->name);
    return s->size > 0;
}

static int sram_write(sram_t* s, const uint8_t* dados)
{
    FILE* f;
    size_t posto;

    sram_make_dirs(s->path);
    f = fopen(s->path, "wb");
    if (!f) return 0;
    posto = fwrite(dados, 1, s->size, f);
    fclose(f);
    if (posto != s->size) return 0;

    ++s->writes;
    return 1;
}

int sram_load(sram_t* s, uint8_t* eram, size_t eram_size)
{
    FILE* f;
    size_t lido;

    if (!s || !eram || !s->size || eram_size < s->size) return 0;

    f = fopen(s->path, "rb");
    if (!f) return 0;

    /* Le direto no buffer candidato: um vetor de 32 KB na pilha do thread
     * principal do 3DS e perigoso (a pilha padrao e pequena). */
    lido = fread(s->cand, 1, s->size, f);
    fclose(f);

    /* Arquivo menor que a RAM: nao confia, deixa a RAM zerada como no
     * cartucho novo. Arquivo maior: os bytes a mais sobram, o que importa e
     * o comeco, que e exatamente a RAM. */
    if (lido != s->size) return 0;

    memcpy(eram, s->cand, s->size);
    memcpy(s->shadow, s->cand, s->size);
    s->loaded = 1;
    return 1;
}

int sram_tick(sram_t* s, const uint8_t* eram, size_t eram_size, uint64_t now_ms)
{
    if (!s || !eram || !s->size || eram_size < s->size) return 0;

    if (memcmp(eram, s->shadow, s->size) == 0) return 0;   /* nada mudou */

    if (memcmp(eram, s->cand, s->size) != 0) {
        /* O jogo ainda esta escrevendo (o save dele ocupa varios quadros):
         * guarda o retrato e recomeca a contagem. */
        memcpy(s->cand, eram, s->size);
        s->cand_ms = now_ms;
        return 0;
    }

    if (now_ms < s->cand_ms || now_ms - s->cand_ms < SRAM_SETTLE_MS) return 0;

    if (!sram_write(s, s->cand)) return 0;
    memcpy(s->shadow, s->cand, s->size);
    return 1;
}

int sram_flush(sram_t* s, const uint8_t* eram, size_t eram_size)
{
    if (!s || !eram || !s->size || eram_size < s->size) return 0;
    if (memcmp(eram, s->shadow, s->size) == 0) return 0;
    if (!sram_write(s, eram)) return 0;
    memcpy(s->shadow, eram, s->size);
    return 1;
}
