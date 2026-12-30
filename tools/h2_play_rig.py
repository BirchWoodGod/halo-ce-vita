#!/usr/bin/env python3
"""A Halo 2 mode server to play on, on this computer: a headless server, a
few bots that join it and fight, and your own windowed copy of the game that
joins it. Builds nothing.

    python3 tools/h2_play_rig.py --game build/macos/ChupathingyCE.app/Contents/MacOS/chupathingy \\
        --h2-maps ~/mcc/halo2/h2_maps_win64_dx11 --halo-maps ~/halo/maps --bots 2

Nothing is announced anywhere: the server and every copy run with internet
play off (no game list, no Delta, no site, no brokers), and system link
announcements go to loopback alone. The maps are read where they are (the
copies' data folders link to them).

The server is on 127.0.0.1, for the copies on this computer. With --lan it
is on this computer's network address instead, so another computer on the
same network joins it (Direct IP, the address printed at the start); then
one copy on this computer can join too, not more (the copies here hear the
server's announcements on one port of 127.0.0.1, which only one of them
gets), so --lan has no bots.

Every copy gets its own folder under --work (HOME, saves, logs, data). The
session holds the lock file (--lock) from start to end, so tests that take
the same lock wait. Ctrl-C (or closing your window) stops the server and the
bots, by the process IDs this script started.

--no-player runs the server and the bots alone (a check that it works); the
bots then play for --seconds.
"""
import argparse
import fcntl
import os
import platform
import signal
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from h2_loopback_match import data_folder, environment, leftover  # noqa: E402


def lan_address():
    """this computer's address on its network (no packet is sent)"""
    probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        probe.connect(("192.0.2.1", 9))
        return probe.getsockname()[0]
    except OSError:
        return ""
    finally:
        probe.close()


# (--halo1: every copy in Halo 1, not Halo 2 mode)
HALO1 = False


