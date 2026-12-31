"""halo2.shadows "stencil": the shadow volume builder
(port/linux/game/halo2/h2_stencil_volume.c), built alone with the system's C
compiler and run on small meshes.

What depth-fail stencil counting needs from a volume:
- it is closed and every face points out: each directed edge has its
  reverse, and the signed volume is the prism's (area times length);
- a point inside it counts nonzero and a point outside counts zero (a ray's
  signed crossings, as the stencil counts the faces behind a pixel);
- welding: a mesh split at its seams gives the same volume as a whole one;
- an open mesh still gives a closed volume; a mesh facing away casts none;
- strips turn into triangles that all face the strip's first one's way."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port" / "linux" / "game" / "halo2" / "h2_stencil_volume.c"

PROGRAM = r"""
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "h2_stencil_volume.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

static int failed;

/* a unit cube from 0 to 1, its faces out (right-hand rule) */
static const float cube_points[8 * 3] = {
	0,0,0, 1,0,0, 1,1,0, 0,1,0, 0,0,1, 1,0,1, 1,1,1, 0,1,1 };
static const int cube_triangles[12 * 3] = {
	0,2,1, 0,3,2,   /* bottom, -z */
	4,5,6, 4,6,7,   /* top, +z */
	0,1,5, 0,5,4,   /* -y */
	2,3,7, 2,7,6,   /* +y */
	1,2,6, 1,6,5,   /* +x */
	3,0,4, 3,4,7 }; /* -x */

static double signed_volume(const struct h2_stencil_volume *volume)
{
	double sum = 0;
	int t;

	for (t = 0; t < volume->triangle_count; t++)
	{
		const float *p = volume->points + t * 9;

		sum += (p[0] * (p[4] * p[8] - p[5] * p[7]) - p[1] * (p[3] * p[8] - p[5] * p[6]) +
			p[2] * (p[3] * p[7] - p[4] * p[6])) / 6.0;
	}
	return sum;
}

static int same(const float *a, const float *b)
{
	return fabsf(a[0] - b[0]) < 1e-5f && fabsf(a[1] - b[1]) < 1e-5f && fabsf(a[2] - b[2]) < 1e-5f;
}

/* every directed edge's reverse is there exactly as often */
static int closed(const struct h2_stencil_volume *volume)
{
	int t, k, u, j;

	for (t = 0; t < volume->triangle_count; t++)
	{
		for (k = 0; k < 3; k++)
		{
			const float *a = volume->points + t * 9 + k * 3, *b = volume->points + t * 9 + ((k + 1) % 3) * 3;
			int forward = 0, backward = 0;

			for (u = 0; u < volume->triangle_count; u++)
			{
				for (j = 0; j < 3; j++)
				{
					const float *c = volume->points + u * 9 + j * 3, *d = volume->points + u * 9 + ((j + 1) % 3) * 3;

					forward += same(a, c) && same(b, d);
					backward += same(a, d) && same(b, c);
				}
			}
			if (forward != backward)
				return 0;
		}
	}
	return 1;
}

/* the signed count of faces a ray from the point crosses (+1 leaving
through a face that points along the ray, -1 entering): what the stencil
counts behind a pixel; nonzero inside */
static int winding(const struct h2_stencil_volume *volume, const float point[3], const float ray[3])
{
	int t, count = 0;

	for (t = 0; t < volume->triangle_count; t++)
	{
		const float *a = volume->points + t * 9, *b = a + 3, *c = a + 6;
		float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
		float p[3] = { ray[1] * e2[2] - ray[2] * e2[1], ray[2] * e2[0] - ray[0] * e2[2], ray[0] * e2[1] - ray[1] * e2[0] };
		float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2], s[3], q[3], u, v, d;

		if (fabsf(det) < 1e-9f)
			continue;
		s[0] = point[0] - a[0]; s[1] = point[1] - a[1]; s[2] = point[2] - a[2];
		u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / det;
		if (u < 0 || u > 1)
			continue;
		q[0] = s[1] * e1[2] - s[2] * e1[1]; q[1] = s[2] * e1[0] - s[0] * e1[2]; q[2] = s[0] * e1[1] - s[1] * e1[0];
		v = (ray[0] * q[0] + ray[1] * q[1] + ray[2] * q[2]) / det;
		if (v < 0 || u + v > 1)
			continue;
		d = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) / det;
		if (d > 0)
			count += det < 0 ? 1 : -1;
	}
	return count;
}

