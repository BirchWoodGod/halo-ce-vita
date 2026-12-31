"""Halo 2's melee reach: whom a strike lunges at (h2_spec_play.c, MELEE_REACH).

Halo 2's rule (read in Kirk's Halo 2 decompilation, the biped's melee
target test; our own code): the gap from the striker's eye to the target's
body, less both radii, under 1.2 world units (2.0 for the sword), within 30
degrees up or down, and across within an angle that falls from 50 degrees at
contact to 15 at 1.2 units. Of two such targets the nearer across the gap
wins, or, both under 0.6 units, the one nearer the aim.

The rule's functions are compiled from the source and checked by number.
"""
import math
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
typedef int boolean;
typedef float real;
#define TRUE 1
#define FALSE 0
@FUNCTIONS@
int main(void)
{
	static const real gaps[] = { 0.0f, 0.3f, 0.6f, 0.9f, 1.19f, 1.21f, 1.6f, 1.75f, 1.99f, 2.01f };
	int i;
	real d;

	for (i = 0; i < (int)(sizeof(gaps) / sizeof(gaps[0])); i++)
	{
		/* the widest angle across that still reaches, in tenths of a degree, for a strike and for the sword */
		int lunges;

		for (lunges = 0; lunges < 2; lunges++)
		{
			int widest = -1;

			for (d = 0.0f; d <= 90.0f; d += 0.1f)
				if (h2_spec_melee_reachable(gaps[i], d * 0.017453293f, 0.0f, lunges))
					widest = (int)lroundf(d * 10.0f);
			printf("reach %.2f %d %d\n", gaps[i], lunges, widest);
		}
	}
	printf("pitch %d %d\n", h2_spec_melee_reachable(0.5f, 0.0f, 29.9f * 0.017453293f, FALSE),
		h2_spec_melee_reachable(0.5f, 0.0f, -30.1f * 0.017453293f, FALSE));
	printf("better %d %d %d %d\n", h2_spec_melee_target_better(0.5f, 0.1f, 0.4f, 0.3f),
		h2_spec_melee_target_better(0.5f, 0.3f, 0.4f, 0.1f), h2_spec_melee_target_better(0.7f, 0.0f, 0.9f, 0.5f),
		h2_spec_melee_target_better(0.9f, 0.0f, 0.7f, 0.5f));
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
        ("h2_spec_melee_reachable", "h2_spec_melee_target_better")))
    folder = tmp_path_factory.mktemp("melee_reach")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c"), "-lm"],
        check=True)
    return subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()


def widest(lines, gap, lunges):
    for line in lines:
        part = line.split()
        if part[0] == "reach" and abs(float(part[1]) - gap) < 0.001 and int(part[2]) == lunges:
            return int(part[3]) / 10.0
    raise AssertionError(gap)


def expected(gap):
    t = gap / 1.2
    return math.degrees((1 - t) * math.radians(50) + t * math.radians(15))


def test_a_strike_reaches_1_2_across_the_gap(lines):
    assert widest(lines, 1.19, 0) > 0
    assert widest(lines, 1.21, 0) < 0


def test_the_angle_falls_from_50_at_contact_to_15(lines):
    assert widest(lines, 0.0, 0) == pytest.approx(50.0, abs=0.15)
    for gap in (0.3, 0.6, 0.9, 1.19):
        assert widest(lines, gap, 0) == pytest.approx(expected(gap), abs=0.15)


def test_the_sword_reaches_farther_until_the_angle_closes(lines):
    assert widest(lines, 1.6, 1) == pytest.approx(expected(1.6), abs=0.15)
    # (none left at about 1.71: the sword's last part of its 2.0 is never used)
    assert widest(lines, 1.75, 1) < 0
    assert widest(lines, 1.99, 1) < 0 and widest(lines, 2.01, 1) < 0


def test_30_degrees_up_or_down(lines):
    assert "pitch 1 0" in lines


def test_the_nearer_target_or_the_one_nearer_the_aim_close_in(lines):
    # (both under 0.6: nearer the aim wins; otherwise the smaller gap)
    assert "better 1 0 1 0" in lines


def test_the_lunge_uses_the_rule_behind_its_switch():
    text = SPEC_PLAY.read_text(encoding="latin-1")
    start = function(text, "spec_lunge_start")
    assert "sw.melee_reach" in start and "spec_melee_reachable_here(" in start
    assert "h2_spec_melee_reachable(" in function(text, "spec_melee_reachable_here")
    assert 'spec_switch("MELEE_REACH", 1)' in text
