/*
 * control_bridge.c - modelo de controle ALBW do Oracle of Ages.
 *
 * Estado do jogo que a ponte usa (Ages; ver include/wram.s do oracles-disasm):
 *   wInventoryB  C688   sentinela 0xFE (espada fixa no B)
 *   wInventoryA  C689   sentinela 0xFD (escudo fixo no R)
 *   wObtained... C69A   flags de tesouro; bit 0x0C = Biggoron
 *   wSwordLevel  C6B2   nivel da espada comum (0 = ainda nao tem)
 *   wShieldLevel C6AF   nivel do escudo (0 = ainda nao tem)
 *   wUsingShield CC6F   nivel do escudo erguido neste quadro
 *   w1ParentItem2..5    D200, D300, D400, D500, sempre no banco 1
 *   wGameKeysPressed    CC29, wGameKeysJustPressed CC2A
 *
 * A tabela itemUsageParameterTable do Ages esta no banco 6 em 0x55BE:
 * dois bytes por item (parametro e endereco baixo da fonte das teclas).
 * Ler a tabela do proprio ROM mantem o comportamento de prioridade e de
 * "um item de cada vez" igual ao jogo original.
 *
 * X/Y sao os itens 0x04/0x08 de wGameKeysPressed (os bits de Select e Start,
 * que o port nao entrega ao jogo em jogo normal). A ponte escreve esses bits
 * depois que o jogo copiou wKeysPressed, entao os pais de item originais
 * (que testam wGameKeysPressed & var03) seguram e soltam o item sozinhos.
 * O escudo no R nao cria pai de item: ele seta wUsingShield no fim do
 * checkUseItems, depois de o original ter limpado o byte.
 *
 * Save: os 16 bytes antes do primeiro arquivo (A000-A00F) nunca sao tocados
 * pelo jogo (arquivo 1 em A010, arquivo 2 em A560, arquivo 3 em AAB0). Guardam
 * o cabecalho da ponte e os dois itens de cada um dos tres arquivos. Como o
 * port grava a SRAM inteira no .sav, os itens viajam junto com o save.
 */
#include "control_bridge.h"

#include <string.h>

#include "boot_log.h"

uint8_t g_extra_buttons;
uint8_t g_extra_buttons_just;

#if defined(ORACLE_GAME_SEASONS) && ORACLE_GAME_SEASONS

/* O Seasons continua no modelo antigo. O build dele nao injeta as chamadas,
 * mas a ponte precisa linkar para nao quebrar o alvo. */
void oracle_control_bridge_set_extra(uint8_t held, uint8_t just)
{
    g_extra_buttons = held;
    g_extra_buttons_just = just;
}
void oracle_control_bridge_before_items(GBContext* ctx) { (void)ctx; }
void oracle_control_bridge_after_items(GBContext* ctx) { (void)ctx; }
int oracle_control_bridge_get_xy(GBContext* ctx, int* x, int* y)
{
    (void)ctx;
    if (x) *x = 0;
    if (y) *y = 0;
    return 0;
}
int oracle_control_bridge_set_xy(GBContext* ctx, int slot, int id)
{
    (void)ctx;
    (void)slot;
    (void)id;
    return 0;
}

#else

#define A_INV_B          0xC688u
#define A_INV_A          0xC689u
#define A_OBTAINED       0xC69Au
#define A_SWORD_LEVEL    0xC6B2u
#define A_SHIELD_LEVEL   0xC6AFu
#define A_GAME_KEYS      0xCC29u
#define A_GAME_KEYS_JUST 0xCC2Au
#define A_USING_SHIELD   0xCC6Fu
#define A_LINK_OBJ       0xCC2Cu
#define A_TILESET        0xCC34u
#define A_LINK_SWIM      0xCC5Du
#define A_LINK_GRAB      0xCC5Au
#define A_IN_AIR         0xCC5Cu
#define A_CCD8           0xCCD8u
#define A_IN_SHOP        0xCCD3u
#define A_CLIMB_VINE     0xCC68u
#define A_CC63           0xCC63u
#define A_CC95           0xCC95u
#define A_MAGNET_STATE   0xCC5Eu
#define A_COMPANION_ID   0xD101u

