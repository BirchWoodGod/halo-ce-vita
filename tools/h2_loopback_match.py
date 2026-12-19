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
in lockf/flock on a shared lock file if others test there too). A server
takes one machine per address, so each client needs an address of its own:
on Linux 127.0.0.<10 + n> (the whole 127/8 is loopback); on macOS 127.0.0.1,
then this machine's other IPv4 addresses (a LAN address, a VPN's) and any
lo0 aliases (`sudo ifconfig lo0 alias 127.0.0.11`); with two or more
clients the server listens on the second address and every client joins it
there by address (HALO_CONNECT). Traffic to the machine's own addresses never
leaves it, but the server's port is open on that address while the match
runs.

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
import re
import signal
import subprocess
import sys
import time
from pathlib import Path


def local_addresses():
    """IPv4 addresses this machine has, 127.0.0.1 first"""
    found = []
    try:
        if platform.system() == "Darwin":
            text = subprocess.run(["ifconfig"], capture_output=True, text=True).stdout
        else:
            text = subprocess.run(["ip", "-4", "-o", "addr"], capture_output=True, text=True).stdout
    except OSError:
        text = ""
    for address in re.findall(r"inet (\d+\.\d+\.\d+\.\d+)", text):
        if address not in found:
            found.append(address)
    found.sort(key=lambda address: (address != "127.0.0.1", not address.startswith("127."), address))
    return found or ["127.0.0.1"]


def client_addresses(count):
    if platform.system() == "Linux":
        return [f"127.0.0.{10 + n}" for n in range(count)]
    addresses = local_addresses()
    if len(addresses) < count:
        sys.exit(f"{count} clients need {count} addresses of this machine; it has {', '.join(addresses)} "
                 "(add lo0 aliases: sudo ifconfig lo0 alias 127.0.0.11)")
    return addresses[:count]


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
    parser.add_argument("--input", default="", help="every client's scripted pad (default bot:<41 + 2n>)")
    parser.add_argument("--renderer", default="gl", help="the clients' renderer (gl, bgfx)")
    parser.add_argument("--halo1-clients", type=int, default=0,
                        help="the last this many clients start in Halo 1 and join by starting again in Halo 2 mode "
                        "(the game list's switch), coming back to Halo 1 after the game")
    parser.add_argument("--null-clients", action="store_true", help="clients without a window, drawing nothing")
    parser.add_argument("--work", required=True, help="the run's folder (made)")
    parser.add_argument("--env", action="append", help="NAME=VALUE for every copy")
    parser.add_argument("--server-env", action="append", help="NAME=VALUE for the server")
    parser.add_argument("--client-env", action="append", help="NAME=VALUE for each client")
    args = parser.parse_args()

    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    game = str(Path(args.game).resolve())
    addresses = client_addresses(args.clients)
    server_address = "127.0.0.1"
    # (macOS: a socket bound to 127.0.0.1 can't be reached at this machine's
    # other addresses, so with more than one client the server takes the
    # second client's address and every client joins it there by address)
    if platform.system() == "Darwin" and len(addresses) > 1:
        server_address = addresses[1]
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
    server_folder = work / "server"
    server_data = data_folder(server_folder, args.halo_maps, args.h2_maps, f"{args.map} {args.gametype}\n")
    server_env = environment(server_folder, server_data, "gl", {
        **common,
        "HALO_DEDICATED": "playlists/h2.txt",
        "HALO_DEDICATED_CONSOLE": "false",
        "HALO_DEDICATED_MINIMUM_PLAYERS": str(max(1, args.clients)),
        "HALO_NULL_RENDERER": "true",
        "HALO_NETWORK_TEST": "watch",
        "HALO_NET_ADDRESS": server_address,
        "HALO_NET_BROADCAST": ",".join(sorted(set([server_address, *addresses]))),
        **pairs(args.server_env),
    })
    with open(server_folder / "out.log", "w") as log:
        processes.append(subprocess.Popen([game], cwd=server_folder, env=server_env, stdout=log, stderr=subprocess.STDOUT))
    print(f"server: pid {processes[-1].pid}, {args.map} {args.gametype}; logs in {server_folder}", flush=True)
    time.sleep(args.server_start)

    for number, address in enumerate(addresses, 1):
        folder = work / f"client-{number}"
        data = data_folder(folder, args.halo_maps, args.h2_maps, None)
        extra = {
            **common,
            "HALO_NETWORK_TEST": "join",
            "HALO_TEST_INPUT": args.input or f"bot:{39 + 2 * number}",
            "HALO_NETWORK_TEST_SHOOT": args.shoot,
            "HALO_NET_ADDRESS": address,
            "HALO_NET_BROADCAST": address if address != "127.0.0.1" and not address.startswith("127.") else server_address,
            **pairs(args.client_env),
        }
        # (on macOS, by the server's address: a search's answer doesn't come
        # back across this machine's addresses)
        if platform.system() == "Darwin":
            extra["HALO_CONNECT"] = server_address
            extra["HALO_NET_BROADCAST"] = server_address
        if number > args.clients - args.halo1_clients:
            extra["HALO_PACK_MENUS"] = ""
            extra["HALO_CONNECT"] = server_address
        if args.null_clients:
            extra["HALO_NULL_RENDERER"] = "true"
        else:
            extra["HALO_HIDDEN_WINDOW"] = "true"
        env = environment(folder, data, args.renderer, extra)
        with open(folder / "out.log", "w") as log:
            processes.append(subprocess.Popen([game], cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT))
        print(f"client-{number}: pid {processes[-1].pid} at {address}; logs in {folder}", flush=True)
        time.sleep(4)

    deadline = time.time() + args.seconds
    while time.time() < deadline:
        if processes[0].poll() is not None:
            print(f"server stopped by itself (exit {processes[0].returncode})", flush=True)
            break
        time.sleep(2)
    stop()
    for name, process in zip(["server"] + [f"client-{n}" for n in range(1, len(processes))], processes):
        print(f"{name}: exit {process.returncode}")
    print(f"logs: {work}/*/out.log and */logs/debug.txt; compare with: grep 'network test' {work}/*/out.log")
    return 0


if __name__ == "__main__":
    sys.exit(main())
