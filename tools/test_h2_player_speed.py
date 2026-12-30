"""A Halo 2 player's run speed: Halo 2's 2.25 world units a second (the
globals' player information, run forward), at 30 ticks a second whatever the
frame rate, and the same after he dies.

Halo CE's Slayer makes a player who dies 0.1 faster each time (up to 1.5
times) and one who kills slower, and its stock variants never bring them back
(game_engine_slayer.c, update_speed_for_score). Halo 2 and Halo 3 have no such
rule, so on their levels a kill changes nobody's speed (h2_rules.c,
h2_rules_speed_for_score).

The source tests always run. The game tests run only when given a --halo2
build and the maps (nothing is written outside the test's folder; nothing
online; no port is opened - a local split screen game):

    HALO_TEST_GAME=build/macos/ChupathingyCE.app/Contents/MacOS/chupathingy \\
    HALO_TEST_H2_MAPS=~/mcc/halo2/h2_maps_win64_dx11 HALO_TEST_HALO_MAPS=~/halo/maps \\
        python3 -m pytest tools/test_h2_player_speed.py
"""
import math
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SLAYER = ROOT / "source" / "game" / "game_engine_slayer.c"
RULES = ROOT / "port" / "linux" / "game" / "halo2" / "h2_rules.c"

RUN_SPEED = 2.25
GAME = os.environ.get("HALO_TEST_GAME", "")
H2_MAPS = os.environ.get("HALO_TEST_H2_MAPS", "")
HALO_MAPS = os.environ.get("HALO_TEST_HALO_MAPS", "")
need_game = pytest.mark.skipif(not (GAME and H2_MAPS and HALO_MAPS),
                               reason="HALO_TEST_GAME, HALO_TEST_H2_MAPS and HALO_TEST_HALO_MAPS not given")


def read(path):
    return path.read_text(encoding="latin-1")


def test_a_kill_changes_no_speed_on_a_halo2_level():
    text = read(SLAYER)
    body = text[text.index("void update_speed_for_score("):]
    body = body[:body.index("\n}\n")]
    # (the rule left before either player's speed is touched, and only in a Halo 2 build)
    hook = body.index("h2_rules_speed_for_score()")
    assert hook < body.index("speed_multiplier")
    line = body[body.rfind("\n", 0, hook):body.find("\n", hook)]
    assert "HALO2(" in line and "return;" in line


def test_halo_ce_levels_keep_the_rule():
    text = read(RULES)
    body = text[text.index("boolean h2_rules_speed_for_score("):]
    body = body[:body.index("\n}\n")]
    assert "!h2_rules_level()" in body and "h3_level_direct_loaded" in body


def run_game(folder, environment, timeout):
    """runs the game in folder; its output lines, each with the time it came"""
    for name in ("home", "save", "logs", "shots", "data"):
        (folder / name).mkdir(parents=True, exist_ok=True)
    for name, target in (("maps", HALO_MAPS), ("maps_halo2", H2_MAPS)):
        link = folder / "data" / name
        if not link.exists():
            link.symlink_to(Path(target).expanduser().resolve())
    env = {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"), "HOME": str(folder / "home"),
        "HALO_DATA_ROOT": str(folder / "data"), "HALO_SAVE_ROOT": str(folder / "save"),
        "HALO_LOG_ROOT": str(folder / "logs"), "HALO_SCREENSHOT_DIR": str(folder / "shots"),
        "HALO_NET_ONLINE": "false", "HALO_NET_BROWSER": "http://127.0.0.1:9",
        "HALO_MAP_REPOSITORIES": "http://127.0.0.1:9", "HALO_NET_MAPS_URL": "", "HALO_UPDATE_AUTO": "false",
        "HALO_DISCORD_APPLICATION": "", "HALO_NET_LIST_GAMES": "false", "HALO_NET_REPORT_GAMES": "false",
        "HALO_NET_REPORT_HOSTED": "false", "HALO_NET_REPORT_EVENTS": "false", "HALO_NET_ALLOW_UPNP": "false",
        "HALO_DEDICATED_PUBLIC": "false", "HALO_PACK_MENUS": "halo2", "HALO_LAUNCHER_MODE": "halo2",
        "HALO_NO_AUDIO": "1", "HALO_WINDOW_SIZE": "1280x720", "HALO_FULLSCREEN": "false",
    }
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XDG_RUNTIME_DIR", "XAUTHORITY"):
        if name in os.environ:
            env[name] = os.environ[name]
    env.update(environment)
    lines = []
    process = subprocess.Popen([GAME, "--play"], env=env, cwd=str(folder), stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, errors="replace", bufsize=1)
    deadline = time.monotonic() + timeout
    try:
        for line in process.stdout:
            lines.append((time.monotonic(), line))
            if time.monotonic() > deadline:
                break
    finally:
        if process.poll() is None:
            process.kill()
        process.wait()
    return lines


