"""Multiplayer scenery keeps its permutations across BSP switches.

A map with more than one BSP (a Custom Edition map's time of day, such as
Snow Grove) recreates its unnamed automatic scenery on a switch. Each machine
has drawn different random numbers by then, so the rocks and trees could
differ from one player to the next. Now the first variant and region
permutations each placement gets are kept for the game, in a network
multiplayer game on a map of more than one BSP (chester's fix, OpenCE
50dac851d5). The random draws themselves are unchanged.

The two functions are taken from port/linux/game/network_objects.c and
compiled with stand-ins; the hook points are checked in the sources."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
NETWORK = (ROOT / "port" / "linux" / "game" / "network_objects.c").read_text(encoding="latin-1")
OBJECTS = (ROOT / "source" / "objects" / "objects.c").read_text(encoding="latin-1")
TYPES = (ROOT / "source" / "objects" / "object_types.c").read_text(encoding="latin-1")


def block():
    start = NETWORK.index("struct scenery_permutation\n{")
    end = NETWORK.index("\n}\n", NETWORK.index("void network_objects_preserve_scenery_permutations(")) + 3
    return NETWORK[start:end]


PROGRAM = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
typedef unsigned char byte;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define MAXIMUM_REGIONS_PER_OBJECT 8
#define MAXIMUM_SCENERY_DATUMS_PER_SCENARIO 2000
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define VALID_INDEX(i, n) ((i) >= 0 && (i) < (n))
#define csmemset memset
#define csmemcpy memcpy
enum { _object_type_biped, _object_type_scenery = 6 };
struct scenario { struct { long count; } structure_bsp_references, scenery; };
static struct scenario scenario;
static struct scenario *global_scenario_get(void) { return &scenario; }
static boolean engine = TRUE, network = TRUE, splitscreen = FALSE;
static boolean game_engine_running(void) { return engine; }
static boolean network_game_is_active(void) { return network; }
static boolean network_game_is_splitscreen_local(void) { return splitscreen; }
struct object_datum
{
	long definition_index;
	struct { short type; short variant_number; byte region_permutations[MAXIMUM_REGIONS_PER_OBJECT]; } object;
};
static struct object_datum objects[4];
static struct object_datum *object_get(long index) { return &objects[index]; }
void network_objects_preserve_scenery_permutations(short scenery_index, long object_index);
@BLOCK@
static void make(long index, long definition, short variant, byte region)
{
	objects[index].definition_index = definition;
	objects[index].object.type = _object_type_scenery;
	objects[index].object.variant_number = variant;
	memset(objects[index].object.region_permutations, region, MAXIMUM_REGIONS_PER_OBJECT);
}
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
	scenario.structure_bsp_references.count = 2;
	scenario.scenery.count = 10;
	scenery_permutations_new_game();
	/* the first time a placement appears its draw is kept... */
	make(0, 500, 1, 3);
	network_objects_preserve_scenery_permutations(4, 0);
	CHECK(objects[0].object.variant_number == 1 && objects[0].object.region_permutations[0] == 3);
	/* ...and after a BSP switch the new object gets the same, whatever it drew */
	make(1, 500, 2, 5);
	network_objects_preserve_scenery_permutations(4, 1);
	CHECK(objects[1].object.variant_number == 1 && objects[1].object.region_permutations[7] == 3);
	/* another placement keeps its own */
	make(2, 500, 2, 5);
	network_objects_preserve_scenery_permutations(5, 2);
	CHECK(objects[2].object.variant_number == 2);
	/* a different definition in the slot starts over */
	make(3, 501, 0, 1);
	network_objects_preserve_scenery_permutations(4, 3);
	CHECK(objects[3].object.variant_number == 0 && objects[3].object.region_permutations[0] == 1);
	/* not scenery: left alone */
	make(1, 500, 2, 5);
	objects[1].object.type = _object_type_biped;
	network_objects_preserve_scenery_permutations(5, 1);
	CHECK(objects[1].object.variant_number == 2);
	/* out of range: left alone */
	make(1, 500, 2, 5);
	network_objects_preserve_scenery_permutations(10, 1);
	network_objects_preserve_scenery_permutations(-1, 1);
	CHECK(objects[1].object.variant_number == 2);
	/* a new game forgets the choices */
	scenery_permutations_new_game();
	make(1, 500, 7, 5);
	network_objects_preserve_scenery_permutations(4, 1);
	CHECK(objects[1].object.variant_number == 7);
	make(2, 500, 3, 6);
	network_objects_preserve_scenery_permutations(4, 2);
	CHECK(objects[2].object.variant_number == 7);
	/* one BSP, split screen, no network game, no game engine: nothing kept */
	scenario.structure_bsp_references.count = 1;
	scenery_permutations_new_game();
	make(1, 500, 2, 5); network_objects_preserve_scenery_permutations(5, 1);
	make(2, 500, 3, 6); network_objects_preserve_scenery_permutations(5, 2);
	CHECK(objects[2].object.variant_number == 3);
	scenario.structure_bsp_references.count = 2;
	splitscreen = TRUE;
	scenery_permutations_new_game();
	make(1, 500, 2, 5); network_objects_preserve_scenery_permutations(5, 1);
	make(2, 500, 3, 6); network_objects_preserve_scenery_permutations(5, 2);
	CHECK(objects[2].object.variant_number == 3);
	splitscreen = FALSE;
	network = FALSE;
	scenery_permutations_new_game();
	make(1, 500, 2, 5); network_objects_preserve_scenery_permutations(5, 1);
	make(2, 500, 3, 6); network_objects_preserve_scenery_permutations(5, 2);
	CHECK(objects[2].object.variant_number == 3);
	network = TRUE;
	engine = FALSE;
	scenery_permutations_new_game();
	make(1, 500, 2, 5); network_objects_preserve_scenery_permutations(5, 1);
	make(2, 500, 3, 6); network_objects_preserve_scenery_permutations(5, 2);
	CHECK(objects[2].object.variant_number == 3);
	printf("ok\n");
	return 0;
}
"""


def test_scenery_permutations(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "scenery.c"
    source.write_text(PROGRAM.replace("@BLOCK@", block()), encoding="utf-8")
    binary = tmp_path / "scenery"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_hooks():
    # (a new game clears the choices)
    new_game = NETWORK[NETWORK.index("void network_objects_new_game("):]
    assert "scenery_permutations_new_game();" in new_game[:new_game.index("\n}\n")]
    # (object creation restores the choice after the random draws, before the nodes)
    creation = OBJECTS[OBJECTS.index("static long object_new_internal("):]
    draws = creation.index("object_choose_random_region_permutations(object_index);")
    keep = creation.index("network_objects_preserve_scenery_permutations(scenery_index, object_index);")
    assert draws < keep < creation.index("object_compute_node_matrices(object_index);")
    assert re.search(r"long object_new\(\s*struct object_placement_data \*data\)\s*\{\s*return object_new_internal\(data, NONE\);",
                     OBJECTS)
    # (only a BSP switch's automatic, unnamed scenery passes its index)
    assert "object_type == _object_type_scenery && scenario_object->name_index == NONE ?" in TYPES
    assert "object_new_from_scenario(scenario_object, scenario_palette, scenery_index);" in TYPES
    assert TYPES.count("object_new_from_scenario(scenario_object, scenario_palette, NONE);") == 2
