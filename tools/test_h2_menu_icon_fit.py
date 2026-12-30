"""Halo 2's menus: the button icons (A, B, X, Y) drawn at the line's size
(port/linux/game/halo2/h2_menu_make.c, h2_menu_icon_fit). MCC's conduit-12,
conduit-13 and Handel Gothic fonts carry their icons at 44x50, bigger than
their letters; drawn as they are, they stood taller than the text of
SELECT and BACK and hung below it. An icon's top is the font's ascent and
its foot a seventh of the ascent below the baseline, as in conduit-9, whose
22x25 icons are Halo 2's own size; an icon inside that is drawn its own
size, never bigger. The function, taken from the source, compiled and run.

    python3 -m pytest tools/test_h2_menu_icon_fit.py
"""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_menu_make.c").read_text(encoding="utf-8")


def fit_function():
	start = SOURCE.index("real h2_menu_icon_fit(short ascent, real height)")
	end = SOURCE.index("\n}\n", start) + 3
	return SOURCE[start:end]


PROGRAM = r"""
#include <stdio.h>
#include <stdlib.h>
typedef float real;
%s
int main(int argc, char **argv)
{
	printf("%%.4f\n", (double)h2_menu_icon_fit((short)atoi(argv[1]), (real)atof(argv[2])));
	return 0;
}
"""


@pytest.fixture(scope="module")
def fit(tmp_path_factory):
	cc = shutil.which("cc")
	if not cc:
		pytest.skip("no C compiler")
	folder = tmp_path_factory.mktemp("icon_fit")
	(folder / "fit.c").write_text(PROGRAM % fit_function(), encoding="utf-8")
	subprocess.run([cc, "-o", str(folder / "fit"), str(folder / "fit.c")], check=True)

	def run(ascent, height):
		out = subprocess.run([str(folder / "fit"), str(ascent), str(height)], check=True, capture_output=True, text=True)
		return float(out.stdout)
	return run


def test_halo2_own_size_icons_unchanged(fit):
	# conduit-9: ascent 22, icons 25 tall
	assert fit(22, 25) == 1.0


def test_mcc_conduit_12_icons_fit_the_line(fit):
	# ascent 29, descent 8, icons 50 tall: drawn about 33, inside the line
	scale = fit(29, 50)
	assert scale < 1.0
	drawn = 50 * scale
	assert abs(drawn - 29 * 8 / 7) < 0.01
	assert drawn < 29 + 8


def test_mcc_conduit_13_and_handel_gothic(fit):
	for ascent in (32, 26, 31):
		drawn = 50 * fit(ascent, 50)
		assert drawn <= ascent * 8 / 7 + 0.01
		assert drawn - ascent < ascent / 7 + 0.01


def test_never_bigger(fit):
	# Handel Gothic 24: ascent 57, its 50-tall icons already fit
	assert fit(57, 50) == 1.0
	assert fit(57, 10) == 1.0


def test_no_ascent_left_alone(fit):
	assert fit(0, 50) == 1.0
	assert fit(-3, 50) == 1.0
