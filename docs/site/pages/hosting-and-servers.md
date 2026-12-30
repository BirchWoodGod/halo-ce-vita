# Hosting and Servers

There are two ways to host: from the game while you play, or with a dedicated server that runs on its own around the clock.

## Host from the game (Halo)

1. Pick **MULTIPLAYER > ONLINE GAMES**, then press **Y** (**Tab**) for **CREATE GAME**.
2. Pick a map and a game type.
3. On **GAME SETUP**, set:
    - **GAME NAME**: the name in everyone's game list.
    - **MAX PLAYERS**.
    - **PUBLIC LOBBY**: **ON** lists your game for everyone. **OFF** keeps it to friends you invite.
    - **PASSWORD**: for a public game. Players type it to join from the list.
    - **BOTS**: computer players. A public game takes bots only with **PUBLIC GAMES** turned on there.
    - **HOST RULES**: team switching, the chat filter, names over heads, the follow camera, item respawn times and more. **HOST SPECTATES** lets you watch without playing. **PORT**, the last row, is the port your game uses.
4. Pick **START GAME**.

Friends can also join you from the Delta Guide.

Games you host play like the Xbox by default. **HOST RULES** turns on the extras.

For a game on your own network only, use **SYSTEM LINK PLAY** and **CREATE GAME** there. No internet or account needed.

### If friends can't join

Most homes need nothing. If friends still can't get in, forward a port on your router to your computer:

- **From ONLINE GAMES, an invite or the Delta Guide:** UDP 2302. **PORT** in **HOST RULES** shows the port your game uses, and whether your router opened it by itself. If it shows another port, forward that one.
- **By DIRECT IP:** TCP and UDP 5150.

### Halo 2 and Halo 3

- **Halo 2:** this beta can't host from the menus yet. Halo 2 games online are on dedicated servers.
- **Halo 3:** in custom games, **HOST GAME** hosts on your local network (System Link).

More: [Halo 2 and Halo 3](halo2-and-halo3.md).

## Dedicated servers

A dedicated server hosts games with no player of its own, from a playlist of maps and game types. Its games show in everyone's game list and on [stats.chupathingy.org](https://stats.chupathingy.org) within a few seconds.

### Downloads

