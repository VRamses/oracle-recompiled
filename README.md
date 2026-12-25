# Oracle of Ages & Oracle of Seasons: Static Recompilation

> *Two sister games. One shared runtime. Zero emulators.*

Static recompilations of **The Legend of Zelda: Oracle of Ages** and **The Legend of
Zelda: Oracle of Seasons** (Game Boy Color, 2001), the entire ROM lifted into native
C code that runs directly on your CPU. No interpreter loop, no JIT, no per-instruction
fetch/decode at runtime. Just the game, recompiled, as if Capcom had shipped it
for Windows in 2001 instead of for a 4 MHz handheld.

## The Pitch

Released the same day, the Oracle games are arguably Capcom Flagship's most ambitious
Game Boy work: two parallel adventures (Ages = time-travel puzzles, Seasons =
season-shifting action) connected by a passwords system that lets a finished cartridge
unlock a linked sequel on the other. Same engine, different worlds. So they get the
same treatment here: one monorepo, two binaries, one shared runtime.

## New Nintendo 3DS / 2DS port

A native libctru backend runs both games on a New 3DS / New 2DS XL with both
screens in use: top screen = the game at 3/2 scale (240x216 at (80,12), black
border), or, with the opt-in wide build (`-DGBRT_VIEW_W=240`), the PPU's 240
columns filling the whole 400x240 at 5/3 (400x240 exact, no distortion; each
native pixel becomes a 2 or 1 px block per axis); bottom screen =
a live HUD with a compact map (CAMPO), inventory (ITEMS), a read-only gear
overview and a detailed map (INFO). At startup both screens show a
Triforce splash, with nothing else on the screen, and the bottom screen keeps
the Triforce while the game is still on its own logo, title screen and file
select; the HUD only takes over once the game has actually started (the first
plausible read of the game's RAM). The boot log goes to the SD card, and its
text panel on the bottom screen is kept as a diagnostic mode (**SELECT** held
while the app starts). See [`platform3ds/`](platform3ds/) for the
backend, the build script and the full walkthrough.

The 3DS loop advances exactly one Game Boy frame per VBlank, even while the game
has its LCD off; since 1.6.2 the top screen blanks to black during those
LCD-off windows instead of freezing the last frame, matching a real GBC. The
audio path holds 31 to 46 ms in the device's DSP queue instead of delivering
176 ms at once, and the log no longer writes to the SD card during ordinary
play: it stays in RAM and is flushed on exit or on **L+R**. L+R also writes 12
diagnostic frames to `sdmc:/gbrt-dump/`; that dump is much heavier than the log
flush and can stall the picture for several frames. The frame pacing and audio
fixes come from one device log: a room transition that runs with the LCD
disabled used to batch nine emulated frames into one call (58.0 fps, 127 ms of
CPU inside a single `gb_run_frame`, 176 ms of audio delivered at once), and the
periodic log flush inside the frame cost 6 to 16 ms, which dropped a VBlank and
emptied the audio queue. The runtime now stops the emulated CPU at the frame
budget and the loop waits for the VBlank every turn; the 0.436 s the game
spends with the LCD off is still 0.436 s of real game time, and the top screen
is black for that interval (a real GBC blanks the screen there). The numbers,
the host simulation of the audio ring and what is still unconfirmed on
hardware are in [`platform3ds/README.md`](platform3ds/README.md#audio-the-ring-the-rate-and-the-measured-latency).

Since 1.6.6 the Ages build uses the ALBW-style control model: B is the fixed
sword (the Biggoron sword once obtained), R is the fixed shield, and X/Y are the
two item channels. `wInventoryA`/`wInventoryB` hold the sentinels `0xFD`/`0xFE`;
the X/Y items live in the unused 16 bytes at the start of SRAM and travel with
the `.sav`. Existing saves are migrated on first play: a regular item in A goes
to X, a regular item in B goes to Y, and the sword and shield levels are kept.
If both old slots hold the same item, it stays only in X. Since 1.6.7 X and Y
reject any repeated item, and the small A/B labels were removed from the X/Y
cards and from GEAR. Since 1.6.8 the lower screen uses the ALBW-style redraw:
CAMPO is the default face (compact map, rupees, X/Y/B cards, INFO), ITEMS
assigns only X and Y, GEAR shows B/R/X/Y, PROGRESS and RINGS, and MAPA is now
INFO. RINGS and CONFIG remain subpages of ITEMS and GEAR; B or CLOSE returns
to CAMPO, with CONFIG closing back to GEAR first. The control model and the
1.6.8 redraw were validated in Azahar, not on physical hardware yet.

**This repository ships no game data.** You bring your own ROM and the
community disassembly; the game-derived tables and icons are regenerated
locally:

1. `git submodule update --init --recursive`
2. Apply the runtime patch to the `gbrecomp` submodule. It is the diff of the
   port against the pinned submodule commit (`9b6cb75`), 11 files, 4,539
   insertions and 184 deletions (225,313 B, SHA256
   `3C2B9F17A13A9A3AB77A0930FDC2DFD06E66ABBF1AE436DC94D143085F04D29F`). It was
   regenerated on 25/12 and `git apply --check` passes on a clean worktree at
   `9b6cb75`:

   ```bash
   cd gbrecomp && git apply ../patches/gbrecomp-port-17-12-2026.diff && cd ..
   ```

   It carries both the runtime changes and one recompiler fix: the OAM DMA
   routine at ROM `0xC091` in both games starts with `LD A,$CB`, and the
   recompiler used to map only the eight bytes after it to HRAM `0xFF80`. The
   generated `func_ff80` then wrote whatever `A` held to `0xFF46`; during the
   room-change transition that value is 0, so the OAM was filled from the first
   160 bytes of the ROM and two stray 8x16 sprites showed up on the screen.
   Step 3 below builds the fixed recompiler, so a rebuild from a fresh clone
   already includes it.

3. Recompile your ROMs with the recompiler (`gbrecomp`) into `ages/` and `seasons/`.
4. `git clone https://github.com/Stewmath/oracles-disasm.git`
5. `node tools/generate-item-names.mjs && node tools/generate-ring-names.mjs`
   (required), then `node tools/extract-item-icons.mjs` (item icons, optional) and
   `node tools/generate-cia-icons.mjs` (home menu icon, optional).
6. `bash platform3ds/build.sh ages` (or `seasons`, `test`).

Details, prerequisites and the exact patch order: [`platform3ds/README.md`](platform3ds/README.md).

### What the app writes on the SD card

Nothing leaves the console. The 3DS build has no network code (no socket, no
netplay, no HTTP client), there is no telemetry and no analytics anywhere in the
port, and these are the only paths it touches on the card:

| path | what |
|---|---|
| `sdmc:/3ds/oracle/oracle_of_<game>.sav` | your save file: the 8 KB of battery RAM, written when the game saves |
| `sdmc:/3ds/oracle/hud.cfg` | the HUD and input preferences (language, quality, pan and lr_swap); the app rewrites it when a setting changes |
| `sdmc:/gbrt-boot.log` | the boot log, rewritten on every start |
| `sdmc:/gbrt-dump/` | diagnostic frames written only when you press L+R: 12 q and 12 topo files, 4,493,520 B per press |

Delete the save, config or log and the app creates a fresh one next time (deleting
the save discards your progress); the dump folder is only written when you press
L+R. None of these files is needed to boot. The backend also implements save
states (`state.bin`, same folder, same format as the desktop platforms), but the
app has no button wired to them yet, so the file is never created today.

## Screenshots

| Oracle of Ages | Oracle of Seasons |
|:---:|:---:|
| ![Ages gameplay](screenshots/ages_gameplay.png) | ![Seasons gameplay](screenshots/seasons_gameplay.png) |
| *overworld: the forest of Labrynna* | *overworld: Holodrum, near Horon Village* |
| ![Ages intro](screenshots/ages_intro.png) | ![Seasons intro](screenshots/seasons_intro.png) |
| *intro cinematic: the castle at sunset* | *intro cinematic: Link rides out* |
| ![Ages boot logo](screenshots/ages_boot.png) | ![Seasons boot logo](screenshots/seasons_boot.png) |
| *boot: Capcom Flagship logo* | *boot: Capcom Flagship logo* |

All 160×144 framebuffer dumps from the recompiled binaries (`--dump-frames`),
converted to PNG. **Both games now reach interactive overworld gameplay**:
boot, intro cinematic, title, file select, name entry, opening cutscene, and
Link walking around with a live HUD (hearts, rupees, item slots).

> **Fair use:** these six images are original framebuffer captures from the
> recompiled binaries, included only to document this project. The games, their
> artwork and text remain (c) Nintendo / Capcom and are not distributed here;
> supply your own ROM.

> These are taken straight from the PPU framebuffer. In the live SDL window
> the ImGui menu bar now sits in its own strip *above* an unobstructed game:
> the window is grown by the bar's height and the game is blitted below it, so
> the top HUD row (hearts / rupees / items) is fully visible. (Earlier the bar
> overlaid the stretched game and clipped that row; fixed upstream in
> gb-recompiled: the game image fills its strip, the bar gets its own.)

## Status

| Stage                                | Ages | Seasons |
|--------------------------------------|:----:|:-------:|
| ROM acquired (your own copy, gitignored) | ✅ | ✅ |
| Project scaffolded                   |  ✅  |   ✅    |
| Recompiler bootstrapped (`gbrecomp`) |  ✅  |   ✅    |
| Recompiled to C (~3M lines each)     |  ✅  |   ✅    |
| First successful native build        |  ✅  |   ✅    |
| SDL window opens, framebuffer renders|  ✅  |   ✅    |
| Cartridge header recognized          |  ✅  |   ✅    |
| Boots past publisher logos           |  ✅  |   ✅    |
| Plays opening cinematic              |  ✅  |   ✅    |
| Title → file select → name entry     |  ✅  |   ✅    |
| Reaches overworld gameplay           |  ✅  |   ✅    |
| Link responds to the controller      |  ✅  |   ✅    |
| Writes save data to SRAM             |  ✅  |   ✅    |
| Reaches first dungeon                |  ⏳  |   ⏳    |
| Load existing save (Continue)        |  ⏳  |   ⏳    |
| Linked-game passwords verified       |  ⏳  |   ⏳    |
| Audio sounds correct (4ch, 44.1 kHz) |  🛠️  |   🛠️    |
| Full playthrough                     |  ⏳  |   ⏳    |

> ⚙️ **Update: both games are playable into the overworld!** `gbrecomp`
> translated both ROMs to native C on the first try (~86–89 MB of generated
> `.c` each, ~13.5k functions, ~92k basic blocks). After three CMakeLists
> tweaks (path, missing runtime sources, `LA_HAS_IMGUI`) and **one real
> runtime bug fix** (serial-port emulation, see "Solved" below),
> `oracle_of_ages.exe` (21.7 MB) and `oracle_of_seasons.exe` (22.0 MB) now go
> all the way from the Nintendo/Capcom logos through the opening cinematic,
> title screen, file select, name entry, and the new-game intro into **live
> overworld gameplay**: Link walking around Labrynna / Holodrum with a
> working HUD (hearts, rupees, item slots), responding to the D-pad, and the
> game writing its save to SRAM. Driven headlessly via the `--input` script
> flag (`frame:buttons:duration`) and captured with `--dump-frames`.

## Solved: the boot-logo stall

The first real bug, and a fun one to track down. Both games booted, rendered
the Capcom Flagship logo from a genuine framebuffer, ran every interrupt
handler correctly… and then froze on the logo forever. Here's the trail:

1. **The logo→title transition is gated by a countdown.** A 16-bit timer in
   WRAM (`$cbb3`) is decremented once per frame; when it hits zero the boot
   state machine advances (`$c2e7`: 1→2) and sets flag `$ffb9`, kicking off
   the intro. In a reference emulator (PyBoy) the timer initializes to
   `0x00D0` and cleanly counts to zero around frame 300.

2. **Our timer never reached zero.** Instrumenting the runtime showed the
   timer's *high* byte was `0x09` instead of `0x00`, so it would have taken
   ~2500 frames, and it got reloaded before then anyway. The init code at
   `3:4d56` correctly wrote `0x00D0`, but a single instruction at `3:4cd3`
   (`LD ($cbb4),$09`) kept clobbering the high byte right back.

3. **That clobber is gated by `$ffba`.** The game only runs the clobber when
   `$ffba != 0`. In PyBoy `$ffba` stays `0`; in our build it was non-zero.

4. **`$ffba` is the serial link-cable handshake byte.** The boot code probes
   the Game Link port: it sends `0xe1`/`0xe0` and, if it *reads the same
   bytes back*, concludes a second Game Boy is connected and enters link
   mode, which is what corrupted the logo timer.

5. **The runtime's serial emulation was the culprit.** On a write to `FF02`
   with the transfer-start bit set, the fallback handler raised the serial
   interrupt but never updated `FF01`, so the game read back *the very byte
   it had just sent* and mistook the open bus for a real peer. On actual
   hardware with no link cable, an internal-clock transfer clocks in `0xFF`
   from the floating data line.

**The fix** (`gbrecomp/runtime/src/gbrt.c`, upstreamed to
[gb-recompiled](https://github.com/sp00nznet/gb-recompiled)). The runtime's
serial fallback now mirrors a disconnected link cable: an **internal-clock
(master)** transfer clocks in `0xFF`, raises the IRQ, and clears the start
bit; an **external-clock (slave)** transfer is left **pending**: with no peer
to supply the clock it never completes on hardware. That second half matters:
an interim version auto-completed slave transfers too, which (against the
runtime's newer `serial_exchange` path) flooded the games with spurious serial
interrupts and drove their stack down into VRAM, trading the clean logo
freeze for an outright crash. Leaving slave transfers pending fixes both
failure modes, and both Oracles sail past the logo into their intros.

> 🔎 *How it was found:* `--trace-entries` first pointed at the boot wait-loop;
> targeted `fprintf` probes in the runtime exposed the `$cbb3` counter's bad
> high byte; a PyBoy reference script (`pyboy.memory[...]` per frame) pinned
> the exact divergence: `$cbb3`, then `$ffba`, then the serial register.

## Known Issues / What's next

- **Audio not yet validated by ear.** The 4-channel APU is wired up and the
  44.1 kHz stream runs, but nobody's confirmed the music/SFX actually sound
  correct (right notes, no glitches). Needs a listening pass.
- **Load-existing-save (Continue) untested.** New-game works and saves to
  SRAM; loading a save back through the file-select "Continue" path hasn't
  been exercised yet.
- **Deep gameplay unproven.** Verified up to walking the opening overworld.
  Dungeons, items, screen transitions, and a longer playthrough are next.
- **Linked-game password system.** The headline feature of the pair, still
  to be verified end-to-end across the two builds.
- **RAM-resident code runs via the interpreter fallback.** Both games copy a
  small bank-switch trampoline into WRAM and execute it there; the recompiler
  can't see RAM at build time, so those few instructions correctly fall back
  to the interpreter. Working as intended, noted here so the `[INTERP] WRAM
  exec` log lines aren't mistaken for a bug.

*Updated as the work progresses; this section is the source of truth.*

## How It Works

This repo holds two thin game-specific wrappers (one `CMakeLists.txt` per game)
that share a single recompiler runtime via the `gbrecomp/` submodule. The
recompiler emits `oracle_of_<game>.{c,h}`, `_rom.c` (ROM bytes as a C array),
and `_main.c` (entrypoint) into each game's directory.

```
                        your own ROMs (never committed)
                   roms/oracle-of-ages.gbc      roms/oracle-of-seasons.gbc
                              │                              │
                              ▼                              ▼
              ┌──────────────────────────────────────────────────────┐
              │   gbrecomp/recompiler/    (sp00nznet/gb-recompiled)  │
              │   SM83 → C translation, ROM-as-array, headers        │
              └──────────────────────────────────────────────────────┘
                              │                              │
         ages/oracle_of_ages.{c,h,_main.c,_rom.c}   seasons/oracle_of_seasons.{c,h,_main.c,_rom.c}
                              │                              │
                              ▼                              ▼
              ┌────────────────────────┐    ┌────────────────────────┐
              │   ages/CMakeLists.txt  │    │ seasons/CMakeLists.txt │
              │   + shared gbrt        │    │   + shared gbrt        │
              └────────────────────────┘    └────────────────────────┘
                              │                              │
                              ▼                              ▼
                       oracle_of_ages.exe              oracle_of_seasons.exe
```

The heavy lifting (SM83 CPU model, scanline PPU with full CGB color, MBC5 mapper,
APU, SDL2 platform layer, ImGui debug overlay) all lives in
[**`sp00nznet/gb-recompiled`**](https://github.com/sp00nznet/gb-recompiled): the
same runtime that powers the Pokémon Gold / Crystal and Link's Awakening DX recomps.

> **Optional: nicer function names.** By default the recompiler names functions
> `func_<bank>_<addr>`. If you analyse a ROM in Ghidra (with the GhidraBoy SM83
> extension), `gbrecomp/tools/ghidra/` will run a headless analysis, export the
> function/symbol names, and feed them back so the generated C reads e.g.
> `AdvanceLogoState` instead of `func_03_4d23`:
> ```bash
> export GHIDRA_INSTALL_DIR=/path/to/ghidra
> python gbrecomp/tools/ghidra/run_ghidra.py roms/oracle-of-ages.gbc -o ghidra_out
> python gbrecomp/tools/ghidra/build_names.py ghidra_out -o ages/names.sym
> ./gbrecomp/build/bin/gbrecomp.exe roms/oracle-of-ages.gbc -o ages/ --names ages/names.sym
> ```
> See `gbrecomp/tools/ghidra/README.md` for details.

## Building

### Prerequisites

- Windows 10/11
- MSYS2 with MinGW64:
  `pacman -S mingw-w64-x86_64-toolchain mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-SDL2`
- Legally-obtained Oracle of Ages and/or Oracle of Seasons ROMs (`.gbc`)

### One-time setup

```bash
git clone --recurse-submodules https://github.com/sp00nznet/oracle-recompiled.git
cd oracle-recompiled
```

If you forgot `--recurse-submodules`:

```bash
git submodule update --init --recursive
```

### Generate the C output for each game

See the [gb-recompiled README](https://github.com/sp00nznet/gb-recompiled) for the
exact recompiler invocation. Drop your ROMs into `roms/` and point the tool at them:

```bash
# First, build the recompiler tool itself (only needed once)
cd gbrecomp && mkdir -p build && cd build && cmake -G Ninja .. && ninja && cd ../..

# Oracle of Ages
./gbrecomp/build/bin/gbrecomp.exe roms/oracle-of-ages.gbc -o ages/

# Oracle of Seasons
./gbrecomp/build/bin/gbrecomp.exe roms/oracle-of-seasons.gbc -o seasons/
```

This produces, per game, `oracle_of_<game>.c` (~85 MB), `oracle_of_<game>_rom.c`
(~6 MB ROM bytes as a C array), `oracle_of_<game>.h`, `oracle_of_<game>_main.c`,
and a fresh `CMakeLists.txt`. **All five are gitignored**: only the
hand-curated `CMakeLists.txt` patch (one line, fixes the runtime path for our
monorepo layout) is committed via a tracked override in this README's "Layout
caveat" below.

> **Layout caveat.** The recompiler auto-generates a `CMakeLists.txt` per
> game that's correct in shape but needs two tweaks for this layout, both
> already applied in the committed CMakeLists files (so a regeneration
> from a clean ROM checkout will overwrite them; re-apply if you do):
>
> 1. **Runtime path**: auto-gen assumes the output sits at
>    `gbrecomp/<game>/`, so `GBRT_DIR` points to `../../runtime`. We need
>    `../gbrecomp/runtime`:
>    ```bash
>    sed -i 's|../../runtime|../gbrecomp/runtime|' \
>      ages/CMakeLists.txt seasons/CMakeLists.txt
>    ```
> 2. **Missing runtime sources**: `platform_sdl.cpp` in the runtime calls
>    into `menu_gui_*`, `asset_viewer_*`, and `hwtrace_*`, but auto-gen
>    only adds `gbrt.c`, `ppu.c`, `audio.c`, `interpreter.c`, and
>    `platform_sdl.cpp`. Without the other three you get undefined-symbol
>    link errors. Add to the `add_library(gbrt STATIC ...)` block:
>    ```
>    ${GBRT_DIR}/src/hwtrace.c
>    ${GBRT_DIR}/src/menu_gui.cpp
>    ${GBRT_DIR}/src/asset_viewer.cpp
>    ```
>    and add `${GBRT_DIR}/src` to `target_include_directories`.

### Build

```bash
PATH="/c/msys64/mingw64/bin:$PATH"

# Ages
cmake -S ages -B ages/build -G Ninja
cmake --build ages/build           # ~3M lines of C → expect a long compile
./ages/build/oracle_of_ages.exe

# Seasons
cmake -S seasons -B seasons/build -G Ninja
cmake --build seasons/build
./seasons/build/oracle_of_seasons.exe
```

## Expected ROM Hashes

These are the (U) [C][!] revisions, the ones the recompiler is being targeted against.

| Game              | SHA-1                                      | MD5                                |
|-------------------|--------------------------------------------|------------------------------------|
| Oracle of Ages    | `880374fb978b18af4aa529e2e32f7ffb4d7dd2f4` | `c4639cc61c049e5a085526bb6cac03bb` |
| Oracle of Seasons | `ba1268290fb2b1b70505d2d7b5825fc8a4816a4b` | `f2dc6c4e093e4f8c6cbea80e8dbd62cb` |

Both are 1,048,576 bytes (1 MB), MBC5+RAM+BATTERY, CGB-only.

## Repository Layout

```
.
├── README.md                  # this file
├── .gitmodules                # gbrecomp submodule pointer
├── .gitignore                 # blocks ROMs and generated rom.c artifacts
├── gbrecomp/                  # shared submodule → sp00nznet/gb-recompiled
├── patches/                   # runtime patch for the submodule (17/12) plus the older 15/12 diff
├── platform3ds/               # 3DS port: backend, HUD, build script, tests and evidence
├── roms/                      # gitignored: drop your own ROMs here
├── ages/
│   ├── CMakeLists.txt              # regenerated by gbrecomp; one-line path fix needed
│   ├── oracle_of_ages.h            # generated, gitignored
│   ├── oracle_of_ages.c            # generated, gitignored (~86 MB)
│   ├── oracle_of_ages_main.c       # generated, gitignored: entrypoint
│   └── oracle_of_ages_rom.c        # generated, gitignored (~6 MB ROM-as-C-array)
├── seasons/                        # same shape as ages/, with oracle_of_seasons_*
│   └── …
└── screenshots/
```

## A Note on the Linked-Game Passwords

The Oracles can talk to each other. A finished Seasons cart hands the player a
password that, typed into a fresh Ages save, opens a continuation story, and
vice versa. Two binaries, one save world. Verifying that handshake works
end-to-end across the recompiled builds is a milestone in the status table above
and possibly the most fun this project will produce.

## Legal

This repository ships **no ROM, no game code, and no game assets** (nothing
you could rebuild the game from).

- No ROM bytes, no decompiled sources, no extracted audio, no ripped sprite or
  tile sheets.
- The recompiler's output (`rom.c`, `rom_rom.c`, `rom.h`) is gitignored and
  **must be regenerated locally** from your own legally obtained ROM.
- Everything checked in is original glue code (MIT) or a pointer to a public
  upstream (the `gbrecomp` submodule).

The only Nintendo/Capcom-owned content here is a handful of small
**screenshots** in `screenshots/`: captured framebuffer frames used to show
progress. They remain © Nintendo / Capcom, are included for identification and
commentary (fair use), and are not game assets you could rebuild the game from.

This is a personal preservation and education project. Don't redistribute ROMs.

## Credits & Acknowledgements

- **Games**: Nintendo / Capcom Flagship (Oracle of Ages & Oracle of Seasons, 2001)
- **Recompiler**:
  [arcanite24/gb-recompiled](https://github.com/arcanite24/gb-recompiled)
  with CGB fixes, runtime extensions, and SDL2 frontend in
  [sp00nznet/gb-recompiled](https://github.com/sp00nznet/gb-recompiled)
- **Reference emulators**: two, with different jobs:
  [PyBoy](https://github.com/Baekalfen/PyBoy) is the *scriptable* oracle used
  for debugging here (its `tools/` ground-truth tracer feeds the recompiler,
  and `pyboy.memory[addr]` per-frame probing pinned the serial bug; see
  "Solved" above); [SameBoy](https://github.com/LIJI32/SameBoy) by LIJI32 is
  the *accuracy* reference that the runtime's `--hw-trace` mode diffs against
  scanline-by-scanline.
- **Frontend**: [Dear ImGui](https://github.com/ocornut/imgui) + [SDL2](https://www.libsdl.org/)
- **Disassembly references** (for triage only, not build inputs):
  [oracles-disasm](https://github.com/stewmath/oracles-disasm) by stewmath et al.
- **Prior art in the sp00nznet recomp family**:
  [pokemon-gold](https://github.com/sp00nznet/pokemon-gold) ·
  [pokemon-crystal](https://github.com/sp00nznet/pokemon-crystal) ·
  [LinksAwakening](https://github.com/sp00nznet/LinksAwakening)
