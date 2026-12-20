#!/usr/bin/env python3
"""Loads every Halo 2 multiplayer map in Halo 2 mode as a local game, one at
a time, and checks each copy's log for a halt ("EXCEPTION halt") and for the
game starting ("local machine is loaded"). Builds nothing.

    python3 tools/test_h2_mp_maps_load.py --game build/macos/ChupathingyCE.app/Contents/MacOS/chupathingy \\
        --h2-maps ~/mcc/halo2/maps --halo-maps ~/halo/maps --work /tmp/h2maps

Each map's copy gets its own folder under --work: its own HOME, save folder,
log folder and data folder (links to --halo-maps as maps and --h2-maps as
maps_halo2: nothing is copied). Nothing reaches the network: a local (split
screen) game, no game list, no map repositories, no downloads. Each copy is
stopped by its process ID once its game has started, halted or timed out.

--maps picks maps (comma separated); by default every map in --h2-maps that
is not a campaign level, the main menu or a shared map. Exit code 1 when any
map halted or did not start.
"""
import argparse
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

NOT_MULTIPLAYER = ("mainmenu", "shared", "single_player_shared")


def multiplayer_maps(folder):
    names = []
    for path in sorted(Path(folder).glob("*.map")):
        name = path.stem
        # (the campaign's levels start with their number: 00a_..., 08b_...)
        if name in NOT_MULTIPLAYER or name[:2].isdigit():
            continue
        names.append(name)
    return names


def environment(folder, data):
    return {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "HOME": str(folder / "home"),
        "HALO_DATA_ROOT": str(data),
        "HALO_SAVE_ROOT": str(folder / "save"),
        "HALO_LOG_ROOT": str(folder / "logs"),
        "HALO_SCREENSHOT_DIR": str(folder / "shots"),
        "HALO_NET_ONLINE": "false",
        "HALO_NET_BROWSER": "",
        "HALO_MAP_REPOSITORIES": "http://127.0.0.1:9",
        "HALO_NET_MAPS_URL": "",
        "HALO_UPDATE_AUTO": "false",
        "HALO_DISCORD_APPLICATION": "",
        "HALO_NET_LIST_GAMES": "false",
        "HALO_NET_REPORT_GAMES": "false",
        "HALO_NET_REPORT_HOSTED": "false",
        "HALO_NET_REPORT_EVENTS": "false",
        "HALO_NET_ALLOW_UPNP": "false",
        "HALO_PACK_MENUS": "halo2",
        "HALO_HIDDEN_WINDOW": "true",
        "HALO_NO_AUDIO": "1",
    }


def run_map(game, work, halo_maps, h2_maps, name, gametype, timeout, extra):
    folder = work / name
    data = folder / "data"
    data.mkdir(parents=True, exist_ok=True)
    for link_name, target in (("maps", halo_maps), ("maps_halo2", h2_maps)):
        link = data / link_name
        if link.is_symlink() or link.exists():
            link.unlink()
        link.symlink_to(Path(target).resolve())
    log = folder / "logs" / "debug.txt"
    if log.exists():
        log.unlink()
    env = environment(folder, data)
    env["HALO_NETWORK_TEST"] = f"local:{name}:{gametype}"
    env.update(extra)
    with open(folder / "out.log", "w") as out:
        process = subprocess.Popen([game], cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT)
    result, detail = "timed out", ""
    deadline = time.time() + timeout
    try:
        while time.time() < deadline:
            time.sleep(1)
            text = log.read_text(errors="replace") if log.exists() else ""
            if "EXCEPTION halt" in text:
                line = text[text.index("EXCEPTION halt"):].splitlines()[0]
                result, detail = "HALTED", line.strip()
                break
            if "local machine is loaded" in text:
                # (a few seconds of play: the scripts' first ticks)
                time.sleep(5)
                text = log.read_text(errors="replace")
                if "EXCEPTION halt" in text:
                    line = text[text.index("EXCEPTION halt"):].splitlines()[0]
                    result, detail = "HALTED", line.strip()
                else:
                    result = "ok"
                    # (the level's own: the main menu's are logged before it)
                    level = text[text.rfind(f"h2 scripts: {name}:"):] if f"h2 scripts: {name}:" in text else text
                    skipped = [l.split("h2 scripts: object name ", 1)[1].split()[0] for l in level.splitlines()
                               if "h2 scripts: object name " in l]
                    detail = f"object names that make nothing: {', '.join(skipped)}" if skipped else ""
                break
            if process.poll() is not None:
                result, detail = "quit", f"exit code {process.returncode}"
                break
    finally:
        if process.poll() is None:
            process.send_signal(signal.SIGTERM)
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
    return result, detail


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True)
    parser.add_argument("--h2-maps", required=True)
    parser.add_argument("--halo-maps", required=True)
    parser.add_argument("--work", required=True)
    parser.add_argument("--maps", default="")
    parser.add_argument("--gametype", default="slayer")
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument("--env", action="append", default=[], help="NAME=VALUE for every copy")
    args = parser.parse_args()

    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    names = [m for m in args.maps.split(",") if m] or multiplayer_maps(args.h2_maps)
    extra = dict(pair.split("=", 1) for pair in args.env)
    failed = 0
    for name in names:
        result, detail = run_map(str(Path(args.game).resolve()), work, args.halo_maps, args.h2_maps, name,
                                 args.gametype, args.timeout, extra)
        print(f"{name}: {result}{' - ' + detail if detail else ''}", flush=True)
        failed += result != "ok"
    print(f"{len(names) - failed} of {len(names)} maps started without a halt", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