Each [release](https://github.com/ChupathingyCE/chupathingyce/releases/latest) has four server downloads:

| Download | For |
| --- | --- |
| `chupathingyce-server-linux-x64.zip` | Most VPSes and PCs (Intel and AMD, 64-bit). |
| `chupathingyce-server-linux-arm64.zip` | 64-bit ARM: Oracle Cloud's free tier, Raspberry Pi 4 and 5 with a 64-bit OS. |
| `chupathingyce-server-linux-x86.zip` | Older 32-bit PCs. |
| `chupathingyce-server-windows-x64.zip` | 64-bit Windows 10 and 11, and Windows Server. |

There's also a Docker image for each release: `ghcr.io/chupathingyce/server`.

For Custom Edition and HaloMD maps, use the x64 or arm64 server.

A server waiting for players uses about 2% of one CPU core and 85 to 215 MB of memory, so a small VPS will do.

### Quick start (Halo)

1. Download the server for your machine and unzip it.
2. Make a data folder with a `maps` folder in it. Copy in `ui.map` and the multiplayer maps from your own North American Xbox disc.
3. Copy the download's `playlists` folder into the data folder.
4. Start it:

    ```sh
    cd /path/to/data
    HALO_DEDICATED=playlists/free_for_all.txt HALO_DEDICATED_NAME="My Server" \
      /path/to/chupathingyce-server
    ```

    On Windows, set the playlist and name in `start-server.bat` and double-click it. With Docker, set them in `docker-compose.yml` and run `docker compose up -d`.

5. Open the control panel to set it up, invite moderators and change settings. A new server with no playlist set waits for you to finish setup there.

The server comes with no game files. You always use your own.

The full steps: [Run your own server: quick start](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/quickstart.md).

### Ports

On a home connection you usually don't need to forward anything. On a cloud server (Oracle, AWS, Google, Azure and the like), incoming UDP is blocked by default, so open one port: set `HALO_NET_TUNNEL_PORT=2302` and allow UDP 2302 in the provider's firewall and on the machine. The control panel's Status tab says whether people can join.

Details: [Ports](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/hosting.md#ports).

### Other maps

Custom Edition, Halo PC, HaloMD and map pack maps go in folders beside `maps` in the data folder. A playlist names them with `@ce`, `@pc`, `@md` or the pack's tag. See [Playlists](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/playlists.md).

### Custom game types

A dedicated server plays your own game types, not only the built-in ones. Each is a small file in the data folder's `admin/gametypes/`. It starts from a built-in and changes what you like, and a playlist names it like a built-in. Players need nothing new.

On a VPS, over SSH, in the data folder with the server running:

```sh
chupathingyce-server cmd sv_gametype_new my_snipers team_slayer
chupathingyce-server cmd sv_gametype_set my_snipers items.weapon_set sniping
chupathingyce-server cmd sv_gametype_set my_snipers score_limit 25
chupathingyce-server cmd sv_playlist_new weekend
chupathingyce-server cmd sv_playlist_add weekend bloodgulch my_snipers
chupathingyce-server cmd sv_playlist_use weekend
```

`sv_gametype my_snipers` lists every setting. The control panel makes and edits them too.

A game type you made in the game works as well. The game saves each one as `gametypes/<name>.toml` in its save folder. Team Snipers is `team_snipers.toml`. Copy that file into the server's `admin/gametypes/`:

```sh
scp team_snipers.toml you@your-server:/path/to/data/admin/gametypes/
```

The server writes an example at its first start, `admin/gametypes/example_snipers.toml`, and the download has a playlist that plays it.

All the steps: [Custom game types](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/playlists.md#custom-game-types).

## Halo 2 and Halo 3 servers

Halo 2 and Halo 3 servers are new in 0.9.3 and still in beta.

- The release's server downloads and Docker image host Halo only. A Halo 2 or Halo 3 server is a 64-bit server built with Halo 2 mode (`configure.py --halo2`). See [Building the server](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/building.md).
- It needs your own files for one set, in the data folder: `maps_halo2_mcc`, `maps_halo2_xbox`, `maps_halo3_mcc` or `maps_halo3_xbox360`, the same folders the game uses ([Halo 2 and Halo 3](halo2-and-halo3.md#what-you-need)). It also needs Halo's `bloodgulch.map` in `maps`.
- `HALO_PACK_MENUS` picks the game and set: `halo2_mcc`, `halo2_xbox`, `halo3_mcc` or `halo3_xbox360`.
- The playlist names Halo 2 or Halo 3 maps. The download includes `halo3_beta.txt` for Halo 3.
- Players join only with the same set of files as the server: MCC, Xbox or 360.
- A Halo 3 server loads its level when the first person joins, which can take about a minute.

The steps: [Halo 2 and Halo 3 servers](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/quickstart.md#halo-2-and-halo-3-servers) in the server quick start.

## Donate a server

You can give a dedicated server to Chupathingy matchmaking. It plays our playlists and our matches, and we look after its players and bans. For now this is invite only: ask the staff on Discord for an invite.

- You need a dedicated server of the current release in matchmaking mode, on a machine that stays up, with `HALO_NET_TUNNEL_PORT=2302` set and UDP 2302 open, and your own files for the playlists it plays.
- The staff send the playlists' game types with your invite. Put them in the server's `admin/gametypes` folder.
- Start it with the invite: `--donate chupathingy.org --donor YourName --donate-invite ABCD-EFGH`, and `HALO_DEDICATED_MATCHMAKING` naming the playlists. Then link it to your Delta profile with `sv_link`.
- The server checks its maps against ours and the site checks that players can reach it. Then it waits for the staff to approve it. Until then it gets no matches.
- Once your name is approved, players who join see "This matchmaking server was donated by YourName."
- Ranked playlists don't run on donated servers.
- The server's own welcome line is turned off, and players' addresses in its logs are cut short.
- The staff can suspend a server at any time. To stop donating, stop the server or tell the staff.

The settings: [Server settings](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/settings.md).

## Bots on a server

Bots can fill a dedicated server's lobby before anyone joins, and make way as people come in. They're off unless you turn them on:

| Variable | What it does |
| --- | --- |
| `HALO_MPBOTS_DEDICATED=true` | Bots on this server. |
| `HALO_MPBOTS_COUNT` | How many, 0 to 15. |
| `HALO_MPBOTS_SKILL` | `easy`, `normal` (the default), `heroic` or `legendary`. |

A slot is always kept free for the next person. The game list counts people and bots apart, and games with bots in them aren't recorded in stats.

## Custom Edition players

Custom Edition players on Halo PC can see and join a Chupathingy server. Both are off until you turn them on. Set them as environment variables, or with `sv_set` while the server runs.

| Setting | Variable | What it does |
| --- | --- | --- |
| `gamespy_listing` | `HALO_DEDICATED_GAMESPY_LISTING=true` | Answers GameSpy status queries and sends heartbeats to the GameSpy masters. |
| `ce_joins` | `HALO_DEDICATED_CE_JOINS=true` | Lets Custom Edition 1.0.10 players join. Needs `gamespy_listing`. |
| | `HALO_DEDICATED_GAMESPY_VERSION` | The version the server reports. |

- Open UDP 2302 (forwarded, on a router).
- Custom Edition's server browser only shows servers that report its own version, `01.00.10.0621`. By default the server reports its own version, so the browser doesn't show it.
- Set `HALO_DEDICATED_GAMESPY_VERSION=01.00.10.0621` only on a server that takes Custom Edition players and plays Custom Edition maps. Otherwise the browser shows players a game they can't join.
- A Custom Edition player joins only while a game is on a Custom Edition map they have too, up to 16 players. This is new: test it on your server before you rely on it.

Details: [GameSpy status queries](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/settings.md#gamespy-status-queries).

## Lua scripts

A dedicated server runs Lua scripts written for SAPP. See [Server Lua](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/lua.md).

## The Red vs Blue server

Look for **[C] Red vs Blue** in the game list. It plays Blood Gulch with the Reds and the Blues as bots. Sarge, Grif, Simmons, Donut and Lopez play against Church, Tucker, Caboose and Tex, they talk in the chat in character, and they make way as people join.

## From a desktop build

The game itself turns into a dedicated server, with no window, when `HALO_DEDICATED` names a playlist. It's handy for trying a playlist. For a server that stays up, use the server download. See [dedicated-server.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/dedicated-server.md).

## All the server docs

| Page | What's in it |
| --- | --- |
| [Server README](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/README.md) | What the server is, which download, and what it does. |
| [Quick start](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/quickstart.md) | Start it, send commands, set a welcome, make yourself a moderator. |
| [Host a server](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/hosting.md) | Docker, Linux or Windows, ports, the control panel and moderators. |
| [Settings](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/settings.md) | Every setting and the files the server writes. |
| [Playlists](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/playlists.md) | Maps, game types and the playlists included. |
| [Docker and systemd](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/docker.md) | The image, services, and more servers on one machine. |
| [Admin](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/admin.md) | Commands, the console and the control API. |
| [Moderation](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/moderation.md) | Roles, accounts, second factors and in-game moderation. |
| [Lua](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/lua.md) | SAPP Lua scripts. |
| [Building](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/building.md) | Building the server yourself. |
