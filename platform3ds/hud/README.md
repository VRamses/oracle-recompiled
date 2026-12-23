# Bottom screen HUD (New 2DS XL)

Renderer of the bottom screen HUD, isolated from the game and from the console: `hud.c`
receives a linear RGB565 framebuffer and a `hud_state_t` and draws the full panel.
Oracle of Ages uses `hud_ages.c` (ITEMS default, RINGS subpage, read-only GEAR,
MAP button and CONFIG; see "Ages menu" below). Oracle of Seasons still uses `hud_itens.c`, the
four-tab menu (ITEMS, MAP, SAVE and CONFIG). Both draw with their own primitives, from
`hud.c`: no libctru, no image library, no ROM. Only libc. `hud.c` includes `stdio.h`
for `snprintf` formatting only; the drawing itself never goes through stdio.

The screen is also bilingual. Every visible label goes through `hud_str()`
(`hud_i18n.c`), English is the factory default and Portuguese is the second language,
chosen on the CONFIG tab. The choice is stored in `sdmc:/3ds/oracle/hud.cfg` (which also
carries `quality`, `pan` and the backend-only `lr_swap`), and the HUD
never touches the SD card: the caller (`platform_3ds.c`) reads and writes the file and
only calls `hud_lang_get()` / `hud_lang_set()`.

The top strip of the tab screen no longer has fixed positions: hearts, rupees, rings and
FPS are drawn in sequence, each one measuring its own text first, so a language with
longer words still fits.

The test on the PC (`hud_preview.c`) generates a 24-bit 320x240 BMP for inspection.

## Files

| file | function |
|---|---|
| `hud.h` | `hud_state_t` type, the colors and the panel API: `hud_render()`, `hud_text()`, `hud_text_width()`, `hud_to_gsp_bgr8()` |
| `hud.c` | drawing of the panel, hearts, rupees, item, rings, room, area, dungeon map and overworld map. Embedded 8x8 font |
| `hud_i18n.h` / `hud_i18n.c` | text table of the whole bottom screen: one id per label, one column per language, English first. No libctru and no file access |
| `hud_cena.h` / `hud_cena.c` | synthetic scene: builds the fake WRAM, calls `oracle_read_map()`/`oracle_read_worldmap()` and fills the `hud_state_t`. Used by the PC preview **and** by the test on the device, so that both draw the same screen |
| `hud_preview.c` | test `main`: takes the two scenes from `hud_cena.c`, renders and writes `hud_preview.bmp` (dungeon) and `hud_mundo.bmp` (overworld) |
| `build-hud.sh` | compiles with the mingw64 gcc, runs it and leaves the BMPs in the folder |
| `hud_preview.bmp` | generated output (320x240, 24 bits, 230454 bytes) |
| `hud_mundo.bmp` | generated output of the overworld (same format and size) |
| `hud_itens.h` / `hud_itens.c` | Seasons four-tab menu of the bottom screen (ITEMS, MAP, SAVE, CONFIG) and shared `hud_itens_state_t`: public geometry in the .h, drawing, top strip, hit-test, navigation and the equip rule in the .c |
| `hud_ages.h` / `hud_ages.c` | Ages bottom screen: palette and design from the original Start menu; ITEMS default, RINGS as ITEMS subpage, read-only GEAR, MAP button, CONFIG, pause and exit confirmation. `HUD_AGES_TELA_PADRAO` is `HUD_AGES_ITENS` |
| `hud_ages_test.c` | host test of the Ages menu: default equals explicit ITEMS, ITEMS/GEAR/RINGS/MAP render differently, footer colors, GEAR read-only sweep, CONFIG modal, touch hit targets, RINGS paging and NO RING, pause and no ghost MAP area on the map screen |
| `hud_item_names.h` / `hud_item_names.c` | name of each item id (0 to 103), generated from `treasure.s` of the disassembly |
| `hud_item_icons.h` / `hud_item_icons.c` | 16 x 16 icon and palette of each id, generated from `spr_item_icons` and `treasureDisplayData`. Do not edit by hand |
| `hud_itens_preview.c` | `main` that writes the six menu screens: `hud_itens.bmp`, `hud_itens_seasons.bmp`, `hud_itens_mapa.bmp`, `hud_itens_salvar.bmp`, `hud_itens_config.bmp` (English) and `hud_itens_config_pt.bmp` (Portuguese) |
| `hud_ring_names.h` / `hud_ring_names.c` | name of the 64 rings of each game, generated from the `TX_3040` to `TX_307F` tables of the disassembly by `tools/generate-ring-names.mjs`. Do not edit by hand |
| `hud_itens_anel_test.c` | host test of the ring line: the 128 names draw, every name fits the width, and the rendered strip is equal to the reference text in each game |
| `hud_i18n_test.c` | host test of the text table: every id has text in both languages, every character exists in the 8x8 font, no line passes 40 characters, the placeholders of EN and PT match, the default is English and an unknown code falls back to English |
| `hud_log.h` / `hud_log.c` | boot log panel on the bottom screen: 14 lines, break at 39 columns, the newest in yellow and a footer with the card write state |
| `hud_log_test.c` | host test of the panel: 12 asserts, including nothing written outside the framebuffer and the two card footer sentences |
| `hud_log_preview.c` | `main` that writes `hud_log.bmp` (panel full) and `hud_log_sem_cartao.bmp` (card without write) |
| `hud_splash.h` / `hud_splash.c` | boot splash: the Triforce on both screens, centered and with no text, the fade and the two layouts. It knows only a linear RGB565 framebuffer and has no libctru, and the timeline is `HUD_SPLASH_MS` (2400 ms) |
| `hud_splash_preview.c` | `main` that writes `hud_splash_topo.bmp` (400x240), `hud_splash_baixo.bmp` (320x240) and `hud_splash_fade.bmp` (top screen 300 ms in) |
| `hud_test.c` | host test of `hud.c`: pixel map of the rotated conversion, order B, G, R, color per state and the text at scale. Writes `hud_test.bmp` |
| `hud_bench.c` | PC benchmark: 200 laps per tab, measured with the Windows high-resolution clock, printing microseconds per call. It includes `windows.h`, so it only builds on the host |
| `hud_itens.png`, `hud_itens_seasons.png`, `hud_itens_mapa.png`, `hud_itens_salvar.png` | PNG versions of four of the menu BMPs, kept in the folder for the documentation. The two CONFIG screens still have no PNG |

The config file `sdmc:/3ds/oracle/hud.cfg` is not created by any file in this folder. The
id, the path and the language handling live here, but the `fopen`, the `mkdir` and the
write are in `platform3ds/platform_3ds.c`, because the HUD layer has no libctru and no
filesystem.

The test on the device is `platform3ds/test/video_test.c`: it does not load a ROM, it
calls the same `hud_cena.c` from this directory and sends each frame to the bottom screen
through `gb_platform_show_hud()` (the function the game HUD uses). **R** goes to the next
state and **L** to the previous one. Among the 12 states are the dungeon scene, the
overworld scene and the ITEMS, MAP and SAVE tabs drawn with the state that
`gb_platform_itens_state()` hands over; the CONFIG tab is not one of them, and on the
device it is only exercised by the game itself, through `hud_tick()`. The images
`hud_dungeon.png` and `hud_overworld.png` in `C:\dev\out` come from these BMPs and serve
as a reference to compare with the device screenshot.

## Build

From MSYS bash, at the repository root:

```bash
bash platform3ds/hud/build-hud.sh
```

Expected output:

```
gcc: 16.2.0
mapa: valid 1, banco 2, offset 0x2C00, andar F1 1/1, mapa obtido 1
hud_render: 320x240 RGB565 (fb linear, 76800 pixels)
hud_preview.bmp: 24 bits, sem compressao, 230454 bytes
mundo: valid 1, PRESENTE, grupo 0, sala 0x74 em X 4 Y 7, vistas 15, janela 1,4
hud_mundo.bmp: 24 bits, sem compressao, 230454 bytes
bmp: hud_preview.bmp
tamanho: 230454 bytes (esperado 230454)
```

The script uses `C:/msys64/mingw64/bin/gcc.exe` (it can be changed through the `GCC`
variable) and runs the executable inside the `platform3ds/hud/` folder itself, which is
where the BMP is written. mingw64 is enough: devkitPro is not needed. The link line now
includes `hud_i18n.c`, since `hud.c` calls `hud_str()`.

## What each field draws (full panel)

Coordinates in pixels, with the origin at the top left corner. The layout was made for
320x240; the right border and the bottom border follow `w` and `h`, so a smaller
framebuffer clips instead of writing outside.

