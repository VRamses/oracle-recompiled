/*
 * hud_i18n.c - the table behind hud_i18n.h.
 *
 * One row per text id, one column per language, English first because it is
 * the default. Everything here is upper case and inside the character set of
 * the embedded 8x8 font (0-9 A-Z, space, colon, hyphen, slash, apostrophe,
 * dot), so no label turns into blanks on the device.
 *
 * Portuguese keeps the words the port used before the language selector
 * existed, so anyone upgrading from the Portuguese-only build sees the same
 * screen after switching to PT.
 */

#include "hud_i18n.h"

#include <string.h>

static int g_lang = HUD_LANG_EN;

#define EN  HUD_LANG_EN
#define PT  HUD_LANG_PT

/* { english, portuguese } per id, in the same order as the enum. */
static const char* const g_texto[HUD_T_TOTAL][HUD_LANG_TOTAL] = {
    /* top strip / counters */
    [HUD_T_HEARTS]        = { "HEARTS %d/%d", "COR %d/%d" },
    [HUD_T_HEARTS_NONE]   = { "HEARTS --/--", "COR --/--" },
    [HUD_T_RUPEES]        = { "RUPEES %03d", "RUPIAS %03d" },
    [HUD_T_RUPEES_UNREAD] = { "RUPEES ---", "RUPIAS ---" },
    [HUD_T_RINGS]         = { "RINGS %02d", "ANEIS %02d" },
    [HUD_T_RINGS_UNREAD]  = { "RINGS --", "ANEIS --" },
    [HUD_T_FPS]           = { "FPS %d", "FPS %d" },

    /* dungeon map */
    [HUD_T_MAP_NONE]      = { "MAP --", "MAPA --" },
    [HUD_T_MAP]           = { "MAP %s", "MAPA %s" },
    [HUD_T_YES]           = { "YES", "SIM" },
    [HUD_T_NO]            = { "NO", "NAO" },
    [HUD_T_FLOOR]         = { "FLOOR %s", "ANDAR %s" },
    [HUD_T_FLOOR_COUNT]   = { "FLOOR %d/%d", "ANDAR %d/%d" },
    [HUD_T_ROOMS_COUNT]   = { "ROOMS %d/%d", "SALAS %d/%d" },
    [HUD_T_ROOMS_SEEN]    = { "SEEN %d", "VISTAS %d" },
    [HUD_T_FLOORS_ONE]    = { "SINGLE FLOOR", "DE 1 ANDAR" },
    [HUD_T_FLOORS_MANY]   = { "%d FLOORS", "DE %d ANDARES" },
    [HUD_T_LEGEND_SEEN]   = { "SEEN", "VISTA" },
    [HUD_T_LEGEND_NEW]    = { "NEW", "NOVA" },
    [HUD_T_LEGEND_YOU]    = { "YOU", "VOCE" },

    /* overworld map */
    [HUD_T_COL_ROW]       = { "COL %d ROW %d", "COL %d LIN %d" },
    [HUD_T_ROOM]          = { "ROOM %03d", "ROOM %03d" },
    [HUD_T_NO_MAP_HERE]   = { "NO MAP IN THIS ROOM", "SEM MAPA NESTA SALA" },

    /* ring line */
    [HUD_T_RING]          = { "RING", "ANEL" },
    [HUD_T_NONE]          = { "NONE", "NENHUM" },

    /* footer telemetry */
    [HUD_T_TELEMETRY]     = { "FPS %02d FRAME %05u BNK %d DROP %u",
                              "FPS %02d QUADRO %05u BNK %d DROP %u" },

    /* tabs */
    [HUD_T_TAB_ITEMS]     = { "ITEMS", "ITENS" },
    [HUD_T_TAB_MAP]       = { "MAP", "MAPA" },
    [HUD_T_TAB_SAVE]      = { "SAVE", "SALVAR" },
    [HUD_T_TAB_CONFIG]    = { "CONFIG", "AJUSTES" },

    /* status line */
    [HUD_T_PICK_ITEM]     = { "SELECT AN ITEM", "ESCOLHA UM ITEM" },
    [HUD_T_SLOT_EMPTY]    = { "SLOT %02d EMPTY", "SLOT %02d VAZIO" },
    [HUD_T_LR_CHANGES]    = { "L OR R CHANGES TAB", "L OU R TROCA DE ABA" },
    [HUD_T_TAP_SAVE]      = { "TAP SAVE NOW", "TOQUE EM GRAVAR" },
    [HUD_T_NO_TOUCH]      = { "NO TOUCH", "SEM TOQUE" },
    [HUD_T_EMPTY]         = { "EMPTY", "VAZIO" },
    [HUD_T_EQUIP]         = { "EQUIP", "EQUIPAR" },

    /* save tab */
    [HUD_T_SRAM_BYTES]    = { "SRAM %d BYTES", "SRAM %d BYTES" },
    [HUD_T_SRAM_UNKNOWN]  = { "SRAM UNKNOWN", "SRAM DESCONHECIDO" },
    [HUD_T_LAST_SAVE]     = { "LAST SAVE %s", "ULTIMO SAVE %s" },
    [HUD_T_LAST_SAVE_NONE]= { "LAST SAVE NONE", "ULTIMO SAVE NENHUM" },
    [HUD_T_SAVED_PENDING] = { "SAVED %u PENDING %d", "GRAVOU %u PENDENTE %d" },
    [HUD_T_SAVE_NOW]      = { "SAVE NOW", "GRAVAR AGORA" },
    [HUD_T_TO_SD_CARD]    = { "TO THE SD CARD", "NO CARTAO SD" },
    [HUD_T_SAVE_NOTE_1]   = { "THE CARD ABOVE WRITES NOW",
                              "O CARTAO ACIMA GRAVA AGORA" },
    [HUD_T_SAVE_NOTE_2]   = { "WITH NO WAITING", "SEM ESPERAR NADA" },
    [HUD_T_SAVE_NOTE_3]   = { "THE GAME ALSO SAVES ON ITS OWN",
                              "O JOGO SALVA SOZINHO" },
    [HUD_T_SAVE_NOTE_4]   = { "WHEN YOU SAVE IN THE START MENU",
                              "QUANDO VOCE SALVA NO START" },

    /* config tab */
    [HUD_T_CFG_LANGUAGE]  = { "LANGUAGE", "IDIOMA" },
    [HUD_T_CFG_AUDIO]     = { "AUDIO QUALITY", "QUALIDADE AUDIO" },
    [HUD_T_CFG_PAN]       = { "STEREO PAN", "PANORAMA" },
    [HUD_T_CFG_KEYS]      = { "Y AUDIO  X PAN", "Y SOM  X PANORAMA" },
    [HUD_T_CFG_ON]        = { "ON", "SIM" },
    [HUD_T_CFG_OFF]       = { "OFF", "NAO" },
    [HUD_T_CFG_TAP_LANG]  = { "TAP A BOX TO CHANGE",
                              "TOQUE A CAIXA IDIOMA" },
    [HUD_T_CFG_SAVED]     = { "SAVED TO THE SD CARD", "GRAVADO NO CARTAO SD" },
    [HUD_T_CFG_NOT_SAVED] = { "SD CARD REFUSED THE WRITE",
                              "O CARTAO SD NAO ACEITOU A ESCRITA" },
    [HUD_T_CFG_FILE]      = { "CONFIG FILE", "ARQUIVO DE CONFIGURACAO" },

    /* boot log panel */
    [HUD_T_LOG_TITLE]     = { "BOOT LOG", "LOG DE BOOT" },
    [HUD_T_LOG_EMPTY]     = { "NO LINES: BOOT DID NOT GET HERE",
                              "NENHUMA LINHA: O BOOT NAO CHEGOU AQUI" },
    [HUD_T_LOG_CARD_OK]   = { "CARD OK: ALSO IN GBRT-BOOT.LOG",
                              "CARTAO OK: TAMBEM EM GBRT-BOOT.LOG" },
    [HUD_T_LOG_CARD_FAIL] = { "CARD REFUSED THE WRITE: SCREEN ONLY",
                              "CARTAO NAO ACEITOU ESCRITA: SO A TELA" },
    [HUD_T_LOG_GOES_AWAY] = { "GOES AWAY IN 10 S OR ON TOUCH",
                              "SAI SOZINHA EM 10 S OU NO TOQUE" },

    /* backend status messages (the golden line of the status bar) */
    [HUD_T_ST_AUDIO_ON]  = { "AUDIO FILTER ON", "SOM FILTRO" },
    [HUD_T_ST_AUDIO_OFF] = { "AUDIO RAW", "SOM CRU" },
    [HUD_T_ST_PAN_ON]    = { "STEREO PAN ON", "PANORAMA LIGADO" },
    [HUD_T_ST_PAN_OFF]   = { "STEREO PAN OFF", "PANORAMA DESLIGADO" },

    /* menu novo do Ages */
    [HUD_T_AGES_RINGS]     = { "RINGS", "ANEIS" },
    [HUD_T_AGES_PAUSE]     = { "PAUSE", "PAUSA" },
    [HUD_T_AGES_CONTINUE]  = { "CONTINUE", "CONTINUAR" },
    [HUD_T_AGES_QUIT]      = { "QUIT", "SAIR" },
    [HUD_T_AGES_NO_RING]   = { "NO RING", "SEM ANEL" },
    [HUD_T_AGES_ACTIVE]    = { "ACTIVE", "ATIVO" },
    [HUD_T_AGES_PAGE]      = { "PAGE %d/%d", "PAG %d/%d" },
    [HUD_T_AGES_TAP_EQUIP] = { "TAP TO EQUIP", "TOQUE PARA EQUIPAR" },
    [HUD_T_AGES_ASSIGN]    = { "X/Y ASSIGN", "X/Y EQUIPAM" },
    [HUD_T_AGES_NO_SAVE]   = { "QUIT DOES NOT SAVE", "SAIR NAO SALVA" },
    [HUD_T_AGES_SAVE_HINT] = { "SAVE: START+SELECT", "SALVE: START+SELECT" },
    [HUD_T_AGES_QUIT_CONF] = { "QUIT WITHOUT SAVING?", "SAIR SEM SALVAR?" },
    [HUD_T_AGES_YES_NO]    = { "A YES  B NO", "A SIM  B NAO" },
    [HUD_T_AGES_HINT]      = { "A:EQUIP X/Y:PAGE SEL:ITEMS",
                               "A:EQUIP X/Y:PAG SEL:ITENS" },
    [HUD_T_AGES_CFG_HINT]  = { "D-PAD CHANGES  B BACK",
                               "CRUZETA MUDA  B VOLTA" },
    [HUD_T_AGES_RING_COUNT]= { "RINGS %d", "ANEIS %d" },
    [HUD_T_AGES_NO_RINGS]  = { "NO RINGS YET", "NENHUM ANEL AINDA" },
    [HUD_T_AGES_BOX]       = { "BOX", "CAIXA" },
    [HUD_T_AGES_EMPTY_BOX] = { "BOX EMPTY", "CAIXA VAZIA" },
    [HUD_T_AGES_TAP_RING]  = { "TAP A RING TO EQUIP",
                               "TOQUE NUM ANEL PARA EQUIPAR" },
    [HUD_T_AGES_START_SEL] = { "SAVE: START+SELECT IN GAME",
                               "SALVAR: START+SELECT NO JOGO" },
    [HUD_T_AGES_ITEM_HINT]= { "X:SET X  Y:SET Y  TAP:CARD  SEL:RINGS",
                              "X:SET X Y:SET Y TOQUE:CARTAO SEL:ANEIS" },
    [HUD_T_AGES_PREV]      = { "PREV", "ANT" },
    [HUD_T_AGES_NEXT]      = { "NEXT", "PROX" },
    [HUD_T_AGES_CLOSE]     = { "CLOSE", "FECHAR" },
    [HUD_T_AGES_INFO]      = { "INFO", "INFO" },

    /* GEAR (visao geral somente leitura) */
    [HUD_T_AGES_GEAR]        = { "GEAR", "GEAR" },
    [HUD_T_AGES_EQUIPMENT]   = { "EQUIPMENT", "EQUIPAMENTO" },
    [HUD_T_AGES_PROGRESS]    = { "PROGRESS", "PROGRESSO" },
    [HUD_T_AGES_HEARTS]      = { "HEARTS", "CORACOES" },
    [HUD_T_AGES_ESSENCES]    = { "ESSENCES", "ESSENCIAS" },
    [HUD_T_AGES_HEART_PIECES]= { "PIECES", "PECAS" },
    [HUD_T_AGES_SWORD]       = { "SWORD", "ESPADA" },
    [HUD_T_AGES_SHIELD]      = { "SHIELD", "ESCUDO" },

    /* CAMPO (mapa compacto, fora do menu) */
    [HUD_T_AGES_NO_MAP]      = { "NO MAP", "SEM MAPA" },
    [HUD_T_AGES_IN_ROOM]     = { "IN THIS ROOM", "NESTA SALA" },
};

#undef EN
#undef PT

int hud_lang_get(void)
{
    return g_lang;
}

int hud_lang_set(int lang)
{
    g_lang = (lang == HUD_LANG_PT) ? HUD_LANG_PT : HUD_LANG_EN;
    return g_lang;
}

const char* hud_str(int id)
{
    const char* s;

    if (id < 0 || id >= HUD_T_TOTAL) return "?";
    s = g_texto[id][g_lang];
    return s ? s : "?";
}

const char* hud_lang_code(int lang)
{
    return (lang == HUD_LANG_PT) ? "PT" : "EN";
}

int hud_lang_from_code(const char* code)
{
    if (!code) return HUD_LANG_EN;
    /* Only the first two letters matter, and case does not: "pt", "PT" and
     * "pt-br" all mean Portuguese. */
    if ((code[0] == 'p' || code[0] == 'P') &&
        (code[1] == 't' || code[1] == 'T'))
        return HUD_LANG_PT;
    return HUD_LANG_EN;
}
