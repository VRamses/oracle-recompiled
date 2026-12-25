/*
 * hud_i18n.h - text of the BOTTOM screen in more than one language.
 *
 * Why it exists: the port is published in English, but the person playing may
 * prefer the labels in Portuguese. Every visible label of the HUD and of the
 * tab screen goes through hud_str(), so switching the language redraws the
 * next frame with no recompile and no restart.
 *
 * Like the rest of hud/, this file has no libctru and no ROM: the language is
 * a plain int, and the caller (platform_3ds.c) is the one that reads and
 * writes the config file on the SD card.
 *
 * English is the default (HUD_LANG_EN == 0), so a fresh install with no config
 * file shows English.
 *
 * Font note: the embedded 8x8 font only has 0-9 A-Z, space, colon, hyphen,
 * slash, apostrophe and dot. Every string below stays inside that set, in
 * upper case; accented Portuguese letters would be drawn as blanks.
 */

#ifndef HUD_I18N_H
#define HUD_I18N_H

#define HUD_LANG_EN 0
#define HUD_LANG_PT 1
#define HUD_LANG_TOTAL 2

/* One id per visible text. Grouped by screen, in the order the screens use
 * them, because that keeps the table in hud_i18n.c easy to audit. */
enum {
    /* --- bottom screen, top strip and counters (hud.c, hud_itens.c) ------ */
    HUD_T_HEARTS = 0,     /* "HEARTS 07/08"                                  */
    HUD_T_HEARTS_NONE,    /* "HEARTS --/--"                                  */
    HUD_T_RUPEES,         /* "RUPEES 123"                                    */
    HUD_T_RUPEES_UNREAD,  /* "RUPEES ---"  (WRAM not read yet)               */
    HUD_T_RINGS,          /* "RINGS 12"                                      */
    HUD_T_RINGS_UNREAD,   /* "RINGS --"                                      */
    HUD_T_FPS,            /* "FPS 60"                                        */

    /* --- dungeon map (hud.c, hud_itens.c) -------------------------------- */
    HUD_T_MAP_NONE,       /* "MAP --"                                        */
    HUD_T_MAP,            /* "MAP YES" / "MAP NO"                            */
    HUD_T_YES,
    HUD_T_NO,
    HUD_T_FLOOR,          /* "FLOOR B1"                                      */
    HUD_T_FLOOR_COUNT,    /* "FLOOR 1/8"                                     */
    HUD_T_ROOMS_COUNT,    /* "ROOMS 12/40"                                   */
    HUD_T_ROOMS_SEEN,     /* "SEEN 12"                                       */
    HUD_T_FLOORS_ONE,     /* "SINGLE FLOOR"                                  */
    HUD_T_FLOORS_MANY,    /* "3 FLOORS"                                      */
    HUD_T_LEGEND_SEEN,    /* legend: room already visited                    */
    HUD_T_LEGEND_NEW,     /* legend: room not visited yet                    */
    HUD_T_LEGEND_YOU,     /* legend: the room you are in                     */

    /* --- overworld map (hud.c, hud_itens.c) ------------------------------ */
    HUD_T_COL_ROW,        /* "COL 7 ROW 3"                                   */
    HUD_T_ROOM,           /* "ROOM 123"                                      */
    HUD_T_NO_MAP_HERE,    /* "NO MAP IN THIS ROOM"                           */

    /* --- ring line (hud.c, hud_itens.c) ---------------------------------- */
    HUD_T_RING,           /* "RING  Friendship Ring"                         */
    HUD_T_NONE,           /* "NONE"                                          */

    /* --- footer telemetry (hud.c) ---------------------------------------- */
    HUD_T_TELEMETRY,      /* "FPS 60 FRAME 00123 BNK 2 DROP 0"               */

    /* --- tabs (hud_itens.c) ---------------------------------------------- */
    HUD_T_TAB_ITEMS,
    HUD_T_TAB_MAP,
    HUD_T_TAB_SAVE,
    HUD_T_TAB_CONFIG,

