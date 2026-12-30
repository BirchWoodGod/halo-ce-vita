"""A script's cutscene camera point sets the objects' activation to one of
the structure BSP's clusters (object_pvs_set_camera_point), and a BSP switch
left it there: the players' PVS then read that cluster in the new BSP, past
its end on d20 (a halt in a debug build on the captain cinematic, just after
its switch_bsp; the Xbox read past the new BSP's data). The cluster is now
let go after a switch, objects activated as usual until a script sets
another; a co-op host's is still waited out, an object's activation is
untouched, and a switch back to the same BSP keeps it
(source/objects/objects.c).

The functions are taken from the game's source and compiled with stand-ins."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
OBJECTS = (ROOT / "source" / "objects" / "objects.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def statics(source):
    start = source.index("static short objects_port_activating_structure_bsp_index = NONE;")
    return source[start:source.index("\n\n", start)]


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
typedef int boolean;
typedef float real;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define _error_silent 0
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define _object_connected_to_map_bit 0
#define match_assert(file, line, x) do { if (!(x)) { printf("assert %d\n", line); exit(1); } } while (0)
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&(block)->elements[index])
enum { _pvs_activation_normal = 0, _pvs_activation_object, _pvs_activation_cluster };
typedef struct { real x, y, z; } real_point3d;
struct location { short cluster_index; };
struct scenario_cutscene_camera_point { char name[32]; real_point3d position; };
struct test_scenario { struct { struct scenario_cutscene_camera_point elements[4]; } cutscene_camera_points; } scenario;
static struct test_scenario *global_scenario_get(void) { return &scenario; }
struct structure_bsp { struct { long count; } clusters; };
static struct structure_bsp bsps[2] = { { { 40 } }, { { 10 } } };
static short current_bsp = 0;
static short global_structure_bsp_index_get(void) { return current_bsp; }
static struct structure_bsp *global_structure_bsp_get(void) { return &bsps[current_bsp]; }
static short camera_point_cluster;
static void scenario_location_from_point(struct location *location, real_point3d const *point)
{ (void)point; location->cluster_index = camera_point_cluster; }
static void error(int level, char const *format, ...) { (void)level; (void)format; }
struct object_header_datum { int type; void *datum; };
struct object_datum { struct { long flags; struct location location; } object; };
static struct object_header_datum header = { 1, &header };
static struct object_datum object = { { 1, { 5 } } };
static struct object_header_datum *object_header_try_and_get(long index) { return index == 7 ? &header : NULL; }
static long object_get_ultimate_parent(long index) { return index; }
static struct object_datum *object_get(long index) { (void)index; return &object; }
struct { short pvs_activation_type; union { long object_index; short cluster_index; } pvs_activation; } globals;
static void *object_globals_pointer = &globals;
#define object_globals ((__typeof__(&globals))object_globals_pointer)
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	/* a camera point in BSP 0's cluster 30 */
	camera_point_cluster = 30;
	object_pvs_set_camera_point(0);
	CHECK(objects_get_activating_cluster_index() == 30);
	/* a switch that went back to the same BSP: kept */
	CHECK(objects_get_activating_cluster_index() == 30);
	/* switched to BSP 1 (10 clusters): let go, normal activation */
	current_bsp = 1;
	CHECK(objects_get_activating_cluster_index() == NONE);
	CHECK(globals.pvs_activation_type == _pvs_activation_normal);
	/* and back in BSP 0 it stays let go until a script sets another */
	current_bsp = 0;
	CHECK(objects_get_activating_cluster_index() == NONE);
	/* a camera point set in BSP 1 is BSP 1's */
	current_bsp = 1;
	camera_point_cluster = 3;
	object_pvs_set_camera_point(1);
	CHECK(objects_get_activating_cluster_index() == 3);
	/* a co-op host's from before a switch is waited out, not let go */
	current_bsp = 0;
	objects_port_set_activating_cluster(20);
	current_bsp = 1;
	CHECK(objects_get_activating_cluster_index() == NONE);
	CHECK(globals.pvs_activation_type == _pvs_activation_cluster);
	current_bsp = 0;
	CHECK(objects_get_activating_cluster_index() == 20);
	/* an object's activation is untouched by a switch */
	object_pvs_set_object(7);
	current_bsp = 1;
	CHECK(objects_get_activating_cluster_index() == 5);
	CHECK(globals.pvs_activation_type == _pvs_activation_object);
	printf("ok\n");
	return 0;
}
"""


def test_a_scripts_cluster_is_let_go_after_a_bsp_switch(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    functions = "\n".join([statics(OBJECTS)] + [function(OBJECTS, name) for name in (
        "object_pvs_set_object", "object_pvs_set_camera_point", "objects_port_set_activating_cluster",
        "objects_get_activating_cluster_index")])
    source = tmp_path / "activation.c"
    source.write_text(HARNESS.replace("@FUNCTIONS@", functions))
    binary = tmp_path / "activation"
    subprocess.run([cc, "-std=gnu99", "-o", str(binary), str(source)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