int main(void)
{
	struct h2_stencil_volume volume;
	const float down[3] = { 0, 0, -1 }, center[3] = { 0.5f, 0.5f, 0.5f };
	/* (a ray that hits no edge or corner) */
	const float ray[3] = { 0.31f, 0.17f, 0.93f };
	int split_triangles[12 * 3];
	int t, k, added;

	memset(&volume, 0, sizeof(volume));

	/* a cube lit from above: its top face, the top pushed down to the far
	cap, and the top square's four edges: 12 triangles */
	h2_stencil_volume_begin(&volume);
	added = h2_stencil_volume_add(&volume, cube_points, 8, cube_triangles, 12, down, center, 4.0f, 0.0f);
	CHECK(added == 12);
	CHECK(volume.triangle_count == 12);
	CHECK(closed(&volume));
	/* (from z 1 down to z 0.5 - 4 = -3.5: 4.5 high) */
	CHECK(fabs(signed_volume(&volume) - 4.5) < 1e-4);
	{
		const float inside[3] = { 0.4f, 0.6f, -1.0f }, under_top[3] = { 0.5f, 0.5f, 0.7f };
		const float beside[3] = { 1.6f, 0.5f, -1.0f }, above[3] = { 0.5f, 0.5f, 1.5f }, past[3] = { 0.5f, 0.5f, -4.0f };

		CHECK(winding(&volume, inside, ray) != 0);
		CHECK(winding(&volume, under_top, ray) != 0);
		CHECK(winding(&volume, beside, ray) == 0);
		CHECK(winding(&volume, above, ray) == 0);
		CHECK(winding(&volume, past, ray) == 0);
	}

	/* the bias: the whole volume pushed along the light, the lit face
	outside it */
	h2_stencil_volume_begin(&volume);
	h2_stencil_volume_add(&volume, cube_points, 8, cube_triangles, 12, down, center, 4.0f, 0.01f);
	CHECK(closed(&volume));
	{
		const float on_top[3] = { 0.5f, 0.5f, 0.995f }, below_top[3] = { 0.5f, 0.5f, 0.98f };

		CHECK(winding(&volume, on_top, ray) == 0);
		CHECK(winding(&volume, below_top, ray) != 0);
	}

	/* a slanted light: still closed, the right volume (a slanted prism has
	the same volume as a straight one of its height) */
	{
		float slant[3] = { 0.3f, -0.2f, -0.9f };
		float length = sqrtf(slant[0] * slant[0] + slant[1] * slant[1] + slant[2] * slant[2]);

		slant[0] /= length; slant[1] /= length; slant[2] /= length;
		h2_stencil_volume_begin(&volume);
		h2_stencil_volume_add(&volume, cube_points, 8, cube_triangles, 12, slant, center, 4.0f, 0.0f);
		CHECK(closed(&volume));
		CHECK(signed_volume(&volume) > 0.0);
		{
			float shadow[3];

			for (k = 0; k < 3; k++)
				shadow[k] = center[k] + slant[k] * 2.5f;
			CHECK(winding(&volume, shadow, ray) != 0);
		}
	}

	/* the same cube with each face's corners its own (split at seams, as a
	model's texture coordinates split it): welded, the same 12 */
	{
		/* (each triangle's corners its own: 36) */
		float points[36 * 3];

		for (t = 0; t < 36; t++)
		{
			memcpy(&points[t * 3], &cube_points[cube_triangles[t] * 3], sizeof(float) * 3);
			split_triangles[t] = t;
		}
		h2_stencil_volume_begin(&volume);
		added = h2_stencil_volume_add(&volume, points, 36, split_triangles, 12, down, center, 4.0f, 0.0f);
		CHECK(added == 12);
		CHECK(closed(&volume));
		CHECK(fabs(signed_volume(&volume) - 4.5) < 1e-4);
	}

	/* an open mesh: one lit square, a closed volume all the same */
	{
		static const float square[4 * 3] = { 0,0,1, 1,0,1, 1,1,1, 0,1,1 };
		static const int faces[2 * 3] = { 0,1,2, 0,2,3 };

		h2_stencil_volume_begin(&volume);
		added = h2_stencil_volume_add(&volume, square, 4, faces, 2, down, center, 4.0f, 0.0f);
		CHECK(added == 12);
		CHECK(closed(&volume));
		CHECK(fabs(signed_volume(&volume) - 4.5) < 1e-4);

		/* the light from below: the square faces away, no volume */
		{
			const float up[3] = { 0, 0, 1 };

			h2_stencil_volume_begin(&volume);
			CHECK(h2_stencil_volume_add(&volume, square, 4, faces, 2, up, center, 4.0f, 0.0f) == 0);
			CHECK(volume.triangle_count == 0);
		}
	}

	/* two meshes in one volume: both prisms, still closed */
	{
		float moved[8 * 3];
		const float far_center[3] = { 3.5f, 0.5f, 0.5f };

		for (t = 0; t < 8; t++)
		{
			moved[t * 3] = cube_points[t * 3] + 3.0f;
			moved[t * 3 + 1] = cube_points[t * 3 + 1];
			moved[t * 3 + 2] = cube_points[t * 3 + 2];
		}
		h2_stencil_volume_begin(&volume);
		h2_stencil_volume_add(&volume, cube_points, 8, cube_triangles, 12, down, center, 4.0f, 0.0f);
		h2_stencil_volume_add(&volume, moved, 8, cube_triangles, 12, down, far_center, 4.0f, 0.0f);
		CHECK(volume.triangle_count == 24);
		CHECK(closed(&volume));
		CHECK(fabs(signed_volume(&volume) - 9.0) < 1e-4);
	}

	/* bad indices and repeated corners are passed over */
	{
		static const int bad[3 * 3] = { 0,1,99, 4,4,5, -1,2,3 };

		h2_stencil_volume_begin(&volume);
		CHECK(h2_stencil_volume_add(&volume, cube_points, 8, bad, 3, down, center, 4.0f, 0.0f) == 0);
	}

	/* a strip: 0 1 2 3 3 4 5 is (0 1 2) (2 1 3) and, past the join's two
	empty ones, (3 4 5): each odd one turned, all one way */
	{
		static const unsigned short strip[7] = { 0, 1, 2, 3, 3, 4, 5 };
		int list[5 * 3];
		int count = h2_stencil_volume_strip(strip, 7, list);

		CHECK(count == 3);
		CHECK(list[0] == 0 && list[1] == 1 && list[2] == 2);
		CHECK(list[3] == 2 && list[4] == 1 && list[5] == 3);
		CHECK(list[6] == 3 && list[7] == 4 && list[8] == 5);
	}
	{
		/* a flat strip of four triangles: every one faces +z */
		static const float points[6 * 3] = { 0,0,0, 0,1,0, 1,0,0, 1,1,0, 2,0,0, 2,1,0 };
		static const unsigned short strip[6] = { 1, 0, 3, 2, 5, 4 };
		int list[4 * 3], count = h2_stencil_volume_strip(strip, 6, list);

		CHECK(count == 4);
		for (t = 0; t < count; t++)
		{
			const float *a = &points[list[t * 3] * 3], *b = &points[list[t * 3 + 1] * 3], *c = &points[list[t * 3 + 2] * 3];
			float z = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);

			CHECK(z > 0);
		}
	}

	h2_stencil_volume_free(&volume);
	return failed != 0;
}
"""


def test_h2_stencil_volume(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "volume_test.c"
    source.write_text(PROGRAM, encoding="utf-8")
    program = tmp_path / "volume_test"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Wextra", "-Werror", "-I", str(SOURCE.parent), str(source),
                    str(SOURCE), "-lm", "-o", str(program)], check=True)
    result = subprocess.run([str(program)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