    /* --- status line (hud_itens.c) --------------------------------------- */
    HUD_T_PICK_ITEM,      /* "SELECT AN ITEM"                                */
    HUD_T_SLOT_EMPTY,     /* "SLOT 03 EMPTY"                                 */
    HUD_T_LR_CHANGES,     /* "L OR R CHANGES TAB"                            */
    HUD_T_TAP_SAVE,       /* "TAP SAVE NOW"                                  */
    HUD_T_NO_TOUCH,       /* "NO TOUCH"                                      */
    HUD_T_EMPTY,          /* "EMPTY"                                         */
    HUD_T_EQUIP,          /* "EQUIP"                                         */

    /* --- save tab (hud_itens.c) ------------------------------------------ */
    HUD_T_SRAM_BYTES,     /* "SRAM 8192 BYTES"                               */
    HUD_T_SRAM_UNKNOWN,   /* "SRAM UNKNOWN"                                  */
    HUD_T_LAST_SAVE,      /* "LAST SAVE 21:34"                               */
    HUD_T_LAST_SAVE_NONE, /* "LAST SAVE NONE"                                */
    HUD_T_SAVED_PENDING,  /* "SAVED 3 PENDING 0"                             */
    HUD_T_SAVE_NOW,       /* big card                                          */
    HUD_T_TO_SD_CARD,     /* small line under the big card                    */
    HUD_T_SAVE_NOTE_1,    /* the four lines under the card                    */
    HUD_T_SAVE_NOTE_2,
    HUD_T_SAVE_NOTE_3,
    HUD_T_SAVE_NOTE_4,

    /* --- config tab (hud_itens.c) ---------------------------------------- */
    HUD_T_CFG_LANGUAGE,   /* "LANGUAGE"                                       */
    HUD_T_CFG_AUDIO,      /* "AUDIO QUALITY"                                  */
    HUD_T_CFG_PAN,        /* "STEREO PAN"                                     */
    HUD_T_CFG_KEYS,       /* which keys change audio, on the CONFIG tab       */
    HUD_T_CFG_ON,         /* "ON"                                             */
    HUD_T_CFG_OFF,        /* "OFF"                                            */
    HUD_T_CFG_TAP_LANG,   /* status bar hint (max 20 chars, see hud_itens)     */
    HUD_T_CFG_SAVED,      /* "SAVED TO SD CARD"                              */
    HUD_T_CFG_NOT_SAVED,  /* "SD CARD REFUSED THE WRITE"                     */
    HUD_T_CFG_FILE,       /* "CONFIG FILE"                                   */

    /* --- boot log panel (hud_log.c) -------------------------------------- */
    HUD_T_LOG_TITLE,      /* "BOOT LOG"                                       */
    HUD_T_LOG_EMPTY,      /* "NO LINES: BOOT DID NOT GET HERE"                */
    HUD_T_LOG_CARD_OK,    /* "CARD OK: ALSO IN GBRT-BOOT.LOG"                 */
    HUD_T_LOG_CARD_FAIL,  /* "CARD REFUSED THE WRITE: SCREEN ONLY"            */
    HUD_T_LOG_GOES_AWAY,  /* "GOES AWAY IN 10 S, OR ON TOUCH"                 */

    /* --- backend status messages (platform_3ds.c) ------------------------ */
    /* They show up in the golden line of the status bar, so they are user
     * text like any other and follow the selected language. */
    HUD_T_ST_AUDIO_ON,    /* Y pressed, filter on                            */
    HUD_T_ST_AUDIO_OFF,   /* Y pressed, filter off                           */
    HUD_T_ST_PAN_ON,      /* X pressed, pan on                               */
    HUD_T_ST_PAN_OFF,     /* X pressed, pan off                              */

