# RollerCoaster Tycoon 2 (OpenRCT2 v0.3.5.1) on the Tanmatsu: notes

State, 2026-12-26: the engine runs on the badge as a plugin in PSRAM, loads the scenario Forest Frontiers
in 19.8 s (141.6 s before the cuts) and runs the game at its 40 updates a second, also while the view
scrolls, at 23 to 31 pictures a second then (12 to 24 before the work of "Scrolling made faster"), with
7.7 MB of PSRAM free. The owner played it with the keyboard and a USB mouse (a path, the start of a ride,
a clean exit) and saw the faster scrolling. A script placed a path tile, saved the park and loaded it
again. There is no sound, the app opens one park without a scenario list, and the card holds the data of
one park. Release 0.1.0 is prepared locally, not published. The numbers of the scouts are in SCOUT.md.

## The human's answers

- 2026-12-25: "Cannon Fodder 1 and 2 from GoG in Downloads . . and so is RCT . . let's go on both".
- 2026-12-25, after the no-go of current OpenRCT2: "Rct2 with old defaults sounds fun", "Closer to original
  too ;-)". So the goal is RollerCoaster Tycoon 2 at its original limits.
- 2026-12-25, about game data: "let them copy their data a bit coordinated since I'm not there to put SD in
  PC". Data goes over badgelink, one worker at a time, the smallest set first.
- 2026-12-25, about AppFS: "Have it uninstall after test or clean AppFS for me". The tanmatsu tools that I
  may use have no uninstall, so `com.annejan.rct` is still installed; see the open questions.
- Not watching; no questions asked. Open questions are at the end of this file.

## Decisions

- Engine: OpenRCT2 tag `v0.3.5.1` (61c67afc, 2021-11-21), GPL-3.0. It is the last release with RCT2's own
  limits (10,000 entities, a 256 x 256 map, 255 rides, the SV6 park file). `develop` is a no-go (SCOUT.md,
  part 1): 158 MB of heap in play.
- Upstream is an unchanged submodule (`components/openrct2/OpenRCT2`). All changes are made at configure
  time by `components/openrct2/patch_engine.py` into the build folder, and by files in `port/overlay`.
- The engine is not in the app. It is `rct.plg`, 5.2 MB, loaded from `/sd/rct` into a static PSRAM array of
  the app (after tanmatsu-scummvm's plugins). The app (0.89 MB in AppFS) holds ESP-IDF, the C and C++
  libraries, the port kit and the loader. Reason: 3.1 MB of code and 1.6 MB of constants do not fit the
  3.2 MB that an app's code may take.
- Sprites stay on the card. `rct_store` keeps one index entry a sprite, reads `g1.dat` and `g2.dat` by
  offset, appends the sprites of loaded objects to `/sd/rct/user/sprites.pak`, and holds a 2 MB ring cache.
  Three PC screenshots (Forest Frontiers, Diamond Heights, Megaworld Park) are pixel-equal to upstream's.
- No libzip, libpng, ICU, OpenSSL, SDL, freetype, duktape, no threads. zlib is a submodule. `rct_mini` reads
  zip and PNG on zlib (the `.parkobj` objects); `port/plugin/unicode/` is a fake ICU for UTF-8 and
  Windows-1252; `rct_sdl.cpp` is the part of SDL that the windows code calls.
- An entity slot is 320 bytes on the badge, not 512 (the largest entity, a guest, is 304 bytes as RV32;
  `rct_stubs.cpp` has the `static_assert`). 10,000 slots: 3.2 MB, was 5.1 MB.
- Game data: RCT Classic's `Assets` (the owner's GOG installer, unpacked with innoextract, not run) under the
  names that RCT2 has: `Data/g1.dat`, `ObjData/*.pob`, `Scenarios/*.sea`. `tools/make-data.py` makes the
  archives for the card from a list of files; the app unpacks `rct-N.tgz` at its first start.
- `-fsigned-char` is not set, against the skill's rule for code from x86. OpenRCT2 has ARM builds, where
  `char` is unsigned as well, and the one park loads and draws; it is a full rebuild to change.
- All builds and tests on one core (`taskset -c 3`, `-j1`), trees in `host/` and `build/`.

## Badge protocol

- Before every claim: `badge_status`. A claim of another holder is not mine, whatever "(yours)" says: wait
  and read again every 2 minutes. Holder name `rct-port`, claims of 15 minutes or less, release after,
  badge left in badgelink mode.
- AppFS: `com.annejan.rct`, 14 pages (93 pages of 64 KB were free after the install). Other apps are not mine
  to delete.
- SD card: only `/sd/rct`. `rct.plg` goes there again with every app build (the app refuses a plugin that
  was linked against another ELF).
- Uploads: 65 to 73 KB/s. The set for one park is 17.0 MB in two archives, 4.1 minutes; the plugin is
  1.3 minutes.
- A test without a person: `/sd/rct/script.txt` (the commands are at the top of `port/app/rct_script.c`);
  it is renamed to `script.done` when read, so upload it before each run, with `autotest.txt`.
- The app is removed from AppFS after a round: `./badgelink.sh appfs delete com.annejan.rct` in another
  project's `badgelink/tools` (this project has no `badgelink/`).
- A run without a person: `/sd/rct/autotest.txt` holds the seconds; the app saves `/sd/rct/shot.ppm`
  (400x240) and leaves for the launcher. `/sd/rct/verbose.txt` beginning with a "v" gives `--verbose`.