def offline(env):
    """nothing published, nothing fetched"""
    if HALO1:
        env.pop("HALO_PACK_MENUS", None)
    env.update({
        "HALO_NET_ONLINE": "false",
        "HALO_NET_LIST_GAMES": "false",
        "HALO_DEDICATED_PUBLIC": "false",
        # (no list server at all: nor the legacy table fetched from it or
        # GitHub, so every copy keeps its built-in network version, the same
        # for all, and joins as soon as it starts)
        "HALO_NET_BROWSER": "",
        "HALO_NET_STUN": "127.0.0.1:9",
    })
    return env


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True, help="the game's executable (a --halo2 build)")
    parser.add_argument("--h2-maps", required=True, help="the folder of the Halo 2 maps (MCC's h2_maps_win64_dx11)")
    parser.add_argument("--halo-maps", required=True, help="Halo 1's maps folder (bloodgulch.map at least)")
    parser.add_argument("--maps", default="zanzibar lockout", help="the server's rotation, Slayer on each")
    parser.add_argument("--halo1", action="store_true",
                        help="every copy plays Halo 1 (not Halo 2 mode): --maps are Halo 1's, as bloodgulch putput")
    parser.add_argument("--gametype", default="slayer")
    parser.add_argument("--time-limit", type=int, default=0,
                        help="minutes each game lasts (a Slayer game type of the server's own, \"timed\"); 0: none")
    parser.add_argument("--bots", type=int, default=2, help="bot clients that join and fight (0 to 3)")
    parser.add_argument("--lan", action="store_true",
                        help="the server on this computer's network address, for another computer (no bots)")
    parser.add_argument("--address", default="", help="with --lan, the address (default: this computer's own)")
    parser.add_argument("--player-env", action="append", default=[], metavar="NAME=VALUE",
                        help="test: a setting for your copy (HALO_EXIT_AFTER=120, say)")
    parser.add_argument("--no-player", action="store_true", help="no window of yours: the server and bots alone")
    parser.add_argument("--seconds", type=float, default=180.0, help="with --no-player, how long it runs")
    parser.add_argument("--work", default=str(Path.home() / "h2-play-rig"), help="the session's folder (made)")
    parser.add_argument("--lock", default=os.environ.get("HALO_TEST_PORT_LOCK", ""),
                        help="the lock file the session holds (default: $HALO_TEST_PORT_LOCK; empty: none)")
    args = parser.parse_args()
    global HALO1
    HALO1 = args.halo1

    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    game = str(Path(args.game).resolve())
    address = (args.address or lan_address()) if args.lan else "127.0.0.1"
    if not address:
        print("no network address found: give --address", file=sys.stderr)
        return 1
    bots = 0 if args.lan else max(0, min(3, args.bots))

    lock = None
    if args.lock:
        lock = open(args.lock, "a")
        print(f"waiting for the lock {args.lock} (other tests hold it while they run)...", flush=True)
        fcntl.flock(lock, fcntl.LOCK_EX)

    processes = []

    def stop(*_):
        for process in processes:
            if process.poll() is None:
                process.terminate()
        time.sleep(3)
        for process in processes:
            if process.poll() is None:
                process.kill()
        for pid in leftover(game, work):
            try:
                os.kill(pid, signal.SIGKILL)
            except OSError:
                pass

    signal.signal(signal.SIGINT, lambda *_: (stop(), sys.exit(130)))
    signal.signal(signal.SIGTERM, lambda *_: (stop(), sys.exit(143)))

    gametype = "timed" if args.time_limit > 0 else args.gametype
    playlist = "".join(f"{name} {gametype}\n" for name in args.maps.split())
    folder = work / "server"
    data = data_folder(folder, args.halo_maps, args.h2_maps, playlist)
    if args.time_limit > 0:
        (data / "admin" / "gametypes").mkdir(parents=True, exist_ok=True)
        (data / "admin" / "gametypes" / "timed.toml").write_text(
            f'base = "{args.gametype}"\nname = "Timed"\ntime_limit = {args.time_limit}\n')
    env = offline(environment(folder, data, "gl", {
        "HALO_DEDICATED": "playlists/h2.txt",
        "HALO_DEDICATED_CONSOLE": "false",
        "HALO_DEDICATED_NAME": "Halo 2 rig",
        # (the game starts with the first copy, and the others join it
        # one at a time: copies on one computer share 127.0.0.1, and the
        # server tells their game traffic apart by port only once each has
        # played a few ticks alone, network_server_manager.c)
        "HALO_DEDICATED_MINIMUM_PLAYERS": "1",
        "HALO_NULL_RENDERER": "true",
        "HALO_NO_AUDIO": "1",
        "HALO_NETWORK_TEST": "watch",
        "HALO_NET_ADDRESS": address,
        "HALO_NET_BROADCAST": "127.0.0.1",
        "HALO_NET_MAP_SHARE": "false",
    }))
    with open(folder / "out.log", "w") as log:
        processes.append(subprocess.Popen([game], cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT))
    print(f"server: pid {processes[-1].pid} at {address}, {args.maps} ({args.gametype}); log {folder}/out.log",
          flush=True)
    time.sleep(25)

    def client(name, extra):
        folder = work / name
        data = data_folder(folder, args.halo_maps, args.h2_maps, None)
        env = offline(environment(folder, data, "gl", {
            "HALO_NET_ADDRESS": "127.0.0.1",
            "HALO_NET_BROADCAST": address,
            **extra,
        }))
        with open(folder / "out.log", "w") as log:
            processes.append(subprocess.Popen([game], cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT))
        print(f"{name}: pid {processes[-1].pid}; log {folder}/out.log", flush=True)

    def playing(folder, seconds=120.0):
        """waits until the copy's network test logs its game ticks, a few of
        them (or seconds pass)"""
        deadline = time.time() + seconds
        while time.time() < deadline:
            try:
                if (folder / "out.log").read_text(errors="replace").count("network test: tick") >= 3:
                    return True
            except OSError:
                pass
            time.sleep(1)
        print(f"{folder.name}: not playing yet; going on", flush=True)
        return False

    for number in range(1, bots + 1):
        client(f"bot-{number}", {
            "HALO_NETWORK_TEST": "join",
            # (asked at its address: copies on one computer share the port
            # the server's announcements reach)
            "HALO_NETWORK_TEST_ADDRESS": address,
            "HALO_TEST_INPUT": f"bot:{39 + 2 * number}",
            "HALO_NETWORK_TEST_SHOOT": "2",
            # (names with "bot" in them are a dedicated server's reserved names)
            "HALO_NETWORK_TEST_NAME": ["Johnson", "Keyes", "Miranda"][number - 1],
            "HALO_HIDDEN_WINDOW": "true",
            # (no sound: a bot's would play through this computer's speakers)
            "HALO_NO_AUDIO": "1",
        })
        # (the next joins once this one plays: its port is then the
        # server's, and a second copy of 127.0.0.1 can't take it)
        playing(work / f"bot-{number}")

    player = None
    if not args.no_player:
        client("player", {"HALO_CONNECT": address, **dict(pair.split("=", 1) for pair in args.player_env)})
        player = processes[-1]

    pids = " ".join(str(process.pid) for process in processes)
    print(f"""
Halo 2 rig running.
  Server: {address}{" (this computer's network address)" if args.lan else ""}, {args.maps}, {args.gametype}.
  Bots: {bots}.{'' if args.no_player else '''
  Your window joins the server by itself. If it doesn't, open
  Multiplayer > System Link > Direct IP and type ''' + address + '.'}
{"  Another computer on this network: Direct IP " + address + "." if args.lan else "  (Another computer joins with --lan instead.)"}
  Nothing is listed online; the maps are read where they are.
Stop: Ctrl-C here{'' if args.no_player else ', or quit your game'}; or kill {pids}.
Logs: {work}/*/out.log
""", flush=True)

    try:
        if player:
            # (until the player's window closes: a server that stops leaves
            # it at its menus, as a server gone away online does)
            said = False
            while player.poll() is None:
                if processes[0].poll() is not None and not said:
                    said = True
                    print("the server stopped; the game stays open until you quit it.", flush=True)
                time.sleep(2)
        else:
            deadline = time.time() + args.seconds
            while time.time() < deadline and processes[0].poll() is None:
                time.sleep(2)
    finally:
        stop()
        print("stopped.", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