#define A_PARENT2        0xD200u
#define A_PARENT3        0xD300u
#define A_PARENT4        0xD400u
#define A_PARENT5        0xD500u

#define A_ITEM_TABLE_ROM 0x195BEu  /* banco 6, endereco 0x55BE */
#define A_ITEM_COUNT     0x20u

#define ITEM_TAU_SHIELD      0x01u
#define ITEM_TAU_PUNCH       0x02u
#define ITEM_TAU_SWORD       0x05u
#define ITEM_TAU_BIGGORON    0x0Cu
#define ITEM_TAU_RAFT        0x13u

/* Sentinela dos dois canais nativos: o jogo compara o item com
 * NUM_INVENTORY_ITEMS (0x20) e retorna sem usar nada. A espada e o escudo
 * ficam a cargo da ponte. */
#define SENTINELA_ESCUDO 0xFDu
#define SENTINELA_ESPADA 0xFEu

#define PONTE_VERSAO        1u
#define PONTE_MAGIC0        0x4Fu  /* O */
#define PONTE_MAGIC1        0x52u  /* R */
#define PONTE_MAGIC2        0x58u  /* X */
#define PONTE_MAGIC3        0x59u  /* Y */
#define PONTE_BYTES_CAB     16u
#define PONTE_OFF_ITENS     8u
#define PONTE_OFF_MIGRADOS  6u
#define PONTE_OFF_CHECK     14u

#define PONTE_CHECK_XOR     0x5Au

static int ponte_eram_ok(const GBContext* ctx)
{
    return ctx && ctx->eram && ctx->eram_size >= 0x1000u;
}

static uint8_t ponte_ler0(const GBContext* ctx, uint16_t addr)
{
    if (!ctx || !ctx->wram) return 0;
    if (addr < 0xC000u || addr > 0xCFFFu) return 0;
    return ctx->wram[addr - 0xC000u];
}

static void ponte_gravar0(GBContext* ctx, uint16_t addr, uint8_t valor)
{
    if (!ctx || !ctx->wram) return;
    if (addr < 0xC000u || addr > 0xCFFFu) return;
    ctx->wram[addr - 0xC000u] = valor;
}

/* O banco 1 do WRAM fica em ctx->wram[0x1000..0x1FFF], independente do
 * SVBK corrente. Os pais de item vivem no banco 1 (D200..D500). */
static uint8_t ponte_ler_banco1(const GBContext* ctx, uint16_t addr)
{
    if (!ctx || !ctx->wram) return 0;
    if (addr < 0xD000u || addr > 0xDFFFu) return 0;
    return ctx->wram[0x1000u + (addr - 0xD000u)];
}

static void ponte_gravar_banco1(GBContext* ctx, uint16_t addr, uint8_t valor)
{
    if (!ctx || !ctx->wram) return;
    if (addr < 0xD000u || addr > 0xDFFFu) return;
    ctx->wram[0x1000u + (addr - 0xD000u)] = valor;
}

static uint8_t ponte_slot_ativo(const GBContext* ctx)
{
    /* include/hram.s: hActiveFileSlot = $ff9a no Ages. */
    if (!ctx || !ctx->hram) return 0xFFu;
    return ctx->hram[0x1Au];
}

static uint8_t ponte_item_param(const GBContext* ctx, uint8_t id)
{
    size_t off;

    if (!ctx || !ctx->rom || id >= A_ITEM_COUNT) return 0;
    off = (size_t)A_ITEM_TABLE_ROM + (size_t)id * 2u;
    if (off + 1u >= ctx->rom_size) return 0;
    return ctx->rom[off];
}

static uint8_t ponte_item_fonte(const GBContext* ctx, uint8_t id)
{
    size_t off;

    if (!ctx || !ctx->rom || id >= A_ITEM_COUNT) return 0;
    off = (size_t)A_ITEM_TABLE_ROM + (size_t)id * 2u + 1u;
    if (off >= ctx->rom_size) return 0;
    return ctx->rom[off];
}

