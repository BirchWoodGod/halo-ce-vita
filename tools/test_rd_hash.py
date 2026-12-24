#!/usr/bin/env python3
"""The rd_ draw hash's own check (debug.draw_hash's "rd hash" line, bgfx's
bg_rd_hash_draw): that it sees what it is there to see. Moving a calling
file onto render_device.h is checked by the rd_ hash staying the same, so a
field the hash left out would let a wrong move through unseen.

The build plays a map from its start to --tick under the fixed step, as
tools/draw_hash.py runs it, twice as it is (the ticks those two differ
on are left out) and once for each part of the lowering made wrong on
purpose (HALO_RD_HASH_FAULT: the pixel variant, the
pipeline key, the draw record's values). Each wrong run must leave the
Direct3D 8 draw hash as the plain run's on every tick (the game handed the
same draws over) and move the rd_ hash on every tick that drew.

    python3 tools/test_rd_hash.py --binary build/macos/ChupathingyCE.app/Contents/MacOS/chupathingy

Needs a build with bgfx and HALO_DATA_ROOT_SCRIPT (a script that makes a
data root of links to your maps, as tools/renderer_gate.py does); under
pytest it is skipped unless HALO_RD_HASH_BINARY names the build.
"""
import argparse
import os
import shutil
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import draw_hash  # noqa: E402

# (bgfx's bg_rd_faults: one field of the key, the variant or the record each,
# and the program's identity, the constants and a register's value)
FAULTS = ("blend_source", "blend_operation", "cull", "front_face", "color_write", "depth_compare",
          "stencil_operation", "back_stencil", "line_width", "color_format", "texture_kind", "alpha_compare",
          "extensions", "fog_end", "viewport", "depth_range", "sampler_filter", "stencil_reference", "constants",
          "attribute", "program", "stage_values")
# (these touch only the draws that have such a part: the rd hash must move on
# some ticks, not every one)
SOME_DRAWS = ("attribute",)
DEFAULT_MAP = "a10"
DEFAULT_TICK = 60
# the look and the window changed for the invariance run: room above white,
# multisampling, per-pixel lighting, another size
LOOK = {"HALO_HDR": "true", "HALO_ANTI_ALIASING": "msaa4x", "HALO_PER_PIXEL_LIGHTING": "true"}
LOOK_SIZE = "960x540"
INVARIANCE_TICK = 300


def play(binary, game_map, tick, work, label, settings, display=None, size="640x480"):
    """the map played to tick under the fixed step, with the draw hash: its
    frames by tick"""
    import renderer_gate as gate
    folder = Path(work) / label
    environment = {"HALO_RENDERER": "bgfx", "HALO_DRAW_HASH": "1", "HALO_FIXED_STEP": "1",
                   "HALO_INTERPOLATION": "true", "HALO_HIDDEN_WINDOW": "1"}
    environment.update(settings)
    text = ""
    try:
        with gate.Game(binary, game_map, "bgfx", folder, size, tick, environment, None, None, display):
            deadline = time.time() + 60
            while time.time() < deadline:
                text = (folder / "out.log").read_text(errors="replace")
                if text.count(f" tick {tick} ") >= 4:
                    break
                time.sleep(0.5)
        text = (folder / "out.log").read_text(errors="replace")
    finally:
        shutil.rmtree(folder, ignore_errors=True)
    ticks = {}
    for frame in draw_hash.parse(text):
        if frame["tick"] > 0:
            ticks.setdefault(frame["tick"], frame)
    return ticks


