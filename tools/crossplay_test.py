#!/usr/bin/env python3
"""Cross-play test: a ChupathingyCE build against an OpenCE build, both ways.

Plays system link games on one Linux machine's loopback addresses, headless,
driven by the games' own automated test (port/linux/game/network_test.c,
in every build of both): our host with their client, and their host with
our client. Each direction plays Slayer to a short score on an Xbox map,
with the client leaving part way and coming back (a new copy, joining the
game in progress), then CTF. A ChupathingyCE dedicated server can also take
an OpenCE client and one of ours (--server). With --server-gametype gun_game
or infection, or a game type file (--server-gametype-file, played by its
name from the server's admin/gametypes/), the server plays that mode, and
our client must show the mode and the file's settings.

    python3 tools/crossplay_test.py build --repo . --ref v0.7.0b --out /tmp/ours --server
    python3 tools/crossplay_test.py build --repo ../opence --ref build-145 --out /tmp/theirs
    python3 tools/crossplay_test.py run \\
        --ours /tmp/ours/build/linux/chupathingy --theirs /tmp/theirs/build/linux/opence \\
        --server /tmp/ours/build/server-x86/chupathingyce-server \\
        --maps ~/halo/maps --ours-table table.json --work /tmp/crossplay --out result.json
    python3 tools/crossplay_test.py check --work /tmp/crossplay --out result.json

`build` makes a release build of a commit (git archive, configure.py
--release --pgo=off --lto=off, ninja linux), ours or OpenCE's: about two
minutes on 12 cores. With --portable, configure.py gets --portable too: the
build brings its own SDL 3 (libSDL3.so.0 beside the game), for OpenCE builds
that need a newer SDL 3 than the machine has. `check` checks an earlier
run's logs again.

--ours-table names a legacy table file (docs/delta-implementation.md, "Local override")
for our copies: how a build is made to announce, and join, an OpenCE number
its built-in table doesn't have yet, which is the claim the test checks
before a published table makes it. Without it ours uses what it was built
with. Nothing reaches the internet or a list server.

CROSSPLAY_WRAP, when set, is a command each copy runs under, given the
copy's folder and its game: the cross-play gate runs each in a sandbox of
its own (the command repository's tools/crossplay_sandbox.py, copy).

**Baselines.** Each build also plays itself the same way (control-ours,
control-theirs), at the same time. A step that fails across builds but
also fails in the host build's own baseline is a limit of that build or of
its test hooks, not a cross-play difference: it is reported, and doesn't
fail the run. (OpenCE build-145's host, for one, starts no game once a
client has changed team in its lobby, and drops a lobby that is quiet for
15 seconds: its second game never starts, with anyone.)

Each step is checked from every machine's log (the network test logs every
player's position, health, kills, deaths and score each second, at the same
game ticks on every machine):

| Step | Pass when |
| --- | --- |
| versions | the client's search finds the host and joins it |
| join | both machines log the game with both players |
| spawn | both players alive on both machines; positions logged at the same tick within 2 world units (median) |
| kills | every death the host counts (its scripted kills and the shots) is counted on the client within 2 s with the body dead there, and no body stands on the client a second after the host's died |
| client_damage | the client's shots reach the host (its reports dealt) |
| score | at the end of the Slayer game both machines agree on every player's score, kills and deaths, and someone has the variant's score |
| end_of_game | both machines reach the end (scores shown), then both play the next game (CTF) |
| rejoin | the client leaves; a new copy joins the game in progress, plays with both players and sees a death (in a mode game, a team game, the late client leaves instead when it is on the host's team, as a team game whose other team is gone ends; the new copy comes back at its address) |
| stability | no copy stops by itself (assertions a release build logs and goes on from are warnings) |
| line_of_sight | (control-ours only, where the first client's test shots also go through walls, `debug.network_test_shoot_walls`) the host logs (or, with `network.hit_line_of_sight` on, refuses) no more shots for want of a line of sight than went through walls, and some when any were hidden (no line from the camera to the target's edges; the host also tries points beside the camera, so it may take the rest); counted even though it is a baseline |

A Grifball direction (grifball; docs/bomb.md) has our host play Grifball, a
game type only machines with Delta Peer's bomb capability play, with an
OpenCE client joining its lobby and another its game in progress:

| Step | Pass when |
| --- | --- |
| refused | the host drops each OpenCE machine (no bomb capability) and the machine is told it cannot join |
| no_load | the machine joining in progress never loads the game (it would read it as Race) |
| plays_on | the host plays Grifball on after the drops, to its end |
| stability | as above: no copy stops by itself |

The ours-host direction is the check that a normal game with the same host
build is unchanged.

The game modes directions (swat, hardcore, gun_game, infection;
docs/modes.md) play the mode then CTF, our host with their client and their
host with ours (--only swat, --only hardcore, --only gun_game, --only
infection; one way alone with --only swat-ours-host or swat-theirs-host),
with the usual steps and one of the mode's own:

| Step | Pass when |
| --- | --- |
| no_shields | (swat) no living player on either machine ever logs a shield above zero |
| restore | (hardcore) after each kill the killer's health reads full on the host within 2 s (or, hit again within that second, above its reading before the kill) |
| levels | (gun_game) every machine logs the host's score to win, the map's weapon list's length (1 to 8), every second; and on our machines nearly every living player holds one weapon, on our host their level's |
| roles | (infection) every machine has each player on the host's team at the same seconds, with a zombie and a human seen on each; and on our machines the round leaves waiting, a living zombie holds one skull and nothing else, and no human holds one |

Gun Game is won at the weapon list's length, whatever the test's score, and
Infection by its round (no score ends it: the score step there is the two
machines' tables alone). In Infection the client that leaves is one whose
team keeps another player, so the round goes on.

The result, JSON:

    {"pass": true, "ours": {...}, "theirs": {...}, "directions": [
        {"name": "ours-host", "pass": true, "steps": {"join": {"pass": true,
        "detail": "...", "baseline_fails": false}, ...}, "warnings": [...],
        "versions": [...], "logs": "<folder>"}, ...]}

OpenCE's game is build/linux/opence from build-616; build/linux/halo is a
launcher that starts the opence beside it (and was the game before). Either
works as --theirs: each copy gets the other one too where it is there.

A copy that exits by itself within a few seconds, with an error status and
before its network test logs anything, never started (a binary or a library
missing beside it): its direction's versions step (the server's join steps)
says "the build did not start (exited in N s: its last output line)", and
the result marks the direction "did_not_start", which is not a cross-play
result.

Exit status 0 for a pass, 1 for a fail, 2 for a broken run (a binary or the
maps missing). Linux (loopback addresses 127.0.0.10 to .79 need nothing set
up there); 5 to 7 minutes, every direction at once, 11 copies at most.
"""

import argparse
import glob
import json
import os
import re
import shlex
import shutil
import signal
import statistics
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_logs import find_debug_log  # noqa: E402

# when each part happens
JOIN_DELAY = 0            # seconds from the host's launch to the client's
START_DELAY = 4           # seconds from the host's setup to its start (network_test_start): before the
                          # client's team change (5 s after it joins), after which OpenCE's host starts no game
KILL_INTERVAL = 5         # the host kills the last player this often (network_test_kill)
SHOOT_INTERVAL = 2        # each machine hits the next this often (network_test_shoot)
SCORE_TO_WIN = 8          # Slayer's score (network_test_score) on our hosts: long enough a first game
                          # that the returning copy (an OpenCE one takes 10 s or more to join a game in
                          # progress) still finds it under way
THEIR_HOST_SCORE = 6      # ... on OpenCE's, whose kills come slower (its scripted killer differs)
LATE_AT = 5               # seconds into the first game a second client joins it in progress ("late")
LEAVE_AT = 11             # ... the first client quits, once the late client plays (else LEAVE_LIMIT)
LEAVE_LIMIT = 30          # ... or then at the latest
LATE_PLAYS_BEFORE_LEAVING = 8  # ... or, the late client leaving instead (a mode game), once it played this long
BACK_AT = 14              # ... and comes back, a new copy on its address ("back"), as long after its leave
SECOND_GAME_PLAY = 30     # seconds of the second game (CTF) played before a direction ends
QUIET_LIMIT = 45          # ... or seconds the host logs no play after the first game, before it ends
NO_GAME_LIMIT = 90        # ... or seconds with no game at all
HARD_LIMIT = 420          # everything stops
INFECTION_LIMIT = 560     # ... an Infection direction: its round may last the 5-minute limit
INFECTION_KILL_INTERVAL = 50  # ... and its scripted kills and test shots come this often
MODES = ("swat", "hardcore", "gun_game", "infection")
MODE_STEP = {"swat": "no_shields", "hardcore": "restore", "gun_game": "levels", "infection": "roles"}
GUN_GAME_LINE = re.compile(r"network test: gun game: tick (\d+) player (\d+) score (-?\d+) of (-?\d+) "
    r"level's weapon \"(.*?)\" holds (\d+): \"(.*?)\"")
INFECTION_LINE = re.compile(r"network test: infection: tick (\d+) phase (\d+) player (\d+) role (\d+) team (\d+) "
    r"score (-?\d+) speed ([\d.]+) (alive|dead) weapons (\d+) skulls (\d+)")
MODE_START_DELAY = 14     # ... a team mode game on our host: after the OpenCE client's team change
                          # (its first settings put it on the host's team, then it changes 5 s after
                          # joining); a build whose lobby didn't wait for both teams in a game that
                          # may start alone started it with one team, which ended at once
                          # (network_rules_lobby_needs_both_teams)
EARLY_EXIT = 10           # a copy that exits by itself (error status) within this many seconds,
                          # before its network test logs a line, did not start
