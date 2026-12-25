# RollerCoaster Tycoon 2 for the Tanmatsu

[OpenRCT2](https://github.com/OpenRCT2/OpenRCT2) 0.3.5.1, the last release that has RollerCoaster Tycoon 2's
own limits, for the [Tanmatsu](https://tanmatsu.cloud) badge (ESP32-P4, 32 MB PSRAM, 800x480). A port in
progress: SCOUT.md has the measurements that decided it, NOTES.md the state and what is not verified.

You need your own copy of RollerCoaster Tycoon 2 or RollerCoaster Tycoon Classic. No game files are in this
repository.

## How it fits

OpenRCT2 on a PC uses 54 MB of heap with the smallest park and has 5.6 MB of code. The badge has 32 MB for
everything and room for 3.2 MB of app. So:

- **The engine is a plugin.** The app in flash is small: ESP-IDF, the C and C++ libraries, the picture, the
  input and a loader. The engine is one file on the SD card, `rct.plg`, linked to run at a fixed address in
  PSRAM against the app's own functions (`components/openrct2/plugin`). `rct.plg` belongs to one build of
  the app: the two are copied together.
- **Sprite pixels stay on the card.** Only the index of the 29,357 sprites of `g1.dat` and of the park's
  objects is in memory; pixels are read into a cache of 2 MB when a sprite is drawn
  (`components/openrct2/port/overlay/src/openrct2/drawing/rct_store.h`).
- **Upstream is unchanged.** `components/openrct2/OpenRCT2` is a git submodule at the release tag;
  `patch_engine.py` makes the tree that is compiled, from the submodule, `port/overlay` and a list of edits.

## Build

```
git submodule update --init
make build DEVICE=tanmatsu          # build/tanmatsu/application.bin and build/tanmatsu/rct.plg
```

The app goes to the badge over badgelink (`make install DEVICE=tanmatsu`), never over a serial port.
`rct.plg` goes to `/sd/rct/rct.plg`.

The PC build of the same patched engine, for tests and measurements: `tools/host/build.sh`.

## Game data on the card

```
/sd/rct/rct.plg                  the engine, from the same build as the app
/sd/rct/Data/g1.dat              RollerCoaster Tycoon 2
/sd/rct/ObjData/*.DAT
/sd/rct/Scenarios/*.SC6
/sd/rct/openrct2/                OpenRCT2's own data: g2.dat, language/, object/
/sd/rct/start.txt                optional: the park to open, one path
```

RollerCoaster Tycoon Classic keeps all of this in one `Assets` folder (`.pob` objects, `.sea` parks):
copy `g1.dat` to `Data`, the `.pob` files to `ObjData` and the `.sea` files to `Scenarios`.
`tools/make-data.py` packs only the files that one park needs (17 MB of archives in place of 357 MB) as
`rct-1.tgz`, `rct-2.tgz`; the app unpacks every `*.tgz` in `/sd/rct` at its next start.

## Keys

A USB mouse is the pointer. Without one: Fn with the arrows moves the pointer, and the three keys below the
space bar are the left, middle and right mouse button. Fn with F1 to F6 is F7 to F12. The power button ends
the game; a second press leaves at once.

## Licence

GPL-3.0, as OpenRCT2. The port's own files say so in their first lines.
