#!/usr/bin/env python3
"""An Infection game played on a loopback host (docs/modes.md, Infection).

One copy hosts Infection on a stock map through the automated network test
(tools/test_gun_game_match.py's copies: headless, isolated, on loopback),
from a game type file with a short countdown, a 2-second respawn, a
1-minute limit and no shields for zombies. Every few seconds the first
player kills the last (debug.network_test_kill). Each second the copy logs
the round's phase and every player's role, team, score, speed, weapons and
shields ("network test: infection: ..."). The host picks its first zombie
at random, so the game goes one of two ways, and either passes:

- the first player is the zombie: its kill turns the last human, and the
  zombies win at once;
- the last player is the zombie: the human's kills score, the zombie comes
  back each time with its skull, and the humans win when the minute is up.

Checked on the host either way: the round waits, counts down and becomes
active; from then on there is a zombie; a human is on team 0 at speed 1.00
and holds no skull; a zombie is on team 1 at speed 1.50, and a living one
holds its skull and nothing else, with no shield capacity; a player's
Slayer score is their score in the round and each team's is its side's
sum; the clock runs from the round's start; the game ends with the winner
its end says. With --join the second player is a second copy's, which
joins the host and must show the same phase, roles, teams and speeds as
the host does, from the host's state alone.

    python3 tools/test_infection_match.py --binary build/macos/chupathingy --maps ~/halo-maps/maps
    python3 tools/test_infection_match.py --binary build/linux/chupathingy --maps ~/halo/maps --join

Needs a build and the stock Xbox maps (NTSC). CI has no maps, so under
pytest the match is skipped unless HALO_DETERMINISM_BINARY and
HALO_DETERMINISM_MAPS name a build and a maps folder.
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_determinism as rig  # noqa: E402
import test_gun_game_match as copies  # noqa: E402

ROOT = rig.ROOT
DEFAULT_MAP = "bloodgulch"
KILL_EVERY = 6
COUNTDOWN = 3
RESPAWN = 2
ZOMBIE_SPEED = 150
GAMETYPE = f"""base = "infection"
name = "Infect test"
time_limit = 1

