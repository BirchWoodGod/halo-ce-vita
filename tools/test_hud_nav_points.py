"""Scripts' nav points: up to 64 a local player, the Xbox's 4 kept in place.

A script shows up to 64 nav points to each local player, not the Xbox's 4.
The Xbox's 4 stay in the game state's "hud nav points" of its size (0xC0,
so the allocation checksum and every older saved game are as they were),
and a slot past them is taken only when they are full, so a map that shows
no more than 4 (every Xbox map) keeps them where the Xbox did. The other 60
are in the game state's unused tail (port/linux/include/game_state_tail.h),
after OpenSauce's bytes and before the end MCC's use, with a magic word and
a stamp (the game time and the 4 slots' checksum, as it was saved): a saved
game without them (an older build's) loads with them empty.

The functions are taken from source/interface/hud_nav_points.c and compiled
with stand-ins for the players, the game time and the scenario.

Inspired by OpenCE #979 by bnunu and #981 by chester."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HUD = (ROOT / "source" / "interface" / "hud_nav_points.c").read_text(encoding="utf-8")
TAIL = (ROOT / "port" / "linux" / "include" / "game_state_tail.h").read_text(encoding="utf-8")
OPENSAUCE = (ROOT / "port" / "linux" / "include" / "opensauce.h").read_text(encoding="utf-8")
OPENSAUCE_SCRIPTS = (ROOT / "port" / "common" / "modes" / "opensauce" / "game" / "opensauce_scripts.c").read_text(
    encoding="utf-8")
MCC = (ROOT / "port" / "common" / "mcc" / "game" / "mcc_checkpoint.c").read_text(encoding="latin-1")
GAME_STATE = (ROOT / "source" / "saved games" / "game_state.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def between(source, start, end):
    first = source.index(start)
    return source[first:source.index(end, first) + len(end)]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
/* (the game's long is 32 bits: tools/lp64_rewrite.py) */
#define long int
typedef int boolean;
typedef float real;
typedef unsigned char byte;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define _error_silent 0
#define csmemset memset
#define match_assert(file, line, x) ((void)0)
enum { MAXIMUM_NUMBER_OF_LOCAL_PLAYERS = 4 };
@TAIL@
static int errors;
static void error(int kind, char const *format, ...) { (void)kind; (void)format; errors++; }
static unsigned char tail[16384];
static unsigned long tail_capacity = sizeof(tail);
static void *game_state_port_cpu_region(unsigned long *used, unsigned long *capacity)
{ *used = 0; *capacity = tail_capacity; return tail; }
static void crc_new(unsigned long *crc) { *crc = 0xFFFFFFFFUL; }
static void crc_checksum_buffer(unsigned long *crc, void const *buffer, long size)
{
	long i;
	for (i = 0; i < size; i++) *crc = (*crc * 31) ^ ((unsigned char const *)buffer)[i];
}
static long now = 100;
static boolean game_time_initialized(void) { return TRUE; }
static long game_time_get(void) { return now; }
struct tag_block { long count; };
struct scenario { struct tag_block cutscene_flags; };
static struct scenario the_scenario = { { 20 } };
static struct scenario *global_scenario_get(void) { return &the_scenario; }
struct hud_globals_definition { struct { struct { long count; } arrows; } waypoint; };
static struct hud_globals_definition the_hud_globals = { { { 8 } } };
static struct hud_globals_definition *hud_globals = &the_hud_globals;
struct player_datum { short local_player_index; };
static struct player_datum players[4] = { { 0 }, { 1 }, { NONE }, { NONE } };
static struct player_datum *player_get(long index) { return &players[index]; }
@ENUMS@
@STRUCTURES@
static struct hud_nav_point_player_datum retail[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
static struct hud_nav_point_player_datum *nav_point_data = retail;
@GLOBALS@
static struct hud_nav_point_player_datum *get_nav_point_datum(short local_player_index)
{ return &nav_point_data[local_player_index]; }
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static int shown(short local_player_index)
{
	short slot;
	int count = 0;
	struct hud_nav_point_datum *nav_point;

	for (slot = 0; (nav_point = hud_nav_point_slot(local_player_index, slot)) != NULL; slot++)
		count += nav_point->type != NONE;
	return count;
}
static void new_map(void)
{
	memset(retail, NONE, sizeof(retail));
	hud_nav_point_extras_place();
	hud_nav_point_extras_clear();
}
static void flags(long player, int count)
{
	int index;
	for (index = 0; index < count; index++)
		hud_activate_nav_point(1, player, _hud_nav_point_type_flag, index, 0.0f);
}
int main(int argc, char **argv)
{
	char const *name = argv[1];
	static unsigned char saved[sizeof(tail)];
	static struct hud_nav_point_player_datum saved_retail[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

	(void)argc;
	memset(tail, 0xA5, sizeof(tail));
	new_map();
	if (!strcmp(name, "four"))
	{
		/* no more than 4: the Xbox's slots, the Xbox's order (the last empty),
		and nothing in the tail */
		flags(0, 4);
		CHECK(shown(0) == 4);
		CHECK(retail[0].nav_points[3].reference_index == 0 && retail[0].nav_points[0].reference_index == 3);
		CHECK(nav_point_extras->nav_points[0][0].type == NONE);
		CHECK(!errors);
	}
	else if (!strcmp(name, "sixty-four"))
	{
		flags(0, 20);
		CHECK(shown(0) == 20 && shown(1) == 0);
		CHECK(nav_point_extras == (void *)(tail + GAME_STATE_TAIL_NAV_POINTS_OFFSET));
		flags(1, 64);
		CHECK(shown(1) == 64 && !errors);
		/* a 65th: as the Xbox's 5th, refused */
		hud_activate_nav_point(1, 1, _hud_nav_point_type_object, 7, 0.0f);
		CHECK(shown(1) == 64 && errors == 1);
		/* the same flag again: changed in place */
		hud_activate_nav_point(2, 1, _hud_nav_point_type_flag, 40, 0.5f);
		CHECK(shown(1) == 64);
		/* taken off, past the 4 too */
		hud_deactivate_nav_point(1, _hud_nav_point_type_flag, 40);
		hud_deactivate_nav_point(1, _hud_nav_point_type_flag, 2);
		CHECK(shown(1) == 62);
	}
	else if (!strcmp(name, "revert"))
	{
		/* saved, changed, the save put back: kept as saved */
		flags(0, 10);
		hud_nav_points_game_state_saving();
		memcpy(saved, tail, sizeof(tail));
		memcpy(saved_retail, retail, sizeof(retail));
		now = 400;
		flags(0, 30);
		CHECK(shown(0) == 30);
		memcpy(tail, saved, sizeof(tail));
		memcpy(retail, saved_retail, sizeof(retail));
		now = 100;
		hud_nav_points_game_state_loaded();
		CHECK(shown(0) == 10 && !errors);
	}
	else if (!strcmp(name, "old-save"))
	{
		/* an older build's saved game: the 4 as saved, the rest empty */
		flags(0, 10);
		memset(tail, 0, sizeof(tail));
		hud_nav_points_game_state_loaded();
		CHECK(shown(0) == 4 && errors == 1);
		CHECK(nav_point_extras->magic == HUD_NAV_POINT_EXTRAS_MAGIC);
	}
	else if (!strcmp(name, "stale"))
	{
		/* a tail this build stamped, carried by an older build into a later
		save of its own: another time, so the rest start empty */
		flags(0, 10);
		hud_nav_points_game_state_saving();
		now = 900;
		hud_nav_points_game_state_loaded();
		CHECK(shown(0) == 4);
		/* or the 4 changed since the stamp */
		new_map();
		now = 100;
		flags(0, 10);
		hud_nav_points_game_state_saving();
		hud_deactivate_nav_point(0, _hud_nav_point_type_flag, 1);
		hud_nav_points_game_state_loaded();
		CHECK(shown(0) == 3);
	}
	else if (!strcmp(name, "checked"))
	{
		/* a stamped one's references are checked as they load */
		flags(0, 6);
		nav_point_extras->nav_points[0][0].reference_index = 500;
		hud_nav_points_game_state_saving();
		hud_nav_points_game_state_loaded();
		CHECK(shown(0) == 5);
	}
	else if (!strcmp(name, "no-room"))
	{
		/* no room in the tail: this file's own, emptied at every load */
		tail_capacity = GAME_STATE_TAIL_NAV_POINTS_OFFSET + 100;
		new_map();
		CHECK(nav_point_extras == &nav_point_extras_own && errors == 1);
		flags(0, 10);
		CHECK(shown(0) == 10);
		hud_nav_points_game_state_saving();
		hud_nav_points_game_state_loaded();
		CHECK(shown(0) == 4);
	}
	else
	{
		return 2;
	}
	printf("ok\n");
	return 0;
}
"""


