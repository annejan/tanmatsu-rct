# RollerCoaster Tycoon 2 (OpenRCT2 v0.3.5.1) on the Tanmatsu: notes

State, 2026-12-26: the engine runs on the badge as a plugin in PSRAM, loads the scenario Forest Frontiers
in 19.8 s (141.6 s before the cuts) and runs the game at its 40 updates a second, also while the view
scrolls, at 23 to 31 pictures a second then (12 to 24 before the work of "Scrolling made faster"), with
7.7 MB of PSRAM free. The owner played it with the keyboard and a USB mouse (a path, the start of a ride,
a clean exit) and saw the faster scrolling. A script placed a path tile, saved the park and loaded it
again. Sound effects and ride music are mixed (no person heard them yet). A soak of 28 minutes in Bumbly
Beach (250 guests, 4 rides) ran without a fault and found three that are fixed. The app still opens one
park, the one of `start.txt`: the scenario list opens, but a second park does not fit beside the first.
The card holds the data of two parks. Release 0.1.0 is prepared locally, not published. The numbers of the scouts are in SCOUT.md.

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

## Sound, the scenario list and a soak in a busy park (2026-12-26)

**What plays.** Sound effects, ride music (up to six files at once, volume and place by distance as the
engine asks), the crowd, rain and the title music. Heard by nobody: the proof is the digital peak in the
log and a 1 kHz test tone that the host's microphone found (below).

**How.** Upstream's mixer is in openrct2-ui (SDL, speexdsp). The port's mixer is in the app, in C
(`port/app/rct_mixer.c`), so the plugin did not grow for it (32 bytes); the plugin has thin calls
(`port/plugin/rct_sound.cpp`). Three tasks: the game asks and never waits for the card; the codec's task
(port kit `tpk_audio`, core 1, 44,100 Hz) mixes at 22,050 Hz and doubles; a reader task opens and decodes
music into a ring of 16,384 frames a file and loads effects into a cache of 2 MB. The reader has priority 4,
below the painters, and goes to 6 only while a file that plays has less than a third of its ring.
RollerCoaster Tycoon Classic has Ogg Vorbis files (`css4.ogg`, `CLIMB4.ogg`), RollerCoaster Tycoon 2 and 1
have `css1.dat` and WAV files named `css*.dat`: the mixer reads both (stb_vorbis for the first).

**Checked on the PC.** `tools/host/mixer-test.sh`: the mixer (with ASan and UBSan) against a second mixer
in Python that follows upstream's rules, two scenes (Classic's .ogg, RCT1's `css1.dat` and WAV), cache of
2 MB and 100 KB: the largest difference is 5.0 of 32,768. Upstream's own SDL mixer was not built (no
speexdsp on this machine), and 0.3.5.1 does not read Classic's .ogg at all. RollerCoaster Tycoon 2's own
`css*.dat` were not tried (the owner has Classic and RCT1): the format is the one of RCT1's files.

**Measured on the badge** (debug app, engine as released; logs in `host/badge/snd*-log.txt`):

| What | Number |
|---|---|
| Scroll in Forest Frontiers, sound running but silent (run snd4) | 27.6 23.1 30.7 23.2 25.4 pictures/s (before sound: 27.8 23.4 30.7 23.6 25.6) |
| The same path with one music file and looping rain (run snd3, another start view) | 25.6 25.1 20.6 25.3 21.2, against 26.6 25.9 20.3 26.6 22.1 without in that run: 1 picture/s less |
| The mixer's time on core 1 | 2.8 ms a second with nothing playing, 5.5 with the park's own sounds, 12 to 18 with music and effects |
| The reader's time | wall time, not CPU time (it is the lowest task): 150 to 250 ms a second for one Vorbis file. PC: 9 M instructions a second a file (callgrind) |
| Memory | PSRAM free at the first picture 7.74 MB (7.9 before sound); the effect cache grows to 2 MB at most (1.06 MB after 3 minutes in Bumbly Beach) |
| Internal memory free | 276 KB (311 KB before) |
| A music ring's lowest fill while Forest Frontiers scrolls | 14,081 to 14,849 of 16,384 frames |
| The same in Bumbly Beach (240 guests, 4 rides with music), reader at priority 4 only (the soak) | ran dry: 6,983 empty blocks in 28 minutes |
| The same with the reader going to priority 6 when short (run snd8, 6 scroll rounds) | 2,048 to 6,656 frames, no empty block after the first 12 s (87 in those) |
| Digital peak | 32,767 |

**The microphone.** At volume 20 % and 45 % the host microphone showed no difference between the game's
sound and the room, in level or in the 450 to 3,000 Hz band. A 1 kHz tone from the debug build (script
word `tone`) at 35 %, 2 s on and 2 s off, gave no clear rhythm either: the 1 kHz bin stood 12 to 18 dB
above the median of the band in every half second, on and off (`listen-20261226-041539-86b3.wav`; the
recording may have started late). So sound from the speaker is NOT proven. It was night at the owner's;
no louder test was made.

**The scenario list and the windows** (by scripted mouse, runs snd3 to snd7):

- The file menu opens; "New Game" opens the scenario list with the parks of the card; a click on a park
  starts its load. "Load Game" asks "Save this before loading?" and then opens the load window with
  `autosave/` and the saved parks.
- **A park opened from inside a running park does not fit.** It fails with `std::bad_alloc` and the game
  goes to the title screen (no crash). Three faults on the way were fixed: a 2.56 MB buffer of the map's
  decoder (now one pass without a buffer), upstream's refusal of a chunk that fills its destination
  exactly (it cost a second 2.56 MB block), and the sprite cache that gave up when 2 MB in one piece was
  not there (it takes less now). What is left: the load needs about 4 MB more than at the start of the
  app, where the heap is in one piece; the allocation that failed last was 1.19 MB (the new park's tile
  elements) with 1.36 MB free.
- The title screen works: it came up after the failed load, with its menu and the title music
  (`css17.ogg`), 6.7 MB free. Whether a park opens from there was not tried.
- "Quit to menu" with "Don't Save" ends the app (run snd4). The power button opens the same question
  when the park changed.
- So `start.txt` is still the way to choose a park. The next step that would end this: restart the engine
  for a park that is asked for from inside a game (write the path, unload the plugin, start again).

**The soak** (run `soak2`, 2026-12-26 04:50 to 05:20): Bumbly Beach from `start.txt`, music on for its 4
rides, two painters, a scroll round of 4 x 60 steps every 31 s, volume 15 %, 1,703 s until the time limit.

- No fault, a clean exit. 227 to 275 guests, 2 game months, 54 scroll rounds.
- 13.1 to 28.7 pictures a second in the 10 s lines (middle 19.9), 36.1 game updates a second at the
  lowest (40 is full speed). The longest gap 365 ms (an autosave that failed, see below).
- Scroll, pictures a second, lowest / middle / highest of 54: right 9.5 / 10.0 / 10.5 (the row with the
  rides and the crowd: 75 ms of engine drawing a picture), down 17.0 / 21.0 / 24.1, left 22.3 / 28.0 /
  28.6, up 11.3 / 12.8 / 14.0. A busy park scrolls at half of Forest Frontiers' rate.
- PSRAM free 5.4 to 6.9 MB, the same at the end as at the start; internal 276 KB; stack left: game
  248,696 bytes, second painter 63,136.
- The sprite cache: 1,047 misses after the first scroll round and 1,590 after 7 minutes (12 rounds): the
  park's sprites stay in the 2 MB.
- It found three faults, all fixed after it and checked in run snd8 (3 minutes, same park):
  1. "no free file descriptors", 13 times: the card was mounted for 8 open files; music needs up to 6
     beside the engine's. Now 20. None in snd8.
  2. The music ran dry while the view scrolled (the reader was below the painters, which take both
     cores in a busy park). Now the reader goes above them while a ring is short. None in snd8 after
     the start.
  3. **Every autosave failed** (5 of 5, "Unable to save park: std::bad_alloc"): a save takes 4.7 MB and
     then 1.12 MB in one piece, with 6.4 MB free. The sprite cache is now given back for the time of a
     save. In snd8 a save by script took 3.1 s and worked; 1.65 MB was free at the lowest. A park larger
     than Bumbly Beach may still fail to save: not tried.
- The sprite cache's pins (the head of the ring goes around the last four sprites that the other thread
  took) were in the build. On the PC a ring of 64 KB with two threads gives 1,692 wrong pixels without
  them and none with them; on the badge they have no counter in the log.
- Open: 34 sounds were refused in the first second of a park (no free channel or file; the number did
  not grow later in snd8, it grew to 716 in the soak with the file-handle fault). The start of a ride's
  music can come up to 3 s late while the view scrolls (the set-up of a decoder at low priority).

**On the badge now**: the release app (12 AppFS pages, 770,336 bytes, crc32 0xc69030d4) and its `rct.plg`
(5,326,528 bytes) in `/sd/rct` and `/sd/apps/com.annejan.rct`. This pair was built after run snd8 from the
same source and was not run. `start.txt` names Bumbly Beach; the volume file says 15 %. The same two files
are in the hand-over folder `~/Projects/store-releases/rct/com.annejan.rct/` (sha256 6b594a62… and
24e5d58e…); they were built before this commit, so the build's name in them ends in `-dirty`. The
owner's CI builds the pair that is published.

## Another park, a busy park's scrolling, the game's own files (2026-12-26, afternoon)

The task: switch parks from the game's own windows, make a busy park scroll faster, look at the refused
sounds, the first screen of a new player, the original RollerCoaster Tycoon 2 files, a soak.

### Another park by a restart of the app