[infection]
countdown = {COUNTDOWN}
zombie_respawn = {RESPAWN}
zombie_speed = {ZOMBIE_SPEED}
zombie_shields = false
"""
LINE = re.compile(r"network test: infection: tick (\d+) phase (\d) player (\d+) role (\d) team (-?\d+) score (\d+) "
    r"speed ([\d.]+) (alive|dead) weapons (\d+) skulls (\d+) shields ([\d.]+) slayer (-?\d+) teams (-?\d+) (-?\d+) "
    r"left (-?\d+)")
HUMAN, ZOMBIE = 1, 2
WAITING, COUNTDOWN_PHASE, ACTIVE, FINISHED = range(4)
FIELDS = ("tick", "phase", "player", "role", "team", "score", "speed", "alive", "weapons", "skulls", "shields", "slayer",
    "red", "blue", "left")


def rows_of(text):
    rows = []
    for found in LINE.findall(text):
        row = dict(zip(FIELDS, found))
        for key in FIELDS:
            if key == "alive":
                row[key] = row[key] == "alive"
            elif key in ("speed", "shields"):
                row[key] = float(row[key])
            else:
                row[key] = int(row[key])
        rows.append(row)
    return rows


def check(text):
    """Returns the host's problems (none: it passed) and what it saw."""
    problems = []
    if not re.search(r"game modes: Infection, game", text):
        return ["the game never said it was Infection"], {}
    rows = rows_of(text)
    if not rows:
        return ["no player's state was logged"], {}
    phases = []
    for row in rows:
        if not phases or phases[-1] != row["phase"]:
            phases.append(row["phase"])
    if phases[:1] not in ([WAITING], [COUNTDOWN_PHASE]) or ACTIVE not in phases:
        problems.append(f"the round's phases were {phases}: it never became active")
    if phases != sorted(phases):
        problems.append(f"the round's phases went back: {phases}")
    by_tick = {}
    for row in rows:
        by_tick.setdefault(row["tick"], []).append(row)
    active_since = None
    turned = {}
    for tick in sorted(by_tick):
        players = by_tick[tick]
        phase = players[0]["phase"]
        zombies = [row for row in players if row["role"] == ZOMBIE]
        humans = [row for row in players if row["role"] == HUMAN]
        if phase < ACTIVE and zombies:
            problems.append(f"tick {tick}: a zombie before the round is active")
        if phase == ACTIVE and active_since is None:
            active_since = tick
        if phase == ACTIVE and not zombies:
            problems.append(f"tick {tick}: the round is active with no zombie")
        for row in players:
            if row["role"] == ZOMBIE and row["player"] not in turned:
                turned[row["player"]] = tick
            # (a second for a new role's weapon and a new body's shields)
            settled = row["role"] != ZOMBIE or tick - turned[row["player"]] >= 45
            who = f"tick {tick}: player {row['player']}"
            if row["role"] == HUMAN and (row["team"] != 0 or abs(row["speed"] - 1.0) > 0.01 or row["skulls"]):
                problems.append(f"{who}, a human, is on team {row['team']} at speed {row['speed']} with "
                    f"{row['skulls']} skulls")
            if row["role"] == ZOMBIE and (row["team"] != 1 or abs(row["speed"] - ZOMBIE_SPEED / 100.0) > 0.01):
                problems.append(f"{who}, a zombie, is on team {row['team']} at speed {row['speed']}")
            if row["role"] == ZOMBIE and row["alive"] and settled and phase == ACTIVE and (
                    row["weapons"] != 1 or row["skulls"] != 1):
                problems.append(f"{who}, a living zombie, holds {row['weapons']} weapons, {row['skulls']} of them skulls")
            if row["role"] == ZOMBIE and row["alive"] and settled and row["shields"] > 0.0:
                problems.append(f"{who}, a zombie, has a shield capacity of {row['shields']}")
            if row["slayer"] != row["score"]:
                problems.append(f"{who}: Slayer's score {row['slayer']} is not the round's {row['score']}")
        red = sum(row["score"] for row in humans)
        blue = sum(row["score"] for row in zombies)
        if (players[0]["red"], players[0]["blue"]) != (red, blue):
            problems.append(f"tick {tick}: the teams' scores are {players[0]['red']} and {players[0]['blue']}, not the "
                f"sides' sums {red} and {blue}")
        if phase < ACTIVE and players[0]["left"] != 60 * 30:
            problems.append(f"tick {tick}: {players[0]['left']} ticks left before the round is active, not the limit")
        if phase == ACTIVE and abs(players[0]["left"] - (60 * 30 - (tick - active_since))) > 35:
            problems.append(f"tick {tick}: {players[0]['left']} ticks left, {tick - active_since} into the round")
    over = re.search(r"game modes: Infection: the round is over at tick (\d+), winner (-?\d+)", text)
    if not over:
        problems.append("the round never ended")
        return problems[:12], {"phases": phases}
    winner = int(over.group(2))
    last = by_tick[max(by_tick)]
    humans_left = [row for row in last if row["role"] == HUMAN]
    if winner == 1 and humans_left:
        problems.append("the zombies won with a human left")
    if winner == 0 and active_since is not None and int(over.group(1)) - active_since < 60 * 30 - 35 and any(
            row["role"] == ZOMBIE for row in last):
        problems.append("the humans won before the minute was up, with a zombie in the game")
    if winner not in (0, 1):
        problems.append(f"the round ended with winner {winner}")
    if "| game over to " not in text:
        problems.append("the game did not end with its round")
    return problems[:12], {"phases": phases, "winner": winner, "rows": len(rows),
        "scores": sorted((row["player"], row["score"]) for row in last)}