def generated(fault=None):
    enums = (between(HUD, "enum\n{\n\tMAXIMUM_NUMBER_OF_NAV_POINTS = 4\n};", "};") + "\n" +
             between(HUD, "enum\n{\n\t_hud_nav_point_type_flag,", "};"))
    structures = (between(HUD, "struct hud_nav_point_datum\n{", "};") + "\n" +
                  between(HUD, "struct hud_nav_point_player_datum\n{", "};") + "\n" +
                  between(HUD, "#ifndef HALO_XBOX_CONSOLE\n#define HUD_NAV_POINT_EXTRA_SLOTS 60",
                          "GAME_STATE_TAIL_HEAD_BYTES ? 1 : -1];\n#endif"))
    globals_ = between(HUD, "#if HUD_NAV_POINT_EXTRA_SLOTS\n/* port: the slots past", "#endif")
    functions = between(HUD, "static struct hud_nav_point_datum *hud_nav_point_slot(",
                        "nav_point_extras = place ? place : &nav_point_extras_own;\n\t}\n}\n#endif")
    code = "\n".join([functions] + [function(HUD, name) for name in (
        "hud_activate_nav_point", "hud_deactivate_nav_point", "hud_nav_points_game_state_saving",
        "hud_nav_points_game_state_loaded")])
    if fault:
        assert fault[0] in code, fault[0]
        code = code.replace(fault[0], fault[1])
    tail = TAIL[TAIL.index("enum\n{"):TAIL.index("#endif /* __GAME_STATE_TAIL_H */")]
    return (HARNESS.replace("@TAIL@", tail).replace("@ENUMS@", enums).replace("@STRUCTURES@", structures)
            .replace("@GLOBALS@", globals_).replace("@FUNCTIONS@", code))