| field | drawing |
|---|---|
| `hearts_max` | number of hearts: 8x7 sprite, 10 per row, up to 2 rows, starting at (10, 10), step of 9 px |
| `hearts_current` | how many of those hearts come out full (red). The rest comes out with the gray outline only |
| `rupees` | 3 digits with a leading zero, right aligned, at (w-34, 10), golden color |
| `item_id` | 24x24 box at (12, h-40) with a 2 px frame; the id is drawn inside as a decimal number (1 digit centered, 2 digits from 10) |
| `ring_count` | 2 digits with a leading zero in the text `RINGS: nn`, right aligned at (w-12, 54), violet color |
| `ring_id` | equipped ring, from 0 to 63: label `RING` at (134, 182), name in upper case at (172, 182), violet color. `-1` (`$FF` in `wActiveRing`) draws `NONE` in a faded color |
| `jogo` | `0` = Ages, `1` = Seasons: chooses the ring name table (the two games differ only in id `$32`) |
| `room_id` | 3 digits with a leading zero in the text `ROOM: nnn`, at (12, 54) |
| `area_name` | dark strip from (8, 34) with width `w-16` and 14 px of height; text at (12, 37), at most 24 bytes read |
| `dungeon_map` | `1` draws the map box, 116x116 at (10, 78), with an 8x8 grid: 12 px cell, step 14, origin (12, 80); text column at x = 134. `0` draws the overworld box instead |
| `map` / `world` | the valid dungeon / overworld block. Text column x = 134: floor name, `ROOMS seen/total`, floor count, map item, and the three legend rows at y = 140, 154 and 168. Overworld: era name, `X nn Y nn`, `SEEN n`, `ROOM nnn`, legend |
| `fps` / `frames` / `wram_bank` / `audio_dropped` | telemetry in the footer at (12, 66), in the ring color: `FPS %02d FRAME %05u BNK %d DROP %u`. Only when `fps >= 0` and `status` is empty |
| `status` | free text from the backend, drawn golden at (12, 66) and it wins over the telemetry |

Before drawing, the state is clamped to the contract ranges: `hearts_max` in
1..20, `hearts_current` in 0..`hearts_max`, `rupees` in 0..999, `item_id` in
0..31, `ring_count` in 0..99, `room_id` in 0..255. `dungeon_map` counts as true for any
value different from zero. The 0..31 limit of `item_id` comes from the renderer
(`/* id de treasure vai ate 0x1F */`); the comment in `hud.h` still says 0..15 and is
the one that is stale.

The full panel is only half translated today: `ROOM:` and `RINGS:` are literal strings
inside `hud.c`, while the telemetry, the ring label and the map labels come from
`hud_str()`. The tab screen, described below, is the screen that is fully bilingual.

Font: own 8x8 bitmap embedded in `hud.c` (array `hud_font_bits`), with the characters
`0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ :-/'.` in that order: digits, upper case letters,
space, colon, hyphen, slash, apostrophe and period. The last two came in because of the
ring names (`EXPERT'S RING`, `DBL. EDGED RING`). `%` is not in the set and never needs to
be: the string is formatted by `snprintf` before it reaches the font. Lower case letters
are folded to upper case; a character outside the set is not drawn (the text does not
wrap and does not overflow the field). `area_name` is read at most 24 bytes, without
depending on a terminator.

No dynamic RAM: `hud_render()` does not allocate and has no global state. It can be called
every frame. The only global in this folder is the language, `g_lang` in `hud_i18n.c`.

## Language: English first, Portuguese second

`hud_i18n.h` defines `HUD_LANG_EN 0`, `HUD_LANG_PT 1` and `HUD_LANG_TOTAL 2`. The
variable starts as `static int g_lang = HUD_LANG_EN;`, so a fresh install with no config
file shows English. Portuguese keeps the exact words the Portuguese-only build used, so
an upgrade that switches to PT sees the same screen as before.

Every id has two columns, `{ english, portuguese }`, in `hud_i18n.c`. The table has
`HUD_T_TOTAL` (67) ids. The most visible ones:

| id | English | Portuguese |
|---|---|---|
| `HUD_T_HEARTS` | `HEARTS %d/%d` | `COR %d/%d` |
| `HUD_T_HEARTS_NONE` | `HEARTS --/--` | `COR --/--` |
| `HUD_T_RUPEES` | `RUPEES %03d` | `RUPIAS %03d` |
| `HUD_T_RINGS` | `RINGS %02d` | `ANEIS %02d` |
| `HUD_T_FPS` | `FPS %d` | `FPS %d` |
| `HUD_T_MAP` | `MAP %s` | `MAPA %s` |
| `HUD_T_YES` / `HUD_T_NO` | `YES` / `NO` | `SIM` / `NAO` |
| `HUD_T_FLOOR` | `FLOOR %s` | `ANDAR %s` |
| `HUD_T_FLOOR_COUNT` | `FLOOR %d/%d` | `ANDAR %d/%d` |
| `HUD_T_ROOMS_COUNT` | `ROOMS %d/%d` | `SALAS %d/%d` |
| `HUD_T_ROOMS_SEEN` | `SEEN %d` | `VISTAS %d` |
| `HUD_T_FLOORS_ONE` | `SINGLE FLOOR` | `DE 1 ANDAR` |
| `HUD_T_FLOORS_MANY` | `%d FLOORS` | `DE %d ANDARES` |
| `HUD_T_LEGEND_*` | `SEEN` / `NEW` / `YOU` | `VISTA` / `NOVA` / `VOCE` |
| `HUD_T_COL_ROW` | `COL %d ROW %d` | `COL %d LIN %d` |
| `HUD_T_NO_MAP_HERE` | `NO MAP IN THIS ROOM` | `SEM MAPA NESTA SALA` |
| `HUD_T_RING` / `HUD_T_NONE` | `RING` / `NONE` | `ANEL` / `NENHUM` |
| `HUD_T_TAB_*` | `ITEMS` / `MAP` / `SAVE` / `CONFIG` | `ITENS` / `MAPA` / `SALVAR` / `AJUSTES` |
| `HUD_T_PICK_ITEM` | `SELECT AN ITEM` | `ESCOLHA UM ITEM` |
| `HUD_T_SLOT_EMPTY` | `SLOT %02d EMPTY` | `SLOT %02d VAZIO` |
| `HUD_T_LR_CHANGES` | `L OR R CHANGES TAB` | `L OU R TROCA DE ABA` |
| `HUD_T_TAP_SAVE` | `TAP SAVE NOW` | `TOQUE EM GRAVAR` |
| `HUD_T_NO_TOUCH` | `NO TOUCH` | `SEM TOQUE` |
| `HUD_T_EMPTY` / `HUD_T_EQUIP` | `EMPTY` / `EQUIP` | `VAZIO` / `EQUIPAR` |
| `HUD_T_SRAM_*` | `SRAM %d BYTES` / `SRAM UNKNOWN` | same / `SRAM DESCONHECIDO` |
| `HUD_T_LAST_SAVE` | `LAST SAVE %s` | `ULTIMO SAVE %s` |
| `HUD_T_SAVED_PENDING` | `SAVED %u PENDING %d` | `GRAVOU %u PENDENTE %d` |
| `HUD_T_SAVE_NOW` | `SAVE NOW` | `GRAVAR AGORA` |
| `HUD_T_CFG_LANGUAGE` | `LANGUAGE` | `IDIOMA` |
| `HUD_T_CFG_AUDIO` | `AUDIO QUALITY` | `QUALIDADE DO AUDIO` |
| `HUD_T_CFG_PAN` | `STEREO PAN` | `PANORAMA ESTEREO` |
| `HUD_T_CFG_ON` / `HUD_T_CFG_OFF` | `ON` / `OFF` | `LIGADO` / `DESLIGADO` |
| `HUD_T_CFG_TAP_LANG` | `TAP A BOX TO CHANGE` | `TOQUE A CAIXA IDIOMA` |
| `HUD_T_CFG_SAVED` | `SAVED TO THE SD CARD` | `GRAVADO NO CARTAO SD` |
| `HUD_T_CFG_NOT_SAVED` | `SD CARD REFUSED THE WRITE` | `O CARTAO SD NAO ACEITOU A ESCRITA` |
| `HUD_T_LOG_*` | `BOOT LOG`, `NO LINES: BOOT DID NOT GET HERE` | `LOG DE BOOT`, `NENHUMA LINHA: O BOOT NAO CHEGOU AQUI` |
| `HUD_T_ST_AUDIO_ON` / `HUD_T_ST_AUDIO_OFF` | `AUDIO FILTER ON` / `AUDIO RAW` | `SOM FILTRO` / `SOM CRU` |
| `HUD_T_ST_PAN_ON` / `HUD_T_ST_PAN_OFF` | `STEREO PAN ON` / `STEREO PAN OFF` | `PANORAMA LIGADO` / `PANORAMA DESLIGADO` |

The API is five functions:

