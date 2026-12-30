"""The co-op host's nav points: what it keeps of the scripts' nav points and
resends, so a client that joined late, or missed an event, shows what the
host's players do.

The host resends them every two seconds. It sent one on a dead or deleted
object too, so a marker a script left on a dead enemy flashed up again on
every client at each resend: a nav point on a dead object is skipped, as a
player's HUD drops it, but kept (the list is outside the checkpoint, and a
revert brings the enemy and its marker back), and a full list lets a new nav
point take a dead one's place (based on work by Guven, OpenCE #689,
relicensed GPL-3.0 under the 12-05 grant).

With up to 64 nav points a player (hud_nav_points.c), the host keeps one
team list until a script names a single unit, which then has a list of its
own made from its team's; the last change to a flag or object wins, a
removal too; a unit dead or gone gives its list up, so a new unit starts with
the team's; a refresh sends at most 8 a tick, a team's nav point with its
units' differences together, and finishes before the next starts (inspired
by OpenCE #979 by bnunu and #981 by chester).

The host's functions are taken from port/linux/game/network_coop.c and
compiled with stand-ins for the objects, the players and the events sent."""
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
    match = re.search(r"^struct host_nav_point\n\{.*?^\} host_hud_state;\n", COOP, re.M | re.S)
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
enum { OBJECTS = 200, SENT = 512 };
struct object_datum { struct { unsigned short damage_flags; } object; };
static struct object_datum objects[OBJECTS];
static boolean exists[OBJECTS];
static struct object_datum *object_try_and_get(long index)
{
	return index >= 0 && index < OBJECTS && exists[index] ? &objects[index] : NULL;
}
/* units 100 to 109 are players' (player = unit - 100, all on team 0) */
struct player_datum { short team_index; };
static struct player_datum players[10];
static long player_index_from_unit_index(long unit_index)
{
	return unit_index >= 100 && unit_index < 110 && exists[unit_index] ? unit_index - 100 : NONE;
}
static struct player_datum *player_get(long index) { return &players[index]; }
struct distributed_coop_event { long type, value; };
static struct distributed_coop_event *event_new(long type)
{
	static struct distributed_coop_event event;
	(void)type;
	return &event;
}
static struct { boolean joined, refresh; } host_resend;
static boolean coop_host(void) { return TRUE; }
static struct { short kind, nav_index; long target, marker; } sent_list[SENT];
static int sent_count;
static void send_nav_point(short kind, short nav_index, long target, long marker, real vertical_offset)
{
	(void)vertical_offset;
	if (sent_count < SENT)
	{
		sent_list[sent_count].kind = kind;
		sent_list[sent_count].nav_index = nav_index;
		sent_list[sent_count].target = target;
		sent_list[sent_count].marker = marker;
		sent_count++;
	}
}
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static void note(short kind, short nav_index, long target, long marker)
{
	network_coop_note_nav_point(kind, nav_index, target, marker, 0.f);
}
static void add(short kind, long marker) { sent_count = 0; note(kind, 1, 0, marker); }
/* (kind NONE: any) */
static boolean sent_one(short kind, short nav_index, long target, long marker)
{
	int index;

	for (index = 0; index < sent_count; index++)
	{
		if ((kind == NONE || sent_list[index].kind == kind) && sent_list[index].marker == marker &&
			(target == NONE || sent_list[index].target == target) &&
			(nav_index == -2 || sent_list[index].nav_index == nav_index))
		{
			return TRUE;
		}
	}
	return FALSE;
}
static boolean sent(long marker) { return sent_one(NONE, -2, NONE, marker); }
static boolean kept(long marker)
{
	return host_nav_point_find(&host_hud_state.team, FALSE, marker, NONE) != NONE ||
		host_nav_point_find(&host_hud_state.team, TRUE, marker, NONE) != NONE;
}
static boolean unit_has(long unit_index, boolean flag, long marker)
{
	short unit;

	for (unit = 0; unit < host_hud_state.unit_count; unit++)
	{
		if (host_hud_state.units[unit].unit_index == unit_index)
			return host_nav_point_find(&host_hud_state.units[unit].list, flag, marker, NONE) != NONE;
	}
	return FALSE;
}
/* one tick's sends */
static void tick(void) { sent_count = 0; host_send_hud_state(); host_resend.refresh = FALSE; host_resend.joined = FALSE; }
/* the resend every two seconds, ticked through to its end (its sends add up) */
static void resend(void)
{
	int ticks = 0;

	host_resend.refresh = TRUE;
	do
	{
		host_send_hud_state();
		host_resend.refresh = FALSE;
		host_resend.joined = FALSE;
		ticks++;
	} while (host_hud_state.refreshing && ticks < 100);
}
int main(int argc, char **argv)
{
	char const *name = argv[1];
	long index;

	host_hud_state.objective = NONE;
	for (index = 0; index < OBJECTS; index++)
		exists[index] = TRUE;
	objects[2].object.damage_flags = FLAG(_object_dead_bit);
	exists[3] = FALSE;
	(void)argc;
	if (!strcmp(name, "alive"))
	{
		add(_coop_nav_point_team_object, 1);
		sent_count = 0;
		resend();
		CHECK(sent_count == 1 && sent(1) && kept(1));
	}
	else if (!strcmp(name, "dead"))
	{
		/* an enemy a script marked, killed since: not sent again */
		add(_coop_nav_point_team_object, 2);
		sent_count = 0;
		resend();
		CHECK(!sent_count);
	}
	else if (!strcmp(name, "gone"))
	{
		add(_coop_nav_point_team_object, 3);
		sent_count = 0;
		resend();
		CHECK(!sent_count);
	}
	else if (!strcmp(name, "flag"))
	{
		/* a flag's marker is a cutscene flag's index, no object */
		add(_coop_nav_point_team_flag, 3);
		add(_coop_nav_point_team_flag, 2);
		sent_count = 0;
		resend();
		CHECK(sent_count == 2);
	}
	else if (!strcmp(name, "mixed"))
	{
		add(_coop_nav_point_team_object, 2);
		add(_coop_nav_point_team_object, 3);
		add(_coop_nav_point_team_object, 1);
		add(_coop_nav_point_team_flag, 5);
		sent_count = 0;
		resend();
		CHECK(sent_count == 2 && sent(1) && sent(5));
	}
	else if (!strcmp(name, "revert"))
	{
		/* marked alive at a checkpoint, killed, then the checkpoint reverted:
		the enemy is back, and so is its marker, for a late joiner too */
		objects[2].object.damage_flags = 0;
		add(_coop_nav_point_team_object, 2);
		sent_count = 0;
		resend();
		CHECK(sent(2));
		objects[2].object.damage_flags = FLAG(_object_dead_bit);
		sent_count = 0;
		resend();
		CHECK(!sent_count);
		objects[2].object.damage_flags = 0;
		sent_count = 0;
		resend();
		CHECK(sent(2));
		host_resend.joined = TRUE;
		sent_count = 0;
		resend();
		CHECK(sent(2));
	}
	else if (!strcmp(name, "full"))
	{
		/* a full list, one of them on a dead enemy: a new one takes that place */
		for (index = 0; index < MAXIMUM_NAV_POINTS; index++)
			add(_coop_nav_point_team_object, 10 + index);
		objects[12].object.damage_flags = FLAG(_object_dead_bit);
		add(_coop_nav_point_team_object, 190);
		CHECK(host_hud_state.team.count == MAXIMUM_NAV_POINTS);
		CHECK(kept(190) && !kept(12));
		/* all living: one more is not kept, as before */
		objects[12].object.damage_flags = 0;
		add(_coop_nav_point_team_object, 12);
		CHECK(!kept(12));
	}
	else if (!strcmp(name, "no-refresh"))
	{
		add(_coop_nav_point_team_object, 1);
		tick();
		CHECK(!sent_count);
	}
	else if (!strcmp(name, "sixty-four"))
	{
		/* a script's 64 nav points, all kept and all resent */
		for (index = 0; index < 64; index++)
			add(_coop_nav_point_team_flag, index);
		CHECK(host_hud_state.team.count == 64);
		sent_count = 0;
		resend();
		CHECK(sent_count == 64);
	}
	else if (!strcmp(name, "paced"))
	{
		/* at most 8 a tick, and a refresh finished before the next starts */
		int ticks = 0, total = 0;

		for (index = 0; index < 20; index++)
			add(_coop_nav_point_team_flag, index);
		host_resend.refresh = TRUE;
		tick();
		CHECK(sent_count == 8 && sent(0) && sent(7) && !sent(8));
		/* (asked for again while this one goes: after it) */
		host_resend.refresh = TRUE;
		tick();
		CHECK(sent_count == 8 && sent(8) && sent(15) && !sent(0));
		tick();
		CHECK(sent_count == 4 && sent(16) && sent(19) && !sent(0));
		CHECK(host_hud_state.refreshing);
		while (host_hud_state.refreshing && ticks < 10)
		{
			tick();
			total += sent_count;
			CHECK(sent_count <= 8);
			ticks++;
		}
		CHECK(total == 20 && ticks == 3);
		tick();
		CHECK(!sent_count);
	}
	else if (!strcmp(name, "unit"))
	{
		/* a script names one unit: it starts with the team's list */
		note(_coop_nav_point_team_flag, 1, 0, 5);
		note(_coop_nav_point_team_flag, 1, 0, 6);
		note(_coop_nav_point_unit_flag, 2, 101, 7);
		CHECK(host_hud_state.unit_count == 1);
		CHECK(unit_has(101, TRUE, 5) && unit_has(101, TRUE, 6) && unit_has(101, TRUE, 7));
		CHECK(!kept(7));
		/* taken off the unit alone: the team keeps it */
		note(_coop_nav_point_unit_flag, NONE, 101, 5);
		CHECK(!unit_has(101, TRUE, 5) && kept(5));
		/* a refresh: the team's, its removal for the unit with it, the unit's own */
		sent_count = 0;
		resend();
		CHECK(sent_one(_coop_nav_point_team_flag, 1, 0, 5) && sent_one(_coop_nav_point_unit_flag, NONE, 101, 5));
		CHECK(sent_one(_coop_nav_point_team_flag, 1, 0, 6) && !sent_one(_coop_nav_point_unit_flag, -2, 101, 6));
		CHECK(sent_one(_coop_nav_point_unit_flag, 2, 101, 7));
		CHECK(sent_count == 4);
		/* (the removal right after the team's: the same tick, one group) */
		for (index = 0; index < sent_count; index++)
			if (sent_list[index].kind == _coop_nav_point_team_flag && sent_list[index].marker == 5)
				break;
		CHECK(sent_list[index + 1].kind == _coop_nav_point_unit_flag && sent_list[index + 1].marker == 5);
	}
	else if (!strcmp(name, "last-wins"))
	{
		/* the team's later change is every unit's, a removal too */
		note(_coop_nav_point_team_flag, 1, 0, 5);
		note(_coop_nav_point_unit_flag, NONE, 101, 5);
		CHECK(!unit_has(101, TRUE, 5));
		note(_coop_nav_point_team_flag, 3, 0, 5);
		CHECK(unit_has(101, TRUE, 5));
		note(_coop_nav_point_unit_object, 2, 101, 40);
		note(_coop_nav_point_team_object, NONE, 0, 40);
		CHECK(!unit_has(101, FALSE, 40));
		/* and the unit's later change is the unit's */
		note(_coop_nav_point_unit_flag, 4, 101, 5);
		sent_count = 0;
		resend();
		CHECK(sent_one(_coop_nav_point_team_flag, 3, 0, 5) && sent_one(_coop_nav_point_unit_flag, 4, 101, 5));
		CHECK(!sent(40));
	}
	else if (!strcmp(name, "new-unit"))
	{
		/* a player's body dies: its list goes, the next starts with the team's */
		note(_coop_nav_point_team_flag, 1, 0, 5);
		note(_coop_nav_point_unit_flag, NONE, 101, 5);
		CHECK(host_hud_state.unit_count == 1);
		exists[101] = FALSE;
		sent_count = 0;
		resend();
		CHECK(host_hud_state.unit_count == 0);
		CHECK(sent_count == 1 && sent_one(_coop_nav_point_team_flag, 1, 0, 5));
		exists[101] = TRUE;
		note(_coop_nav_point_unit_flag, 2, 101, 8);
		CHECK(unit_has(101, TRUE, 5) && unit_has(101, TRUE, 8));
	}
	else if (!strcmp(name, "not-a-player"))
	{
		/* a unit no player has: sent, not kept */
		sent_count = 0;
		note(_coop_nav_point_unit_flag, 2, 50, 8);
		CHECK(sent_count == 1 && host_hud_state.unit_count == 0);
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
                     ("host_nav_point_object_dead", "host_nav_point_find", "host_nav_point_set",
                      "host_nav_point_unit_gone", "host_nav_point_units_forget", "host_nav_point_unit",
                      "network_coop_note_nav_point", "host_send_unit_nav_point", "host_send_team_nav_point",
                      "host_send_hud_state"))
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


@pytest.mark.parametrize("case", ["alive", "dead", "gone", "flag", "mixed", "revert", "full", "no-refresh",
                                  "sixty-four", "paced", "unit", "last-wins", "new-unit", "not-a-player"])
def test_nav_points(tmp_path, case):
    result = run(tmp_path, case)
    assert result.returncode == 0, result.stdout


@pytest.mark.parametrize("case, fault", [
    # (a dead object's nav point sent again)
    ("dead", ("(nav_point->reference);\n\n\treturn !object || TEST_FLAG(object->object.damage_flags, _object_dead_bit);",
              "(nav_point->reference);\n\n\treturn !object;")),
    # (forgotten instead of kept: a revert's enemy back without its marker)
    ("revert", ("\tif (host_nav_point_object_dead(nav_point))\n\t\treturn 0;",
                "\tif (host_nav_point_object_dead(nav_point))\n\t{\n"
                "\t\thost_hud_state.team.nav_points[index] = host_hud_state.team.nav_points[--host_hud_state.team.count];\n"
                "\t\treturn 0;\n\t}")),
    # (a full list that never makes way)
    ("full", ("index < list->count && !host_nav_point_object_dead(&list->nav_points[index])",
              "index < list->count")),
    # (every nav point in one tick)
    ("paced", ("if (sent && sent + count > NAV_POINT_SENDS_PER_TICK)", "if (sent && count < 0)")),
    # (a refresh asked for while one goes starts over)
    ("paced", ("\t\tif (host_hud_state.refreshing)\n\t\t{\n\t\t\thost_hud_state.refresh_pending = TRUE;\n\t\t}\n\t\telse\n",
               "")),
    # (a team's change not the units')
    ("last-wins", ("\t\t\tif (host_hud_state.units[unit].team_index == nav_point.team_index)\n"
                   "\t\t\t\thost_nav_point_set(&host_hud_state.units[unit].list, &nav_point);\n",
                   "")),
    # (a unit's list not made from the team's)
    ("unit", ("\t\tif (host_hud_state.team.nav_points[index].team_index == team_index)\n"
              "\t\t\thost_nav_point_set(&host_hud_state.units[unit].list, &host_hud_state.team.nav_points[index]);\n",
              "")),
    # (a dead unit's list kept: the next body starts without the team's)
    ("new-unit", ("\t\tif (host_nav_point_unit_gone(unit))", "\t\tif (0)")),
])
def test_negative_control(tmp_path, case, fault):
    result = run(tmp_path, case, fault)
    assert result.returncode == 1, result.stdout
