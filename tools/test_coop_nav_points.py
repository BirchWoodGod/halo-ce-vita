"""The co-op host resends its nav points every two seconds, and sent one on a
dead or deleted object too, so a marker a script left on a dead enemy flashed
up again on every client at each resend. A nav point on a dead object is now
skipped, as a player's HUD drops it, but kept: the list is outside the
checkpoint, and a revert brings the enemy and its marker back. A full list
lets a new nav point take a dead one's place.

host_nav_point_object_dead, network_coop_note_nav_point and
host_send_hud_state are taken from port/linux/game/network_coop.c and
compiled with stand-ins for the objects and the events sent.

Based on work by Guven (OpenCE #689), relicensed GPL-3.0 under the 12-05
grant."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
COOP = (ROOT / "port" / "linux" / "game" / "network_coop.c").read_text(encoding="utf-8")
COOP_H = (ROOT / "port" / "linux" / "game" / "network_coop.h").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def enum_with(source, member):
    position = source.index(member)
    start = source.rindex("\nenum", 0, position) + 1
    return source[start:source.index("};", position) + 2]


def hud_state():
    match = re.search(r"^static struct\n\{\n\tshort objective;.*?^\} host_hud_state;\n", COOP, re.M | re.S)
    assert match, "host_hud_state"
    return match.group(0)


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int boolean;
typedef float real;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
enum { _object_dead_bit = 3, _coop_event_hud = 1, _coop_event_nav_point = 2, _coop_hud_objective = 0 };
@ENUMS@
@STATE@
enum { OBJECTS = 40, SENT = 64 };
struct object_datum { struct { unsigned short damage_flags; } object; };
static struct object_datum objects[OBJECTS];
static boolean exists[OBJECTS];
static struct object_datum *object_try_and_get(long index)
{
	return index >= 0 && index < OBJECTS && exists[index] ? &objects[index] : NULL;
}
struct distributed_coop_event { long type, value; };
static struct distributed_coop_event *event_new(long type)
{
	static struct distributed_coop_event event;
	(void)type;
	return &event;
}
static struct { boolean joined, refresh; } host_resend;
static boolean coop_host(void) { return TRUE; }
static long sent_markers[SENT];
static int sent_count;
static void send_nav_point(short kind, short nav_index, long target, long marker, real vertical_offset)
{
	(void)kind; (void)nav_index; (void)target; (void)vertical_offset;
	if (sent_count < SENT)
		sent_markers[sent_count++] = marker;
}
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static void add(short kind, long marker) { sent_count = 0; network_coop_note_nav_point(kind, 1, 0, marker, 0.f); }
static boolean sent(long marker)
{
	int index;

	for (index = 0; index < sent_count; index++)
		if (sent_markers[index] == marker)
			return TRUE;
	return FALSE;
}
static boolean kept(long marker)
{
	short index;

	for (index = 0; index < host_hud_state.nav_point_count; index++)
		if (host_hud_state.nav_points[index].marker == marker)
			return TRUE;
	return FALSE;
}
/* the resend every two seconds */
static void resend(void) { sent_count = 0; host_send_hud_state(); }
int main(int argc, char **argv)
{
	char const *name = argv[1];
	long index;

	host_hud_state.objective = NONE;
	host_resend.refresh = TRUE;
	for (index = 0; index < OBJECTS; index++)
		exists[index] = TRUE;
	objects[2].object.damage_flags = FLAG(_object_dead_bit);
	exists[3] = FALSE;
	if (!strcmp(name, "alive"))
	{
		add(_coop_nav_point_team_object, 1);
		resend();
		CHECK(sent_count == 1 && sent(1) && kept(1));
	}
	else if (!strcmp(name, "dead"))
	{
		/* an enemy a script marked, killed since: not sent again */
		add(_coop_nav_point_team_object, 2);
		resend();
		CHECK(!sent_count);
	}
	else if (!strcmp(name, "gone"))
	{
		add(_coop_nav_point_unit_object, 3);
		resend();
		CHECK(!sent_count);
	}
	else if (!strcmp(name, "flag"))
	{
		/* a flag's marker is a cutscene flag's index, no object */
		add(_coop_nav_point_team_flag, 3);
		add(_coop_nav_point_unit_flag, 2);
		resend();
		CHECK(sent_count == 2);
	}
	else if (!strcmp(name, "mixed"))
	{
		add(_coop_nav_point_team_object, 2);
		add(_coop_nav_point_team_object, 3);
		add(_coop_nav_point_team_object, 1);
		add(_coop_nav_point_unit_object, 2);
		add(_coop_nav_point_team_flag, 5);
		resend();
		CHECK(sent_count == 2 && sent(1) && sent(5));
	}
	else if (!strcmp(name, "revert"))
	{
		/* marked alive at a checkpoint, killed, then the checkpoint reverted:
		the enemy is back, and so is its marker, for a late joiner too */
		objects[2].object.damage_flags = 0;
		add(_coop_nav_point_team_object, 2);
		resend();
		CHECK(sent(2));
		objects[2].object.damage_flags = FLAG(_object_dead_bit);
		resend();
		CHECK(!sent_count);
		objects[2].object.damage_flags = 0;
		resend();
		CHECK(sent(2));
		host_resend.joined = TRUE;
		resend();
		CHECK(sent(2));
	}
	else if (!strcmp(name, "full"))
	{
		/* sixteen, one of them on a dead enemy: a new one takes that place */
		for (index = 0; index < MAXIMUM_NAV_POINTS; index++)
			add(_coop_nav_point_team_object, 10 + index);
		objects[12].object.damage_flags = FLAG(_object_dead_bit);
		add(_coop_nav_point_team_object, 30);
		CHECK(host_hud_state.nav_point_count == MAXIMUM_NAV_POINTS);
		CHECK(kept(30) && !kept(12));
		/* all sixteen living: a seventeenth is not kept, as before */
		objects[12].object.damage_flags = 0;
		add(_coop_nav_point_team_object, 12);
		CHECK(!kept(12));
	}
	else if (!strcmp(name, "no-refresh"))
	{
		host_resend.refresh = FALSE;
		add(_coop_nav_point_team_object, 1);
		resend();
		CHECK(!sent_count);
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
    code = "\n".join(function(COOP, name) for name in
                     ("host_nav_point_object_dead", "network_coop_note_nav_point", "host_send_hud_state"))
    if fault:
        assert fault[0] in code, fault[0]
        code = code.replace(fault[0], fault[1])
    enums = enum_with(COOP_H, "_coop_nav_point_team_flag,") + "\n" + enum_with(COOP, "\tMAXIMUM_NAV_POINTS =")
    return HARNESS.replace("@ENUMS@", enums).replace("@STATE@", hud_state()).replace("@FUNCTIONS@", code)


def run(tmp_path, case, fault=None):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "nav_points.c"
    source.write_text(generated(fault), encoding="utf-8")
    binary = tmp_path / "nav_points"
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(source), "-o", str(binary)],
                   check=True)
    return subprocess.run([str(binary), case], capture_output=True, text=True)


@pytest.mark.parametrize("case", ["alive", "dead", "gone", "flag", "mixed", "revert", "full", "no-refresh"])
def test_nav_points(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (a dead object's nav point sent again)
    ("dead", (" || TEST_FLAG(object->object.damage_flags, _object_dead_bit)", "")),
    # (forgotten instead of kept: a revert's enemy back without its marker)
    ("revert", ("\t\tif (host_nav_point_object_dead(index))\n\t\t\tcontinue;",
                "\t\tif (host_nav_point_object_dead(index))\n\t\t{\n"
                "\t\t\thost_hud_state.nav_points[index--] = host_hud_state.nav_points[--host_hud_state.nav_point_count];\n"
                "\t\t\tcontinue;\n\t\t}")),
    # (a full list that never makes way)
    ("full", ("index < host_hud_state.nav_point_count && !host_nav_point_object_dead(index)",
              "index < host_hud_state.nav_point_count")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout
