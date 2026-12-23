/*
 * oracle_state.c - le do WRAM do jogo os valores que o HUD mostra.
 *
 * FONTE DOS ENDERECOS
 * Stewmath/oracles-disasm, include/wram.s, que anota a variavel de cada
 * endereco (formato "$c6aa/$c6a2" = primeiro Ages, segundo Seasons).
 * Os dois ROMs deste repositorio batem com o md5 de referencia daquele
 * repositorio, conferido nesta maquina:
 *   Ages    c4639cc61c049e5a085526bb6cac03bb
 *   Seasons f2dc6c4e093e4f8c6cbea80e8dbd62cb
 * Por isso os offsets valem para o binario que roda aqui. ROM de outra
 * regiao (JP/EU) pode deslocar, e ai este arquivo precisa ser revisto.
 *
 * Todos os enderecos escalares ficam em 0xC000-0xCFFF, banco 0 do WRAM,
 * que no GBC e fixo (nao depende do SVBK). A excecao e o layout do mapa
 * da dungeon, que mora no WRAM bancado ($DC00, banco 2) e por isso e lido
 * por offset linear em ctx->wram: banco * 0x1000 + (0xDC00 - 0xD000).
 * Ver o bloco "MAPA DA DUNGEON" mais abaixo.
 *
 * FORMATOS QUE O HUD PRECISA RESPEITAR
 *   coracoes: binario em quartos de coracao (0x04 = um coracao), e o jogo
 *             desenha coracoes cheios com divisao inteira: 0x0E (14 quartos)
 *             aparece como 3 coracoes na tela do proprio jogo, nao 3 e meio
 *   rupees:   BCD de 4 digitos (0x0639 = 639), byte baixo primeiro
 *   itens:    id de treasure 0x00-0x1F
 *   aneis:    bitfield de 64 bits em $C616-$C61D, nao existe contador
 */

#include <stdio.h>
#include <string.h>

#include "oracle_state.h"

#if defined(ORACLE_GAME_SEASONS)

#define A_HEARTS_CUR   0xC6A2   /* wHealth */
#define A_HEARTS_MAX   0xC6A3   /* wMaxHealth */
#define A_RUPEES_LO    0xC6A5   /* wRupees, BCD, 2 bytes */
#define A_ITEM_A       0xC681   /* wInventoryA */
#define A_ITEM_B       0xC680   /* wInventoryB */
#define A_HEART_PIECES 0xC6A4   /* wNumHeartPieces */
#define A_SHIELD_LEVEL 0xC6A9   /* wShieldLevel */
#define A_SWORD_LEVEL  0xC6AC   /* wSwordLevel */
#define A_ESSENCES     0xC6BB   /* wEssencesObtained, bitfield */
#define A_RING_ACTIVE  0xC6C5   /* wActiveRing */
#define A_ROOM         0xCC4C   /* wActiveRoom */
#define A_GROUP        0xCC49   /* wActiveGroup */
#define A_DUNGEON      0xCC55   /* wDungeonIndex, 0xFF = overworld */
#define A_SEASON       0xCC4E   /* wRoomStateModifier, 0-3 */
#define A_DUN_FLOOR    0xCC57   /* wDungeonFloor */
#define A_DUN_FLAGSH   0xCC59   /* wDungeonFlagsAddressH */
#define A_DUN_FLOORS   0xCC5C   /* wDungeonNumFloors */
#define A_DUN_BASE     0xCC5D   /* wDungeonMapBaseFloor */
#define A_DUN_MAPS     0xC67E   /* wDungeonMaps, bitset por dungeon */
#define NOME_JOGO      "SEASONS"

#else

#define A_HEARTS_CUR   0xC6AA   /* wHealth */
#define A_HEARTS_MAX   0xC6AB   /* wMaxHealth */
#define A_RUPEES_LO    0xC6AD   /* wRupees, BCD, 2 bytes */
#define A_ITEM_A       0xC689   /* wInventoryA */
#define A_ITEM_B       0xC688   /* wInventoryB */
#define A_HEART_PIECES 0xC6AC   /* wNumHeartPieces */
#define A_SHIELD_LEVEL 0xC6AF   /* wShieldLevel */
#define A_SWORD_LEVEL  0xC6B2   /* wSwordLevel */
#define A_ESSENCES     0xC6BF   /* wEssencesObtained, bitfield */
#define A_RING_ACTIVE  0xC6CB   /* wActiveRing */
#define A_ROOM         0xCC30   /* wActiveRoom */
#define A_GROUP        0xCC2D   /* wActiveGroup */
#define A_DUNGEON      0xCC39   /* wDungeonIndex, 0xFF = overworld */
#define A_SEASON       0x0000   /* Ages nao tem estacao */
#define A_DUN_FLOOR    0xCC3B   /* wDungeonFloor */
#define A_DUN_FLAGSH   0xCC3D   /* wDungeonFlagsAddressH */
#define A_DUN_FLOORS   0xCC40   /* wDungeonNumFloors */
#define A_DUN_BASE     0xCC41   /* wDungeonMapBaseFloor */
#define A_DUN_MAPS     0xC686   /* wDungeonMaps, bitset por dungeon */
#define NOME_JOGO      "AGES"

#endif

/* wGameState em $C2EE: o mesmo endereco nos dois jogos (wram.s: wThreadStateBuffer
 * + $e). A tabela de runGameLogic em bank1.s diz o que cada valor significa:
 * 0 = initializeGame, 1 = loadingRoom, 2 = standardGameState, 3 =
 * linkSummonedCutscene. Antes de escolher o arquivo o jogo ainda nao passou por
 * initializeGame, entao o byte e 0 no logotipo e no seletor. */
#define A_GAME_STATE   0xC2EE   /* wGameState */

#define A_RINGS        0xC616   /* wRingsOwned, 8 bytes, 64 aneis */
#define A_RINGS_LEN    8
#define ORACLE_ANEIS_CAIXA 5    /* wRingBoxContents: 5 posicoes */

/* wRingBoxContents: os aneis que estao na caixa, na ordem (5 bytes).
 * wActiveRing guarda o ID do anel equipado (0..63), ou $FF quando nao ha anel;
 * bit 6 ligado desliga o anel temporariamente sem tirar o ID. O byte NAO e uma
 * posicao da caixa: ringMenu_selectRing compara o ID ativo com box[posicao] e
 * grava o ID escolhido em wActiveRing (code__bank2.s:4555-4567).
 * Endereco conferido em include__wram.s:787-793, onde a convencao do arquivo e
 * "primeiro Ages, depois Seasons" (a mesma de wActiveGroup "! $cc2d/$cc49", ja
 * provada com o jogo rodando): caixa em $c6c6 (Ages) e $c6c0 (Seasons), anel
 * ativo em $c6cb (Ages) e $c6c5 (Seasons).
 * Ate 12/12/2026 estas duas linhas estavam trocadas, e o port lia em Seasons o
 * endereco da caixa do Ages (que em Seasons e wRingBoxLevel), por isso o rodape
 * dizia "ANEL NENHUM" mesmo com anel equipado. */
#if defined(ORACLE_GAME_SEASONS)
#define A_RING_BOX     0xC6C0
#else
#define A_RING_BOX     0xC6C6
#endif

/* Inventario do menu START: 16 bytes, um id de tesouro por slot, na mesma
 * ordem 4x4 que o jogo desenha (inventorySubscreen0_drawStoredItems em
 * code/bank2.s usa w4TileMap+$63, +$c3, +$123, +$183, de 4 em 4 bytes).
 * Ages: $C68A-$C699. Seasons: $C682-$C691. Logo depois vem
 * wObtainedTreasureFlags (16 bytes), que NAO mexemos: trocar o que ja esta
 * no inventario nao muda o que o jogador possui. */
#if defined(ORACLE_GAME_SEASONS)
#define A_INV_STORAGE  0xC682
#else
#define A_INV_STORAGE  0xC68A
#endif
#define A_INV_LEN      16
#define A_INV_ID_MAX   0x67     /* TREASURE maximo em constants/common/treasure.s */

/* Vetores de flag por sala: 256 bytes, um byte por numero de sala.
 *   $C700 wGroup0RoomFlags: Ages presente / Seasons mundo
 *   $C800 wGroup1RoomFlags: Ages passado  / Seasons Subrosia
 *   $C900 wGroup4RoomFlags e $CA00 wGroup5RoomFlags: dungeons
 * O jogo escolhe o vetor por wActiveGroup numa tabela de bank0.s
 * (flagLocationGroupTable): grupos 0 e 2 -> $C7, 1 e 3 -> $C8, 4 e 6 ->
 * $C9, 5 e 7 -> $CA. Bit 4 ($10, ROOMFLAG_VISITED) = sala visitada, ligado
 * ao entrar na sala (setVisitedRoomFlag em bank0.s). */
#define A_FLAGS_ERA0   0xC700
#define A_FLAGS_ERA1   0xC800

/* Banco 0 fixo: 0xC000-0xCFFF mapeia direto no inicio do WRAM. */
static uint8_t rd(GBContext* ctx, uint16_t addr)
{
    if (!ctx || !ctx->wram) return 0;
    if (addr < 0xC000 || addr > 0xCFFF) return 0;
    return ctx->wram[addr - 0xC000];
}

static int bcd2bin(uint8_t v)
{
    const int dezena = (v >> 4) & 0x0F;
    const int unidade = v & 0x0F;
    if (dezena > 9 || unidade > 9) return -1;   /* nao era BCD */
    return dezena * 10 + unidade;
}

/* --- INVENTARIO (aba ITENS) ---------------------------------------------
 *
 * O menu START do jogo guarda 16 ids de tesouro em wInventoryStorage e le
 * wInventoryA / wInventoryB ao vivo, toda vez que o botao e usado
 * (ld a,(wInventoryA) em code/parentItemUsage.s). Entao trocar o item
 * equipado por fora nao precisa reiniciar nada: o proximo uso do botao ja
 * usa o id novo.
 *
 * O que NAO se faz aqui: escrever em wObtainedTreasureFlags (o jogador
 * continua com exatamente o que ja tinha) e chamar a rotina de save do jogo
 * (quem grava a partida e o proprio jogo, no menu START dele).
 */

static int id_valido(int id)
{
    return id >= 0 && id <= A_INV_ID_MAX;
}

int oracle_read_inventory(GBContext* ctx, uint8_t slots[16], int* item_a,
                          int* item_b)
{
    int nao_zero = 0;

    if (!ctx || !ctx->wram || !slots) return 0;

    for (int i = 0; i < A_INV_LEN; ++i) {
        const uint8_t v = rd(ctx, (uint16_t)(A_INV_STORAGE + i));
        if (v > A_INV_ID_MAX) return 0;   /* lixo: jogo ainda nao inicializou */
        slots[i] = v;
        if (v) ++nao_zero;
    }
    if (!nao_zero) return 0;              /* inventario zerado = nao lido */

    if (item_a) *item_a = (int)rd(ctx, A_ITEM_A);
    if (item_b) *item_b = (int)rd(ctx, A_ITEM_B);
    return 1;
}

/* Escreve um id no slot do inventario. Devolve 1 se escreveu. */
int oracle_write_item_slot(GBContext* ctx, int slot, int id)
{
    if (!ctx || !ctx->wram) return 0;
    if (slot < 0 || slot >= A_INV_LEN) return 0;
    if (!id_valido(id)) return 0;
    ctx->wram[(A_INV_STORAGE - 0xC000) + slot] = (uint8_t)id;
    return 1;
}

int oracle_write_item_a(GBContext* ctx, int id)
{
    if (!ctx || !ctx->wram) return 0;
    if (!id_valido(id)) return 0;
    ctx->wram[A_ITEM_A - 0xC000] = (uint8_t)id;
    return 1;
}

int oracle_write_item_b(GBContext* ctx, int id)
{
    if (!ctx || !ctx->wram) return 0;
    if (!id_valido(id)) return 0;
    ctx->wram[A_ITEM_B - 0xC000] = (uint8_t)id;
    return 1;
}

/* --- GEAR (somente leitura) -------------------------------------------- */

/* A tela GEAR nao tem acao de equipar: le o que ja esta equipado nos botoes,
 * o nivel de espada/escudo e as pecas de coracao, e conta as essencias no
 * bitfield de wEssencesObtained. O bitfield tem 8 bits para as 8 essencias;
 * o jogo liga um bit por essencia (TREASURE_ESSENCE, acao $01). */
int oracle_read_gear(GBContext* ctx, oracle_gear_t* g)
{
    int v;

    if (!g) return 0;
    g->item_a = -1;
    g->item_b = -1;
    g->espada_nivel = -1;
    g->escudo_nivel = -1;
    g->essencias = -1;
    g->heart_pieces = -1;
    if (!ctx || !ctx->wram) return 0;

    v = (int)rd(ctx, A_ITEM_A);
    g->item_a = id_valido(v) ? v : -1;
    v = (int)rd(ctx, A_ITEM_B);
    g->item_b = id_valido(v) ? v : -1;

    /* Niveis sao 1..3 nos dois jogos (espada: madeira, nobre, mestre;
     * escudo: madeira, ferro, espelho). Zero = ainda nao tem. Um valor maior
     * que 3 so pode ser lixo de boot ou save de outra versao: nao vira "L9". */
    v = (int)rd(ctx, A_SWORD_LEVEL);
    g->espada_nivel = v <= 3 ? v : -1;
    v = (int)rd(ctx, A_SHIELD_LEVEL);
    g->escudo_nivel = v <= 3 ? v : -1;

    /* wNumHeartPieces guarda 0..3 pecas; a quarta vira coracao e o contador
     * volta a zero (textbox.s, @func de pecas de coracao). */
    v = (int)rd(ctx, A_HEART_PIECES);
    g->heart_pieces = v <= 3 ? v : -1;

    v = (int)rd(ctx, A_ESSENCES);
    g->essencias = 0;
    for (int i = 0; i < 8; ++i)
        g->essencias += (v >> i) & 1;

    return 1;
}

/* --- ANEIS ------------------------------------------------------------- */

static int contar_aneis(GBContext* ctx);

int oracle_read_rings(GBContext* ctx, oracle_aneis_t* r)
{
    int validos = 0;

    if (!r) return 0;
    memset(r, 0, sizeof(*r));
    r->ativo = -1;
    if (!ctx || !ctx->wram) return 0;

    for (int i = 0; i < ORACLE_ANEIS_CAIXA_N; ++i) {
        const uint8_t v = rd(ctx, (uint16_t)(A_RING_BOX + i));
        r->caixa[i] = v;
        if (v == 0xFF || v < 64) ++validos;
    }
    for (int i = 0; i < A_RINGS_LEN; ++i)
        r->obtidos[i] = rd(ctx, (uint16_t)(A_RINGS + i));
    r->total = contar_aneis(ctx);

    {
        /* wActiveRing guarda o ID do anel (0..63), nao a posicao na caixa.
         * Bit 6 ligado = anel temporariamente desligado; nesse estado o jogo
         * nao o trata como equipado (o E some e os efeitos param). */
        const int id = (int)rd(ctx, A_RING_ACTIVE);
        if (id < 64)
            r->ativo = id;
    }
    return validos == ORACLE_ANEIS_CAIXA_N ? 1 : 0;
}

int oracle_write_ring_box(GBContext* ctx, int pos, int id)
{
    if (!ctx || !ctx->wram) return 0;
    if (pos < 0 || pos >= ORACLE_ANEIS_CAIXA_N) return 0;
    if (id != 0xFF && (id < 0 || id >= 64)) return 0;
    ctx->wram[(A_RING_BOX - 0xC000) + pos] = (uint8_t)id;
    return 1;
}

int oracle_write_ring_active(GBContext* ctx, int id)
{
    if (!ctx || !ctx->wram) return 0;
    if (id == -1) {
        ctx->wram[A_RING_ACTIVE - 0xC000] = 0xFF;
        return 1;
    }
    if (id < 0 || id >= 64) return 0;
    ctx->wram[A_RING_ACTIVE - 0xC000] = (uint8_t)id;
    return 1;
}

int oracle_menu_original_aberto(GBContext* ctx)
{
    return rd(ctx, 0xCBCB) != 0;
}

int oracle_hud_topo_visivel(GBContext* ctx)
{
#if ORACLE_JOGO
    /* Seasons: o HUD de cima continua o original. Os cartoes X/Y do port sao
     * so do Ages nesta frente, e os enderecos abaixo sao do mapa do Ages. */
    (void)ctx;
    return 0;
#else
    if (!ctx || !ctx->wram) return 0;
    if (rd(ctx, A_GAME_STATE) != 2) return 0;
    if (rd(ctx, 0xCBE7) != 0) return 0;
    if (rd(ctx, 0xCBCB) != 0) return 0;
    return 1;
#endif
}

int oracle_estado_jogo(GBContext* ctx)
{
    return (int)rd(ctx, A_GAME_STATE);
}

/* Escrita usada so logo depois de gb_context_reset: o WRAM nao e limpo no
 * reset do port, e sem zerar wGameState o portao da tela de baixo le o 2 da
 * partida anterior e acha que o jogo continua. O proprio init do jogo zera
 * essa regiao; aqui so antecipamos o mesmo valor inicial (0) para o portao
 * nao decidir com RAM velha. Aceita apenas os estados que runGameLogic
 * conhece (0..3). */
int oracle_write_estado_jogo(GBContext* ctx, int estado)
{
    if (!ctx || !ctx->wram) return 0;
    if (estado < 0 || estado > 3) return 0;
    ctx->wram[A_GAME_STATE - 0xC000] = (uint8_t)estado;
    return 1;
}

static int ler_rupees(GBContext* ctx)
{
    const int baixo = bcd2bin(rd(ctx, A_RUPEES_LO));
    const int alto  = bcd2bin(rd(ctx, A_RUPEES_LO + 1));
    if (baixo < 0 || alto < 0) return -1;
    return alto * 100 + baixo;
}

static int contar_aneis(GBContext* ctx)
{
    int n = 0;
    for (int i = 0; i < A_RINGS_LEN; ++i) {
        uint8_t b = rd(ctx, (uint16_t)(A_RINGS + i));
        while (b) { n += b & 1; b >>= 1; }
    }
    return n;
}

/* --- MAPA DA DUNGEON ----------------------------------------------------
 *
 * FONTE DOS DADOS
 *   w2DungeonLayout (wram.s: "$dc00", "dsb $100") guarda o layout de TODOS
 *   os andares da dungeon atual: 0x40 bytes por andar, 8 linhas de 8 bytes.
 *   Cada byte e o numero da sala naquela celula, 0x00 = parede/vazio.
 *   getDungeonLayoutAddress (bank0.s) faz wDungeonFloor * 0x40 + base, o
 *   que confirma o passo de 0x40 por andar.
 *
 *   O bloco mora no WRAM bancado ($D000-$DFFF) e o jogo troca o banco
 *   antes de usar (loadDungeonLayout_b01 grava $02 em SVBK), entao aqui o
 *   endereco e tratado como offset linear no vetor ctx->wram:
 *       banco * 0x1000 + (0xDC00 - 0xD000) + andar * 0x40
 *   O banco 2 e o esperado; se o bloco nao passar na conferencia, os outros
 *   bancos sao varridos e o que passar fica em cache. Isso e o que permite
 *   descobrir no aparelho que o banco mudou, em vez de desenhar lixo.
 *
 *   Sala visitada: bit 4 ($10, ROOMFLAG_VISITED) do byte da sala em
 *   wGroup4RoomFlags ($c900) ou wGroup5RoomFlags ($ca00). O jogo liga esse
 *   bit ao entrar na sala (setVisitedRoomFlag em bank0.s). Qual dos dois
 *   vetores vale: wDungeonFlagsAddressH ($cc3d), copia do byte 0 de
 *   dungeonData, que so pode ser $C9 ou $CA.
 *
 *   Mapa obtido: bitset wDungeonMaps ($c686 Ages, $c67e Seasons),
 *   1 bit por dungeon.
 *
 *   Nome do andar: tabela do proprio jogo (dungeonMapFloorNameTiles em
 *   bank2.s) = B3, B2, B1, F1..F8, indexada por wDungeonMapBaseFloor +
 *   wDungeonFloor.
 */
#define MAPA_BYTES_ANDAR   0x40
#define MAPA_OFF_NO_BANCO  0xC00     /* 0xDC00 - 0xD000 */
#define MAPA_BANCO_ESPERADO 2
#define WRAM_TAM_LINEAR    0x8000

static uint8_t rd_lin(GBContext* ctx, int off)
{
    if (!ctx || !ctx->wram) return 0;
    if (off < 0 || off >= WRAM_TAM_LINEAR) return 0;
    return ctx->wram[off];
}

/* O bloco de 0x40 bytes parece um andar? Exige que a sala atual apareca e
 * que nenhum numero de sala se repita (a tabela do jogo nao repete). Isso
 * derruba quase todo falso positivo de lixo de WRAM. */
static int bloco_parece_andar(GBContext* ctx, int off, int sala)
{
    uint8_t bits[32];
    int salas = 0, achou = 0;

    memset(bits, 0, sizeof(bits));
    for (int i = 0; i < MAPA_BYTES_ANDAR; ++i) {
        const int v = rd_lin(ctx, off + i);
        if (v == 0) continue;
        if (bits[v >> 3] & (1u << (v & 7))) return 0;   /* sala repetida */
        bits[v >> 3] = (uint8_t)(bits[v >> 3] | (1u << (v & 7)));
        ++salas;
        if (v == sala) achou = 1;
    }
    return achou && salas > 0;
}

int oracle_read_map(GBContext* ctx, hud_map_t* m)
{
    static int banco_cache = -1;

    if (!m) return 0;
    memset(m, 0, sizeof(*m));
    m->layout_bank   = -1;
    m->layout_offset = -1;

    if (!ctx || !ctx->wram) return 0;

    const int dungeon = (int)rd(ctx, A_DUNGEON);
    const int andar   = (int)rd(ctx, A_DUN_FLOOR);
    const int andares = (int)rd(ctx, A_DUN_FLOORS);
    const int base    = (int)rd(ctx, A_DUN_BASE);
    const int flags_h = (int)rd(ctx, A_DUN_FLAGSH);
    const int sala    = (int)rd(ctx, A_ROOM);

    /* Portao de sanidade: 0xFF e overworld, e o resto do bloco so e
     * confiavel depois que o jogo carregou a dungeon. */
    if (dungeon < 0 || dungeon > 0x0F) return 0;
    if (andares < 1 || andares > 8) return 0;
    if (andar < 0 || andar >= andares) return 0;
    if (flags_h != 0xC9 && flags_h != 0xCA) return 0;

    const int off_no_banco = MAPA_OFF_NO_BANCO + andar * MAPA_BYTES_ANDAR;
    int banco = -1, off = -1;

    if (banco_cache >= 0) {
        const int cand = banco_cache * 0x1000 + off_no_banco;
        if (bloco_parece_andar(ctx, cand, sala)) { banco = banco_cache; off = cand; }
    }
    if (banco < 0) {
        const int cand = MAPA_BANCO_ESPERADO * 0x1000 + off_no_banco;
        if (bloco_parece_andar(ctx, cand, sala)) {
            banco = MAPA_BANCO_ESPERADO;
            off = cand;
        }
    }
    for (int b = 1; b < 8 && banco < 0; ++b) {
        const int cand = b * 0x1000 + off_no_banco;
        if (bloco_parece_andar(ctx, cand, sala)) { banco = b; off = cand; }
    }
    if (banco < 0) return 0;
    banco_cache = banco;

    m->valid         = 1;
    m->dungeon       = dungeon;
    m->layout_bank   = banco;
    m->layout_offset = off;
    m->floor_index   = andar;
    m->floor_count   = andares;
    m->floor_base    = base;
    m->room_id       = sala;

    const int base_flags = flags_h << 8;   /* $c900 ou $ca00 */
    for (int i = 0; i < 64; ++i) {
        const int v = rd_lin(ctx, off + i);
        m->cells[i] = (uint8_t)v;
        if (v == 0) {
            m->state[i] = 0;
        } else if (v == sala) {
            m->state[i] = 2;               /* sala atual */
        } else {
            m->state[i] = (rd(ctx, (uint16_t)(base_flags + v)) & 0x10) ? 1 : 0;
        }
    }

    {
        static const char* const nomes[11] = {
            "B3", "B2", "B1", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8"
        };
        int nome = base + andar;
        if (nome < 0) nome = 0;
        if (nome > 10) nome = 10;
        snprintf(m->floor_name, sizeof(m->floor_name), "%s", nomes[nome]);
    }

    m->has_map_item = (rd(ctx, (uint16_t)(A_DUN_MAPS + (dungeon >> 3)))
                       >> (dungeon & 7)) & 1;
    return 1;
}

/* --- MAPA DO OVERWORLD --------------------------------------------------
 *
 * FONTE DOS DADOS
 *   Tamanho do mundo (constants/common/other.s): 14x14 salas no Ages,
 *   16x16 no Seasons, 11x8 na Subrosia. Mesmo assim o indice da sala anda
 *   sempre em passo 16: mapMenu_drawSpriteAtRoomIndex (bank2.s) posiciona o
 *   icone com coluna = sala & $0F e linha = (sala >> 4), e
 *   mapGetRoomIndexWithoutUnusedColumns desconta 2 colunas por linha no
 *   Ages (16 - 2 = 14) e 5 na Subrosia (16 - 5 = 11). Ou seja: celula da
 *   grade = linha * 16 + coluna, e a sala atual e wActiveRoom.
 *
 *   Visitada: bit 4 ($10) do byte da sala no vetor de flags daquela era,
 *   o mesmo bit que mapMenu_checkRoomVisited testa para desenhar o icone no
 *   mapa do jogo. A era vem do grupo, pela tabela do proprio jogo
 *   (flagLocationGroupTable): grupo par -> $C700, grupo impar -> $C800.
 *   Grupos 4 a 7 sao de dungeon e nao caem aqui (wDungeonIndex != $FF).
 *
 *   Limite conhecido: no Ages, os 6 ultimos bytes do vetor do passado
 *   ($C8F0-$C8F5) sao reaproveitados como wVinePositions, entao no passado
 *   essas 6 salas ficam como desconhecidas em vez de darem falso positivo.
 */
int oracle_read_worldmap(GBContext* ctx, hud_world_t* wm)
{
    if (!wm) return 0;
    memset(wm, 0, sizeof(*wm));
    wm->window_x = -1;
    wm->window_y = -1;

    if (!ctx || !ctx->wram) return 0;

    const int dungeon = (int)rd(ctx, A_DUNGEON);
    const int grupo   = (int)rd(ctx, A_GROUP);
    const int sala    = (int)rd(ctx, A_ROOM);

    /* Mundo x dungeon nao se decide pelo byte de dungeon sozinho: ele fica em
     * $00 durante a abertura e so vira $FF quando a cena inicial termina
     * (medido no PyBoy em 11/12/2026: $00 na entrada do jogo, $FF depois).
     * Exigir $FF deixava a aba MAPA dizendo "SEM MAPA NESTA SALA" na sala onde
     * o jogo comeca, que e de mundo (ROOM 138 no Ages). $00 entra como "ainda
     * nao marcado"; qualquer outra dungeon e recusada, e o grupo 4 a 7 tambem
     * recusa, entao o mapa do andar continua tendo prioridade onde deve. */
    if (dungeon != 0xFF && dungeon != 0x00) return 0;
    if (grupo < 0 || grupo > 3) return 0;

    const int era  = grupo & 1;
    const int base = era ? A_FLAGS_ERA1 : A_FLAGS_ERA0;
    uint8_t visitada[256];
    int total = 0;

    for (int i = 0; i < 256; ++i) {
        int v = rd(ctx, (uint16_t)(base + i));
#if !defined(ORACLE_GAME_SEASONS)
        /* Ages: no passado, $C8F0-$C8F5 sao as posicoes das vinhas. */
        if (era && i >= 0xF0 && i <= 0xF5) v = 0;
#endif
        visitada[i] = (uint8_t)((v & 0x10) ? 1 : 0);
        if (visitada[i]) ++total;
    }

    const int x = sala & 0x0F;
    const int y = (sala >> 4) & 0x0F;
    const int meio = HUD_WORLD_JANELA / 2;
    int wx = x - meio;
    int wy = y - meio;

    if (wx < 0) wx = 0;
    if (wx > 16 - HUD_WORLD_JANELA) wx = 16 - HUD_WORLD_JANELA;
    if (wy < 0) wy = 0;
    if (wy > 16 - HUD_WORLD_JANELA) wy = 16 - HUD_WORLD_JANELA;

    wm->valid         = 1;
    wm->group         = grupo;
    wm->era           = era;
    wm->room_id       = sala;
    wm->x             = x;
    wm->y             = y;
    wm->window_x      = wx;
    wm->window_y      = wy;
    wm->visited_total = total;

#if defined(ORACLE_GAME_SEASONS)
    snprintf(wm->era_name, sizeof(wm->era_name), "%s", era ? "SUBROSIA" : "MUNDO");
#else
    snprintf(wm->era_name, sizeof(wm->era_name), "%s", era ? "PASSADO" : "PRESENTE");
#endif

    for (int j = 0; j < HUD_WORLD_JANELA; ++j) {
        for (int i = 0; i < HUD_WORLD_JANELA; ++i) {
            const int cx = wx + i;
            const int cy = wy + j;
            int st = visitada[cy * 16 + cx];
            if (cx == x && cy == y) st = 2;   /* sala atual, sempre marcada */
            wm->state[j * HUD_WORLD_JANELA + i] = (uint8_t)st;
        }
    }

    return 1;
}

/* Log de uma linha por troca de anel equipado (posicao na caixa e id lido).
 * Fica no arquivo de estado, e nao no da plataforma, porque e aqui que os
 * enderecos de cada jogo existem. */
static void log_anel(int id)
{
    static int ultimo_id = -2;
    if (id == ultimo_id) return;
    ultimo_id = id;
    printf("gbrt/3ds: anel: id %d\n", id);
}