A load fits in the memory of a fresh start (9.0 MB free, a load's peak is 5.5 MB) and not beside a
running park. So `context_load_park_from_file()`, where every load that the player chooses passes
(scenario list, load window, also from the title screen), calls `RctSwitchPark()`
(`port/plugin/rct_engine.cpp`): autosave of the park that is left (`game_autosave()`, done before the
restart), the choice in `user/next.txt`, sound stopped, `esp_restart()`. The launcher's choice of app
stays in RTC memory, so the same app starts and opens the choice. The engine's own question about saving
comes first where upstream asks it (New Game and Load Game from a park).

What the app opens at a start, in this order: `user/next.txt` (removed when read), `user/last.txt` (the
park that was on the panel last; renamed to `last.trying` while it loads and written again when the park
is on the panel, so a park that cannot load is tried once), `start.txt` when its file exists, else the
title screen. A chosen file that does not exist makes no restart: the game shows its own error in the
park that is open.

On the badge (debug builds, scripts `host/scripts/sw1..3.txt`, `t1.txt`, `t2.txt`; logs `host/badge/sw1-log*.txt`,
`host/badge/t/`):

| Step | Result |
|---|---|
| Bumbly Beach, "New Game", click on Forest Frontiers | autosave 3.5 s, restart, first picture 24 s after the restart |
| Forest Frontiers, `save sw-test` (2.5 s), load of the save `bb-test.sv6` | autosave 2.6 s, restart, park on the panel after 26 s, 233 guests |
| No park named (`last.txt` and `start.txt` name files that are not there) | title screen after 8 s, 12.1 MB free |
| Title screen, a file that is not there | "Unable to open", the game's error window, no restart |
| Title screen, "Start New Game", click on Bumbly Beach | restart, park on the panel after 27 s |

A test run goes on over a restart: the time limit travels in RTC memory, the scripts `script.txt`,
`script2.txt`, `script3.txt` run in turn, and three logs are kept (`rct-log.txt`, `.old.txt`, `.old2.txt`).

A park that does not fit: `std::bad_alloc` in a load leads to the title screen with "Not enough memory for
this park" (patch of `Context.cpp`). A debug build takes memory away before the load when `hog.txt` holds
a number of megabytes, to try that without a large park's files.

### Where a scroll's time goes: the see-through toolbars

Bumbly Beach's ride row scrolled at 7 to 10 pictures a second, Forest Frontiers at 23 to 31. On the PC the
strip of 24 pixels that a step uncovers costs 0.4 million instructions in both parks
(`RCT_VIEW=4230,-348 RCT_SCROLL_BENCH=24,0,61,`), a whole picture of the ride row 11.6 million. The rest
of a step is not in that measurement: `viewport_shift_pixels()` paints the view again under every
see-through window at every step, and both toolbars are see-through windows over the full width. Those
two strips of 800 pixels (28 and 32 high) cost 5.4 million instructions a step in Bumbly Beach and 4.5
million in Forest Frontiers (the bench's mode `bars`): thirteen times the strip itself.

Two changes:

- The toolbars get a plain background (`gRctOpaqueToolbars`, patches of `TopToolbar.cpp` and
  `GameBottomToolbar.cpp`). A window that is not see-through hides the view under it, so nothing is
  painted there, in a scroll or when a guest walks under it. `seethrough.txt` on the card that begins
  with "y" gives upstream's look back.
- The painter looks 2,128 pixels below every rectangle (`PaintSessionGenerateRotate`): the highest thing
  any map can hold. `paint/rct_paint_bound.h` now follows the park: its highest element and entity plus
  room (648 pixels in Bumbly Beach). After a game action, outside a park in play and with the virtual
  floor it is upstream's value again until 20 game updates passed without an action. On the PC that
  takes 1.5 million instructions off the two toolbar strips (5.4 to 3.9) and 0.5 off a whole picture.
  1,920 views of three parks and 160 of Bumbly Beach are equal to upstream's, with one and with two
  threads (`tools/host/scroll-check.sh` with `RCT_BOUND_NOW=1`); a value 96 pixels lower shows as 151
  wrong pixels in that test, so the test can fail.

Also tried: the files that paint rides, shops and vehicles at `-O2` (16 KB more plugin). No gain seen on
the badge (7.0 to 8.6 pictures a second in the ride row, before the two changes above); kept, it is where
a busy park paints.

### On the badge: the same route with the old and the new drawing (run q1, 14:20)

Debug build of `b92e923` with the test switches, Bumbly Beach, four rides with music, the view moved 60
steps of 24 pixels right and left over the ride row (`host/scripts/q1.txt`, log `host/badge/t/q1-log.txt`,
pictures `q-plain.png` and `q-see.png`). One run, one badge; a scroll's speed changes with what the guests
and the rides do, so read the ranges, not single numbers.

| Toolbars | Painter's rows | Pictures a second | Engine's drawing, ms a picture |
|---|---|---|---|
| see-through (upstream) | 2,128 (upstream) | 7.5, 8.8, 8.1, 8.5 | 83 to 103 |
| see-through | the park's | 9.2, 9.6, 9.1, 9.3 | 81 to 83 |
| plain | 2,128 | 10.8, 10.5, 9.9 | 67 to 71 |
| plain (the default now) | the park's (the default now) | 11.0, 13.1, 13.0, 13.6, 13.6, 10.7, 11.3, 10.7, 10.1, 10.8 | 53 to 69 |

Is 7.0 to 8.6 (run t, 12:50) a loss against the "10 to 13" of the release notes? No: the first row above is
the old drawing in today's build and gives the same 7.5 to 8.8. The earlier 10 to 13 was another route
(a square around the rides, with one music file from the test command) in the same build type; the row
of rides with three or four Vorbis files playing was not measured before today. So the numbers before and
after, on this route: 7.5 to 8.8 before, 10.1 to 13.6 after.

The profile of the last part (100 Hz, 60 s, `host/badge/t/q1-profile.bin` with `rct-q1.plg.elf`): the
sprite loops, and a fifth of the samples return to `BlitPixel` from `PaletteMap::operator[]`, a function
in another file that upstream calls for every pixel. Moved into the header with the same bound check
(patch of `drawing/Drawing.h`): 18.0 to 16.0 million instructions for a whole picture of the ride row on
the PC, pictures equal. Not yet timed on the badge.

### The first start with all of the game's files on the card

The owner's card got the rest of RollerCoaster Tycoon Classic (2,708 files) by card reader. The first
start then took 99 s to the first picture against 27 s: 10 s for the list of 205 track designs and 61 s
for the list of 139 parks, once. PSRAM free afterwards 6.9 MB in Bumbly Beach, as with the small set; the
lowest during the lists was 10.4 MB free, so they cost no memory that a park needs. The engine does not
make a list of the 1,911 object files: the port finds an object by its name.

Upstream reads and deciphers each `.sea` park whole for its entry in the list (up to 1.4 MB). The cipher
goes byte by byte in the file's order and the entry is in the first kilobyte, so the port reads 16 KB
(`DecryptSeaHead`, patch of `rct2/SeaDecrypt.cpp`); the list has the same entries on the PC. The start
screen shows a bar while a list is made. Time on the badge: see the next run.

### Music that stopped for a moment while the view scrolled

Run q1 counted 1,265 blocks in which a playing music file had nothing in its ring, in 4.5 minutes, with
21 music files "used again" (a ride comes back into hearing: the file is moved to the place where the
ride's music is now). The sound's reader did such a move, or opened a file, while the other files' rings
(0.74 s) ran empty. It now fills the playing files first and does one slow step only when they are full,
and the log has the longest opening and the longest move. Whether the moves were the cause is not
proven: the next run's count says.

### On the badge: run r (15:25), the full card, a park from the list, save, load, too large

Debug build of `ce5124d` (`host/scripts/r1..3.txt`, logs `host/badge/r/`; the first start's log is
`r-log.old2.txt`).

| Step | Result |
|---|---|
| First start, list of 139 parks made again (one junk byte in `scenarios.idx`) | list 12.5 s (61 s before the head-only read); first picture 41 s after the start |
| Scroll of the ride row, four times | 8.2, 10.5, 11.7, 10.6 pictures a second: no gain seen from the per-pixel change; the first number fell in the park's first seconds |
| "New Game", the first row of the full list (Forest Frontiers) | autosave 3.7 s, restart, park on the panel 26.6 s after the restart |
| `save r-test` | 2.9 s |
| Load of `r-test.sv6` | autosave 3.4 s, restart, park after 26.4 s; tick 9063 and the view as saved |
| Quit by the power key | clean |
| Bumbly Beach with 8 MB taken away (`hog.txt`) | "Not enough memory for this park", title screen, 1.1 MB free there, clean quit |

Sound in that run: 71 empty blocks in 35 s of scrolling (about 2 a second against 6 before). The log's
new line shows what the reader meets: a music file takes 0.6 to 1.9 s to open while the game scrolls,
and the game asked for 56 music files in the park's first two seconds, 52 of them refused.

The cause of those dozens of files (the "34 refused sounds" and the music that came late): upstream
starts a ride's music 10,000 bytes before the ride's place and computes that with `size_t`, so a tune
that begins (place 0) gets a place far past the file's end. Until the file was open, the port gave
that place back as the music's position, the engine took the tune for finished and chose another one,
at every update. Patch of `ride/RideAudio.cpp` (no wrap). Not yet on the badge.

### On the badge: run m1 (17:35), the music fix

Debug build of `bca5ec0`'s code (app crc32 0xa1aace86), Bumbly Beach, `host/scripts/m1.txt`, log
`host/badge/r/m1-log.txt`.

- The engine asked for 2 music files in the park's first seconds, 4 after the test command put music on
  four rides, 6 in the whole run; none refused (before: 56 asked for in 2 s, 52 refused). The fix holds.
- Empty blocks: 76, all in the first 25 s after the park came up, none in the last 20 s, which were
  scrolling. They fall where a file is opened: one opening took 0.9 to 2.0 s, the rings hold 0.74 s, so
  filling the others first is not enough. Left: open a file in a task of its own, or make the opening
  shorter (what takes the time in it was not measured).
- The reader's time was 0.9 to 1.7 s in each second with two or three Vorbis files. That is wall time
  of its steps, with the waits for the cores that paint in it, not processor time.
- Scroll: 8.8 (the first, while files opened), then 11.3, 11.3, 11.3 pictures a second; engine's drawing
  64 to 65 ms.
- Microphone: -48.7 to -49.7 dBFS with the game playing at 60 %, -48.1 to -49.9 before the start. It does
  not tell the game from the room. Proof of sound stays the log: peak 32,767 of 32,767.

### Opening a music file, taken apart (PC), and a task of its own for it

One opening of `css17.ogg` (814 KB) with the mixer's 4 KB file buffer, counted with callgrind and strace:
the decoder's set-up 2.4 million instructions and 4 reads; the file's length (stb_vorbis looks for the
last page) 2.0 million instructions, 46 reads and 50 seeks; going to a place 1.0 million, 23 reads and 90
seeks. A hundredth of a second of processor; the 0.9 to 2.0 s on the badge are some seventy reads all
over the file on a card that the game also reads.

The reader now only decodes files that play. A second task (`rct-sound2`, the same low priority, 32 KB
of stack in PSRAM) opens files, moves in them and loads effects, one step at a time; a `busy` flag on a
file keeps the two apart. PC: `mixer-test.sh` passes, and with the slow task held to one step in 1, 2 or
4 s (`RCT_SLOW_EVERY=86`, `172`, `345` blocks) the playing files' rings stay above 15,600 of 16,384 frames
and nothing is refused. That test shows the split works; it cannot show the old fault, which needed
real time. Not yet on the badge. The plan for the long badge slot is `host/scripts/LONG-SLOT.md`
(git-ignored like the scripts).

### The original RollerCoaster Tycoon 2 files (PC only)

The owner's GOG "Triple Thrill Pack" (`gamedata/rct2/`, unpacked with innoextract, never run): `Data/g1.dat`
17 MB, `ObjData` 187 MB (2,122 `.DAT`), `Scenarios` 28 MB (57 `.SC6`), `Data/css*.dat` 443 MB (css1.dat the
effects, the others music as WAV, 22,050 Hz).

- Crazy Castle, Electric Fields, Dusty Greens and Amity Airfield give the same picture from the RCT2 files
  as from RollerCoaster Tycoon Classic's (0, 0, 0 and 3 pixels differ of 384,000), the same pack of
  sprites to the byte and the same peak memory (44.7 against 44.2 MB RSS for Crazy Castle).
- The mixer test passes with RCT2's `css1.dat` and WAV music (`test-mixer` with `gamedata/rct2/Data`).
- `g1.dat` differs between the editions and the objects are the same in two formats (`.DAT`, `.pob`), so the
  two do not share a folder: `data.txt` in `/sd/rct` names a folder in it (`rct2`) with `Data`, `ObjData`,
  `Scenarios`; saves and the sprite cache of that edition go to its own `user` folder.
- Six Flags Magic Mountain takes 52.4 MB RSS on the PC against 38.6 for Bumbly Beach: it will not fit.
- WAV music needs no decoder, so RCT2's music costs the badge less than Classic's `.ogg` (0.15 to 0.25 s of
  a core each second for one Vorbis file); it is 437 MB on the card against 50 MB.
- The game plays without music files: the first time a park asks for one that is missing, a window says
  so once (`user/no-music.txt` remembers it).

### What a new player meets

The first screen lists the files and folders that are missing, the game's (`Data/g1.dat`, `ObjData`,
`Scenarios`) and OpenRCT2's (`openrct2/g2.dat`, `language`, `object`), and says where each comes from. The
default volume stays 60 % (the same as the Theme Hospital port); 15 % was a night setting in `volume.txt`.

The licence of OpenRCT2's `object` folder: the repository OpenRCT2/objects has a file `LICENCE` with the
text of CC BY 4.0 and no word on what it covers; its README says "Contains objects from RollerCoaster
Tycoon 1, RollerCoaster Tycoon 2 and their expansion packs", and 422 of its files are `.parkobj` archives
with an `images.dat`. The pictures of the original games are not OpenRCT2's to license. Not settled: the
app passes none of it on, as before.

## Release 0.1.0, prepared (2026-12-26)

Not published: no remote, no push, no tag. The hand-over is `~/Projects/store-releases/rct/` (the store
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

## The long badge slot (2026-12-26, 21:52 to 23:24)

Logs and pictures: `host/badge/r/` (`n1-log.txt`, `soak-log1..3.txt`, `x-log1..2.txt`, `y-log.txt`,
`z-log.txt`, `z2-log.txt`, `sheet-long-slot.png`).

**Music (run n1, debug build with the second sound task).** 0 empty blocks, lowest ring 4,352 of 16,384
frames, 6 music files asked for, none refused, while four rides played and the view scrolled (10.2 to
10.4 pictures a second). The host's microphone at volume 100: up to -43.0 dBFS with its strongest
frequency moving between 990 and 1,510 Hz, against -47 to -51 dBFS at 371 Hz before the start. So the
speaker plays; what it sounds like nobody judged.

**Soak, 24.4 minutes of park time over three starts, no fault.** No "Unable", no failed allocation, no
crash; 0 empty blocks and 0 refused in all three; PSRAM lowest 1.7 MB free (an autosave), internal RAM
steady at 273 to 277 KB.
- Bumbly Beach 9.1 min: 72 scrolls, 6.1 to 12.8 pictures a second, median 11.9; longest gap 4.2 s.
- "New Game", Forest Frontiers 5.3 min: 20 scrolls, median 12.1 (the park's window was open over the
  view; 28.8 without it in run r), a save in 3.1 s.
- Load of `bb-test.sv6` 9.4 min: 81 scrolls, median 30.2. That save's view is at the map's empty edge
  (`soak-end` in the sheet), so this part was light. The soak is shorter than the 30 minutes asked
  for and only its first part was a busy view.

**Two faults, both about OpenRCT2's own `object` folder.**
1. The card had 372 of its 2,144 files: the set of the one-park archive. My list for the card reader
   left the folder out. Every park outside the first two failed with "Object not found" and the title
   screen (Leafy Lake; Crazy Castle from the RollerCoaster Tycoon 2 folder). The 139 parks of the list
   had been shown, not opened.
2. With the whole folder on the card (one archive of 1.5 MB, unpacked by the app in 277 s) the engine
   makes its list of objects at the next start: 0.6 s an object, 17 minutes. The port kit's stall
   detector ended the app after 240 s without progress, at every start (fixed: the list reports every
   20 files and that is progress). Then, at object 1,520 of 2,144, an allocation of 13.6 MB failed and
   the engine stopped with `std::bad_alloc`. So **the badge cannot make this list**; which object asks
   for 13.6 MB is not known yet.

The way out that worked: the list made on the PC. `openrct2-cli scan-objects` of the PC build of the
patched engine, in a `bwrap` sandbox where the folders are at the badge's paths (`/sd/rct/openrct2`,
`/sd/rct/user`), with `RCT_LIGHT_SCAN=1` and `language = en-GB`: 0.07 s, `objects.idx` of 339,715 bytes
(`host/idx/objects.idx`; the command is in `host/scripts/bwrap-cmd.txt`). Its head has the same layout
as the badge's (count, sizes 0, path checksum). Copied to `/sd/rct/user/objects.idx`, the badge took it
as up to date and Leafy Lake came up 45 s after the start (2.5 MB of sprites written). The same file is
in `/sd/rct/rct2/user/` now; the RollerCoaster Tycoon 2 folder was not run again after that.

**RollerCoaster Tycoon 2's folder (`data.txt` = `rct2`).** The first start made that edition's lists
(objects 159 s for the 375 files then on the card, track designs 56 s, parks 5 s) and a sprite cache;
effects came from `css1.dat`, and a WAV music file opened in 37 ms (a Vorbis file: 0.9 to 2.9 s). Crazy
Castle and Six Flags Magic Mountain both ended on the title screen with the window of missing objects
(fault 1). So the edition is still unproven on the badge, and the "too large" message was only shown
with the test file.

**The release pair** (app 773,024 bytes, crc32 0x38496d2d; `rct.plg` 5,344,448 bytes, in
`/sd/apps/com.annejan.rct/` and `/sd/rct/`) is installed. It was started once: after 75 s the release
ELF's code was running (`badge_recover` matched it) and `last.txt` had been written again 30 s after
the start, which the app does when the park is on the panel.

## The list of objects, solved for a new player (2026-12-26, late evening; PC only)

The long slot left two faults: a card without OpenRCT2's whole `object` folder, and a list of the
objects that the badge could not make (17 minutes, then `std::bad_alloc` for 13,631,488 bytes at object
1,520 of 2,144). Both are closed on the PC; **nothing of this section ran on the badge**.

**What the 13.6 MB was.** Upstream reads every object's sprites while it makes `objects.idx`, unless it
runs without graphics (`ObjectFactory.cpp`: `ReadObjectContext(..., !gOpenRCT2NoGraphics, ...)`). The PC
tool `scan-objects` sets "no graphics", the badge does not. So on the badge the list job read the
original game's file for each of the 2,144 objects, copied all its sprites to the sprite store's pack
file, and added a record to the store's list, which stays in memory until `rct_store_sync()`. Nobody
calls that during the list job. The record list is a `std::vector<uint8_t>` that grows to twice its
size: 4,484 bytes an object, 6.5 MiB at object 1,520, and the next step is 13 MiB. That also explains
the 0.6 s an object: it wrote 200 MB to the card.
- Found by the numbers first (13,631,488 = 13 * 2^20, one buffer; free memory fell 3.7 MB at 450 s,
  which is 6.5 MiB / 2 at 0.6 s an object), then on the PC: `scan-objects` in the sandbox at the badge's
  paths, with gdb setting `gOpenRCT2NoGraphics = false` at `ObjectRepository::Construct`. Before the fix:
  pack file 200,890,129 bytes, list file 8 bytes (nothing written: all of it in memory), 7.0 s in place
  of 0.3 s. An earlier gdb session that "never hit" a large `malloc` had no breakpoint at all (the
  symbol was not there before the program started), and the PC tool does not take this path anyway.
- Fix 1 (`patch_engine.py`, `ObjectRepository.cpp` and `ObjectFactory.cpp`; `gRctIndexing` in
  `rct_port.h`): no object reads sprites while the list is made. No field of the list comes from a
  sprite: the list is the same file, byte for byte but for padding, with and without sprites, and with
  `-funsigned-char`. PC, graphics on: pack file 0 bytes, 0.3 s.
- Fix 2 (`rct_store.cpp`): the store writes its waiting records when they pass 128 KB. PC, with fix 1
  switched off (`RCT_INDEX_IMAGES=1`): pack 199 MB, list file 9,091,377 bytes on the card and not in
  memory. `compare.sh`: 9 pictures equal, with the list now written in pieces while a park loads.
- Not known: how long the list takes on the badge now. It opens and parses 2,144 small files; the
  unpacker wrote them at 0.13 s a file, so some minutes is the guess. A bar shows it and it counts as
  progress for the stall detector. A player does not meet it: see below.

**OpenRCT2's data comes with the app.** `tools/make-openrct2-data.py` makes `rct-openrct2.tgz`
(3,493,383 bytes, 2,175 files): `g2.dat`, `language/` and `object/` out of OpenRCT2's own release file
`OpenRCT2-0.3.5.1-linux-i686.tar.gz` (sha256 in the tool; the same bytes as the data of a local build),
the list `objects.idx` made by this port's PC build at the badge's paths (`/sd/rct/openrct2/...`, light
scan, en-GB: in bubblewrap here, with links in `/sd/rct` in CI), `version.txt`, and the notices. The
same input gives the same archive (header padding of the list zeroed, gzip without a time).
- The app (`prepare_files` in `rct_app.c`): when `/sd/rct/openrct2/version.txt` is not
  `RCT_DATA_VERSION`, it unpacks `/sd/apps/com.annejan.rct/rct-openrct2.tgz` to `/sd/rct` and leaves the
  archive there (the app repository looks after its assets); a copy in `/sd/rct` is unpacked and renamed
  like every archive. `version.txt` is the last file in the archive, so a cut unpacking repeats. Then
  it copies `openrct2/objects.idx` to the user folder of the edition in use when that has none, or
  when the data was unpacked at this start.
- `tools/host/test-unpack.sh`: the app's unpacker, compiled for the PC, gives the 2,175 files as packed.
- CI: a job `data` builds the PC engine and the archive and attaches it to the release; the store
  entry has it as a second asset. The job's steps ran in an `ubuntu:24.04` container here (see below).
- Licences: `g2.dat` and the texts are OpenRCT2's, GPL-3.0. The objects are OpenRCT2/objects 1.0.21:
  the repository's `LICENCE` is CC BY 4.0 (GitHub's API says `CC-BY-4.0`), with no exception in it. 30 of
  the 2,144 files are `.parkobj` with pictures (1.1 MB); the rest is JSON without pictures. The archive
  passes all of it on unchanged with a notice (`openrct2/OBJECTS.txt`), as OpenRCT2's releases do. This
  is an open question for the owner (below).
- Time on the badge: unpacking 2,144 object files took 277 s in the long slot; the archive has 31 more
  files and 4.5 MB of texts, so about 5 minutes is an estimate, not a measurement.

**The lists of parks and track designs** are made from the player's own files (which edition, which
expansions), so they are not shipped. Measured on the badge earlier: RollerCoaster Tycoon Classic 12.5 s
(parks) and 10 s (track designs); the RollerCoaster Tycoon 2 folder 5 s and 56 s. Both show the bar and
count as progress. Neither reads objects or sprites (read in the source: `ScenarioRepository.cpp`,
`TrackDesignRepository.cpp`), so the fault of the object list is not in them.

