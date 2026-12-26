# Changes

## 0.1.0 (2026-12-26)

The first release.

- RollerCoaster Tycoon 2 on OpenRCT2 0.3.5.1 with its software picture at the panel's 800x480. The engine
  is a file on the SD card (`rct.plg`) that the app loads into PSRAM; sprite pixels stay on the card.
- Forest Frontiers (RollerCoaster Tycoon Classic's data) loads in 20 seconds and runs at the game's full
  speed, 36 pictures a second with a still view and 20 to 30 while the view scrolls (two cores paint).
- The badge's keyboard and a USB mouse.
- Parks are saved in `/rct/user/save` on the SD card.

Known limits:

- No sound.
- The app opens one park: the one that `start.txt` names, or the first in `Scenarios`. The title screen,
  the scenario list and the windows to load and save by hand were not tested.
- Only Forest Frontiers was played, with the files that this one park needs. A larger park may not fit in
  the memory.
- An autosave pauses the game for 3 seconds.
- The first start with new game files takes about 3 minutes.