- After a crash the next start of the app only writes the crash record to `/sd/rct/rct-log.txt` and goes
  back to the launcher. Plugin addresses (0x48......) resolve with `build/tanmatsu/rct.plg.elf`.

## Build list

| Build | What | Result on the badge |
|---|---|---|
| `a5e55db` | second scout: v0.3.5.1 and the sprite store on the PC | PC only: fits on paper |
| `88b6838` | first badge build: app + plugin | not run |
| run 1, `fecaba4` + `--verbose` | first start | 2 archives unpacked in 67 s; plugin refused: the app compared 64 characters of the ELF hash, ESP-IDF gives 9 |
| run 2 | hash fix, picture start at 800x480 | plugin loads in 0.70 s, 116 constructors in 37 ms, a C++ exception thrown and caught in the plugin, title screen at 37.1 pictures/s; the park failed: a 3.8 MB block with 4.1 MB free |
| run 3, `65c39b9` less zip and PNG | memory work | 20.3 MB free before the plugin (was 18.3); park failed on `[ICECR1] Object not found`: a `.parkobj` (zip with PNG) |
| run 4, `65c39b9` | `rct_mini` zip and PNG | object index made in 87 s; `Load access fault` in `PathElement::ShouldDrawPathOverSupports()`: no object was loaded (division by `hardware_concurrency()` = 0) |
| run 5, `2459b9e` | objects loaded in a plain loop | Forest Frontiers loads in 141 s and is drawn, 31.5 pictures/s, 240 s without a fault, leaves for the launcher |
| runs 6 to 8, `1d9bc19` | load cuts, test script, engine times | first start 170.5 s (81.6 s for a new object index, 87.4 s for the park with a new pack), every later start 19.8 s; 35.8 pictures/s; the scripted clicks work; the first save: `Stack protection fault` |
| runs 9 and 10, `7b897ed` | a saved park is written in pieces | save 2.5 s, load of it 5.2 s, the path tile is in it; a soak of 580 s with the view scrolling |

## Measured on the PC (one core, headless)

"PC only" in every report. Details and the method: SCOUT.md, part 2.

- Upstream v0.3.5.1 unchanged: heap in play 53.2 MB (Forest Frontiers), 56.6 MB (Diamond Heights); peak
  RSS 86, 90 and 144 MB (Megaworld Park). A tick: 0.31 M host instructions. A full 800x480 redraw: 8.5 M,
  25.7 M and 36.7 M.
- With the store and the memory patches (64-bit pointers, 2 MB cache): heap peak while Forest Frontiers
  loads 20.0 MB, 16.6 MB after (was 130 MB and 53.2 MB). 4.6 MB of the peak is the park file's own record
  (`rct_s6_data`), there until the import is done.
- Sprite bytes that one 800x480 view touches: 78 KB, 423 KB, 992 KB for the three parks.
- Three screenshots pixel-equal to upstream's after every patch; a load and one view of Forest Frontiers
  under valgrind memcheck: 0 errors.
- `rct_mini` against Python's zipfile and Pillow: 1,777 checks (30 `.parkobj` of the objects package and
  made pictures of nine kinds), 0 different, under ASan and UBSan.

## On the badge (run 5, Forest Frontiers, 2026-12-25)

- App 887,408 bytes, 14 AppFS pages. Plugin file 5,245,200 bytes; 10,331,696 bytes in memory (code
  3,087,808, constants 1,574,044, unwind tables 515,727, `.bss` 5,086,496) in an area of 10,616,832.
- PSRAM free before the plugin loads 20,307,216 bytes; in play 7.91 MB free, largest block 5.1 MB; lowest
  during the load and the first picture 4.18 MB. Internal RAM 318 KB free. Game stack: 219 KB of 256 KB left.
- Plugin read from the card in 707 ms (7.4 MB/s), 116 constructors in 26 ms.
- From the engine's start to the first picture: 141.6 s. About 9 s start-up (sprite index, languages,
  object list), about 90 s for the 260 objects (read, decode, sprites written to the pack file), about
  40 s for the import and the first drawn view. Not profiled.
- First start only: 67 s to unpack the two archives (36.5 MB), 87 s to make the object index (339 files).
- In play: 31.5 pictures a second (30.2 to 31.7 over 80 s), longest gap between two pictures 48 to 97 ms
  (387 ms at the first). Title screen without a park: 37.1.
- Where the game task's time goes in play (60 s of 10 ms samples, `rct-profile.bin`): 44.5 % in the app's
  8-bit to RGB565 conversion of the whole picture (14.2 ms a picture), about 28 % in the engine, about
  12 % in FreeRTOS mutex calls (the sprite store locks a `std::recursive_mutex` for each sprite).
- The picture that the app saved shows the toolbars, the scenario's objective window, the park's trees and
  paths, the date and the money: `host/badge/shot-run5.png` (git-ignored).
- A USB mouse was on the badge and was recognised (5 buttons, wheel). Nobody moved it.

## Test round with nobody at the badge (runs 6 to 10, 2026-12-25)

Each line of a test is in a script on the card (`/sd/rct/script.txt`, `port/app/rct_script.c`; the scripts
are in `host/scripts`, git-ignored, and their text is below). Mouse and key events enter the same queue as
those of the keyboard and the USB mouse; `engine status` writes the game's state in one line of the log;
`shot` saves the picture at 400x240. All pictures were looked at.

