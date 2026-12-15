"""No new work inside an assert a console build drops
(tools/assert_side_effects.py)."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import assert_side_effects  # noqa: E402


def test_no_new_work_in_dropped_asserts():
    new = assert_side_effects.unknown(assert_side_effects.scan_text())
    assert not new, "work inside an assert a console build drops (use match_vassert_evaluated): " + "; ".join(
        f"{name}:{line}: {words[:120]}" for name, line, words in new)


def test_the_scan_finds_work():
    # (the text scan's patterns, on what it is for)
    assert assert_side_effects.WORK.search('image && ReadFile(file, image, size, &read, NULL) && read == size')
    assert assert_side_effects.WORK.search("++infinite_loop_killer<200")
    assert assert_side_effects.WORK.search("(type= value) == 1")
    assert not assert_side_effects.WORK.search("index >= 0 && index < count && a == b && c != d")
