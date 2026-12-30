#!/usr/bin/env python3
"""A Halo 2 (or Halo 3) mode dedicated server and N joining clients on this
machine: headless server, isolated clients, logs kept per copy. Builds nothing.

    python3 tools/h2_loopback_match.py --game build/linux64/chupathingy \\
        --h2-maps ~/mcc/halo2/h2_maps_win64_dx11 --halo-maps ~/halo/maps \\
        --map zanzibar --gametype slayer --clients 2 --seconds 180 --work /tmp/h2match

    python3 tools/h2_loopback_match.py --title 3 --game build/linux64/chupathingy \\
        --h3-maps ~/halo3/maps --halo-maps ~/halo/maps \\
        --map riverworld --gametype slayer --clients 2 --seconds 180 --work /tmp/h3match

--title 1 plays a Halo 1 game on the same build (no mode picked, no title
maps): what such a game sends and does not (HALO_NET_KIND_LOG=1).

--title 3 plays Halo 3 mode (Delta title 3): every copy picks Halo 3 mode, the
data folders link --h3-maps as maps_halo3, and the server's playlist hosts
Halo 3 multiplayer maps (riverworld is Valhalla, cyberdyne The Pit).

Each copy (server, client-1, ...) gets its own folder under --work: its own
HOME, save folder, log folder, screenshots and data folder. The data folder
holds links to --halo-maps (as maps; Halo 2 mode makes its kit from Halo 1's
bloodgulch.map) and --h2-maps (as maps_halo2): nothing is copied. Nothing
reaches the internet: no game list, no map repositories, no map downloads,
no updates, no Discord.

The server is the game itself with HALO_DEDICATED (no window) and the network
test's watch, which logs every player each second; each client runs the network
test's join with the bots' scripted input (bot:<seed>) and shoots every few
seconds, so the logs ("network test: ...") can be compared across copies.
Clients use the windowed game (--renderer gl) unless --null-clients.

Addresses: the server's game listens at UDP/TCP 5150 (5160 for Delta), so
only one match runs on a machine at a time (wrap the command
in lockf/flock on a shared lock file if others test there too), unless
--port-base N moves every copy's game ports to N on (HALO_TEST_PORT_BASE:
5150 at N, 5160 at N + 10), when matches on other bases run side by side. On Linux the
server is at 127.0.0.2 and clients use 127.0.0.<10 + n> (the whole 127/8 is
loopback); on macOS all use 127.0.0.1, where the server tells them apart by their ports (a server takes one
machine per address from elsewhere, but any number from loopback). Nothing
listens beyond loopback.

--game-list LIST_SERVER runs the game list too, on this machine alone: the
given list server (the list server's list_server.py) on 127.0.0.1:18390 and a
small MQTT broker (tools/mqtt_loopback_broker.py) on 127.0.0.1:18830 for
internet play's signalling, with STUN pointed nowhere. The server lists its
game there, and the Halo 1 clients (--halo1-clients) find it in Online Games
and pick it, as a player does (the network test's browse:join): the list
shows it as a Halo 2 game, and picking it starts the game again in Halo 2
mode, which joins it by its invite.

--latency-ms N puts a UDP delay proxy (tools/udp_delay_proxy.py) between the
clients and the server: a round trip of N ms, half each way, with
--jitter-ms J more or less on each datagram (J/2 each way, kept in order).
The clients' game ports go to the port base + 100 (5250 with no
--port-base), where the proxy listens and forwards each to the server's own
(the base, or 5150), so every client's datagrams, the game's and Delta
Peer's, cross it; the clients ask the server at its address
(HALO_NETWORK_TEST_ADDRESS). The proxy's stats are in proxy.log. Halo 1
clients (--halo1-clients) and --game-list games don't take it.

--input sets a client's scripted pad (HALO_TEST_INPUT) for all clients, and
--env NAME=VALUE (repeatable) adds settings to every copy, --server-env and
--client-env to one side (HALO_TEST_COMMANDS for screenshots, say).
Stops its own processes at the end (and on Ctrl-C), by their process IDs,
and the copies a client's own restart started, by their command line's
folder.
"""
import argparse
import os
import platform
import signal
import subprocess
import sys
import time
from pathlib import Path


# (the game list's and the broker's ports, with --game-list)
LIST_PORT = 18390
BROKER_PORT = 18830


