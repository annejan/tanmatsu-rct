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

---

# Second scout: OpenRCT2 v0.3.5.1, "RCT2 with its old limits" (2026-12-25)

The owner's answer to the no-go above: "Rct2 with old defaults sounds fun". So: the last OpenRCT2 that still
has RollerCoaster Tycoon 2's own limits, plus a sprite store that leaves the pixels on the card.

**Verdict: fits on paper, by a small margin; go for a first run on the badge.** PC only so far.

## Which version (read: `distribution/changelog.txt`, the tags, the sources)

- **v0.3.5.1** (`61c67afc`, 2021-11-21) is the last release before 0.4.0, "New save format with increased
  limits". It has RCT2's limits: 10,000 entities (`world/Entity.h:14`), a 256 x 256 map, 255 rides
  (`ride/Ride.h:47`), 0x30000 tile elements (`rct2/RCT2.h:31-32,59`). It needs no original executable (that
  ended with 0.1.0, 2017). An entity slot is 512 bytes here too (`world/Sprite.h:24`), not 256.
- It is not "still C": the tree was all C++ by v0.1.2 (2018; 390 `.cpp`, no `.c`). v0.3.5.1 has 550 `.cpp`
  files, 587,000 lines, C++17.
- **RCT Classic**: `g1.dat` and the objects are taken since 0.1.2, `.sea` scenarios since 0.3.0. But this
  version looks only for `Data/g1.dat` (`config/Config.cpp:852`; "Fully support RCT Classic as a base install
  path" came in 0.4.2). Classic's `Assets` folder under the name `Data` works: on the PC a folder of links
  (`host/rct2view/{Data,ObjData,Scenarios,Tracks}`, all to `gamedata/classic/Assets`); on the card the folder
  gets that name. Three Classic scenarios load, run and draw (ran). The owner has no RCT2 itself.
- It builds unchanged with GCC 16 when eight standard headers are force-included and `-Werror` is off (ran).
- Its own objects package is v1.0.21 (3.2 MB zip, 339 of its JSON files used by Forest Frontiers).

## Measured (PC, one core, `-O2`, headless, upstream unchanged)

| Scenario | Peak RSS | Heap in play | of it sprites | Instructions a tick | a full redraw 800x480 | 400x240 |
|---|---|---|---|---|---|---|
| Forest Frontiers | 86 MB | 53.2 MB | 41.9 MB | not counted | 8.5 M | 2.7 M |
| Diamond Heights | 90 MB | 56.6 MB | 44.9 MB | 0.31 M | 25.7 M | 8.0 M |
| Megaworld Park | 144 MB | not taken | | not counted | 36.7 M | not taken |

Static data on top of the heap: `.bss` 7.8 MB on x86-64 (the entity list is 5.1 MB of it).
The load peak is 130 MB of heap, 100 MB of it one buffer (`SawyerChunkReader::AllocateLargeTempBuffer`, 96 MB
asked for and mostly never touched): that has to become small on the badge.

RV32 `-Os` trial link as before (engine and windows, no libraries; 5 small files of 472 missing):
`.text` 3,339,836, `.rodata` 1,625,012, unwind tables 622,633: **flash image 5,587,481 bytes**;
`.data` 83,276; `.bss` 7,005,864 (entity list 5,120,000, spatial index 786,444, scrolling text 666,624).
Sizes on RV32: `Peep` 184 bytes, `Staff` 208, `Vehicle` 248, `Ride` 1,408, a sprite index entry 20.

## How many sprite bytes a view touches (ran; `scout/patches/v0.3.5.1-sprite-log.patch`, `scout/sprite-sweep.sh`)

Each sprite that `gfx_get_g1_element()` hands out while a view is drawn, counted once, with its pixel bytes:

| Scenario | One view 800x480 | One view 400x240 |
|---|---|---|
| Forest Frontiers | 35 sprites, 78 KB | 20 sprites, 39 KB |
| Diamond Heights | 501 sprites, 423 KB | 236 sprites, 202 KB |
| Megaworld Park | 1,125 sprites, 992 KB | 625 sprites, 586 KB |

Megaworld drawn from 441 camera positions, a grid over the whole map at 800x480: 11,482 different sprites,
**13.96 MB**, of the 16.5 MB of `g1.dat` plus 71 MB of object sprites that the park holds. The largest single
view on that grid: 774 sprites, 797 KB. So a cache of 2 to 4 MB holds several whole views, and a scroll
brings in a small part of one view at a time. Windows and text were not in these pictures.

## The sprite store (written, and run on the PC)

`components/openrct2/port/overlay/src/openrct2/drawing/rct_store.{h,cpp}`, put in by
`components/openrct2/patch_engine.py` with 9 edits in two upstream files (the submodule is unchanged):
- `g1.dat` and `g2.dat`: only the index is read; a sprite's `offset` becomes a handle (a number below 4 MB,
  where no program has data) that names the file position and the length.
- Object sprites: `ImageTable::AddImage()` appends the pixels to a pack file on the card and keeps a handle.
  The pack starts again when no object is loaded.
- `gfx_get_g1_element()` resolves a handle to a copy of the element whose `offset` points into a ring of
  cached pixels (4 MB in the test). A pointer stays good for the next 768 KB of loads, which covers the up
  to three sprites of one draw call.

Result, the same three screenshots as the unchanged build (ran):

