# Run your own server: quick start

Four steps: start it, send it commands, set a welcome, and make yourself
a moderator. [Host a server](hosting.md) has more on each way of running
it (Docker, Linux, Windows) and on ports.

## 1. Start it

You need the server for your machine from the
[latest release](https://github.com/ChupathingyCE/chupathingyce/releases/latest),
and a data folder with the game's maps in `maps` (`ui.map` and the
multiplayer maps, from the North American Xbox disc) and the `playlists`
folder that came with the server.

```sh
cd /path/to/data
HALO_DEDICATED=playlists/free_for_all.txt HALO_DEDICATED_NAME="My Server" \
  /path/to/chupathingyce-server
```

On Windows, set the playlist and name in `start-server.bat` and
double-click it. With Docker, set them in `docker-compose.yml` and run
`docker compose up -d`.

When it starts, the server prints how to reach it: where to type commands,
the control panel's address, and where its token is kept. The first time,
it also prints the token itself. It shows up on
[stats.chupathingy.org](https://stats.chupathingy.org) within a few
seconds.

## 2. Send it commands

In the terminal or window it runs in, type a command and press Enter:

```
sv_status
help
```

`help` lists every command by task, with an example of each.
`help moderation` lists one task, and `help sv_kick` explains one command.

When the server runs in the background (a service, or Docker), send
commands from the same machine with the command tool, in the data folder:

```sh
chupathingyce-server cmd sv_players
chupathingyce-server cmd sv_map bloodgulch ctf
docker exec <container> /opt/chupathingyce/chupathingyce-server cmd sv_status
```

It needs the control panel on, which it is by default. Our Docker image
keeps the panel off until you set `HALO_DEDICATED_CONTROL` (for example to
`8080`, this machine only).

The token that lets commands in is kept in `control_token.txt` in the data
folder. `chupathingyce-server token` shows it, and
`chupathingyce-server token reset` makes a new one.

## 3. Set a welcome

```
sv_set welcome_everyone true
sv_welcome "Welcome! Be nice, have fun."
```

Players get it in their chat as they join: Chupathingy, OpenCE and Custom
Edition players alike, with `welcome_everyone` on (a server set up in the
control panel has it on already). It is saved, and works at once.
`sv_welcome off` turns it off. [Welcome players](hosting.md#welcome-players)
has the lines you can set for one kind of player.

## 4. Make yourself a moderator

1. Join your server from the game. A Chupathingy game with a Delta
   profile proves who you are by itself. Without one, open the Moderation
   screen (Y on a controller, or M, from the pause menu) and sign in (A).
2. In the control panel's People tab, press **Make admin** on your row.

On the console it's `sv_players` to find your number, then
`sv_mod_add 1 admin`.

An admin can warn, kick and ban, and change maps, playlists and settings,
from the game's Moderation screen and the control panel. A moderator can
warn, kick and ban for up to 7 days. `sv_mod_list` shows everyone with a
role. To manage moderators from your profile on the site instead, link the
server with `sv_link` ([Link it to your profile](hosting.md#link-it-to-your-profile)).

## Halo 2 and Halo 3 servers

A Halo 2 or Halo 3 server is the same server, built with Halo 2 mode in
it. The release's server downloads and Docker image don't have it yet, so
build it from the source:

```sh
python3 tools/ci_build.py server-x64 release --alpine --halo2
```

That needs Docker, and works on 64-bit servers only (x64 or arm64). The
server lands in `dist/chupathingyce-server-linux-x64/`
([Building](building.md)). One server runs Halo 2 or Halo 3, not both.

**The files.** The players' own game files, read in place. Nothing is
downloaded.

- `maps` holds Halo's `ui.map` and `bloodgulch.map`. A Halo 2 or Halo 3
  server needs both: it waits between games on `ui.map`, and makes its
  kit of effects and sounds from `bloodgulch.map`. (The Halo 3
  game can start without `ui.map`. Its server can't.)
- Halo 2's maps go in `maps_halo2_mcc` (MCC's `halo2/h2_maps_win64_dx11`
  folder) or `maps_halo2_xbox` (the Xbox game's maps).
- Halo 3's maps go in `maps_halo3_mcc` (MCC's `halo3/maps` folder) or
  `maps_halo3_xbox360` (the Xbox 360 game's maps).
- One folder named `maps_halo2` or `maps_halo3` works too. The server
  tells the set by its `shared.map`.

Players join a server with the same set of files as theirs: MCC, Xbox or
Xbox 360.

**The settings.** Add these to the usual ones:

| Setting | What it does |
| --- | --- |
| `HALO_PACK_MENUS=halo2` or `halo3` | Runs Halo 2 or Halo 3. `halo2_mcc`, `halo2_xbox`, `halo3_mcc` and `halo3_xbox360` pick one set of files too. |
| `HALO_FILES_SET=mcc`, `xbox` or `xbox360` | Which set of files to play, when the data folder has more than one. Without it, MCC's comes first. |
| `HALO_MPBOTS_DEDICATED=true` and `HALO_MPBOTS_COUNT=4` | Bots in the lobby and in games, with a slot kept free for the next person. One leaves as each person joins. A game starts once a person is in. The game list counts people alone. Off unless set. |
| `HALO_NET_PREGAME_LOAD_TIMEOUT=180` | How long the server waits for a slow machine to load the map. The default is 90 seconds. Halo 3 needs more (see below). |

**Playlists.** Use the map's file name and a game type, one entry a line,
as for Halo. `halo3_beta.txt` in `playlists` is a Halo 3 one:

```
riverworld       slayer
cyberdyne        slayer
construct        ctf
```

A Halo 2 one names Halo 2's maps: `lockout slayer`, `coagulation ctf`,
`zanzibar team_slayer`, and so on.

**Start it:**

```sh
cd /path/to/data
HALO_PACK_MENUS=halo3 HALO_DEDICATED=playlists/halo3_beta.txt \
  HALO_DEDICATED_NAME="My Halo 3" HALO_MPBOTS_DEDICATED=true HALO_MPBOTS_COUNT=4 \
  HALO_NET_PREGAME_LOAD_TIMEOUT=180 /path/to/chupathingyce-server
```

**What to expect.**

- A Halo 3 level is made from its map file as it loads, on the server and
  on each player's machine. Loads take longer than Halo's, which is why
  the longer load time above helps.
- Memory: plan on about 1 GB for a Halo 3 server with a game going, and
  about 400 MB for a Halo 2 server. A Halo server needs much less.
- `sv_status` and the start of the log say which game and files the
  server plays.

## If something's wrong

The server's
[README](../README.md#if-somethings-wrong) has fixes for the common
problems, and the Chupathingy Discord can help.
