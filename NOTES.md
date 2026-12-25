# RollerCoaster Tycoon (OpenRCT2) on the Tanmatsu: notes

State: scouted on the PC, 2026-12-25. **Verdict: no-go** (memory and code size). The numbers are in SCOUT.md.
No port was started, and nothing ran on the badge.

## The human's answers

- 2026-12-25: "Cannon Fodder 1 and 2 from GoG in Downloads . . and so is RCT . . let's go on both".
  Not watching; no questions asked. Open questions are at the end of this file.

## Decisions

- Upstream: OpenRCT2/OpenRCT2 `develop` at 9de72181 (2026-12-25), GPL-3.0 (`upstream/licence.txt`),
  shallow clone in `upstream/` (git-ignored during the scout; a submodule only after a go).
- Game data: the owner's GOG installers, unpacked with innoextract (not run) into `gamedata/classic`
  (RCT Classic 2.13.665) and `gamedata/rct1` (RCT Deluxe 1.20). Both git-ignored.
- OpenRCT2 accepts RCT Classic as base data: `classifyGamePath()` looks for `Assets/g1.dat`
  (`upstream/src/openrct2/platform/Platform.Common.cpp:147-166`, `Platform.h:118`), and reads its
  `.pob` objects and `.sea` scenarios (`object/ObjectRepository.cpp:74`, `scenario/ScenarioRepository.cpp:125`).
- All builds and tests on one core (`taskset -c 3`, `-j1`), trees in `host/`.

## Badge protocol

No badge command was given yet.

## Build list

- none yet (PC scout builds only, in `host/`).

## Measured so far (PC only)

- Heap in play, smallest scenario: 158.3 MB; peak RSS 214 MB. Largest ready-made park: 215.3 MB, 310 MB.
- `GameState_t` is one 73.6 MB block before a park loads; sprites in RAM 46 to 94 MB.
- A tick: 0.47 M (Diamond Heights) to 2.49 M (Megaworld) host instructions; a full 800x480 redraw 17.5 to 49 M.
- RV32 `-Os` trial link, engine and windows, no libraries: 7,463,367 bytes of flash image, `.data` 330,702,
  `.bss` 3,078,600.

## Lessons for the skill

- OpenRCT2 (RollerCoaster Tycoon 2 engine) is a no-go for the badge: 158 MB of heap in play with the smallest scenario, of which a 73.6 MB `GameState_t` (65,535 entities of 512 bytes, a `std::vector` for each of 1001 x 1001 tiles, 1,000 rides of 16 KB) and 46 MB of sprites held whole in RAM; 7.5 MB as RV32 `-Os` before any library. The CPU would do: 0.5 to 2.5 M host instructions a tick at 40 ticks a second, 18 to 49 M for a full 800x480 redraw. Source: SCOUT.md, "Measured numbers" (this repository, the scout commit). Badge: no. Belongs: choosing.md, "Hard signs", row "A modern rewrite with raised limits", next to KeeperFX; and SKILL.md's or choosing.md's list of scouted no-gos.
- Read `sizeof` of the engine's state struct and its limit constants before any build: `kMaxEntities = 65535` times a 512-byte union and a map limit of 1001 gave the verdict in ten minutes of reading; the one-hour build only confirmed it. A `-O0 -g` compile of one probe file and `gdb -batch -ex 'p sizeof(T)'` gives the sizes without a full build. Source: upstream `src/openrct2/entity/EntityRegistry.h:25-65`, `world/MapLimits.h:20`; SCOUT.md. Badge: no. Belongs: choosing.md, "The check, in order", step 6.
- Callgrind with `--toggle-collect=<function>` counts only the thread that is inside that function. OpenRCT2 paints in a job pool, and a frame came out as 3.5 M instructions where it is 35 M with `multithreading = false`. Switch the engine's worker threads off before counting a frame. Source: SCOUT.md, "Measured numbers"; upstream `interface/Viewport.cpp:909-987`. Badge: no. Belongs: diagnostics.md, "Test on the host first".
- For a code-size scout, a full cross build is not needed: compile every source file to an RV32 object with the host's library headers borrowed into one include folder (zip, png, zstd, ICU, SDL2), then one trial link with `--gc-sections,-e,main,--unresolved-symbols=ignore-all`. 629 of 635 files of OpenRCT2 compiled that way in about 25 minutes on one core, with `int32_t` forced to `int` (`-U__INT32_TYPE__ -D__INT32_TYPE__=int`) as tanmatsu-dk2 did. Source: `scout/rv32-objects.sh`. Badge: no. Belongs: choosing.md, "Build natively first".
- A GOG installer of RollerCoaster Tycoon Classic unpacks with `innoextract` to an `Assets` folder (357 MB, `.pob` objects, `.sea` scenarios, one `g1.dat`), and OpenRCT2 takes it as base data when `game_path` in `config.ini` names the folder above `Assets`; `openrct2-cli set-rct2` refuses it because it checks only `Data/g1.dat`. OpenRCT2 also needs its own `objects.zip` (assets.json) or every scenario fails with "Object not found". Source: upstream `platform/Platform.Common.cpp:147-166`; SCOUT.md, "The game data". Badge: no. Belongs: choosing.md, step 8 (game data), as an example.

## Open questions for the owner

- The verdict is no-go. Is the fork route wanted anyway (limits set back to RCT2's, a sprite cache reading
  from the card, code overlays in PSRAM)? My estimate is still about 30 MB against 25 MB: SCOUT.md, "What a
  go would need".
- `gamedata/` holds 1.1 GB of unpacked game files and `host/` 0.35 GB of build trees. Both are git-ignored.
  May they be deleted now that the scout is done? I kept them so the numbers can be repeated.
- Do you know an open engine for RollerCoaster Tycoon 1 that is not OpenRCT2? I did not search; RCT1 ran in
  16 MB.
