# Halo 2 (Beta)

Halo 2's multiplayer on this engine, offline and online, played as a mode
beside Halo, the packs, Stubbs the Zombie and SPV3. It is off unless
you pick it, and nothing in Halo changes with it off.

It comes from Project Ark, which plays the Halo 2 and Halo 3 maps of Halo:
The Master Chief Collection, and of the Xbox and Xbox 360 games, on the
Halo CE engine. None of Halo 2's files ship: bring your own copy.

## Playing it

1. Have Halo 2 in MCC on Steam, or copy MCC's
   `halo2/h2_maps_win64_dx11` folder beside `assets_halo` and name it
   `maps_halo2_mcc`. The original Xbox game's maps go in `maps_halo2_xbox`.
   Each folder, and what Halo 2 needs of Halo's maps, is in
   [Maps](maps.md#halo-2-and-halo-3-files).
   An older `maps_halo2` folder is moved into the right one at start. The
   game reads the files where they are and never copies or changes them.
   MCC's maps need `shared.map`, `textures.dat` and the sound banks beside
   them. With MCC on Steam, the setup screen's **Maps** page can also get
   Halo 2's files from your MCC.
2. In the setup screen, **Play** has one **Halo 2** row once its files
   are found. With both sets here, it plays your Xbox files; **HALO 2
   MENUS** in Settings (`halo2.menus`) switches it to MCC's. With one set
   here, that one plays. `--mode halo2` or `launcher.mode = "halo2"` plays
   the row; `--mode halo2_mcc` or `--mode halo2_xbox` plays that set for
   the run. An older `launcher.mode` naming one of those moves into
   `halo2.menus`. A listed game on your other set joins with your own
   files: on the twelve Xbox maps and the map packs' eleven, Xbox and MCC
   players play together.
3. Halo 2's own menus open: its title, main menu (Campaign, Split Screen,
   Settings...), campaign options and difficulty, split screen's game type
   and map select and its pregame lobby, and its pause menu in a game - all
   read from your own `mainmenu.map`, its scene flown through by its own
   scripts. This engine's menus are the setup screen you picked Halo 2 in,
   the Guide and the game list.
4. Each level is made in memory from your MCC map as it loads (about a
   second for a multiplayer map), and nothing is written: no level file, no
   cache. The kit of Halo 1 effects and sounds a level uses is made from
   your own `bloodgulch.map` once a run, in memory too: the Xbox map in
   `maps` if you have it, else Halo Custom Edition's in `maps_ce`, else
   MCC's own Halo 1 map. From MCC's map, the sounds kept in its CELT banks
   (dialogue and music) are decoded with CELT 0.11.0 as they load
   (port/third_party/celt); MCC's 4- and 6-channel music streams stay
   silent.

## What works