| Scenario | Picture | Heap in play, with a 4 MB cache and the 4.6 MB import object still held | Peak RSS | Pack file |
|---|---|---|---|---|
| Forest Frontiers | every pixel equal | 18.8 MB (was 53.2) | 55 MB (was 86) | 19.9 MB |
| Diamond Heights | every pixel equal | not taken | 51 MB (was 90) | 23.4 MB |
| Megaworld Park | every pixel equal | 30.0 MB | 79 MB (was 145) | 64.5 MB |

What is left of the 18.8 MB (Forest Frontiers, 64-bit): the S6 import object 4.6 MB (freed after a load in
the game), the cache 4.2, the image list 2.3 and the store's table 1.0 and the object tables 1.4 (all three
per sprite), the map 1.6, the object index 1.3, the rest about 2.4. Megaworld has 190,000 sprites, and the
three per-sprite tables take 13 MB there (60 bytes a sprite on the PC, about 52 on the badge): that park needs
smaller tables or does not fit.

## Budget for the badge (inferred from the numbers above)

About 25 MB of PSRAM beside the frame buffers; an app may be 3.2 MB in flash.

| Part | Forest Frontiers | Note |
|---|---|---|
| Engine code and constants | 6.0 MB in PSRAM | 5.6 MB measured plus libraries; as one plugin loaded from the card, the tanmatsu-scummvm way. Flash holds only ESP-IDF and the loader. |
| `.bss` | 7.0 MB | 4.4 MB if an entity slot can be 256 bytes |
| Heap in play without cache | about 7.5 MB | 9.9 MB on the PC |
| Sprite cache | 2 MB | |
| **In play** | **about 22.5 MB** | |
| While a park loads | plus 4.6 MB (S6 image), no cache yet | needs the chunk reader to decode in place and the cache made late: about 25 to 26 MB |

So it fits in play and is at the limit while a park loads. Levers, none measured on the badge: 256-byte
entity slots (2.6 MB), part of the engine in flash (up to 2.5 MB; needs a split link), a smaller cache.

## The data that one scenario needs (ran: `strace` of a load and one drawn view)

Forest Frontiers opens 604 files, 37.1 MB: `g1.dat` 17.0 MB, 260 `.pob` objects 16.6 MB, the scenario 0.5 MB,
OpenRCT2's `g2.dat` 1.6 MB, 339 JSON objects 0.7 MB, two language files 0.2 MB, three index files 0.5 MB.
All of Classic's `Assets` is 357 MB.

## Not verified

Everything on the badge: the plugin link of a C++ engine with exceptions, the real free PSRAM, the speed of
code that runs from PSRAM, the speed of small reads from the card in the middle of a draw, the write speed of
the 20 MB pack at each load. On the PC: a park after hours of play, the windows, sound, saving.

# Part 3: on the badge (2026-12-25)

The route of part 2 was built and run. Verdict: **go, as a first run**. Forest Frontiers loads and is drawn
on the badge; nobody played it. The story of the five runs and every number are in NOTES.md, "Build list"
and "On the badge". Against the budget of part 2:

| Part | Part 2, on paper | On the badge (run 5) |
|---|---|---|
| App in flash | "ESP-IDF and the loader" | 887,408 bytes, 14 AppFS pages |
| Engine code and constants in PSRAM | 6.0 MB | 5.18 MB (code 3.09, constants 1.57, unwind tables 0.52) |
| `.bss` | 7.0 MB (4.4 MB with 256-byte slots) | 5.09 MB with 320-byte entity slots |
| Heap in play with the 2 MB cache | about 9.5 MB | 12.4 MB (20.31 MB free before the plugin, 7.91 MB in play) |
| Lowest free PSRAM while the park loads | "at the limit" | 4.18 MB |
| Pictures a second | not estimated | 31.5 with the park, 37.1 on the title screen |
| Load of the park | not estimated | 141.6 s |

What part 2 did not see, and the badge showed:

- The heap in play is 2.9 MB more than the paper said: the app's two RGB565 pictures (1.5 MB) and the
  8-bit picture were not in the PC number.
- Three faults that the PC build of the same patched tree could not show: the ELF hash of 9 characters, an
  object in a zip with PNG pictures (libzip and libpng were stubs on the badge only), and
  `std::thread::hardware_concurrency()` = 0 with a division that does not trap on RISC-V.
- The load time. 20 MB of sprites are written to the pack file at every load, and each ride's vehicles are
  drawn once to measure them, which reads them back from the card.
- The largest cost in play is not the engine: 44.5 % of the game task is the app's palette conversion of
  the whole 800x480 picture, about 28 % is the engine.

Still not verified: see NOTES.md, "Not verified".

## Part 4: after the test round (2026-12-25)

All on the badge, Forest Frontiers, details in NOTES.md ("Test round with nobody at the badge").

| | Part 3 (run 5) | Now (runs 6 to 10) |
|---|---|---|
| Engine start to first picture | 141.6 s | 19.8 s (170.5 s once, for a new object index and an empty pack) |
| Pictures a second, view still | 31.5 | 35.8 |
| Game updates a second, view still | not counted | 39.9 to 40.1 of 40 |
| Pictures and updates a second, view scrolling | not measured | 4.9 to 18.2 (average 11.8) and 26.3 |
| PSRAM free in play | 7.91 MB | 7.86 to 7.92 MB over 580 s |
| Save and load of a park | not done | 2.5 s and 5.2 s; the save takes 4.7 MB beside the park |

The go of part 2 stands for a park of this size. The open risk moved from memory and load time to the
time of a full redraw: a view that moves costs 39 to 175 ms of engine drawing a picture.
