# RollerCoaster Tycoon 2 for the Tanmatsu

RollerCoaster Tycoon 2 (Chris Sawyer, 2002) on the [Tanmatsu](https://tanmatsu.cloud) badge (ESP32-P4, 32 MB
PSRAM, 800x480), with [OpenRCT2](https://github.com/OpenRCT2/OpenRCT2) 0.3.5.1: the last release that has the
original game's limits and its park file.

Status of 0.1.0, measured on the badge with the scenarios Forest Frontiers and Bumbly Beach of
RollerCoaster Tycoon Classic:

- A park loads in 20 to 30 seconds and runs at the game's full speed of 40 updates a second, with 36
  pictures a second in a quiet park while the view stands still. The first start takes longer, once,
  and a bar shows it: OpenRCT2's own data is unpacked (5 minutes), then the lists of track designs and
  parks are made (2 minutes). The first start of each park writes its sprites to a cache (3 minutes
  and more). Measured with a park never opened before: on the panel 10.5 minutes after the first
  start.
- While the view scrolls in Forest Frontiers: 36 pictures a second with no window open, 27 to 30 with
  a window open, 15 while a menu is held open. A busy park is slower: 10 to 14 across the rides of
  Bumbly Beach with 250 guests and four rides with music, measured before the change below.
- Windows and the two toolbars are not see-through. The original marks every window see-through, and
  the game then paints the park under each of them again at every step of a scroll (9 to 12 pictures
  a second with one window open). The toolbars have a plain background for the same reason. A file
  `/sd/rct/seethrough.txt` that begins with `y` gives the original's behaviour back.
- Sound effects, ride music, the crowd and the title music, from RollerCoaster Tycoon Classic's `.ogg`
  files or RollerCoaster Tycoon 1 and 2's `css*.dat`. The log shows the mix; **no person has heard it
  yet**.
- A person played it with the keyboard and a USB mouse: built a path and the start of a ride, and left
  cleanly. Test scripts placed a path, saved a park and loaded it again, and ran Bumbly Beach for 28
  minutes with scrolling and music without a fault.
- One park is in memory at a time. When you choose another park ("New Game", "Load Game", from a park
  or from the title screen), the app saves the park you leave as an autosave, starts again and opens
  your choice: that takes about 25 seconds.
- Larger parks on the badge so far: Evergreen Gardens, Crazy Craters, and Crazy Castle from
  RollerCoaster Tycoon 2's own files, each opened and scrolled by a script, not played. `PARKS.md` has a
  prediction for every park.
- A larger park may not fit: Bumbly Beach leaves 6.5 MB of memory free and a save needs 5 MB of it. A
  park that does not fit gives the message "Not enough memory for this park" on the title screen.
  A park with many kinds of rides and scenery is the large one. `PARKS.md` lists which parks should
  fit, from a measurement on a PC. An
  autosave pauses the game for 3 seconds.

## Game data

This repository and the app do not include game data. You need your own copy of RollerCoaster Tycoon 2
(with or without its expansion packs) or RollerCoaster Tycoon Classic. Its files go in the folder `rct`
on the SD card; you copy nothing else:

```
/sd/rct/Data/g1.dat              the game's sprites
/sd/rct/Data/css*.dat, *.ogg     the game's sound: optional, the game is silent without it
/sd/rct/ObjData/                 the game's objects (*.DAT, or *.pob of RollerCoaster Tycoon Classic)
/sd/rct/Scenarios/               the parks (*.SC6, or *.sea of RollerCoaster Tycoon Classic)
/sd/rct/Tracks/                  optional: the ready-made ride designs (*.TD6)
/sd/rct/openrct2/                made by the app: OpenRCT2's own data (g2.dat, language/, object/)
/sd/rct/start.txt                optional: the park to open when no park was open before, one path
/sd/rct/data.txt                 optional: the name of a folder in /sd/rct with a second edition's files
/sd/rct/seethrough.txt           optional: "y" for the original's see-through toolbars (slower scrolling)
/sd/rct/user/                    made by the app: your saved parks, the settings, the sprite cache
```

- **RollerCoaster Tycoon 2** (GOG, Steam or the CD; with or without the two expansions): copy
  `Data/g1.dat` (17 MB), the folder `ObjData` (187 MB with both expansions) and the folder `Scenarios`
  (28 MB) from the game's folder. For sound, copy `Data/css1.dat` (the effects, 5 MB) and the other
  `Data/css*.dat` too (the music: 443 MB of WAV files, so use a card reader). Checked on a PC with the
  GOG Triple Thrill Pack: four parks give the same picture as with RollerCoaster Tycoon Classic's
  files, and the effects and music play. **On the badge one park of this edition has been seen:**
  Crazy Castle (loaded in 45 seconds, scrolled; not played). When a park needs more memory than the
  badge has, the game says "Not enough memory for this park" and shows the title screen.
- **RollerCoaster Tycoon Classic** ([GOG](https://www.gog.com/game/rollercoaster_tycoon_classic) or
  Steam) keeps everything in one folder `Assets` in the game's folder (a GOG installer for Windows
  unpacks on any system with `innoextract`): copy `g1.dat` to `Data`, the 2,207 `.pob` files to
  `ObjData` (183 MB) and the 139 `.sea` files to `Scenarios` (81 MB). Use a card reader: 330 MB with
  the sound takes over an hour over USB. For sound, copy the
  110 `.ogg` files to `Data` (50 MB; the 66 that are not named `css…` are the effects, 1 MB). This is
  the edition that was tested.
- **The ready-made ride designs are optional.** They are the 205 `.TD6` files (1 MB) in the folder
  `Tracks` of RollerCoaster Tycoon 2, or in `Assets` of RollerCoaster Tycoon Classic: copy them to
  `/sd/rct/Tracks`. Without them a park starts and plays, and you build each ride yourself.
- This list is checked: on a PC the engine starts and draws a park of each edition from a folder that
  holds only `Data/g1.dat`, `ObjData` and `Scenarios` (`tools/host/readme-files-test.sh`).
- **OpenRCT2's own data comes with the app.** The engine needs the folder `data` of OpenRCT2 0.3.5.1
  too: its sprites (`g2.dat`), its texts and 2,144 descriptions of the game's objects. They come as one
  file, `rct-openrct2.tgz` (3.5 MB), which the app repository installs with the app; the app unpacks it
  to `/sd/rct/openrct2` at its first start, which takes about 5 minutes (2,175 small files), with a
  bar. It has no file of the game in it: OpenRCT2's data is free (GPL-3.0, and CC BY 4.0 for the
  objects; `openrct2/OBJECTS.txt` on the card names the sources). The archive also has a list of the
  objects, made on a PC with the same engine; without it the engine makes that list itself, which
  takes minutes on the badge. With the card in a card reader anyway, you can skip the 5 minutes: take
  `rct-openrct2.zip` from the [releases](https://github.com/annejan/tanmatsu-rct/releases), unpack it
  on the PC and copy its folder `rct` to the card (it holds `rct/openrct2`). For a build from source, take `rct-openrct2.tgz` from the
  [releases](https://github.com/annejan/tanmatsu-rct/releases) or make it with
  `tools/make-openrct2-data.py`, and copy it to `/sd/rct`.

The app opens the park that was open the last time. The first time it shows the game's title screen:
choose "Start New Game" for the list of parks, or "Continue Saved Game" for a save. A park that does not
load is not tried again: the app shows the title screen the next time.

**Two editions on one card.** RollerCoaster Tycoon 2's files and RollerCoaster Tycoon Classic's do not
mix in one folder (`g1.dat` differs). Put the second edition in a folder of its own with the same three
folders, like `/sd/rct/rct2/Data`, `/sd/rct/rct2/ObjData` and `/sd/rct/rct2/Scenarios`, and write that
folder's name (`rct2`) in `/sd/rct/data.txt`. Its saved parks and its sprite cache go to
`/sd/rct/rct2/user`. An empty `data.txt` gives the files in `/sd/rct` back.

**Without music.** The music files are the largest part and the game plays without them: leave out
`css2.dat` and higher (or Classic's `css*.ogg`). The first time a ride asks for music that is not
there, the game says so once.

`start.txt` is optional. It names the park to open when no park was open before, like
`/sd/rct/Scenarios/name.SC6` or `/sd/rct/user/save/<name>.sv6`.

**One park or everything.** The whole of RollerCoaster Tycoon Classic is 357 MB in 2,708 files. One park
needs a tenth of that. `tools/make-data.py` packs the files that one park needs into archives of 12 MB
(`rct-1.tgz`, `rct-2.tgz`); copy them to `/sd/rct` and the app unpacks them at its next start. Only this
small set and the whole of RollerCoaster Tycoon Classic were tested on the badge.

The first time a park's objects are used, the app writes their sprites to
`/sd/rct/user/sprites.pak`; that start takes minutes, later starts 20 seconds. Delete `sprites.pak` and
`sprites.pak.idx` when you change the game's files.

## Controls

| Key | Does |
|---|---|
| USB mouse | the pointer; left and right button as in the game, the wheel zooms |
| Fn + arrow keys | move the pointer without a mouse |
| left and middle space key | left mouse button |
| right space key | right mouse button |
| arrow keys | scroll the view |
| Fn + F1 to F6 | F7 to F12 |
| the other keys | the game's own shortcuts |
| volume keys | the speaker's volume, kept in `/sd/rct/user/volume.txt` |
| power button | ends the game and goes back to the launcher (the game asks to save a changed park first); a second press leaves at once |

## Building

```
git submodule update --init
make build DEVICE=tanmatsu          # build/tanmatsu/application.bin and build/tanmatsu/rct.plg
make install DEVICE=tanmatsu        # the app, over badgelink (never over a serial port)
```

The engine is a second file, `rct.plg`. It belongs to one build of the app: copy it to
`/sd/rct/rct.plg` each time you install an app you built. An app from the app repository brings its own
in `/sd/apps/com.annejan.rct/rct.plg`; that one is tried first and skipped when it is of another build.

The debug build writes a log (`/sd/rct/rct-log.txt`), a crash record and a profile of the last minute
(`rct-profile.bin`), and runs test scripts (`/sd/rct/script.txt`, see
`components/openrct2/port/app/rct_script.c`). With a file `/sd/rct/fresh.txt` it gives OpenRCT2's data,
the lists and the sprite cache another name (`*.was1`) at its next start, so that the start after it is
a new player's; nothing is deleted. `make build DEVICE=tanmatsu RELEASE=1` leaves those out and
builds in `build/tanmatsu-release`.

The PC build of the same patched engine, for tests and measurements: `tools/host/build.sh`;
`tools/host/compare.sh` and `tools/host/scroll-check.sh` compare its pictures with upstream's.
`tools/make-openrct2-data.py` uses it to make `rct-openrct2.tgz`, and `tools/host/test-unpack.sh` runs
the app's unpacker over that archive.

## How it works

OpenRCT2 on a PC uses 54 MB of heap with the smallest park and has 5.6 MB of code. The badge has 32 MB for
everything and room for 3.2 MB of app. So:

- **The engine is a plugin.** The app in flash is small: ESP-IDF, the C and C++ libraries, the picture, the
  input and a loader. The engine is one file on the SD card, `rct.plg`, linked to run at a fixed address in
  PSRAM against the app's own functions (`components/openrct2/plugin`).
- **Sprite pixels stay on the card.** Only the index of the 29,357 sprites of `g1.dat` and of the park's
  objects is in memory; pixels are read into a cache of 2 MB when a sprite is drawn
  (`components/openrct2/port/overlay/src/openrct2/drawing/rct_store.h`).
- **The sound is mixed in the app.** The engine's mixer is part of its SDL front end, which the port
  does not have. The app has its own (`components/openrct2/port/app/rct_mixer.c`): effects from a cache
  of 2 MB, up to six music files streamed from the card, Ogg Vorbis with stb_vorbis.
- **Two cores paint.** A view is painted in columns; the game's task and a helper on the other core take
  them in turn (`components/openrct2/port/overlay/src/openrct2/core/rct_pair.h`).
- **Upstream is unchanged.** `components/openrct2/OpenRCT2` is a git submodule at the release tag;
  `patch_engine.py` makes the tree that is compiled, from the submodule, `port/overlay` and a list of edits.

SCOUT.md has the measurements that decided the port, NOTES.md the state, the tests and what is not
verified.

## Licence

| Part | Licence |
|---|---|
| OpenRCT2 0.3.5.1 and the files compiled into it (`port/overlay`, `patch_engine.py`) | GPL-3.0-only |
| The app and the tools | GPL-3.0-or-later; some files GPL-2.0-or-later, MIT, Zlib or CC0-1.0 (their first lines say) |
| zlib, the SDL headers | Zlib |
| stb_vorbis | MIT OR Unlicense |
| JSON for Modern C++, `filesystem.hpp` | MIT |
| tanmatsu-port-kit | MIT, BSD-2-Clause, Unlicense OR CC0-1.0 |
| ESP-IDF, the C and C++ libraries, badge-bsp (linked in) | Apache-2.0, BSD licences, ISC, GPL-3.0-or-later with the GCC exception, MIT |

`LICENSE` has the overview with every copyright holder; `tools/reuse-check.sh` checks the files with
[REUSE](https://reuse.software).

RollerCoaster Tycoon is a trademark of Atari Interactive, Inc. This port is not made, endorsed or
supported by Atari, Chris Sawyer or the OpenRCT2 developers.
