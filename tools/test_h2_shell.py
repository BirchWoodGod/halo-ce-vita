#!/usr/bin/env python3
"""Halo 2 mode's shell: Halo 2's main menu is the main menu, and Halo's own
ui map never loads once the mode is on. Runs tools/h2_loopback_match.py
for each case and reads the clients' logs:

  pregame    a client joins the game's lobby from Halo 2's main menu
  outside    a client started with a server's address (--connect) joins it
  invite     a client started in Halo 2 mode with the server's invite (as a
             copy started again for a game of another title's list is)
             joins it from Halo 2's main menu
  list       a Halo 1 client picks the Halo 2 game in the game list, starts
             again in Halo 2 mode and joins it by its invite
  progress   a second client joins the game in progress
  failed     a client started with the invite of a game that is gone: the
             join fails and the client stays on Halo 2's main menu
  refused    (expected to fail: an older fault) a client started with an
             address whose port refuses it, another game heard meanwhile
  leave      a client leaves the game: back to Halo 2's main menu
  end        the game ends (a one minute time limit): back to Halo 2's main
             menu, then the next game
  lobby      (expected to fail until Halo 2's own pregame lobby lands) the
             lobby a joining client sees is Halo 2's

Every case fails on a "map kind: ui" line in a Halo 2 mode copy's log after
"Halo 2 mode is on". Nothing reaches the internet (the loopback tool's own
settings); the list case runs a list server and broker on this machine.

    python3 tools/test_h2_shell.py --game build/macos/ChupathingyCE.app/Contents/MacOS/chupathingy \\
        --h2-maps <Halo 2 maps> --halo-maps ~/halo-maps/maps --work /tmp/h2shell \\
        --game-list <list_server.py> --server-address <this machine's LAN address> \\
        --lock /path/to/port5150.lock [--only pregame,list]

The loopback runs host on port 5150: --lock takes a lock file around each
(lockf on macOS, flock on Linux) when others test on this machine too.
Exit status 0 when every case passes (an expected failure is not one).
"""
import argparse
import platform
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
BANNER = re.compile(r"^chupathingyce: ChupathingyCE \d")
MODE_ON = "Halo 2 mode is on"
UI_MAP = "map kind: ui:"


def segments(log):
    """each copy's lines (a copy started again appends to the same log)"""
    parts, current = [], []
    for line in log.splitlines():
        if BANNER.match(line) and current:
            parts.append(current)
            current = []
        current.append(line)
    if current:
        parts.append(current)
    return parts


def halo2_lines(folder):
    """the lines of the client's Halo 2 mode copies, from the mode's start"""
    try:
        log = (folder / "logs" / "debug.txt").read_text(errors="replace")
    except OSError:
        return []
    lines = []
    for part in segments(log):
        for index, line in enumerate(part):
            if MODE_ON in line:
                lines.extend(part[index:])
                break
    return lines


def after(lines, first, then):
    """whether a line with `then` comes after one with `first`"""
    seen = False
    for line in lines:
        if first in line:
            seen = True
        elif seen and then in line:
            return True
    return False


CASES = {
    "pregame": dict(clients=1, seconds=90, checks=[
        ("client-1", "the game loaded", lambda l: any("map kind: zanzibar" in x for x in l)),
        ("client-1", "the game played", lambda l: any("network test: tick" in x for x in l)),
    ]),
    "outside": dict(clients=1, seconds=130, client_env=["HALO_NETWORK_TEST=", "HALO_CONNECT=127.0.0.1"], checks=[
        ("client-1", "the address joined", lambda l: any("direct join: an address from the command line" in x for x in l)),
        ("client-1", "the game loaded", lambda l: any("map kind: zanzibar" in x for x in l)),
    ]),
    "invite": dict(clients=1, seconds=130, list=True, invite=True, checks=[
        ("client-1", "the invite joined from Halo 2's main menu",
         lambda l: any("halo2 shell: the invite's game joined" in x for x in l)),
        ("client-1", "the game loaded", lambda l: any("map kind: zanzibar" in x for x in l)),
    ]),
    "list": dict(clients=1, seconds=170, list=True, halo1=1, checks=[
        ("client-1", "the invite joined from Halo 2's main menu",
         lambda l: any("halo2 shell: joining an invite" in x for x in l)),
        ("client-1", "the game loaded", lambda l: any("map kind: zanzibar" in x for x in l)),
    ]),
    "progress": dict(clients=2, seconds=150, client_delay=50,
                     server_env=["HALO_DEDICATED_MINIMUM_PLAYERS=1"], checks=[
        ("client-1", "the first client's game loaded", lambda l: any("map kind: zanzibar" in x for x in l)),
        ("client-2", "the second client joined the game in progress",
         lambda l: any("network test: tick" in x for x in l)),
    ]),
    "failed": dict(clients=1, seconds=110, list=True, client_env=[
        "HALO_NETWORK_TEST=", "HALO_TITLE_JOIN=halo://join/" + "0123456789ab" * 5 + "0123"], checks=[
        ("client-1", "no game loaded", lambda l: not any("map kind: zanzibar" in x for x in l)),
        ("client-1", "the join's failure said on Halo 2's menu",
         lambda l: any("h2 menu: the join begun outside this menu failed" in x for x in l)),
        ("client-1", "Halo 2's main menu up after it",
         lambda l: after(l, "join begun outside this menu failed", "h2 menu: Halo 2's main menu is the main menu")),
    ]),
    "refused": dict(clients=1, seconds=110, client_env=["HALO_NETWORK_TEST=", "HALO_CONNECT=127.0.0.1:5199"],
                    xfail="an address join refused while another game is heard blocks in recv (before this change too)",
                    checks=[
        ("client-1", "the join's failure said on Halo 2's menu",
         lambda l: any("h2 menu: the join begun outside this menu failed" in x for x in l)),
    ]),
    "leave": dict(clients=1, seconds=110, client_env=["HALO_NETWORK_TEST_LEAVE=15"], checks=[
        ("client-1", "the game left", lambda l: any("network test: leaving the game" in x for x in l)),
        ("client-1", "Halo 2's main menu after it", lambda l: after(l, "network test: leaving the game", "map kind: mainmenu")),
    ]),
    "end": dict(clients=1, seconds=230, time_limit=1, checks=[
        ("client-1", "the game ended", lambda l: any("switching to postgame" in x for x in l)),
        ("client-1", "Halo 2's main menu after it", lambda l: after(l, "switching to postgame", "map kind: mainmenu")),
        ("client-1", "the next game loaded", lambda l: after(l, "switching to postgame", "map kind: zanzibar")),
    ]),
    "lobby": dict(clients=1, seconds=90, xfail="Halo 2's own pregame lobby (not landed yet)", checks=[
        ("client-1", "Halo 2's lobby up for the game", lambda l: any("h2 lobby:" in x for x in l)),
    ]),
}