@need_game
@pytest.mark.parametrize("frame_rate", ["60", "120"])
def test_the_run_speed_at_any_frame_rate(frame_rate):
    """one player on Coagulation, placed and turned the same way each time,
    holds forward: his ground speed and the ticks a second, from his place
    each tick"""
    start, ticks = 300, 200
    commands = [f"L{start - 45}:@goto 74.1 -111.13 2.4 234.4"]
    commands += [f"L{t}:@pos" for t in range(start, start + ticks)] + [f"L{start + ticks + 5}:@exit"]
    with tempfile.TemporaryDirectory() as folder:
        lines = run_game(Path(folder), {
            "HALO_NETWORK_TEST": "local:coagulation:slayer", "HALO_TEST_GAMEPADS": "1",
            "HALO_TEST_INPUT": "menu:" + " ".join(["pad1:hold:ls_up"] * 300),
            "HALO_TEST_COMMANDS": ";".join(commands), "HALO_MAX_FPS": frame_rate, "HALO_NO_VSYNC": "1",
        }, 240)
    places, tick = [], None
    for when, line in lines:
        found = re.search(r"test command at tick (\d+): @pos", line)
        if found:
            tick = int(found.group(1))
            continue
        found = re.search(r"@pos (-?[\d.]+) (-?[\d.]+)", line)
        if found and tick is not None:
            places.append((tick, float(found.group(1)), float(found.group(2)), when))
    assert len(places) > 150, "the game gave too few places"
    steady = places[30:]
    distance = sum(math.hypot(b[1] - a[1], b[2] - a[2]) for a, b in zip(steady, steady[1:]))
    elapsed_ticks = steady[-1][0] - steady[0][0]
    speed = distance / elapsed_ticks * 30
    ticks_a_second = elapsed_ticks / (steady[-1][3] - steady[0][3])
    # (Coagulation's ground slopes down there: a little under 2.25)
    assert RUN_SPEED * 0.9 < speed < RUN_SPEED * 1.04, f"{speed:.2f} world units a second at {frame_rate} fps"
    assert 27.0 < ticks_a_second < 33.0, f"{ticks_a_second:.1f} ticks a second at {frame_rate} fps"


@need_game
def test_a_player_who_dies_runs_no_faster():
    """two local players; the first kills the second every 25 seconds
    (debug.network_test_kill) and the second holds forward: his speed each
    second, from the network test's lines, in each life"""
    with tempfile.TemporaryDirectory() as folder:
        lines = run_game(Path(folder), {
            "HALO_NETWORK_TEST": "local:coagulation:slayer", "HALO_NETWORK_TEST_LOCAL_PLAYERS": "2",
            "HALO_NETWORK_TEST_KILL": "25", "HALO_TEST_GAMEPADS": "2",
            "HALO_TEST_INPUT": "menu:" + " ".join(["pad2:hold:ls_up"] * 600),
            "HALO_TEST_COMMANDS": "L3200:@exit",
        }, 360)
    rows = []
    for _, line in lines:
        found = re.search(r"network test: tick (\d+) player 0: .*? player 1: (?:\((-?[\d.]+) (-?[\d.]+) -?[\d.]+\)|dead)"
                          r".*? d(\d+) f\d+ t\d+ m\d+ \|", line)
        if found:
            place = None if found.group(2) is None else (float(found.group(2)), float(found.group(3)))
            rows.append((int(found.group(1)), place, int(found.group(4))))
    fastest = {}
    for (t0, p0, d0), (t1, p1, d1) in zip(rows, rows[1:]):
        if p0 and p1 and d0 == d1 and t1 - t0 == 30:
            speed = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
            if speed < 8.0:
                fastest[d0] = max(fastest.get(d0, 0.0), speed)
    assert max(fastest, default=0) >= 2, f"too few deaths: {fastest}"
    for deaths, speed in fastest.items():
        assert speed < RUN_SPEED * 1.04, f"{speed:.2f} world units a second after {deaths} deaths"