| function | what it does |
|---|---|
| `int hud_lang_get(void)` | current language, `HUD_LANG_EN` or `HUD_LANG_PT` |
| `int hud_lang_set(int lang)` | stores the language for the next frame; anything other than `HUD_LANG_PT` is stored as English. Returns what was stored |
| `const char* hud_str(int id)` | text of the id in the current language. An id outside 0..`HUD_T_TOTAL-1` and a null entry both return `"?"`, so a screen never draws a null pointer |
| `const char* hud_lang_code(int lang)` | `"EN"` or `"PT"`, used by the CONFIG tab and by the config file |
| `int hud_lang_from_code(const char* code)` | parses a code from the file: only the first two letters matter and case does not, so `en`, `EN`, `pt`, `PT` and `pt-br` all work; a null pointer or anything else returns English |

Two consequences of the font decide how the strings are written:

- Portuguese is written without accents, as the font has none: `NAO`, `VOCE`, `CARTAO`,
  `AUDIO`, `PANORAMA ESTEREO`. An accented letter is outside the font and would draw as a
  blank;
- no string may contain a literal `%`, because `%` starts a placeholder. The formatted
  line is checked by `hud_i18n_test.c`, which skips the placeholders and validates every
  other character against the font set.

Not translated on purpose, because the data does not come from the text table: era names
(`PRESENTE`, `PASSADO`, `MUNDO`, `SUBROSIA`) come from `oracle_state.c` and the area name
from the backend, so they stay in Portuguese in both languages. The save messages that
`platform_3ds.c` writes into `hud_state_t.status` (`SAV LIDO`, `SAVE OK`) are also literal
Portuguese in the backend and are still not translated; the two audio messages were moved
into the table (`HUD_T_ST_AUDIO_ON` and the three siblings), so those follow the selected
language.

## Top strip of the tab screen (drawn in sequence)

The strip is 22 px high (`HUD_TOPO_H 22`) and it is drawn left to right, with a running
`x` that starts at 6. Every counter that draws text measures that text with
`hud_text_width()` and only then advances the cursor (the hearts in icon form advance by
`hearts_max * 9`), so nothing overlaps when the label gets longer:

| step | what is drawn | how `x` advances |
|---|---|---|
| 1 | hearts: icons when `hearts_max` is 1..10, step 9, at y 7; otherwise the text `HEARTS n/n` or `HEARTS --/--` when the max is unknown | x += `hearts_max * 9` when drawing icons, x += text width otherwise, then + `HUD_TOPO_GAP` |
| 2 | `RUPEES %03d` (`RUPEES ---` before the WRAM is read), golden | x += text width + `HUD_TOPO_GAP` |
| 3 | `RINGS %02d` (`RINGS --` when unknown), violet | x += text width + `HUD_TOPO_GAP` |
| 4 | `FPS %d`, dim; red (`HUD_COL_HEART_FULL`) when `audio_dropped > 0` | last item, no gap after it |

`HUD_TOPO_GAP` is 6 in `hud_itens.c`, and a counter that would pass `w - 6` is skipped
whole (`cabe_no_topo()` checks `x + text_width <= w - 6`): the strip drops the counter
instead of drawing it over the neighbours. The strip ends with a 1 px divider at y = 22.

The test pins the sequence in both languages: with the worst case of the text path
(`hearts_max = 20`, `rupees = 999`, `ring_count = 99`, `fps = 60`), the rupees block ends
before the rings block starts, the rings block ends before the FPS starts, and the FPS
still ends before the right margin.

## How the backend uses the Seasons tabs today (implemented)

The Ages backend uses the same integration points with `hud_ages.c` instead of
`hud_itens.c`; the `HUD_AGES_*` state and the menu loop live in `platform_3ds.c`. The
rest of this section describes the Seasons four-tab path, still compiled when
`ORACLE_JOGO=1`.

`platform3ds/platform_3ds.c` integrates the bottom screen in three ways: the drawing (10
times per second), the touch (every frame, only when the panel delivers a new touch) and
the config file (once at boot and on every language, audio or pan change).

1. At init, `gfxSetScreenFormat(GFX_BOTTOM, GSP_BGR8_OES)` and a first
   `hud_itens_render()` with a zeroed state, so that the bottom screen is not born with
   garbage. The `consoleInit(GFX_BOTTOM, NULL)` is gone.
2. Still at init, and before the first render, `hud_cfg_le()` reads
   `sdmc:/3ds/oracle/hud.cfg` and applies `lang`, `quality`, `pan` and the backend-only
   `lr_swap`. A missing file is not an error: it logs
   `cfg: sem ..., ingles de fabrica` and the screen stays in English.
3. At the end of `gb_platform_render_frame()`, `hud_tick()` runs at most 10 times per
   second (not at 60): it re-reads the WRAM, updates `g_itens` and draws the tabs in
   `g_hud_px` (320x240 RGB565 in `.bss`, 153,600 B), converts and swaps the bottom
   screen buffer.
4. The conversion is `hud_to_gsp_bgr8()`, from `hud.c`, so that it can be tested on the
   PC. The 3DS framebuffer is rotated: 240 wide in memory, the row `y` falls in the
   column `h - 1 - y`, and each pixel is 3 bytes in the order B, G, R.
5. The game state comes from `platform3ds/oracle_state.c`, which reads the WRAM. The
   `hud.c` still does not know `GBContext`: the other file is the one that reads the
   RAM.
6. The touch comes in through `hidKeysDown() & KEY_TOUCH` in
   `gb_platform_poll_events()`, becomes a screen coordinate and goes through
   `hud_itens_hit()`. **L** and **R** switch tabs without touching the screen. A touch on
   the language row calls `hud_idioma_troca()`: it sets the language, resets `cfg_ok` to
   `-1` and writes the file at once. **Y** toggles the audio filter and **X** toggles
   the stereo pan, both writing the file as well.

```c
/* inside hud_tick(), 10 times per second */
itens_atualiza();                       /* re-reads the WRAM and builds g_itens */
hud_itens_render(g_hud_px, 320, 240, &g_itens);
hud_to_gsp_bgr8(gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL),
                g_hud_px, 320, 240);
gfxScreenSwapBuffers(GFX_BOTTOM, false);
```

## Ages menu: GEAR read-only, RINGS inside ITEMS (builds 1.6.0 and 1.6.1)

Oracle of Ages does not use the four-tab menu below. It draws `hud_ages.c`; the
four-tab path remains the Oracle of Seasons menu, chosen at compile time by
`ORACLE_JOGO` in `platform_3ds.c`.

- **Face and default.** ITEMS is the main face and the resting state of the bottom
  screen (`HUD_AGES_TELA_PADRAO` = `HUD_AGES_ITENS`). Its palette and design follow
  the original Ages Start menu: cream panel, purple chain border, item grid and a
  description strip. The top band, action cards and the two-button footer follow the
  ALBW bottom screen's information layout and button roles, not its art. ITEMS
  remains the default, as the user confirmed.
- **GEAR is read-only.** The left footer button opens GEAR, which summarizes A/B
  equipment, sword and shield levels, hearts, essences and heart pieces, plus a ring
  status block (count, active ring and box). It is an adaptation of ALBW Gear's
  read-only role: cards and rows have no hit target, and no d-pad or face button
  changes equipment on GEAR. The lower-left progression rows stand in for ALBW
  Gear's progression roles; the original Ages START has no equivalent single screen.
- **RINGS is a subpage of ITEMS.** The RINGS button in the top band (and SELECT)
  enters RINGS from ITEMS; ITEMS in the top band (and SELECT) returns, and the footer
  keeps ITEMS active across both. RINGS combines the 5-ring box and active-ring
  marker of the original START ring subscreen (subscreen 1 of `MENU_INVENTORY`) with
  a paginated list of acquired rings adapted from Vasu's appraisal menu
  (`MENU_RING_APPRAISAL`, opened by `vasu_openRingMenu`, all 64 rings). It shows real
  32x32 ring art, 12 entries per page (6x2), PREV/NEXT, NO RING and the active
  marker. Entering RINGS focuses the active ring when it is among the obtained rings;
  leaving clears the subpage state. Merging the START ring box with the Vasu gallery
  under ITEMS is a port decision, not the original hierarchy.
- **Footer and top band.** The footer holds GEAR and ITEMS. To the top are MAP (not
  on the map screen itself), a CONFIG button only on GEAR, and an ITEMS/RINGS toggle
  on ITEMS and RINGS. The footer is a persistent pair; in ALBW, Gear and Items are
  map subscreen openers and inside either screen the footer is replaced by `B Close`.
  The persistent footer and the ITEMS default are deliberate adaptations because
  ALBW defaults to the map.
