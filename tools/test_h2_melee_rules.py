"""Halo 2's melee: the strike's levels and the lunge's aim turn (h2_spec_play.c, MELEE_LEVELS and MELEE_TURN).

Halo 2's rules (read in Kirk's Halo 2 decompilation as a map; our own code):
a strike is at its lower damage, at half (127 of 255) when the striker moves
forward faster than 0.9 of the run speed, and at its upper after more than
15 updates in the air; during a lunge the aim turns toward the target at
most 540 degrees a second.

The rules' functions are compiled from the source and checked by number.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SPEC_PLAY = ROOT / "port" / "linux" / "game" / "halo2" / "h2_spec_play.c"


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <math.h>
#include <stdio.h>
typedef float real;
#define TICKS_PER_SECOND 30
@FUNCTIONS@
int main(void)
{
	printf("level %.4f %.4f %.4f %.4f %.4f %.4f\n", h2_spec_melee_level(0.0f, 2.25f, 0), h2_spec_melee_level(2.0f, 2.25f, 0),
		h2_spec_melee_level(2.03f, 2.25f, 0), h2_spec_melee_level(2.25f, 2.25f, 15), h2_spec_melee_level(0.0f, 2.25f, 16),
		h2_spec_melee_level(-2.25f, 2.25f, 0));
	printf("turn %.3f %.3f %.3f\n", h2_spec_melee_turn_step(0.1f) * 57.29578f, h2_spec_melee_turn_step(0.5f) * 57.29578f,
		h2_spec_melee_turn_step(-0.5f) * 57.29578f);
	return 0;
}
"""


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    text = SPEC_PLAY.read_text(encoding="latin-1")
    source = HARNESS.replace("@FUNCTIONS@", "\n".join(function(text, name) for name in
        ("h2_spec_melee_level", "h2_spec_melee_turn_step")))
    folder = tmp_path_factory.mktemp("melee_rules")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c"), "-lm"],
        check=True)
    return subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()


def values(lines, name):
    return [float(v) for v in next(l for l in lines if l.startswith(name + " ")).split()[1:]]


def test_levels(lines):
    # standing, a walk under 0.9 of the run, a run past it (half), a run with 15 updates in the air (still half),
    # 16 updates in the air (full), backing up
    assert values(lines, "level") == pytest.approx([0.0, 0.0, 0.498, 0.498, 1.0, 0.0], abs=1e-3)


def test_battle_rifle_strike_at_a_run_is_the_measured_39_9(lines):
    lower, upper = 20.0, 60.0
    half = values(lines, "level")[2]
    assert lower + (upper - lower) * half == pytest.approx(39.9, abs=0.05)


def test_turn_capped_at_540_a_second(lines):
    assert values(lines, "turn") == pytest.approx([5.73, 18.0, -18.0], abs=0.01)