| Test | Result | Numbers (all on the badge) |
|---|---|---|
| Load time with the cuts | passed | Engine start to first picture 19.8 s (runs 7, 8, 9, 10: 19.8, 19.9, 19.9, 19.8), was 141.6 s. PSRAM free 9.2 MB at 9 s (start-up done), 5.2 MB at 19 s (import), 7.86 MB in play. The first start after this build: 1.6 s start-up, 81.6 s for a new object index (339 files; the old one no longer matches, see lesson), 87.4 s for the park with an empty pack (34.5 MB written) |
| 40 game updates a second | passed with the view still, failed while it scrolls | Still: 39.9 to 40.1 updates/s, 35.8 pictures/s, one update 1.1 to 1.2 ms, engine draw 11.4 ms, palette conversion 13.2 ms, longest gap 39 to 63 ms. With a window open: 23.5 to 24.1 pictures/s, 35.0 to 38.9 updates/s, draw 22.7 to 25.0 ms. Scrolling by the arrow keys (soak): 26.3 updates/s on average, see below |
| Mouse: open a window | passed | Click on the objective window's close button: the window list goes from 4 to 3. Click on the toolbar's guests button: window class 24 at 0,30 with 350x330, in the picture |
| Mouse: scroll the view | passed | Right button held, 150 pixels dragged: the view moved (picture). Arrow key held 2.5 s: the view moved further (picture) |
| Mouse: place one path tile | passed | Toolbar path button: window class 20 opens. Click on the grass at 620,300: path elements 35 to 36, tile elements 69,415 to 69,416, cash 100,000 to 99,880, the tile and the price in the picture |
| Save the park and load it again | failed at first, passed after a fix | Run 7: `Guru Meditation Error: Core 0 panic'ed (Stack protection fault)` at the save: upstream has 256 KB of tile pointers on the stack and takes buffers of 16 MB and 6 MB. Fixed in `7b897ed` (chunks written in pieces of 32 KB). Run 9: save in 2,484 ms, load of the saved file in 5,249 ms; after it tick 9,234, 36 path elements and cash 99,880 as before the save; the path tile is in the picture. PSRAM free during the save 3.14 MB, lowest in the run 1.45 MB |
| Soak, 580 s, the view scrolling by the arrow keys | passed for memory, slow | 30 rounds of four keys of 4 s each. No fault. PSRAM free 7.86 to 7.92 MB at every mark, largest block 4.85 to 5.11 MB, internal 311 KB; lowest 2.03 MB, at the engine's own autosave after 5 minutes (one gap of 3.0 s between two pictures). Pack file 18,353,150 bytes at every look, 32,103 bytes written in the run; 667 cache misses and 376 KB read from the card in the whole run, against 24.0 million hits. Pictures a second: 4.9 to 18.2, average 11.8; updates a second average 26.3 (514 ticks in 19.3 s at every look); engine draw 39 to 175 ms a picture, average 84 ms |
| Exit to the launcher three times, a clean start after each | passed | Power event from the script (the engine's own end, `The engine ended with 0`) in runs 6 and 9, the time limit in run 8, the script's `end` in run 10; the launcher answered `BADGELINK` each time and the next start loaded the park. Also a clean start after the crash of run 7 |

Not in the table, seen on the way:

- After the `Stack protection fault` the badge went back to the launcher by itself. The next start of the
  app loaded the park as usual and wrote no crash record: the port kit's record does not catch this fault.
- The pack file on the card is 34.5 MB, of which the list names 18.3 MB: the first start made the object
  index, and that loads every object once and writes sprites that no list names. The next start takes the
  pack from the end of the list on. The file is not made shorter.
- The palette conversion did not get faster by four pixels a step at `-O3` (13.0 to 13.2 ms, was 14.2):
  it is the memory that is slow, not the loop.
- Without the lock in the sprite store and with the retained handles the engine draws a still view in
  11.4 ms (the profile of run 5 gave about 9 ms of engine and 4 ms of mutex calls a picture).

The scripts, as they ran:

```
# run 7 (b.txt)                         # run 9 (c.txt)                    # run 10 (soak.txt)
mark first-picture                      engine point 27 2, down 1, up 1    loop 30
engine point 27 2, down 1, up 1         engine point 1 11, down 1, up 1      key e04d 4000
engine point 1 16, down 1, up 1         click 620 300                        key e050 4000
drag 2 650 320 500 250 800              engine status, shot c1-before        engine status
key e04d 2500                           engine save test1                    key e04b 4000
engine point 1 11, down 1, up 1         engine load /sd/rct/user/save/test1.sv6   key e048 4000
click 620 300                           engine status, shot c2-loaded        mark soak, wait 3000
engine save test1 (the fault)           power                              endloop, end
```

## Playtest by the owner (2026-12-26, about 01:35)

The build of 25 December 19:05 (`7b897ed`: `application.bin` 891,056 bytes with its `rct.plg`), started by
the owner at the badge. Their words: "It says The Settelers II (Return bla .. )" and "Loading the park ...
it loaded the park". So a park loaded for a person, on the panel, for the first time.

Later, about the same build: "I exited cleanly after playing a bit wit hkbd and mouse". So a person used
the built-in keyboard and a USB mouse in the park, and the exit to the launcher was clean. They gave no
detail on scrolling, on building or on the size of the text: those stay open, as does which key or button
they left with.

Asked about scrolling, building and the text, the owner said: "it was .. bwarable .. but probably
something we want to speed up a bit if possible. . I could build a path and the start of a ride .. text is
native resolution ..  readable at playing distance". So for a person: building a path and the start of a
ride works; the text can be read at 800x480 without scaling; scrolling is bearable and is to be made
faster. That is the next work, by the owner's word.

After that the broker installed the pair of `07d4c40` (the heading fix below): the app in AppFS with crc32
0x1f06b114, and `rct.plg` of 5,256,768 bytes on the card at 01:23 badge time. That pair has not been
started yet, so the new heading was not seen on the panel.

The wrong name was the heading of the start screen, left from the sibling port
(`port/app/rct_screen.c`: "The Settlers II (Return to the Roots)"). It is "RollerCoaster Tycoon 2
(OpenRCT2)" now. A search of the port (not the OpenRCT2 tree) for other text of the sibling that a player
can see found none: the loading and error screens, the missing-data messages, the log's first line
("rct for Tanmatsu") and the launcher's title were right already. Two leftovers that no player sees are
fixed too (the USB mouse task's name `s2-usb`, `S2_RELEASE` in a Makefile comment). Still a leftover:
`tools/reuse-check.sh` names `metadata/LICENSE` and `tools/mklicense.sh`, which this project does not
have yet.

## Scrolling made faster (2026-12-26)

The owner's words on the playtest were "it was .. bwarable .. but probably something we want to speed up a
bit if possible". After the build with two painting threads ran on the badge (a scripted run that the owner
saw, about 02:30): "whaow that park scrolling is way smoother".

Where the time of a scrolled picture went (profile `host/badge/profile-scroll1.bin`, 60 s of scripted
scrolling, and the PC's callgrind):

- The engine already moves the kept picture and paints only the uncovered strips
  (`viewport_shift_pixels`); the port's drawing engine inherits that. No full redraw, no card reads (638
  cache misses against 2.4 million hits in the run).
- A strip is painted in columns of 32 pixels, each a paint session. A horizontal strip of 800 pixels is 25
  sessions, and each walks rows of tiles down to 2,128 pixels below it. On the PC a strip of 24 pixels
  costs 3 to 7 million instructions, a whole picture 8 to 27 million; 53 to 78 % of it is filling the
  sessions (`PaintSessionGenerate`), the rest drawing sprites.
- On the badge: the palette conversion 18 % of the game task's time (12 ms a picture, bound by PSRAM
  traffic), `__riscv_save_*`/`__riscv_restore_*` (from `-msave-restore`) 12 to 14 %, `memcpy` 4 % (the
  RLE sprite rows), the rest spread over the painter.

