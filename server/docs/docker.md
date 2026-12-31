# Docker and systemd

The server needs nothing from the system it runs on, so a container is
optional: the [quick start](../README.md#quick-start) runs it as it is. A
container is the easy way to keep one running, restart it when it stops,
and keep several apart on one machine; `server/deploy/` has what our own
servers run with.

## Host a server with Docker

Each release has a ready image, `ghcr.io/chupathingyce/server`, for x86,
x64 and arm64 Linux. Docker picks the right one for your machine.

- `latest` is the newest release.
- `0.9.0d` (any release's version) stays on that release.
- `nightly` is the newest nightly build, for testing.

The image has no game files. You bring your own maps.

The image is public: pulling it needs no account or `docker login`. A
pull that fails with `denied` means the name or tag is wrong, or the image
isn't public. Check the name, and if it's right, tell us on Discord.

You need a Linux machine that stays on, with Docker and Docker Compose.
A small VPS or a home server works. Many one-click cloud hosts (the kind
that run a container for you) only pass web traffic and have no UDP, so
players can't reach a server there.

1. Make a folder for the server and a `data` folder in it:

   ```sh
   mkdir -p my-server/data/maps my-server/data/playlists
   cd my-server
   ```

2. Copy your `ui.map` and multiplayer maps into `data/maps`. Use the maps
   of the North American (NTSC) Xbox disc, as the players do. Custom
   Edition, HaloMD and Halo PC maps go in folders beside `maps`
   ([quick start](../README.md#quick-start)).

3. Get the playlists: download the server's zip from the
   [releases page](https://github.com/ChupathingyCE/chupathingyce/releases)
   and copy its `playlists` folder into `data`. Or write your own
   ([Playlists](playlists.md)).

4. Download [`docker-compose.yml`](../deploy/docker-compose.yml) into the
   folder and open it. Set your server's name, its playlist and how many
   players it takes. Every other setting is in [Settings](settings.md).

5. The server runs as user 1000. If that isn't you, change `user:` in
   the file to your own (`id -u` and `id -g` show it), or give the folder
   to user 1000: `sudo chown -R 1000:1000 data`.

6. Start it:

   ```sh
   docker compose up -d
   docker compose logs -f
   ```

   Within a few seconds it shows on
   [stats.chupathingy.org](https://stats.chupathingy.org) and in the
   in-game Server Browser.

7. Ports: the server needs none forwarded in most cases. If your firewall
   blocks incoming UDP, or some players can't join, open UDP 2302. The
   compose file already fixes internet play on that port
   (`HALO_NET_TUNNEL_PORT`); without Compose, set `HALO_NET_TUNNEL_PORT=2302`
   yourself. Players on your local network also use UDP
   5150 and 5160.

8. To manage it from your account on the site, link it: `docker attach`
   to the container, type `sv_link`, and open the link it prints, signed in
   ([Moderation](moderation.md#the-link-to-the-chupathingy-site-optional)).
   Or sign in at
   [chupathingy.org/account/servers/add](https://chupathingy.org/account/servers/add)
   and enter the code. Ctrl+P then Ctrl+Q leaves the console without
   stopping the server.

To update, `docker compose pull && docker compose up -d`. Without Compose,
the same server is one command:

```sh
docker run -d --name my-server --restart unless-stopped --network host \
  --user "$(id -u):$(id -g)" --cap-drop ALL --security-opt no-new-privileges \
  --memory 1g --pids-limit 256 \
  -e HALO_DEDICATED=playlists/free_for_all.txt -e HALO_DEDICATED_NAME="My Server" \
  -e HALO_NET_TUNNEL_PORT=2302 \
  -v "$PWD/data:/data" ghcr.io/chupathingyce/server:latest
```

## The image

To build the image yourself:
[`server/deploy/Dockerfile`](../deploy/Dockerfile) puts the server on
Alpine Linux. One Dockerfile makes the image for every architecture: its
build folder holds each architecture's server as
`bin/<architecture>/chupathingyce-server`, with Docker's names for them:
`386` (the x86 server), `amd64` (x64) and `arm64` (arm64).

```sh
mkdir -p image/bin/amd64
cp server/deploy/Dockerfile image/
cp chupathingyce-server-linux-x64/chupathingyce-server image/bin/amd64/
docker build --build-arg TARGETARCH=amd64 -t chupathingyce-server image
```

(`TARGETARCH` names the folder; BuildKit sets it from the platform, but
Docker's legacy builder, where buildx isn't installed, sets none.)

Nothing runs while the image builds, so one machine can make all three at
once (with each server in its folder):

```sh
docker buildx build --platform linux/386,linux/amd64,linux/arm64 -t chupathingyce-server image
```

The image:

- runs the server as user 1000, not root (`--user` to choose another: the
  owner of your data folder);
- has the data folder at `/data` (`HALO_DATA_ROOT`), the saves in
  `/data/saves` (`HALO_SAVE_ROOT`), the cache in `/data/cache`
  (`HALO_CACHE_ROOT`) and the log in `/data/logs`;
- writes no `config.toml` beside the program: its settings come from the
  environment and `admin/settings.toml` in the data folder;
- stops the server with SIGTERM, which withdraws its game from the lists.

```sh
docker run -d --name my-server --restart unless-stopped --network host \
  --user "$(id -u):$(id -g)" --cap-drop ALL --security-opt no-new-privileges \
  --memory 1g --pids-limit 256 \
  -e HALO_DEDICATED=playlists/free_for_all.txt -e HALO_DEDICATED_NAME="My Server" \
  -e HALO_NET_TUNNEL_PORT=2302 \
  -v /path/to/data:/data chupathingyce-server
```

Use the host's network (`--network host`): internet play's hole punching
does not get through a bridge's NAT to players behind their own. The server
needs no open ports.

To type commands into it, run it with `-it` and `docker attach` to it; for
its control API (`HALO_DEDICATED_CONTROL`, off in the image until you set
it), see
[admin.md](admin.md#docker): with the host's network it stays on the
host's 127.0.0.1.

## A service on a Linux host

`server/deploy/deploy.sh` installs or updates the server on a Linux host
with Docker, over SSH, as the `halo-dedicated` systemd service:

1. Copy the maps to the host's `/opt/halo-dedicated/data/maps`: `ui.map`
   and the multiplayer maps; Custom Edition maps with their `bitmaps.map`,
   `sounds.map` and `loc.map` to `/opt/halo-dedicated/data/maps_ce`,
   HaloMD maps to `/opt/halo-dedicated/data/maps_md`, Halo PC retail maps to
   `/opt/halo-dedicated/data/maps_pc` (the older `maps/ce/` and `md_maps`
   are still read, and so are the game's `assets_halo/` folders from 0.9.3).
   An Xbox map pack goes in its own folder there: Halo
   CE+'s maps (its `maps` folder, `maplist.txt` included) in
   `/opt/halo-dedicated/data/maps_cex`, played in playlists as
   `<name>@cex` ([Playlists](playlists.md)). The data folder is mounted
   whole, so a pack folder needs no mount of its own.
2. Run `server/deploy/deploy.sh user@host path/to/chupathingyce-server`,
   with the server for the host's architecture. It copies the server and
   the playlists, builds the image for that architecture, and installs and
   starts the service. With `--no-restart` it installs them and leaves the
   running server alone, to restart when nobody is playing.

A second image, for a server of another architecture on the same host,
takes `--image`: `deploy.sh --image halo-dedicated-ce user@host
chupathingyce-server-linux-x64/chupathingyce-server` builds a 64-bit
`halo-dedicated-ce` image (for Halo PC maps) beside a 32-bit
`halo-dedicated`, from a build folder of its own
(`/opt/halo-dedicated/image-ce`), and leaves every service as it is: the
services that run it are restarted by hand.

The settings are in `/opt/halo-dedicated/dedicated.env` on the host (from
`server/deploy/dedicated.env` the first time); after a change,
`sudo systemctl restart halo-dedicated`. The server's log is
`/opt/halo-dedicated/data/logs/debug.txt` (until 0.8.0,
`/opt/halo-dedicated/data/debug.txt`), the service's
`journalctl -u halo-dedicated`.

The service runs the server as the data folder's owner (uid 1000 on the
host; an account of its own is better still), without capabilities or a way
to gain privileges, its memory and processes capped: it reads packets from
anyone who joins.

### More servers on the same host

Each further server is the `halo-dedicated@<name>` service: the same image,
its settings in `server/deploy/instances/<name>.env` (`team.env`: Team Slayer on
every map), its own data folder `/opt/halo-dedicated/instances/<name>`
(saves, `logs/debug.txt`), and the first server's maps and playlists, read-only.
All play on the host's network, each with system link on a loopback address
of its own (`HALO_NET_ADDRESS`: 127.0.0.2 the first, 127.0.0.3 the team
server, 127.0.0.4 `max.env`'s 32-player Slayer, 127.0.0.5 `bloodgulch.env`'s
128-player Blood Gulch), since two cannot share its port on one address.
After `deploy.sh`, run `server/deploy/deploy-instance.sh user@host team`.
Its log is `journalctl -u halo-dedicated@team`.

## Without Docker

The server is one program, so systemd can run it directly too. A unit such
as this one, with a user of its own:

```ini
[Unit]
Description=ChupathingyCE Dedicated Server
After=network-online.target
Wants=network-online.target

[Service]
User=halo
WorkingDirectory=/srv/halo
Environment=HALO_DEDICATED=playlists/free_for_all.txt
Environment="HALO_DEDICATED_NAME=My Server"
Environment=HALO_SAVE_ROOT=/srv/halo/saves
ExecStart=/srv/halo/chupathingyce-server
Restart=always
RestartSec=5
NoNewPrivileges=yes
CapabilityBoundingSet=
ProtectSystem=strict
ReadWritePaths=/srv/halo
PrivateTmp=yes
MemoryMax=1G

[Install]
WantedBy=multi-user.target
```

## The game list's probe

The server program is also the game list's probe when `HALO_PROBE` holds an
invite (the digits after `halo://join/`). It reads the game the invite
leads to, the way a joining player's copy sees it advertised, prints it as
one line and exits, without joining the game or taking a place in it.
stats.chupathingy.org uses it to list games hosted by copies without the game
list: a signed-in player gives their invite, and the site checks it before
listing it and while it is listed.

```
HALO_PROBE=068f5721cffe... chupathingyce-server
probe: {"ok": true, "name": "Milenko Slayer", "map": "chillout", "engine": "slayer", "players": 0, "maximum_players": 12, "open": true, "teams": false, "network_version": 24, "compatible": true, "machines": 1, "score_limit": 25, "in_progress": false}
```

It needs only `maps/ui.map` in the data folder (and about 33 MB for its
saves), and takes about 3 seconds. A host that does not answer in 20
seconds gives `{"ok": false, "error": "no answer from the host"}` (exit
status 1).

`server/deploy/deploy-probe.sh user@host path/to/chupathingyce-server "<site's SSH key>"`
puts it on a dedicated server's host beside the server, which it leaves as
it is: a `halo-probe` image (the same Dockerfile), `probe.sh`, which runs
one probe in a container of its own that goes when it is done, and a
`probe` user whose key may only ask for a probe (`probe-ssh.sh`).
Run again without the key, it updates the image and the scripts and keeps
the `probe` user's key.