/* Item que pode ocupar X ou Y: exclui os fixos e o que a propria tabela
 * original marca como nao usado diretamente. */
static int ponte_item_regular(const GBContext* ctx, uint8_t id)
{
    if (id == 0 || id >= A_ITEM_COUNT) return 0;
    if (id == ITEM_TAU_SHIELD || id == ITEM_TAU_PUNCH ||
        id == ITEM_TAU_SWORD || id == ITEM_TAU_BIGGORON)
        return 0;
    return (ponte_item_param(ctx, id) & 0x0Fu) != 0;
}

static uint8_t ponte_checksum(const uint8_t* eram)
{
    uint8_t soma = 0;
    unsigned i;

    for (i = 0; i < PONTE_OFF_CHECK; ++i)
        soma = (uint8_t)(soma + eram[i]);
    return (uint8_t)(soma ^ PONTE_CHECK_XOR);
}

static int ponte_cabecalho_valido(const uint8_t* eram)
{
    if (eram[0] != PONTE_MAGIC0 || eram[1] != PONTE_MAGIC1 ||
        eram[2] != PONTE_MAGIC2 || eram[3] != PONTE_MAGIC3)
        return 0;
    if (eram[4] != PONTE_VERSAO) return 0;
    return eram[PONTE_OFF_CHECK] == ponte_checksum(eram);
}

/* Cria ou conserta o cabecalho sem apagar os itens se o checksum apenas
 * estiver errado? Nao: cabecalho invalido e save antigo, e o par de cada
 * arquivo e migrado sob demanda. */
static void ponte_garante_cabecalho(GBContext* ctx)
{
    uint8_t* e = ctx->eram;

    if (ponte_cabecalho_valido(e)) return;
    memset(e, 0, PONTE_BYTES_CAB);
    e[0] = PONTE_MAGIC0;
    e[1] = PONTE_MAGIC1;
    e[2] = PONTE_MAGIC2;
    e[3] = PONTE_MAGIC3;
    e[4] = PONTE_VERSAO;
    e[PONTE_OFF_CHECK] = ponte_checksum(e);
}

static unsigned ponte_off_par(unsigned slot)
{
    return PONTE_OFF_ITENS + slot * 2u;
}

static int ponte_par_migrado(const uint8_t* e, unsigned slot)
{
    return (e[PONTE_OFF_MIGRADOS] & (uint8_t)(1u << slot)) != 0;
}

static void ponte_marca_migrado(uint8_t* e, unsigned slot)
{
    e[PONTE_OFF_MIGRADOS] |= (uint8_t)(1u << slot);
}

static void ponte_grava_checksum(uint8_t* e)
{
    e[PONTE_OFF_CHECK] = ponte_checksum(e);
}

static void ponte_saneia_duplicado(GBContext* ctx, unsigned slot)
{
    uint8_t* e = ctx->eram;
    unsigned off = ponte_off_par(slot);

    if (e[off] != 0 && e[off] == e[off + 1u]) {
        boot_log("ponte: save %u tinha o item %02X nos dois cartoes; Y limpo",
                 slot, (unsigned)e[off]);
        e[off + 1u] = 0;
        ponte_grava_checksum(e);
    }
}

static void ponte_migra_se_preciso(GBContext* ctx)
{
    uint8_t slot, a, b, x, y, *e;

    if (!ponte_eram_ok(ctx)) return;
    slot = ponte_slot_ativo(ctx);
    if (slot > 2u) return;

    e = ctx->eram;
    ponte_garante_cabecalho(ctx);
    ponte_saneia_duplicado(ctx, slot);
    if (ponte_par_migrado(e, slot)) return;

    a = ponte_ler0(ctx, A_INV_A);
    b = ponte_ler0(ctx, A_INV_B);
    x = ponte_item_regular(ctx, a) ? a : 0u;
    y = ponte_item_regular(ctx, b) ? b : 0u;
    if (x != 0 && y == x) y = 0;
    e[ponte_off_par(slot)] = x;
    e[ponte_off_par(slot) + 1u] = y;
    ponte_marca_migrado(e, slot);
    ponte_grava_checksum(e);
    boot_log("ponte: save %u migrado A=%02X B=%02X -> X=%02X Y=%02X",
             (unsigned)slot, (unsigned)a, (unsigned)b, (unsigned)x, (unsigned)y);
}