- **Buttons and touch.** With the menu closed, R or SELECT opens ITEMS, L opens
  GEAR, and a touch on the GEAR, ITEMS, RINGS or MAP region opens the menu at that
  target. Inside the menu, L shows GEAR, R shows ITEMS, and SELECT toggles ITEMS and
  RINGS (closing CONFIG first; closing the menu on GEAR or MAP). B closes CONFIG
  first, then the menu. In ITEMS the d-pad selects a slot, A or X assigns the
  selected item to button A, Y assigns it to button B, and touching the `X A` or
  `Y B` card does the same; touching a grid cell only selects it. The on-screen hint
  is `A/X:A B/Y:B TAP:CARD SEL:RINGS` (PT: `A/X:A B/Y:B TOQUE:CARTAO SEL:ANEIS`):
  touching the cards equips, touching a grid cell only selects, and SELECT opens the
  RINGS subpage while the menu is open. With the menu closed, SELECT first opens
  ITEMS; a touch on the top RINGS button opens RINGS directly. In RINGS, A equips the
  selected ring, or unequips it if it is already
  active; X/Y change page; touching a list entry does the same as A; touching an
  occupied ring-box slot makes that ring active, or clears it if it is already active;
  NO RING clears the active ring. Cards, grid cells and box slots require the menu to
  be open; their visible positions on the closed HUD only open the menu.
- **CONFIG.** CONFIG opens only from the top button on GEAR. The screen keeps the
  GEAR title while its content shows CONFIG; the footer stays visible but inert.
  Only the top CONFIG button and the three config rows hit-test: language EN/PT,
  audio quality ON/OFF and stereo pan ON/OFF. The d-pad moves and applies; B closes
  CONFIG and returns to GEAR.
- **L/R hardware swap (1.6.1).** On a unit whose shoulder bits arrive inverted,
  `lr_swap=1` in `sdmc:/3ds/oracle/hud.cfg` makes physical L open GEAR (left) and
  physical R open ITEMS (right); the default `0` keeps the normal bit mapping. The
  footer order, the touch targets, the L+R log flush and the in-game buttons do not
  change with the flag. Each L/R press logs
  `tecla: L/R jogo|menu <mask> (<label>) -> <screen> (swap <0|1>)`, with the raw HID
  mask (`KEY_L=0200`, `KEY_R=0100`). This is an input setting in the backend, not a HUD
  drawing setting; `lr_swap` has no CONFIG row.
- **Map.** MAP is not a tab and never a default face. It has its own button in the
  top band and remains reachable without closing the menu; from the map screen the
  footer stays touchable. Touching the same MAP button on the closed gameplay HUD
  opens the menu directly on the map screen. The map is a separate screen opened by
  SELECT in the original; the port keeps SELECT for ITEMS and uses the MAP button.
  While any port menu screen or the pause is open the game loop is paused and the
  top screen stays on its last frame.
- **Original save menu and intro gate.** START+SELECT is passed to the game and
  opens the original `MENU_SAVEQUIT` (Save and Continue, Save and Quit). START alone
  opens the port pause. Both menu entries respect the original gate in
  `b2_updateMenus`: START and SELECT have no effect until
  `GLOBALFLAG_INTRO_DONE` is set, which the game does at the end of the intro. A
  fresh save cannot open START or START+SELECT before that; the test fixture
  `w44sav1-intro.sav` contains the flag only so the save menu can be reached. This
  is original-game behavior, not a port restriction.
- **Pause and QUIT.** The port pause has CONTINUE and QUIT. The custom QUIT does
  not ask the game to save; it asks for confirmation, then resets the emulated
  console, writes `wGameState=0`, restarts the game from its intro and returns
  the bottom to the Triforce until gameplay begins again. CONTINUE just closes
  the pause. A tap on QUIT already arms the confirmation, and a second tap quits;
  A on QUIT arms it and a second A confirms. The original Save and Quit resets
  through the game; the port detects the resulting `wGameState=0` and re-arms the
  Triforce the same way. This path is separate from the original save operation.
- **Design decision.** The ALBW study records a recommendation of a permanent map
  base with a Gear/Items footer. The port deliberately keeps ITEMS as the resting
  face, makes GEAR a read-only board and puts RINGS under ITEMS, per the user's
  direction. The palette and frame come from the original Ages START; the
  arrangement follows the ALBW bottom screen's roles. The full ALBW evidence and
  caveats are in `C:\dev\out\albw-redesign\analise-albw.md`.
- **Tests and proof.** `hud_ages_test.c` covers the default face, distinct renders,
  footer colors, GEAR's read-only sweep, CONFIG modal, touch targets (including RINGS
  paging and NO RING) and pause ordering. The 1.6.0 build (SHA256
  `31DA5DD39856A9A7A6498D6F616046D0A7687712D20D641859817924728344E5`) passed the host
  suite and the Azahar runs `gear-v1` (menu, live touch on a GEAR card with no
  effect, CONFIG EN/PT and restore, MAP, ITEMS/RINGS switching, ring box, NO RING,
  A, SELECT, footer) and `quit-gear-v1` (pause, cancel, touch confirm, QUIT to
  title).
  The 1.6.1 build (`.3dsx` 20,618,288 bytes, SHA256
  `093F57D0724D75E296C7BAC7F6F120AC84FDDC74E94455D5BCBC75FEDAADFF55`; `.cia`
  9,376,704 bytes, SHA256
  `882D5E4D0344A6E1F236F5B8724CC2482BAA478B16309D81638AAD4FA5598B3E`) passed the
  host suite (530 `PASS` lines, 0 failures) and two Azahar runs. `lr-swap-0b`, with
  the three-key config, read `lr_swap=0` and logged R as `0100 -> ITEMS` and L as
  `0200 -> GEAR`. `lr-swap-1`, with a four-key config, read `lr_swap=1` and logged R
  as `0100 -> GEAR` and L as `0200 -> ITEMS`, while the touch on the left footer still
  opened GEAR and the touch on the right footer still opened ITEMS; toggling language
  logged `cfg: gravado ... (lang=PT, lr_swap=1)` and then the EN restore. Both runs
  restored the live save. Rendered previews (synthetic rich state: sword 2,
  shield 1, three essences, two heart pieces) are in
  `C:\dev\out\albw-redesign\render`; the live fixture is sparse (A/B empty, sword 0,
  shield 1, three rings), so its captures show dashes and `L1`. The reference
  comparison is `C:\dev\out\albw-redesign\comparacao-tela-baixo.md`.

## Tab menu: ITEMS, MAP, SAVE and CONFIG (Seasons)

The bottom screen stopped being a fixed panel and became the game menu, with four tabs
that take the whole screen. Only one shows at a time. The drawing follows the menu of
the game itself and the bottom screen of the Oracle Virtual Console: counters at the
top, light cards with the item icon and the tab bar in the footer.

| area | y (pixels) | content |
|---|---|---|
| top | 0 to 21 | hearts, `RUPEES 123`, `RINGS 12`, `FPS 59`, drawn in sequence (see above) |
| content | 24 to 190 | changes with the tab (item grid, map, save card, config rows) |
| status | 194 to 206 | hint or free status on the left, touch reading on the right |
| tab bar | 208 to 237 | `ITEMS`, `MAP`, `SAVE` and `CONFIG` |

The four tabs share one geometry, defined in `hud_itens.h`. The header comment of that
file still says `ITENS, MAPA e SALVAR`, from the three-tab version: the code below it is
already four tabs, and `HUD_ABA_TOTAL` is 4.

The constants the header exposes:

| constant | value | meaning |
|---|---|---|
| `HUD_ABA_X0` | 4 | x of the first tab |
| `HUD_ABA_PASSO` | 79 | distance between tabs |
| `HUD_ABA_LARG` | 76 | width of one tab (4 x 79 = 316, so 4 tabs fit in 320) |
| `HUD_ABA_Y` | 208 | top of the tab bar |
| `HUD_ABA_H` | 30 | height of the active tab card |

The active tab is a cream card at y = 208, 30 px tall, with a golden filet at the top
(`x+8, y+1`, `HUD_ABA_LARG - 16` = 60 wide, 2 px). The inactive ones are drawn 3 px lower
and 27 px tall, so
the active one stands out without moving the text. The labels come from `hud_str()`, so
the bar reads `ITEMS MAP SAVE CONFIG` in English and `ITENS MAPA SALVAR AJUSTES` in
Portuguese, centered at scale 1.

The tab bar stays in the footer, as on the Virtual Console screen, and responds to
touch and to the L and R keys. The tab targets go all the way to the end of the screen
(`y = 239`, `HUD_TOQUE_Y_MAX`): the hit-test checks the tab row first, before any tab
content, so a touch at the bottom is always a tab. If the resistive panel stops near
`py = 191`, as is suspected, the tabs are still reachable with L and R, and that is
what keeps the menu usable on the device. The choice is deliberate and it is written in
`COMO-TESTAR.md`.