def check_client(host_text, text):
    """A joining copy's problems: what it makes of the host's state is what
    the host has."""
    if "network test: joining" not in text:
        return ["the joining copy never tried to join"]
    rows = rows_of(text)
    if not rows:
        return ["the joining copy logged no Infection state: it was not in the game, or left it"]
    problems = []
    host = {}
    for row in rows_of(host_text):
        host.setdefault(row["player"], []).append(row)
    if max(row["phase"] for row in rows) < ACTIVE:
        problems.append("the joining copy never saw the round active")
    compared = 0
    for row in rows:
        # (the host's line of the same second, the tick before or after too)
        near = [other for other in host.get(row["player"], []) if abs(other["tick"] - row["tick"]) <= 2]
        if not near:
            continue
        other = near[0]
        steady = [later for later in host[row["player"]] if 0 <= later["tick"] - other["tick"] <= 45]
        if any(later["role"] != other["role"] or later["phase"] != other["phase"] or later["score"] != other["score"]
                for later in steady):
            continue
        earlier = [before for before in host[row["player"]] if 0 < other["tick"] - before["tick"] <= 45]
        if any(before["role"] != other["role"] or before["phase"] != other["phase"] or before["score"] != other["score"]
                for before in earlier):
            continue
        compared += 1
        for key in ("phase", "role", "team", "score", "slayer", "red", "blue"):
            if row[key] != other[key]:
                problems.append(f"client tick {row['tick']}: player {row['player']}'s {key} is {row[key]}, the host's "
                    f"{other[key]}")
        if abs(row["speed"] - other["speed"]) > 0.01:
            problems.append(f"client tick {row['tick']}: player {row['player']}'s speed is {row['speed']}, the host's "
                f"{other['speed']}")
        if row["role"] == ZOMBIE and row["alive"] and other["alive"] and row["phase"] == ACTIVE and (
                row["skulls"] != other["skulls"] or row["shields"] > 0.0):
            problems.append(f"client tick {row['tick']}: zombie {row['player']} holds {row['skulls']} skulls with a "
                f"shield capacity of {row['shields']}; the host has {other['skulls']}")
    if compared < 2:
        problems.append(f"only {compared} of the joining copy's lines could be compared with the host's")
    return problems[:12]


def run_match(binary, maps, work, game_map=DEFAULT_MAP, shots=None, join=False):
    text, client = copies.run_copies(binary, maps, os.path.join(work, "infection"), "infection", game_map,
        {"HALO_NETWORK_TEST_KILL": str(KILL_EVERY)}, join, shots, gametype=GAMETYPE, name="infection")
    problems, seen = check(text)
    rig.log(f"infection: phases {seen.get('phases')}, winner {seen.get('winner')}, scores {seen.get('scores')}, "
        f"{seen.get('rows', 0)} states logged")
    if join:
        problems += check_client(text, client)
    return problems


def test_infection_match(tmp_path):
    """A hosted Infection game plays its round to a winner (needs a build
    and maps: HALO_DETERMINISM_BINARY, HALO_DETERMINISM_MAPS)."""
    import pytest

    binary = os.environ.get("HALO_DETERMINISM_BINARY")
    maps = os.environ.get("HALO_DETERMINISM_MAPS")
    if not binary or not maps or not os.path.exists(binary):
        pytest.skip("no build or maps (HALO_DETERMINISM_BINARY, HALO_DETERMINISM_MAPS)")
    assert run_match(binary, maps, str(tmp_path)) == []


def line(tick, phase, player, role, score=0, alive=True, weapons=2, skulls=0, shields=1.0, red=0, blue=0, left=1800,
        team=None, speed=None):
    team = (0 if role == HUMAN else 1) if team is None else team
    speed = (1.0 if role == HUMAN else 1.5) if speed is None else speed
    return (f"network test: infection: tick {tick} phase {phase} player {player} role {role} team {team} score {score} "
        f"speed {speed:.2f} {'alive' if alive else 'dead'} weapons {weapons} skulls {skulls} shields {shields:.2f} "
        f"slayer {score} teams {red} {blue} left {left}")


