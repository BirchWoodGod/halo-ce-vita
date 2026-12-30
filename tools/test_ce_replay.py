#!/usr/bin/env python3
"""The check of the Custom Edition corrections' replay (port/linux/game/ce_replay.c).

When a Custom Edition server says where our player is, the game puts our
biped back as it was when the update the server names began, puts it where
the server says, and runs every update since again, tick by tick, from
their records (as the retail 1.0.10 client does). This check plays a solo
game hosted here, headless, its player driven by the scripted bot (as
tools/test_determinism.py's recording), with debug.ce_replay_check on: every
half second the player's biped is run again from a snapshot 15 ticks back,
through the same records and replay a correction uses, and the log says
how far the replay ends from where the game's own run took it.

A check where the biped was hurt on the way is not counted: a hit's push
comes from outside the biped, which a replay can't run (the server's next
word has it). The check passes when enough checks ran, none was refused,
and every replay ended within TOLERANCE world units of the live run. (A replay runs only the
biped's movement, not the unit's aim or weapons, so it is held to a
tolerance, not to the bit.)

    python3 tools/test_ce_replay.py --binary build/macos/chupathingy --maps ~/halo-maps/maps
    python3 tools/test_ce_replay.py --binary build/linux64/chupathingy --maps ~/halo/maps --map hangemhigh

Needs a desktop build with Custom Edition maps and the stock Xbox maps.
CI has no maps, so under pytest it is skipped unless HALO_DETERMINISM_BINARY
and HALO_DETERMINISM_MAPS name a build and a maps folder. Nothing reaches the
network beyond the copy's own loopback game.
"""
import argparse
import glob
import os
import re
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_determinism  # noqa: E402

# a replay's end this close to the live run's (world units: a biped walks
# about 0.07 a tick; on the Mac and Linux the replay has ended exactly where
# the live run did)
TOLERANCE = 0.001
# checks at the least in a game of DEFAULT_TICKS (one about every 16 ticks
# with the bot on foot)
MINIMUM_CHECKS = 10
DEFAULT_TICKS = 900

CHECK_LINE = re.compile(r"ce replay check: (\d+) ticks, moved ([0-9.]+), the replay ([0-9.]+) off")


def run_check(binary, maps, work, game_map=test_determinism.DEFAULT_MAP, ticks=DEFAULT_TICKS):
    """Plays the game. Returns (problems, checks: [(ticks, moved, off)])."""
    work = os.path.abspath(work)
    os.makedirs(work, exist_ok=True)
    inputs = os.path.join(os.path.abspath(work), "inputs.bin")
    test_determinism.play(binary, maps, work, "replay-check", "record", inputs, game_map, ticks,
        test_determinism.DEFAULT_SEED, extra_env={"HALO_CE_REPLAY_CHECK": "true"})
    folder = os.path.join(work, "replay-check")
    # (the log's lines on the copy's output; its debug.txt has the same)
    text = ""
    for path in [os.path.join(folder, "out.log")] + glob.glob(os.path.join(folder, "saves", "**", "debug.txt"),
            recursive=True):
        with open(path, "rb") as file:
            text = file.read().decode("utf-8", "replace")
        if "ce replay check" in text:
            break
    checks = [(int(m.group(1)), float(m.group(2)), float(m.group(3))) for m in CHECK_LINE.finditer(text)]
    problems = []
    refusals = text.count("ce replay check: refused") + text.count("ce replay check: the correction was not taken")
    if refusals:
        problems.append(f"{refusals} checks refused")
    if len(checks) < MINIMUM_CHECKS:
        problems.append(f"only {len(checks)} checks ran (at least {MINIMUM_CHECKS})")
    if not any(moved > 0.1 for _, moved, _ in checks):
        problems.append("the player never moved in a check")
    for index, (count, moved, off) in enumerate(checks):
        if count != 15:
            problems.append(f"check {index}: {count} ticks run again, not 15")
        if off > TOLERANCE:
            problems.append(f"check {index}: the replay ended {off} from the live run (moved {moved})")
    return problems, checks


def test_ce_replay_matches_the_live_run():
    import pytest

    binary = os.environ.get("HALO_DETERMINISM_BINARY")
    maps = os.environ.get("HALO_DETERMINISM_MAPS")
    if not binary or not maps:
        pytest.skip("HALO_DETERMINISM_BINARY and HALO_DETERMINISM_MAPS name a build and the stock maps")
    with tempfile.TemporaryDirectory() as work:
        problems, _ = run_check(binary, maps, work)
    assert not problems, problems


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--binary", required=True)
    parser.add_argument("--maps", required=True)
    parser.add_argument("--map", default=test_determinism.DEFAULT_MAP)
    parser.add_argument("--ticks", type=int, default=DEFAULT_TICKS)
    parser.add_argument("--work", default=None)
    args = parser.parse_args()
    work = args.work or tempfile.mkdtemp(prefix="ce-replay-")
    problems, checks = run_check(args.binary, args.maps, work, args.map, args.ticks)
    worst = max((off for _, _, off in checks), default=0.0)
    print(f"ce replay: {len(checks)} checks, worst {worst:.6f} off", flush=True)
    for problem in problems:
        print(f"ce replay: {problem}", flush=True)
    print("ce replay: " + ("FAILED" if problems else "passed"), flush=True)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
