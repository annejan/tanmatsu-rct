# RollerCoaster Tycoon (OpenRCT2) on the Tanmatsu: notes

State: scout on the PC. See SCOUT.md for the numbers and the verdict.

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

## Lessons for the skill

## Open questions for the owner