def run_case(name, case, args):
    work = Path(args.work).resolve() / name
    command = [sys.executable, str(HERE / "h2_loopback_match.py"), "--game", args.game, "--h2-maps", args.h2_maps,
               "--halo-maps", args.halo_maps, "--clients", str(case["clients"]), "--seconds", str(case["seconds"]),
               "--null-clients", "--env", "HALO_NO_AUDIO=1", "--work", str(work)]
    if case.get("time_limit"):
        command += ["--time-limit", str(case["time_limit"])]
    if case.get("client_delay"):
        command += ["--client-delay", str(case["client_delay"])]
    for value in case.get("client_env", []):
        command += ["--client-env", value]
    for value in case.get("server_env", []):
        command += ["--server-env", value]
    if case.get("list"):
        if not args.game_list or not args.server_address:
            return None, "needs --game-list and --server-address"
        command += ["--game-list", args.game_list, "--server-address", args.server_address,
                    "--halo1-clients", str(case.get("halo1", 0)), "--broker-delay", str(args.broker_delay)]
        if case.get("invite"):
            command += ["--join-invite"]
    if args.lock:
        command = (["lockf", "-t", "900", args.lock] if platform.system() == "Darwin" else
                   ["flock", "-w", "900", args.lock]) + command
    work.mkdir(parents=True, exist_ok=True)
    with open(work / "match.txt", "w") as out:
        subprocess.run(command, stdout=out, stderr=subprocess.STDOUT)
    problems = []
    for number in range(1, case["clients"] + 1):
        lines = halo2_lines(work / f"client-{number}")
        if not lines:
            problems.append(f"client-{number}: no Halo 2 mode copy in its log")
            continue
        for line in lines:
            if UI_MAP in line:
                problems.append(f"client-{number}: Halo's ui map loaded in Halo 2 mode: {line.strip()}")
                break
    for client, what, check in case["checks"]:
        if not check(halo2_lines(work / client)):
            problems.append(f"{client}: {what}: not seen")
    return not problems, "; ".join(problems) or "ok"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True)
    parser.add_argument("--h2-maps", required=True)
    parser.add_argument("--halo-maps", required=True)
    parser.add_argument("--work", required=True)
    parser.add_argument("--game-list", default="", help="the list server's list_server.py (the invite and list cases)")
    parser.add_argument("--server-address", default="", help="this machine's LAN address (the invite and list cases)")
    parser.add_argument("--broker-delay", type=float, default=3.0)
    parser.add_argument("--lock", default="", help="a lock file taken around each loopback run")
    parser.add_argument("--only", default="", help="cases to run, comma separated (default: all)")
    args = parser.parse_args()
    args.game = str(Path(args.game).resolve())

    names = [n for n in args.only.split(",") if n] or list(CASES)
    failed = 0
    for name in names:
        case = CASES[name]
        passed, text = run_case(name, case, args)
        if passed is None:
            verdict = "SKIP"
        elif case.get("xfail"):
            verdict = "XPASS" if passed else "XFAIL"
            if not passed:
                text = f"{case['xfail']}: {text}"
        else:
            verdict = "PASS" if passed else "FAIL"
            failed += not passed
        print(f"{verdict} {name}: {text}", flush=True)
    print("FAIL" if failed else "PASS")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