def run(tmp_path, case, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "hud_nav_points.c"
    source.write_text(generated(fault), encoding="utf-8")
    binary = tmp_path / "hud_nav_points"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-Wno-unused-variable",
                    str(source), "-o", str(binary)], check=True)
    return subprocess.run([str(binary), case], capture_output=True, text=True)


@pytest.mark.parametrize("case", ["four", "sixty-four", "revert", "old-save", "stale", "checked", "no-room"])
def test_nav_points(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (an empty slot past the 4 taken before the Xbox's own)
    ("four", ("(index<MAXIMUM_NUMBER_OF_NAV_POINTS || empty_index==NONE)", "(empty_index==NONE)")),
    # (no stamp check: a stale tail's taken)
    ("stale", ("nav_point_extras->saved_time != (game_time_initialized() ? game_time_get() : NONE) ||", "")),
    # (no magic check: an older build's tail taken as nav points)
    ("old-save", ("if (nav_point_extras->magic != HUD_NAV_POINT_EXTRAS_MAGIC ||", "if (0) if (")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout


def test_the_xbox_allocation_is_unchanged():
    initialize = function(HUD, "hud_initialize_nav_points")
    assert 'game_state_malloc("hud nav points", NULL, 0xC0)' in initialize
    assert "MAXIMUM_NUMBER_OF_NAV_POINTS = 4" in HUD
    # (the console keeps the Xbox's 4)
    assert "#ifndef HALO_XBOX_CONSOLE\n#define HUD_NAV_POINT_EXTRA_SLOTS 60\n#else\n#define HUD_NAV_POINT_EXTRA_SLOTS 0" in HUD


def test_the_tail_is_shared_without_overlap():
    offsets = dict(re.findall(r"(GAME_STATE_TAIL_\w+) = (\d+)", TAIL))
    nav = int(offsets["GAME_STATE_TAIL_NAV_POINTS_OFFSET"])
    head = int(offsets["GAME_STATE_TAIL_HEAD_BYTES"])
    runtime = int(re.search(r"OPENSAUCE_GAME_STATE_RUNTIME_OFFSET = (\d+)", OPENSAUCE).group(1))
    count = int(re.search(r"OPENSAUCE_RUNTIME_VALUE_COUNT = (\d+)", OPENSAUCE_SCRIPTS).group(1))
    # (OpenSauce's runtime values: a mark, 64 integers and 64 vectors)
    assert runtime + 4 + count * 4 + count * 12 <= nav
    # (60 slots of 12 bytes for 4 local players, and 16 bytes of header)
    assert nav + 16 + 4 * 60 * 12 <= head
    # (the compilers check them too)
    assert "opensauce_runtime_values_below_nav_points" in OPENSAUCE_SCRIPTS
    assert "hud_nav_point_extras_fit" in HUD
    # (MCC's data from the end stays above the head)
    assert MCC.count("GAME_STATE_TAIL_HEAD_BYTES") == 2
    # (a core save stamps as a checkpoint does, and a load checks)
    assert "hud_nav_points_game_state_saving," in GAME_STATE
    assert "hud_nav_points_game_state_loaded\n};" in GAME_STATE
    core = function(GAME_STATE, "game_state_save_core")
    assert "game_state_call_before_save_procs();" in core