- The 64-bit Windows, Mac and Linux builds, and early on the Android app
  ([On Android](#on-android)).
- Online: Halo 2 games show in Halo 2's own game list, a
  Halo 2 game hosts other machines, and a 64-bit dedicated server built
  with `configure.py --halo2` can run one (the release's server downloads
  don't have it yet).
  A game is joined on a map your own Halo 2 files have; Halo 2 maps are
  never downloaded from a host. Joining a Halo 2 game by an invite or an
  address from another mode starts the game again in Halo 2 mode.
- Game types: Slayer, Capture the Flag, Assault, Oddball, King of the
  Hill, Territories and Juggernaut.
- Zanzibar, Ascension, Coagulation, Beaver Creek, Midship, Lockout and the
  other multiplayer maps play: the level at its lightmaps' full light, its
  scenery, weapons, items and vehicles by Halo 2's rules, its bitmaps read
  from your `textures.dat`, with Halo 2's own HUD.
- A multiplayer map has every weapon and vehicle it holds, not only those
  its level places: Coagulation's carbine, beam rifle, energy sword, Brute
  plasma rifle, Scorpion, Wraith and Spectre. Its Scorpion, Wraith and
  turret spots are the game type's to fill: empty with the stock game types
  (the map's default), filled with a game type file's `vehicles.red` and
  `vehicles.blue` at `"pc"` (every vehicle), and `"scorpion"` (Scorpions and
  Wraiths), `"rocket_warthog"` (Gauss Warthogs and Spectres), `"banshee"`,
  `"gun_turret"` or `"custom"` with counts give those alone.
- Players wear their Halo 2 emblem on their armour, the Spartan and the
  Elite, and in split screen each player has their own profile's model.
- A level's loose objects move (`port/linux/game/halo2/ragdolls_props.c`):
  its crates, drums, tires, pallets, fusion coils and power modules are
  rigid bodies with their physics models' shapes, masses and inertia, on
  Rukus, Chupathingy's physics module (`port/third_party/rukus`: Jolt
  Physics with a C interface, the copy the ragdolls use; a world of its
  own, `h2_physics_jolt.cpp`). Shots, explosions, players and
  vehicles knock them; they come to rest and sleep. Hinged ones (Zanzibar's
  crane, the hanging lights, the awnings) swing. Midship's platform floats
  in its phantom volume: struck, it dips and tilts, and comes back to where
  the level has it. The machine that runs the game moves them and tells its
  clients where they are; dedicated servers run Jolt too, as players' games
  do. A build without Jolt moves them with a small particle solver instead. `HALO_H2_PHYSICS=off` leaves every one where
  the level placed it.
- Split screen, with each player's own profile.
- Multiplayer plays the Xbox's last title update's numbers (weapon spread,
  grenades, melee and bullet damage), on Xbox and MCC maps alike:
  `halo2.gameplay = "disc"` plays the disc's from before the update.

## What is early

Expect rough edges in physics, effects and animation. What each game does and
the bugs we know about: [What plays where](features.md) and
[Known issues](known-issues.md). The campaign plays, in
co-op too, with gaps in its scripts and enemies.

## Halo 3 (Beta)

Halo 3 is a mode the same way, from the same units:

1. Have Halo 3 in MCC on Steam, or copy MCC's `halo3/maps` folder (with its
   `info` folder) beside `assets_halo` and name it `maps_halo3_mcc`. The
   Xbox 360 game's maps go in `maps_halo3_xbox360`. Halo 3 needs Halo's Xbox
   `bloodgulch.map` too, and no `ui.map`
   ([Maps](maps.md#halo-2-and-halo-3-files)).
2. **Play** has one **Halo 3** row once its files are found. With both
   sets here, it plays your Xbox 360 files; **HALO 3 MENUS** in Settings
   (`halo3.menus`) switches it to MCC's (`--mode halo3_mcc` or
   `--mode halo3_xbox360` for one run). The Xbox 360 files never read
   MCC's install.
3. Halo 3's own front end is drawn from a `mainmenu.map`: its main menu,
   the campaign, custom games, matchmaking and Forge lobbies and its
   settings. Theater isn't there yet. Custom games host and join online
   the way Halo 2's do, from Halo 3's own game list.
   `HALO_H3_START_MISSION=010_jungle` opens a mission directly.
4. Each mission is made in memory from your MCC map as it loads, in parts
   (one for each structure BSP, made on a worker thread as you near it):
   nothing is written. The campaign's scripts are walked by Project Ark's
   `h3_campaign.c`; its squads, allies, cinematics' cameras, equipment and
   kill volumes are Ark's Halo 3 code.

The headless test (`HALO_H3_RUN=fast`) plays every
mission to its scripts' `game_won`.

## On Android

The Android app has both modes, early.

1. Halo 2 and Halo 3 need a `bloodgulch.map` from Halo: from your Xbox
   maps, Custom Edition's, or MCC's Halo CE files. With one of those and
   your Halo 2 or Halo 3 files in, the app starts without the Xbox maps.
   Halo itself still needs the Xbox maps (with their `ui.map`); without
   them **Play** lists it as **Halo - Xbox maps needed**. **Download from
   Steam (MCC)** is offered once the game can start, so on a phone with
   nothing yet, import Halo 2's or Halo 3's files and a `bloodgulch.map`
   first.
2. Import the maps: **Import maps, SPV3, Lua** (the app icon's shortcut,
   or the touch controls' **Options**), then **A folder**, and pick a copy
   of MCC's `halo2` or `halo3` folder. The app takes the maps and the files
   beside them (Halo 2's `h2_fonts` folder too, which its menus need for
   their words) and leaves out the rest. **Files** takes a `.zip` of the
   folder, or a Halo 2 Xbox or Halo 3 Xbox 360 disc image (`.iso`,
   `.xiso`), whose maps it copies out without reading the whole image into
   memory. The app puts each set in its folder (`maps_halo2_mcc` and the
   rest, beside `assets_halo`).

   Or, with MCC on your Steam account, get them straight from Steam on the
   phone: **Import maps, SPV3, Lua** (or the Delta Guide's **IMPORT
   MAPS**), then **Download from Steam (MCC)**. That opens the Guide's
   **Workshop**, with **HALO 2 FROM YOUR MCC**, **HALO 3 FROM YOUR MCC**
   and **HALO CE FROM YOUR MCC** at the top. Link Steam first if it asks.
   The game then asks Steam whether your account owns each one and shows
   how much it will download (**UP TO ... GB**) before you press **GET**.
   **STOP** pauses a download and **RESUME** goes on from where it was; a
   download that wouldn't leave 256 MB free says **NEEDS ... FREE**
   instead. The files come only from Steam, for your own account, and go
   in the same folders as an import, with only what the game reads
   (`sounds_remastered.dat` and MCC's other unused files are left out).
   **HALO CE FROM YOUR MCC** brings MCC's `bloodgulch.map`, which Halo 2
   and Halo 3 can use in place of the Xbox one, but it can't start Halo.
3. Start the app again. **Play** lists **Halo 2 (MCC, Beta)**, **Halo 3
   (MCC, Beta)** and the others whose files are there.

The files are big: MCC's Halo 2 maps are about 2.5 GB on the phone (the
import leaves out `sounds_remastered.dat`, which the game doesn't read), and
MCC's Halo 3 maps about 5.3 GB. The import stops if the phone would have
less than 256 MB free. A level takes about 0.5 GB of memory.
Switching to another title's game from a game list isn't there yet: pick
the mode at the start. The OpenGL ES renderer has none of Halo 2's and Halo
3's own effects; the default renderer (bgfx on Vulkan) does. Halo 2's
lighting is the classic one on Android and its shadows are off, on both
renderers, until they have been checked on phones.

## Credits

- Project Ark's Halo 2 and Halo 3 code (BirchWoodGod).
- The Halo 2 decompilation,
  [kirklandsig/halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled),
  by kirklandsig and its contributors (GPL-3.0-or-later since 2026-10-27,
  CC0 before): many of the mode's Halo 2 game rules (AI, scripts, units,
  vehicles, damage, weapons, the Territories game type) were written from what it shows Halo 2 does.

## For developers

- `port/linux/game/halo2_mode.c`: whether the mode is on (Halo 2's or
  Halo 3's: `halo2_mode_game()`), a level's direct
  make (its header for the cache slot, its tags, its reads), its maps for the
  menus' map list, the mode's memory layout (a 64 MB tag cache, the game state above
  it at 0x84400000, both only with the mode on) and which games it joins
  and hosts.
- `port/linux/src/halo2_files.c`: where the player's files are.
- `port/linux/game/halo2/`: Project Ark's Halo 2 units, as they are, built
  only with `HALO_HALO2` (`configure.py --halo2`; off by default, and without it
  every unit of the game is as it was). `h2_port.h` is force-included
  ahead of each and gives what they took from Ark's engine; it routes what
  they write to `h2_memory_files.c`, which keeps it in memory.
- The engine's calls into the mode are each behind `#ifdef HALO_HALO2`
  (`tools/test_halo2_mode.py`).
- Switches for checking a rule against the one before it:
  `HALO_H2_OUTSIDE_COLLISION=0` (objects outside the level's BSP leaves -
  03b's Scarab at the end of its walk - collide only through clusters, as
  before), `HALO_H2_BOARDING=0`, `HALO_H2_RUN_AIM=0`, `HALO_H2_GRAPH_LIFT=0`,
  `HALO_H2_SPEC_AIM_SEARCH=0` and `HALO_H2_SPEC_AIM_BEND=0` (aim assist as
  Halo 1's search and shot, `h2_aim.c`; Halo 2's is the default).
- The physics props: `HALO_H2_PHYSICS=full|reduced|off`,
  `HALO_PHYSICS_ENGINE=particles` (the particle solver in a build with
  Jolt), `HALO_H2_PHYSICS_LOG=1..3`, and the tests' `@props list`, `@props
  boom NAME [n]`, `@props shoot NAME [n]`, `@props push NAME n vx vy vz`,
  `@props hash`, `@props stats` in `HALO_TEST_COMMANDS`. The vehicles'
  rigid hulls on Rukus (`h2_jolt_hull.c`: the Warthogs, the Scorpion, the
  Ghost, the Spectre and the Wraith) are off unless
  `halo2.physics_engine = "rukus"` (`HALO_H2_PHYSICS_ENGINE`, or the older
  `HALO_H2_JOLT_HULLS=1`); a joiner plays as its host does.
- The test range (`h2_range.c`, `tools/h2range`): test builds only.

### Joining a game in progress, and how many players

What the Xbox game does, read from the Halo 2 decompilation (file:line at
its commit 4efae55fd), and what this mode does.

- **Game types carry neither.** A game type (`s_game_variant`,
  `include/game_variant_validation.h:173`) has no player count and no
  join-in-progress rule. Its per-player limits are the living players per
  side and the team count (`src/game_variant_fields.cpp:242` and `:724`).
- **The player count is the session's.** A session holds 16 players at most
  (`include/network_player_limits.h:5`), and starts at 16
  (`src/network_session_host_and_peers.cpp:3296`,
  `src/network_session_membership.cpp:139`). Only the host changes it
  (`src/network_session_parameters_set.cpp:12`): matchmaking sets the
  playlist's player limit (`src/session_states.cpp:1572`), and the campaign
  sets 2 (`src/network_session_client.cpp:685`,
  `include/network_player_limits.h:9`). Custom games stay at 16. The host
  refuses a join when the session is full
  (`src/network_session_host_and_peers.cpp:1078`, `:3161`).
- **Joining while a custom game is played is allowed.** The host refuses a
  join only when the session is private, full, or changing hosts
  (`src/network_session_host_and_peers.cpp:3144`). The game being played
  isn't one of those reasons. A friend's game shows as joinable while the
  party is public and has room, except from the start of matchmaking to the
  end of the match, and while a campaign difficulty is picked
  (`src/session_local_users.cpp:772`, `src/player_slot_state.cpp:1477`).
- **A machine that joins mid-game plays from the next game.** The game's
  roster is cleared when a game starts and built once, from the players
  there then (`src/session_states.cpp:974`, `:261`,
  `src/network_session_client.cpp:640`). The simulation takes in every
  machine in the session (`src/simulation_session_tracking.cpp:89`) and
  catches a late machine up on the game's objects
  (`src/simulation_world_and_updates.cpp:1835`), but its players aren't in
  that roster until the next game builds one. This comes from reading the
  code, not from playing it on an Xbox.

This mode, on Halo 2 levels:

- The most players is the host's setting (`network_game_server_port_set_settings`
  in `network_server_manager.c`), never the game type's, as on the Xbox. A
  PC host can go past 16.
- A player who joins a game in progress spawns at once, as in Halo 1,
  unless the host turns on `network.late_join_hold` (`late_join.c`). With
  it on, they watch until the next game, which is what the Xbox game does.
