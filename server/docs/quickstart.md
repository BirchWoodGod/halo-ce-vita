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

1. Join your server from the game.
2. Open the Moderation screen (Y on a controller, or M, from the pause
   menu) and sign in (A). This proves to the server who you are.
3. Find your number, then give yourself a role:

   ```
   sv_players
   sv_mod_add 1 admin
   ```

An admin can warn, kick and ban, and change maps, playlists and settings,
from the game's Moderation screen and the control panel. A moderator can
warn, kick and ban for up to 7 days. `sv_mod_list` shows everyone with a
role. To manage moderators from your profile on the site instead, link the
server with `sv_link` ([Link it to your profile](hosting.md#link-it-to-your-profile)).

## If something's wrong

The server's
[README](../README.md#if-somethings-wrong) has fixes for the common
problems, and the Chupathingy Discord can help.
