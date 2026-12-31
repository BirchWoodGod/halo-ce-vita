# Playlists

A playlist is a text file in the data folder (usually in `playlists/`) that
`HALO_DEDICATED` names. One game a line: the map, then the game type. Lines
starting with `#` are ignored. The server plays them in order and starts
over after the last. With `HALO_DEDICATED_PLAYLIST_SHUFFLE=true` (or
`sv_set playlist_shuffle true`) each pass after the first is in a new random
order, and the entry just played is never first in the next pass; the
playlist file is not changed, and `sv_mapcycle` lists the order in play.

```
# map            game type
bloodgulch       slayer
prisoner         slayer
damnation        team_slayer
chillout         slayer
```

## Maps

**The Xbox maps**, in the data folder's `maps/`: `beavercreek` (Battle
Creek), `bloodgulch`, `boardingaction`, `carousel` (Derelict), `chillout`,
`damnation`, `hangemhigh`, `longest`, `prisoner`, `putput` (Chiron TL-34),
`ratrace`, `sidewinder`, `wizard`. Use the North American (NTSC) disc's
maps, as the players do. The server needs `ui.map` and every one of them,
not just the playlist's.

**Halo PC (Custom Edition) maps**, in `maps_ce/` beside `maps/`, go in as
`<name>@ce`:

```
timberland@ce    team_slayer
```

A map's name is its file's name without `.map`, as Halo PC takes it:
commas, brackets and spaces too (`bigassv2,104@ce`, `[h3]_sandtrap@ce`).
A name with a space (or a `#`) goes in double quotes:

```
"skedar v2@ce"   slayer
"h3 foundry@ce"  ctf
```

**HaloMD maps**, in `maps_md/`, go in as `<name>@md`:

```
bgplus_5@md      ctf
```

**Halo PC's own maps** (the retail game's, from your Halo PC disc), in
`maps_pc/`, go in as `<name>@pc`:

```
bloodgulch@pc    slayer
```

All of them need Custom Edition's `bitmaps.map`, `sounds.map` and `loc.map`
in `maps_ce/`, and the x64 or arm64 server. Players need the same map file
to join such a game. OpenCE (build-147) players can join a Custom Edition
map's game with the map in their `custom_maps/`; HaloMD and Halo PC retail
games are Chupathingy's only (an OpenCE player is told the map is
missing).