Scripted scroll on the badge, Forest Frontiers, 24 pixels a picture (`host/scripts/scroll.txt`,
`scroll2.txt`; "engine scroll dx dy pictures"). Pictures a second; engine draw time a picture in ms:

| Build | right | down | left | up | diagonal | engine draw ms |
|---|---|---|---|---|---|---|
| upstream order (script: `margin full`) | 15.5 | 11.8 | 24.4 | 13.3 | 13.1 | 47 65 26 58 58 |
| early tile test, `96b6995` | 16.5 | 12.8 | 24.1 | 13.7 | 13.5 | 44 59 26 56 57 |
| sprite sizes without pixels (`threads 1`, `convert 1`) | 15.9 | 12.8 | 25.0 | 13.5 | 13.7 | 46 60 25 58 55 |
| + conversion on two cores (`convert 2`) | 16.9 | 13.3 | 25.1 | 14.2 | 14.2 | 44 59 26 56 55 |
| + two threads paint (`threads 2`), `c070c5d` | 23.4 | 19.6 | 30.0 | 20.1 | 20.2 | 29 36 19 35 35 |
| + the painter's files at `-O2` without `-msave-restore`, one thread | 22.5 | 18.4 | 29.9 | 18.7 | 19.2 | 31 40 19 40 38 |
| the same, two threads, `438fa6e` (the default) | 27.8 | 23.4 | 30.7 | 23.6 | 25.6 | 23 29 15 28 26 |

