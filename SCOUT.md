# Scout: RollerCoaster Tycoon (OpenRCT2) on the Tanmatsu

**Verdict: no-go.** OpenRCT2 holds 157 MB of heap in play with the smallest scenario loaded (measured), and
the badge has about 25 MB. The sprite data alone is 46 MB for that scenario and 94 MB for a large one
(measured), the program is 7.5 MB as RV32 where an app may be 3.2 MB (measured), and the game state is one
73.6 MB block before a park is loaded (measured). The CPU is not the problem: a game tick costs 0.5 to 2.5
million host instructions and a full 800x480 redraw 18 to 49 million (measured).
A cut-down build still comes to about 30 MB by my estimate. What a go would need is at the end.

Scouted 2026-12-25 on a PC only. Nothing ran on the badge, and no badge command was given.
Upstream `OpenRCT2/OpenRCT2`, branch `develop` at `9de72181` (2026-12-25), GPL-3.0 (`upstream/licence.txt`),
shallow clone in `upstream/`. Game data: the owner's GOG copies, unpacked with innoextract into `gamedata/`
(never committed, nothing from them was run). Judged by `tanmatsu-skills` `port-game/references/choosing.md`.

Words used below: **read** = I read it in the code; **ran** = I ran it and give the output; **inferred** = my
estimate from those.

## The game data

- **RCT Classic 2.13.665 (GOG) is accepted as base data.** (read, ran) `classifyGamePath()` looks for
  `Data/g1.dat` (RCT2), then `Assets/g1.dat` (RCT Classic for Windows)
  (`upstream/src/openrct2/platform/Platform.Common.cpp:147-166`, `Platform.h:118`). The engine reads Classic's
  `.pob` objects and `.sea` scenarios (`object/ObjectRepository.cpp:74`, `scenario/ScenarioRepository.cpp:125`,
  `rct2/SeaDecrypt.cpp`). With `game_path` set to `gamedata/classic` in `config.ini`, three scenarios loaded,
  ran and drew. `openrct2-cli set-rct2` refuses this path, because it only checks `Data/g1.dat`; the config
  file works.
- **RCT Deluxe 1.20 (GOG) is an optional extra.** (read) `--rct1-data-path` adds RCT1's `csg1.dat` sprites
  and lets the `.SC4` scenarios load, on top of the base data. Not tried.
- The engine also needs its own objects package (`OpenRCT2/objects` v1.8.1, 2,504 JSON objects, 20 MB
  unpacked): without it the scenario load fails with "Object not found". It is OpenRCT2's own open data,
  named with its SHA-256 in `upstream/assets.json`; I downloaded it for the PC test and checked the hash.
- Sizes: Classic's `Assets` folder is 357 MB in 2,708 files (2,207 `.pob`, 139 `.sea`); `g1.dat` is
  16,954,893 bytes with 29,357 sprites.

## Measured numbers

Host: AMD Ryzen AI 7 PRO 350, GCC 16, one core. Headless build `openrct2-cli` (`-O2`), configured with
`DISABLE_GUI`, `DISABLE_OPENGL`, `DISABLE_NETWORK`, `DISABLE_HTTP`, `DISABLE_DISCORD_RPC`, `DISABLE_TTF`,
`DISABLE_FLAC`, `DISABLE_VORBIS`, `DISABLE_VERSION_CHECKER`, `ENABLE_SCRIPTING=OFF`. All built without a change
to upstream. The scenarios are Classic's own files; "play" is the scenario's start state run for some ticks,
not a park a player built up.

| Scenario | Peak RSS | Heap at the peak (load) | Heap in play | Object sprites | Host time a tick | Instructions a tick | Instructions a full redraw, 800x480 | 400x240 |
|---|---|---|---|---|---|---|---|---|
| Forest Frontiers (first scenario, empty park) | 214 MB | 188.7 MB | 158.3 MB | 23.0 MB | 0.004 ms | not counted | 17.5 M | 5.7 M |
| Diamond Heights (open park with rides and guests) | 220 MB | 192.8 MB | 162.3 MB | 26.6 MB | 0.07 ms | 0.47 M | 35.2 M | 11.0 M |
| Megaworld Park (the largest ready-made park) | 310 MB | 245.5 MB | 215.3 MB | 71.3 MB | 0.38 ms | 2.49 M | 49.0 M | 16.6 M |

- Peak RSS and tick time: `/usr/bin/time -v openrct2-cli simulate <scenario> 20000` (ran). The game makes 40
  ticks a second.
- Heap: valgrind massif on `simulate <scenario> 400`; "in play" is the last snapshot before exit (ran).
  `scout/massif_top.py` prints the sites.
