#!/usr/bin/env python3
"""A Halo 2 mode dedicated server and N joining clients on this machine:
headless server, isolated clients, logs kept per copy. Builds nothing.

    python3 tools/h2_loopback_match.py --game build/linux64/chupathingy \\
        --h2-maps ~/mcc/halo2/h2_maps_win64_dx11 --halo-maps ~/halo/maps \\
        --map zanzibar --gametype slayer --clients 2 --seconds 180 --work /tmp/h2match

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
in lockf/flock on a shared lock file if others test there too). Clients use
127.0.0.<10 + n> on Linux (the whole 127/8 is loopback) and 127.0.0.1 on
macOS, where the server tells them apart by their ports (a server takes one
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


def data_folder(folder, halo_maps, h2_maps, playlist):
    data = folder / "data"
    (data / "playlists").mkdir(parents=True, exist_ok=True)
    for name, target in (("maps", halo_maps), ("maps_halo2", h2_maps)):
        link = data / name
        if link.is_symlink() or link.exists():
            link.unlink()
        link.symlink_to(Path(target).resolve())
    if playlist:
        (data / "playlists" / "h2.txt").write_text(playlist)
    return data


def environment(folder, data, renderer, extra):
    for name in ("home", "save", "logs", "shots"):
        (folder / name).mkdir(parents=True, exist_ok=True)
    env = {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "HOME": str(folder / "home"),
        "HALO_DATA_ROOT": str(data),
        "HALO_SAVE_ROOT": str(folder / "save"),
        "HALO_LOG_ROOT": str(folder / "logs"),
        "HALO_SCREENSHOT_DIR": str(folder / "shots"),
        "HALO_NET_ONLINE": "false",
        "HALO_NET_BROWSER": "http://127.0.0.1:9",
        "HALO_MAP_REPOSITORIES": "http://127.0.0.1:9",
        "HALO_NET_MAPS_URL": "",
        "HALO_UPDATE_AUTO": "false",
        "HALO_DISCORD_APPLICATION": "",
        "HALO_NET_LIST_GAMES": "false",
        "HALO_NET_REPORT_GAMES": "false",
        "HALO_NET_REPORT_HOSTED": "false",
        "HALO_NET_REPORT_EVENTS": "false",
        "HALO_NET_JOIN_FROM_CLIPBOARD": "false",
        "HALO_NET_ALLOW_UPNP": "false",
        "HALO_DEDICATED_PUBLIC": "false",
        "HALO_PACK_MENUS": "halo2",
        "HALO_RENDERER": renderer,
    }
    # (a display for the clients' windows: the caller's)
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XDG_RUNTIME_DIR", "XAUTHORITY", "LD_LIBRARY_PATH"):
        if name in os.environ:
            env[name] = os.environ[name]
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


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True, help="the game's executable (a --halo2 build)")
    parser.add_argument("--h2-maps", required=True, help="the folder of the Halo 2 maps (MCC's h2_maps_win64_dx11)")
    parser.add_argument("--halo-maps", required=True, help="Halo 1's maps folder (bloodgulch.map at least)")
    parser.add_argument("--map", default="zanzibar")
    parser.add_argument("--gametype", default="slayer")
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
    parser.add_argument("--server-address", default="127.0.0.1",
                        help="the server's address (with --game-list, one of this machine's own that is not loopback: "
                        "a game on loopback is not hosted for internet play; its announcements still go to loopback "
                        "alone)")
    parser.add_argument("--game-list", default="", metavar="LIST_SERVER",
                        help="the list server's list_server.py: the game list and a broker on this machine, and the "
                        "Halo 1 clients join from Online Games")
    parser.add_argument("--broker-delay", type=float, default=0.0,
                        help="seconds the broker holds each message (--game-list): a slow internet's join")
    parser.add_argument("--time-limit", type=int, default=0,
                        help="the game's time limit in minutes (0: the game type's own), for a game's end")
    parser.add_argument("--client-delay", type=float, default=4.0,
                        help="seconds between one client's start and the next's (a later client joins a game in "
                        "progress)")
    parser.add_argument("--join-invite", action="store_true",
                        help="with --game-list: the clients start in Halo 2 mode with the server's invite, as a "
                        "copy started again for a game of another title's list does (HALO_TITLE_JOIN), its menus "
                        "up (no network test)")
    parser.add_argument("--work", required=True, help="the run's folder (made)")
    parser.add_argument("--env", action="append", help="NAME=VALUE for every copy")
    parser.add_argument("--server-env", action="append", help="NAME=VALUE for the server")
    parser.add_argument("--client-env", action="append", help="NAME=VALUE for each client")
    args = parser.parse_args()

    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    game = str(Path(args.game).resolve())
    addresses = client_addresses(args.clients)
    server_address = args.server_address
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
    server_data = data_folder(server_folder, args.halo_maps, args.h2_maps, f"{args.map} {gametype}\n")
    if args.time_limit > 0:
        (server_data / "admin" / "gametypes").mkdir(parents=True, exist_ok=True)
        (server_data / "admin" / "gametypes" / "timed.toml").write_text(
            f'base = "{args.gametype}"\nname = "Timed"\ntime_limit = {args.time_limit}\n')
    server_env = environment(server_folder, server_data, "gl", {
        **listed,
        **({"HALO_NET_LIST_GAMES": "true", "HALO_DEDICATED_PUBLIC": "true"} if args.game_list else {}),
        **common,
        "HALO_DEDICATED": "playlists/h2.txt",
        "HALO_DEDICATED_CONSOLE": "false",
        "HALO_DEDICATED_MINIMUM_PLAYERS": str(max(1, args.clients)),
        "HALO_NULL_RENDERER": "true",
        "HALO_NETWORK_TEST": "watch",
        "HALO_NETWORK_TEST_KILL": args.kill,
        "HALO_NET_ADDRESS": server_address,
        "HALO_NET_BROADCAST": ",".join(sorted(set(["127.0.0.1", *addresses]))),
        **pairs(args.server_env),
    })
    with open(server_folder / "out.log", "w") as log:
        processes.append(subprocess.Popen([game], cwd=server_folder, env=server_env, stdout=log, stderr=subprocess.STDOUT))
    server_process = processes[-1]
    print(f"server: pid {processes[-1].pid}, {args.map} {args.gametype}; logs in {server_folder}", flush=True)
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
        data = data_folder(folder, args.halo_maps, args.h2_maps, None)
        extra = {
            **listed,
            **common,
            "HALO_NETWORK_TEST": "join",
            "HALO_TEST_INPUT": args.input or f"bot:{39 + 2 * number}",
            "HALO_NETWORK_TEST_SHOOT": args.shoot,
            "HALO_NET_ADDRESS": address,
            "HALO_NET_BROADCAST": address if not address.startswith("127.") else "127.0.0.1",
            **({"HALO_NETWORK_TEST": "", "HALO_TITLE_JOIN": invite} if invite else {}),
            **pairs(args.client_env),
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
        env = environment(folder, data, args.renderer, extra)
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
    names = (["broker", "list"] if args.game_list else []) + ["server"] + [f"client-{n}" for n in range(1, args.clients + 1)]
    for name, process in zip(names, processes):
        print(f"{name}: exit {process.returncode}")
    print(f"logs: {work}/*/out.log and */logs/debug.txt; compare with: grep 'network test' {work}/*/out.log")
    return 0


if __name__ == "__main__":
    sys.exit(main())