int oracle_read_hud_state(GBContext* ctx, hud_state_t* st)
{    if (!st) return 0;

    st->hearts_current = -1;
    st->hearts_max     = -1;
    st->rupees         = -1;
    st->item_id        = -1;
    st->ring_count     = -1;
    st->ring_id        = -1;
    st->jogo           = ORACLE_JOGO;
    st->room_id        = -1;
    st->dungeon_map    = 0;
    st->area_name[0]   = '\0';
    memset(&st->map, 0, sizeof(st->map));
    st->map.layout_bank   = -1;
    st->map.layout_offset = -1;
    memset(&st->world, 0, sizeof(st->world));
    st->world.window_x = -1;
    st->world.window_y = -1;

    if (!ctx || !ctx->wram) return 0;

    const int q_cur = (int)rd(ctx, A_HEARTS_CUR);   /* quartos de coracao */
    const int q_max = (int)rd(ctx, A_HEARTS_MAX);

    /* Portao de sanidade: antes de o jogo inicializar, o WRAM e lixo e um
     * HUD cheio de numero aleatorio e pior que um HUD zerado. Vida maxima
     * plausivel no jogo: de 3 a 20 coracoes (0x0C a 0x50 quartos). */
    if (q_max < 0x0C || q_max > 0x50) return ORACLE_HUD_LIDO;

    /* quartos -> coracoes cheios. Divisao inteira, igual ao que o jogo faz:
     * com 0x0E (14 quartos) a tela do jogo desenha 3 coracoes, nao 3 e meio
     * (medido no PyBoy em 11/12/2026 escrevendo no WRAM e lendo a tela).
     * Arredondar para cima mostraria um coracao a mais do que o jogador tem. */
    int hmax = q_max / 4;
    int hcur = q_cur / 4;
    if (hmax < 1) hmax = 1;
    if (hmax > 20) hmax = 20;
    if (hcur < 0) hcur = 0;
    if (hcur > hmax) hcur = hmax;
    st->hearts_max     = hmax;
    st->hearts_current = hcur;

    int rup = ler_rupees(ctx);
    if (rup >= 0) st->rupees = rup > 999 ? 999 : rup;

    const int item_a = (int)rd(ctx, A_ITEM_A);
    if (item_a >= 0 && item_a <= 0x1F) st->item_id = item_a;

    const int aneis = contar_aneis(ctx);
    if (aneis >= 0 && aneis <= 64) st->ring_count = aneis > 99 ? 99 : aneis;

    /* Anel equipado: wActiveRing guarda o ID (0..63), ou $FF quando nao ha
     * anel. O bit 6 desliga o anel sem apagar o ID; nesse estado o jogo nao o
     * trata como equipado (o "E" some e os efeitos param). Prova em
     * code__bank2.s:4555-4567 (ringMenu_selectRing): o byte ativo e comparado
     * com box[posicao] e o ID escolhido e gravado de volta. A posicao na caixa
     * e so o cursor; nao serve para descobrir o anel. A contagem acima usa o
     * bitfield wRingsObtained, que nao diz qual esta no dedo. */
    {
        const int id = (int)rd(ctx, A_RING_ACTIVE);
        if (id >= 0 && id < 64) st->ring_id = id;
        /* Uma linha por troca: e a evidencia, tambem no aparelho, de qual byte
         * o port leu e qual anel saiu dele. Sem isso, "ANEL NENHUM" na tela nao
         * distingue "caixa vazia" de "endereco errado". */
        log_anel(id);
    }

    st->room_id = (int)rd(ctx, A_ROOM);

    const int dungeon = (int)rd(ctx, A_DUNGEON);
    const int grupo   = (int)rd(ctx, A_GROUP);

    /* Mesma regra do oracle_read_worldmap: grupo 4 a 7 e dungeon, 0 a 3 e
     * mundo, e o byte de dungeon em $00 e "ainda nao marcado" (abertura do
     * jogo), nao dungeon 0. Decidir so por ele fazia a aba MAPA mostrar
     * "SEM MAPA NESTA SALA" numa sala de mundo nos primeiros minutos. */
    st->dungeon_map = (grupo > 3 || (dungeon != 0xFF && dungeon != 0x00)) ? 1 : 0;
    if (st->dungeon_map) oracle_read_map(ctx, &st->map);
    else                 oracle_read_worldmap(ctx, &st->world);

    /* Nome da area: nao existe variavel de RAM com o nome. O jogo guarda
     * um indice de texto em tabela de ROM (mapTextAndPopups.s), entao aqui
     * montamos um rotulo a partir do grupo e da dungeon, nao o nome oficial. */
#if defined(ORACLE_GAME_SEASONS)
    static const char* const estacoes[4] = { "PRIMAVERA", "VERAO", "OUTONO", "INVERNO" };
    const int est = (int)rd(ctx, A_SEASON);
    const char* nome_est = (est >= 0 && est < 4) ? estacoes[est] : "-";
#endif
    if (st->dungeon_map) {
        snprintf(st->area_name, sizeof(st->area_name), "DUNGEON %d", dungeon);
    } else {
#if defined(ORACLE_GAME_SEASONS)
        snprintf(st->area_name, sizeof(st->area_name), "%s G%d", nome_est, grupo);
#else
        snprintf(st->area_name, sizeof(st->area_name), "%s GRUPO %d", NOME_JOGO, grupo);
#endif
    }

    return ORACLE_HUD_LIDO | ORACLE_HUD_LIDO_OK;
}

void oracle_diag_abertura(GBContext* ctx, oracle_diag_t* d)
{
    if (!d) return;
    memset(d, 0, sizeof(*d));

    if (!ctx || !ctx->wram) {
        d->vida_cur = -1;
        d->vida_max = -1;
        return;
    }

    d->vida_cur  = (int)rd(ctx, A_HEARTS_CUR);
    d->vida_max  = (int)rd(ctx, A_HEARTS_MAX);
    d->rupees_lo = (int)rd(ctx, A_RUPEES_LO);
    d->rupees_hi = (int)rd(ctx, (uint16_t)(A_RUPEES_LO + 1));
    d->grupo     = (int)rd(ctx, A_GROUP);
    d->sala      = (int)rd(ctx, A_ROOM);
    d->dungeon   = (int)rd(ctx, A_DUNGEON);
    d->item_a    = (int)rd(ctx, A_ITEM_A);
    d->item_b    = (int)rd(ctx, A_ITEM_B);
    d->anel      = (int)rd(ctx, A_RING_ACTIVE);
    d->estado_jogo = (int)rd(ctx, A_GAME_STATE);
}
