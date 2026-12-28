# Changes

## 0.1.1 (2026-12-28)

- The middle space key is the left mouse button too, as the left space key is. It was the middle mouse
  button, which the game does not use. The right space key is still the right mouse button.

## 0.1.0 (2026-12-26)

The first release.

- RollerCoaster Tycoon 2 on OpenRCT2 0.3.5.1 with its software picture at the panel's 800x480. The engine
  is a file on the SD card (`rct.plg`) that the app loads into PSRAM; sprite pixels stay on the card.
- A park (RollerCoaster Tycoon Classic's data) loads in 20 to 30 seconds and runs at the game's full
  speed. Forest Frontiers: 36 pictures a second with a still view and 23 to 31 while the view scrolls
  (two cores paint). Bumbly Beach with 250 guests and four rides with music: 10 to 14 across the rides.
- Memory for larger parks: an object's sprite table is not kept twice, tables that grow are in pieces,
  a large object is decoded from the card in pieces, and the sprite cache is small while a park loads.
  On a PC 101 of the 139 parks of RollerCoaster Tycoon Classic should fit (`PARKS.md`). On the badge
  three parks that did not fit before are on the panel: Evergreen Gardens, Crazy Craters, and Crazy
  Castle from RollerCoaster Tycoon 2's files.
- One park is in memory at a time. "New Game" and "Load Game", from a park or from the title screen,
  save the park you leave as an autosave and start the app again with your choice (about 25 seconds).
  The app opens the park that was open last; the first time it shows the title screen.
- Windows and toolbars are not see-through, and the picture moves under an open window in a scroll:
  27 to 30 pictures a second in Forest Frontiers with a window open (9 to 12 before), 36 with none.
  `seethrough.txt` on the card gives the original's see-through windows and toolbars.
- Sound effects, ride music, the crowd and the title music, from RollerCoaster Tycoon Classic's `.ogg`
  files or the `css*.dat` files of RollerCoaster Tycoon 1 and 2. The volume keys set the volume. The
  game plays without the music files and says so once.
- The badge's keyboard and a USB mouse.
- Parks are saved in `/rct/user/save` on the SD card.
- A second edition of the game can be in a folder of its own on the card (`data.txt`).
- OpenRCT2's own data (its sprites, texts and objects) comes with the app as `rct-openrct2.tgz`, with
  a list of the objects made on a PC: the player copies only the original game's files.
- The first screen names the game files that are missing and where they come from.

Known limits:

- No person has heard the sound yet; the test was the mixer's output in the log.
- Bumbly Beach is the largest park that was run. A larger park may not fit in the memory, or may not
  save; a park that does not fit gives "Not enough memory for this park" on the title screen.
- RollerCoaster Tycoon 2's own files were checked on a PC, not on the badge.
- A busy park scrolls at 10 to 14 pictures a second across its rides.
- An autosave pauses the game for 3 seconds.
- The first start unpacks OpenRCT2's data (5 minutes) and makes the lists of track designs and parks
  (2 minutes), and the first start of a park writes its sprites to a cache (3 minutes and more): once.
