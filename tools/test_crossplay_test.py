"""Tests tools/crossplay_test.py's handling of the builds themselves, with
stand-in programs (shell scripts) for the games, no build and no maps:

- an OpenCE build-616 launcher (build/linux/halo) runs its game
  (build/linux/opence) in each copy, whichever of the two --theirs names;
- a copy that exits at once is reported as "the build did not start", not
  as a version refusal.

    python3 -m pytest -q tools/test_crossplay_test.py
"""
import argparse
import json
import os
import stat
import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import crossplay_test  # noqa: E402

# a build-616 launcher: starts the opence beside it, or says it isn't there
LAUNCHER = """#!/bin/sh
here=$(dirname "$0")
[ -x "$here/opence" ] || { echo "Expected the opence executable beside halo." >&2; exit 1; }
exec "$here/opence" "$@"
"""
GAME = """#!/bin/sh
echo "opence running"
exec sleep 60
"""
OURS = """#!/bin/sh
echo "ours running"
exec sleep 60
"""


def program(path, text):
    path.write_text(text)
    path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return path


@pytest.fixture
def quick(monkeypatch):
    # (a direction whose host plays no game ends at NO_GAME_LIMIT)
    monkeypatch.setattr(crossplay_test, "NO_GAME_LIMIT", 3)


def run(tmp_path, theirs, ours):
    maps = tmp_path / "maps"
    maps.mkdir(exist_ok=True)
    args = argparse.Namespace(ours=str(ours), theirs=str(theirs), server=None, maps=str(maps), map="bloodgulch",
        only=["theirs-host"], no_baseline=True, work=str(tmp_path / "work"), out=str(tmp_path / "result.json"),
        ours_table=None, ours_seed=None, theirs_seed=None, ce_maps=None, ours_label="ours", theirs_label="theirs",
        start_delay=None, join_delay=None, address_base=None)
    status = crossplay_test.run(args)
    result = json.loads((tmp_path / "result.json").read_text())
    return status, result, tmp_path / "work" / "theirs-host"


def build(tmp_path, with_game=True):
    linux = tmp_path / "theirs" / "build" / "linux"
    linux.mkdir(parents=True)
    program(linux / "halo", LAUNCHER)
    if with_game:
        program(linux / "opence", GAME)
    ours = program(tmp_path / "chupathingy", OURS)
    return linux, ours


@pytest.mark.parametrize("name", ["halo", "opence"])
def test_launcher_and_game_copied(tmp_path, quick, name):
    linux, ours = build(tmp_path)
    status, result, logs = run(tmp_path, linux / name, ours)
    host = logs / "host-theirs"
    assert (host / "bin" / "halo").is_file() and (host / "bin" / "opence").is_file()
    # (the launcher found its game: the copy ran until the test stopped it)
    assert "opence running" in (host / "out.log").read_text()
    assert not (host / "exit.json").exists()
    direction = result["directions"][0]
    assert "did_not_start" not in direction
    assert direction["steps"]["stability"]["pass"], direction["steps"]["stability"]
    # (no game: the stand-ins play none, so the client never joins)
    assert status == 1
    assert "search found no host" in direction["steps"]["versions"]["detail"]


def test_build_that_does_not_start(tmp_path, quick):
    # (a launcher alone: what the gate did with build-616's halo)
    linux, ours = build(tmp_path, with_game=False)
    status, result, logs = run(tmp_path, linux / "halo", ours)
    assert status == 1
    direction = result["directions"][0]
    versions = direction["steps"]["versions"]
    assert not versions["pass"] and versions.get("did_not_start")
    assert versions["detail"].startswith("host-theirs: the build did not start (exited in ")
    assert versions["detail"].endswith(" s: Expected the opence executable beside halo.)")
    assert "search found no host" not in versions["detail"]
    assert direction["did_not_start"] == versions["detail"]
    exited = json.loads((logs / "host-theirs" / "exit.json").read_text())
    assert exited["status"] == 1 and exited["seconds"] < crossplay_test.EARLY_EXIT
    # (check, reading the run's logs again later, says the same)
    again = tmp_path / "again.json"
    subprocess.run([sys.executable, str(Path(crossplay_test.__file__)), "check", "--work", str(tmp_path / "work"),
        "--out", str(again), "--only", "theirs-host", "--no-baseline"], check=False, capture_output=True)
    assert json.loads(again.read_text())["directions"][0]["did_not_start"] == versions["detail"]


def test_not_started_rules(tmp_path):
    copy = crossplay_test.Copy(str(tmp_path), "copy", None, "theirs", None, None)
    os.makedirs(copy.folder)

    def exited(status, seconds, output):
        (Path(copy.folder) / "exit.json").write_text(json.dumps({"status": status, "seconds": seconds}))
        (Path(copy.folder) / "out.log").write_text(output)
        return copy.not_started()

    assert exited(1, 0.4, "Expected the opence executable beside halo.\n\n") == \
        "the build did not start (exited in 0 s: Expected the opence executable beside halo.)"
    assert exited(127, 2, "") == "the build did not start (exited in 2 s: no output)"
    # (a clean quit, a late exit, or one after the network test ran: it started)
    assert exited(0, 1, "bye\n") is None
    assert exited(1, crossplay_test.EARLY_EXIT + 1, "late\n") is None
    assert exited(1, 1, "network test: joining\nrefused\n") is None
    (Path(copy.folder) / "exit.json").unlink()
    assert copy.not_started() is None


