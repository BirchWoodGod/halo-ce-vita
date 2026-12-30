"""Halo 2 kit reader: its walks over a map's tags (port/linux/game/halo2/
h2_ce_hud.c, h2_ce_convert.c, h2_ce_map.c) come through tags made up to lie.
A block that says it has an element at an address outside the tags (a
weapon HUD's crosshairs at 0x1234, as an MCC map's can be and still pass its
reader's checks) is no block: h2_ce_tags_block gives none with a count of 0,
and every walk reads nothing of it."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"

CASES = ["block", "crosshairs", "crosshair-items", "weapon-numbers", "unit-overlays", "unit-meters",
	"grenade-overlays", "bitmaps", "pitch-ranges", "permutations"]


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	folder = tmp_path_factory.mktemp("kit_hostile_tags")
	# (the reader's files alone, with only what of cseries.h they use)
	(folder / "cseries.h").write_text("#pragma once\n#include <stdint.h>\ntypedef int boolean;\n"
		"#define TRUE 1\n#define FALSE 0\n#define NONE (-1)\n")
	built = folder / "hostile_tags"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-I", str(folder), "-I", str(HALO2),
		str(ROOT / "tools/tests/h2_ce_hostile_tags_test.c"), str(HALO2 / "h2_ce_hud.c"),
		str(HALO2 / "h2_ce_convert.c"), str(HALO2 / "h2_ce_map.c"), "-o", str(built)], check=True)
	return built


@pytest.mark.parametrize("case", CASES)
def test_walks_come_through_lying_blocks(program, case):
	run = subprocess.run([str(program), case], capture_output=True, text=True, timeout=30)
	assert run.returncode == 0, run.stderr
	assert run.stdout.strip() == case + " ok"