def check(binary, game_map=DEFAULT_MAP, tick=DEFAULT_TICK, work=None, display=None):
    """problems found, and a line for each fault"""
    work = work or tempfile.mkdtemp(prefix="rd-hash-")
    plain = play(binary, game_map, tick, work, "plain", {}, display)
    again = play(binary, game_map, tick, work, "plain-again", {}, display)
    problems, lines = [], []
    if not plain or all(frame["rd_set"] is None for frame in plain.values()):
        return [f"the plain run on {game_map} has no rd hash lines (bgfx and debug.draw_hash?)"], lines
    # (the ticks two plain runs differ on prove nothing either way: a level's
    # load frames, what streams in on its own time; left out, as
    # tools/draw_hash.py's --repeat leaves them out)
    unsteady = {t for t in set(plain) & set(again) if draw_hash.key(plain[t]) != draw_hash.key(again[t])}
    lines.append(f"plain: {len(unsteady)} ticks differ between two plain runs, left out")
    for fault in FAULTS:
        wrong = play(binary, game_map, tick, work, fault, {"HALO_RD_HASH_FAULT": fault}, display)
        common = sorted((set(plain) & set(wrong)) - unsteady)
        # (a tick the game handed other draws on, a level's load still
        # settling, proves nothing: the fault can't move the draw hash, so
        # it's left out, and fails the check only if it's more than a few)
        d3d_moved = [t for t in common if (plain[t]["stream"], plain[t]["set"]) != (wrong[t]["stream"], wrong[t]["set"])]
        drawn = [t for t in common if plain[t]["draws"] and t not in d3d_moved]
        rd_still = [t for t in drawn if (plain[t]["rd_stream"], plain[t]["rd_set"]) ==
                    (wrong[t]["rd_stream"], wrong[t]["rd_set"])]
        lines.append(f"{fault}: {len(common)} ticks, {len(drawn)} steady that drew; the draw hash moved on "
                     f"{len(d3d_moved)}, the rd hash stayed on {len(rd_still)}")
        if not drawn:
            problems.append(f"{fault}: no steady ticks in common with the plain run")
        if len(d3d_moved) > max(3, len(common) // 10):
            problems.append(f"{fault}: the Direct3D 8 draw hash moved on ticks {draw_hash.ranges(d3d_moved)}")
        if fault in SOME_DRAWS:
            if drawn and len(rd_still) == len(drawn):
                problems.append(f"{fault}: the rd hash did not move on any tick")
        elif rd_still:
            problems.append(f"{fault}: the rd hash did not move on ticks {draw_hash.ranges(rd_still)}")
    return problems, lines


def check_invariance(binary, game_map=DEFAULT_MAP, tick=INVARIANCE_TICK, work=None, display=None):
    """the rd_ hash the same with the look and the window changed (LOOK,
    LOOK_SIZE), as DESIGN.md says: problems, and a line"""
    work = work or tempfile.mkdtemp(prefix="rd-hash-")
    plain = play(binary, game_map, tick, work, "look-plain", {}, display, "1280x720")
    again = play(binary, game_map, tick, work, "look-plain-again", {}, display, "1280x720")
    looked = play(binary, game_map, tick, work, "look-changed", LOOK, display, LOOK_SIZE)
    unsteady = {t for t in set(plain) & set(again) if draw_hash.key(plain[t]) != draw_hash.key(again[t])}
    common = sorted((set(plain) & set(looked)) - unsteady)
    # (where the game handed other draws over, a level's load still
    # settling, the rd hash is right to move: those ticks are left out)
    d3d_moved = [t for t in common if (plain[t]["stream"], plain[t]["set"]) != (looked[t]["stream"], looked[t]["set"])]
    common = [t for t in common if t not in d3d_moved]
    rd_moved = [t for t in common if (plain[t]["rd_stream"], plain[t]["rd_set"]) !=
                (looked[t]["rd_stream"], looked[t]["rd_set"])]
    line = (f"look and size: {len(common)} steady ticks ({len(unsteady)} unsteady left out); the rd hash moved on "
            f"{len(rd_moved)}, the draw hash on {len(d3d_moved)}")
    problems = []
    if len(common) < tick // 2:
        problems.append("look and size: too few steady ticks in common")
    if rd_moved:
        problems.append(f"look and size: the rd hash moved on ticks {draw_hash.ranges(rd_moved)}")
    return problems, line


def test_rd_hash_sees_the_lowering(tmp_path):
    """pytest: the check, when a build is named (CI's runners have no maps)"""
    import pytest

    binary = os.environ.get("HALO_RD_HASH_BINARY")
    if not binary or not os.path.exists(binary) or not os.environ.get("HALO_DATA_ROOT_SCRIPT"):
        pytest.skip("no build or maps (HALO_RD_HASH_BINARY, HALO_DATA_ROOT_SCRIPT)")
    problems, _ = check(binary, work=str(tmp_path))
    assert not problems, "\n".join(problems)


def test_rd_hash_ignores_the_look(tmp_path):
    """pytest: the rd_ hash the same with the look and the window changed"""
    import pytest

    binary = os.environ.get("HALO_RD_HASH_BINARY")
    if not binary or not os.path.exists(binary) or not os.environ.get("HALO_DATA_ROOT_SCRIPT"):
        pytest.skip("no build or maps (HALO_RD_HASH_BINARY, HALO_DATA_ROOT_SCRIPT)")
    problems, _ = check_invariance(binary, work=str(tmp_path))
    assert not problems, "\n".join(problems)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--binary", required=True)
    parser.add_argument("--map", default=DEFAULT_MAP)
    parser.add_argument("--tick", type=int, default=DEFAULT_TICK)
    parser.add_argument("--xvfb", help="an Xvfb display to start for each game (:96), on Linux")
    arguments = parser.parse_args()
    problems, lines = check(arguments.binary, arguments.map, arguments.tick, display=arguments.xvfb)
    look_problems, look_line = check_invariance(arguments.binary, arguments.map, display=arguments.xvfb)
    problems += look_problems
    lines.append(look_line)
    for line in lines:
        print(line)
    for problem in problems:
        print("FAILED:", problem)
    print("rd hash: sees every part of the lowering, and none of the look" if not problems else
          "rd hash: problems above")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
