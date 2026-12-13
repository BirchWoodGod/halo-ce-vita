"""More dynamic lights than a view holds (MAXIMUM_LIGHTS_PER_WINDOW): the
window refuses the rest (rasterizer_light_submit returns NONE), says so once
and then once every 1,000, and the lights it took keep their count, so that
no object is left naming a light the window never took.

rasterizer_light_submit is taken from the game's source
(source/rasterizer/rasterizer_lights.c) and compiled with stand-ins."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
LIGHTS = (ROOT / "source" / "rasterizer" / "rasterizer_lights.c").read_text(encoding="utf-8")
OBJECT_LIGHTS = (ROOT / "source" / "objects" / "object_lights.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <math.h>
typedef int boolean;
typedef float real;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define MAXIMUM_LIGHTS_PER_WINDOW 8
#define _error_silent 0
#define _rasterizer_statistics_mode_geometry 1
#define match_assert(file, line, x) do { if (!(x)) { printf("assert %d\n", line); return NONE; } } while (0)
typedef struct { real x, y, z; } real_point3d;
typedef struct { real i, j, k; } real_vector3d;
typedef struct { real red, green, blue; } real_rgb_color;
struct rasterizer_light_submit_parameters
{
	void *definition;
	real_point3d position;
	real_vector3d forward;
	real_vector3d up;
	real_rgb_color color;
	real radius;
};
static struct { long light_count; struct rasterizer_light_submit_parameters lights[MAXIMUM_LIGHTS_PER_WINDOW]; }
	rasterizer_lights;
static struct { int statistics_mode; } rasterizer_debug_options;
static struct { int dynamic_light_count; } rasterizer_frame_statistics;
static int errors;
static void error(int level, char const *format, ...) { (void)level; (void)format; errors++; }
static boolean valid_real(real value) { return isfinite(value); }
@FUNCTION@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	struct rasterizer_light_submit_parameters light = { 0 };
	long index, refused = 0;

	light.radius = 1.0f;
	light.color.red = light.color.green = light.color.blue = 0.5f;
	for (index = 0; index < MAXIMUM_LIGHTS_PER_WINDOW + 5; index++)
	{
		long result = rasterizer_light_submit(&light);

		if (index < MAXIMUM_LIGHTS_PER_WINDOW)
			CHECK(result == index);
		else
		{
			CHECK(result == NONE);
			refused++;
		}
	}
	CHECK(rasterizer_lights.light_count == MAXIMUM_LIGHTS_PER_WINDOW);
	CHECK(refused == 5);
	/* said once for the five */
	CHECK(errors == 1);
	/* and once more by the 1,001st */
	for (index = 0; index < 1000; index++)
		rasterizer_light_submit(&light);
	CHECK(errors == 2);
	printf("ok\n");
	return 0;
}
"""


def test_lights_past_the_window_are_refused_quietly(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "lights.c"
    source.write_text(HARNESS.replace("@FUNCTION@", function(LIGHTS, "rasterizer_light_submit")))
    binary = tmp_path / "lights"
    subprocess.run([cc, "-std=c99", "-o", str(binary), str(source), "-lm"], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout


def test_an_objects_lights_leave_out_refused_ones():
    """The light count follows only a light the window took, and an object's
    list of rasterizer lights keeps only lights that were drawn."""
    submit = OBJECT_LIGHTS.index("light->rasterizer_light_index = rasterizer_light_submit(")
    after = OBJECT_LIGHTS[submit:submit + 600]
    assert "if (light->rasterizer_light_index != NONE)\n\t\t\t\t\t\tdebug_rasterizer_light_count" in after
    dynamic = OBJECT_LIGHTS[OBJECT_LIGHTS.index("light_get(lighting->point_light_indices[light_index])->"
                                                "rasterizer_light_index") - 400:]
    dynamic = dynamic[:1200]
    assert "if (rasterizer_index != NONE)\n\t\t\t\tlighting->point_light_indices[kept++] = rasterizer_index;" \
        in dynamic
    assert "lighting->point_light_count = kept;" in dynamic