### ITEMS tab

4 x 4 grid (the 16 slots of `wInventoryStorage`), 60 x 40 px card with a step of
62 x 42, origin at (6, 24). The card is cream, the background color of the icon in the
game, and inside it goes the 16 x 16 icon of the item folded into 32 x 32 (exact 2x,
without blurring). An equipped item gets a golden dot in the corner; the selected cell
gets a 2 px yellow outline. An id without an icon in the disassembly falls back to the
name in text, in two lines of 6 characters, so that a cell is never left blank.

To the right of the grid there are two 44 px circles, the **A** and **B** buttons, each
one with the icon of the equipped item and a badge with the letter. The touch box is
square, from `x = 268` to `311`, with 16 px of slack after the last column of the grid
(which ends at 252) and 8 px of margin on the right. The `EQUIP` caption (`EQUIPAR` in
PT) is centered below the B circle, and not on top of the grid: in the first assembly it
was touching the fourth column of cards. The name of the item in focus appears in the
status line, and not inside the cell: that is what makes the icon big.

### Item icons

The drawings come from the game itself, not from art of mine: `hud_item_icons.c` has,
for each item id, the palette used by the GBC menu and the 256 color indices of a
16 x 16 icon. The file is generated by `tools/extract-item-icons.mjs` from the sprites
`spr_item_icons_1..3` (VRAM bank 1, tiles 0 to 95) and from the table
`treasureDisplayData` of the disassembly; it is not edited by hand.

| game | ids with a drawing in their own table | ids completed with the sibling game | ids that fall back to text |
|---|---|---|---|
| Ages | 57 of 104 | 3: `$08`, `$13`, `$47` | 44 |
| Seasons | 49 of 104 | 11: `$11` (harp), `$25` to `$27`, `$55`, `$59` to `$5e` | 44 |

Most of the missing ones do not go into the 4x4 grid: they are keys, maps, compasses,
essences, gems and upgrades. The case that mattered was the Ages harp (`$11`), which in
the disassembly comes from a subtable indexed by the chosen song
(`treasureDisplayData_harp`, `wSelectedHarpSong`); it uses variant 0.

The hole is an extraction failure, not an absence of art: the extractor did not find
the graphics pointer of that item in the disassembly of that game. The two games are
the same engine and the same drawing set for the common items, so `icone_com_irmao()`
in `hud_itens.c` looks for the drawing in the table of the game that is running and, if
it does not find it, uses the sibling game's. That saved 14 cells: eleven from
Seasons, among them the harp that stays equipped for the whole game and that before
appeared written `HARP` on the card, and three from Ages. The palette index follows the
source table, because the palette belongs to the game that drew the art, not to the one
running.

`hud_item_icone(jogo, id)` returns a pointer to the icon, or null when there is no
drawing (palette `0xFF`); the 44 ids without a drawing in either game fall back to the
name in text, and they are internal ids that do not go into the grid. Palette index 0
is the card background color, so the icon is drawn with transparency over the cream.

#### Home screen icon (SMDH)

The same table feeds the game icon on the 3DS home screen. `tools/generate-cia-icons.mjs`
reads `hud_item_icons.c`, doubles the sprite to the largest integer multiple that fits
in the middle of a 48 x 48 card (2 px golden frame, 1 px dark filet, cream background)
and writes the PNG that `build.sh` delivers to `smdhtool`. The sprite is centered by
the drawing box, and not by the 16 x 16 square, because several items are not centered
in their own square. The source PNG stays in `platform3ds/cia/` and
`C:\dev\tools\prova-icone-cia.mjs` recovers the icon from inside the `.cia` and the
`.3dsx` to compare the SHA-256 with the source one.

Finger flow: touch the slot (selects) and then touch button A or button B. The write
goes to `wInventoryA` (`$C689` on Ages, `$C681` on Seasons) or `wInventoryB` (`$C688` /
`$C680`), which the game reads at the moment of use: the swap takes effect on the next
strike, without a restart. `wObtainedTreasureFlags` is never touched.

### MAP tab

Shows the floor map inside a dungeon and the 7 x 7 room window in the overworld, the
same data as the following sections, with the text column on the right, at x = 172.

In the footer of the tab, at `y = 178`, the equipped ring comes out: `RING <NAME>` in
English, `ANEL <NAME>` in Portuguese, label at x = 10 and name at x = 50. It is the free
strip below the dungeon grid (which ends at `y = 175`) and the overworld window (which
ends at `y = 160`), and the only area of the bottom screen with width for the longest ring
name, which has 16 characters. With no ring equipped (`$FF`) the line shows `NONE`
(`NENHUM` in PT), in gray. The
name comes from `wActiveRing` read in `oracle_state.c`, not from a HUD table. With no
`hud_state_t` at all the same line comes out as `NONE`, and the render does not break.

With neither a dungeon map nor an overworld block, the tab shows `NO MAP IN THIS ROOM`
(`SEM MAPA NESTA SALA` in PT) centered at y = 96, and `ROOM nnn` at y = 114.

### SAVE tab

Shows the SRAM size, the time of the last save, how many writes have already happened,
whether there is a pending change and the `SAVE NOW` card (`GRAVAR AGORA` in PT), which
writes at once instead of waiting for the automatic 1 second window. The time comes from
`PTMSYSM_GetRtcTime()` (console clock, through `gmtime_r`).

### CONFIG tab

Four rows inside the content band, plus the key hint at the bottom:

| row | y | content |
|---|---|---|
| language | 28 to 62 | `LANGUAGE` at (12, 37), then a box `EN` at x = 148 and a box `PT` at x = 218, both 66 x 26 with the top corners rounded (6 px) and the code in scale 2. The box of the language in use is filled cream with a golden border; the other one is dark with the normal border |
| audio quality | 78 | `AUDIO QUALITY` at (12, 78) and `ON` / `OFF` centered inside the PT column, green when on, dim when off |
| stereo pan | 100 | `STEREO PAN` at (12, 100) and the same `ON` / `OFF` presentation |
| config file | 132 | `CONFIG FILE` at (12, 132), the path at (12, 144) and the result line at (12, 160) |
| keys | 180 | `Y AUDIO  X PAN` (`Y SOM  X PANORAMA` in PT), at `HUD_STATUS_Y - 14`, telling that the audio rows are display only |

The language boxes are safe to miss with a finger, so the whole row is the touch target:
`hud_itens_hit()` maps the rectangle x 140..315, y 24..57 to `HUD_ALVO_IDIOMA`, and
`platform_3ds.c` decides the language by the side, `px >= 218` is PT and anything else is
EN. Both boxes are drawn from `hud_lang_get()`, so the redraw of the next frame already
shows the new language.

The audio rows do not react to touch. They are the visible state of the two keys that
work on any tab: **Y** toggles the audio filter and **X** toggles the stereo pan; each
one writes a status line in the status bar and marks the config file to be saved on the
next HUD tick.

The result line at (12, 160) only appears when `cfg_ok` is not `-1`:

| `cfg_ok` | line | color |
|---|---|---|
| `1` | `SAVED TO THE SD CARD` (`GRAVADO NO CARTAO SD`) | green |
| `0` | `SD CARD REFUSED THE WRITE` (`O CARTAO SD NAO ACEITOU A ESCRITA`) | red |
| `-1` | nothing | |

The path is written by the backend in upper case (`SDMC:/3DS/ORACLE/HUD.CFG`), because
the font has no lower case letters; the real path in the file system keeps the lower
case form.

### Touch: how the coordinate is computed

```
toque_x = px;   toque_y = py;      /* identity, for now */
```

If on the device the lit target is not the touched target, that is the only line to
change, in `toque_processa()` in `platform_3ds.c`. That is why the status shows the raw
reading on the right: `T133 91 C319 239` is the raw panel reading, and after the `C` comes
the largest raw value that the panel delivered in each axis since boot, and that is what
allows correcting scale and offset with two touches on known corners.

## Status line and telemetry

The top of the tab screen has, from left to right, the hearts, `RUPEES nnn`, `RINGS nn`
and `FPS nn`. `RINGS` in the plural is on purpose: the number is how many rings Link has
(0 to 64), not which one is equipped; the equipped ring shows up by name in the bottom
strip of the MAP tab. `FPS` uses the same label as the full panel, so that the two
screens speak the same language. When NDSP discards an audio buffer, the `FPS` text
turns red: the exact discard number is in the `perf:` line of the log, here what matters
is the warning. With no telemetry (`fps < 0`) the counter is simply not drawn, without
`FPS -1`.

The status line sits at y = 196, under a 1 px divider at y = 193, and shows the context
of the tab on the left and the touch reading on the right:

| side | content | what it is for |
|---|---|---|
| left | name of the item in focus, `SLOT 07 EMPTY`, `SELECT AN ITEM`, `L OR R CHANGES TAB` or `TAP A BOX TO CHANGE` | to know where the finger is |
| left, golden | `hud_state_t.status` when the backend writes something (save, audio, pan) for 3 s | to confirm what just happened |
| right | `T133 91 C319 239` or `NO TOUCH` | to prove that the touch arrives and to calibrate the panel |

Both halves are buffers with a hard limit, and both clip instead of overflowing:

| side | buffer | limit | reason |
|---|---|---|---|
| left | `char esq[24]` | 19 characters, cut by `esq[20] = '\0'` | the golden status text from the backend goes through the same buffer, so the cap is shared by the tab hints and by that text |
| right | `char dir[24]` | 17 characters, cut by `dir[18] = '\0'` | the calibration line `T133 91 C319 239` has 16 characters, so the cap leaves one to spare |

The right side is right aligned to `w - 6`: `x = w - 6 - hud_text_width(dir)`. It is a
counter, not a fixed position, so a framebuffer narrower than 320 clips the right side
instead of drawing it over the left text.

The status strings that `platform_3ds.c` writes are Portuguese regardless of the
language, as noted above: the golden line is the one exception to the two-language rule,
because it comes from the backend as free text.

## Config file on the SD card (hud.cfg)

The file holds the three settings of the CONFIG tab plus the L/R hardware swap flag:

| key | values | meaning |
|---|---|---|
| `lang` | `en` or `pt` (also `pt-br`, `PT` and the like) | UI language, English when the file is missing or the value is not recognized |
| `quality` | `0` or `1` | audio filter on or off (Y key) |
| `pan` | `0` or `1` | stereo pan on or off (X key) |
| `lr_swap` | `0` or `1` | `1` makes physical L open GEAR and physical R open ITEMS on a unit whose shoulder bits arrive inverted; default `0`. It has no control in CONFIG, only in the file |

Format: one `chave=valor` per line, `#` at the start of a comment line, no sections and no
quotes. The file is written by `hud_cfg_grava()` in `platform_3ds.c`:

```
# oracle-recompiled: hud.cfg
lang=EN
quality=0
pan=0
lr_swap=0
```

`hud_cfg_grava()` creates `sdmc:/3ds` and `sdmc:/3ds/oracle` if needed, opens
`sdmc:/3ds/oracle/hud.cfg` with `fopen("wb")`, writes the five lines and checks the
`fclose` result. The path is `g_save_dir` (`sdmc:/3ds/oracle`) plus `/hud.cfg`, the same
folder as the `.sav` files of the game. `lr_swap` is read at boot and written back on every
config save, so a config change made on the CONFIG tab keeps the flag.

`hud_cfg_le()` runs once at boot, before the first render, and tolerates anything:

- a missing file logs `cfg: sem <path>, ingles de fabrica` and keeps English;
- a line without `=` (comment, blank line) is skipped;
- the value is trimmed of spaces and tabs;
- an unknown key is ignored;
- the result is logged with the format `cfg: lido <path> (<n> chaves, lang=<code>, lr_swap=<0|1>)`.

`cfg_ok` is the visible state of the last write, and it starts at `-1` (not tried yet):
`1` means the file was written, `0` means the card refused it, and the CONFIG tab shows
the green or the red sentence accordingly. Three things write the file: the language row,
the Y key and the X key. The language is written as `EN` / `PT`, which is why
`hud_lang_code()` exists. Every write logs
`cfg: gravado <path> (lang=<code>, lr_swap=<0|1>)`; `lr_swap` is carried through even
though it has no CONFIG row.

None of the three writes inside the key handler. They call `hud_cfg_marca()`, which only
sets `g_cfg_sujo = 1`; the write happens in `hud_cfg_pendente()`, called from the HUD
refresh (10 Hz) and once more at shutdown. A card write can take tens of milliseconds,
and that does not fit inside a frame, so it waits for the next tick instead of stalling
the key that the player just pressed. The consequence is that the CONFIG tab may show the
red or the green sentence one tick (about 100 ms) after the touch.

The HUD layer itself never opens the file: `hud_itens_state_t` carries `cfg_ok` and
`cfg_caminho` as plain fields, filled by the backend, and the only calls into `hud_i18n.c`
are `hud_lang_get()` and `hud_lang_set()`. That keeps the drawing code testable on the PC
with no card, and it is why `hud_i18n_test.c` and `hud_itens_test.c` can set
`cfg_ok` and `cfg_caminho` by hand.

## Dungeon map

The map does not come from a ROM table nor from hand-written code: it is read from
the game RAM, from the same block that Oracle itself uses to draw the map when Link picks
up the Map item. The block is at `$DC00`, in **WRAM bank 2**, with `0x40` bytes per floor
(8 x 8 grid, one byte per room, `$00` = wall or empty), and the floor shown is
`wDungeonFloor`.

Addresses checked in the disassembly (`Stewmath/oracles-disasm`, `include/wram.s`):

| data | Ages | Seasons |
|---|---|---|
| `wDungeonIndex` (0xFF = overworld) | `$CC39` | `$CC55` |
| `wDungeonFloor` | `$CC3B` | `$CC57` |
| `wDungeonNumFloors` | `$CC40` | `$CC5C` |
| `wDungeonMapBaseFloor` (stored as base + 3) | `$CC41` | `$CC5D` |
| `wDungeonFlagsAddressH` (`$C9` or `$CA`) | `$CC3D` | `$CC59` |
| `wActiveRoom` | `$CC30` | `$CC4C` |
| `wDungeonMaps` (the map item was already picked up) | `$C686` | `$C67E` |

Floor name: index `wDungeonMapBaseFloor + wDungeonFloor` in the table of the game
itself, `dungeonMapFloorNameTiles` = `B3, B2, B1, F1..F8`. The convention "base + 3" was
checked in the data: `dungeon01` of Ages has byte 4 = `$03` and shows F1, `dungeon08`
has `$00` and shows B3.

### Sanity gates

Reading the wrong address cannot turn into garbage on the screen, so `oracle_read_map()`
refuses the whole map (and the screen shows `MAP --`, `MAPA --` in PT) when:

- `wDungeonIndex` is outside 0..15 (0xFF is overworld, it has no map);
- `wDungeonNumFloors` is outside 1..8;
- `wDungeonFloor` does not fit in `wDungeonNumFloors`;
- `wDungeonFlagsAddressH` is neither `$C9` nor `$CA`;
- no WRAM bank has a floor block that contains the current room.

The last item is what makes the reading defend itself against a swapped bank: it tries
bank 2 (the expected one), then scans banks 1 to 7, and only accepts a block that has
the current room in exactly one cell and does not repeat a room number. If nothing
passes, it does not invent a map.

### What shows up

- 8 x 8 grid of 12 px per cell, with 2 px of spacing, in the left box;
- room already visited: green (bit `ROOMFLAG_BIT_VISITED`, `$10`, in
  `wGroup4RoomFlags`/`wGroup5RoomFlags`, indexed by the room number);
- current room: yellow;
- room not visited yet: dark background with an outline, so that the floor shape shows
  up without giving away the content;
- right column: `FLOOR F1` (`ANDAR F1` in PT), `ROOMS 9/22` (seen / total of the floor),
  `FLOOR 1/1`, `MAP YES` or `MAP NO` (`MAPA SIM` / `MAPA NAO`), and the legend
  `SEEN` / `NEW` / `YOU` (`VISTA` / `NOVA` / `VOCE`).

The map shows up **even without the dungeon Map item**: the grid is a HUD improvement,
not a reproduction of the game map, and the `MAP YES/NO` field says whether Link
already has the item. When the game map would hide the floor, the bottom screen shows
the floor shape anyway.

When the dungeon, the floor or the bank where the block was found changes, the backend
writes to the log:

```
gbrt/3ds: mapa: dungeon 1, andar 1/1 (F1), valido 1, banco 2, offset 0x2C00, sala 0x1C
```

The bank found is the proof of where the block is; if the line comes out with
`valido 0` and `banco -1`, the reading was refused and the screen shows `MAP --`.

## Overworld map

Outside a dungeon, the left box shows a 7 x 7 window of rooms around the current room,
also read from RAM. The world is a grid of 16 columns: the index of the room is
`row * 16 + column`, and the position comes from `wActiveRoom` with `column = room & $0F`
and `row = room >> 4`. This was checked in two points of the disassembly:
`mapMenu_drawSpriteAtRoomIndex` positions the icon exactly like that, and
`mapGetRoomIndexWithoutUnusedColumns` subtracts 2 columns per row in Ages (16 - 2 = 14,
`OVERWORLD_WIDTH`) and 5 in Subrosia (16 - 5 = 11, `SUBROSIA_WIDTH`).