SERVER_RUN_SECONDS = 120
GRIFBALL_LATE_AT = 8      # seconds into the Grifball game the second OpenCE client joins it
GRIFBALL_PLAY = 45        # seconds of the Grifball game played before the direction ends

# steps an OpenCE host's test hooks don't do reliably, whoever its clients
# are: reported, never failing a run when the host is OpenCE's. Its host
# starts no game once a client has changed team in its lobby (the network
# test's clients do, 5 s after joining, and again in each lobby), and drops
# a lobby quiet for 15 s, so the second game's start is a race it can lose.
THEIR_HOST_QUIRKS = {"next_game"}

# an OpenCE build's game and its launcher: whichever --theirs names, the
# other is copied beside it too (build-616 on: halo starts the opence beside it)
SIBLINGS = ("opence", "halo")

# a program each copy runs under, given its folder and its game (a sandbox:
# the cross-play gate runs each copy where it can write its own folder
# alone, and sees neither the other copies' nor the results); none, the game
WRAP = shlex.split(os.environ.get("CROSSPLAY_WRAP", ""))

TICKS_PER_SECOND = 30
DEATH_SEEN_TICKS = 2 * TICKS_PER_SECOND
POSITION_TOLERANCE = 2.0

TICK_LINE = re.compile(r"network test: tick (\d+)(.*?) \| items .*? \| (playing|game over) to (-?\d+) \|.*? \| "
    r"hits (\d+) dealt (\d+) rejected (\d+) replayed (\d+) \| local (-?\d+)"
    r"(?:.*? \| vehicles (\d+) objects (\d+))?")
PLAYER = re.compile(r" player (\d+): (dead|\((-?[\d.]+) (-?[\d.]+) (-?[\d.]+)\) h(-?[\d.]+)/(-?[\d.]+).*?) "
    r"s(-?\d+) k(-?\d+) d(-?\d+) f(-?\d+) t(-?\d+) m(-?\d+)(?= player \d+:|$)")
VERSION_LINES = re.compile(r"(network version|legacy table: |legacy table is|joining a host|newer version of the network|"
    r"older version of the network|does not speak Delta)", re.I)
SIGHT_COUNTER = re.compile(r"network test: tick .*\| sight (\d+)")
WARNING_LINES = re.compile(r"(EXCEPTION|assert)", re.I)
TROUBLE_LINES = re.compile(r"(Segmentation fault|SIGSEGV|SIGABRT|Aborted|stack trace|crashed)", re.I)


def log(*args):
    print("crossplay:", *args, flush=True)


# ---------- running copies of the game

