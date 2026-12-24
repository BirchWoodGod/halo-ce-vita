"""Two contrail crashes (source/render/render_contrails.c).

A contrail faded by its angle to the camera (its shader's fade mode) divided
by the point's distance to the camera, and a player's own projectile's first
point is made at the eye: 0 over 0, an alpha that is not a number (a halt on
the color check in a debug build). A point at the camera is not faded now.

A point is given its first state only by its first aging, which this port
runs on the first frame after a tick; one made on another frame was drawn
from the state before the first (index -1). It is drawn in the first state.

contrail_fade is taken from the game's source and compiled with stand-ins."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CONTRAILS = (ROOT / "source" / "render" / "render_contrails.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <math.h>
typedef float real;
#define _real_epsilon 0.0001f
#define _contrail_fades_slowly_bit 0
typedef struct { real x, y, z; } real_point3d;
typedef struct { real i, j, k; } real_vector3d;
struct contrail_definition { long flags; };
static struct { struct { real_point3d position; } camera; } render;
static void vector_from_points3d(real_point3d const *a, real_point3d const *b, real_vector3d *v)
{ v->i = b->x - a->x; v->j = b->y - a->y; v->k = b->z - a->z; }
static real magnitude3d(real_vector3d const *v) { return sqrtf(v->i * v->i + v->j * v->j + v->k * v->k); }
static real dot_product3d(real_vector3d const *a, real_vector3d const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
static real transition_function_evaluate(short type, real value) { (void)type; return value * value; }
@FUNCTION@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	struct contrail_definition plain = { 0 }, slow = { 1 };
	real_point3d at_camera = { 1, 2, 3 }, away = { 1, 2, 13 };
	real_vector3d normal = { 0, 0, 1 }, sideways = { 1, 0, 0 };

	render.camera.position = at_camera;
	/* at the camera: whole, or none in the inverted mode; never not a number */
	CHECK(contrail_fade(&plain, 1, &at_camera, &normal) == 1.f);
	CHECK(contrail_fade(&slow, 1, &at_camera, &normal) == 1.f);
	CHECK(contrail_fade(&plain, 2, &at_camera, &normal) == 0.f);
	CHECK(contrail_fade(&plain, 0, &at_camera, &normal) == 1.f);
	/* away from it, as before */
	CHECK(fabsf(contrail_fade(&plain, 1, &away, &normal) - 1.f) < 1e-6f);
	CHECK(fabsf(contrail_fade(&plain, 1, &away, &sideways)) < 1e-6f);
	CHECK(fabsf(contrail_fade(&plain, 2, &away, &sideways) - 1.f) < 1e-6f);
	printf("ok\n");
	return 0;
}
"""


def test_a_point_at_the_camera_is_not_faded(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "fade.c"
    source.write_text(HARNESS.replace("@FUNCTION@", function(CONTRAILS, "contrail_fade")))
    binary = tmp_path / "fade"
    subprocess.run([cc, "-std=c99", "-o", str(binary), str(source), "-lm"], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout


def test_a_point_with_no_state_yet_is_drawn_in_the_first():
    body = function(CONTRAILS, "render_contrail")
    assert "point_state_index = (signed char)point->state_index;" in body
    assert "if (point_state_index == NONE)\n\t\t\t\t{\n\t\t\t\t\tpoint_state_index = 0;\n" \
           "\t\t\t\t\tpoint_transitioning = FALSE;" in body
    # every state read in the drawing goes through it
    assert "point->state_index" not in body.replace("(signed char)point->state_index", "")
    assert "if (point_transitioning)" in body
