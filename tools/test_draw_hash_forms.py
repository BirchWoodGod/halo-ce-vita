#!/usr/bin/env python3
"""The draw hash's forms fixtures (tools/draw_hash.py forms and inside,
tools/tests/draw_hash_forms/): each is whole and reads, and inside takes a
run that draws its forms and refuses one that doesn't."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import draw_hash  # noqa: E402

FIXTURES = sorted((ROOT / "tools/tests/draw_hash_forms").glob("*.json"))


def frames_for(fixture, pick):
    """a run's frames as parse gives them, each tick drawing the form pick chooses"""
    frames = []
    for tick, forms in fixture["forms"].items():
        stream, draw_set, rd_stream, rd_set = pick(int(tick), forms).split("/")
        frames.append({"frame": int(tick), "tick": int(tick), "draws": 1, "clears": 0, "stream": stream,
                       "set": draw_set, "picture": None, "rd_stream": rd_stream, "rd_set": rd_set})
    return frames


def test_fixtures():
    assert FIXTURES
    for path in FIXTURES:
        fixture = json.loads(path.read_text())
        assert fixture["runs"] >= 8 and fixture["map"] == path.stem and fixture["revision"]
        # (each run left out once, and the most a run may have outside among them)
        assert len(fixture["left_out"]) == fixture["runs"] and fixture["max_outside_per_run"] in fixture["left_out"]
        assert all(forms and all(len(form.split("/")) == 4 for form in forms) for forms in fixture["forms"].values())
        # (every tick from 1, none missing)
        assert sorted(map(int, fixture["forms"])) == list(range(1, len(fixture["forms"]) + 1))


def test_inside():
    fixture = json.loads(FIXTURES[0].read_text())
    outside, common = draw_hash.inside(fixture, frames_for(fixture, lambda tick, forms: forms[-1]))
    assert common and not outside
    moved = frames_for(fixture, lambda tick, forms: forms[0] if tick != 7 else "0" * 16 + "/" + forms[0][17:])
    outside, _ = draw_hash.inside(fixture, moved)
    assert outside == [7]
