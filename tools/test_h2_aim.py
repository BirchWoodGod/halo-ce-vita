"""Halo 2's aim assist: the scores, the point aimed at and the order (h2_aim.c).

Halo 2's rule (read in Kirk's Halo 2 decompilation as a map; our own code):
a candidate's point is the point of its capsule (or sphere) nearest the
aim's line; each score is the angle's falloff times the distance's, full to
half the limit and nothing at it; candidates go by the weapon's autoaim
score, the left weapon's, the magnetism, then the nearer and the nearer the
aim.

The rule's functions are compiled from the source and checked by number.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
AIM = ROOT / "port" / "linux" / "game" / "halo2" / "h2_aim.c"


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <math.h>
#include <stdio.h>
typedef float real;
@FUNCTIONS@
int main(void)
{
	static const real values[] = { 0.0f, 0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f };
	int i;

	for (i = 0; i < (int)(sizeof(values) / sizeof(values[0])); i++)
		printf("falloff %.1f %.3f\n", values[i], h2_aim_falloff(values[i], 2.0f));
	printf("falloff zero %.3f\n", h2_aim_falloff(0.0f, 0.0f));
	{
		/* a standing capsule 1 tall at x 10, the line along x from the origin at heights 0.5 and 2, and off to the side */
		real base[3] = { 10.0f, 0.0f, 0.0f }, axis[3] = { 0.0f, 0.0f, 1.0f }, point[3];
		real origin[3] = { 0.0f, 0.0f, 0.5f }, along[3] = { 1.0f, 0.0f, 0.0f };
		real high[3] = { 0.0f, 0.0f, 2.0f }, side[3] = { 0.0f, 0.3f, 0.5f }, none[3] = { 0.0f, 0.0f, 0.0f };

		h2_aim_capsule_point(base, axis, 0.065f, origin, along, point);
		printf("through %.3f %.3f %.3f\n", point[0], point[1], point[2]);
		h2_aim_capsule_point(base, axis, 0.065f, high, along, point);
		printf("above %.3f %.3f %.3f\n", point[0], point[1], point[2]);
		h2_aim_capsule_point(base, axis, 0.065f, side, along, point);
		printf("beside %.3f %.3f %.3f\n", point[0], point[1], point[2]);
		h2_aim_capsule_point(base, none, 0.04f, side, along, point);
		printf("sphere %.3f %.3f %.3f\n", point[0], point[1], point[2]);
	}
	{
		real a[5] = { 1.0f, 0.0f, 0.5f, 10.0f, 0.01f }, b[5] = { 0.8f, 0.0f, 1.0f, 5.0f, 0.0f };
		real c[5] = { 1.0f, 0.0f, 0.5f, 9.0f, 0.02f }, d[5] = { 1.0f, 0.0f, 0.5f, 9.0f, 0.01f };
		real e[5] = { 0.0f, 0.5f, 0.0f, 9.0f, 0.01f }, f[5] = { 0.0f, 0.0f, 1.0f, 9.0f, 0.01f };

		printf("order %d %d %d %d %d\n", h2_aim_order(a, 1, b, 2) < 0, h2_aim_order(c, 1, a, 2) < 0, h2_aim_order(d, 1, c, 2) < 0,
			h2_aim_order(e, 1, f, 2) < 0, h2_aim_order(d, 3, d, 2) > 0);
	}
	return 0;
}
"""


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    text = AIM.read_text(encoding="latin-1")
    source = HARNESS.replace("@FUNCTIONS@", "\n".join(function(text, name) for name in
        ("h2_aim_falloff", "h2_aim_capsule_point", "h2_aim_order")))
    folder = tmp_path_factory.mktemp("aim")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c"), "-lm"],
        check=True)
    out = subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout
    return out.splitlines()


def test_falloff_full_to_half_then_linear(lines):
    got = {line.split()[1]: float(line.split()[2]) for line in lines if line.startswith("falloff ")}
    assert got == {"0.0": 1.0, "0.5": 1.0, "1.0": 1.0, "1.5": 0.5, "2.0": 0.0, "2.5": 0.0, "3.0": 0.0, "zero": 0.0}


def point(lines, name):
    return [float(v) for v in next(l for l in lines if l.startswith(name + " ")).split()[1:]]


def test_point_on_the_line_when_it_passes_through(lines):
    assert point(lines, "through") == pytest.approx([10.0, 0.0, 0.5], abs=1e-3)


def test_point_at_the_capsule_end_toward_the_line(lines):
    # the line above the top: the top's point, moved up toward the line by the radius
    assert point(lines, "above") == pytest.approx([10.0, 0.0, 1.065], abs=1e-3)


def test_point_moved_toward_the_line_by_the_radius_only(lines):
    assert point(lines, "beside") == pytest.approx([10.0, 0.065, 0.5], abs=1e-3)
    assert point(lines, "sphere") == pytest.approx([10.0, 0.0206, 0.0343], abs=1e-3)


def test_order(lines):
    # autoaim first; then the left weapon's before the magnetism; then the nearer, the nearer the aim, the index
    assert next(l for l in lines if l.startswith("order ")).split()[1:] == ["1", "1", "1", "1", "1"]