def client_addresses(count):
    if platform.system() == "Linux":
        return [f"127.0.0.{10 + n}" for n in range(count)]
    # (macOS: 127.0.0.1 alone; the server tells its copies apart by their
    # ports, as it does copies on its own computer's loopback)
    return ["127.0.0.1"] * count


def data_folder(folder, halo_maps, title_maps, playlist):
    """title_maps: (folder name, path) of the Halo 2 or Halo 3 maps"""
    data = folder / "data"
    (data / "playlists").mkdir(parents=True, exist_ok=True)
    for name, target in (("maps", halo_maps), title_maps) if title_maps else (("maps", halo_maps),):
        link = data / name
        if link.is_symlink() or link.exists():
            link.unlink()
        link.symlink_to(Path(target).resolve())
    if playlist:
        (data / "playlists" / playlist[0]).write_text(playlist[1])
    return data


# (--port-base: every copy's game ports moved there, HALO_TEST_PORT_BASE)
PORT_BASE = 0


def environment(folder, data, renderer, extra, pack="halo2"):
    for name in ("home", "save", "logs", "shots"):
        (folder / name).mkdir(parents=True, exist_ok=True)
    env = {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "HOME": str(folder / "home"),
        "HALO_DATA_ROOT": str(data),
        "HALO_SAVE_ROOT": str(folder / "save"),
        # (its own settings: on Linux config.toml is otherwise beside the
        # executable, shared by every copy of the build)
        "HALO_CONFIG_PATH": str(folder / "save" / "config.toml"),
        "HALO_LOG_ROOT": str(folder / "logs"),
        "HALO_SCREENSHOT_DIR": str(folder / "shots"),
        "HALO_NET_ONLINE": "false",
        "HALO_NET_BROWSER": "http://127.0.0.1:9",
        "HALO_MAP_REPOSITORIES": "http://127.0.0.1:9",
        "HALO_NET_MAPS_URL": "",
        "HALO_DUMP_URL": "http://127.0.0.1:9",
        "HALO_UPDATE_AUTO": "false",
        "HALO_DISCORD_APPLICATION": "",
        "HALO_NET_LIST_GAMES": "false",
        "HALO_NET_REPORT_GAMES": "false",
        "HALO_NET_REPORT_HOSTED": "false",
        "HALO_NET_REPORT_EVENTS": "false",
        "HALO_NET_JOIN_FROM_CLIPBOARD": "false",
        "HALO_NET_ALLOW_UPNP": "false",
        "HALO_DEDICATED_PUBLIC": "false",
        "HALO_PACK_MENUS": pack,
        "HALO_RENDERER": renderer,
    }
    # (a display for the clients' windows: the caller's)
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XDG_RUNTIME_DIR", "XAUTHORITY", "LD_LIBRARY_PATH"):
        if name in os.environ:
            env[name] = os.environ[name]
    if PORT_BASE:
        env["HALO_TEST_PORT_BASE"] = str(PORT_BASE)
    env.update(extra)
    return env


def process_folder(pid):
    """a process's working folder, or None"""
    try:
        if platform.system() == "Linux":
            return os.readlink(f"/proc/{pid}/cwd")
        text = subprocess.run(["lsof", "-a", "-p", str(pid), "-d", "cwd", "-Fn"], capture_output=True,
                              text=True).stdout
        for line in text.splitlines():
            if line.startswith("n"):
                return line[1:]
    except OSError:
        pass
    return None


def leftover(game, work):
    """this run's copies of the game still running (by program and folder)"""
    found = []
    listed = subprocess.run(["ps", "-ax", "-o", "pid=,command="], capture_output=True, text=True).stdout
    for line in listed.splitlines():
        pid, _, command = line.strip().partition(" ")
        if not pid.isdigit() or int(pid) == os.getpid() or game not in command:
            continue
        folder = process_folder(int(pid))
        if folder and Path(folder).resolve().is_relative_to(work):
            found.append(int(pid))
    return found


def pairs(values):
    result = {}
    for value in values or []:
        name, _, setting = value.partition("=")
        result[name] = setting
    return result