# ---------- the team mode directions' own rules, from made-up logs

def tick_line(tick, players, state="playing"):
    """a network test's second, as both builds log it: players are
    (health, kills, team, machine), None health for a dead one"""
    parts = []
    for index, (health, kills, team, machine) in enumerate(players):
        body = "dead" if health is None else f"(1.000 2.000 3.000) h{health:.2f}/0.00 g0/0"
        parts.append(f"player {index}: {body} s{kills} k{kills} d0 f0 t{team} m{machine}")
    return (f"chupathingyce: network test: tick {tick} " + " ".join(parts) +
            f" | items 2 (+8 -0 !0 x0) | {state} to 8 | sent 1 received 1 corrected 0 | hits 0 dealt 0 rejected 0"
            " replayed 0 | local 0\n")


def made_copy(tmp_path, name, lines):
    copy = crossplay_test.Copy(str(tmp_path), name, None, "ours", None, None)
    os.makedirs(copy.folder, exist_ok=True)
    (Path(copy.folder) / "out.log").write_text("".join(lines))
    return copy


def test_latest_teams(tmp_path):
    host = made_copy(tmp_path, "host", [
        tick_line(30, [(1.0, 0, 0, 0), (1.0, 0, 1, 1)]),
        tick_line(60, [(1.0, 0, 0, 0), (1.0, 0, 1, 1), (None, 0, 0, 2)])])
    assert crossplay_test.latest_teams(host) == {0: 0, 1: 1, 2: 0}
    assert crossplay_test.latest_teams(made_copy(tmp_path, "empty", [])) == {}


def restore_step(tmp_path, killer_after):
    """the Hardcore restore step for one kill at tick 60, the killer's
    health 0.92 the second before and killer_after the seconds after"""
    lines = [tick_line(30, [(0.92, 0, 0, 0), (1.0, 0, 1, 1)])]
    lines += [tick_line(60 + 30 * second, [(health, 1, 0, 0), (None if second == 0 else 1.0, 0, 1, 1)])
              for second, health in enumerate(killer_after)]
    host = made_copy(tmp_path, "host", lines)
    others = [made_copy(tmp_path, name, []) for name in ("client", "late", "back")]
    steps = {}
    crossplay_test.check_mode("hardcore", host, *others, steps)
    return steps["restore"]


def test_restore_full(tmp_path):
    assert restore_step(tmp_path, [1.0, 1.0, 0.9])["pass"]


def test_restore_then_hit_again(tmp_path):
    # (restored and hit within the second: above the reading before the
    # kill, which a body's health never rises to by itself)
    restore = restore_step(tmp_path, [0.93, 0.78, 0.78])
    assert restore["pass"] and "hit again" in restore["detail"]


def test_restore_missed(tmp_path):
    restore = restore_step(tmp_path, [0.92, 0.80, 0.80])
    assert not restore["pass"] and "not restored" in restore["detail"]


def test_leaver_written_down(tmp_path):
    args = argparse.Namespace(work=str(tmp_path))
    direction = {"name": "swat-ours-host"}
    assert crossplay_test.leaver_of(args, direction) == "first"
    (tmp_path / "swat-ours-host").mkdir()
    (tmp_path / "swat-ours-host" / "leaver.txt").write_text("late\n")
    assert crossplay_test.leaver_of(args, direction) == "late"
    assert crossplay_test.leaver_of(args, dict(direction, leaver="first")) == "first"


def test_mode_host_of_ours_starts_later(tmp_path):
    args = argparse.Namespace(ours="o", theirs="t", server=None, maps="m", map="bloodgulch", only=["swat"],
        no_baseline=True, work=str(tmp_path), out="r", ours_table=None, ours_seed=None, theirs_seed=None,
        ce_maps=None, ours_label="", theirs_label="", start_delay=None, join_delay=None, address_base=None)
    directions = {direction["name"]: direction for direction in crossplay_test.plan(args)}
    ours, theirs = directions["swat-ours-host"], directions["swat-theirs-host"]
    assert float(ours["copies"][0][2]["HALO_NETWORK_TEST_START"]) >= crossplay_test.MODE_START_DELAY
    assert float(theirs["copies"][0][2]["HALO_NETWORK_TEST_START"]) == crossplay_test.START_DELAY
    assert ours["late_address"] == ours["copies"][2][2]["HALO_NET_ADDRESS"]
    # (each host's own score to win, which the score step reads)
    assert ours["copies"][0][2]["HALO_NETWORK_TEST_SCORE"] == str(ours["score"]) == str(crossplay_test.SCORE_TO_WIN)
    assert theirs["copies"][0][2]["HALO_NETWORK_TEST_SCORE"] == str(theirs["score"]) == \
        str(crossplay_test.THEIR_HOST_SCORE)