A visited room is the same bit `$10` of the dungeon map, in the era flag vector:

| era | vector | who uses it |
|---|---|---|
| present / world | `$C700` (`wGroup0RoomFlags`) | Ages present, Seasons world |
| past / Subrosia | `$C800` (`wGroup1RoomFlags`) | Ages past, Seasons Subrosia |

The one that chooses the vector is the game itself, through the `flagLocationGroupTable`
(`code/bank0.s`): an even group goes to `$C700`, an odd group to `$C800`, and groups 4
to 7 are dungeon (`$C900`/`$CA00`). The port uses the same rule and refuses the map when
`wDungeonIndex` is not `$FF` or the group is outside 0..3.

Overworld addresses:

| data | Ages | Seasons |
|---|---|---|
| `wActiveGroup` (even = `$C700`, odd = `$C800`) | `$CC2D` | `$CC49` |
| `wActiveRoom` | `$CC30` | `$CC4C` |
| `wDungeonIndex` (has to be `$FF`) | `$CC39` | `$CC55` |

### What shows up

- 7 x 7 window of 12 px cells centered on the current room, touching the border when
  Link is near the end of the map;
- visited room: green; current room: yellow; unknown cell: just a 2 x 2 dot in the
  center, because in the overworld the game does not say which cells have a room, and
  inventing a room would be a lie;
- right column: era name (`PRESENTE`/`PASSADO` on Ages, `MUNDO`/`SUBROSIA` on Seasons,
  not translated), `COL 4 ROW 7` (`COL 4 LIN 7` in PT, tab screen) or `X 04 Y 07` (full
  panel), `SEEN 15` (total of the era, not only of the window) and the legend of two
  items.

When the room or the era changes, the backend writes to the log:

```
gbrt/3ds: mundo: PRESENTE, grupo 0, sala 0x74 em X 4 Y 7, vistas 15, janela 1,4
```

### Known limits

- on Ages, the last 6 bytes of the past vector (`$C8F0` to `$C8F5`) are reused as
  `wVinePositions`; those 6 rooms stay as unknown instead of becoming a false positive;
- the 4 seasons of Seasons use the same flag vector; the map does not distinguish
  season;
- there is no RAM variable with the area name, so the name at the top keeps being a
  built label (dungeon or group), and not the official name;
- a visited room is what the game writes when entering; a room that the game only shows
  on the map (shortcut, cloud) does not appear here;
- the era name is the one the backend supplies (`PRESENTE`, `PASSADO`, `MUNDO`,
  `SUBROSIA`), so it stays in Portuguese when the language is English.

## Save on the SD card

The game progress lives in the external RAM of the cartridge: 8 KB, MBC5 with battery,
cartridge type `$1B` and RAM code `$02` in the header of both ROMs. On the real
cartridge the one holding that RAM is the battery; here the one playing that role is a
`.sav` file in `sdmc:/3ds/oracle/`.

The runtime already had the hook (`load_battery_ram` and `save_battery_ram`, in
`gbrt.c`), but two holes kept the save from working:

| hole | what happened | fix |
|---|---|---|
| the callbacks are registered in `gb_platform_register_context()`, which runs after `oracle_*_init()`, where `gb_context_load_rom()` tries to read the `.sav` | the file was never read: the game always opened with zeroed RAM, even with the `.sav` on the card | `sram_inicia()` at the end of the registration reads the file after the game RAM already exists |
| the only `save_battery_ram` of the runtime is in `gb_context_destroy()`, which on top of that only writes if the RAM is enabled | closing with HOME or turning the device off lost what was saved in the session | `sram_tick()` writes during the game, at 10 Hz, and `sram_flush()` writes on a normal exit |

The `sram.c` includes nothing from libctru (the same code compiles on the PC), and the
file name is fixed per game instead of the header title, which comes with a control
byte and a space in the middle (`ZELDA NAYRU` + `$C0` + `AZ8E`):

| game | file on the SD card |
|---|---|
| Ages | `sdmc:/3ds/oracle/oracle_of_ages.sav` |
| Seasons | `sdmc:/3ds/oracle/oracle_of_seasons.sav` |

### When it writes

- the game writes to RAM only when the player saves in its menu, and that write takes
  several frames. That is why the write waits for the RAM to stay 1 s without changing
  (`SRAM_SETTLE_MS`): every change copies the snapshot and restarts the clock, and the
  file is only written when the content stops changing;
- if the RAM has not changed since the last write, there is no write at all: the common
  path, at 10 Hz, costs one `memcmp` of 8 KB;
- on a normal exit (`gb_platform_shutdown`) an `sram_flush()` forces the last write,
  even if the game ended with the RAM disabled, in which case the
  `gb_context_destroy()` of the runtime would skip the save;
- the status line of the bottom screen shows `SAV LIDO` for 3 s when the `.sav` came in
  at boot, and `SAVE OK` for 3 s on every write. Both are literal Portuguese in the
  backend and are not translated. It is the proof visible on the device, without a
  terminal.

### What the test proves

`sram_test.c` runs on the PC over an `sram_tmp/` folder and covers 52 asserts: header
reading (size 8192, name per game, unknown title, 128 KB RAM refused, MBC2, short ROM,
null ROM), round trip of the 8 KB, the 1 s wait with restart of the clock, `flush`
without waiting, short file refused and a larger file accepted by the beginning,
cartridge without RAM and null pointers.

What it does **not** prove: that the `sdmc:/` path works on the device (that is the real
card) and that the game writes to the same SRAM bank that the emulator exposes. The
runtime addresses the RAM as `ram_bank * 0x2000 + (address - $A000)`; with 8 KB only
bank 0 fits, so a game that switched banks would lose banks 1 and following. The
`hud.cfg` write has the same limitation, and it is not covered by any host test: only
the device can prove that `fopen("wb")` on `sdmc:/3ds/oracle/` works.

## Free text at scale (hud_text)

The HUD draws text through fixed fields, but the test without a ROM needs to write any
line at any size, and the top screen needs text at scale 2 to prove the sharpness of the
1.5x upscale. For that `hud.c` exposes two functions:

```c
void hud_text(uint16_t *fb, int w, int h, int x, int y, const char *s, uint16_t color, int escala);
int  hud_text_width(const char *s, int escala);
```

| parameter | what it does |
|---|---|
| `fb`, `w`, `h` | 16-bit framebuffer and its size; a pixel outside `w` x `h` is discarded |
| `x`, `y` | top left corner of the first character |
| `s` | text; upper and lower case are worth the same and a character outside the set draws nothing |
| `escala` | 1 draws the 8x8 glyph; 2 draws each pixel as a 2x2 block (16x16 glyph); 0 is treated as 1 |
| return of `hud_text_width` | `strlen(s) * 8 * escala`, and 0 for a null pointer or empty text |

The drawing is the same glyph of the HUD 8x8 font: `draw_char()` calls
`draw_char_escala()`, so at scale 1 the output is the same pixel pattern as before the
parameter existed. `hud_itens.c` also uses `hud_text_width()` to place the counters of
the top strip, which is why the strip works with any label length.

Who uses it: `test/video_test.c` writes on the top screen the short name of the mode at
scale 2 and centers it with `hud_text_width()`, and uses the same function on the bottom
screen for the title `TESTE DE SOM`. The `hud_itens.c` top strip and status line use the
same measuring function through their own wrapper.

## Verification on the PC

The host battery in `platform3ds/build-host-tests.sh` compiles and runs 15 test programs
and 3 previews, without a 3DS. Every link line adds `hud/hud_i18n.c`, because `hud.c`,
`hud_itens.c` and `hud_log.c` call `hud_str()`.

Counts below are calls of `checa()` in each file, which is what the file shows; a call
inside a loop runs more than once, so the printed PASS lines can be more than the number
of calls.

