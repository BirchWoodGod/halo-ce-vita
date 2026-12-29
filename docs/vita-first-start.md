# The Vita's first start: your games, and your old saves

After the Halo CE maps are found (README, "Install"), the first start shows
two more screens, once each. Both are also in the game's menus later:
**Settings > Network Setup > YOUR GAMES** and **COPY OLD SAVES** (Warthog
starts again to show them, at the main menu only). Halo CE never waits on
either: every screen has Continue or Not now, and at a first start goes on
by itself after a minute with nobody at the buttons.

Code: `port/vita/setup/` (`setup_first.c` the screens, `setup_games.c` the
card's levels, `save_import.c` and `save_settings.c` the copy,
`setup_words.h` every word on the screens), `port/vita/host/vita_setup.c`
(the Vita's side). Nothing in `port/vita/setup` calls the Vita:
`tools/test_vita_saves.py` (pytest) runs the copy on a PC, 64 and 32 bits,
and `tools/vita_first_test.py` the screens, keeping their pictures (it uses
the first one's made-up folders, so it needs pytest installed too).

## YOUR GAMES

| Row | What it says |
| --- | --- |
| Halo: Combat Evolved | Ready to play, or its maps were not found |
| Halo 2, Halo 3 | how many levels are ready, to send again, without their map; or none yet. A build without the two modes says so |

Under them, each level compiled on a PC (`vitamaps/halo2/<level>/`,
`vitamaps/halo3/<level>/`) by the name the player's own files give it
(Halo 3: the maps folder's `info/<level>.mapinfo`; Halo 2: the Xbox map's
scenario), as:

- **Ready**: its makers' versions are this build's and the map it was made
  from is on the card at the manifest's size. (The game also checks the
  map's sum when the level is opened; the screen does not read whole maps.)
  A Halo 3 level whose tags alone are another version's is ready: the Vita
  makes those itself in seconds.
- **Send it again from your PC**: made by another version of the makers.
- **Its original map is not on this Vita**: the manifest's `source_map` is
  not in the title's maps folder, or is another copy.

With no level at all, the screen gives the steps on the PC (Chupathingy,
Setup, Vita) and this Vita's Wi-Fi address, or says that Wi-Fi is not
connected and that a memory card needs none. Triangle looks again. The
screen reads a few bytes of each level's files and writes nothing.

## CHOOSE A GAME

One screen picks the game, as the desktop app's setup screen does: **Halo:
Combat Evolved**, **Halo 2**, **Halo 3**, each with YOUR GAMES' line for it.
Cross starts the game the bar is on; Triangle opens YOUR GAMES and comes
back. Code: `port/vita/setup/setup_pick.c`, `host/vita_setup.c` ("the game
chosen").

It is shown:

- at a start, when more than one game can be started. With Halo CE alone
  (no Halo 2 or Halo 3 level ready) Warthog goes straight to Halo CE, and
  YOUR GAMES says how to add levels;
- when a game's menus ask for it. Warthog starts again on it from
  **Settings > Network Setup > SWITCH GAME** in Halo CE, **OTHER GAMES** on
  Halo 2's main menu (QUIT, where the player's files have that row),
  **Other Games** (circle) on Halo 3's first screen, and the Delta Guide's
  SWITCH GAME.

A game that cannot be started stays in the list, dimmed, and the screen
says why and the one thing to do:

| The game's line | Under the list |
| --- | --- |
| No levels on this Vita yet | "Halo 2 has no levels on this Vita yet. To send levels: on your PC open Chupathingy, then Maps, then Set Up Your Vita." |
| 1 to send again, 1 without the original map | "No Halo 3 level on this Vita is ready to play. Send your levels again: on your PC open ..." |
| Not in this test version of Warthog | "This test version of Warthog cannot start Halo 2. Install the full Warthog to play it." |

The screen waits for the player and holds nothing awake: the Vita dims and
suspends by its own standby setting, as in a menu. The game played last is
where the bar starts (`last_game.txt`).

### The games' own menus

Halo 2 opens on its own main menu (from the player's `mainmenu.map`). Halo 3
opens on its custom games screen (the game's `h3_menu_basic.c`: HOST GAME,
FIND GAME, ONLINE GAMES, CAMPAIGN; the Xbox 360's front end is not in the
Vita's build). Both list a title's levels from the player's files and ask
Warthog about each (`console_level_refused`):

- a level compiled on a PC and ready starts;
- one made for another version, one whose original map is not on the card,
  and a map with no compiled level are listed dimmed, and choosing one says
  why ("This level was made for another version of Warthog. Send it again
  from your PC: Chupathingy, Maps, Set Up Your Vita.");
- CAMPAIGN is dimmed while no campaign level on the card can be started:
  "Not on this Vita yet. Make and send it from your PC: Chupathingy, Maps,
  Set Up Your Vita."

### One app, three programs

Each game needs its own memory layout, fixed when a program is built, so the
package holds a program for each: `eboot.bin` (Halo CE), `halo2.bin`
(`--vita-halo2 --vita-halo2-device`) and `halo3.bin` (`--vita-halo2
--vita-halo3-device`). One configure builds the three and the package:

```sh
python3 tools/vita_package.py            # or:
configure.py --console-port port/vita --release --vita-all-games && ninja vita
```

`--vita-all-games` builds the two game programs in `build/vita/halo2/` and
`build/vita/halo3/` beside `eboot.bin`, with the same title ID, data folder,
version and `--vita-build-number`, and puts them in `warthog.vpk`. (A program
built somewhere else can still be given by name: `--vita-game-program
halo2.bin=FILE`.) A program for Halo 2 or Halo 3 has the game's own way of
hosting from its menus and none of a test build's switches, unless
`--vita-test-runs` is given.

CHOOSE A GAME runs in `eboot.bin`; for Halo 2 or Halo 3 it writes the game's
word to `game_pick.txt` and starts that program in its place
(`sceAppMgrLoadExec`), which takes the file, removes it and goes straight to
the game. Leaving a game for the screen starts `eboot.bin` again.

The three are one version, and an update holds all three
(`tools/vita_update_sign.py make --package build/vita/package.json` lists
`halo2.bin` and `halo3.bin` beside `eboot.bin`). A program is only started
from where the running one is: a version that runs from an update's slot
starts the slot's `halo2.bin`, `halo3.bin` and, to show a screen again, the
slot's `eboot.bin`. An update that left a program out would show that game as
not in the app until the next one.

A program built alone with a game's layout (a test version: a dev build's
`eboot.bin`) shows the screen itself, plays Halo CE and its own game, and
says of the other that it is not in this test version.

## GAME FOLDER

For players whose memory card has no room for the maps: the game files can be
on the card an SD2Vita mounts as `uma0:` (the official card staying `ux0:`),
or on `imc0:` (the internal storage of a PS TV or a Vita 2000). Halo CE Vita
1.1.3 had this as its Game folder setting; the code that chooses is its
(`port/vita/host/vita_folder.c`).

The game folder has the data folder's name on each card:
`ux0:data/warthog-vita`, `uma0:data/warthog-vita`, `imc0:data/warthog-vita`
(`warthog-vita-dev` for a dev build). It holds what is large:

| In the game folder | What |
| --- | --- |
| `maps/` | Halo: Combat Evolved's maps (a disc image's maps are copied here) |
| `maps_halo2_*/`, `maps_halo3_*/`, `vitamaps/` | the Halo 2 and Halo 3 files and levels the PC sends |
| `z/` | what the game makes from the maps: the map cache files, the Halo 2 and Halo 3 caches (on `ux0:` these are in `saves/z/`, as before) |
| `shaders/` | the shader cache |

The saves, `config.toml`, the logs, `env.txt` and the app's small state files
**stay in the data folder on `ux0:`** whatever is chosen (Halo CE Vita moved
them with the folder). They are small, every Vita has `ux0:`, and so a player
who changes the folder, or starts once without the SD2Vita in, still has
every profile and setting. The updater's files stay on `ux0:` too: its
programs can only be started from the app's own folder there.

Which folder is used is chosen at each start, before the maps are looked for:

1. The player's choice, kept in `game_folder.txt` in the data folder on
   `ux0:` (one word: `ux0`, `uma0` or `imc0`; no file is Automatic). A card
   named there that is not mounted is not used: that start says so on a
   screen, goes on as Automatic, and the choice is kept for the start the
   card is back.
2. Automatic: the first of `ux0:`, `uma0:`, `imc0:` whose folder has game
   files (an Xbox `maps/ui.map`, `vitamaps/`, a `maps_halo` folder); else the
   first whose folder exists; else `ux0:`.

`halo.log` says which and why (`vita: game folder uma0:data/warthog-vita:
auto: game files are there`). A player with everything on `ux0:` gets the
folder they always had.

The game's data root is the game folder, so the few other things the game
reads there follow it too: a `menus/` folder of the player's own menu
files, and the debug `init.txt`.

The screen, **GAME FOLDER**, is in Settings > Network Setup (Warthog starts
again to show it), and on a Vita with one of those cards mounted the first
start's maps screens offer it on Square. It lists Automatic and the three
cards, each with whether it has game files and its free space; a card that is
not mounted is shown dimmed as not found and cannot be chosen. Under the list
it says where Warthog will look. **Choosing never moves or deletes a file**:
the player copies `maps/` (and `vitamaps/` and the `maps_halo` folders) to
the new folder with VitaShell or over USB. The choice applies at once, to the
start that showed the screen.

The first start's search for the maps (`SET UP WARTHOG`, `MAPS NOT FOUND`)
looks on every mounted card: Warthog's, Halo CE Vita's and Project Ark's maps
folders in `data/` of `ux0:`, `uma0:` and `imc0:`, and disc images in each
card's root and `data/`. A disc image's maps are copied into the game folder,
and the free space checked and named is that card's.

Test switches (`env.txt`): `HALO_GAME_FOLDER=auto|ux0|uma0|imc0` (in place
of the player's choice) and `HALO_FOLDER_ABSENT=uma0,imc0` (cards taken as
not mounted; Vita3K always has all three).

Not tested on a Vita with an SD2Vita or on a PS TV (Vita3K only, where
`uma0:` and `imc0:` are folders beside `ux0:`).

## COPY YOUR OLD SAVES?

Warthog looks for profiles in `ux0:data/project-ark` (Project Ark),
`ux0:data/haloce-vita` (Halo CE Vita; also on `uma0:` and `imc0:`, where
its 1.1.3 could keep its folder) and, in the release app only,
`ux0:data/warthog-vita-dev`. If any holds a profile, one screen lists them
with the app each is from, ticked: **Copy these to Warthog**, **Tick or
untick**, **Not now**. Not now is remembered; the question is then only in
the settings.

### What is copied

| From the old app | To Warthog's `saves/` |
| --- | --- |
| `saves/u/UDATA/<id>/SaveMeta.xbx`, `blam.sav` of each ticked profile: its name, colour, controls and Halo CE's finished levels | the same place |
| a profile's `campaign_h2.txt` (Halo 2 progress), `titles.txt`, `halo3_profile.txt`, `service_record.txt` | the same place |
| the player's own game types (`saves/u/UDATA/<id>/` with `blam.lst`) | the same place, unless Warthog has one of that name |
| `saves/t/player_models.txt`, `saves/z/lastprof.txt`, `lastmpvr.txt`, `lastmpmp.txt`, `last_solo.txt`, `saves/gametypes/*.toml` | the same place, only where Warthog has no such file (a last-used profile or game type only if it came across) |
| Forge layouts, `forge/<map>/<name>.hmv` (a Warthog Dev's: `saves/forge/`), versions 1 to 7 and 11 to 16 without a game-mode block | `saves/forge/<map>/`, only where Warthog has no layout of that name |
| `settings.txt`: brightness, field of view, the three volumes, the touch zones and the rear touch guard, gyro aiming, its sensitivity and vertical direction, chat and its filter, the three network choices | `config.toml`, only a value the player had changed in the old app, and only a setting not already chosen in Warthog. Warthog's file is kept as `config.toml.before-import` |

### What is never copied

- A saved game in progress (`savegame.bin`, `savegame_h2.bin`,
  `savegame_custom.bin`, their `.chk`): an image of the old program's
  memory, of another size than Warthog's. A level the player was in the
  middle of starts again; the finished levels are in the profile.
- What makes a device one player online: Warthog's own
  `game_list_player.key`, `delta_device.*`, `game_list_profile.txt`,
  `delta_revoked.bin` and a profile's `delta_account.txt`; the old apps'
  `friends/`, `*.hfb`, `host_invite.txt` and `join_link.txt`.
- Anything that is no save: maps, map cache files, the built-in profiles
  and game types, logs, the old `data/config.toml`.
- Project Ark's game-mode Forge layouts (versions 8 to 10, or the mode
  block's flag) and newer versions than Warthog reads; the buttons the
  player moved (they are settings Warthog's file does not have); the other
  rows of the old settings panel. The last screen lists what was left.

### How the copy is kept safe

- The old folders are opened for reading only. Nothing in them is written,
  renamed or deleted, so the old apps go on working.
- Every file is first written under `saves/import.tmp/` and read back
  against the old one; every profile's signature is checked by the game's
  rule. Only then does each profile's folder take its place, by one rename.
- A copy cut short (power, the card) leaves the saves as they were or with
  whole profiles only. The next start finishes a copy that was already
  checked, and clears one that was not.
- A profile Warthog already has by that name is left alone and the old one
  is not ticked. If the player ticks it, Warthog's own is moved to
  `saves-replaced/<id>-<day>/`, not deleted.
- The system is kept awake and the PS button held off only while the copy
  runs (a few seconds).

### Files in the data folder

| File | What |
| --- | --- |
| `first_start.txt` | which of the two screens have been shown (`games`, `saves`); delete it to see them again |
| `setup_show.txt` | left by a settings row or a game's menu for the start that shows its screen (`games`, `saves`, `pick`), which removes it |
| `game_pick.txt` | the game CHOOSE A GAME hands to another program, which removes it |
| `last_game.txt` | the game chosen last |
| `saves/import.tmp/` | a copy in progress; gone when it is done |
| `saves-replaced/` | Warthog's own profiles that an old one took the place of |
| `config.toml.before-import` | the settings as they were before old values were brought in |

### Test switches (env.txt)

`HALO_SETUP_FIRST=1` shows both screens at this start whatever was shown
before. `HALO_SETUP_ONLY_OWN=1` (unattended runs) shows neither and looks in
no other app's folder; it shows no CHOOSE A GAME either, and the games' lists
then dim nothing. A run whose env.txt names the game (`HALO_PACK_MENUS`)
is not asked. `HALO_PAD_FILE`'s steps (x c z v, up down left right, start)
are pressed on the setup screens too. `HALO_SETUP_WIFI=<address>` or `off` stands for the
Wi-Fi address. `HALO_SETUP_PAD` and `HALO_SETUP_SHOTS` press buttons and
keep pictures, as for the other setup screens.