So a scrolled view went from 12 to 24 pictures a second to 23 to 31, and the game stays at its 40 updates a
second while it scrolls (it fell to 26). The palette conversion is now 10.5 ms a picture. With the view
still the last build shows 26 to 30 pictures a second in this script (objective window closed, another
view than run 6's 35.8; not compared like for like).

What was tried and dropped:

- A bound from the highest point of the park (kept current by hooks on land and scenery changes): 5 to
  22 % fewer instructions on the PC, but one balloon at height 1,871 in Megaworld Park kept it at the
  full margin. Replaced by the test per tile.
- An unrolled `-O3` palette conversion: no gain (13.2 against 14.2 ms). On two cores it gains 2 ms of 12:
  both halves wait for the PSRAM.

Pictures: `tools/host/scroll-check.sh` (1,920 views of three parks, four rotations) compares the tile
test and, with `RCT_PAIR_CHECK=1`, the two-thread painter with upstream's order on one thread: 0 pixels
differ. `tools/host/compare.sh`: 9 of 9 equal, also with `RCT_THREADS=2`. On the badge the two pictures of
slot 1 (`margin full` and `margin park`, same view) differ only in the date of the status bar. The
two-thread picture was not compared on the badge pixel by pixel (the script's shots were at different
views); the owner saw it.

Risks that stay: a pointer into the sprite cache lives until 768 KB more were brought in, counted for both
threads together. One thread held up for milliseconds while the other loads that much is not possible at
card speed, but nothing enforces it. Upstream's own picture is not the same at every draw (a line at the
map's edge in Diamond Heights).

## Release 0.1.0, prepared (2026-12-26)

Not published: no remote, no push, no tag. The hand-over is `~/Projects/tanmatsu-rct-store/` (the store
entry, release notes, pull request text, and `OWNER-COMMANDS.md` with the commands in order).

- `make build DEVICE=tanmatsu RELEASE=1`: app 721,088 bytes (12 AppFS pages), `rct.plg` 5,325,696 bytes,
  10,415,104 of 10,616,832 bytes of its area. The app has no "script.txt" in it (the CI step checks that).
- On the badge, nobody there: the release app with its `rct.plg` only in `/sd/apps/com.annejan.rct/` (the
  store's place; `/sd/rct/rct.plg` held the debug build's, which the app must refuse). `badge_recover`
  with the release ELF found that build's code running, twice. A release build writes no log, and the
  host's camera showed black, so the proof that the park ran is the engine's own autosave: after a run
  of 7 minutes `/sd/rct/user/save/autosave/` had a new file (`autosave_2026-12-26_02-07-16.sv6`, 347,286
  bytes). A first run of about 5.5 minutes ended just before it.
- Left on the badge: the release app (crc32 0x0f3f0b70) and the release `rct.plg` in both places.
- The store entry has `rct.plg` as an asset with `external_only`; the validator passes
  (`check-metadata.sh`) with the file beside `metadata.json`.
- `tools/reuse-check.sh` passes. The history has no game file, frame dump or binary (`git log --all
  --name-only` checked).
- Not done: the CI run (no repository yet), so the CI pair was never on the badge; a person has not
  seen the release build; an install through the launcher's store client.

## Not verified

- Play by a person: no ride was built, no guest was in the park (the scenario starts closed), no month
  passed. The longest run had the park on the panel for 580 s.
- The real USB mouse and the real keys worked for the owner (playtest of 2026-12-26: a path and the start
  of a ride built, text readable, scrolling "bearable"). Not known: the pointer's speed and feel, a ride
  finished and opened, and whether the exit was by the power button.
- A saved park is read by upstream's PC build with the same picture (`tools/host/save-test.sh`, Forest
  Frontiers and Megaworld Park, PC only). The original game did not read one.
- A park with guests and rides in it: the update time (1.1 ms now) and the entity memory will be higher.
- Sound: there is none (a dummy audio context).
- Larger parks. Megaworld Park needs 30 MB of heap on the PC with a 4 MB cache; it will not load.
- A session longer than 10 minutes, and a pack file with the objects of many parks (on the PC three parks
  give 66.4 MB of pack and 3.9 MB of list; the list is read whole at each start).
- An autosave or a save when less than about 5 MB is free: the save takes 4.7 MB beside the park.
- The `RCT_TANMATSU`-only paths of the patches (the list of object sprites that grows by 8,192, the map
  that grows by 8,192 elements) ran on the badge only as far as one park's load goes.
- What happens when the card is full, or when memory runs out in play (an allocation that fails throws).

## What is next

1. Release 0.1.0 is prepared locally ("Release 0.1.0, prepared" below); publishing is the owner's.
2. Scrolling, what is left: the palette conversion (10.5 ms of every picture, bound by PSRAM traffic; convert
   only the rectangles that the engine drew, or let the PPA do it); the rest of the engine at `-O2` where
   the area allows (the plugin has 202 KB of room; the area can grow, 7.7 MB of PSRAM is free); a strip
   split in rows for a vertical strip of one or two columns.
3. A title screen and scenario list that work, a save and load window that fits the keys.
4. Sound (`css1.dat` effects first), the full data set on the card, a park with guests.

## Lessons for the skill

- A modern rewrite with raised limits may have an old release that still has the game's limits, and the
  changelog names it. OpenRCT2 `develop` needs 158 MB of heap; `v0.3.5.1`, the last release that writes the
  original SV6 park file, needs 53 MB unchanged and 17 MB with the sprites left on the card. Find the tag
  with `grep -n "limit\|file format" distribution/changelog.txt`, then check `sizeof` and the limit
  constants in that tag. Source: SCOUT.md, "Which version"; commit `a5e55db`. Badge: yes (run 5: the park
  loads with 7.9 MB free). Belongs: choosing.md, "Hard signs", row "A modern rewrite with raised limits":
  add "look for the last release before the limits were raised".
- Before a sprite cache is designed, log which sprites one drawn view touches: add a line to the engine's
  one "get sprite" function that writes index and size, draw views across the map, sum the unique bytes.
  RCT2: 78 KB to 1 MB a view of 16.5 MB + 20 to 64 MB loaded, so a 2 MB ring is enough. Source:
  `scout/patches/v0.3.5.1-sprite-log.patch`, `scout/sprite-sweep.sh`. Badge: yes (31.5 pictures/s with the
  2 MB ring). Belongs: choosing.md, the memory step, or performance.md, "data that does not fit in RAM".
- `std::thread::hardware_concurrency()` is 0 on the badge, and a RISC-V division by zero does not trap.
  OpenRCT2 splits its object loading over that many threads: `size / 0` gave a huge number, the loop made
  no thread, no object was loaded and nothing said so; the first drawn path read a null object. On x86 the
  same code stops with SIGFPE. Search an engine for `hardware_concurrency`, `std::thread` and `std::async`
  before the first run, and make each a plain loop. Source: `patch_engine.py` (ObjectManager.cpp); badge
  run 4 and 5. Badge: yes. Belongs: symptoms (build or crash table): "a null object or an empty list after
  a load that reported no error", and toolchain.md next to the `char` row.
