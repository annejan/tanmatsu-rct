# Changes

## 0.1.0 (2026-12-26)

The first release.

- RollerCoaster Tycoon 2 on OpenRCT2 0.3.5.1 with its software picture at the panel's 800x480. The engine
  is a file on the SD card (`rct.plg`) that the app loads into PSRAM; sprite pixels stay on the card.
- A park (RollerCoaster Tycoon Classic's data) loads in 20 to 30 seconds and runs at the game's full
  speed. Forest Frontiers: 36 pictures a second with a still view and 23 to 31 while the view scrolls
  (two cores paint). Bumbly Beach with 250 guests and four rides: 10 to 28 while it scrolls.
- Sound effects, ride music, the crowd and the title music, from RollerCoaster Tycoon Classic's `.ogg`
  files or the `css*.dat` files of RollerCoaster Tycoon 1 and 2. The volume keys set the volume.
- The badge's keyboard and a USB mouse.
- Parks are saved in `/rct/user/save` on the SD card.

Known limits:

- No person has heard the sound yet; the test was the mixer's output in the log.
- The app opens one park: the one that `start.txt` names, or the first in `Scenarios`. The game's "New
  Game" and "Load Game" windows open, but a second park does not fit in the memory beside the first:
  the game then shows its title screen.
- Forest Frontiers and Bumbly Beach were run, with the files that these two parks need. A larger park
  may not fit in the memory, or may not save.
- A busy park scrolls at 10 pictures a second across its rides.
- An autosave pauses the game for 3 seconds.
- The first start with new game files takes about 3 minutes.