**`-funsigned-char`** (`char` is unsigned on RISC-V): a second PC build
(`RCT_PCENG=host/pceng-uc RCT_PC_FLAGS=-funsigned-char tools/host/build.sh openrct2-cli`). `compare.sh`:
9 pictures equal, the same pack and list sizes. `save-test.sh`: both saves the same sizes and pictures.
The list of objects: the same. No difference found.

## The slot of a new player's card (2026-12-27, 04:00 to 04:30, on the badge)

Debug pair of commit `4d501f7`, RollerCoaster Tycoon Classic on the card, volume 0 (the owner slept
beside the badge; each run's log says "Sound started, volume 0%: silent, the amplifier is off"). The
host's camera showed black, so there is no picture of a bar. The slot ended early: the owner needed the
card. Logs: `host/badge/r/a-log.txt` (the second start only), `b-log.txt`, `c-log.txt`.

**Run A, a new player's card.** `fresh.txt` gave OpenRCT2's data, the three lists and the sprite cache
another name; the archive was in the app repository's folder. What a new player waits for:

| from the start | what |
|---|---|
| 0:04 to 5:12 | OpenRCT2's data unpacked: 308 s for 2,175 files (the estimate was 5 minutes) |
| 5:13 | the list of objects copied, not made ("Building object index" is not in the log) |
| 5:17 to 6:53 | the list of track designs: 96 s for 205 files |
| 6:54 to 7:06 | the list of parks: 12 s for 139 |
| 7:06 to 10:25 | Dynamite Dunes, never opened before: its sprites go to a new cache, about 200 s |
| 10:25 | the park on the panel; 36 pictures a second with a still view, 14.8 in the first seconds |

- Lowest free PSRAM in Dynamite Dunes 1.9 MB (5.5 MB free once loaded).
- Evergreen Gardens, chosen from the park by a load (restart, 80 s): "Not enough memory for this park",
  the title screen, a clean exit. The first park of RollerCoaster Tycoon Classic that is too large
  without the test's `hog.txt`. The log has "[ARRSW2] Error (5): Bad image table" twice before it: see
  below.
- At that exit the debug build logs "An assertion failed ... 59234 images were not freed". The engine
  still ends with 0.

**Run B, the list made by the badge** (a 1-byte `objects.idx`): "Building object index (2144 items)",
"Finished building object index in 108.15 seconds". Before the fix: 17 minutes, then `std::bad_alloc`.
Free PSRAM went from 18.3 to 17.4 MB during the job. The list is the PC's but for 4 bytes of header
padding (offset 0x14). Dynamite Dunes on the panel 142 s after the start (26 s for the park itself, its
sprites now in the cache).

**Run C, RollerCoaster Tycoon 2's folder: a fault.** Crazy Castle's first load was ended by the stall
detector after 240 s. It was no hang: the game's task was in `fread` on the card (the crash record's
stack: `sd_host_wait_for_event` under `f_read`). A park's first load copies the sprites of each of its
objects to the cache and reported no progress; Dynamite Dunes needed 200 s, so RollerCoaster Tycoon
Classic was near the limit too. Fix (after the slot, **not yet on the badge**): the loop that loads a
park's objects calls `rct_host_loading("objects of this park", i, n)`, which counts as progress and
draws a bar with "Loading the park. The first time it takes some minutes: its pictures are copied to a
cache." The sprites that were written before the stop stay in the cache (the store writes its list in
pieces of 128 KB now), so a second start goes on from there.