static void ponte_aplica_sentinelas(GBContext* ctx)
{
    ponte_gravar0(ctx, A_INV_A, SENTINELA_ESCUDO);
    ponte_gravar0(ctx, A_INV_B, SENTINELA_ESPADA);
}

/* Os bits de X/Y entram em wGameKeysPressed/JustPressed depois que o jogo
 * copiou wKeysPressed. Os bits de Select/Start sao reservados para a ponte;
 * o menu nativo usa wKeysJustPressed (outro byte), entao nao abre por causa
 * disso. */
static void ponte_injeta_botoes(GBContext* ctx)
{
    uint8_t vivos = (uint8_t)(g_extra_buttons & (ORACLE_EXTRA_X | ORACLE_EXTRA_Y));
    uint8_t novos = (uint8_t)(g_extra_buttons_just & (ORACLE_EXTRA_X | ORACLE_EXTRA_Y));
    uint8_t p = ponte_ler0(ctx, A_GAME_KEYS);
    uint8_t j = ponte_ler0(ctx, A_GAME_KEYS_JUST);

    p = (uint8_t)((p & (uint8_t)~0x0Cu) | vivos);
    j = (uint8_t)((j & (uint8_t)~0x0Cu) | novos);
    ponte_gravar0(ctx, A_GAME_KEYS, p);
    ponte_gravar0(ctx, A_GAME_KEYS_JUST, j);
}

/* Mesmas condicoes que o checkUseItems original usa antes de olhar A/B. A
 * ponte so cria item quando o jogo original criaria. */
static int ponte_pode_usar(const GBContext* ctx)
{
    uint8_t a;

    if ((ponte_ler0(ctx, A_CC63) & 0x80u) != 0) return 0;
    if (ponte_ler0(ctx, A_IN_SHOP) != 0) return 0;

    a = (uint8_t)(ponte_ler0(ctx, A_CC95) | ponte_ler0(ctx, A_IN_AIR));
    if ((a & 0x80u) != 0) return 0;

    if (ponte_ler0(ctx, A_CCD8) != 0) return 0;
    if (ponte_ler0(ctx, A_LINK_GRAB) != 0) return 0;
    if (ponte_ler0(ctx, A_CLIMB_VINE) == 0xFFu) return 0;
    if (ponte_ler0(ctx, A_LINK_SWIM) != 0) return 0;
    return 1;
}

static uint8_t ponte_item_espada(const GBContext* ctx)
{
    /* wObtainedTreasureFlags: C69A/C69B, bit 0x0C = biggoron. */
    if ((ponte_ler0(ctx, (uint16_t)(A_OBTAINED + 1u)) & (1u << 4)) != 0)
        return ITEM_TAU_BIGGORON;
    if (ponte_ler0(ctx, A_SWORD_LEVEL) > 0)
        return ITEM_TAU_SWORD;
    return 0;
}

/* Equivalente a chooseParentItemSlot do jogo. Devolve o endereco do pai de
 * item (D200..D500) ou 0 quando o uso e recusado. */