    /* --- menu novo do Ages (hud_ages.c) ---------------------------------- */
    HUD_T_AGES_RINGS,     /* "RINGS" / "ANEIS"                               */
    HUD_T_AGES_PAUSE,     /* "PAUSE" / "PAUSA"                               */
    HUD_T_AGES_CONTINUE,  /* "CONTINUE" / "CONTINUAR"                        */
    HUD_T_AGES_QUIT,      /* "QUIT" / "SAIR"                                 */
    HUD_T_AGES_NO_RING,   /* "NO RING" / "SEM ANEL"                          */
    HUD_T_AGES_ACTIVE,    /* "ACTIVE" / "ATIVO"                              */
    HUD_T_AGES_PAGE,      /* "PAGE %d/%d"                                    */
    HUD_T_AGES_TAP_EQUIP, /* "TAP TO EQUIP"                                  */
    HUD_T_AGES_ASSIGN,    /* "X/Y ASSIGN"                                    */
    HUD_T_AGES_NO_SAVE,   /* "QUIT DOES NOT SAVE"                            */
    HUD_T_AGES_SAVE_HINT, /* "SAVE: START+SELECT"                            */
    HUD_T_AGES_QUIT_CONF, /* "QUIT WITHOUT SAVING?"                          */
    HUD_T_AGES_YES_NO,    /* "A YES  B NO"                                   */
    HUD_T_AGES_HINT,      /* "A:EQUIP X/Y:PAGE SEL:ITEMS"                    */
    HUD_T_AGES_CFG_HINT,  /* "D-PAD CHANGES  B BACK"                         */
    HUD_T_AGES_RING_COUNT,/* "RINGS %d"                                      */
    HUD_T_AGES_NO_RINGS,  /* "NO RINGS YET"                                  */
    HUD_T_AGES_BOX,       /* "BOX" / "CAIXA"                                 */
    HUD_T_AGES_EMPTY_BOX, /* "BOX EMPTY" / "CAIXA VAZIA"                     */
    HUD_T_AGES_TAP_RING,  /* "TAP A RING TO EQUIP"                           */
    HUD_T_AGES_START_SEL, /* "START+SELECT: SAVE"                            */
    HUD_T_AGES_ITEM_HINT, /* "X:SET X  Y:SET Y  TAP:CARD  SEL:RINGS"          */
    HUD_T_AGES_PREV,      /* "PREV" / "ANT"                                  */
    HUD_T_AGES_NEXT,      /* "NEXT" / "PROX"                                 */
    HUD_T_AGES_CLOSE,     /* "CLOSE" / "FECHAR"                              */
    HUD_T_AGES_INFO,      /* "INFO" / "INFO"                                 */

    /* --- GEAR (visao geral somente leitura) ------------------------------ */
    HUD_T_AGES_GEAR,      /* "GEAR" / "GEAR"                                 */
    HUD_T_AGES_EQUIPMENT, /* "EQUIPMENT" / "EQUIPAMENTO"                     */
    HUD_T_AGES_PROGRESS,  /* "PROGRESS" / "PROGRESSO"                        */
    HUD_T_AGES_HEARTS,    /* "HEARTS" / "CORACOES"                           */
    HUD_T_AGES_ESSENCES,  /* "ESSENCES" / "ESSENCIAS"                        */
    HUD_T_AGES_HEART_PIECES, /* "PIECES" / "PECAS" (pecas de coracao)        */
    HUD_T_AGES_SWORD,     /* "SWORD" / "ESPADA"                              */
    HUD_T_AGES_SHIELD,    /* "SHIELD" / "ESCUDO"                             */

    /* --- CAMPO (mapa compacto, fora do menu) ----------------------------- */
    HUD_T_AGES_NO_MAP,    /* "NO MAP" / "SEM MAPA"                           */
    HUD_T_AGES_IN_ROOM,   /* "IN THIS ROOM" / "NESTA SALA"                   */

    HUD_T_TOTAL
};

/* Current language: HUD_LANG_EN or HUD_LANG_PT. Out of range is clamped. */
int hud_lang_get(void);

/* Sets the language for the next frame. Anything else falls back to English.
 * Returns the language actually stored. */
int hud_lang_set(int lang);

/* Text id in the current language. Unknown id and NULL text both fall back to
 * "?" so a screen never draws a null pointer. */
const char* hud_str(int id);

/* "EN" or "PT", for the config tab and for the config file. */
const char* hud_lang_code(int lang);

/* Parses "en", "EN", "pt", "PT", "pt-br" and the like. Returns HUD_LANG_EN
 * when it does not recognize the text, because English is the default. */
int hud_lang_from_code(const char* code);

#endif /* HUD_I18N_H */