Not reached: Crazy Castle on the panel, Six Flags Magic Mountain, the release pair (step D).

**`ARRSW2.POB`, "Bad image table".** `ImageTable::Read` logs this for any exception while it reads an
object's sprites, and the first thing it does is allocate the whole sprite data (`make_unique`, 2 MB
for this object). In Evergreen Gardens memory ran out there, and the load then ended with "Not enough
memory for this park". It is the same fault seen one level lower, not a bad file: the PC build loads
Evergreen Gardens and draws it with no such line (`openrct2-cli screenshot`, after the slot).

**After the slot, PC only:** the fix for run C (both pairs built, `compare.sh` 9 pictures equal);
`rct-openrct2.zip`, the same data as a plain folder for a card reader, beside the `.tgz` (the tool
makes both, CI attaches both); Viznut's name in `rct_font.h` and LICENSE.

**Left on the card** (the owner then took it to the laptop): the debug pair, the new `openrct2` folder,
the lists and a sprite cache of 43.9 MB, `last.txt` = Dynamite Dunes, volume 0, `data.txt` empty, no
test script armed. The old folder and files as `*.was1`, for the coordinator to delete.

## Part 1 of the evening round (2026-12-27, 19:12 to 19:18, on the badge)

Debug pair of `abdd28c`, RollerCoaster Tycoon 2's folder (`data.txt` = `rct2`), Crazy Castle, volume 60.
Log: `host/badge/r/d-log.txt`.

- **Crazy Castle did not load: memory, not the stall.** At 73 s "Allocation of 1638400 bytes failed ...
  PSRAM 1885868 free (block 1310720)", then "Not enough memory for this park", the title screen (37.7
  pictures a second), the script's exit, "The engine ended with 0". No restart at 11 s.