- Instructions a tick: callgrind, the run with 1,200 ticks minus the run with 200, divided by 1,000 (ran).
- Instructions a redraw: callgrind collecting only inside `OpenRCT2::ViewportRender`, on
  `openrct2-cli screenshot <scenario> out.png 800 480`, with `multithreading = false` in `config.ini` (ran).
  With the default the paint runs in worker threads and the number comes out as 3.5 M, which is wrong: it
  misses the workers. This is one whole viewport at the closest zoom, without windows or toolbars. The game
  itself redraws only the parts that changed, so a usual frame costs less; that was not measured.
- Host time of a redraw was not timed. From the tick ratio (6.5 instructions a nanosecond) a Megaworld
  redraw is about 7.5 ms on the host (inferred).
- The software picture is right: `host/dh.800x480.png` shows Diamond Heights as the game draws it (ran, I
  looked at it).

### What holds the memory (ran, massif; Forest Frontiers in play, 158.3 MB)

| Bytes | What | Where |
|---|---|---|
| 73,629,096 | `GameState_t`, one block made before `main` | `GameState.cpp:42` |
| 23,038,460 | sprites of the scenario's loaded objects, each copied into RAM | `object/ImageTable.cpp:630,633` |
| 16,777,216 | tile elements (vector capacity; 1001 x 1001 tiles of 16 bytes is the floor) | `rct2/S6Importer.cpp:1304`, `world/Map.cpp:444` |
| 16,485,173 | `g1.dat`, read whole | `drawing/Drawing.Sprite.cpp:513` |
| 8,016,008 | one pointer for each of 1001 x 1001 tiles | `world/TilePointerIndex.hpp:30` |
| 6,360,010 | OpenRCT2's own `tracks.dat` (6.2 MB), `g2.dat`, fonts, palettes, read whole | `drawing/Drawing.Sprite.cpp:596` |
| 3,678,464 | 32 paint sessions of 114,952 bytes | `paint/Painter.cpp:41` |
| 8,934,781 | 735 smaller sites: object data, strings, indexes | |

`GameState_t` (read, and `sizeof` from a probe compile on the host):
- 33,553,920 bytes: `Entity_t entities[65535]`, 512 bytes each (`entity/EntityRegistry.h:25,34-36,59`). A
  guest is 368 bytes, a vehicle 260.
- 24,048,048 bytes: `std::array<std::vector<EntityId>, 1001*1001+1>`, the spatial index
  (`EntityRegistry.h:28,65`). On RV32 a vector is 12 bytes, so 12 MB.
- 15,952,000 bytes: 1,000 rides of 15,952 bytes (`Limits.h:19`).

At the load peak there are 30 MB more: the S6 file image (5.9 MB), a second tile vector (16 MB) and a larger
capacity of the first.

### Code size (ran)

RV32 objects with `riscv32-esp-elf-g++` 15.2.0, `-Os`, rv32imafc/ilp32f, `-ffunction-sections`
(`scout/rv32-objects.sh`): the engine (`src/openrct2`) and the windows (`src/openrct2-ui`), without network,
scripting, OpenGL and TTF. 629 of 635 files compiled. The six that failed are platform files a port replaces
or small ones (`Compression.cpp`, `String.cpp`, `StdInOutConsole.cpp`, `AudioMixer.cpp`, `Window.cpp`,
`UiContext.cpp`); headers of zip, png, zstd, ICU and SDL2 were borrowed from the host, and `int32_t` was
forced to `int`.

Trial link with `--gc-sections,-e,main,--unresolved-symbols=ignore-all`, libstdc++ linked in, **no** SDL, zlib,
zstd, libpng, libzip, ICU or ESP-IDF in it:

| Section | Bytes |
|---|---|
| `.text` | 4,036,842 |
| `.rodata` | 2,782,516 |
| `.eh_frame` + `.gcc_except_table` | 644,009 |
| flash image (text + read-only) | 7,463,367 |
| `.data` + `.sdata` (start values: internal RAM on the badge) | 330,702 |
| `.bss` | 3,078,600 |

Sum of the objects before the link: engine text 13.8 MB, windows 3.0 MB. For comparison the x86-64 `-O2`
headless binary (no windows): text 10,204,551, data 746,752, bss 3,096,344.

The launcher maps at most 50 pages of 64 KB, 3,200 KB, of an app. This program is 2.3 times that before the
libraries and ESP-IDF. The rest would have to run from PSRAM as overlays (the tanmatsu-scummvm way), which
takes 4.3 MB or more of the 25 MB and runs slowly: code past the 256 KB L2 cache ran at 0.13 to 0.56
instructions a cycle from PSRAM (`choosing.md`, "A JIT on the P4").