| test | what it proves | command |
|---|---|---|
| `hud_test.c` | pixel map of the rotated conversion, order B, G, R, coverage of the whole screen, color per state in the dungeon grid and in the overworld window, and the text at scale (`hud_text`: width, 8x8 and 16x16 glyph, clipping at the border, scale 0, null pointer): 38 calls | `bash platform3ds/build-host-tests.sh` |
| `hud_itens_anel_test.c` | ring name: the 64 ids of both games, id outside the range returning `?`, the 128 names drawing in the 8x8 font, width within 312 px, and the `(172, 182)` strip compared pixel by pixel with the reference text (including `DBL. EDGED RING` on Ages against `DBL. EDGE RING` on Seasons): 22 calls | `bash platform3ds/build-host-tests.sh` |
| `map_test.c` | floor block found in the right bank, current room, rooms seen, sanity gates, bank switch and overworld window with era and border, in both games (67 calls per game build) | `bash platform3ds/build-map-test.sh` |
| `oracle_state_test.c` | BCD of rupees, heart quarters, 64-ring bitfield and the WRAM sanity gate (14 calls per game) | `bash platform3ds/build-host-tests.sh` |
| `sram_test.c` | header (size and file name), round trip of the 8 KB of the save, 1 s wait before writing, short file refused, cartridge without RAM: 52 calls | `bash platform3ds/build-host-tests.sh` |
| `hud_itens_test.c` | hit-test of the four tabs in the footer, of the 16 slots, of targets A and B, of the `SAVE NOW` card and of the language row, navigation with wrap around the borders, equip rule, name table, icon table (id with drawing, id without drawing, id outside the range), render smoke, and the CONFIG and top strip checks in both languages: 87 calls | `bash platform3ds/build-host-tests.sh` |
| `hud_i18n_test.c` | complete table: every id has text in both languages, every character exists in the 8x8 font, no line passes 40 characters, the placeholders of EN and PT match, the default language is English and an unknown language code falls back to English, plus the texts the port formats for real (`snprintf` with the format strings): 19 calls, and the table loop covers 67 ids x 2 languages | `bash platform3ds/build-host-tests.sh` |
| `hud_log_test.c` | boot log panel: nothing written outside the framebuffer, `n = 0` showing the warning in red, the newest line in yellow, 9 long lines without overflowing the right border, `n = 99` clipped, the card footer in the two colors and an 8 x 8 screen without breaking: 12 asserts | `bash platform3ds/build-host-tests.sh` |
| `hud_splash_preview.c` | boot splash on the PC: three BMPs (top screen at 1200 ms, bottom screen at 1200 ms, top screen at 300 ms to show the fade) and a gold pixel count that fails the run if the Triforce came out tiny | `bash platform3ds/build-host-tests.sh` |

`oracle_state_test.exe` and `map_test.exe` compiled with `-DORACLE_GAME_SEASONS=1` test
the Seasons tables; without the macro, the Ages ones. Expected result in both:
`TUDO PASSOU`.

The `hud_itens_test.c` covers the screens that changed in this revision, and it is the
test to read first when the layout moves:

- the four tab targets: `ITEMS` from x = 4 to 79, `MAP` from 83 to 158, `SAVE` from 162
  to 237, `CONFIG` from 241 to 316, and (316, 237) still hitting `CONFIG`; the corners of
  the gaps, (80, 228), (159, 228) and (238, 228), return `HUD_ALVO_NENHUM`, and so does
  (317, 228), after the last tab;
- (4, `HUD_ABA_Y - 1`) on the status line does not hit any tab, which is what proves the
  `y >= HUD_ABA_Y` gate;
- the language row: (148, 32) and (283, 56), the opposite corner of the PT box, both
  return `HUD_ALVO_IDIOMA`, and (141, 30), in the gap between the boxes, also does;
  (100, 32), over the `LANGUAGE` label, does not, and the same rectangle in the SAVE tab
  does not either;
- in English the EN box is filled (`0xFF58`) and the PT box is not, and after
  `hud_lang_set(HUD_LANG_PT)` the filled box is the PT one: switching the language changes
  what was drawn;
- the top strip sequence in English and in Portuguese with `hearts_max = 20` (which forces
  the text path instead of the icons), `rupees = 999`, `ring_count = 99` and `fps = 60`:
  the rupees span ends before the rings span starts, the rings span ends before the FPS
  starts, both with 2 px of slack, and the FPS ends at most at `w - 7`;
- the CONFIG tab draws `LANGUAGE`, `AUDIO QUALITY`, `STEREO PAN` and the config path,
  and `cfg_ok = 1` puts the green sentence at (12, 160);
- the MAP tab draws the ring line at y = 178, label at x = 10 and name at x = 50, with
  `NONE` for `ring_id = -1` and the same line with `st->hud = NULL`, without breaking.

The `hud_test.exe` writes `hud_test.bmp` with the example state, which is the same drawing
that goes to the bottom screen, and checks the color per state in a known cell of the
grid.

The `hud_itens_preview.exe` writes six 320 x 240 BMPs: the four tab screens plus the
CONFIG tab in Portuguese and the ITEMS tab with the Seasons icons. `hud_itens.bmp` (ITEMS
tab with 16 real ids, sword on A and ember seed on B), `hud_itens_seasons.bmp` (same grid
with magnetic gloves, slingshot and rod of the seasons, which only exist in Seasons, to
prove that the icon table switches game), `hud_itens_mapa.bmp` (MAP tab),
`hud_itens_salvar.bmp` (SAVE tab), `hud_itens_config.bmp` (CONFIG tab in English, EN box
filled) and `hud_itens_config_pt.bmp` (the same tab in Portuguese, PT box filled). Four of
them already have a PNG next to the BMP (`hud_itens.png`, `hud_itens_seasons.png`,
`hud_itens_mapa.png`, `hud_itens_salvar.png`), converted with
`C:\dev\tools\bmp-png.ps1`, and they are what you compare with the device screenshot.

The whole battery, with the 15 test programs and the 3 previews, comes out at once:

```bash
bash platform3ds/build-host-tests.sh
```

The `hud_cena.c` builds a fake WRAM with the Ages `dungeon01Layout` and calls the real
`oracle_read_map()`, so the BMP is the result of the real reader over a real layout, not
an invented drawing. The `checa-mapa.mjs` (in `C:\dev\tools`) compares the grid of the
BMP with the layout of the disassembly cell by cell:

```bash
node C:\dev\tools\checa-mapa.mjs platform3ds/hud/hud_preview.bmp
```

The same scene is the one that goes to the device in `test/video_test.c`, so the
screenshot of the New 2DS and this reference image show the same screen.

The same preview writes a second frame, `hud_mundo.bmp` (same size of 230454 bytes),
with the bottom screen in the overworld: fake WRAM with `wDungeonIndex` = `$FF`, group 0
and room `$74`, 15 rooms visited in `$C700` with 13 of them inside the 7 x 7 window, and
the real `oracle_read_worldmap()`. Expected in the program output:

```
mundo: valid 1, PRESENTE, grupo 0, sala 0x74 em X 4 Y 7, vistas 15, janela 1,4
```

`hud_preview.bmp` has to exist and be exactly 230454 bytes:

```
54 (header) + 320 * 240 * 3 = 230454
```

BMP header checked: `BM`, `bfSize` 230454, `bfOffBits` 54, `biSize` 40, `biWidth` 320,
`biHeight` 240 (positive, rows from bottom to top), `biBitCount` 24, `biCompression` 0
(BI_RGB). The row width is 320 * 3 = 960 bytes, a multiple of 4, so there is no padding.

The preview BMP has 20 hearts (13 full, 7 empty in two rows), 123 rupees, item 15, 12
rings (`ring_count`), the ring `EXPERT'S RING` on the line at y = 182, telemetry
`FPS 59 FRAME 01234 BNK 3 DROP 0`, area `ANCIENT RUINS`, and the F1 floor grid with 22
rooms: 8 already visited (green), the current room in yellow on row 4, column 3, and the
other 13 as a new room. The saved previews are in English, which is the default; the
Portuguese column of the table comes out in `hud_itens_config_pt.bmp` and in the PT
checks of `hud_itens_test.c`.

## What has not been verified yet

This section was written for the four-tab Seasons menu and the touch geometry
described above. The Ages menu is validated in Azahar with keyboard and emulated
touch (see `C:\dev\out\albw-redesign\comparacao-tela-baixo.md` and the final runs in
its evidence list), but neither menu has been tested on a physical 3DS in this pass.
On a real device the orientation of the bottom screen framebuffer, the double
buffer of `GFX_BOTTOM` and the color order would still be confirmed by seeing the
screen. If the bottom screen shows up rotated or with B and R swapped, the fix is
one line in `hud_to_gsp_bgr8()`, and `hud_test.c` already pins the current map so
that the change is conscious.

For the Seasons revision, the following were also not verified on a device:

- the touch on the language row: the 66 px boxes were widened to the whole row because
  the resistive panel was suspected to be inaccurate, but no touch was measured on
  hardware;
- the write of `sdmc:/3ds/oracle/hud.cfg`: the folder creation, the `fopen("wb")` and
  the `fclose` check are pure libc on the PC side of the code, and the real SD card is
  the only thing that can prove them;
- the read at boot: a card with a file written by hand was never inserted, so the
  "missing file keeps English" and "`pt-br` becomes PT" paths are only covered by
  `hud_i18n_test.c` and by reading the code;
- the redrawing after a language change on the device: the code sets the language and
  the next `hud_tick()` renders it, but the latency of one 10 Hz frame between the touch
  and the new labels was not measured;
- the two 27 px inactive tabs against the 30 px active card: the 3 px difference is
  computed from the constants and was not seen on the LCD.