- The sprite cache of the run that the stall detector had ended was kept (36.5 MB; this run wrote
  114 KB), so the load was short and the fix for the stall got no test.
- The request: `_imageListElements` in `Drawing.Sprite.cpp`, the engine's list of the sprites of all
  loaded objects, one vector of 16 bytes a sprite. Found on the PC with gdb (a breakpoint on `malloc`
  for 700 KB and more: the same vector asks for 65,536 x 24 bytes there). Crazy Castle has 102,392
  such sprites; the vector grew by 8,192 and its last step wanted 1.6 MB in one block beside the 1.5 MB
  that it held. Fix (**not yet on the badge**): pieces of 8,192 that never move, so a step asks for
  128 KB and nothing is copied. PC: 9 pictures equal, four parks drawn.
- **The README's list of files, checked** (`tools/host/readme-files-test.sh`): the PC build draws two
  parks of each edition from a folder with only `Data/g1.dat`, `ObjData` and `Scenarios`, and a new
  user folder. Until now the PC's test folder linked all of `Assets` three times, which would hide a
  forgotten file. The check found wrong counts in the README (2,207 `.pob` files, not 1,911; 139 parks)
  and that `Tracks` (205 ride designs, on the owner's card) was not named: it is optional.
- `stop_boot_watchdog()` from SuperTux (867a5cc) is in `main/main.c`; the log line "The boot watchdog:
  off after N tries" says what it found.

## Part 2 of the evening round (2026-12-27, 19:27 to 19:40, on the badge)

Debug pair of `2a7b18a`, volume 60. Logs: `host/badge/r/f-log-first.txt` (Crazy Craters, first load);
the other two runs from the console only. "The boot watchdog: off after 0 tries" in each run.

| park | result | time | lowest free PSRAM |
|---|---|---|---|
| Crazy Castle (RollerCoaster Tycoon 2's folder) | "Not enough memory for this park", title screen | 78.6 s | 1.29 MB |
| Crazy Craters (Classic), never opened | the same | 275 s | 0.04 MB |
| Crazy Craters again, sprites in the cache | the same | 113 s | 0.27 MB |

- **No park was on the panel**; each run showed the title screen (the script's shot is of it) and left
  for the launcher with "The engine ended with 0".
- **The stall fix holds**: Crazy Craters' first load ran 275 s, 20 MB of sprites written, and the
  detector (240 s) did not end it.
- The sprite list in pieces works: no request for 1.6 MB any more, and Crazy Castle came 5 s further.
  It still does not fit: 102,407 sprites of objects against the parks that do fit.
- Crazy Craters has 158,626 such sprites, and `ARRX.POB` (5.8 MB, the largest object file) is read
  into one block: "Allocation of 5774360 bytes failed", `std::bad_alloc when processing object`. At
  258 s the sprite cache made itself smaller ("the memory is in pieces"), at 275 s 43 KB were free.
- So the limit is the number of objects with large sprite sets in a park, in both editions. What
  could move it (not done): read an object's sprites from the file in parts in place of one block
  (`SawyerChunkReader::ReadChunk`, `ImageTable::Read`); 16 bytes a sprite in the engine's list is
  2.5 MB for Crazy Craters.
- A park that fails leaves no `last.txt`: the next start goes to the title screen, not to the same
  failure.

## Memory: more parks should fit (2026-12-27, evening; PC only, nothing of it on the badge yet)

Three of the six parks that were tried on the badge did not fit. The questions were: which of all
parks fit, where the memory goes, and what can go.

**The measurement.** `tools/host/park-memory.sh` loads each park of both editions with the patched PC
build, a new sprite pack and the badge's cache of 2 MB, under `tools/host/heap-peak.c` (an
`LD_PRELOAD` that counts the bytes allocated at the same time). `park-memory-table.py` gives the
verdict. The model is two numbers of the build before this work: Dynamite Dunes, the largest park that
fitted on the badge, peaks at 19.91 MB on the PC; Evergreen Gardens, the smallest that did not, at
22.20 MB. At or under 19.95 is "fits", at or over 22.15 is "no", between them "unknown". It gets the
six parks right, and it can do no other: three are under the gap and three over it. It is the PC's
64-bit count, so only the order of the parks is used, and it does not know of memory in pieces.

| | fits | unknown | no | of the "no": total / one block of 5.8 MB / both |
|---|---|---|---|---|
| Classic, 139 parks, before | 13 | 20 | 106 | 71 / 29 / 6 |
| Classic, after | 101 | 35 | 3 | 3 / 0 / 0 |
| RollerCoaster Tycoon 2, 57 parks, before | 9 | 14 | 34 | 18 / 16 / 0 |
| RollerCoaster Tycoon 2, after | 55 | 2 | 0 | |

After: Evergreen Gardens 17.31, Crazy Castle 18.11 (Classic's file) and 17.41 (RCT2's), Six Flags
Magic Mountain 19.14 (RCT2's) are "fits"; Crazy Craters 21.30 is "unknown"; Megaworld Park 22.44,
Tycoon Park 26.15 and one more are "no". The list of all parks: `PARKS.md`.

**Where the badge's 32 MB of PSRAM go** (measured on the badge: the first four lines; the rest are the
PC's call sites at the peak with 32-bit sizes, estimates, for a park with 100,000 sprites of objects
such as Crazy Castle):

| what | MB | after |
|---|---|---|
| before the engine: frame buffers, launcher, sound, the app | 11.7 | |
| the engine plugin: code, data, its fixed tables (10,000 guests and vehicles are 2.6 MB of it) | 10.4 | |
| the engine's start: g1.dat's table, the list of 4,351 objects, the texts | 0.8 | |
| **left for a park** | **9.1** | |
| the park as its file stores it (`S6Importer`), until the import is over | 4.6 | 4.6 |
| the sprite cache | 2.0 | 0.5 while a park loads, 2.0 when it is drawn |
| each object's own table of its sprites, 16 bytes each, in vectors of up to twice the size | 1.6 to 3 | 0 |
| the engine's list of all objects' sprites, 16 bytes each (one block, copied when it grew) | 1.6 | 1.6 in pieces |
| the store's entries, 12 bytes a sprite (a vector of 160,000) | 1.9 | 1.6 in pieces |
| the map, its index, what the import makes | 2 | 2 |
| the park's file as read from the card | 0.4 | 0.4 |
| only for a park with a large object (ARRX, 35 of the 139): the object's file and its decoded form | 5.8 + 5.6 | 0.3 |

**What was built** (all in `patch_engine.py` and `rct_store.cpp`):
1. `ImageTable::Lend()` and `TakeBack()`: an object gives its sprite table's memory back when
   `Load()` has copied it to the engine's list, and reads it from there again before `Unload()`.
2. An object is loaded as soon as it is made (`ObjectManager::LoadObjects`), so the tables are not
   all in memory at the end of the first loop. One thread, so the order of the loads is the same.
3. The store's entries in pieces of 8,192 (`Pieces<Entry>`), as the engine's sprite list of the
   commit before.
4. A legacy object's sprites go from the decoded file straight to the store (`ImageTable::Read`),
   without upstream's second block of the same size.
5. An RLE chunk of 256 KB and more is decoded from the card 64 KB at a time (`RlePass`), and an
   object of 1 MB and more is decoded to a file beside the pack (`ReadChunkToFile`,
   `rct_store_temp_path`) and its sprites are read through a window of 256 KB. Costs a first load of
   such an object one more write and read of its size; a second load reads no object file.
6. `rct_store_small()`: the sprite cache is 512 KB from the unloading of the old park to the end of
   the import, and the importer is freed right after the import.

**Checks, PC:** `compare.sh` 9 pictures equal after each step; the sprite pack of three parks is the
same to the byte with every object forced through the file and the window (`RCT_OBJECT_FILE_FROM=1`)
and with every chunk forced through the pieces (`RCT_RLE_PIECES_FROM=1`); `save-test.sh` equal;
`readme-files-test.sh` 4 PASS; new `second-park-test.sh` (a park loaded after another one in the same
run, which is what `TakeBack()` is for, and what every start on the badge does after the title
screen): 3 equal, no "images were not freed".

**Speed, PC (callgrind):** a whole picture of Bumbly Beach's ride row 13,335,870 instructions before
and 13,337,986 after (+0.02 %); the load and one picture 711.4 million and 713.8 million (+0.3 %).
The cache that reads the card while drawing is as it was: 2 MB when a park is drawn. Estimates, not
measured: the first load of a park with ARRX takes some seconds more; the small cache during a first
load makes the measuring of vehicles read the card more.

**Not done, with estimates:** the two per-sprite tables as one (28 bytes to about 20: 0.8 MB for
100,000 sprites); the park's 4.6 MB (it could be read after the objects, which only moves it); the
plugin's fixed tables.

**Not known:** everything about the badge. The model's gap; whether the free memory is in pieces
large enough after a load (the park's 4.6 MB are one block); whether `TakeBack()` holds when the
title screen's park is left with little memory free (it allocates a table again for a moment).

## The memory work on the badge (2026-12-27, about 21:05 to 21:18)

Debug pair of `7085b5e`, sound on, the owner near the badge. From the console; the script's shots are
on the card (`g-eg.ppm`, `g-crc.ppm`, `g-cc.ppm`).

| park | on the panel | load | free PSRAM then | lowest | largest block | scroll, pictures a second |
|---|---|---|---|---|---|---|
| Evergreen Gardens (Classic) | yes | 48.8 s; 35.8 s the second time | 7.09 MB | 4.72 MB | 5.24 MB | 9.3, 12.1 |
| Crazy Craters (Classic), by a load from the park | yes | 138.6 s (1.4 MB of sprites were new) | 3.86 MB | 1.65 MB | 2.56 MB | 10.3, 11.1 |
| Crazy Castle (RollerCoaster Tycoon 2's folder) | yes | 45.1 s | 6.59 MB | 4.78 MB | 4.98 MB | 10.2, 10.3 |
| Forest Frontiers (Classic) | yes | 32.5 s | 7.72 MB | 5.88 MB | 6.68 MB | 9.1, 11.4 |

- All three parks that failed this afternoon are on the panel. Crazy Castle is the first park of
  RollerCoaster Tycoon 2's own files that the badge has shown. Before: Evergreen Gardens and Crazy
  Castle ended with 1.3 MB and less free; now their lowest is 4.7 MB.
- The model said "unknown" for Crazy Craters (21.30); it fits with 1.65 MB at the lowest. So the "fits"
  limit can go up to at least that: 28 of the 35 "unknown" Classic parks are under it.
- A still view of Evergreen Gardens: 39.9 pictures a second, 40 updates, engine draw 6.1 ms.
- The scroll is slow in every park, Forest Frontiers too (9.1 and 11.4; engine draw 97 and 75 ms a
  picture). It is not from today and not a setting: `host/badge/r/soak-log2.txt` of 2026-12-26 22:19
  has 9.2 and 11.5 (95.9 and 73.5 ms) for the same park and script line. The logs with 27 to 33 a second
  are saved games, or scripts that first clicked the objective window shut (`engine point 27 2`). See
  "A scroll with a window open" below.
- Left for the owner: Evergreen Gardens open, no script, no time limit.

## A scroll with a window open (2026-12-27, 21:20 to 21:45, on the badge)

Forest Frontiers scrolled at 9 to 12 pictures a second with the scenario's objective window open and at
28 to 30 with it shut. It was so in every build (the log of 2026-12-26 22:19 has the same numbers); the
fast logs were saved games, which open no window, or scripts that shut the window first.

Found by counting, not by reading. My first reading ("upstream cuts the view around the window, four
strips for one") gave a change that drew right and gained almost nothing. A plugin that counted, per
scroll, the paints and milliseconds of each window class, the view's painted rectangles and each
window's flags showed it in one run of 50 seconds:

- `ColourSchemeUpdate()` (`Theme.cpp`) ends with `window->flags |= WF_TRANSPARENT` for every window of
  a theme. So in a scroll the view is painted under every open window at every step, and the window is
  painted for every strip that touches it: the objective window 14 times a picture, 50 ms a picture.
- The same line put the flag back on the two toolbars after their first update, so the plain toolbars
  of 2026-12-26 were see-through again for the scroll (their look stayed plain). The view painted
  800x28 and 800x32 pixels under them at every step.

Two changes (`patch_engine.py`): a window is see-through only when one of its colours is, or when it is
made so where it is created; and in a scroll the picture moves under a plain window that does not span
the view: its pixels are kept, put back, and the border beside it is painted
(`engine windows under|around` in a debug build compares).

| Forest Frontiers, pictures a second (engine's drawing, ms) | before | after |
|---|---|---|
| objective window open | 9.2 and 11.5 (95, 74) | 30.5 and 29.9 (20.6); 20.0 and 24.6 with upstream's cut around the window |
| no window | 28.5 and 29.4 (21) | 35.8 and 35.9 (6.5, 5.9) |
| path window open | 16.8 and 17.3 (47, 45) | 29.4 and 27.4 (21, 24) |
| path window and a menu held open | | 15.3 (52): a menu is see-through where it is made |

Check of the picture: four pairs of the app's shots (400x240), after a scroll and after a full redraw,
with the objective window, the path window and a menu: 28 to 197 of 96,000 pixels differ, all in things
that move by themselves (the window's tab picture, a tooltip, a toolbar button, the date). A shot taken
while a scroll runs can show black blocks: the painter clears a column before it paints it.

Not tested: a ride window, a busy park (Bumbly Beach's 10 to 14 is from before), the release build, any
window that counted on the blanket flag for a see-through part.

## State on 2026-12-26, 16:20

- On the badge since 17:33: the debug build with the music fix (app crc32 0xa1aace86) and its `rct.plg`
  (5,343,776 bytes). `last.txt` is renamed while a park loads and written again when it is on the panel.
- Built, not yet on the badge: the debug pair and the release pair with the music fix
  (`build/tanmatsu`, `build/tanmatsu-release`; the release pair is also in
  `~/Projects/store-releases/rct/com.annejan.rct/`).
- Ready to run: `host/scripts/m1.txt` (90 s: does the count of music files asked for drop),
  `soak1..3.txt` with `autotest2400.txt` (35 minutes: Bumbly Beach, New Game to Forest Frontiers, a save,
  a load of `bb-test.sv6`), and `data.txt` = `rct2` for the RollerCoaster Tycoon 2 folder on the card
  (its first start writes a new sprite cache: minutes).
- Not verified today, besides the list below: the music fix, the release pair, a soak of this code, the
  RollerCoaster Tycoon 2 folder on the badge, the bar on the start screen while a list is made (no
  picture was taken of it), the "no music on the card" window, `seethrough.txt`, `data.txt`. The
  per-pixel change gave no gain that one run could show.
- Only a person can check: sound from the speaker (also after a park change), the look of the plain
  toolbars, the pointer's feel, a ride built and opened, whether the 30 s for another park is
  acceptable, whether the music still stops for a moment while the view scrolls.

## Not verified

- Everything of 2026-12-26's late evening (section "The list of objects, solved for a new player"): the
  app's unpacking of `rct-openrct2.tgz` from the app repository's folder, the copy of the list, the list
  made by the badge itself after the fix and its time, the `fresh.txt` test hook, and the pair built
  from it. All of it ran on the PC only (the engine parts) or was only compiled (the app parts).
  `host/scripts/NEXT-SLOT.md` is the plan for the badge.
- What the launcher does with the second asset of the store entry (3.5 MB) and whether it leaves it
  alone on an update: read nowhere, tried nowhere.
- The CI job `data` on GitHub itself. Its steps ran here in an `ubuntu:24.04` container and gave the
  same archive as the local build, byte for byte (sha256 `3c8be41d...37f82`). The first try made a list
  with the container's own paths in it, because the engine resolves links; the tool now copies to
  `/sd/rct` and refuses a list whose paths are not the badge's.
- Play by a person: no ride was built, no guest was in the park (the scenario starts closed), no month
  passed. The longest run had the park on the panel for 580 s.
- The real USB mouse and the real keys worked for the owner (playtest of 2026-12-26: a path and the start
  of a ride built, text readable, scrolling "bearable"). Not known: the pointer's speed and feel, a ride
  finished and opened, and whether the exit was by the power button.
- A saved park is read by upstream's PC build with the same picture (`tools/host/save-test.sh`, Forest
  Frontiers and Megaworld Park, PC only). The original game did not read one.
- A park with guests and rides in it: the update time (1.1 ms now) and the entity memory will be higher.
- Sound from the speaker: no person heard it and the microphone did not prove it; the log shows the
  mixer's output only. RollerCoaster Tycoon 2's own `css*.dat` files.
- The release pair that is on the badge since 2026-12-26 05:40 (built after the last test run).
- A park opened from the title screen; a save in a park larger than Bumbly Beach.
- Larger parks. Megaworld Park needs 30 MB of heap on the PC with a 4 MB cache; it will not load.
- A session longer than 10 minutes, and a pack file with the objects of many parks (on the PC three parks
  give 66.4 MB of pack and 3.9 MB of list; the list is read whole at each start).
- An autosave or a save when less than about 5 MB is free: the save takes 4.7 MB beside the park.
- The `RCT_TANMATSU`-only paths of the patches (the list of object sprites that grows by 8,192, the map
  that grows by 8,192 elements) ran on the badge only as far as one park's load goes.
- What happens when the card is full, or when memory runs out in play (an allocation that fails throws).

## What is next

1. Release 0.1.0 is prepared locally ("Release 0.1.0, prepared" below); publishing is the owner's.
   Before it: the badge slot of `host/scripts/NEXT-SLOT.md` (a new player's card, the list made by the
   badge, a RollerCoaster Tycoon 2 park, the release pair).
2. Scrolling, what is left: the palette conversion (10.5 ms of every picture, bound by PSRAM traffic; convert
   only the rectangles that the engine drew, or let the PPA do it); the rest of the engine at `-O2` where
   the area allows (the plugin has 202 KB of room; the area can grow, 7.7 MB of PSRAM is free); a strip
   split in rows for a vertical strip of one or two columns.
3. A park chosen from the scenario list or the load window: restart the engine for it (the load does not
   fit beside a running park; "Sound, the scenario list and a soak").
4. The full data set on the card; a busy park's scrolling (10 pictures a second across the rides).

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

- A mixer in the app, not in the engine plugin, costs the plugin almost nothing: the engine keeps a
  number as its channel "pointer" and calls a dozen C functions of the app. RCT2: effects, six streamed
  music files and Vorbis added 32 bytes to a plugin area that had 200 KB left; the app grew by 49 KB.
  Source: `port/app/rct_mixer.c`, `port/plugin/rct_sound.cpp`, commit `fa387a2`. Badge: yes. Belongs:
  audio.md, with the plugin pattern.
- The task that reads and decodes music from the card must be below the game's painters, and go above
  them only while a ring is short. At priority 6 on the painter's core the set-up of one Vorbis decoder
  held a picture for 0.2 s; at priority 4 the music ran dry in a busy park (6,983 empty blocks in 28
  minutes); with `vTaskPrioritySet` from the codec's callback when a playing file has under a third of
  its ring, none. Source: `port/app/rct_audio.c` (`fill`), runs soak2 and snd8. Badge: yes. Belongs:
  audio.md, "Never read the SD card on the audio task".
- Count the files that can be open at once before the first busy scene: `bsp_storage_mount_advanced()`
  takes `max_files`, a sibling's value of 8 was copied, and six music files beside the engine's gave
  "vfs_fat: open: no free file descriptors" only in a park with four rides in sight. Source:
  `main/main.c` (`MAX_FILES`), run soak2. Badge: yes. Belongs: tanmatsu skill, SD card; port-game
  audio.md.
- A soak must be in a busy scene with the periodic work of the game in it. Ten minutes in an empty park
  passed; 28 minutes in a park with guests found that every autosave failed for lack of memory, that
  file handles ran out and that the music ran dry. Grep the soak's log for the engine's own error lines,
  not only for a crash. Source: run soak2 (`Unable to save park`). Badge: yes. Belongs: SKILL.md, soak.
- A cache that is only a cache must give its memory back for a save or a load, and must take less when
  the heap is in pieces instead of ending the game. Source: `rct_store.cpp` (`rct_store_rest`, the ring's
  size), `patch_engine.py` (S6Exporter). Badge: yes (a save went from failing to 3.1 s). Belongs:
  memory.md.
- A second load in the same run is a different memory test than the first: the heap is in pieces and the
  old state is still there. RCT2 loads a park in 5.5 MB at the start and fails with 9.7 MB free from
  inside a park. Test "open another game" before promising a menu. Source: runs snd3 to snd7. Badge:
  yes. Belongs: choosing.md or memory.md.
- A decoder that writes its first step to a buffer of the worst-case size can often run both steps in
  one pass. RCT2's RLE + repeat chunk needed 2.56 MB between the steps; an iterator that hands out the
  first step's bytes removed it, and the PC's pixel comparison showed the same parks. Source:
  `patch_engine.py` (`RleBytes`), commit `6ba0773`. Badge: yes. Belongs: memory.md.
- stb_vorbis computes its window and transform tables with `sin` and `cos` in double, which is software
  on the P4: `#define sin(x) sinf((float)(x))` (and `cos`) before the implementation is included. Source:
  `port/app/rct_vorbis.c`. Badge: yes (not timed apart). Belongs: audio.md, stb_vorbis.
- The host microphone did not tell the game's sound from the room at volume 20, 35 or 45 %, by level, by
  band or with a 1 kHz tone. A proof by microphone needs a volume that a sleeping house does not allow:
  plan it for the day, and report the digital peak as what it is. Source: runs snd1 to snd3. Badge: yes.
  Belongs: SKILL.md, proof of sound.
- A scripted scroll must take one step for each drawn picture. The engine asked for input more often
  than it drew when nothing changed, 60 steps were gone in 17 ms, and every later number was measured on
  another path. Print the view's place before and after a block. Source: `rct_engine.cpp` (`scrollRun`),
  runs snd1 to snd4. Badge: yes. Belongs: SKILL.md, measuring.
- A test file on the card that the app removes after use must be uploaded for every run: one slot went
  by with no script. Source: run snd6. Badge: yes. Belongs: SKILL.md, badge slots.
- To open another game or level that does not fit beside the running one, restart the app with the
  choice in a file: `esp_restart()` keeps the launcher's choice of app (RTC memory), so the same app
  comes back. Save first, write the choice, stop the sound, restart; try a choice once (rename the "last"
  file while it loads) so a bad file cannot make a restart loop; a file that does not exist makes no
  restart. 24 to 27 s for RCT2. Source: `rct_engine.cpp` (`RctSwitchPark`, `startPark`), `rct_app.c`
  (`rct_host_open_park`). Badge: yes (runs sw, t). Belongs: memory.md, and SKILL.md where it speaks of
  menus that load.
- A test over a restart: carry the time limit in RTC memory, run `script.txt`, `script2.txt`,
  `script3.txt` in turn, keep three log generations. Source: `rct_autotest.c`, `rct_script.c`, `main.c`.
  Badge: yes. Belongs: port kit (autotest), SKILL.md, testing with nobody there.
- When a scroll is slow, count what is drawn besides the strip that came into view. OpenRCT2 paints the
  view again under every see-through window at every step, and its two toolbars are see-through over
  the full width: 13 times the strip's cost. A PC bench that repaints just those rectangles found it;
  the badge's profile of "a scroll" could not tell it from other painting. Source: `rct_scroll_bench.h`
  (mode `bars`), `patch_engine.py` (TopToolbar.cpp). Badge: yes (7.5-8.8 to 9.9-10.8 pictures a second).
  Belongs: speed.md.
- A painter that looks a fixed worst-case distance for tall things can follow the content: the highest
  thing in this map plus room, upstream's value again after any change until the map was walked. Test
  it so that the test can fail (a bound 96 px lower gave 151 wrong pixels). Source:
  `paint/rct_paint_bound.cpp`. Badge: yes (with plain toolbars 10 to 13.6 against 9.9 to 10.8). Belongs:
  speed.md.
- Keep the old path behind a switch for one build and run old and new on the same route in one run. That
  answered "is 7 to 8.6 a loss against the 10 to 13 of yesterday" in four minutes: the old drawing gave
  7.5 to 8.8 in today's build, the earlier number was another route. Source: `q1.txt`, script commands
  `toolbars`, `rows`. Badge: yes. Belongs: SKILL.md, measuring.
- The profile's list "by caller (return address)" shows a small function that is called for every pixel:
  a fifth of the samples returned to one line of `BlitPixel` from `PaletteMap::operator[]`, defined in
  another file (no LTO in a plugin build). Move such an accessor into the header. Source:
  `patch_engine.py` (Drawing.h). Badge: not yet timed (PC: 11 % fewer instructions a picture). Belongs:
  speed.md.
- Test the first start with the whole game on the card, not only with the files of one park: engines
  make lists of all levels at the first start. OpenRCT2 read and deciphered each of 139 parks whole (61
  s); the list needs the first kilobyte. Show a bar for what is left. Source: run q1, `patch_engine.py`
  (SeaDecrypt.cpp), `rct_app.c` (`rct_host_loading`). Badge: 61 s measured; the fix not yet. Belongs:
  sd-card.md.
- One reader task for several music files: an open or a seek on the card blocks it while the other
  rings empty. Fill the playing files first, then do one slow step. Source: `rct_mixer.c`
  (`streams_feed`). Badge: 1,265 empty blocks before; after not yet measured. Belongs: audio.md.
- A log line longer than about 330 characters is cut on the card and the next line joins it. Keep
  heartbeat lines short, two lines if need be. Source: `q1-log.txt`, `rct_app.c`. Badge: yes. Belongs:
  port kit (sdlog) or SKILL.md, logs.
- Files cannot be deleted over badgelink, so make every switch on the card work by content: `0` in a
  test file turns it off, an empty `data.txt` is the default, one junk byte in an index file makes the
  engine build it again. Source: `rct_engine.cpp` (hog.txt), `rct_app.c`. Badge: yes. Belongs: SKILL.md,
  badge slots.
- `badge_listen` hung for 30 minutes inside a 10 minute slot (the tool's own timeout), and the claim ran
  out under it. Source: this session, 12:5x. Badge: yes. Belongs: the tanmatsu MCP tools' notes.
- Read a sound log for requests, not only for what plays: "56 files asked for in 2 s, 52 refused" was an
  engine loop (a position past the file's end, reported back before the file was open), not a lack of
  places. A stream that is not open yet must report a position that the engine can live with. Source:
  `patch_engine.py` (RideAudio.cpp), run r. Badge: the count yes, the fix not yet. Belongs: audio.md.
- A list of files for a card copy must be checked against what a park outside the test set needs. The
  card had the game's files in full and the engine's own object folder still pruned for one park; the
  scenario list showed 139 parks and only two could open. Open a park that was never opened before, in
  every slot that follows a data change. Source: run y, `y-log.txt`. Badge: yes. Belongs: SKILL.md,
  game data.
- An engine's first-start index can be far out of reach on the badge and trivial on the PC: 2,144
  objects took 17 minutes and then an allocation of 13.6 MB failed; the PC made the same file in 0.07 s.
  Make it on the PC at the badge's paths (`bwrap --dir /sd/... --ro-bind`), with the same scan rules,
  and compare the file's head with one the badge wrote. Source: `host/scripts/bwrap-cmd.txt`,
  `rct_port.h` (`gRctLightScan`). Badge: yes (accepted, a new park opened). Belongs: sd-card.md.
- The stall detector must count a long job's own progress: a 17 minute list with no picture was ended
  every 240 s, a start loop. Source: `rct_app.c` (`rct_host_loading`), `z-log.txt`. Badge: yes. Belongs:
  port kit (tpk_crashlog), SKILL.md.
- When the console is silent after a run, the launcher may be running: `badge_recover` says "another
  app runs" and `badgelink_mode` then works. Source: this slot, twice. Badge: yes. Belongs: the tanmatsu
  MCP tools' notes.
- Split slow card work from the task that must keep a ring full: opening a Vorbis file took 0.9 to 2.9 s
  (seventy small reads all over the file), a WAV file 37 ms. A second low-priority task for opening,
  seeking and effect loads took the empty blocks from 76 to 0. Source: `rct_mixer.c`
  (`rct_mix_feed_slow`), run n1. Badge: yes. Belongs: audio.md.
- An engine that makes an index of its data files may load each file in full for it (sprites, sounds)
  when it has a picture, and not in its headless PC tool. OpenRCT2's `objects.idx`: the PC tool
  `scan-objects` takes 0.3 s; the same job with graphics on reads every object's sprites (200 MB written
  to the sprite cache, 17 minutes on the badge, then out of memory). Check what the index job loads with
  the game's "no graphics" flag off, on the PC, before the first start with all the data. Source:
  NOTES.md "The list of objects, solved"; `patch_engine.py` (`gRctIndexing`). Badge: no (the fault was
  on the badge; the fix ran on the PC only). Belongs: port-game, the scout's checks of a first start
  with the whole game on the card.
- A failed allocation's size names its owner: 13,631,488 = 13 * 2^20 is one buffer that doubles, and the
  free-memory lines of the log gave its rate (3.7 MB gone at 450 s = the step before, so 4.5 KB an
  object). That pointed at a list that waits for a "sync" nobody calls, before any debugger ran. A
  buffer that waits for a flush needs a limit of its own. Source: `rct_store.cpp` (`kListPendingMost`).
  Badge: no. Belongs: port-game, debugging memory faults from the log.
- "The breakpoint never hit" proves nothing until the debugger printed "Breakpoint 1 at ...": a batch
  gdb that sets `break __libc_malloc` before `run` on a dynamic program answers "not defined" and goes
  on. Read the first lines of the output. Source: this session. Badge: no. Belongs: port-game or
  tanmatsu, PC debugging notes.
- Data that an engine needs beside the game's files, and that is free, can come with the app as an
  asset: one `.tgz` in the store entry, unpacked by the app on first start, with a `version.txt` as the
  last file so that the app unpacks once and again after a cut. An index of that data can be made in CI
  by the PC build of the same engine, when its validity check uses paths: make it at the badge's paths
  (bubblewrap locally; `sudo mkdir /sd/rct` in CI). Zero struct padding and the gzip time for the same
  bytes each time. Source: `tools/make-openrct2-data.py`, `rct_app.c` (`prepare_files`). Badge: no.
  Belongs: tanmatsu (app repository assets) and port-game (first start).
- Test a CI job's steps in the runner's image before the repository exists (`docker run
  mirror.gcr.io/library/ubuntu:24.04` with the checkout mounted). Here it found that the index held the
  container's paths: the engine calls `realpath`, so a link at the badge's path is not the badge's path.
  A made file that must hold certain paths gets a check for them in the tool that makes it. Source:
  `tools/make-openrct2-data.py` (the count of `/sd/rct/openrct2/object/` in the list). Badge: no.
  Belongs: tanmatsu, releasing (CI), and port-game, PC-made indexes.
- A stall detector that ends an app after N seconds without progress must get progress from every
  long job that draws no picture, and the first load of real data is such a job: a park's first load
  wrote sprites to a cache for 200 s (one edition) and over 240 s (the other), and the detector ended
  the second. Find these jobs by timing each phase of a first start on the badge with an empty cache,
  not with the cache of earlier tests; give each a progress call and a bar. Source: NOTES.md "The slot
  of a new player's card", run C; `patch_engine.py` (`ObjectManager.cpp`, `rct_host_loading`). Badge:
  yes for the fault, no for the fix. Belongs: port-game, the stall detector and first-start checks.
- Test a first start as a new player has it without a card reader: a debug-only hook that renames the
  made folders and caches (`*.wasN`), and a second hook that renames them back, built before the first
  is used. Badgelink has no delete or rename. Source: `rct_app.c` (`test_fresh_card`,
  `test_restore_card`). Badge: yes (`fresh.txt` ran; `restore.txt` did not need to). Belongs: tanmatsu
  or port-game, testing on a shared badge.
- Volume 0 must be silence for a test beside a sleeping person: zeros to the codec and the amplifier
  off, set from a file before the first start, and a log line that says so. `tpk_audio_start` switches
  the amplifier on whatever the volume. Source: `rct_audio.c`, commit `9c7e062`. Badge: yes (the log
  line; nobody listened). Belongs: port kit (tpk_audio: amplifier off at volume 0) and tanmatsu, audio.
- An error from a lower layer in a log can be memory running out: "Bad image table" came from a
  `catch (const std::exception&)` around an allocation. Before a file is called bad, read what the
  `try` covers and check the same file on the PC. Source: `ImageTable.cpp` (`ImageTable::Read`). Badge:
  yes. Belongs: port-game, reading engine logs.
- A build command that the harness moved to the background is still running after a hand-back and a
  new message. Look for it (`ps -C ninja`) before starting the build again: two `ninja` ran in one
  build folder here for 5 minutes, on two cores, until one was stopped with SIGINT (ninja then removes
  the output it was writing). Source: this session, 2026-12-27. Badge: no. Belongs: port-game, the
  rules for a shared machine.
- A vector that grows in one block needs its old and its new size at once, and the new size in one
  piece: with 1.9 MB free in pieces a request for 1.6 MB failed. For a table that only grows and is
  read by index, use pieces of a fixed size that never move. Find such a request on the PC: gdb,
  `break malloc if $rdi >= 700000`, `bt`; sizes differ by the pointer width, the call site does not.
  Source: NOTES.md "Part 1 of the evening round"; `patch_engine.py` (`ImageListElements`). Badge: yes
  for the fault, no for the fix. Belongs: port-game, memory on the badge.
- The PC test folder must hold exactly what the README tells a player to copy, made by a script from
  the README's list, with a new user folder. A folder with the whole game hides a forgotten file (it
  stopped Grim Fandango on the owner's card), and the same check finds wrong counts. Source:
  `tools/host/readme-files-test.sh`. Badge: no. Belongs: port-game, before a release.
- Before cutting memory, make a table of every level or park from a headless PC load under an
  `LD_PRELOAD` that counts the bytes allocated at the same time, with two limits from the levels
  that were tried on the badge (the largest that fitted, the smallest that did not) and "unknown"
  between them. It took 6 minutes for 196 parks and showed that 13 of 139 fitted, where six tries on
  the badge had said "half". `heaptrack` on one park then names the call sites at the peak. Source:
  `tools/host/park-memory.sh`, `heap-peak.c`; NOTES.md "Memory: more parks should fit". Badge: no (the
  limits are from the badge). Belongs: port-game, memory.
- Look for the same data held two or three times before looking for a smaller format: here each
  sprite had a record in its object, one in the engine's list and one in the sprite store, and the
  largest object file was in memory as stored and as decoded. Source: the same section. Badge: no.
  Belongs: port-game, memory.
- A test that makes and removes its own folder of links must not run while another test reads that
  folder: `readme-files-test.sh` made 47 of 196 park loads fail in the table that ran beside it.
  Source: this session. Badge: no. Belongs: port-game, PC tests.
- Force a new code path on the PC for every input with an environment variable (here: every object
  through the file and window, every chunk through the pieces) and compare the output to the byte
  (the sprite pack's hash), not only the pictures. Source: `RCT_OBJECT_FILE_FROM`,
  `RCT_RLE_PIECES_FROM` in `patch_engine.py`. Badge: no. Belongs: port-game, PC tests.
- The app must not rename or delete an asset that the app repository installed: keep the archive and
  decide by a version file in the unpacked folder. Source: `rct_app.c`. Badge: no (not checked what the
  launcher does with a renamed asset). Belongs: tanmatsu, app repository.

- **Upstream may mark every window see-through, and then a scroll paints the view under each of them.**
  OpenRCT2's `ColourSchemeUpdate()` sets `WF_TRANSPARENT` on every themed window ("no side effects" on a
  PC). On the badge one open window made a scroll three times slower, and the flag undid an earlier
  cure for the toolbars without a visible sign. After a cure that sets a flag, log the flag from the
  running game. Source: `patch_engine.py` (Theme.cpp), NOTES "A scroll with a window open". Badge: yes
  (9-12 to 30 pictures a second). Belongs: performance.md, engines with a window system over a view.
- **Count before a second theory.** A change from reading the source gained nothing; a debug plugin
  that logged paints and ms per window class, the painted rectangles and the window flags found the
  cause in one 50 s run. Cheap counters per scroll in the script's log line beat a profiler here.
  Source: this session, runs w2 and w3 (`host/scripts`). Badge: yes. Belongs: SKILL.md, measuring.
- **Measure a scroll in the state a player has: a window open.** Every scenario opens its objective
  window; saved games and scripts that click it shut gave 28 to 33 and hid the slow case for two days.
  Source: `host/badge/r/soak-log2.txt` against `snd1-log.txt`. Badge: yes. Belongs: measuring.md.
- **A shot taken by the app while the engine paints can show half-painted columns.** Wait after a
  scroll before a shot that is compared. Source: runs w3 (2,927 pixels differ) and w4 (44). Badge: yes.
  Belongs: testing by script.

## Open questions for the owner

- OpenRCT2's objects now come with the app (CC BY 4.0 by the repository's licence file). 30 of them
  hold pictures (the panda DLC, RollerCoaster Tycoon 1's textures and some more, 1.1 MB). OpenRCT2
  ships them in every release under that licence, and the archive does the same with a notice. Is that
  what you want?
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
- Sound: done. The volume was left at 15 % for the night; the volume keys change it and it is kept. Is
  the mix right by ear (music against effects, the crowd)? Nobody heard it.
- `start.txt` on the badge names Bumbly Beach now (rides, guests, music). Forest Frontiers is one line
  away. Should "New Game" in the menu restart the engine for the chosen park (the next step), or is
  `start.txt` enough for a first release?
- A park larger than Forest Frontiers may not fit (7.9 MB is free with this one; Megaworld Park needs
  about 13 MB more on the PC). Is "the small and middle parks" enough?
- The name in the launcher is "RollerCoaster Tycoon 2", the slug `com.annejan.rct`. The data is RCT
  Classic's. Is that the name you want?
- `gamedata/` (1.1 GB), `host/` (0.5 GB) and `upstream/` (the `develop` clone of the first scout) are
  git-ignored and kept so the numbers can be repeated. The trees of the first scout's builds are deleted.