- A handle in a pointer field needs a limit below the lowest address that the process uses. On a non-PIE
  x86-64 program the image starts at 0x00400000, so "below 0x01000000 is a handle" took a real pointer for
  a handle. Source: `port/overlay/src/openrct2/drawing/rct_store.h`. Badge: no. Belongs: performance.md,
  where a cache with handles is described; else diagnostics.md.
- `strace -f -e trace=openat` of a headless load and one drawn view gives the smallest data set that a
  game needs: 604 files and 36.5 MB of RCT Classic's 357 MB for one park, 17.0 MB packed, 4 minutes over
  badgelink. Source: `tools/make-data.py`, SCOUT.md, "The data that one scenario needs". Badge: yes (the
  set unpacked in 67 s and the park loaded from it). Belongs: the tanmatsu skill, where game data over
  badgelink is described; and port-game SKILL.md, sharing the badge.
- A C++ engine as a PSRAM plugin can throw and catch: keep `.eh_frame` and `.gcc_except_table` in the
  plugin's link script, end `.eh_frame` with a zero word, and have the loader call
  `__register_frame_info(eh_frame_start, &object)` before the constructors. `std::runtime_error` thrown in
  the plugin was caught in the plugin on the badge. 5.2 MB loads from the card in 0.7 s. Source:
  `components/openrct2/plugin/plugin.ld`, `port/app/rct_plugin.c`; badge run 2. Badge: yes. Belongs: the
  place that describes the scummvm plugin method (port-game references, "engine larger than the app's
  code room").
- A plugin has no thread-local storage. Remove `thread_local` at configure time, and make the removed word
  `static` inside a function: a `thread_local` buffer that a function returns a pointer to becomes an
  automatic variable otherwise, and the PC build of the same patched tree crashed on it. `errno` is TLS
  too: redirect it to a function of the app in a forced header that comes before the C++ headers, or the
  app's link fails on `TLS init function for errno`. Source: `patch_engine.py` (the `thread_local` pass),
  `port/plugin/rct_prefix.h`; commit `fecaba4`. Badge: yes (runs). Belongs: same place as the plugin
  method.
- ESP-IDF's `esp_app_get_elf_sha256()` gives 9 characters by default
  (`CONFIG_APP_RETRIEVE_LEN_ELF_SHA`), not 64. A plugin check that compares the whole hash refuses every
  plugin. Compare `strlen()` of what the app got. Source: `port/app/rct_plugin.c`; badge run 1. Badge: yes.
  Belongs: same place as the plugin method.
- Build the patched tree for the PC as well, with upstream's own CMake, and compare screenshots with the
  unpatched build pixel by pixel after every patch. It found the `thread_local` crash, a wrong handle limit
  and a broken patch before any badge time was spent. Compare pixels, not files: two PNG files of one
  picture differed in metadata. Its limit: the PC build linked the real libzip and libpng and real threads,
  so the two faults of runs 3 and 4 passed it. Give the PC build the badge's stubs too. Source:
  `tools/host/build.sh`. Badge: no. Belongs: diagnostics.md, "Test on the host first".
- Code written for a PC allocates the largest size and lets the operating system leave the pages out: the
  chunk reader of OpenRCT2 took 16 MB for every chunk, twice for one encoding. Massif on the PC shows it
  as the peak (130 MB while a 0.5 MB park file loads); on the badge it is one failed 3.8 MB allocation.
  Count the decoded size first. Also: a `std::vector` that grows by `emplace_back()` holds the old and the
  new block at each doubling; reserve the count. Source: `patch_engine.py` (SawyerChunkReader,
  S6Importer); badge run 2. Badge: yes. Belongs: performance.md or diagnostics.md, memory.
- Look at the heap peak of a load, not only at the heap in play, and at what is alive at the peak that the
  load does not need: the sprite cache, the picture of the loading text, a vector at twice its size. The
  cache is now made at the first read and given back while a park loads. Peak on the PC 25.2 MB to
  20.0 MB; on the badge the lowest free PSRAM of a load went from "fails" to 4.2 MB. Source:
  `rct_store_rest()`, `rct_app.c`, commit `65c39b9`. Badge: yes. Belongs: same.
- A dependency that was cut as "not needed" may be needed by one data file. libzip and libpng were stubs,
  and one object of Forest Frontiers (`rct2.icecr1.parkobj`) is a zip with PNG pictures: "Object not
  found" on the badge only. List the data files by type before cutting. A zip reader and a PNG reader on
  zlib are 480 lines and can be tested on the PC against zipfile and Pillow. Source:
  `port/plugin/rct_mini.cpp`, `tools/host/test-mini.sh`; badge run 3. Badge: yes. Belongs: choosing.md,
  the dependencies step.
- A load of 141 s was three things, and one of them does not show on the PC. Count the system calls of the
  PC build with `strace -f -y -e trace=read,lseek,openat,newfstatat` and sum them a file: 30,149 reads and
  30,458 seeks of the port's own sprite file, 4,108 reads of `g1.dat`, 969 `stat` calls for 323 opens. On
  the badge's FAT a `stat` or an open in a folder of 260 files is 26 ms and an open, read and parse of a
  small JSON 60 to 80 ms (verbose log, run 4), so calls count more than bytes. Callgrind's list on the
  same run named a directory scan as 27 % that the badge does not do (the PC's file system is case
  sensitive, the engine's fallback is a recursive search). Source: `host/sysc.py`, commit `1d9bc19`.
  Badge: yes (141.6 s to 19.8 s). Belongs: performance.md, load time: "count calls a file with strace
  before instructions with callgrind; check each callgrind line against what the badge's file system does".
- A cache file that is made at every start is not a cache. The sprite pack was made new at each start
  (18 MB written, 90 s); now it stays, with a list file beside it that names each object's sprites by the
  object's name and is written only after the pack is flushed, so a cut-off run leaves a list that is
  shorter than the pack, never longer. Source: `rct_store.cpp` (`OpenKept`, `rct_store_sync`), commit
  `1d9bc19`; `tools/host/compare.sh` runs each park new, kept and kept again. Badge: yes (32 KB written
  in a run, was 18 MB). Belongs: performance.md, "data that does not fit in RAM".
- An engine's index file that is checked by the size and date of every file costs one `stat` a file at
  every start. Check it by the count and the names from the directory read (`d_type` says file or
  folder on the badge's FAT), and one old index is made new once: 81.6 s for 339 objects here, so say it
  in the release notes. Source: `patch_engine.py` (FileScanner.cpp, FileIndex.hpp), commit `1d9bc19`.
  Badge: yes. Belongs: performance.md, load time.
- Saving is its own memory test, and loading a park does not test it. OpenRCT2 v0.3.5.1 takes a 16 MB
  buffer for every chunk it writes, 6 MB more in the encoder, reads the whole file back for the checksum
  and has a 256 KB array on the stack; the first save on the badge was a `Stack protection fault`. Find
  large frames in the plugin's disassembly before the badge does (`objdump -d`, the lines `add sp,sp,t0`
  with the `lui t0` before them), and grep the writer for `malloc(0x` and `make_unique<uint8_t[]>`.
  Source: commit `7b897ed`, `tools/host/save-test.sh`. Badge: yes (save 2.5 s, load 5.2 s, 3.1 MB free
  during the save). Belongs: choosing.md, the memory step: "measure a save, not only a load"; and
  diagnostics.md, stack faults.
- A test script on the card, with the events entering the port's own input queue and one status line of
  the game's state after each step, tested window, scroll, build, save and load with nobody at the badge
  in five runs. Ask the engine where a button is (window class and widget number to screen place) in place
  of fixed coordinates: the first guess of a place was wrong (a window lay over it) and the picture of the
  run before showed it. Count game state (path elements, cash), not only pictures. Source:
  `port/app/rct_script.c`, `rct_engine.cpp` (`rct_engine_commands`). Badge: yes. Belongs: port-kit
  (a `tpk_script` next to the autotest) and SKILL.md, the unattended test.
- A frame rate measured with the view standing still says little for a game that redraws only what
  changed: 35.8 pictures a second still, 4.9 to 18.2 while the view scrolls, and the game then runs at
  26 of its 40 updates a second. Let the soak scroll, and log updates a second beside pictures a second.
  Source: runs 8 and 10, `host/badge/log-r9-soak.txt` (git-ignored). Badge: yes. Belongs: performance.md,
  measuring, and choosing.md's instructions-per-frame step ("a full redraw, not an idle frame").
- An unrolled loop at `-O3` did not make the 8-bit to RGB565 conversion of 800x480 faster (13.2 ms against
  14.2 ms): the cost is the reads and writes of PSRAM. Source: `rct_video.c`, runs 5 and 8. Badge: yes.
  Belongs: performance.md, the picture path (a negative result).
- Sessions that share one identity at the tanmatsu MCP server cannot wait in line for the badge:
  `badge_claim` with `wait_seconds` while another session of the same identity holds the claim is taken
  as an extension and answers "claimed by" the new name. I installed an app inside hexen2-port's run that
  way. Claim only after `badge_status` says "claim: free", and read it again after the claim: the holder
  and the SD folders must be your own. Source: this test round, 18:05. Badge: yes. Belongs: the tanmatsu
  skill, sharing the badge; and the MCP server (a claim should name its session, not the identity).
- The port kit's crash record did not catch a `Stack protection fault`: the badge went to the launcher
  and the next start found no record. The console had the only line. Source: run 7. Badge: yes.
  Belongs: port-kit, `tpk_crashlog` (check the panic handler's path for this fault), diagnostics.md.
- A port started from a sibling keeps the sibling's name in places that no test reads: the heading of
  the start screen said "The Settlers II (Return to the Roots)" through ten badge runs, because every
  check was a log line or a frame dump of the game, and the start screen is gone by then. The owner saw
  it in the first second. After the copy: `grep -rniE "<sibling's name>|<its prefix>_" ` over the port's
  own files, and look at the first screen once (`badge_look` or a frame dump before the engine starts).
  Source: `port/app/rct_screen.c`, this commit; the owner's playtest of 2026-12-26. Badge: yes.
  Belongs: SKILL.md, "start from a sibling port": a rename check as a step.
- A file on the card cannot be removed over badgelink with the MCP tools. A switch that is "the file
  exists" stays on for ever: let the file's first character be the switch. An index file that must be
  made again: upload a few bytes over it. Source: `rct_engine.cpp` (verbose.txt); badge run 4 (the object
  index). Badge: yes. Belongs: the tanmatsu skill, badgelink file transfer.
- The port kit's profile of a plugin: run `tools/profile_report.py` twice, once with `application.elf`
  and once with the plugin's ELF; each resolves its own addresses and shows the other's as `??`. Source:
  `host/badge/profile-run5.bin` (not kept in git). Badge: yes. Belongs: port-kit README or diagnostics.md,
  the profiler.
- `.gitignore` with `host/` also ignores `tools/host/`. Write `/host/` for a folder at the top. Source:
  commit `d067957`. Badge: no. Belongs: SKILL.md, repository layout, one line.

- `-Os -msave-restore` for a large engine costs speed where the functions are small: 12 to 14 % of the game
  task's samples were in `__riscv_save_*`/`__riscv_restore_*`. Compiling only the painter's 60 files at
  `-O2 -mno-save-restore` (a `set_source_files_properties` in CMake) took 30 % off the draw time for 64 KB
  more code. Look for those two names in the first profile. Source: `components/openrct2/CMakeLists.txt`,
  commit `438fa6e`. Badge: yes (one thread 46 to 31 ms, 60 to 40 ms a scrolled picture). Belongs:
  performance.md, compiler flags; diagnostics.md, reading a profile.
- An engine that paints in independent pieces (columns, tiles, rows) may have had a thread pool upstream:
  put it back as one helper task on the second core, fed from an atomic counter, with a `both(work, arg)`
  call in the app. What it needs is a list worth checking in any engine: a lock on the port's own caches,
  per-thread scratch for what was `thread_local` (a plugin has no TLS: two copies chosen by "am I the
  helper"), globals that upstream writes while drawing (here a palette array), and text buffers. Prove it
  on the PC: paint many views with one and two threads and compare, and run valgrind's DRD (it needs no
  rebuild). Source: `core/rct_pair.h`, `port/app/rct_pair.c`, commit `c070c5d`. Badge: yes (scrolling 13 to
  20 pictures a second at the same build, engine draw 57 to 35 ms). Belongs: performance.md, "the second
  core".
- A palette conversion of a whole picture does not get faster on two cores: 12.1 to about 10.5 ms. It
  waits for PSRAM traffic. Source: commit `c070c5d`, the `convert 1|2` script command. Badge: yes.
  Belongs: performance.md, beside the second core: "measure before you split a memory copy".
- Measure a change with a switch in one run, not with two builds: script commands (`engine threads 1|2`,
  `margin full|park`) around the same scripted scroll gave before and after 30 s apart on the same park.
  A scripted scroll must move the view itself by a fixed step a picture (`engine scroll dx dy pictures`),
  not hold a key: a key scrolls by game ticks, so a slow picture scrolls further and costs more. Source:
  `port/plugin/rct_engine.cpp`, `scrollStep()`. Badge: yes. Belongs: testing.md, scripted measurements.
- Before you optimise scrolling, read whether the engine already moves the kept picture and paints
  strips. Here it did, and the cost was the strips: 25 column sessions for a strip of 24 pixels, each
  walking tiles far outside it. A cull of those tiles gave only 2 to 9 % on the badge. Source: commit
  `96b6995`, NOTES.md "Scrolling made faster". Badge: yes. Belongs: performance.md, dirty rectangles.
- Two shots of "the same view" taken seconds apart differ where the game animates (a scrolling sign, the
  date). Compare, then look at the box of the differing pixels before calling a fault. Source:
  `host/badge/view-one.ppm`, `view-two.ppm` (not in git). Badge: yes. Belongs: testing.md, frame compare.
- A static object with a destructor that a detached thread still waits on (a `std::condition_variable`)
  hangs the PC test build at exit. Allocate it and never free it. And a text patch that strips
  `thread_local` from "every file" also hit the port's own new file. Source: `core/rct_pair.cpp`. Badge:
  no. Belongs: testing.md, the PC build; one line each.
- Chrome can hold the badge's USB interface (a WebUSB page): every badgelink call then fails with
  `USBError: [Errno 16] Resource busy`, for all sessions. `lsof /dev/bus/usb/<bus>/<dev>` names the
  holder. Source: this session, 2026-12-26. Badge: yes. Belongs: shared-badge.md, faults.

## Open questions for the owner

- The data on the card is the set for one park (Forest Frontiers, 36.5 MB of 357 MB). The whole `Assets`
  folder takes about 85 minutes over badgelink; by card reader it is a copy of `gamedata/classic/Assets`
  under the names in README.md. Do you want that, and when?
- Release: the store's name and slug for a game that was tested with RollerCoaster Tycoon Classic's data
  ("RollerCoaster Tycoon 2", `com.annejan.rct` now); whether "RollerCoaster Tycoon 2" may be the entry's
  name at all (a trademark, as with the other ports); whether to release before there is sound, a
  scenario list and a load window (0.1.0 opens one park, chosen by a text file).
- The player must copy OpenRCT2's own `data` folder to the card. Its `g2.dat` and texts are GPL like the
  engine and could come with the app as assets; its `object` folder (OpenRCT2/objects) has pictures whose
  licence I did not establish, so 0.1.0 passes none of it on. Worth a look before the next release.
- Scrolling: answered and done ("Scrolling made faster").
- The engine saves the park by itself every 5 minutes (a gap of 3 s). Keep it, make it rarer, or off?
- Sound: RCT2's `css*.dat` are 60 MB of music and effects. Effects only first?
- A park larger than Forest Frontiers may not fit (7.9 MB is free with this one; Megaworld Park needs
  about 13 MB more on the PC). Is "the small and middle parks" enough?
- The name in the launcher is "RollerCoaster Tycoon 2", the slug `com.annejan.rct`. The data is RCT
  Classic's. Is that the name you want?
- `gamedata/` (1.1 GB), `host/` (0.5 GB) and `upstream/` (the `develop` clone of the first scout) are
  git-ignored and kept so the numbers can be repeated. The trees of the first scout's builds are deleted.