`.bss` is mostly four tables: `LightFx` lists and textures 1.4 MB (a feature that is off by default),
`ScrollingText::_drawScrollTextList` 0.66 MB, `_researchedSceneryItems` 0.33 MB. `.data` is mostly
`Ui::Windows::gDropdown`, 282,664 bytes.

## C++ features and libraries (read)

| Feature | Use | Can it go |
|---|---|---|
| Exceptions | `throw` in 62 files, `catch` in 52; the loaders report errors with them | No. ESP-IDF has them; they cost the 0.64 MB of tables above. |
| RTTI | `dynamic_cast` in 2 files, `typeid` in 1 | Nearly; small patches. |
| Threads | `JobPool` for object loading (`object/ObjectManager.cpp:653`) and for painting (`interface/Viewport.cpp:909-987`), `BackgroundWorker`, `FileWatcher` | Painting has a switch (`multithreading` in `config.ini`). Object loading needs a patch or a pool of one. |
| `std::filesystem` | 26 files | No; the port must supply it over FAT (tanmatsu-settlers2 met this with Boost's). |
| ICU | 2 files: `core/RTL.ICU.cpp`, `core/String.cpp` (code page conversion, compare) | Yes, by a small replacement for Latin-1 and UTF-8. |
| libzip | `core/Zip.cpp`: `.parkobj` objects, asset packs | Yes for RCT2's own objects, which are single files. |
| libpng | `core/Imaging.cpp`: 2,504 JSON objects carry or name images; screenshots | No: OpenRCT2's own objects (terrain, paths, peep animations) are needed to load any park. |
| zlib, zstd | `core/Compression.cpp`: the `.park` save format | No. |
| OpenSSL | `core/Crypt.OpenSSL.cpp`: SHA-1 and SHA-256 for `OrcaStream`, the scenario patcher, network keys | Replace by mbedTLS or a small SHA. |
| nlohmann json | all OpenRCT2 objects, config | No. |
| freetype, fontconfig | `DISABLE_TTF` | Yes (ran). |
| OpenGL, network, HTTP, Discord, scripting | build options | Yes (ran). |
| SDL2 | `openrct2-ui`: window, input, audio mixer, `HardwareDisplayDrawingEngine` | Replaced by the port; the 8-bit `X8DrawingEngine` is in the engine itself (`drawing/X8DrawingEngine.cpp`). |
| `double` | 16 files, not looked at one by one | Not measured. |

The software picture is 8-bit with a palette, which is what the badge's display path wants. That part is a
good sign and the only easy one.

## Against `choosing.md`

| Check | Result |
|---|---|
| Software renderer in upstream, in use | Yes. The 8-bit engine is the default one and the headless one. |
| Original minimum hardware | RollerCoaster Tycoon 2: a Pentium II 300 with 64 MB. RollerCoaster Tycoon 1: a Pentium 90 with 16 MB. OpenRCT2 is the RCT2 engine with every limit raised. (From memory of the boxes, not checked today.) |
| "A modern rewrite with raised limits" | Yes, this is that hard sign: 65,535 entities for RCT2's 10,000, a 1001 x 1001 map for 256 x 256, 1,000 rides for 255. |
| "A cache or buffer sized from the data" | Yes: every sprite of `g1.dat`, of OpenRCT2's own packs and of every loaded object is in RAM. |
| "A loader that reads a whole file and then copies it" | Yes: the S6 import holds the file image and two tile arrays at once. |
| Large tables with start values | 0.33 MB of `.data`, as much as the internal RAM that is free at start (330,679 bytes in `choosing.md`). |
| App image | 7.5 MB against 3.2 MB. |
| Licence | GPL-3.0; the sibling ports' GPL files fit. No problem here. |
| Game data | The owner's Classic copy works. No problem here. |
| CPU | Fits. See below. |

### CPU (inferred from the measured counts)

A tick of a large park is 2.5 M host instructions and there are 40 a second: 100 M a second. The P4 runs
360 M cycles a second on each core; with RV32 needing somewhat more instructions and a rate of 0.3 to 0.5
instructions a cycle on data in PSRAM, one core gives about 100 to 180 M a second. So a large park would run
at about full speed or a little under, a usual park well within it, and a full-screen redraw would take 0.1
to 0.5 s, with partial redraws in between. For a management game that would do. None of this was run on the
badge.

## What could be cut, and why it still does not fit (inferred)

The badge has 32 MB of PSRAM, about 28.4 MB free at an app's start and about 25 MB beside the frame buffers.

| Part | Now | After the cut | The cut |
|---|---|---|---|
| Code that does not fit in the app | - | 4.3 MB+ | overlays in PSRAM, and they run slowly |
| `.bss` | 3.1 MB | 1.5 MB | remove `LightFx`, shrink the scrolling text table |
| Entities | 33.6 MB | 5.1 MB | `kMaxEntities` 65,535 to RCT2's 10,000 |
| Spatial index | 24.0 MB (12 MB on RV32) | 0.8 MB | map limit 1001 to 256 |
| Rides | 16.0 MB | 4.1 MB | 1,000 to RCT2's 255 |
| Tile elements | 16.8 MB | 3.1 MB | RCT2's limit of 0x30000 elements |
| Tile pointers | 8.0 MB (4 MB on RV32) | 0.3 MB | map limit 256 |
| Paint sessions | 3.7 MB | 0.5 MB | a pool of 4 |
| Small sites | 8.9 MB | about 6 MB | 32-bit pointers; not looked into |
| `g1.dat`, `tracks.dat`, `g2.dat` | 22.8 MB | \ | |
| Object sprites | 23 to 71 MB | 4 MB for all sprites | a cache that reads sprites from the card when drawn |
| Frame buffer, 8-bit | - | 0.4 MB | |
| **Sum** | 158 to 215 MB | **about 30 MB** | |

So with every limit set back to RollerCoaster Tycoon 2's own, and a sprite cache that does not exist, the sum
is still over 25 MB, and the load peak (file image plus a second tile array) comes on top.

None of these cuts is platform glue:
- The limits are constants in upstream headers that many files use, and the save format carries them. A park
  saved by another OpenRCT2 with more than 10,000 entities or a larger map would not load.
- The sprite cache is the big one. Drawing code takes `G1Element::offset` as a pointer to pixels that stay in
  RAM (`drawing/Drawing.Sprite.cpp:513-526`, `object/ImageTable.cpp:630`). A cache changes the sprite store,
  the object loader and every place that keeps such a pointer, and each miss is a read from the card in the
  middle of a draw.
- That breaks rule 4 of the skill (upstream unmodified): the result is a fork of a code base of 614,000
  lines that upstream changes every day.

## What a go would need

Any one of these changes the answer; none of them is there today.

1. **A badge with far more RAM.** The measured need is 158 MB for the smallest scenario. A board with 64 MB
   would still need every cut above.
2. **A sprite store that reads from the card on demand, in upstream or in a fork**, together with limits set
   back to RCT2's. Then the estimate is about 30 MB, so the code overlays or the entity count must shrink
   further (5,000 entities and 100 rides save 5 MB more: about 25 MB, with no room left). That is an engine
   project of weeks with a doubtful end, not a port.
3. **Another engine.** RollerCoaster Tycoon 1 ran in 16 MB, which the badge has. I know of no open engine
   that reads RCT1 data natively: OpenRCT2 imports RCT1 scenarios into its RCT2 model and still needs the RCT2
   or Classic base data. An early OpenRCT2 (2015 to 2017, C, RCT2's fixed limits) would have a game state of
   a few MB, but it also holds `g1.dat` and all object sprites in RAM, and RCT2 asked for 64 MB. Not built,
   not measured.

## What was not verified

- Nothing on the badge. The CPU estimate, the 25 MB figure and the "after the cut" column are estimates.
- A park that a player built up over hours. The three scenarios are start states; a late park has more
  guests and more loaded objects than Megaworld's start.
- A frame as the game draws it (dirty parts only) and the cost of the windows, which the headless build
  leaves out.
- RCT1 data (`--rct1-data-path`) and the `.SC4` scenarios.
- Whether the 0.33 MB of `.data` could be moved to PSRAM, and the size of the libraries and ESP-IDF on top
  of the 7.5 MB.
- The minimum hardware of the original games is from memory.
- Prior art: I did not search for an OpenRCT2 port to a small machine.

## Files

- `scout/rv32-objects.sh`: the RV32 object build for the size measure. Not a port build.
- `scout/massif_top.py`: prints the allocation sites of a massif snapshot.
- `host/` (git-ignored): `pc/` the headless PC build, `rv32/` the RV32 objects and `trial.elf`, `deps/` a
  local libzip (the host had none), `xdg/OpenRCT2/config.ini` the test configuration, `massif.*.out` and
  `cg.*` the measurements.

To repeat a measurement:

```
R=~/Projects/tanmatsu-rct; export XDG_CONFIG_HOME=$R/host/xdg HOME=$R/host/xdg; cd $R/host/pc
/usr/bin/time -v taskset -c 3 ./openrct2-cli simulate "$R/gamedata/classic/Assets/diamond heights.sea" 20000
taskset -c 3 ./openrct2-cli screenshot "$R/gamedata/classic/Assets/diamond heights.sea" out.png 800 480
```