# ---------- the server direction: two clients that log at other ticks

def moving_line(tick, x, kills=0):
    """a second with two players, the first at x and moving"""
    parts = [f"player 0: ({x:.3f} 2.000 3.000) h1.00/0.00 g0/0 s{kills} k{kills} d0 f0 t0 m1",
             "player 1: (9.000 9.000 3.000) h1.00/0.00 g0/0 s0 k0 d0 f0 t1 m2"]
    return (f"chupathingyce: network test: tick {tick} " + " ".join(parts) +
            " | items 2 (+8 -0 !0 x0) | playing to 8 | sent 1 received 1 corrected 0 | hits 0 dealt 0 rejected 0"
            " replayed 0 | local 0\n")


def server_steps(tmp_path, their_start, their_shift):
    """ours logs from tick 30, theirs from their_start, both a second apart,
    the first player walking a unit a second (theirs their_shift units off)"""
    ours = made_copy(tmp_path, "ours", [moving_line(tick, tick / 30) for tick in range(30, 31 * 30, 30)])
    theirs = made_copy(tmp_path, "theirs", [moving_line(tick, tick / 30 + their_shift)
                                            for tick in range(their_start, 31 * 30, 30)])
    theirs.kind = "theirs"
    return crossplay_test.check_server(None, theirs, ours)


def test_server_clients_at_other_ticks(tmp_path):
    # (their client got into the game 6 ticks late: no tick both logged)
    same = server_steps(tmp_path, 36, 0.0)["same_game"]
    assert same["pass"] and "kills and deaths the same at 29 seconds" in same["detail"]


def test_server_clients_apart(tmp_path):
    assert not server_steps(tmp_path, 36, 10.0)["same_game"]["pass"]
    assert not server_steps(tmp_path, 30, 10.0)["same_game"]["pass"]


def test_copies_run_under_the_wrap(tmp_path, quick, monkeypatch):
    # (CROSSPLAY_WRAP: each copy's command is the wrap's, then its folder and its game)
    wrap = program(tmp_path / "wrap", '#!/bin/sh\necho "wrapped in $1"\nexec "$2"\n')
    monkeypatch.setattr(crossplay_test, "WRAP", [str(wrap)])
    linux, ours = build(tmp_path)
    status, result, logs = run(tmp_path, linux / "opence", ours)
    host = logs / "host-theirs"
    out = (host / "out.log").read_text()
    assert f"wrapped in {host}" in out and "opence running" in out
    assert result["directions"][0]["steps"]["stability"]["pass"]


class _Lines:
    def __init__(self, lines):
        self.lines = lines

    def out(self):
        return self.lines


def test_server_mode_game_type_file(tmp_path):
    """A mode game on our server: the mode and the file's settings, read from
    the game type file, and checked on our client's lines"""
    path = tmp_path / "infect_fast.toml"
    path.write_text('base = "infection"\nname = "Infect fast"\n\n[infection]\nzombie_speed = 175\n')
    args = argparse.Namespace(server_gametype="slayer", server_gametype_file=str(path))
    mode, settings = crossplay_test.server_mode_of(args)
    assert mode == "infection" and settings["zombie_speed"] == "175"
    assert crossplay_test.server_gametype_name(args) == "infect_fast"
    line = ("network test: infection: tick {tick} phase 2 player {player} role {role} team {team} score 0 "
        "speed {speed} alive weapons {weapons} skulls {skulls} shields 0.00")
    good = [line.format(tick=30 * n, player=0, role=2, team=1, speed="1.75", weapons=1, skulls=1) for n in range(5)] + \
        [line.format(tick=30 * n, player=1, role=1, team=0, speed="1.00", weapons=2, skulls=0) for n in range(5)]
    steps = {}
    crossplay_test.check_server_mode(_Lines(good), mode, settings, steps)
    assert steps["mode"]["pass"], steps
    slow = [text.replace("speed 1.75", "speed 1.50") for text in good]
    crossplay_test.check_server_mode(_Lines(slow), mode, settings, steps)
    assert not steps["mode"]["pass"], "the file's zombie speed is checked"

    args = argparse.Namespace(server_gametype="gun_game", server_gametype_file=None)
    mode, settings = crossplay_test.server_mode_of(args)
    assert mode == "gun_game" and settings == {}
    gun = 'network test: gun game: tick {tick} player 0 score 0 of 8 level\'s weapon "{weapon}" holds 1: "{weapon}"'
    crossplay_test.check_server_mode(_Lines([gun.format(tick=t, weapon="rocket launcher") for t in (30, 60)]),
        mode, {}, steps)
    assert steps["mode"]["pass"], steps
    crossplay_test.check_server_mode(_Lines([gun.format(tick=t, weapon="pistol") for t in (30, 60)]),
        mode, {}, steps)
    assert not steps["mode"]["pass"], "strongest first starts at the rocket launcher"
    crossplay_test.check_server_mode(_Lines([gun.format(tick=t, weapon="pistol") for t in (30, 60)]),
        mode, {"weapon_order": "weakest"}, steps)
    assert steps["mode"]["pass"], steps