def test_check_reads_a_log():
    """The log's reading, with no game: a round the zombies win passes; a
    zombie on the humans' team, one without its skull and a round that never
    ends do not."""
    start = ["game modes: Infection, game 0, 1 first zombies, countdown 3 s, limit 1 min"]
    lines = start + [line(30, WAITING, 0, HUMAN), line(30, WAITING, 1, HUMAN), line(60, COUNTDOWN_PHASE, 0, HUMAN),
        line(60, COUNTDOWN_PHASE, 1, HUMAN)]
    for tick in (150, 180, 210):
        lines += [line(tick, ACTIVE, 0, ZOMBIE, weapons=1, skulls=1, shields=0.0, left=1800 - (tick - 150)),
            line(tick, ACTIVE, 1, HUMAN, left=1800 - (tick - 150))]
    end = [line(240, FINISHED, 0, ZOMBIE, score=1, weapons=1, skulls=1, shields=0.0, blue=2, left=1710),
        line(240, FINISHED, 1, ZOMBIE, score=1, alive=False, weapons=0, blue=2, left=1710),
        "game modes: Infection: the round is over at tick 231, winner 1", "network test: tick 240 | game over to 50 |"]
    good = "\n".join(lines + end)
    assert check(good)[0] == []
    assert any("never ended" in problem for problem in check("\n".join(lines))[0])
    wrong = good.replace(line(210, ACTIVE, 0, ZOMBIE, weapons=1, skulls=1, shields=0.0, left=1740),
        line(210, ACTIVE, 0, ZOMBIE, weapons=1, skulls=1, shields=0.0, left=1740, team=0))
    assert any("a zombie, is on team 0" in problem for problem in check(wrong)[0])
    wrong = good.replace(line(210, ACTIVE, 0, ZOMBIE, weapons=1, skulls=1, shields=0.0, left=1740),
        line(210, ACTIVE, 0, ZOMBIE, weapons=2, skulls=0, shields=0.0, left=1740))
    assert any("a living zombie, holds 2 weapons" in problem for problem in check(wrong)[0])
    assert check("nothing")[0] == ["the game never said it was Infection"]
    # (a joining copy with the host's own lines agrees with it; one whose zombie is a human does not)
    client = "network test: joining\n" + good
    assert check_client(good + "\n" + "\n".join(line(tick, ACTIVE, 0, ZOMBIE, weapons=1, skulls=1, shields=0.0)
        for tick in range(300, 900, 30)), client + "\n" + "\n".join(
        line(tick, ACTIVE, 0, ZOMBIE, weapons=1, skulls=1, shields=0.0) for tick in range(300, 900, 30))) == []
    assert check_client(good + "\n" + "\n".join(line(tick, ACTIVE, 0, ZOMBIE, weapons=1, skulls=1, shields=0.0)
        for tick in range(300, 900, 30)), client + "\n" + "\n".join(
        line(tick, ACTIVE, 0, HUMAN) for tick in range(300, 900, 30))) != []


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--binary", default=os.path.join(ROOT, "build", "linux", "chupathingy"))
    parser.add_argument("--maps", required=True, help="a folder of the stock Xbox maps")
    parser.add_argument("--map", default=DEFAULT_MAP)
    parser.add_argument("--work", default=os.path.join(ROOT, "build", "infection-match"))
    parser.add_argument("--shots", metavar="DIR", help="save some of the game's own frames there (a hidden window)")
    parser.add_argument("--join", action="store_true", help="a second copy joins the host, and is checked too")
    args = parser.parse_args()
    problems = run_match(args.binary, args.maps, args.work, args.map, args.shots, args.join)
    for problem in problems:
        rig.log(f"FAILED: {problem}")
    if not problems:
        rig.log("infection: the match passed")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