The server doesn't host a map on Chupathingy maps' blacklist (maps that
crash games or break the engine; see the game's `docs/maps.md`). It fetches
the list when it starts and about once an hour after that. A playlist entry
on such a map is skipped, and `sv_map` refuses it; both say why in the log.

A playlist entry whose map isn't installed on the server is skipped too
(the log says which), and the next game is the playlist's next one that is.
If none of the playlist's maps is installed, the server doesn't host at all:
it says so on its console and in the log, and looks again every 30 seconds,
so installing a map, `sv_playlist_use` or `sv_map` gets it going.

**Xbox map packs** (community packs of Xbox maps, such as Halo CE+ X), each
in its own `maps_<pack>/` folder beside `maps/`, go in as `<name>@<pack>`:
Halo CE+ Xbox's maps are in `maps_cex/` and its Gothra is `wizard@cex`, whatever
retail map shares the file name:

```
wizard@cex       slayer
bloodgulch@cex   ctf
```

Copy the pack's `maps` folder (its `maplist.txt` too) into `maps_<pack>/`;
the retail maps stay in `maps/`. Pack maps are Xbox maps, so any server
plays them (32-bit or 64-bit, no Custom Edition files needed). The server's
listing names each by its pack's name ("Gothra", Halo CE+ Xbox), from the
library of known packs (`port/assets/maps`) or the pack's `maplist.txt`.
Desktop players and Xbox consoles (Warthog) of a build with map packs join
with the same version of the pack in their own `maps_<pack>`; a player
without it is told which pack and folder it needs. OpenCE and older builds
can't join these games (they are told the map is missing). A pack's folder
name is 1 to 8 letters and digits, other than `ce`, `md`, `pc`, `de`, `fr`,
`es` and `it`.

The older folders still work: `maps/ce/` (Chupathingy 0.7.0b and before),
`md_maps/`, and OpenCE's `custom_maps/` for Custom Edition maps. A file
named `<name>@ce.map` (`@md`, `@pc`) in `maps/` plays too. The server reads
the old folders where they are and never moves them (the game's
`HALO_MOVE_OLD_MAP_FOLDERS` does nothing on the server). It also reads the
game's folders from 0.9.3 on, `assets_halo/maps`, `assets_halo/ce`,
`assets_halo/<pack>` and the rest, where a data folder has them; it never
moves a data folder into them.

## The playlist's map set

If your playlist has a verified map set on Chupathingy's site, set
`HALO_PLAYLIST_ID` to its id (for example `HALO_PLAYLIST_ID=c_ce_maps`). The
server sends it with its game list entry. Players who join then see which of
the playlist's maps they don't have, and can download them before the game
starts. See [docs/playlist-maps.md](../../docs/playlist-maps.md).

## Game types

`slayer`, `team_slayer`, `ctf`, `ironctf`, `king`, `team_king`, `oddball`,
`team_oddball`, `race`, `team_race`, `rally`, `elimination`, `stalker`,
`accumulation`, `bomb`, `grifball`, `grifball_open_pitch`.

Those are the built-ins. A playlist can also name your own:
[Custom game types](#custom-game-types).

## Custom game types

A custom game type is a small file in the data folder's
`admin/gametypes/`. It starts from a built-in and changes what you like:
score and time limits, lives, health, weapons, vehicles, the motion
tracker and the rest of the game's own editor. A playlist names it by its
file's name, like a built-in. Players need nothing new.

There is one to look at: the server writes
`admin/gametypes/example_snipers.toml` at its first start (yours to change
or delete from then on), and `playlists/custom_game_types.txt` plays it.

**Make one, on a server you reach by SSH.** In the data folder, with the
server running:

```sh
chupathingyce-server cmd sv_gametype_new my_snipers team_slayer
chupathingyce-server cmd sv_gametype_set my_snipers items.weapon_set sniping
chupathingyce-server cmd sv_gametype_set my_snipers score_limit 25
chupathingyce-server cmd sv_gametype my_snipers
```

The last line lists every setting and its value. Then play it:

```sh
chupathingyce-server cmd sv_playlist_new weekend
chupathingyce-server cmd sv_playlist_add weekend bloodgulch my_snipers
chupathingyce-server cmd sv_playlist_add weekend hangemhigh slayer
chupathingyce-server cmd sv_playlist_use weekend
```

`sv_map bloodgulch my_snipers` plays it once, right now. On the server's
own console, type the same commands without `chupathingyce-server cmd`.
The control panel does all of it with buttons.

**Bring one from the game.** Every game type you save in the game is also
a file, `gametypes/<name>.toml` in the game's save folder (Team Snipers
is `team_snipers.toml`). Copy it to the server's `admin/gametypes/`:

```sh
scp team_snipers.toml you@your-server:/path/to/data/admin/gametypes/
```

`sv_gametypes` then lists it, or says what is wrong with it. No restart is
needed.

**Or write the file by hand.** [Game type files](#game-type-files) below
has the format.

### Bomb and Grifball

`bomb`, `grifball` and `grifball_open_pitch` are Chupathingy's own game
types ([docs/bomb.md](../../docs/bomb.md)). Two teams carry a bomb (the
map's oddball ball) into the other team's goal (its CTF flag stand). They
play on any map with two CTF bases.

| Game type | Rules |
| --- | --- |
| `bomb` | 3 seconds in the goal to score; a goal starts a new round; first to 3. Normal weapons, no vehicles |
| `grifball` | One hit kills, no shields, melee only (the map's energy sword if it has one). The carrier is 150% fast, takes two thirds of the damage and is overshielded. Rounds of 3 minutes, a goal ends the round, first to 3. Respawn 3 seconds |
| `grifball_open_pitch` | Grifball for big maps (Blood Gulch): everyone 175% fast, the carrier 200%, rounds of 5 minutes |

Only players on a Chupathingy build with Bomb can play these. A client
without it (an OpenCE client, or an older Chupathingy) is dropped from the
lobby or the game about 4 seconds after it joins, and every player is told
why. The server plays on. Its other games are unchanged, and OpenCE clients
play those as before.

A game type file can start from these (`base = "grifball"`) and change their
own fields: `bomb.arm_time`, `bomb.reset_time` and `bomb.round_time`
(seconds), `bomb.new_round_on_score`, `bomb.melee_only`, and `bomb.traits`
(`"none"`, `"grifball"`, `"open_pitch"`).

### Enemy vehicle entry

A game type file can set `vehicles.enemy_vehicle_entry = true`, OpenCE
1.0.9's rule: players may take an empty seat of a vehicle an opponent rides
in. Occupied seats stay closed, and only vehicles are affected. The server's
`enemy_vehicle_entry_override_gametype` and `enemy_vehicle_entry` settings
can set it for every map instead. While a game has the rule on, players
whose build doesn't play it are refused or dropped as it starts, with
"version too old" (OpenCE 1.0.8 and older, Chupathingy 0.9.2c and older, the
consoles until their next build).

### SWAT and Hardcore

The game modes ([docs/modes.md](../../docs/modes.md)) are OpenCE's game
types played by their rules, so OpenCE players join them on a server
announcing network version 35 or later. The built-ins are `swat`,
`hardcore` (team Slayer), `hc_ctf`, `hc_oddball` and `hc_king`. A game type
file with a Slayer base can set `mode = "swat"` (or `"none"`), and one with
any base but Bomb `hardcore = true`. Gun Game is the built-in `gun_game`, or
a free for all Slayer base with `mode = "gun_game"`; its own settings are
`gun_game.weapon_order` (`"strongest"`, `"weakest"` or `"random"`) and
`gun_game.melee_demotes`. Infection is the built-in `infection`, or a team
Slayer base with `mode = "infection"`; its own settings are
`infection.first_zombies` (1 to 16), `infection.zombie_speed` (100 to 200,
percent), `infection.skull_damage` (100 to 250, percent),
`infection.zombie_respawn` (1 to 30 seconds), `infection.countdown` (0 to 30
seconds) and `infection.zombie_shields`. On a Halo 3 mode server `infection`
is Halo 3's own. Chupathingy players on a build without
the modes are dropped from such a game with a notice, as from a Bomb game.

Headhunter (King's) is `headhunter` and `team_headhunter`, or any King game
type with `king.headhunter = true`; its objectives are `nav_points_in_view`.
Every player joins it: a build without Headhunter plays it as King.

Settings of the server's (`config.toml`, or their environment
variables) tune them:

| Setting | Variable | What it does |
| --- | --- | --- |
| `game.bomb_spawns` | `HALO_BOMB_SPAWNS` | Where the bomb spawns on a map: `"<map> <x> <y> [<z>]"`, comma separated (`"bloodgulch 63.31 -120.38, hangemhigh 22.8 -3.7"`), the map as the playlist names it. It rests on the ground under the point. A map not named has the game's own spot: Blood Gulch's halfway between its teleporters' exits, any other map's halfway between the goals |
| `game.bomb_open_pitch_carrier_health`, `game.bomb_open_pitch_carrier_resistance`, `game.bomb_open_pitch_carrier_shields` | `HALO_BOMB_OPEN_PITCH_CARRIER_HEALTH`, `_RESISTANCE`, `_SHIELDS` | The carrier in `grifball_open_pitch`: health in percent of everyone's (0: 400), damage resistance in percent (0: 400), and `"none"`, `"normal"` or `"overshield"`. The defaults let the carrier live through one melee blow, not two |
| `game.bomb_open_pitch_fumble` | `HALO_BOMB_OPEN_PITCH_FUMBLE` | `true` (the default): a melee blow the carrier lives through knocks the bomb loose |
| `game.bomb_open_pitch_speed` | `HALO_BOMB_OPEN_PITCH_SPEED` | Everyone's speed in `grifball_open_pitch`, in percent, 50 to 200 (0: 175). The carrier's 115% goes on top, up to 200%; at 200 the carrier is no faster than anyone |

A team game needs at least two players. While only one player is waiting,
the server skips ahead to the next game in the playlist that isn't a team
game; if there isn't one, that player waits for a second.

## Voting on the next game

With `map_vote` on (`HALO_DEDICATED_MAP_VOTE=true`; off unless set, as the
Xbox's host picked the next game), players vote on what to play next while
the carnage report shows:

- The server deals `map_vote_choices` of the playlist's games (3 unless
  set, 2 to 6), never the one just played while there are others, and
  says them in the chat: `!1 Blood Gulch, Team Slayer`, `!2 ...`.
- Each Chupathingy player votes with `!1` to `!6`, and may change their
  vote until `map_vote_seconds` are up (15 unless set). The most votes win;
  a tie goes to the later choice, so a vote nobody answered plays the last
  one.
- With `map_vote_revotes` above 0, `!revote` is a choice too: when it has
  more votes than every game, a fresh set is dealt (none of the last set's
  while the playlist has enough) and the vote runs again.
- The winner is said ("Next: Blood Gulch, Team Slayer (3 votes)") and the
  report waits a few seconds more, then the lobby opens on it. The playlist
  goes on after the game that won. A game an admin chose (`sv_map`) wins
  over the vote.
- Only games the server can play now are dealt, and a playlist with fewer
  than two of them has no vote.

Halo 2 servers vote the same way, on Xbox and MCC files alike.

## The playlists included

| Playlist | Games |
| --- | --- |
| `free_for_all.txt` | Slayer on every map. |
| `small_maps.txt` | Slayer on the smaller maps. |
| `big_maps.txt` | Slayer on the roomier maps, for big games (32 players). |
| `team_slayer.txt` | Team Slayer on every map. |
| `slayer.txt` | Slayer and Team Slayer, every map. |
| `bloodgulch.txt` | Blood Gulch only, Team Slayer and Slayer in turn, for the biggest games. |
| `gearbox.txt` | Halo PC's stock maps as Custom Edition has them (`@ce`), Slayer and Team Slayer in turn. |
| `grifball.txt` | Grifball: Open Pitch on Blood Gulch, then Grifball on the smaller CTF maps. Chupathingy clients only. |
| `halo3_beta.txt` | Halo 3 mode only: Slayer on Valhalla, Slayer on The Pit, CTF on Construct. |
| `custom_game_types.txt` | An example: the custom game type `example_snipers` and two built-ins in turn. |

## Halo 2 and Halo 3 Workshop maps

A Halo 2 or Halo 3 mode server plays an MCC Workshop map from its own data
folder. It doesn't download items: copy each item's whole folder in by
hand, as `steam/steamapps/workshop/content/976730/<item id>/`, and name its
map in the playlist by its level name, `<file>@<item id>`:

```
megacoag@3115799164 slayer
```

Players who join without the map are offered it from the Steam Workshop
and get it from Steam themselves; the server never sends map files. See
[Dedicated servers and Workshop maps](../../docs/mcc.md#dedicated-servers-and-workshop-maps).

## Event playlists

`server/events/` in the repository has playlists and game types for
one-off events. They are not in the server's download. To use one, copy
its game types into the data folder's `admin/gametypes/` and its playlist
into `playlists/`.

`server/events/h2-anniversary/` is for the Halo 2 anniversary weekend:
seven game types after Halo 2's classic playlists (`h2_slayer`, `h2_swat`,
`h2_snipers`, `h2_ctf`, `h2_rockets`, `h2_oddball`, `h2_ffa`) and a
12-entry playlist, `c_h2_anniversary.txt`, on the stock Xbox maps. They use
only options the game already has, so every player can join. Its last
entry is free for all, so a lone player is not left waiting.

## Playlists made on the server

`sv_playlist_new`, `sv_playlist_add`, `sv_playlist_remove`,
`sv_playlist_move`, `sv_playlist_delete` and `sv_playlist_use` (or the
control panel's Playlists) make and edit playlists in the data folder's
`admin/playlists/`, which must be writable. The `playlists/` folder (the
server's own, read-only in our container images, replaced by a release) is
read and never written: a playlist of the same name edited here is saved
in `admin/playlists/` and played instead. `sv_playlist_use <name>` plays
one from the next game (at once in the lobby) and keeps it across restarts,
until `HALO_DEDICATED` is changed. `sv_mapcycle_add` and `sv_mapcycle_del`
change the playlist played. A playlist is checked whole before it is saved:
every map one the server has, every game type a built-in or a file that
reads right.

## Game type files

`admin/gametypes/<name>.toml`, made with `sv_gametype_new <name> <base>`
and changed with `sv_gametype_set <name> <setting> <value>` (or by hand),
are game types a playlist names like a built-in's. A file names its base,
a built-in game type, and the settings it changes: those of the game's own
editor, and score limits past its caps (up to 9999).

```toml
# admin/gametypes/oddball50.toml
base = "oddball"
name = "Oddball 50"
score_limit = 50
time_limit = 20

[players]
lives = 0
health = 150
```

`sv_gametype <name>` lists every setting, its value, and the file's;
`sv_gametypes` lists the files and the built-ins. A file that does not read
right is refused when it is saved, and a playlist entry naming one is
skipped (the log says why). Players need nothing new: the game type is sent
as the game's own variant.

A side's vehicles (`vehicles.red`, `vehicles.blue`) are a vehicle set,
`"pc"` (every vehicle the map places, as Halo PC places them) or
`"custom"` (the counts in `vehicles.red_warthog` and the rest).

`items.frag_grenades` and `items.plasma_grenades` are the grenades of each
kind every player spawns with, 0 to 4 (`frag_grenades = 2` under
`[items]`). They replace the game's usual count, which depends on the
map, the number of players and the weapon set, and never go past what a
player can carry. `"default"`, or no setting, keeps the usual count. With
`infinite_grenades` the count never goes down. The game keeps them where
OpenCE does, so a game type means the same on both.

The game writes the same files. Every gametype a player saves, in any of
the menus' editors (the Chupathingy menus' EDIT GAME TYPE, Gearbox's and the
Xbox's), is also saved as `gametypes/<name>.toml` in their save folder, and
a file put there shows up in the game's gametype lists the next time the
main menu loads. So a game type made in the game can be copied into a
server's `admin/gametypes/` and played there, and one from a server can be
hosted from the game; both read and play it with the same code
(`port/common/server/host/server_config.c`, `port/common/server/host/server_gametype_variant.c`).
