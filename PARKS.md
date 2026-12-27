# Which parks should fit

A prediction from a PC, not a test on the badge: `tools/host/park-memory.sh` loads each park with the
patched engine and counts the most memory that is in use at the same time (64-bit sizes, so only the
order of the parks counts). The two limits come from six parks that were tried on the badge on
2026-12-27, before the memory work of that day: Dynamite Dunes, the largest that fitted, and Evergreen
Gardens, the smallest that did not. "fits" is at or under the first, "no" at or over the second,
"unknown" between them. A park grows while you play, and a save needs memory too.

Tried on the badge after that work (2026-12-27, evening): Evergreen Gardens (17.31 here, 4.7 MB of
PSRAM free at the lowest), Crazy Castle from RollerCoaster Tycoon 2's files (17.41, 4.8 MB) and Crazy
Craters (21.30, an "unknown": it fits, with 1.65 MB free at the lowest). So the parks marked
"unknown" under 21.30 probably fit too: 28 of the 35 of RollerCoaster Tycoon Classic. The table below
keeps the limits of before, and no other large park was tried.

| edition | fits | unknown | no |
|---|---|---|---|
| RollerCoaster Tycoon Classic (139 parks) | 101 | 35 | 3 |
| RollerCoaster Tycoon 2 (57 parks) | 55 | 2 | 0 |

Peak on the PC in MB, smallest first.

