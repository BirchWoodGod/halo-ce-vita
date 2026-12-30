# The public beta's switches

The first public beta of Warthog Vita plays Halo: Combat Evolved whole and Halo 2 and Halo 3 as multiplayer with
bots. What it leaves out or limits is chosen when the app is built, each by its own switch of `configure.py`
(`port/vita/build.py`), so a later build turns one part back on with one line. `--vita-preview` (or
`tools/vita_package.py --preview`) sets all of them to the beta's values below; a switch given on its own wins.

| switch | the beta's value | a build without `--vita-preview` | what it does |
|---|---|---|---|
| `--vita-campaign` | `off` | `on` | Halo 2's and Halo 3's campaigns greyed out with "Campaign coming in a later update"; no campaign level is ever loaded |
| `--vita-h3-hidden-maps` | `deadlock,isolation,snowbound,zanzibar` | none | these Halo 3 maps (High Ground, Isolation, Snowbound, Last Resort) are left off every list and never loaded |
| `--vita-h3-bots` | `2,3` | `0,4` | the Halo 3 program's bots: how many a game starts with when the player never set BOTS, and the most that join |
| `--vita-h3-label` | `early-access` | `none` | "Early access" beside Halo 3 on CHOOSE A GAME |
| `--vita-update-channel` | `beta` | `stable` | the updater's channel until the player picks one (Settings, Network Setup, Updates) |
| `--vita-pc-tool` | `setup` | `chupathingy` | the Vita's screens send players to the release's own PC tool, "Warthog Vita Setup" (it opens on Set Up Your Vita), instead of desktop Chupathingy's Maps, Set Up Your Vita |
| `--vita-pc-play` | `later` | `on` | a Halo 2 / Halo 3 game left because the other machine's build stamp differs (a PC's Chupathingy of another make) says "Playing Halo 2 and Halo 3 with PCs comes in the next update." instead of "update the game"; such games are left either way |

`--vita-version-suffix TEXT` is separate (no default): it goes after the version where the Vita shows it and in the
update's list, `0.9.3-beta.1 (build 20)`. The version the network and Delta read stays the game's own.

## Where each one acts

- A closed level (a campaign's, a hidden map) is refused where every load is asked about
  (`halo2_mode_refuses_map`, through `cache_files_map_loadable`): a map change from any menu, a saved game, a test
  start, and a game another machine hosts on it, which is left at once with the reason on screen
  (`halo2_mode_closed_level_join_failed`) instead of loading. The game's side is `HALO_CONSOLE_LEVELS_CLOSED` in the
  engine's `halo_console_features.h`; the Vita's answer is `console_level_closed` (`port/vita/host/vita_setup.c`) over
  `setup_games_level_closed` (`port/vita/setup/setup_games.c`).
- A campaign level is known by its scenario (under `solo`) when the map file is on the card, else by its name: the
  stock campaigns' levels begin with their mission's number (`03a_oldmombasa`, `010_jungle`).
- Halo 2's main menu keeps CAMPAIGN, greyed, and says the words when it is chosen; Halo 3's front end has its
  CAMPAIGN row greyed with them; the hidden maps are not in its map list. YOUR GAMES lists a closed level that is on
  the card with its words, and counts it apart ("1 for a later update").
- A `--vita-test-runs` build's unattended runs (`HALO_SETUP_ONLY_OWN=1`) start whatever their script names.

## The engine's version (HALO_VERSION)

The version the network and Delta read, and the main menus show in their corner, is the engine's
(`chupathingyce/tools/version.py`: `HALO_VERSION` from the environment at configure time, else `<VERSION>-dev`). It is
not the Vita's product version. Rule for a release: on an engine synced to a desktop Chupathingy release (or its main),
configure with `HALO_VERSION` set to exactly the string that desktop build reports for it (the release's tag, else
main's tip), so the Vita meets the PCs it plays with as the same engine; on an older engine leave it unset
(`<VERSION>-dev`). A rebuild of the same release (the key swap) gives the same `HALO_VERSION`.