static uint16_t ponte_escolhe_slot(GBContext* ctx, uint8_t param, uint8_t id)
{
    uint8_t tipo = param & 0x0Fu;
    uint8_t prioridade = (uint8_t)((param & 0xF0u) + 1u);
    uint8_t s2 = ponte_ler_banco1(ctx, A_PARENT2);

    switch (tipo) {
    case 1:
        if (ponte_ler_banco1(ctx, A_PARENT3) == 0) return A_PARENT3;
        if (ponte_ler_banco1(ctx, A_PARENT4) == 0) return A_PARENT4;
        return 0;

    case 2:
        if (ponte_ler_banco1(ctx, (uint16_t)(A_PARENT3 + 1u)) == id) return 0;
        if (ponte_ler_banco1(ctx, (uint16_t)(A_PARENT4 + 1u)) == id) return 0;
        /* cai no mesmo livre de @thing1 */
        if (ponte_ler_banco1(ctx, A_PARENT3) == 0) return A_PARENT3;
        if (ponte_ler_banco1(ctx, A_PARENT4) == 0) return A_PARENT4;
        return 0;

    case 3:
        if (s2 != 0 && prioridade < s2) return 0;
        return A_PARENT2;

    case 4:
        if (s2 != 0) return 0;
        if (ponte_ler_banco1(ctx, (uint16_t)(A_PARENT3 + 1u)) == id) return 0;
        if (ponte_ler_banco1(ctx, (uint16_t)(A_PARENT4 + 1u)) == id) return 0;
        if (ponte_ler_banco1(ctx, A_PARENT3) == 0) return A_PARENT3;
        if (ponte_ler_banco1(ctx, A_PARENT4) == 0) return A_PARENT4;
        return 0;

    case 5:
        if (ponte_ler_banco1(ctx, A_PARENT5) == 0) return A_PARENT5;
        return 0;

    default:
        return 0;
    }
}

static void ponte_cria_pai(GBContext* ctx, uint8_t id, uint8_t botao)
{
    uint8_t param, fonte, teclas;
    uint16_t slot;
    uint8_t habilitado;

    if (id == 0 || id >= A_ITEM_COUNT) return;
    param = ponte_item_param(ctx, id);
    if ((param & 0x0Fu) == 0) return;

    fonte = ponte_item_fonte(ctx, id);
    if (fonte == 0) return;
    teclas = ponte_ler0(ctx, (uint16_t)(0xCC00u | fonte));
    if ((teclas & botao) == 0) return;

    slot = ponte_escolhe_slot(ctx, param, id);
    if (slot == 0) return;

    /* O original so escreve enabled/id/var03, mas zerar o objeto inteiro
     * evita sobra de estado quando o slot e reaproveitado. */
    if (slot == A_PARENT2 && ponte_ler_banco1(ctx, A_PARENT2) != 0) {
        ponte_gravar0(ctx, A_MAGNET_STATE, 0);
        ponte_gravar0(ctx, A_CC63, 0);
    }
    memset(&ctx->wram[0x1000u + (slot - 0xD000u)], 0, 0x100u);

    habilitado = (uint8_t)((param & 0xF0u) + 1u);
    ponte_gravar_banco1(ctx, slot, habilitado);
    ponte_gravar_banco1(ctx, (uint16_t)(slot + 1u), id);
    ponte_gravar_banco1(ctx, (uint16_t)(slot + 3u), botao);
    if (botao == 0x04u || botao == 0x08u)
        boot_log("ponte: item %02X no pai %04X (botao %02X)",
                 (unsigned)id, (unsigned)slot, (unsigned)botao);
}

void oracle_control_bridge_set_extra(uint8_t held, uint8_t just)
{
    g_extra_buttons = held;
    g_extra_buttons_just = just;
}

void oracle_control_bridge_before_items(GBContext* ctx)
{
    int x = 0, y = 0;
    uint8_t underwater;

    if (!ctx) return;

    if ((g_extra_buttons_just & (ORACLE_EXTRA_X | ORACLE_EXTRA_Y)) != 0)
        boot_log("ponte: X/Y just %02X held %02X",
                 (unsigned)g_extra_buttons_just, (unsigned)g_extra_buttons);

    /* A migracao tem de ler wInventoryA/B antes de a sentinela sobrescrever
     * os dois bytes. */
    ponte_migra_se_preciso(ctx);
    ponte_aplica_sentinelas(ctx);
    ponte_injeta_botoes(ctx);

    if (!ponte_pode_usar(ctx)) {
        if ((g_extra_buttons_just & (ORACLE_EXTRA_X | ORACLE_EXTRA_Y)) != 0)
            boot_log("ponte: X/Y recusado pelo portao do estado");
        return;
    }

    underwater = (uint8_t)(ponte_ler0(ctx, A_TILESET) & 0x40u);
    if (!underwater) {
        uint8_t espada = ponte_item_espada(ctx);

        if (espada != 0)
            ponte_cria_pai(ctx, espada, 0x02u);
    }

    if (oracle_control_bridge_get_xy(ctx, &x, &y)) {
        if (x > 0 && x < (int)A_ITEM_COUNT &&
            ponte_item_regular(ctx, (uint8_t)x))
            ponte_cria_pai(ctx, (uint8_t)x, 0x04u);
        if (y > 0 && y < (int)A_ITEM_COUNT &&
            ponte_item_regular(ctx, (uint8_t)y))
            ponte_cria_pai(ctx, (uint8_t)y, 0x08u);
    }
}

