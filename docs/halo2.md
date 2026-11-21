# Halo 2 (early)

An early look at Halo 2's multiplayer maps on this engine, played as a mode
beside Vanilla Halo, the packs, Stubbs the Zombie and SPV3. It is off unless
you pick it, and nothing in Halo changes with it off.

It comes from Project Ark, which plays the Halo 2 and Halo 3 maps of Halo:
The Master Chief Collection on the Halo CE engine. None of Halo 2's files
ship: bring your own copy of MCC.

## Playing it

1. Have Halo 2 in MCC on Steam, or copy MCC's
   `halo2/h2_maps_win64_dx11` folder beside `maps` and name it
   `maps_halo2`. The game reads the files where they are and never copies or
   changes them. It needs `shared.map`, `textures.dat` and the sound banks
   beside the maps.
2. In the setup screen, **Play** lists **HALO 2 (EARLY)** once the files are
   found. `--mode halo2` and `launcher.default_mode = "halo2"` start it too,
   as they start the packs.
3. Halo 2's own menus open: its title, main menu (Campaign, Split Screen,
   Settings...), campaign options and difficulty, split screen's game type
   and map select and its pregame lobby, and its pause menu in a game - all
   read from your own `mainmenu.map`, its scene flown through by its own
   scripts. This engine's menus are only the setup screen you picked Halo 2
   in. Live and Network games join nothing: Halo 2 mode plays offline.
4. Each level is made in memory from your MCC map as it loads (about a
   second for a multiplayer map), and nothing is written: no level file, no
   cache. The kit of Halo 1 effects and sounds a level uses is made from
   your own `bloodgulch.map` once a run, in memory too.

## What works

- The 32-bit Linux build only, for now (the 64-bit builds leave it out).
- Zanzibar, Ascension, Coagulation and the other multiplayer maps with
  vehicles play: the level at its lightmaps' full light, its scenery,
  weapons, items and vehicles by Halo 2's rules, its bitmaps read from your
  `textures.dat`, with Halo 2's own HUD.
- Beaver Creek, Midship and Lockout (the maps with no vehicles) are refused
  for now: their tags come out of the level maker damaged, and the game says
  so instead of loading them.
- Campaign levels load (Cairo Station) when the 32-bit game has the memory
  for their make; they play without their AI and scripts.
- Offline and split screen only. Halo 2 mode joins no online games and hosts
  none for other machines: a join is refused with a message.

## What doesn't yet

Halo 2's object lighting, materials, bloom, sky and water, physics props,
ragdolls, Territories, campaign AI, multiplayer bots, and the 64-bit and
other desktop builds. They come in the following steps.

## For developers

- `port/linux/game/halo2_mode.c`: whether the mode is on, a level's direct
  make (its header for the cache slot, its tags, its reads), its maps for the
  menus' map list, the mode's memory layout (a 64 MB tag cache, the game state above
  it at 0x84400000, both only with the mode on) and its offline rules.
- `port/linux/src/halo2_files.c`: where the player's files are.
- `port/linux/game/halo2/`: Project Ark's Halo 2 units, as they are, built
  only with `HALO_HALO2` (`configure.py --halo2`, the default; `--no-halo2`
  leaves every unit of the game as it was). `h2_port.h` is force-included
  ahead of each and gives what they took from Ark's engine; it routes what
  they write to `h2_memory_files.c`, which keeps it in memory.
- The engine's calls into the mode are each behind `#ifdef HALO_HALO2`
  (`tools/test_halo2_mode.py`).