def timed_entries(entries, timed):
    """A playlist's lines ("map game type") with each game type replaced by its timed copy ("timed_<game type>"),
    and the copies to write (name -> the game type it is based on). A line that names "timed" already, a comment
    and an empty line are kept."""
    timed = dict(timed)
    lines = []
    for line in entries.splitlines():
        words = line.split()
        if len(words) < 2 or words[0].startswith(("#", ";")) or words[1] in timed:
            lines.append(line)
            continue
        name = "timed_" + "".join(c if c.isalnum() else "_" for c in words[1].lower())
        timed[name] = words[1]
        lines.append(" ".join([words[0], name] + words[2:]))
    return "".join(f"{line}\n" for line in lines), timed


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True, help="the game's executable (a --halo2 build)")
    parser.add_argument("--server-game", help="the server's executable when not --game's (the dedicated server's "
                        "own build, build/server-x64/chupathingyce-server)")
    parser.add_argument("--title", type=int, choices=(1, 2, 3), default=2, help="the mode every copy plays: 2 (Halo 2) "
                        "or 3 (Halo 3); 1: a Halo 1 game on the same build, no mode picked (what a Halo 1 game "
                        "sends, HALO_NET_KIND_LOG=1)")
    parser.add_argument("--h2-maps", help="the folder of the Halo 2 maps (MCC's h2_maps_win64_dx11): --title 2")
    parser.add_argument("--client-h2-maps", help="the clients' Halo 2 maps folder when not the server's (an Xbox "
                        "one, say, against a server on MCC's: on a map measured to play the same on both, the "
                        "client joins, the game's messages naming tags by name; on another the join is refused, "
                        "saying which files differ); folders separated by commas, one a client in turn (the last "
                        "for the rest): \"XBOX,MCC\" puts the two sets side by side")
    parser.add_argument("--h3-maps", help="the folder of the Halo 3 maps (riverworld.map, ...): --title 3")
    parser.add_argument("--client-h3-maps", help="--client-h2-maps for --title 3: the clients' Halo 3 maps folder "
                        "(an Xbox 360 one against a server on MCC's, say)")
    parser.add_argument("--halo-maps", required=True, help="Halo 1's maps folder (bloodgulch.map at least)")
    parser.add_argument("--map", help="the server's map (default zanzibar; riverworld with --title 3)")
    parser.add_argument("--gametype", default="slayer")
    parser.add_argument("--playlist", help="the server's playlist instead of --map/--gametype: entries \"map game "
                        "type\" separated by commas, played in turn (\"riverworld slayer,cyberdyne slayer,construct ctf\"), "
                        "or the path of a playlist file")
    parser.add_argument("--gametype-file", action="append", help="a game type file (name.toml) for the server's "
                        "admin/gametypes, which a playlist entry can name (a short time_limit, say); repeatable")
    parser.add_argument("--clients", type=int, default=2)
    parser.add_argument("--seconds", type=float, default=180.0, help="how long the match runs once the clients start")
    parser.add_argument("--server-start", type=float, default=25.0, help="seconds the server gets to load first")
    parser.add_argument("--shoot", default="3", help="each client's shot every this many seconds (0: none)")
    parser.add_argument("--kill", default="0", help="the server's first player kills its last every this many "
                        "seconds (0: never), for deaths, respawns and the score")
    parser.add_argument("--input", default="", help="every client's scripted pad (default bot:<41 + 2n>)")
    parser.add_argument("--renderer", default="gl", help="the clients' renderer (gl, bgfx)")
    parser.add_argument("--halo1-clients", type=int, default=0,
                        help="the last this many clients start in Halo 1 and join by starting again in Halo 2 mode "
                        "(the game list's switch), coming back to Halo 1 after the game")
    parser.add_argument("--null-clients", action="store_true", help="clients without a window, drawing nothing")
    parser.add_argument("--server-address", default="",
                        help="the server's address (default 127.0.0.2 on Linux, 127.0.0.1 elsewhere; with --game-list, one of this machine's own that is not loopback: "
                        "a game on loopback is not hosted for internet play; its announcements still go to loopback "
                        "alone)")
    parser.add_argument("--game-list", default="", metavar="LIST_SERVER",
                        help="the list server's list_server.py: the game list and a broker on this machine, and the "
                        "Halo 1 clients join from Online Games")
    parser.add_argument("--broker-delay", type=float, default=0.0,
                        help="seconds the broker holds each message (--game-list): a slow internet's join")
    parser.add_argument("--time-limit", type=int, default=0,
                        help="the game's time limit in minutes (0: the game type's own), for a game's end; "
                             "with --playlist every entry plays a timed copy of its game type, which has to be "
                             "a built-in one")
    parser.add_argument("--client-delay", type=float, default=4.0,
                        help="seconds between one client's start and the next's (a later client joins a game in "
                        "progress)")
    parser.add_argument("--join-invite", action="store_true",
                        help="with --game-list: the clients start in Halo 2 mode with the server's invite, as a "
                        "copy started again for a game of another title's list does (HALO_TITLE_JOIN), its menus "
                        "up (no network test)")
    parser.add_argument("--port-base", type=int, default=0, metavar="N",
                        help="every copy's game ports moved to N on (HALO_TEST_PORT_BASE; 0: 5150)")
    parser.add_argument("--latency-ms", type=float, default=0.0,
                        help="a round trip this long between the clients and the server (tools/udp_delay_proxy.py)")
    parser.add_argument("--jitter-ms", type=float, default=0.0,
                        help="with --latency-ms: each datagram's round trip this much more or less (half each way)")
    parser.add_argument("--work", required=True, help="the run's folder (made)")
    parser.add_argument("--env", action="append", help="NAME=VALUE for every copy")
    parser.add_argument("--server-env", action="append", help="NAME=VALUE for the server")
    parser.add_argument("--client-env", action="append", help="NAME=VALUE for each client (@N:NAME=VALUE for "
                        "client N alone)")
    args = parser.parse_args()
    global PORT_BASE
    PORT_BASE = args.port_base
    title_maps = args.h3_maps if args.title == 3 else args.h2_maps if args.title == 2 else None
    if not title_maps and args.title != 1:
        parser.error(f"--title {args.title} needs --h{args.title}-maps")
    title_maps = (f"maps_halo{args.title}", title_maps) if title_maps else None
    # (Halo 1: no mode picked)
    pack = f"halo{args.title}" if args.title != 1 else ""
    if not args.map:
        args.map = "riverworld" if args.title == 3 else "zanzibar" if args.title == 2 else "bloodgulch"

    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    game = str(Path(args.game).resolve())
    addresses = client_addresses(args.clients)
    # (Linux: the server on an address of its own, 127.0.0.2 by default: a
    # client's 127.0.0.1 is its own network.address - xnet.c -, so a server
    # there was joined as the client itself and refused; macOS: 127.0.0.1)
    server_address = args.server_address or ("127.0.0.2" if platform.system() == "Linux" else "127.0.0.1")
    processes = []

    def stop(*_):
        for process in processes:
            if process.poll() is None:
                process.terminate()
        time.sleep(3)
        for process in processes:
            if process.poll() is None:
                process.kill()
        # (a client's own restart, a game of another title's switch, is a new
        # process of the same program, in the same folder)
        for pid in leftover(game, work):
            try:
                os.kill(pid, signal.SIGKILL)
            except OSError:
                pass

    signal.signal(signal.SIGINT, lambda *_: (stop(), sys.exit(130)))
    signal.signal(signal.SIGTERM, lambda *_: (stop(), sys.exit(143)))

    common = pairs(args.env)
    listed = {}
    if args.game_list:
        here = Path(__file__).resolve().parent
        (work / "list").mkdir(exist_ok=True)
        (work / "brokers.txt").write_text(f"127.0.0.1:{BROKER_PORT}\n")
        with open(work / "broker.log", "w") as log:
            processes.append(subprocess.Popen([sys.executable, str(here / "mqtt_loopback_broker.py"), "--port",
                                               str(BROKER_PORT), "--log", str(work / "broker.log"),
                                               "--delay", str(args.broker_delay)],
                                              stdout=log, stderr=subprocess.STDOUT))
        with open(work / "list.log", "w") as log:
            processes.append(subprocess.Popen([sys.executable, str(Path(args.game_list).resolve()), "--address",
                                               "127.0.0.1", "--port", str(LIST_PORT), "--data", str(work / "list"),
                                               "--games-per-address", "50", "--lobby-brokers", "", "--opence-masters", "",
                                               "--delta-table", "http://127.0.0.1:9", "--playlist-maps",
                                               "http://127.0.0.1:9"],
                                              cwd=str(Path(args.game_list).resolve().parent), stdout=log,
                                              stderr=subprocess.STDOUT))
        print(f"game list: 127.0.0.1:{LIST_PORT}, broker 127.0.0.1:{BROKER_PORT}; logs in {work}", flush=True)
        listed = {
            "HALO_NET_ONLINE": "true",
            "HALO_NET_BROWSER": f"http://127.0.0.1:{LIST_PORT}",
            "HALO_NET_BROKERS_FILE": str(work / "brokers.txt"),
            "HALO_NET_STUN": "127.0.0.1:9",
        }
        time.sleep(2)
    server_folder = work / "server"
    gametype = "timed" if args.time_limit > 0 else args.gametype
    playlist = f"h{args.title}.txt"
    if args.playlist and Path(args.playlist).is_file():
        entries = Path(args.playlist).read_text()
    elif args.playlist:
        entries = "".join(f"{entry.strip()}\n" for entry in args.playlist.split(",") if entry.strip())
    else:
        entries = f"{args.map} {gametype}\n"
    # --time-limit with --playlist: every entry plays a timed copy of its own game type. (The limit used to be
    # written as the game type "timed" only, which a playlist's own entries never name: its games had no limit.)
    timed = {"timed": args.gametype} if args.time_limit > 0 else {}
    if args.time_limit > 0 and args.playlist:
        entries, timed = timed_entries(entries, timed)
    server_data = data_folder(server_folder, args.halo_maps, title_maps, (playlist, entries))
    if timed:
        (server_data / "admin" / "gametypes").mkdir(parents=True, exist_ok=True)
        for name, base in timed.items():
            (server_data / "admin" / "gametypes" / f"{name}.toml").write_text(
                f'base = "{base}"\nname = "Timed"\ntime_limit = {args.time_limit}\n')
    if args.gametype_file:
        gametypes = server_data / "admin" / "gametypes"
        gametypes.mkdir(parents=True, exist_ok=True)
        for file in args.gametype_file:
            (gametypes / Path(file).name).write_text(Path(file).read_text())
    server_env = environment(server_folder, server_data, "gl", {
        **listed,
        **({"HALO_NET_LIST_GAMES": "true", "HALO_DEDICATED_PUBLIC": "true"} if args.game_list else {}),
        **common,
        "HALO_DEDICATED": f"playlists/{playlist}",
        "HALO_DEDICATED_CONSOLE": "false",
        "HALO_DEDICATED_MINIMUM_PLAYERS": str(max(1, args.clients)),
        "HALO_NULL_RENDERER": "true",
        "HALO_NETWORK_TEST": "watch",
        "HALO_NETWORK_TEST_KILL": args.kill,
        "HALO_NET_ADDRESS": server_address,
        "HALO_NET_BROADCAST": ",".join(sorted(set(["127.0.0.1", server_address, *addresses]))),
        **pairs(args.server_env),
    }, pack)
    with open(server_folder / "out.log", "w") as log:
        processes.append(subprocess.Popen([str(Path(args.server_game).resolve()) if args.server_game else game],
                                          cwd=server_folder, env=server_env, stdout=log, stderr=subprocess.STDOUT))
    server_process = processes[-1]
    # (--latency-ms: the proxy between the clients' port base and the server's)
    client_port_base = 0
    if args.latency_ms > 0 or args.jitter_ms > 0:
        if args.game_list or args.halo1_clients:
            parser.error("--latency-ms takes neither --game-list nor --halo1-clients")
        server_base = PORT_BASE or 5150
        client_port_base = server_base + 100
        with open(work / "proxy.log", "w") as log:
            processes.append(subprocess.Popen(
                [sys.executable, str(Path(__file__).resolve().parent / "udp_delay_proxy.py"), "--host", server_address,
                 "--delay-ms", str(args.latency_ms / 2), "--jitter-ms", str(args.jitter_ms / 2), "--tcp",
                 "--log", str(work / "proxy.log"),
                 *[arg for port in range(40) for arg in ("--map", f"{client_port_base + port}:{server_base + port}")]],
                stdout=log, stderr=subprocess.STDOUT))
        print(f"proxy: pid {processes[-1].pid}, a round trip of {args.latency_ms:g} ms +- {args.jitter_ms:g}; "
              f"clients' ports from {client_port_base}, the server's from {server_base}", flush=True)
    print(f"server: pid {processes[-1].pid}, {' / '.join(entries.split(chr(10))[:-1])}; logs in {server_folder}",
          flush=True)
    time.sleep(args.server_start)

    invite = ""
    if args.join_invite:
        try:
            for line in (server_folder / "logs" / "debug.txt").read_text(errors="replace").splitlines():
                if "Invite players with this link" in line and "halo://join/" in line:
                    invite = "halo://join/" + line.split("halo://join/", 1)[1].split()[0]
        except OSError:
            pass
        print(f"the server's invite: {invite[:24] + '...' if invite else 'none'}", flush=True)
    for number, address in enumerate(addresses, 1):
        folder = work / f"client-{number}"
        client_set = args.client_h3_maps if args.title == 3 else args.client_h2_maps if args.title == 2 else None
        client_h2 = [folder_name for folder_name in (client_set or "").split(",") if folder_name]
        client_maps = ((title_maps[0], client_h2[min(number, len(client_h2)) - 1]) if client_h2 else title_maps)
        data = data_folder(folder, args.halo_maps, client_maps, None)
        extra = {
            **listed,
            **common,
            "HALO_NETWORK_TEST": "join",
            "HALO_TEST_INPUT": args.input or f"bot:{39 + 2 * number}",
            "HALO_NETWORK_TEST_SHOOT": args.shoot,
            "HALO_NET_ADDRESS": address,
            "HALO_NET_BROADCAST": address if not address.startswith("127.") else server_address,
            **({"HALO_NETWORK_TEST": "", "HALO_TITLE_JOIN": invite} if invite else {}),
            **({"HALO_TEST_PORT_BASE": str(client_port_base), "HALO_NETWORK_TEST_ADDRESS": server_address}
               if client_port_base else {}),
            **pairs(value for value in args.client_env or [] if not value.startswith("@")),
            # (@N:NAME=VALUE: client N's alone - a second client's own emblem, say)
            **pairs(value.split(":", 1)[1] for value in args.client_env or []
                    if value.startswith(f"@{number}:")),
        }

        if number > args.clients - args.halo1_clients:
            extra["HALO_PACK_MENUS"] = ""
            if args.game_list:
                extra["HALO_NETWORK_TEST"] = "browse:join"
            else:
                extra["HALO_CONNECT"] = server_address
        if args.null_clients:
            extra["HALO_NULL_RENDERER"] = "true"
        else:
            extra["HALO_HIDDEN_WINDOW"] = "true"
        env = environment(folder, data, args.renderer, extra, pack)
        with open(folder / "out.log", "w") as log:
            processes.append(subprocess.Popen([game], cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT))
        print(f"client-{number}: pid {processes[-1].pid} at {address}; logs in {folder}", flush=True)
        time.sleep(args.client_delay)

    def keep_shots():
        # (a client that starts again, a game of another title's switch,
        # numbers its frames from 0 again: each is kept under the time it was
        # taken, in shots/kept, as PNG)
        for number in range(1, args.clients + 1):
            shots = work / f"client-{number}" / "shots"
            kept = shots / "kept"
            for frame in sorted(shots.glob("*.bmp")):
                try:
                    if time.time() - frame.stat().st_mtime < 1.0:
                        continue
                    kept.mkdir(exist_ok=True)
                    stamp = time.strftime("%H%M%S", time.localtime(frame.stat().st_mtime))
                    target = kept / f"{stamp}-{frame.stem}.png"
                    if platform.system() == "Darwin":
                        subprocess.run(["sips", "-s", "format", "png", str(frame), "--out", str(target)],
                                       capture_output=True)
                    else:
                        subprocess.run(["convert", str(frame), str(target)], capture_output=True)
                    frame.unlink()
                except OSError:
                    pass

    deadline = time.time() + args.seconds
    while time.time() < deadline:
        keep_shots()
        if server_process.poll() is not None:
            print(f"server stopped by itself (exit {server_process.returncode})", flush=True)
            break
        time.sleep(2)
    stop()
    keep_shots()
    # (machines that joined, the clients' and any stranger's: a copy of the
    # game outside this run that found the server spoils the comparison)
    try:
        joined = (server_folder / "logs" / "debug.txt").read_text(errors="replace").count("server added machine @")
        # (the server's own machine is the first)
        if joined > args.clients + 1:
            print(f"warning: the server took {joined} machine joins for {args.clients} clients: a stranger "
                  "(another copy of the game on this machine) may have joined; check the server's debug.txt", flush=True)
    except OSError:
        pass
    names = ((["broker", "list"] if args.game_list else []) + ["server"] + (["proxy"] if client_port_base else []) +
             [f"client-{n}" for n in range(1, args.clients + 1)])
    for name, process in zip(names, processes):
        print(f"{name}: exit {process.returncode}")
    print(f"logs: {work}/*/out.log and */logs/debug.txt; compare with: grep 'network test' {work}/*/out.log")
    return 0


if __name__ == "__main__":
    sys.exit(main())
