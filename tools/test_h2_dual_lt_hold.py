"""Halo 2's LT after the left weapon is lost (h2_dual_wield.c, LT_HOLD).

Halo 2's rule (read in Kirk's Halo 2 decompilation as a map; our own code):
while dual wielding LT is the left weapon's trigger; a player who loses the
left weapon with LT held throws no grenade until he lets LT go.

The rule's function is compiled from the source and run through presses.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
DUAL = ROOT / "port" / "linux" / "game" / "halo2" / "h2_dual_wield.c"


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
@FUNCTIONS@
int main(void)
{
	/* (each update: dual, LT down) */
	static const int steps[][2] = { { 1, 1 }, { 1, 1 }, { 0, 1 }, { 0, 1 }, { 0, 0 }, { 0, 1 }, { 1, 0 }, { 0, 1 } };
	boolean held = FALSE;
	int i;

	for (i = 0; i < (int)(sizeof(steps) / sizeof(steps[0])); i++)
		printf("%d", h2_dual_wield_lt_blocked(steps[i][0], steps[i][1], &held));
	printf("\n");
	return 0;
}
"""


def test_lt_held_from_the_left_weapon_throws_no_grenade_until_released(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    source = HARNESS.replace("@FUNCTIONS@", function(DUAL.read_text(encoding="latin-1"), "h2_dual_wield_lt_blocked"))
    (tmp_path / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(tmp_path / "test"), str(tmp_path / "test.c")], check=True)
    out = subprocess.run([str(tmp_path / "test")], check=True, capture_output=True, text=True).stdout.strip()
    # dual (held back: LT is the left trigger), lost with LT held (held back), released (free), pressed again
    # (a grenade), dual again not pressed, lost then pressed (a grenade)
    assert out == "11110010"