```
classic   15.78 fits                                    asia - maharaja palace.sea
classic   15.99 fits                                    forest frontiers.sea
classic   16.16 fits                                    fungus woods.sea
classic   16.16 fits                                    asia - japanese coastal reclaim.sea
classic   16.28 fits                                    leafy lake.sea
classic   16.29 fits                                    antarctic - ecological salvage.sea
classic   16.46 fits                                    bumbly beach.sea
classic   16.48 fits                                    dynamite dunes.sea
classic   16.59 fits                                    dark age - castle.sea
classic   16.62 fits                                    diamond heights.sea
classic   16.67 fits                                    rock 'n' roll - flower power.sea
classic   16.68 fits                                    panda world.sea
classic   16.72 fits                                    barony bridge.sea
classic   16.80 fits                                    electric fields.sea
classic   16.81 fits                                    trinity islands.sea
classic   16.84 fits                                    whispering cliffs.sea
classic   16.87 fits                                    haunted harbour.sea
classic   16.98 fits                                    paradise pier.sea
classic   17.09 fits                                    gentle glen.sea
classic   17.17 fits                                    canary mines.sea
classic   17.21 fits                                    pacific pyramids.sea
classic   17.28 fits                                    australasia - fun at the beach.sea
classic   17.31 fits                                    evergreen gardens.sea
classic   17.32 fits                                    australasia - ayers rock.sea
classic   17.38 fits                                    africa - victoria falls.sea
classic   17.41 fits                                    jolly jungle.sea
classic   17.43 fits                                    millennium mines.sea
classic   17.44 fits                                    three monkeys park.sea
classic   17.46 fits                                    mystic mountain.sea
classic   17.47 fits                                    katie's dreamland.sea
classic   17.52 fits                                    pokey park.sea
classic   17.52 fits                                    n america - extreme hawaiian island.sea
classic   17.52 fits                                    white water park.sea
classic   17.55 fits                                    prehistoric - after the asteroid.sea
classic   17.61 fits                                    mythological - cradle of civilization.sea
classic   17.62 fits                                    rainbow valley.sea
classic   17.63 fits                                    prehistoric - stone age.sea
classic   17.67 fits                                    karts & coasters.sea
classic   17.68 fits                                    dark age - robin hood.sea
classic   17.69 fits                                    north america - grand canyon.sea
classic   17.71 fits                                    asia - great wall of china tourism enhancement.sea
classic   17.74 fits                                    rock 'n' roll - rock 'n' roll.sea
classic   17.85 fits                                    mel's world.sea
classic   17.87 fits                                    prehistoric - jurassic safari.sea
classic   17.97 fits                                    factory capers.sea
classic   17.99 fits                                    crumbly woods.sea
classic   18.03 fits                                    lucky lake.sea
classic   18.05 fits                                    africa - african diamond mine.sea
classic   18.08 fits                                    amity airfield.sea
classic   18.11 fits                                    crazy castle.sea
classic   18.13 fits                                    lightning peaks.sea
classic   18.15 fits                                    botany breakers.sea
classic   18.18 fits                                    build your own six flags holland.sea
classic   18.19 fits                                    fun fortress.sea
classic   18.20 fits                                    future - future world.sea
classic   18.22 fits                                    ivory towers.sea
classic   18.27 fits                                    future - first encounters.sea
classic   18.39 fits                                    future world.sea
classic   18.43 fits                                    thunder rock.sea
classic   18.48 fits                                    bumbly bazaar.sea
classic   18.49 fits                                    funtopia.sea
classic   18.54 fits                                    dusty greens.sea
classic   18.60 fits                                    six flags holland.sea
classic   18.67 fits                                    rainbow summit.sea
classic   18.70 fits                                    north america - rollercoaster heaven.sea
classic   18.77 fits                                    extreme heights.sea
classic   18.84 fits                                    africa - oasis.sea
classic   18.86 fits                                    roaring twenties - schneider cup.sea
classic   18.87 fits                                    alpine adventures.sea
classic   18.89 fits                                    mythological - animatronic film set.sea
classic   18.92 fits                                    roaring twenties - skyscrapers.sea
classic   18.97 fits                                    gravity gardens.sea
classic   19.07 fits                                    build your own six flags over texas.sea
classic   19.07 fits                                    build your own six flags belgium.sea
classic   19.07 fits                                    build your own six flags great adventure.sea
classic   19.17 fits                                    europe - renovation.sea
classic   19.21 fits                                    build your own six flags park.sea
classic   19.23 fits                                    ghost town.sea
classic   19.25 fits                                    tiny towers.sea
classic   19.40 fits                                    infernal views.sea
classic   19.53 fits                                    volcania.sea
classic   19.58 fits                                    south america - rio carnival.sea
classic   19.58 fits                                    hydro hills.sea
classic   19.59 fits                                    dusty desert.sea
classic   19.59 fits                                    europe - european cultural festival.sea
classic   19.61 fits                                    six flags belgium.sea
classic   19.66 fits                                    six flags over texas.sea
classic   19.69 fits                                    coaster canyon.sea
classic   19.70 fits                                    giggle downs.sea
classic   19.71 fits                                    six flags great adventure.sea
classic   19.72 fits                                    dragon's cove.sea
classic   19.72 fits                                    grand glacier.sea
classic   19.76 fits                                    roman village.sea
classic   19.79 fits                                    fiasco forest.sea
classic   19.83 fits                                    micro park.sea
classic   19.83 fits                                    fruit farm.sea
classic   19.85 fits                                    iceberg islands.sea
classic   19.88 fits                                    sprightly park.sea
classic   19.89 fits                                    woodworm park.sea
classic   19.94 fits                                    butterfly dam.sea
classic   19.94 fits                                    build your own six flags magic mountain.sea
classic   20.01 unknown  total                          pickle park.sea
classic   20.02 unknown  total                          harmonic hills.sea
classic   20.09 unknown  total                          magic quarters.sea
classic   20.12 unknown  total                          rotting heights.sea
classic   20.13 unknown  total                          good knight park.sea
classic   20.14 unknown  total                          sunny swamps.sea
classic   20.19 unknown  total                          geoffrey gardens.sea
classic   20.19 unknown  total                          venus ponds.sea
classic   20.21 unknown  total                          urban park.sea
classic   20.27 unknown  total                          arid heights.sea
classic   20.35 unknown  total                          thunderstorm park.sea
classic   20.37 unknown  total                          vertigo views.sea
classic   20.44 unknown  total                          wacky warren.sea
classic   20.48 unknown  total                          paradise pier 2.sea
classic   20.55 unknown  total                          south america - rain forest plateau.sea
classic   20.70 unknown  total                          crater lake.sea
classic   20.80 unknown  total                          icarus park.sea
classic   20.87 unknown  total                          thunder rocks.sea
classic   20.95 unknown  total                          six flags magic mountain.sea
classic   20.96 unknown  total                          roaring twenties - prison island.sea
classic   21.05 unknown  total                          swamp cove.sea
classic   21.09 unknown  total                          utopia park.sea
classic   21.14 unknown  total                          mineral park.sea
classic   21.19 unknown  total                          terror town.sea
classic   21.29 unknown  total                          pleasure island.sea
classic   21.30 unknown  total                          crazy craters.sea
classic   21.40 unknown  total                          razor rocks.sea
classic   21.42 unknown  total                          nevermore park.sea
classic   21.51 unknown  total                          southern sands.sea
classic   21.55 unknown  total                          frightmare hills.sea
classic   21.70 unknown  total                          pacifica.sea
classic   21.75 unknown  total                          octagon park.sea
classic   21.76 unknown  total                          icicle worlds.sea
classic   21.92 unknown  total                          south america - inca lost city.sea
classic   22.11 unknown  total                          coaster crazy.sea
classic   22.18 no       total                          adrenaline heights.sea
classic   22.44 no       total                          megaworld park.sea
classic   26.15 no       total                          tycoon park.sea
rct2      15.11 fits                                    Asia - Maharaja Palace.SC6
rct2      15.13 fits                                    Asia - Japanese Coastal Reclaim.SC6
rct2      15.41 fits                                    Fungus Woods.SC6
rct2      15.69 fits                                    Antarctic - Ecological Salvage.SC6
rct2      15.85 fits                                    Rock 'n' Roll - Flower Power.SC6
rct2      15.86 fits                                    Dark Age - Castle.SC6
rct2      16.19 fits                                    Electric Fields.SC6
rct2      16.43 fits                                    Australasia - Ayers Rock.SC6
rct2      16.52 fits                                    Australasia - Fun at the Beach.SC6
rct2      16.64 fits                                    Dark Age - Robin Hood.SC6
rct2      16.68 fits                                    Africa - Victoria Falls.SC6
rct2      16.71 fits                                    N America - Extreme Hawaiian Island.SC6
rct2      16.83 fits                                    Asia - Great Wall of China Tourism Enhancement.SC6
rct2      16.91 fits                                    Rock 'n' Roll - Rock 'n' Roll.SC6
rct2      16.92 fits                                    Prehistoric - After the Asteroid.SC6
rct2      16.95 fits                                    Mythological - Cradle of Civilization.SC6
rct2      16.98 fits                                    North America - Grand Canyon.SC6
rct2      16.99 fits                                    Prehistoric - Stone Age.SC6
rct2      17.15 fits                                    Prehistoric - Jurassic Safari.SC6
rct2      17.22 fits                                    Lucky Lake.SC6
rct2      17.34 fits                                    Factory Capers.SC6
rct2      17.38 fits                                    Africa - African Diamond Mine.SC6
rct2      17.41 fits                                    Crazy Castle.SC6
rct2      17.45 fits                                    Build your own Six Flags Holland.SC6
rct2      17.49 fits                                    Six Flags Holland.SC6
rct2      17.52 fits                                    Botany Breakers.SC6
rct2      17.54 fits                                    Amity Airfield.SC6
rct2      17.55 fits                                    Future - Future World.SC6
rct2      17.59 fits                                    Future - First Encounters.SC6
rct2      17.76 fits                                    Mythological - Animatronic Film Set.SC6
rct2      17.85 fits                                    North America - Rollercoaster Heaven.SC6
rct2      17.85 fits                                    Rainbow Summit.SC6
rct2      17.90 fits                                    Bumbly Bazaar.SC6
rct2      17.93 fits                                    Dusty Greens.SC6
rct2      18.07 fits                                    Africa - Oasis.SC6
rct2      18.09 fits                                    Extreme Heights.SC6
rct2      18.14 fits                                    Gravity Gardens.SC6
rct2      18.18 fits                                    Build your own Six Flags Great Adventure.SC6
rct2      18.21 fits                                    Roaring Twenties - Skyscrapers.SC6
rct2      18.23 fits                                    Roaring Twenties - Schneider Cup.SC6
rct2      18.25 fits                                    Build your own Six Flags over Texas.SC6
rct2      18.26 fits                                    Six Flags Great Adventure.SC6
rct2      18.26 fits                                    Alpine Adventures.SC6
rct2      18.33 fits                                    Europe - Renovation.SC6
rct2      18.34 fits                                    Six Flags over Texas.SC6
rct2      18.40 fits                                    Build your own Six Flags Belgium.SC6
rct2      18.46 fits                                    Six Flags Belgium.SC6
rct2      18.61 fits                                    South America - Rio Carnival.SC6
rct2      18.64 fits                                    Build your own Six Flags Park.SC6
rct2      18.65 fits                                    Ghost Town.SC6
rct2      18.67 fits                                    Europe - European Cultural Festival.SC6
rct2      18.78 fits                                    Infernal Views.SC6
rct2      19.02 fits                                    Build your own Six Flags Magic Mountain.SC6
rct2      19.14 fits                                    Six Flags Magic Mountain.SC6
rct2      19.77 fits                                    South America - Rain Forest Plateau.SC6
rct2      20.16 unknown  total                          Roaring Twenties - Prison Island.SC6
rct2      21.23 unknown  total                          South America - Inca Lost City.SC6
```
