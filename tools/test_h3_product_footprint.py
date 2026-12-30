"""A Halo 3 level's made maps (port/linux/game/halo2/h3_level.c,
bitmap_product_write): a render method's maps made one map, at most 1024
texels a side. A detail repeated more times than that holds is read over the
texels each of the product's covers, their mean (h3_footprint.inc), not at one
point of them: read at one point, Hugetowers' shield dome (its overlay 30
times over its mask, 7.5 of its texels to one of the product's) was grain
drawn over the sky. A detail at a texel a texel or finer is read at one
point, as before.

These build h3_footprint.inc alone and run it."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"

HARNESS = r"""
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "h3_footprint.inc"

/* a map w by h: texel (x, y) white where (x + y) is even, black elsewhere -
the finest pattern a map holds - its alpha x */
static unsigned char *checker(long w, long h)
{
	unsigned char *t = malloc(4 * w * h);
	long x, y;

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
		{
			unsigned char v = (x + y) % 2 ? 0 : 255;

			t[4 * (y * w + x) + 0] = t[4 * (y * w + x) + 1] = t[4 * (y * w + x) + 2] = v;
			t[4 * (y * w + x) + 3] = (unsigned char)x;
		}
	return t;
}

int main(void)
{
	unsigned char *t = checker(256, 256);
	float out[4], lowest = 2.0f, highest = -1.0f;
	long i;

	/* (one point: the texel's light, its stored value squared; 128 stored is 0.252) */
	t[4 * (5 * 256 + 3)] = 128;
	h3_footprint_sample(t, 256, 256, 3.5f / 256, 5.5f / 256, 0.0f, 0.0f, out);
	printf("point %.4f %.4f\n", out[0], out[3]);
	/* (a footprint of a texel or less: one point, as before) */
	h3_footprint_sample(t, 256, 256, 3.5f / 256, 5.5f / 256, 1.0f / 256, 1.0f / 256, out);
	printf("one %.4f\n", out[0]);
	t[4 * (5 * 256 + 3)] = 255;
	/* (the dome's: 7.5 texels a texel - the checker's mean, half its light, wherever it is read) */
	for (i = 0; i < 1024; i++)
	{
		h3_footprint_sample(t, 256, 256, (i + 0.5f) / 1024 * 30.0f, (i * 7 % 1024 + 0.5f) / 1024 * 30.0f, 30.0f / 1024, 30.0f / 1024, out);
		lowest = out[0] < lowest ? out[0] : lowest;
		highest = out[0] > highest ? out[0] : highest;
	}
	printf("footprint %.4f %.4f\n", lowest, highest);
	/* (one point over the same: the checker's black or white) */
	lowest = 2.0f, highest = -1.0f;
	for (i = 0; i < 1024; i++)
	{
		h3_footprint_sample(t, 256, 256, (i + 0.5f) / 1024 * 30.0f, (i * 7 % 1024 + 0.5f) / 1024 * 30.0f, 0.0f, 0.0f, out);
		lowest = out[0] < lowest ? out[0] : lowest;
		highest = out[0] > highest ? out[0] : highest;
	}
	printf("points %.4f %.4f\n", lowest, highest);
	/* (wrapped: a repeat past the map's edge reads its start) */
	h3_footprint_sample(t, 256, 256, 1.0f + 2.5f / 256, 0.5f / 256, 0.0f, 0.0f, out);
	printf("wrapped %.4f\n", out[3] * 255.0f);
	/* (the taps a side: one, the texels covered, at most 16) */
	printf("taps %ld %ld %ld %ld\n", h3_footprint_taps(0.0f, 256), h3_footprint_taps(1.0f / 256, 256),
		h3_footprint_taps(7.5f / 256, 256), h3_footprint_taps(1.0f, 256));
	free(t);
	return 0;
}
"""


@pytest.fixture(scope="module")
def results(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    work = tmp_path_factory.mktemp("product_footprint")
    (work / "harness.c").write_text(HARNESS)
    binary = work / "harness"
    subprocess.run([compiler, "-std=gnu11", "-w", "-I", str(HALO2), "-o", str(binary), str(work / "harness.c"), "-lm"],
                   check=True)
    out = subprocess.run([str(binary)], capture_output=True, text=True, check=True).stdout
    return {line.split(" ", 1)[0]: [float(v) for v in line.split()[1:]] for line in out.splitlines()}


def test_a_point_is_the_texel_as_light(results):
    assert results["point"] == pytest.approx([(128 / 255) ** 2, 3 / 255], abs=1e-4)


def test_a_footprint_of_a_texel_or_less_is_one_point_as_before(results):
    assert results["one"] == pytest.approx([(128 / 255) ** 2], abs=1e-4)


def test_a_detail_finer_than_the_product_is_read_as_its_mean(results):
    lowest, highest = results["footprint"]
    assert 0.40 < lowest <= highest < 0.60, results["footprint"]


def test_read_at_one_point_the_same_detail_is_grain(results):
    assert results["points"] == [0.0, 1.0]


def test_a_read_wraps(results):
    assert results["wrapped"] == [2.0]


def test_taps_are_the_texels_covered_up_to_sixteen(results):
    assert results["taps"] == [1, 1, 8, 16]