void oracle_control_bridge_after_items(GBContext* ctx)
{
    uint8_t nivel, nadando, submarino, link_obj;

    if (!ctx) return;
    if ((g_extra_buttons & ORACLE_EXTRA_R) == 0) return;
    if (!ponte_pode_usar(ctx)) return;

    nadando = ponte_ler0(ctx, A_LINK_SWIM);
    if (nadando != 0) return;

    submarino = (uint8_t)(ponte_ler0(ctx, A_TILESET) & 0x40u);
    if (submarino != 0) return;

    if ((ponte_ler0(ctx, A_CC95) & 0x80u) != 0) return;

    link_obj = ponte_ler0(ctx, A_LINK_OBJ);
    if ((link_obj & 0x01u) != 0) {
        if (ponte_ler_banco1(ctx, A_COMPANION_ID) != ITEM_TAU_RAFT)
            return;
    }

    /* O pai de item do escudo original so pode existir se nenhum outro pai
     * estiver em uso; como o escudo e escrito direto, confere os quatro. */
    if (ponte_ler_banco1(ctx, A_PARENT2) != 0 ||
        ponte_ler_banco1(ctx, A_PARENT3) != 0 ||
        ponte_ler_banco1(ctx, A_PARENT4) != 0 ||
        ponte_ler_banco1(ctx, A_PARENT5) != 0)
        return;

    nivel = ponte_ler0(ctx, A_SHIELD_LEVEL);
    if (nivel == 0 || nivel > 3) return;
    ponte_gravar0(ctx, A_USING_SHIELD, nivel);
}

int oracle_control_bridge_get_xy(GBContext* ctx, int* x, int* y)
{
    uint8_t slot, *e;

    if (x) *x = 0;
    if (y) *y = 0;
    if (!ponte_eram_ok(ctx)) return 0;

    e = ctx->eram;
    ponte_garante_cabecalho(ctx);
    slot = ponte_slot_ativo(ctx);
    if (slot > 2u) return 0;
    ponte_saneia_duplicado(ctx, slot);

    if (x) *x = (int)e[ponte_off_par(slot)];
    if (y) *y = (int)e[ponte_off_par(slot) + 1u];
    return 1;
}

int oracle_control_bridge_set_xy(GBContext* ctx, int slot, int id)
{
    uint8_t bslot, *e;
    unsigned off, outro;

    if (!ponte_eram_ok(ctx)) return 0;
    if (slot != 0 && slot != 1) return 0;
    if (id < 0 || id >= (int)A_ITEM_COUNT) return 0;
    if (id != 0 && !ponte_item_regular(ctx, (uint8_t)id)) return 0;

    bslot = ponte_slot_ativo(ctx);
    if (bslot > 2u) return 0;

    e = ctx->eram;
    ponte_garante_cabecalho(ctx);
    off = ponte_off_par(bslot) + (unsigned)slot;
    outro = ponte_off_par(bslot) + (1u - (unsigned)slot);
    if (id != 0 && e[outro] == (uint8_t)id) return 0;
    e[off] = (uint8_t)id;
    ponte_marca_migrado(e, bslot);
    ponte_grava_checksum(e);
    return 1;
}

#endif /* ORACLE_GAME_SEASONS */