class Copy:
    """One copy of the game (or the server) with folders of its own."""

    def __init__(self, work, name, binary, kind, maps, env, seed=None, table=None, ce_maps=None):
        self.name = name
        self.kind = kind
        self.folder = os.path.join(work, name)
        self.process = None
        self.output = None
        self.returncode = None
        self.started_at = None
        if binary is None:
            return  # (a run's logs read again)
        shutil.rmtree(self.folder, ignore_errors=True)
        for sub in ("home", "data", "saves", "bin"):
            os.makedirs(os.path.join(self.folder, sub))
        self.binary = os.path.join(self.folder, "bin", os.path.basename(binary))
        shutil.copy2(binary, self.binary)
        # (a launcher's game, or a game's launcher, beside it as in the build)
        if os.path.basename(binary) in SIBLINGS:
            for sibling in SIBLINGS:
                source = os.path.join(os.path.dirname(binary), sibling)
                if sibling != os.path.basename(binary) and os.path.isfile(source):
                    shutil.copy2(source, os.path.join(self.folder, "bin", sibling))
        # (a portable build's own libraries, libSDL3.so.0, beside the game,
        # where it loads them from)
        for library in glob.glob(os.path.join(os.path.dirname(binary), "lib*.so*")):
            shutil.copy2(library, os.path.join(self.folder, "bin"))
        os.symlink(os.path.abspath(maps), os.path.join(self.folder, "data", "maps"))
        if ce_maps:
            # (Custom Edition maps and their resource maps: OpenCE's
            # custom_maps, which ChupathingyCE reads too)
            os.symlink(os.path.abspath(ce_maps), os.path.join(self.folder, "data", "custom_maps"))
        if seed:
            # (map caches made beforehand: OpenCE's precache on a new save
            # root can take longer than the test gives it)
            for entry in os.listdir(seed):
                source = os.path.join(seed, entry)
                target = os.path.join(self.folder, "saves", entry)
                if os.path.isdir(source):
                    shutil.copytree(source, target, symlinks=True)
                else:
                    shutil.copy2(source, target)
        self.env = {
            "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
            "HOME": os.path.join(self.folder, "home"),
            "HALO_DATA_ROOT": os.path.join(self.folder, "data"),
            "HALO_SAVE_ROOT": os.path.join(self.folder, "saves"),
            "HALO_UPDATE_AUTO": "false",
            "HALO_DISCORD_APPLICATION": "",
            "HALO_NET_ONLINE": "false",
            "HALO_NET_LIST_GAMES": "false",
            "HALO_NET_REPORT_GAMES": "false",
            "HALO_NET_REPORT_HOSTED": "false",
            "HALO_NET_REPORT_EVENTS": "false",
            "HALO_NET_BROWSER": "http://127.0.0.1:9",
            # (no map repository either: a test copy reaches nothing outside)
            "HALO_MAP_REPOSITORIES": "http://127.0.0.1:9",
            "HALO_NET_JOIN_FROM_CLIPBOARD": "false",
            "HALO_NET_ALLOW_UPNP": "false",
            "HALO_DEDICATED_PUBLIC": "false",
            "SDL_VIDEO_DRIVER": "dummy",
            # (muted: nobody listens to a test copy)
            "HALO_VOLUME": "0",
            "SDL_AUDIO_DRIVER": "dummy",
        }
        if "LD_LIBRARY_PATH" in os.environ:
            self.env["LD_LIBRARY_PATH"] = os.environ["LD_LIBRARY_PATH"]
        if table and kind == "ours":
            copied = os.path.join(self.folder, "legacy-table.json")
            shutil.copy2(table, copied)
            self.env["HALO_LEGACY_TABLE"] = copied
        self.env.update(env)

    def start(self):
        self.output = open(os.path.join(self.folder, "out.log"), "wb")
        self.started_at = time.time()
        self.process = subprocess.Popen(WRAP + [self.folder, self.binary] if WRAP else [self.binary], cwd=os.path.join(self.folder, "data"), env=self.env,
            stdout=self.output, stderr=subprocess.STDOUT, start_new_session=True)
        log(f"{self.name}: started")

    def running(self):
        return self.process is not None and self.process.poll() is None

    def stop(self, by_test=True):
        if self.process is None:
            return
        if self.process.poll() is None:
            try:
                os.killpg(self.process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            self.process.wait()
            self.returncode = "stopped by the test"
        else:
            self.returncode = self.process.returncode
            # (how long it ran, kept beside its logs for the checks, and for
            # check's run of them later)
            with open(os.path.join(self.folder, "exit.json"), "w") as file:
                json.dump({"status": self.returncode, "seconds": round(time.time() - self.started_at, 1)}, file)
        self.output.close()
        self.process = None

    def read(self, name):
        path = os.path.join(self.folder, name)
        if not os.path.exists(path):
            return []
        with open(path, "rb") as file:
            return file.read().decode("utf-8", "replace").splitlines()

    def out(self):
        return self.read("out.log")

    def not_started(self):
        """How the copy failed to start, or None: it exited by itself with
        an error status within EARLY_EXIT seconds, its network test having
        logged nothing (an OpenCE build-616 halo without its opence beside it
        prints "Expected the opence executable beside halo." and exits 1)"""
        lines = self.read("exit.json")
        if not lines:
            return None
        try:
            exited = json.loads("\n".join(lines))
        except ValueError:
            return None
        output = self.out()
        if exited.get("status") in (0, None) or exited.get("seconds", EARLY_EXIT) >= EARLY_EXIT or \
                any("network test:" in line for line in output):
            return None
        last = next((line.strip() for line in reversed(output) if line.strip()), "no output")
        return f"the build did not start (exited in {exited['seconds']:.0f} s: {last})"

    def debug(self):
        # (ChupathingyCE keeps it in the save root's logs folder since #1148,
        # older releases in the data folder's, OpenCE in the data folder
        # itself: run_logs.py)
        path = find_debug_log(os.path.join(self.folder, "saves"), os.path.join(self.folder, "data"))
        return self.read(os.path.relpath(path, self.folder)) if path else []


# ---------- reading a copy's log

class Game:
    """One game as a machine logged it: its seconds of play, in order. Each:
    (tick, {player: state}, playing, score_to_win, counters)."""

    def __init__(self):
        self.ticks = []
        self.host_game = None  # a client's: the host's game it is

    def at(self, tick):
        return next((entry[1] for entry in self.ticks if entry[0] == tick), None)

    def first(self):
        return self.ticks[0][0]

    def last(self):
        return self.ticks[-1][0]

    def over(self):
        return any(not entry[2] for entry in self.ticks)

    def end(self):
        """The players at the first second of the game's end, or None."""
        return next((entry[1] for entry in self.ticks if not entry[2]), None)

    def both(self):
        return sum(1 for entry in self.ticks if len(entry[1]) >= 2)


def read_games(lines):
    """A machine's games, split where the tick goes back (a new game), and
    the number of the host's scripted kills."""
    games = []
    scripted = 0
    last_tick = None
    for line in lines:
        if "network test: the first player kills the last" in line:
            scripted += 1
            continue
        match = TICK_LINE.search(line)
        if not match:
            continue
        tick = int(match.group(1))
        if last_tick is None or tick < last_tick:
            games.append(Game())
        last_tick = tick
        players = {}
        for player in PLAYER.finditer(match.group(2)):
            state = {"alive": player.group(2) != "dead", "score": int(player.group(8)), "kills": int(player.group(9)),
                "deaths": int(player.group(10)), "team": int(player.group(12)), "machine": int(player.group(13))}
            if state["alive"]:
                state["position"] = (float(player.group(3)), float(player.group(4)), float(player.group(5)))
                state["health"] = float(player.group(6))
                state["shield"] = float(player.group(7))
            players[int(player.group(1))] = state
        counters = {"hits": int(match.group(5)), "dealt": int(match.group(6)), "rejected": int(match.group(7))}
        if match.group(10) is not None:
            # (builds with the counting hook: the world's vehicles and objects)
            counters["vehicles"] = int(match.group(10))
            counters["objects"] = int(match.group(11))
        games[-1].ticks.append((tick, players, match.group(3) == "playing", int(match.group(4)), counters))
    return games, scripted


class Seconds:
    """A game's seconds by tick, for looking up the one nearest a tick: a
    machine that joined a game in progress logs at other ticks than the host."""

    def __init__(self, game):
        self.ticks = [entry[0] for entry in game.ticks]
        self.players = [entry[1] for entry in game.ticks]

    def near(self, tick, within=TICKS_PER_SECOND // 2):
        import bisect
        index = bisect.bisect_left(self.ticks, tick)
        best = None
        for candidate in (index - 1, index):
            if 0 <= candidate < len(self.ticks) and abs(self.ticks[candidate] - tick) <= within and \
                    (best is None or abs(self.ticks[candidate] - tick) < abs(self.ticks[best] - tick)):
                best = candidate
        return (self.ticks[best], self.players[best]) if best is not None else (None, None)


def tally(players):
    return {index: (state["kills"], state["deaths"]) for index, state in players.items()}


def match_games(host_games, client_games):
    """Which of the host's games each client game is: the one whose seconds
    agree with it most (the same ticks with the same kills and deaths)."""
    floor = 0
    for game in client_games:
        best, best_score = None, 0
        for number in range(floor, len(host_games)):
            seconds = Seconds(host_games[number])
            score = 0
            for entry in game.ticks:
                _, players = seconds.near(entry[0])
                if players is not None and tally(players) == tally(entry[1]):
                    score += 1
            if score > best_score:
                best, best_score = number, score
        game.host_game = best
        if best is not None:
            floor = best


def progress(copy):
    """The seconds of play a running copy has logged, by game."""
    games = []
    last = None
    try:
        with open(os.path.join(copy.folder, "out.log"), "rb") as file:
            for line in file:
                if b"network test: tick " not in line:
                    continue
                tick = int(line.split(b"network test: tick ")[1].split(b" ")[0])
                if last is None or tick < last:
                    games.append(0)
                games[-1] += 1
                last = tick
    except (OSError, ValueError, IndexError):
        pass
    return games


def latest_teams(copy):
    """Each machine's team in a running copy's last logged second
    (machine: team), from its players' lines; empty if none yet."""
    last = None
    try:
        with open(os.path.join(copy.folder, "out.log"), "rb") as file:
            for line in file:
                if b"network test: tick " in line:
                    last = line
    except OSError:
        return {}
    if last is None:
        return {}
    text = last.decode("utf-8", "replace")
    match = TICK_LINE.search(text)
    if not match:
        return {}
    return {int(player.group(13)): int(player.group(12)) for player in PLAYER.finditer(match.group(2))}


def distance(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


# ---------- the checks

def step(passed, detail):
    return {"pass": bool(passed), "detail": detail}


def check_direction(host, client, late, back, variants, leaver="first", score_to_win=SCORE_TO_WIN, teams=False):
    """The steps of one direction, from the host's and its clients' logs
    (leaver: which client left game 1 and came back, first or late;
    score_to_win: the host's; teams: a team game, won by a team's score)."""
    steps = {}
    host_games, scripted = read_games(host.out())
    clients = []
    for copy in (client, late, back):
        games, _ = read_games(copy.out())
        match_games(host_games, games)
        clients.append((copy, games))
    pairs = [(copy, game, host_games[game.host_game]) for copy, games in clients for game in games
        if game.host_game is not None]
    versions = sorted({line.strip() for copy in (host, client, late, back) for line in copy.out() + copy.debug()
        if VERSION_LINES.search(line)})

    joined = any("network test: joining" in line for line in client.out())
    steps["versions"] = step(joined, "the client found the host and joined" if joined else
        "the client never joined: its search found no host it would join (see the version lines)")
    played = bool(host_games) and any(game.both() for _, game, _ in pairs) and any(g.both() for g in host_games)
    steps["join"] = step(played, f"the host logged {sum(len(g.ticks) for g in host_games)} s of play, the clients "
        f"{sum(len(g.ticks) for _, games in clients for g in games)} s" if played else
        "no game with both players on both machines")
    if not played:
        for name in ("spawn", "kills", "client_damage", "score", "end_of_game", "next_game", "rejoin"):
            steps[name] = step(False, "not reached: no game joined")
        return steps, versions

    # positions at the same ticks
    gaps = []
    alive_both = False
    for _, game, host_game in pairs:
        seconds = Seconds(host_game)
        for tick, players, *_ in game.ticks:
            # (the same tick, or within a frame or two of it)
            _, other = seconds.near(tick, within=2)
            if not other:
                continue
            for index, state in players.items():
                seen = other.get(index)
                if state["alive"] and seen and seen["alive"]:
                    gaps.append(distance(state["position"], seen["position"]))
            if len(players) >= 2 and len(other) >= 2 and all(s["alive"] for s in players.values()) and \
                    all(s["alive"] for s in other.values()):
                alive_both = True
    if gaps:
        gaps.sort()
        median = statistics.median(gaps)
        detail = (f"both players alive on both machines: {alive_both}; positions compared at {len(gaps)} player-seconds, "
            f"median gap {median:.3f}, 95th {gaps[int(len(gaps) * 0.95)]:.3f}, largest {gaps[-1]:.3f} world units")
    else:
        median, detail = None, "no second logged by both machines with a living player"
    steps["spawn"] = step(alive_both and median is not None and median <= POSITION_TOLERANCE, detail)

    # deaths: every death the host counts is counted on the client present,
    # soon, with the body dead, and no body stands a second after the host's fell
    events = []
    for number, game in enumerate(host_games):
        before = {}
        for tick, players, *_ in game.ticks:
            for index, state in players.items():
                if index in before and state["deaths"] > before[index]:
                    events.append((number, tick, index, state["deaths"]))
                before[index] = state["deaths"]
    seen, delays, missed, standing, unwatched = 0, [], [], [], 0
    for number, tick, victim, count in events:
        watching = [(copy, game) for copy, game, _ in pairs if game.host_game == number and
            game.first() <= tick - TICKS_PER_SECOND and game.last() >= tick + DEATH_SEEN_TICKS]
        if not watching:
            unwatched += 1
            continue
        seconds = Seconds(host_games[number])
        for copy, game in watching:
            counted = next((entry[0] for entry in game.ticks if entry[0] >= tick - DEATH_SEEN_TICKS and
                victim in entry[1] and entry[1][victim]["deaths"] >= count), None)
            body = next((entry[0] for entry in game.ticks if tick - DEATH_SEEN_TICKS <= entry[0] <= tick + DEATH_SEEN_TICKS
                and victim in entry[1] and not entry[1][victim]["alive"]), None)
            if counted is not None and counted <= tick + DEATH_SEEN_TICKS and body is not None:
                seen += 1
                delays.append(max(counted, body) - tick)
            else:
                missed.append((copy.name.split("/")[-1], number + 1, tick, victim, f"counted at {counted}, body dead at {body}"))
            for entry in game.ticks:
                if tick + TICKS_PER_SECOND <= entry[0] <= tick + 2 * TICKS_PER_SECOND:
                    host_state = seconds.near(entry[0])[1] or {}
                    mine = entry[1].get(victim)
                    if mine and mine["alive"] and victim in host_state and not host_state[victim]["alive"]:
                        standing.append((copy.name.split("/")[-1], number + 1, entry[0], victim, mine["health"]))
    steps["kills"] = step(seen and not missed and not standing,
        f"{len(events)} deaths on the host ({scripted} scripted kill lines; {unwatched} while no client was there); "
        f"{seen} seen on the client, counted and the body dead, within {DEATH_SEEN_TICKS // TICKS_PER_SECOND} s"
        + (f" (at most {max(delays)} ticks after the host's second)" if delays else "")
        + (f"; not seen (client, game, tick, player): {missed}" if missed else "")
        + (f"; bodies alive on the client a second after the host's died (client, game, tick, player, health): {standing}"
           if standing else ""))

    dealt = max((entry[4]["dealt"] for game in host_games for entry in game.ticks), default=0)
    rejected = max((entry[4]["rejected"] for game in host_games for entry in game.ticks), default=0)
    sent = sum(max((entry[4]["hits"] for game in games for entry in game.ticks), default=0) for _, games in clients)
    steps["client_damage"] = step(dealt > 0, f"the clients reported {sent} hits; the host dealt {dealt}, refused {rejected}")

    # hits through walls (our clients' test shots with debug.network_test_shoot_walls)
    # logged (refused with network.hit_line_of_sight on) for want of a line of sight, and no more than them
    if host.kind == "ours" and all(copy.kind == "ours" for copy, _ in clients):
        counts = [int(match.group(1)) for line in host.out() for match in [SIGHT_COUNTER.search(line)] if match]
        shots = [line for copy, _ in clients for line in copy.out() if "network test: player" in line and "shoots player" in line]
        walled = sum("through a wall" in line for line in shots)
        # (the host takes a shot any of the shooter's points sees, a little to
        # either side and above the camera too: one the camera's line alone
        # missed may be in sight there, so some are owed only by the hidden
        # ones, which no line from the camera to the target's edges reaches)
        hidden = sum("(hidden)" in line for line in shots)
        if counts and walled:
            sight = max(counts)
            steps["line_of_sight"] = step(sight <= walled and (sight > 0 or not hidden),
                f"the clients' test shots: {len(shots) - walled} in sight, {walled} through walls ({hidden} hidden); "
                f"the host logged or refused {sight} for want of a line of sight")

    # the first game's end, on the host and the client there then
    first = host_games[0]
    host_end = first.end()
    client_end = next((game.end() for _, game, _ in pairs if game.host_game == 0 and game.end()), None)

    def table(players):
        return {index: (state["score"], state["kills"], state["deaths"]) for index, state in (players or {}).items()}

    # (a player's score, or in a team game a team's: its players' together)
    team_scores = {}
    for state in (host_end or {}).values():
        team_scores[state["team"]] = team_scores.get(state["team"], 0) + state["score"]
    best = max([score for score, _, _ in table(host_end).values()] + (list(team_scores.values()) if teams else []),
        default=0)
    reached = score_to_win is None or best >= score_to_win
    steps["score"] = step(host_end is not None and table(host_end) == table(client_end) and reached,
        f"at the end of game 1 (player: score, kills, deaths) the host {table(host_end) or 'never ended'}, the client "
        f"{table(client_end) or 'never ended'}; "
        + ("no score ends this game" if score_to_win is None else f"to win {score_to_win}")
        + (" (a team's)" if teams and score_to_win is not None else ""))
    second = len(host_games) >= 2 and any(entry[2] for entry in host_games[1].ticks)
    second_client = any(game.host_game == 1 and any(entry[2] for entry in game.ticks) for _, game, _ in pairs)
    # (back in the lobby: the client's log after the game's end)
    lobby = any("switching to pregame" in line for copy, games in clients for line in copy.debug()
        if games and any(game.host_game == 0 and game.over() for game in games))
    steps["end_of_game"] = step(host_end is not None and client_end is not None and lobby,
        f"game 1 ({variants[0]}) over on the host: {host_end is not None}, on the client: {client_end is not None}; "
        f"the client back in the host's lobby: {lobby}")
    steps["next_game"] = step(second and second_client,
        f"game 2 ({variants[1]}) played on the host: {second}, on the client: {second_client}")

    # the world: with the counting hook, the vehicles each machine has, at
    # the same seconds (a map's placed vehicles all there on every machine)
    counts = []
    for copy, game, host_game in pairs:
        seconds = Seconds(host_game)
        host_counts = {entry[0]: entry[4] for entry in host_game.ticks}
        for entry in game.ticks:
            tick, _ = seconds.near(entry[0], within=2)
            if tick is not None and "vehicles" in entry[4] and "vehicles" in host_counts.get(tick, {}):
                counts.append((copy.name.split("/")[-1], entry[0], host_counts[tick]["vehicles"], entry[4]["vehicles"],
                               host_counts[tick]["objects"], entry[4]["objects"]))
    if counts:
        first = counts[min(5, len(counts) - 1)]
        differ = [c for c in counts if c[2] != c[3]]
        # (two seconds allowed to differ: a second's lag at a game's start or
        # end, as the clients see the world change)
        steps["vehicles"] = step(len(differ) <= 2, f"vehicles (host, client) at {len(counts)} seconds: e.g. {first[2]} and "
            f"{first[3]}, objects {first[4]} and {first[5]}; seconds that differ: {len(differ)}"
            + (f", first (client, tick, host, client): {[c[:4] for c in differ[:5]]}" if differ else ""))

    # join in progress: a second client joins game 1 under way, and the first,
    # having left, comes back to it
    parts = []
    passed = True
    for copy, games in clients[1:]:
        joined = any("network test: joining" in line for line in copy.out())
        in_progress = bool(games) and games[0].host_game == 0 and games[0].first() > 3 * TICKS_PER_SECOND
        both = sum(game.both() for game in games)
        death = any(not state["alive"] or state["deaths"] > 0 for game in games for entry in game.ticks
            for state in entry[1].values())
        passed = passed and joined and in_progress and both >= 5 and death
        role = copy.name.split("/")[-1]
        parts.append(f"{role}: joined {joined}, into game 1 in progress {in_progress}"
            + (f" (from tick {games[0].first()})" if games else "") + f", {both} s with the others, a death seen {death}")
    # (the leaving client's last second before the host's game 1 ended)
    _, left_games = clients[1 if leaver == "late" else 0]
    left = bool(left_games) and left_games[0].host_game == 0 and bool(host_games) and \
        left_games[-1].last() < host_games[0].last() - 3 * TICKS_PER_SECOND
    steps["rejoin"] = step(passed and left, f"the {leaver} client left game 1: {left}; " + "; ".join(parts))
    return steps, versions


def overlapping(game, others):
    """The one of another machine's games whose seconds span most of this
    one's (a new game starts its ticks again), or None"""
    def overlap(other):
        return min(game.last(), other.last()) - max(game.first(), other.first())
    found = [other for other in others if other.ticks and overlap(other) > 0]
    return max(found, key=overlap) if found else None


def around(game, tick):
    """A game's seconds around a tick: (before, after, share), the same one
    twice (share 0) when it logged that tick, else the two a second apart at
    most on either side and how far between them the tick is; None if not"""
    import bisect
    ticks = [entry[0] for entry in game.ticks]
    index = bisect.bisect_left(ticks, tick)
    if index < len(ticks) and ticks[index] == tick:
        return game.ticks[index][1], game.ticks[index][1], 0.0
    if 0 < index < len(ticks) and ticks[index] - ticks[index - 1] <= TICKS_PER_SECOND:
        return game.ticks[index - 1][1], game.ticks[index][1], (tick - ticks[index - 1]) / (ticks[index] - ticks[index - 1])
    return None


def server_mode_of(args):
    """The server's mode and its game type file's settings: (mode or None,
    {setting: value}). The mode is the game type's name, or its file's base."""
    settings = {}
    mode = getattr(args, "server_gametype", None) if getattr(args, "server_gametype", None) in ("gun_game", "infection") else None
    path = getattr(args, "server_gametype_file", None)
    if path:
        for line in open(path):
            found = re.match(r'\s*(\w+)\s*=\s*"?([\w.-]+)"?', line)
            if found:
                settings[found.group(1)] = found.group(2)
        if settings.get("base") in ("gun_game", "infection"):
            mode = settings["base"]
        elif settings.get("mode") in ("gun_game", "infection"):
            mode = settings["mode"]
    return mode, settings


def check_server_mode(ours, mode, settings, steps):
    """A mode game on our server: our client shows the mode, and what the
    game type file set (Infection's zombie speed, Gun Game's weapon order
    and score to win)."""
    out = ours.out()
    if mode == "infection":
        lines = [match for line in out for match in [INFECTION_LINE.search(line)] if match]
        speed = int(settings.get("zombie_speed", 150)) / 100.0
        phases = sorted({int(match.group(2)) for match in lines})
        zombies = [match for match in lines if int(match.group(2)) == 2 and int(match.group(4)) == 2 and
            match.group(8) == "alive"]
        humans = [match for match in lines if int(match.group(2)) == 2 and int(match.group(4)) == 1 and
            match.group(8) == "alive"]
        right = sum(1 for match in zombies if abs(float(match.group(7)) - speed) < 0.01)
        skulls = sum(1 for match in zombies if int(match.group(9)) == 1 and int(match.group(10)) == 1)
        steps["mode"] = step(2 in phases and zombies and humans and right >= 0.9 * len(zombies) and
            skulls >= 0.8 * len(zombies),
            f"infection on our client: {len(lines)} lines, phases {phases}; living zombie seconds {len(zombies)}, "
            f"at speed {speed:.2f} {right}, with their skull alone {skulls}; living human seconds {len(humans)}")
    elif mode == "gun_game":
        lines = [match for line in out for match in [GUN_GAME_LINE.search(line)] if match]
        to_win = sorted({int(match.group(4)) for match in lines})
        order = settings.get("weapon_order", "strongest")
        first = {"strongest": "rocket", "weakest": "pistol"}.get(order)
        at_zero = [match for match in lines if int(match.group(3)) == 0]
        right = sum(1 for match in at_zero if first and first in match.group(5).lower() and
            "plasma" not in match.group(5).lower())
        held = sum(1 for match in lines if int(match.group(6)) == 1 and match.group(5) == match.group(7))
        steps["mode"] = step(bool(lines) and len(to_win) == 1 and 1 <= to_win[0] <= 8 and
            (first is None or (at_zero and right == len(at_zero))) and held >= 0.85 * len(lines),
            f"gun game on our client: {len(lines)} lines, score to win {to_win}; weapon order {order}: "
            f"level 0's weapon {sorted({match.group(5) for match in at_zero})} ({right} of {len(at_zero)} right); "
            f"the level's weapon held alone {held}")


def check_server(server, theirs, ours, mode=None, settings=None):
    """A dedicated server of ours with their client and ours: both join and
    play the server's game and see the same game (each other's player where
    the other has it, the same kills and deaths). The network test's
    scripted kills and shots are a host's, which a server doesn't run, so
    this is the clients' agreement only. A mode game is checked on our
    client too (check_server_mode)."""
    steps = {}
    if mode:
        check_server_mode(ours, mode, settings or {}, steps)
    games = {copy.name: read_games(copy.out())[0] for copy in (theirs, ours)}
    for copy in (theirs, ours):
        played = sum(game.both() for game in games[copy.name])
        steps[f"join_{copy.kind}"] = step(played >= 10, f"{copy.name}: {played} s played with both players")
    # (a client that got into the game after it began logs its seconds at
    # other ticks than the other client: each second of ours is compared with
    # theirs at the same tick, or between their two seconds around it)
    gaps, agree, differ = [], 0, []
    for game in games[ours.name]:
        other_game = overlapping(game, games[theirs.name])
        if not other_game:
            continue
        for tick, players, *_ in game.ticks:
            found = around(other_game, tick)
            if not found:
                continue
            before, after, share = found
            if len(before) != len(players) or len(after) != len(players) or len(players) < 2:
                continue
            for index, state in players.items():
                seen, next_seen = before.get(index), after.get(index)
                if state["alive"] and seen and seen["alive"] and next_seen and next_seen["alive"]:
                    position = tuple(a + (b - a) * share for a, b in zip(seen["position"], next_seen["position"]))
                    gaps.append(distance(state["position"], position))
            if tally(players) in (tally(before), tally(after)):
                agree += 1
            else:
                differ.append(tick)
    median = statistics.median(gaps) if gaps else None
    steps["same_game"] = step(bool(gaps) and median <= POSITION_TOLERANCE and agree > 0 and len(differ) <= 2,
        (f"positions compared at {len(gaps)} player-seconds, median gap {median:.3f}, largest {max(gaps):.3f}; "
        if gaps else "no second logged by both clients; ") +
        f"kills and deaths the same at {agree} seconds, different at {len(differ)} (two allowed: a second's lag)")
    return steps


def not_started(copies):
    """One line for the copies that never started, or None"""
    found = [(copy.name.split("/")[-1], copy.not_started()) for copy in copies]
    found = [(name, text) for name, text in found if text]
    if not found:
        return None
    return "; ".join(f"{name}: {text}" for name, text in found)


def stability(copies):
    trouble, warnings = {}, {}
    for copy in copies:
        found = [line.strip() for line in copy.out() + copy.debug() if TROUBLE_LINES.search(line)][:3]
        if copy.returncode not in (None, "stopped by the test"):
            found.insert(0, f"exited by itself, status {copy.returncode}")
        if found:
            trouble[copy.name] = found
        warned = {}
        for line in copy.debug():
            if WARNING_LINES.search(line):
                key = re.sub(r"^\S+ \S+\s+", "", line.strip())
                key = re.sub(r"\(release build.*\)$", "(release build)", key)
                warned[key] = warned.get(key, 0) + 1
        if warned:
            warnings[copy.name] = [f"{text} x{count}" for text, count in sorted(warned.items())][:5]
    return step(not trouble, "every copy ran until the test stopped it" if not trouble else trouble), warnings


def check_grifball(host, client, late):
    """The Grifball direction: each OpenCE machine dropped (the lobby's and
    the game in progress's), told so, never loading the game; the host
    playing on"""
    steps = {}
    host_lines = host.out() + host.debug()
    drops = sum(1 for line in host_lines if "has no bomb capability" in line)
    told = [copy.name for copy in (client, late) if any("unable to join game" in line or
        "rejection_code" in line for line in copy.out() + copy.debug())]
    steps["refused"] = step(drops >= 2 and len(told) == 2, f"the host dropped {drops} machine(s); told: {told or 'none'}")
    loaded = [line for line in late.out() + late.debug() if "joined the game in progress" in line]
    steps["no_load"] = step(not loaded, "the late OpenCE machine never loaded the game" if not loaded else loaded[0])
    host_games, _ = read_games(host.out())
    played = sum(len(game.ticks) for game in host_games)
    ended = any(game.over() for game in host_games)
    steps["plays_on"] = step(played >= 20, f"the host logged {played} s of Grifball, the game over: {ended}")
    return steps


def check_mode(mode, host, client, late, back, steps):
    """The game modes' own step (docs/modes.md), added to a direction's
    usual steps from the first game's logs: SWAT's no shields on either
    machine, Hardcore's restore of the killer on the host."""
    host_games, _ = read_games(host.out())
    if not host_games:
        steps[MODE_STEP[mode]] = step(False, "not reached: no game")
        return
    first = host_games[0]
    if mode == "gun_game":
        check_gun_game(host, (client, late, back), host_games, steps)
    elif mode == "infection":
        check_infection(host, (client, late, back), host_games, steps)
    elif mode == "swat":
        # (the first game's seconds alone, on each machine: the second game
        # is CTF, with shields)
        shields = []
        for copy in (host, client, late, back):
            games, _ = read_games(copy.out())
            if copy is not host:
                match_games(host_games, games)
            for game in games:
                if (copy is host and game is not first) or (copy is not host and game.host_game != 0):
                    continue
                for tick, players, *_ in game.ticks:
                    for index, state in players.items():
                        if state["alive"] and state.get("shield", 0.0) > 0.0:
                            shields.append((copy.name.split("/")[-1], tick, index, state["shield"]))
        steps["no_shields"] = step(not shields, "no living player logged a shield above zero on any machine" if not shields
            else f"shields above zero (copy, tick, player, shield): {shields[:8]}")
    else:
        restored, missed, hit_after = 0, [], 0
        before = {}
        health_before = {}
        for tick, players, *_ in first.ticks:
            for index, state in players.items():
                if index in before and state["kills"] > before[index]:
                    # (the killer, whichever player it is (the scripted
                    # killer differs by direction), back to full within 2 s)
                    later = [entry[1].get(index) for entry in first.ticks if tick <= entry[0] <= tick + 2 * TICKS_PER_SECOND]
                    alive = [killer for killer in later if killer and killer["alive"]]
                    full = any(killer["health"] >= 0.99 for killer in alive)
                    # (or restored and hit again before the next second's
                    # line: the health a second after the kill is above the
                    # last before it, which a body's health never is by
                    # itself, and the shots of a three-player game come
                    # every second or so)
                    previous = health_before.get(index)
                    risen = bool(alive) and previous is not None and alive[0]["health"] > previous + 0.005
                    if full or risen:
                        restored += 1
                        hit_after += 0 if full else 1
                    elif alive:
                        missed.append((tick, index, [killer["health"] for killer in alive]))
                before[index] = state["kills"]
                if state["alive"]:
                    health_before[index] = state["health"]
                else:
                    health_before.pop(index, None)
        steps["restore"] = step(restored > 0 and not missed,
            f"{restored} kill(s) with the killer's health back to full on the host within 2 s"
            + (f" ({hit_after} of them hit again within the second, their health still above the last before the kill)"
               if hit_after else "")
            + (f"; not restored (tick, killer, killer's health after): {missed[:6]}" if missed else ""))


def first_game_lines(copy, pattern, games):
    """A copy's mode lines (the matches of pattern) from its part of the
    host's first game (games: its games that are that one, the first in its
    log): those before its log's first second of a later game."""
    found = []
    ticks_seen = 0
    limit = sum(len(game.ticks) for game in games)
    for line in copy.out():
        if TICK_LINE.search(line):
            ticks_seen += 1
            continue
        if ticks_seen > limit:
            break
        match = pattern.search(line)
        if match:
            found.append(match)
    return found


def game_one(copy, host, host_games):
    """A copy's games that are the host's first."""
    games, _ = read_games(copy.out())
    if copy is host:
        return games[:1]
    match_games(host_games, games)
    return [game for game in games if game.host_game == 0]


def check_gun_game(host, clients, host_games, steps):
    """Gun Game's step: the score to win is the weapon list's length on
    every machine, and our machines' players hold one weapon."""
    first = host_games[0]
    to_win = sorted({entry[3] for entry in first.ticks if entry[2]})
    problems = []
    if len(to_win) != 1 or not 1 <= to_win[0] <= 8:
        problems.append(f"the host's score to win was {to_win}, not one number from 1 to 8")
    compared = 0
    for copy in clients:
        for game in game_one(copy, host, host_games):
            for entry in game.ticks:
                if not entry[2]:
                    continue
                compared += 1
                if to_win and entry[3] != to_win[-1]:
                    problems.append(f"{copy.name.split('/')[-1]} tick {entry[0]}: to win {entry[3]}, the host {to_win[-1]}")
    held = {}
    for copy in (host,) + tuple(clients):
        if copy.kind != "ours":
            continue
        games = game_one(copy, host, host_games)
        lines = first_game_lines(copy, GUN_GAME_LINE, games) if games else []
        one = sum(1 for match in lines if int(match.group(6)) == 1)
        right = sum(1 for match in lines if int(match.group(6)) == 1 and match.group(5) == match.group(7))
        held[copy.name.split("/")[-1]] = (len(lines), one, right)
        if not lines:
            if games:
                problems.append(f"{copy.name.split('/')[-1]}: no Gun Game lines (the mode was not on there)")
            continue
        if one < 0.85 * len(lines):
            problems.append(f"{copy.name.split('/')[-1]}: a living player held one weapon in only {one} of {len(lines)} player-seconds")
        if copy is host and right < 0.85 * len(lines):
            problems.append(f"{copy.name.split('/')[-1]}: the level's weapon in hand in only {right} of {len(lines)} player-seconds")
    steps["levels"] = step(not problems and compared > 0,
        f"score to win {to_win} on the host, the same at {compared} client seconds; our machines "
        f"(player-seconds, holding one weapon, the level's): {held}"
        + (f"; problems: {problems[:8]}" if problems else ""))


def check_infection(host, clients, host_games, steps):
    """Infection's step: the players' teams agree between the machines, both
    sides were seen on each, and our machines show the round and the skulls."""
    first = host_games[0]
    seconds = Seconds(first)
    problems = []
    compared = differ = 0
    examples = []
    sides = {}
    host_sides = {state["team"] for entry in first.ticks for state in entry[1].values()}
    sides[host.name.split("/")[-1]] = sorted(host_sides)
    for copy in clients:
        seen = set()
        for game in game_one(copy, host, host_games):
            for tick, players, playing, *_ in game.ticks:
                seen.update(state["team"] for state in players.values())
                _, other = seconds.near(tick, within=2)
                if not other or not playing:
                    continue
                for index, state in players.items():
                    if index in other:
                        compared += 1
                        if other[index]["team"] != state["team"]:
                            differ += 1
                            examples.append((copy.name.split("/")[-1], tick, index, other[index]["team"], state["team"]))
        if seen:
            sides[copy.name.split("/")[-1]] = sorted(seen)
    if host_sides != {0, 1}:
        problems.append(f"the host's players were on teams {sorted(host_sides)}, not humans (0) and zombies (1)")
    # (a second or two of lag as a player turns)
    if compared == 0 or differ > max(3, 0.03 * compared):
        problems.append(f"teams differ at {differ} of {compared} player-seconds, first (client, tick, player, host's, "
            f"client's): {examples[:6]}")
    ours = {}
    for copy in (host,) + tuple(clients):
        if copy.kind != "ours":
            continue
        games = game_one(copy, host, host_games)
        if not games:
            continue
        lines = first_game_lines(copy, INFECTION_LINE, games)
        phases = sorted({int(match.group(2)) for match in lines})
        zombies = [match for match in lines if int(match.group(4)) == 2 and match.group(8) == "alive" and int(match.group(2)) == 2]
        humans = [match for match in lines if int(match.group(4)) == 1 and match.group(8) == "alive"]
        skulls = sum(1 for match in zombies if int(match.group(9)) == 1 and int(match.group(10)) == 1)
        human_skulls = sum(1 for match in humans if int(match.group(10)) > 0)
        fast = sum(1 for match in zombies if float(match.group(7)) > 1.0)
        role = copy.name.split("/")[-1]
        ours[role] = {"lines": len(lines), "phases": phases, "zombie_seconds": len(zombies), "with_one_skull": skulls,
            "human_seconds": len(humans), "humans_with_skull": human_skulls}
        if not lines:
            problems.append(f"{role}: no Infection lines (the mode was not on there)")
            continue
        if not any(phase >= 2 for phase in phases):
            problems.append(f"{role}: the round never left waiting or countdown (phases {phases})")
        if zombies and skulls < 0.8 * len(zombies):
            problems.append(f"{role}: a living zombie held its skull alone in only {skulls} of {len(zombies)} player-seconds")
        if human_skulls:
            problems.append(f"{role}: a human held a skull in {human_skulls} player-seconds")
        # (the roles as teams: role 1 human team 0, role 2 zombie team 1)
        wrong = sum(1 for match in lines if int(match.group(2)) >= 2 and int(match.group(4)) in (1, 2) and
            int(match.group(5)) != int(match.group(4)) - 1)
        if wrong > 3:
            problems.append(f"{role}: a player's team was not its role's in {wrong} player-seconds")
    steps["roles"] = step(not problems,
        f"teams compared at {compared} player-seconds, {differ} differing; teams seen by machine {sides}; our machines {ours}"
        + (f"; problems: {problems[:8]}" if problems else ""))


# ---------- a run

def addresses(base):
    return [f"127.0.0.{base + offset}" for offset in range(3)]


def host_map(name, kind):
    """the map as each build's network test names it: a Custom Edition map
    is custom_maps\\NAME to OpenCE (its name in the game's protocol too) and
    NAME@ce to ChupathingyCE"""
    if "\\" in name and kind == "ours":
        return name.split("\\", 1)[1] + "@ce"
    return name


def joiner_input(kind, seed):
    """The scripted input of a copy that joins a game in progress. OpenCE's
    bot input presses A, B, X and Y at random in the lobby too, where Y opens
    its ADD PLAYER screen: its pregame screen then never asks for its
    player, so it sat out the game in progress and joined the next one (game
    issue #2795, the rejoin step). Their joiners only look about; ours walk
    and shoot as before."""
    return f"look:{seed}" if kind == "theirs" else f"bot:{seed}"


def plan(args):
    global JOIN_DELAY, START_DELAY
    JOIN_DELAY = getattr(args, "join_delay", None) or JOIN_DELAY
    START_DELAY = getattr(args, "start_delay", None) or START_DELAY
    base = getattr(args, "address_base", None) or 10
    variants = ["slayer", "ctf"]
    test = {"HALO_NETWORK_TEST_START": str(START_DELAY), "HALO_NETWORK_TEST_SHOOT": str(SHOOT_INTERVAL)}
    host_test = dict(test, HALO_NETWORK_TEST=f"host:{args.map}:{','.join(variants)}",
        HALO_NETWORK_TEST_KILL=str(KILL_INTERVAL), HALO_NETWORK_TEST_SCORE=str(SCORE_TO_WIN))
    join_test = dict(test, HALO_NETWORK_TEST="join")
    layout = [("ours-host", "ours", "theirs", 0), ("theirs-host", "theirs", "ours", 10)]
    if not args.no_baseline:
        layout += [("control-ours", "ours", "ours", 40), ("control-theirs", "theirs", "theirs", 50)]
    directions = []
    for number, (name, host_kind, client_kind, offset) in enumerate(layout):
        if args.only and name not in args.only and not name.startswith("control-"):
            continue
        host_address, client_address, late_address = addresses(base + offset)
        # (no scripted input on the host: in the lobby it would pick other maps)
        host = dict(host_test, HALO_NET_ADDRESS=host_address, HALO_NET_BROADCAST=f"{client_address},{late_address}",
            HALO_NETWORK_TEST=f"host:{host_map(args.map, host_kind)}:{','.join(variants)}")
        client = dict(join_test, HALO_NET_ADDRESS=client_address, HALO_NET_BROADCAST=host_address,
            HALO_TEST_INPUT=f"bot:{17 + number}")
        late = dict(join_test, HALO_NET_ADDRESS=late_address, HALO_NET_BROADCAST=host_address,
            HALO_TEST_INPUT=joiner_input(client_kind, 29 + number))
        back = dict(client, HALO_TEST_INPUT=joiner_input(client_kind, 37 + number))
        score = SCORE_TO_WIN if host_kind == "ours" else THEIR_HOST_SCORE
        host["HALO_NETWORK_TEST_SCORE"] = str(score)
        # (our own baseline's first client also shoots through walls: the line_of_sight step)
        if name == "control-ours":
            client["HALO_NETWORK_TEST_SHOOT_WALLS"] = "true"
        directions.append({"name": name, "variants": variants, "score": score, "copies": [
            (f"{name}/host-{host_kind}", host_kind, host, 0, HARD_LIMIT),
            (f"{name}/client-{client_kind}", client_kind, client, JOIN_DELAY, HARD_LIMIT),
            (f"{name}/late-{client_kind}", client_kind, late, None, HARD_LIMIT),
            (f"{name}/back-{client_kind}", client_kind, back, None, HARD_LIMIT)],
            "phase": 1 if name.startswith("control-") else 0})
    # (the game modes: SWAT then CTF, Hardcore then CTF, both ways)
    for mode, offset in (("swat", 60), ("hardcore", 70), ("gun_game", 80), ("infection", 90)):
        # (the two newer modes only when asked for: their directions make
        # eight more copies, and Infection's take longer)
        if not args.only and mode in ("gun_game", "infection"):
            continue
        for host_kind, client_kind, more in (("ours", "theirs", 0), ("theirs", "ours", 5)):
            name = f"{mode}-{host_kind}-host"
            # (--only swat for both ways, --only swat-ours-host for one)
            if args.only and mode not in args.only and name not in args.only:
                continue
            host_address, client_address, late_address = addresses(base + offset + more)
            mode_variants = [mode, "ctf"]
            host = dict(host_test, HALO_NET_ADDRESS=host_address, HALO_NET_BROADCAST=f"{client_address},{late_address}",
                HALO_NETWORK_TEST=f"host:{host_map(args.map, host_kind)}:{','.join(mode_variants)}")
            # (our host starts the team game once the client has its team:
            # an OpenCE host starts none after that, so it keeps the usual delay)
            if host_kind == "ours":
                host["HALO_NETWORK_TEST_START"] = str(max(START_DELAY, MODE_START_DELAY))
            score = SCORE_TO_WIN if host_kind == "ours" else THEIR_HOST_SCORE
            host["HALO_NETWORK_TEST_SCORE"] = str(score)
            limit = HARD_LIMIT
            if mode == "gun_game":
                # (won at the weapon list's length, which every machine
                # sets: no score of the test's; free for all, so no wait
                # for a team change)
                del host["HALO_NETWORK_TEST_SCORE"]
                host["HALO_NETWORK_TEST_START"] = str(START_DELAY)
                score = "gun_game"
            elif mode == "infection":
                # (won by its round: the teams are the game's own)
                del host["HALO_NETWORK_TEST_SCORE"]
                host["HALO_NETWORK_TEST_START"] = str(START_DELAY)
                score = None
                limit = INFECTION_LIMIT
                # (the scripted kills and the test's shots late: a machine
                # joining the round joins the zombies, so the one human's
                # death ends it (a zombie's test shot is its skull's blow),
                # and the clients must have left and come back by then)
                host["HALO_NETWORK_TEST_KILL"] = str(INFECTION_KILL_INTERVAL)
                host["HALO_NETWORK_TEST_SHOOT"] = str(INFECTION_KILL_INTERVAL)
            client = dict(join_test, HALO_NET_ADDRESS=client_address, HALO_NET_BROADCAST=host_address,
                HALO_TEST_INPUT=f"bot:{61 + more}")
            late = dict(join_test, HALO_NET_ADDRESS=late_address, HALO_NET_BROADCAST=host_address,
                HALO_TEST_INPUT=joiner_input(client_kind, 67 + more))
            if mode == "infection":
                client["HALO_NETWORK_TEST_SHOOT"] = late["HALO_NETWORK_TEST_SHOOT"] = str(INFECTION_KILL_INTERVAL)
            back = dict(client, HALO_TEST_INPUT=joiner_input(client_kind, 71 + more))
            directions.append({"name": name, "variants": mode_variants, "mode": mode, "late_address": late_address,
                "score": score, "copies": [
                (f"{name}/host-{host_kind}", host_kind, host, 0, limit),
                (f"{name}/client-{client_kind}", client_kind, client, JOIN_DELAY, limit),
                (f"{name}/late-{client_kind}", client_kind, late, None, limit),
                (f"{name}/back-{client_kind}", client_kind, back, None, limit)],
                "phase": 0})
    if not args.only or "grifball" in args.only:
        host_address, client_address, late_address = addresses(base + 30)
        directions.append({"name": "grifball", "variants": ["grifball"], "grifball": True, "phase": 0, "copies": [
            ("grifball/host-ours", "ours", dict(test, HALO_NETWORK_TEST="host:bloodgulch:grifball",
                HALO_SOLO_GAME="true", HALO_NETWORK_TEST_BOMB="10", HALO_NET_ADDRESS=host_address,
                HALO_NET_BROADCAST=f"{client_address},{late_address}"), 0, HARD_LIMIT),
            ("grifball/client-theirs", "theirs", dict(join_test, HALO_NET_ADDRESS=client_address,
                HALO_NET_BROADCAST=host_address, HALO_TEST_INPUT="bot:51"), JOIN_DELAY, HARD_LIMIT),
            ("grifball/late-theirs", "theirs", dict(join_test, HALO_NET_ADDRESS=late_address,
                HALO_NET_BROADCAST=host_address, HALO_TEST_INPUT="bot:53"), None, HARD_LIMIT)]})
    if getattr(args, "server", None) and (not args.only or "server" in args.only):
        server_address, first, second = addresses(base + 20)
        mode, settings = server_mode_of(args)
        directions.append({"name": "server", "variants": [server_gametype_name(args)], "server": True, "phase": 0,
            "server_mode": mode, "server_settings": settings, "copies": [
            ("server/server-ours", "server", {"HALO_NET_ADDRESS": server_address,
                "HALO_NET_BROADCAST": f"{first},{second}", "HALO_DEDICATED": "crossplay-playlist.txt",
                "HALO_DEDICATED_MINIMUM_PLAYERS": "2", "HALO_DEDICATED_CONSOLE": "false"}, 0, SERVER_RUN_SECONDS),
            ("server/client-theirs", "theirs", dict(join_test, HALO_NET_ADDRESS=first, HALO_NET_BROADCAST=server_address,
                HALO_TEST_INPUT="bot:41"), 4, SERVER_RUN_SECONDS),
            ("server/client-ours", "ours", dict(join_test, HALO_NET_ADDRESS=second, HALO_NET_BROADCAST=server_address,
                HALO_TEST_INPUT="bot:43"), 6, SERVER_RUN_SECONDS)]})
    return directions


def server_gametype_name(args):
    """The server's game type: the file's name (its stem), else the built-in"""
    path = getattr(args, "server_gametype_file", None)
    return os.path.splitext(os.path.basename(path))[0] if path else getattr(args, "server_gametype", "slayer")


def run(args):
    for path, what in ((args.ours, "--ours"), (args.theirs, "--theirs"), (args.maps, "--maps")):
        if not os.path.exists(path):
            log(f"{what} {path}: not there")
            return 2
    if args.server and not os.path.exists(args.server):
        log(f"--server {args.server}: not there")
        return 2
    if getattr(args, "server_gametype_file", None) and not os.path.isfile(args.server_gametype_file):
        log(f"--server-gametype-file {args.server_gametype_file}: not there")
        return 2
    if not sys.platform.startswith("linux"):
        log("not Linux: the loopback addresses 127.0.0.10 to .79 must be set up first")
    args.work = os.path.abspath(args.work)
    os.makedirs(args.work, exist_ok=True)
    directions = plan(args)
    builds = {"ours": (args.ours, args.ours_seed), "theirs": (args.theirs, args.theirs_seed),
        "server": (args.server, None)}
    for direction in directions:
        direction["live"] = []
        for name, kind, env, delay, until in direction["copies"]:
            binary, seed = builds[kind]
            copy = Copy(args.work, name, binary, "ours" if kind == "server" else kind, args.maps, env, seed,
                args.ours_table, args.ce_maps)
            if kind == "server":
                with open(os.path.join(copy.folder, "data", "crossplay-playlist.txt"), "w") as file:
                    file.write(f"{args.map.replace('custom_maps' + chr(92), '')}{'@ce' if chr(92) in args.map else ''} "
                        f"{server_gametype_name(args)}\n")
                if getattr(args, "server_gametype_file", None):
                    folder = os.path.join(copy.folder, "data", "admin", "gametypes")
                    os.makedirs(folder, exist_ok=True)
                    shutil.copy2(args.server_gametype_file, folder)
            direction["live"].append({"copy": copy, "delay": delay, "until": until})
    started = time.time()
    # the cross-play directions (and the server) first, then the baselines:
    # at most about ten copies at once
    for phase in (0, 1):
        playing = [direction for direction in directions if direction["phase"] == phase]
        if playing:
            play(playing)
    return report(args, directions, time.time() - started)


def play(directions):
    """Runs the directions' copies on one clock. In each direction a second
    client joins the first game in progress some seconds in, the first
    client leaves, and comes back (a new copy at its address); the direction
    ends once the second game has been played a while, or the host has
    logged no play for a while (or none at all)."""
    started = time.time()
    everything = [entry for direction in directions for entry in direction["live"]]
    try:
        while True:
            now = time.time() - started
            for direction in directions:
                if direction.get("server"):
                    continue
                if direction.get("grifball"):
                    host, client, late = direction["live"]
                    games = progress(host["copy"])
                    first = games[0] if games else 0
                    if late["delay"] is None and first >= GRIFBALL_LATE_AT:
                        late["delay"] = now
                    if first >= GRIFBALL_PLAY or (not games and now >= NO_GAME_LIMIT):
                        for entry in direction["live"]:
                            entry["until"] = min(entry["until"], now)
                    continue
                host, client, late, back = direction["live"]
                if host["copy"].process is None:
                    # (a host that has exited ends its direction: its clients
                    # would wait for it until HARD_LIMIT)
                    if host["copy"].returncode is not None:
                        for entry in direction["live"]:
                            entry["until"] = min(entry["until"], now)
                    continue
                games = progress(host["copy"])
                if games != direction.get("seen"):
                    direction["seen"], direction["seen_at"] = games, now
                first = games[0] if games else 0
                if late["delay"] is None and first >= LATE_AT:
                    late["delay"] = now
                # (the first client leaves once the late one plays: a host
                # whose last opponent quits ends the game, as Halo does, and a
                # host may take a few seconds to start a late machine, ours an
                # OpenCE one's while it waits for a Delta HELLO)
                if "left_at" not in direction and first >= LEAVE_AT and \
                        (progress(late["copy"]) or first >= LEAVE_LIMIT):
                    # (a team game ends once one team is left, as Halo's
                    # does: in a mode game the one who leaves is the late
                    # client when it is on the host's team, the first client
                    # otherwise, so that both teams play on; the returning
                    # copy comes back at the address of the one who left)
                    leaver = "first"
                    if direction.get("mode") == "infection":
                        # (the one whose side keeps another player: the
                        # round ends when a side is empty)
                        teams = latest_teams(host["copy"])
                        if teams.get(2) is not None and list(teams.values()).count(teams.get(2)) >= 2:
                            leaver = "late"
                    elif direction.get("mode"):
                        teams = latest_teams(host["copy"])
                        if teams.get(2) is not None and teams.get(2) == teams.get(0):
                            leaver = "late"
                    # (a late client that leaves plays a while first)
                    waits = leaver == "late" and sum(progress(late["copy"])) < LATE_PLAYS_BEFORE_LEAVING and \
                        first < LEAVE_LIMIT
                    if not waits:
                        log(f"{direction['name']}: the {leaver} client leaves {first} s into game 1")
                        (late if leaver == "late" else client)["until"] = now
                        if leaver == "late":
                            back["copy"].env["HALO_NET_ADDRESS"] = direction["late_address"]
                        direction["left_at"] = first
                        direction["leaver"] = leaver
                        try:
                            with open(os.path.join(host["copy"].folder, "..", "leaver.txt"), "w") as file:
                                file.write(leaver + "\n")
                        except OSError:
                            pass
                if back["delay"] is None and "left_at" in direction and first >= direction["left_at"] + BACK_AT - LEAVE_AT:
                    back["delay"] = now
                if (len(games) >= 2 and games[1] >= SECOND_GAME_PLAY) or \
                        (games and now - direction["seen_at"] >= QUIET_LIMIT) or (not games and now >= NO_GAME_LIMIT):
                    for entry in direction["live"]:
                        entry["until"] = min(entry["until"], now)
            busy = False
            for entry in everything:
                copy, delay, until = entry["copy"], entry["delay"], entry["until"]
                if delay is not None and copy.process is None and copy.returncode is None and delay <= now < until:
                    copy.start()
                if copy.process is not None and now >= until:
                    copy.stop()
                    log(f"{copy.name}: stopped at {int(now)} s")
                elif copy.process is not None and not copy.running():
                    copy.stop()
                    log(f"{copy.name}: exited by itself at {int(now)} s (status {copy.returncode})")
                if copy.process is not None or (delay is not None and copy.returncode is None and now < until):
                    busy = True
            if not busy:
                break
            time.sleep(1)
    finally:
        for entry in everything:
            entry["copy"].stop()


def report(args, directions, seconds):
    result = {"pass": True, "seconds": round(seconds), "map": args.map,
        "ours": {"binary": os.path.abspath(args.ours) if args.ours else None, "label": args.ours_label,
            "table": json.load(open(args.ours_table)) if args.ours_table else None},
        "theirs": {"binary": os.path.abspath(args.theirs) if args.theirs else None, "label": args.theirs_label},
        "directions": []}
    checked = {}
    for direction in directions:
        copies = [entry["copy"] for entry in direction["live"]]
        if direction.get("server"):
            steps, versions = check_server(*copies, direction.get("server_mode"), direction.get("server_settings")), []
        elif direction.get("grifball"):
            steps, versions = check_grifball(*copies), []
        else:
            score = direction.get("score", SCORE_TO_WIN)
            if score == "gun_game":
                # (the weapon list's length, as the host logged it)
                host_games, _ = read_games(copies[0].out())
                score = host_games[0].ticks[-1][3] if host_games and host_games[0].ticks else 8
            steps, versions = check_direction(*copies, direction["variants"], leaver_of(args, direction),
                score, direction.get("mode") in ("swat", "hardcore", "infection"))
            if direction.get("mode"):
                check_mode(direction["mode"], *copies, steps)
        steps["stability"], warnings = stability(copies)
        # (a copy that never started: what failed is the run, not cross-play,
        # whatever the steps say, so the steps that would read as a version
        # refusal say so)
        failed_start = not_started(copies)
        if failed_start:
            for step_name in ("versions", "join_theirs", "join_ours"):
                if step_name in steps and not steps[step_name]["pass"]:
                    steps[step_name]["detail"] = failed_start
                    steps[step_name]["did_not_start"] = True
            direction["did_not_start"] = failed_start
        # (a refused OpenCE client's test quits by itself, cleanly: not a crash)
        if direction.get("grifball") and not steps["stability"]["pass"]:
            trouble = steps["stability"]["detail"]
            if isinstance(trouble, dict) and all(all(text == "exited by itself, status 0" for text in texts)
                                                 for texts in trouble.values()):
                steps["stability"] = step(True, f"every copy ran on; refused clients quit cleanly ({sorted(trouble)})")
        checked[direction["name"]] = (steps, versions, warnings)
    for direction in directions:
        name = direction["name"]
        steps, versions, warnings = checked[name]
        host_kind = direction["copies"][0][1]
        baseline = checked.get(f"control-{host_kind}") if not name.startswith("control-") and \
            name not in ("server", "grifball") else None
        passed = True
        for step_name, value in steps.items():
            if value["pass"]:
                continue
            if host_kind == "theirs" and step_name in THEIR_HOST_QUIRKS:
                value["their_host_quirk"] = True
            elif baseline and step_name in baseline[0] and not baseline[0][step_name]["pass"] and \
                    baseline[0].get("join", {}).get("pass"):
                value["baseline_fails"] = True
            else:
                passed = False
        if not name.startswith("control-"):
            result["pass"] = result["pass"] and passed
        elif "line_of_sight" in steps and not steps["line_of_sight"]["pass"]:
            # (the host's line of sight is checked in our baseline alone)
            result["pass"] = False
        result["directions"].append({"name": name, "pass": passed, "steps": steps, "warnings": warnings,
            "versions": versions[:16], "logs": os.path.join(os.path.abspath(args.work), name)})
        if direction.get("did_not_start"):
            result["directions"][-1]["did_not_start"] = direction["did_not_start"]
        log(f"{name}: {'PASS' if passed else 'FAIL'}")
        for step_name, value in steps.items():
            verdict = "pass" if value["pass"] else ("fails in the host build's baseline too" if value.get("baseline_fails")
                else "not counted (an OpenCE host's quirk)" if value.get("their_host_quirk") else "FAIL")
            log(f"  {step_name}: {verdict}: {value['detail']}")
    with open(args.out, "w") as file:
        json.dump(result, file, indent=2)
    log(f"{'PASS' if result['pass'] else 'FAIL'} ({result['seconds']} s); {args.out}")
    return 0 if result["pass"] else 1


def leaver_of(args, direction):
    """Which client left the direction's first game: as the run decided
    (play), or as it wrote down (an earlier run's logs); the first before
    the choice existed"""
    if direction.get("leaver"):
        return direction["leaver"]
    try:
        with open(os.path.join(args.work, direction["name"], "leaver.txt")) as file:
            text = file.read().strip()
    except OSError:
        return "first"
    return text if text in ("first", "late") else "first"


def check_again(args):
    """The checks of an earlier run's logs, without playing again."""
    args.work = os.path.abspath(args.work)
    directions = plan(args)
    for direction in directions:
        direction["live"] = [{"copy": Copy(args.work, name, None, "ours" if kind == "server" else kind, None, None),
            "delay": 0, "until": 0} for name, kind, _env, _delay, _until in direction["copies"]]
        direction["live"] = [entry for entry in direction["live"] if os.path.isdir(entry["copy"].folder)] \
            if direction.get("server") else direction["live"]
        if direction.get("server") and len(direction["live"]) != 3:
            directions.remove(direction)
    directions = [d for d in directions if os.path.isdir(os.path.join(args.work, d["name"]))]
    return report(args, directions, 0)


# ---------- building a side

def build(args):
    """A release build of a commit, from a repository with it."""
    out = os.path.abspath(args.out)
    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(out)
    archive = subprocess.Popen(["git", "-C", args.repo, "archive", args.ref], stdout=subprocess.PIPE)
    subprocess.run(["tar", "-x", "-C", out], stdin=archive.stdout, check=True)
    if archive.wait():
        log(f"git archive {args.ref}: failed")
        return 2
    subprocess.run([sys.executable, "configure.py", "--release", "--pgo=off", "--lto=off"]
                   + (["--portable"] if args.portable else []), cwd=out, check=True,
        stdout=subprocess.DEVNULL)
    targets = ["linux"] + (["server-x86"] if args.server else [])
    subprocess.run(["ninja", "-j", str(os.cpu_count() or 4)] + targets, cwd=out, check=True)
    # (chupathingy from 0.9.0; halo before; OpenCE's opence from build-616,
    # with halo its launcher, halo before)
    for name in ("chupathingy", "opence", "halo"):
        program = os.path.join(out, "build", "linux", name)
        if os.path.exists(program):
            break
    log(f"built {args.ref}: {program}")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    run_parser = commands.add_parser("run", help="play the matrix and write the result")
    run_parser.add_argument("--ours", required=True, help="ChupathingyCE's game (a Linux build)")
    run_parser.add_argument("--theirs", required=True, help="OpenCE's game (a Linux build): build/linux/opence, "
                            "or halo (the game before build-616, its launcher since)")
    run_parser.add_argument("--server", help="ChupathingyCE's dedicated server, for the server step")
    run_parser.add_argument("--server-gametype", default="slayer", choices=["slayer", "ctf", "gun_game", "infection"],
                            help="the server's game (slayer): in CTF a Delta server also writes the old "
                                 "advertisement layout for released clients (docs/delta/peer.md, \"The transition\")")
    run_parser.add_argument("--server-gametype-file", help="a game type file (.toml) the server plays by its name, "
                            "from its admin/gametypes/ (server/docs/playlists.md, \"Game type files\")")
    run_parser.add_argument("--ce-maps", help="a folder of Custom Edition maps (and bitmaps.map, sounds.map, loc.map), "
                            "as both builds' custom_maps; then --map custom_maps\\NAME plays one")
    run_parser.add_argument("--ours-table", help="a legacy table file for our copies (HALO_LEGACY_TABLE)")
    run_parser.add_argument("--theirs-seed", help="a save root to start OpenCE's copies from (map caches made)")
    run_parser.add_argument("--ours-seed", help="the same for our copies")
    run_parser.add_argument("--ours-label", default="")
    run_parser.add_argument("--theirs-label", default="")
    run_parser.add_argument("--start-delay", type=float, help=f"seconds from a host's setup to its start ({START_DELAY})")
    run_parser.add_argument("--join-delay", type=float, help=f"seconds from a host's launch to its client's ({JOIN_DELAY})")
    run_parser.add_argument("--address-base", type=int, help="the first loopback address's last byte (10): "
        "to run several at once (each takes 70)")
    check_parser = commands.add_parser("check", help="check the logs of an earlier run again")
    for sub in (run_parser, check_parser):
        sub.add_argument("--maps", required=sub is run_parser, help="the Xbox maps folder (NTSC)")
        sub.add_argument("--map", default="bloodgulch")
        sub.add_argument("--only", action="append", choices=["ours-host", "theirs-host", "server", "grifball", "swat",
            "hardcore", "gun_game", "infection"] + [f"{mode}-{kind}-host" for mode in MODES for kind in ("ours", "theirs")])
        sub.add_argument("--no-baseline", action="store_true", help="leave out each build playing itself")
        sub.add_argument("--work", required=True, help="a scratch folder for the copies' folders and logs")
        sub.add_argument("--out", required=True, help="the JSON result")
    build_parser = commands.add_parser("build", help="a release build of a commit")
    build_parser.add_argument("--repo", required=True)
    build_parser.add_argument("--ref", required=True)
    build_parser.add_argument("--out", required=True)
    build_parser.add_argument("--server", action="store_true", help="the dedicated server too (ours)")
    build_parser.add_argument("--portable", action="store_true",
                              help="configure.py --portable: the build's own SDL 3 (OpenCE's, when the machine's is too old)")
    args = parser.parse_args()
    if args.command == "build":
        return build(args)
    if args.command == "check":
        args.ours = args.theirs = None
        args.ours_table = None
        args.ours_label = args.theirs_label = ""
        args.server = os.path.isdir(os.path.join(args.work, "server")) or None
        return check_again(args)
    return run(args)


if __name__ == "__main__":
    sys.exit(main())
