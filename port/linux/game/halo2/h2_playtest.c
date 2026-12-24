/*
H2_PLAYTEST.C

(port, test only: not in a release build) Halo 2 mode's campaign play
harness, "@h2run play [seconds]" (main.c's auto-run harness, mode 3; its
events in the h2run log, h2_run.c). A mission played as a person plays it,
to find what stops a real player - the fast harness (@h2run fast) stands
the player in trigger volumes, kills the squads a script waits on, seats
him in vehicles and pulls BSP switches, so its wins say nothing of that.

The player here:
- WALKS with the pad's left stick along the routes Halo 2's own pathfinding
  mesh gives (h2_ai.c's sector search, the one its actors' foot routes
  take; its jump and hoist hints taken with the A button), else straight;
- walks to what the sleeping scripts wait for: the trigger volume a script
  tests him in (an encounter's before the mission thread's, the nearest
  first), the BSP switch volume toward a BSP a script waits for, an object
  or flag a script waits for him to be near, a device whose position a
  script waits on (pressing X at it), a device group's control (X), a
  vehicle a script wants him in (walks to its seat's entrance, presses X:
  the game's own boarding), an object a script waits to be destroyed (shot),
  the enemy squads a script waits to be few (walked toward);
- fights what he sees: faces and fires at the nearest enemy biped within
  40 units in line of sight, throws a grenade at 6..20 units every 8 s,
  meleés one within 2 units;
- presses the buttons a tutorial's player_action_test waits for, looks
  where a look test wants;
- skips a cinematic where the game lets a player skip (main.c, as before).
He never forces a script wait, never moves (no teleport), never seats,
kills or damages anything for him. HALO_H2_PLAY_DEATHLESS=1 gives him
cheat_deathless_player (off by default: he dies and the game reverts);
HALO_H2_PLAY_AMMO=0 takes away the infinite ammo he has by default (he picks
up nothing). HALO_H2_PLAY_NAV_ASSIST=1 (off): a trigger volume he made no
headway to for 25 s he is put in - counted apart as an assist; only a
numbered encounter's ("eN_..."), unless =2: any mission's (01b names its
threads by area - 1st_mission, atr2_mission - and the walker's mesh routes
do not reach every doorway there).

The log (h2run lines, kind "play"): goal, stuck (no headway for 25 s: where,
the goal, what a ray ahead meets and how high), stall (no beat for
HALO_H2_PLAY_STALL s, 60: every sleeping script's wait and the stand-in
functions it calls), fell, death, revert, bsp (from -> to, a flip-back
within 5 s marked), vehicle, device, census (every 30 s), and at the end a
summary: stalls, stuck, deaths, reverts, falls, distinct seams walked,
flip-backs, nav assists, boardings, presses.

HALO_H2_PLAY_DEVICES=1: the device census instead of play - every machine
and control of the level, those the scripts name, and each machine's
physical test: rays through its middle along its forward and side axes
(do they meet it), at its starting position, then moved to the other end
(device_set_desired_position) and again, then back.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/players.h"
#include "game/player_control.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "units/bipeds.h"
#include "devices/devices.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "physics/collisions.h"
#include "cutscene/cinematics.h"
#include "math/real_math.h"
#include "math/matrix_math.h"
#include "hs/hs.h"
#include "hs/hs_scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "ai/path.h"
#include "ai_nav.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(HALO_RELEASE)

void h2_run_log(char const *kind, char const *format, ...);
void platform_log(const char *format, ...);
void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);
struct player_control *player_control_get(short local_player_index);
long hs_runtime_waited_volumes(short *volumes, char const **scripts, long maximum);
long hs_runtime_waited_ai(long *ai, char const **scripts, long maximum);
long hs_runtime_waited_object_values(short *names, char *kinds, real *values, char const **scripts, long maximum);
long hs_runtime_waited_looks(long *targets, char *kinds, long maximum);
long hs_runtime_waits_for_text(char const *needle);
static boolean waits_text(char const *needle);
static void wait_texts_gather(void);
long hs_runtime_play_waits(void (*callback)(char const *script, char const *condition, char const *stand_ins, void *data), void *data);
long hs_runtime_play_device_calls(void (*callback)(char const *function, short name_index, void *data), void *data);
short h2_ai_play_living(long ai_index, real_point3d const *from, long *nearest_unit, real_point3d *at, char *squad_name, size_t name_size);
short h2_ai_play_route(real_point3d const *from, real_point3d const *to, real_point3d *out, short room, unsigned char *kinds);
long h2_ai_play_sector_at(real_point3d const *point, real *floor_z);
long h2_ai_play_sector(real_point3d const *point);
long object_index_from_name_index(short name_index);
extern unsigned long h2_run_beats;

enum
{
	GOAL_NONE = 0,
	GOAL_VOLUME,
	GOAL_SWITCH,      /* a BSP switch volume */
	GOAL_POINT,       /* an object or flag to be near */
	GOAL_DEVICE,      /* a device (X pressed) */
	GOAL_VEHICLE,
	GOAL_TARGET,      /* an object to destroy */
	GOAL_SQUAD,
	GOAL_ENEMY,
	GOAL_LEAVE,       /* out of a volume a script waits for him to leave */
	GOAL_ROUTE,       /* (HALO_H2_PLAY_ROUTE, a test) the route's next point */
	NUMBER_OF_GOALS
};

static char const *const goal_names[NUMBER_OF_GOALS] =
{
	"none", "trigger volume", "bsp switch volume", "place", "device", "vehicle", "target", "squad", "enemy", "out of a volume", "route point"
};

#define PAD_FIRE 1
#define PAD_GRENADE 2
#define PAD_JUMP 8
#define PAD_MELEE 16
#define PAD_ACTION 128

#define ROUTE_POINTS 48
#define GIVEN_UP 48
#define SEAMS 64

static struct
{
	boolean on;
	char level[48];
	long start, last_tick;
	long stall_seconds;
	/* goal */
	short goal_kind;
	long goal_index;
	long goal_since;
	real_point3d goal;
	char goal_text[128];
	/* route */
	real_point3d route[ROUTE_POINTS];
	unsigned char kinds[64];
	short route_count, route_index;
	long route_time;
	long routes, route_failures, route_none, route_logged_goal;
	long choose_time;
	long engine_routes, route_straight;
	real goal_reach;
	boolean goal_hold;        /* (a tutorial's prompt: he stays there, not given up) */
	long look_logged;
	long prompt_logged;
	/* (deaths back to one checkpoint: after 4, deathless from there - the walker cannot win that fight; counted) */
	long revert_tick, reverts_here;
	boolean deathless_on;
	/* (HALO_H2_PLAY_ROUTE="x y z; x y z; ..": a test of a way - placed at the first point, walked through the others) */
	real_point3d test_route[16];
	short test_route_count, test_route_index;
	boolean test_route_placed, test_route_done;
	long test_route_logged;
	long deathless_since;
	boolean died_since_revert;
	int encounter_in_play;
	int goal_encounter;
	boolean goal_mission;
	long squad_unseen_since;
	real_point3d last_stuck_at; /* (where the last "no headway" was, and how many in a row there) */
	int same_stuck;  /* (a squad goal reached and no enemy seen since: two Elites alternating share it) */     /* (the volume goal's waiting thread is the mission thread's: no area assist into it) */
	long goal_wait_age;       /* (a volume goal's wait's age when chosen: a nav assist only for a wait begun in the last 3 minutes, of a
	numbered encounter thread no later than the one in play - never the mission thread's: a8-07b was assisted into
	tv_e12_end, 07b's end volume, 6 minutes in, and "won") */
	/* (where he died: a walker that stands where he died again dies again - 01b's scripted grenades at the door) */
	real_point3d death_places[8];
	int death_place_count;
	long avoid_logged;
	real_point3d last_here;
	short death_goal_kind;
	long death_goal_index;
	char death_goal_text[128];
	/* headway */
	real best_distance;
	long headway_time;
	long at_goal_since;
	long stuck, gave_up, jumps, presses, grenades, melees, nav_assists, boardings;
	struct { short kind; long index; long until; } given_up[GIVEN_UP];
	int given_up_next;
	/* fight */
	long enemy, enemy_since, last_grenade, last_melee;
	long last_switch;        /* (the last Y for an empty weapon) */
	/* fighting as a player does: back off out of the enemy's sight while his shield is down, side-steps while
	firing, no walking into a fight on a low shield; his ground every half second for the last 16 s (where he backs off to) */
	boolean retreating;
	long retreat_since, retreats, retreat_logged, strafe_flip;
	real_point3d trail[32];
	int trail_count, trail_next;
	long trail_time;
	long enemy_given_up[32];
	int enemy_given_up_next;
	long shots_ticks;
	/* stalls */
	unsigned long beats;
	long beat_time;
	long held_logged;         /* (the held-step line, at most every 10 s) */
	long stalls;
	boolean stall_logged;
	long stall_relogged;
	/* deaths, reverts, falls */
	boolean dead;
	long deaths, reverts, falls;
	real_point3d ground;
	boolean ground_valid, fall_logged;
	/* BSPs */
	short bsp;
	long bsp_time;
	short seams_from[SEAMS], seams_to[SEAMS];
	int seam_count;
	long bsp_changes, flip_backs;
	short last_from;
	long last_change_time;
	/* census */
	long census_time;
	long vehicles_time;      /* (HALO_H2_PLAY_VEHICLES, the last vehicles line) */
	int drive_point;         /* (HALO_H2_PLAY_DRIVE_TO's next waypoint) */
	short dead_groups[16];   /* (device groups whose controls the game offers no action on) */
	int dead_group_count;
	boolean seated;
	long seated_vehicle;
	long last_exit;
	long vehicle_wait_since;
	/* devices pressed (by name index) */
	unsigned char device_said[1024];
	/* the tutorial's action buttons */
	long action_time;
	int action_turn;
	/* the device census */
	boolean census_done;
	/* deathless for a while only: the tick it goes off; mortal and deathless ticks counted apart; a fall
	of 10 units or out of the world while deathless ends the life (a forced revert, counted) */
	long deathless_left;      /* (ticks of play left) */
	long outside_ticks;       /* (ticks in a row his middle has been outside the BSP) */
	long mortal_ticks, deathless_ticks, forced_reverts;
	long life_start;          /* (the first tick he has control after the start or a revert: time to death) */
	boolean life_started;
	/* the first nav assist, deathless tick and fall: where "walked" ends */
	long first_assist, first_deathless, first_fall;
	/* steps refused at a drop */
	long drop_refusals, drop_logged;
	/* seated: headway and what is ahead; leaving by holding X */
	long exit_hold_until;
	long seated_since;
	long seated_stuck;
	/* the drive test */
	long drive_since;
	real_point3d drive_from;
	long drive_logged;
	boolean drive_done;
	/* doors met */
	long door_logged;
	boolean deathless_whole_run;
	boolean probe_done;
	long test_route_placed_at;
	real device_start_position;
	boolean device_moved_said;
	long last_forced_revert;
	short census_bsp;   /* the BSP the instance census last counted */
} hp;

static real play_distance2d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y;

	return sqrtf(dx * dx + dy * dy);
}

static long now_tick(void)
{
	return (long)game_time_get();
}

static long player_unit(void)
{
	long player_index = local_player_get_player_index(0);
	long unit;

	if (player_index == NONE)
		return NONE;
	unit = player_get(player_index)->unit_index;
	return unit != NONE && object_try_and_get(unit) ? unit : NONE;
}

static boolean object_alive(long object_index)
{
	struct object_datum *object = object_index != NONE ? object_try_and_get(object_index) : NULL;

	return object && !TEST_FLAG(object->object.damage_flags, _object_dead_bit);
}

static boolean given_up(short kind, long index)
{
	int k;

	for (k = 0; k < GIVEN_UP; k++)
		if (hp.given_up[k].kind == kind && hp.given_up[k].index == index && hp.given_up[k].until > now_tick())
			return TRUE;
	return FALSE;
}

static struct scenario_trigger_volume *volume_get(long index)
{
	struct scenario *scenario = global_scenario_get();

	if (!scenario || index < 0 || index >= scenario->trigger_volumes.count)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&scenario->trigger_volumes, index, struct scenario_trigger_volume);
}

/* whether a point is inside a volume and at least `margin` (at most a quarter of the volume's width) inside each
of its sides across: a volume goal is reached at its middle, not at its edge - 04a's walker stood 0.4 inside
vol_entering_facility in the automatic door's doorway, holding it open while the script waited for it to shut */
static boolean volume_inside_inset(long index, real_point3d const *point, real margin)
{
	struct scenario_trigger_volume *volume = volume_get(index);
	real_matrix4x3 matrix;
	real_point3d local;
	real mi, mj;

	if (!volume || !scenario_trigger_volume_test_point((short)index, point))
		return FALSE;
	/* (a volume on a node, 0xB7B7: inside is enough) */
	if (*(unsigned short const *)volume->unused == 0xB7B7)
		return TRUE;
	if (volume->type == _scenario_trigger_volume_type_axis_aligned)
	{
		mi = MIN(margin, (volume->bounds.x1 - volume->bounds.x0) / 4.0f);
		mj = MIN(margin, (volume->bounds.y1 - volume->bounds.y0) / 4.0f);
		return point->x >= volume->bounds.x0 + mi && point->x <= volume->bounds.x1 - mi && point->y >= volume->bounds.y0 + mj &&
			point->y <= volume->bounds.y1 - mj;
	}
	matrix4x3_from_point_and_vectors(&matrix, &volume->position, &volume->forward, &volume->up);
	matrix4x3_inverse_transform_point(&matrix, point, &local);
	mi = MIN(margin, volume->extents.i / 4.0f), mj = MIN(margin, volume->extents.j / 4.0f);
	return local.x >= mi && local.x <= volume->extents.i - mi && local.y >= mj && local.y <= volume->extents.j - mj;
}

/* a trigger volume's middle (its floor's middle, a little up: where a walker stands) */
static void volume_middle(long index, real_point3d *middle)
{
	struct scenario_trigger_volume *volume = volume_get(index);
	real_matrix4x3 matrix;
	real_point3d local;

	if (!volume)
		return;
	*middle = volume->position;
	if (*(unsigned short const *)volume->unused == 0xB7B7)
		return;
	local.x = volume->extents.i / 2.0f;
	local.y = volume->extents.j / 2.0f;
	local.z = MIN(volume->extents.k / 2.0f, 0.5f);
	matrix4x3_from_point_and_vectors(&matrix, &volume->position, &volume->forward, &volume->up);
	matrix4x3_transform_point(&matrix, &local, middle);
}

/* a volume's middle in the loaded BSP: its floor's middle (volume_middle) when that is in the BSP, else the
first of the points higher up its middle (a quarter, a half, three quarters of its height) that is - 05a's vol_lz_in_yard_01
and vol_lz_all have their floors under the ground, and the walker took them for "another BSP" and went for a switch
volume through the yard's Elites after every revert. Still none: the floor's middle (another BSP indeed).
HALO_H2_PLAY_NEGATED_OLD=1: the floor's middle, as before */
static void volume_middle_here(long index, real_point3d *middle)
{
	struct scenario_trigger_volume *volume = volume_get(index);
	int step;

	volume_middle(index, middle);
	if (!volume || HALO_ENV_ONCE("HALO_H2_PLAY_NEGATED_OLD") || scenario_leaf_index_from_point(middle) != NONE ||
		*(unsigned short const *)volume->unused == 0xB7B7)
	{
		return;
	}
	for (step = 1; step <= 3; step++)
	{
		real_matrix4x3 matrix;
		real_point3d local, at;

		local.x = volume->extents.i / 2.0f;
		local.y = volume->extents.j / 2.0f;
		local.z = volume->extents.k * (real)step / 4.0f;
		matrix4x3_from_point_and_vectors(&matrix, &volume->position, &volume->forward, &volume->up);
		matrix4x3_transform_point(&matrix, &local, &at);
		if (scenario_leaf_index_from_point(&at) != NONE)
		{
			*middle = at;
			return;
		}
	}
}

static char const *volume_name(long index)
{
	struct scenario_trigger_volume *volume = volume_get(index);

	return volume ? volume->name : "?";
}

static void goal_set(short kind, long index, real_point3d const *at, char const *text)
{
	if (hp.goal_kind == kind && hp.goal_index == index)
	{
		hp.goal = *at;
		return;
	}
	hp.goal_kind = kind;
	hp.goal_index = index;
	hp.goal = *at;
	hp.goal_since = now_tick();
	hp.route_count = hp.route_index = 0;
	hp.route_time = -100000;
	hp.best_distance = 1.0e9f;
	hp.headway_time = now_tick();
	hp.at_goal_since = NONE;
	hp.goal_reach = 0.0f;
	hp.goal_hold = FALSE;
	hp.goal_encounter = -1;
	hp.goal_mission = FALSE;
	hp.goal_wait_age = 0;
	hp.device_moved_said = FALSE;
	snprintf(hp.goal_text, sizeof(hp.goal_text), "%s", text);
	if (kind != GOAL_ENEMY)
		h2_run_log("play", "goal: %s at %.1f %.1f %.1f, %s", goal_names[kind], at->x, at->y, at->z, text);
}

/* (HALO_H2_PLAY_ROUTE_EXIT=1: the run ends with its route test) */
void h2_play_summary(char const *why);

static void route_test_end_maybe(void)
{
	if (getenv("HALO_H2_PLAY_ROUTE_EXIT") && atoi(getenv("HALO_H2_PLAY_ROUTE_EXIT")))
	{
		h2_play_summary("route test over");
		exit(EXIT_SUCCESS);
	}
}

static void give_up(char const *why)
{
	hp.given_up[hp.given_up_next % GIVEN_UP].kind = hp.goal_kind;
	hp.given_up[hp.given_up_next % GIVEN_UP].index = hp.goal_index;
	/* (for 2 minutes: the way may open - a door, a dropship, a switch -) */
	hp.given_up[hp.given_up_next % GIVEN_UP].until = now_tick() + 3600;
	hp.given_up_next++;
	hp.gave_up++;
	if (hp.goal_kind == GOAL_ROUTE)
	{
		hp.test_route_done = TRUE;
		h2_run_log("play", "route test: failed at point %d (%s)", (int)hp.test_route_index, why);
		route_test_end_maybe();
	}
	/* (what is around him: 8 ways at three heights, both faces, 2.5 units - the first thing met and how far) */
	{
		long unit = player_unit();
		int way, h;

		for (way = 0; way < 8 && unit != NONE; way++)
		{
			char line[400];
			int at = 0;
			real yaw = (real)way * 0.785398f;

			for (h = 0; h < 3; h++)
			{
				struct collision_result collision;
				real_point3d from;
				real_vector3d to = { 2.5f * cosf(yaw), 2.5f * sinf(yaw), 0.0f };

				object_get_origin(unit, &from);
				from.z += 0.15f + 0.6f * (real)h;
				if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) |
					FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_controls_bit) |
					FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit),
					&from, &to, unit, &collision))
					at += snprintf(line + at, sizeof(line) - (size_t)at, " h%.2f: %.2f %s%s;", from.z, collision.t * 2.5f,
						collision.type == _collision_result_object && object_try_and_get(collision.object_index) ?
						tag_get_name(object_get(collision.object_index)->definition_index) : "structure",
						collision.plane.n.k > 0.7f ? " (a floor)" : "");
				else
					at += snprintf(line + at, sizeof(line) - (size_t)at, " h%.2f: clear;", from.z);
			}
			h2_run_log("play", "around: yaw %d:%s", way * 45, line);
		}
	}
	h2_run_log("play", "stuck: gave up the %s goal for 2 minutes (%s; %s)", goal_names[hp.goal_kind], hp.goal_text, why);
	hp.goal_kind = GOAL_NONE;
}

/* the eye's line to a point clear of the structure */
static boolean sees(real_point3d const *eye, real_point3d const *point, long ignore)
{
	struct collision_result collision;
	real_vector3d to;

	vector_from_points3d(eye, point, &to);
	return !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), eye, &to, ignore,
		&collision);
}

static void face(real_point3d const *eye, real_point3d const *point)
{
	struct player_control *control = player_control_get(0);
	real dx = point->x - eye->x, dy = point->y - eye->y, dz = point->z - eye->z;
	real flat = sqrtf(dx * dx + dy * dy);
	real yaw = atan2f(dy, dx);

	if (!control || (flat < 0.001f && fabsf(dz) < 0.001f))
		return;
	control->desired_angles.yaw = yaw < 0.0f ? yaw + 2.0f * (real)_pi : yaw;
	control->desired_angles.pitch = atan2f(dz, MAX(flat, 0.05f));
	if (control->desired_angles.pitch > 1.4f)
		control->desired_angles.pitch = 1.4f;
	if (control->desired_angles.pitch < -1.4f)
		control->desired_angles.pitch = -1.4f;
}

/* the nearest living enemy biped he sees within 40 units (NONE) */
static long enemy_seen(long unit, real_point3d const *eye)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short team = object_get(unit)->object.owner_team_index;
	long best = NONE;
	real best_d = 40.0f * 40.0f;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real d;
		int k;

		if (iterator.index == unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			!game_team_is_enemy(team, object->object.owner_team_index))
			continue;
		d = distance_squared3d(&object->object.bounding_sphere_center, eye);
		if (d >= best_d)
			continue;
		for (k = 0; k < 32 && hp.enemy_given_up[k] != iterator.index; k++)
			;
		if (k < 32 || !sees(eye, &object->object.bounding_sphere_center, unit))
			continue;
		/* (and no machine, scenery or other object between - before, only the structure counted, and the walker
		fired at 01b's waiting wave through the shut bulkhead: its gunfire told the wave where he was.
		HALO_H2_PLAY_SEES_OLD set: as before) */
		if (!HALO_ENV_ONCE("HALO_H2_PLAY_SEES_OLD"))
		{
			struct collision_result hit;
			real_vector3d to;

			vector_from_points3d(eye, &object->object.bounding_sphere_center, &to);
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) |
				FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
				eye, &to, unit, &hit) && !(hit.type == _collision_result_object && object_get_ultimate_parent(hit.object_index) == iterator.index))
			{
				continue;
			}
		}
		best = iterator.index, best_d = d;
	}
	return best;
}

/* (walker combat) the kind of an enemy by its tag: 1 Grunt, 2 Jackal, 3 Elite, 0 other */
static int enemy_kind(long object_index)
{
	char const *name = object_try_and_get(object_index) ? tag_get_name(object_get(object_index)->definition_index) : "";

	return strstr(name, "grunt") ? 1 : strstr(name, "jackal") ? 2 : strstr(name, "elite") ? 3 : 0;
}

/* an Elite with its shield up: not to be charged in the open */
static boolean enemy_shielded_elite(long object_index)
{
	return enemy_kind(object_index) == 3 && object_get(object_index)->object.shield_vitality > 0.25f;
}

/* where to aim: a Grunt's or Jackal's head (its "head" marker, else the top of its sphere), else the body's middle */
static void enemy_aim_point(long object_index, real_point3d *at)
{
	struct object_datum *o = object_get(object_index);
	int kind = enemy_kind(object_index);

	*at = o->object.bounding_sphere_center;
	if (kind == 1 || kind == 2)
	{
		struct object_marker marker;

		if (object_get_marker_by_name(object_index, "head", &marker, 1) > 0 && marker.matrix.position.z > o->object.position.z + 0.2f)
			*at = marker.matrix.position;
		else
			at->z += o->object.bounding_sphere_radius * 0.5f;
	}
}

/* living enemies within `radius` of a point (a group for a grenade) */
static int enemies_near_point(long unit, real_point3d const *point, real radius)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short team = object_get(unit)->object.owner_team_index;
	int n = 0;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		if (iterator.index == unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			!game_team_is_enemy(team, object->object.owner_team_index))
			continue;
		if (distance_squared3d(&object->object.position, point) <= radius * radius)
			n++;
	}
	return n;
}

/* what a ray ahead of him meets, and how high it is (the stuck line) */
static void ahead_text(long unit, real_point3d const *here, real_point3d const *toward, char *out, size_t size)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_controls_bit) | FLAG(_collision_test_objects_vehicles_bit) |
		FLAG(_collision_test_objects_bipeds_bit) | FLAG(_collision_test_front_facing_surfaces_bit);
	struct collision_result collision;
	real_point3d from = *here;
	real_vector3d to;
	real length, height;
	size_t at;

	from.z += 0.5f;
	to.i = toward->x - here->x, to.j = toward->y - here->y, to.k = 0.0f;
	length = sqrtf(to.i * to.i + to.j * to.j);
	if (length < 0.01f)
	{
		snprintf(out, size, "nothing (at the goal's place, %.1f under or over it)", toward->z - here->z);
		return;
	}
	to.i *= 2.0f / length, to.j *= 2.0f / length;
	if (!collision_test_vector(flags, &from, &to, unit, &collision))
		snprintf(out, size, "nothing within 2 units ahead (a ledge, a step or no floor)");
	else if (collision.type == _collision_result_object && object_try_and_get(collision.object_index))
		snprintf(out, size, "the object %s at %.1f %.1f %.1f", tag_get_name(object_get(collision.object_index)->definition_index),
			collision.point.x, collision.point.y, collision.point.z);
	else
		snprintf(out, size, "the structure (surface %ld, material %d) at %.1f %.1f %.1f", collision.surface_index,
			(int)collision.material_index, collision.point.x, collision.point.y, collision.point.z);
	for (height = 0.2f; height <= 3.01f; height += 0.2f)
	{
		real_point3d up = *here;
		real_vector3d ahead = to;

		up.z += height;
		ahead.i *= 0.75f, ahead.j *= 0.75f;
		if (!collision_test_vector(flags & ~FLAG(_collision_test_objects_bipeds_bit), &up, &ahead, unit, &collision))
			break;
	}
	at = strlen(out);
	if (height <= 3.01f)
		snprintf(out + at, size - at, "; clear from %.1f over his feet", height);
	else
		snprintf(out + at, size - at, "; a wall over 3 units high");
	/* (and the floor: is there ground 2 units ahead) */
	{
		real_point3d past = *here;
		real_vector3d down = { 0.0f, 0.0f, -6.0f };

		past.x += to.i, past.y += to.j, past.z += 1.0f;
		at = strlen(out);
		if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &past, &down, unit,
			&collision))
			snprintf(out + at, size - at, "; no floor 2 units ahead within 5 down");
	}
}

/* whether he sits in a driver's seat */
static boolean unit_is_driver(long unit)
{
	struct object_datum *object = object_get(unit);
	struct unit_definition *definition;
	short seat = ((struct unit_datum *)object)->unit.parent_seat_index;

	if (object->object.parent_object_index == NONE || seat == NONE)
		return FALSE;
	definition = unit_definition_get(object_get(object->object.parent_object_index)->definition_index);
	if (seat < 0 || seat >= definition->unit.seats.count)
		return FALSE;
	return TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat)->flags, _unit_seat_driver_bit);
}

/* a vehicle's seat to walk to: the driver's when free, else the nearest free (the engine's entrance point) */
static boolean seat_entrance(long unit, long vehicle, real_point3d const *here, real_point3d *at)
{
	struct unit_definition *definition = unit_definition_get(object_get(vehicle)->definition_index);
	real best = 1.0e9f;
	short k, chosen = NONE;

	for (k = 0; k < definition->unit.seats.count; k++)
	{
		struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat);
		real_point3d entrance, position;
		real d;

		if (unit_seat_filled(vehicle, k) || !unit_get_seat_entrance_point(unit, vehicle, k, &entrance, &position, NULL))
			continue;
		d = sqrtf(distance_squared3d(&entrance, here)) - (TEST_FLAG(seat->flags, _unit_seat_driver_bit) ? 1000.0f : 0.0f);
		if (d < best)
			best = d, *at = entrance, chosen = k;
	}
	return chosen != NONE;
}

/* the nearest vehicle with a free seat within 60 units no enemy is in (NONE) */
static long vehicle_near(long unit, real_point3d const *here)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short team = object_get(unit)->object.owner_team_index;
	long best = NONE;
	real best_d = 60.0f * 60.0f;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real_point3d at;
		long child;
		boolean enemy = FALSE;
		real d;

		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || given_up(GOAL_VEHICLE, iterator.index))
			continue;
		for (child = object->object.first_child_object_index; child != NONE; child = object_get(child)->object.next_object_index)
			enemy = enemy || (object_get(child)->object.type == _object_type_biped && !TEST_FLAG(object_get(child)->object.damage_flags, _object_dead_bit) &&
				game_team_is_enemy(team, object_get(child)->object.owner_team_index));
		d = distance_squared3d(&object->object.position, here);
		if (enemy || d >= best_d || !seat_entrance(unit, iterator.index, here, &at))
			continue;
		best = iterator.index, best_d = d;
	}
	return best;
}

static boolean script_is_housekeeping(char const *script)
{
	return !script || strstr(script, "kill") || strstr(script, "breadcrumb") || strstr(script, "music") || strstr(script, "flavor") ||
		strstr(script, "reminder") || strstr(script, "plummet") || strstr(script, "no_save") || strstr(script, "save") ||
		strstr(script, "_toggle") || strstr(script, "_looper") || !strcmp(script, "lights");
}

/* the BSP switch volume from here nearest a point in another BSP (NONE) */
static long switch_volume_toward(real_point3d const *point, short wanted)
{
	struct scenario *scenario = global_scenario_get();
	struct switch_volume { short trigger_volume_index, source, destination, flag; };
	short n;
	long best = NONE;
	real best_d = 1.0e12f;

	for (n = 0; n < scenario->bsp_switch_trigger_volumes.count; n++)
	{
		struct switch_volume *v = TAG_BLOCK_GET_ELEMENT(&scenario->bsp_switch_trigger_volumes, n, struct switch_volume);
		real_point3d middle;
		real d;

		if (v->source != global_structure_bsp_index_get() || (wanted != NONE && v->destination != wanted) ||
			given_up(GOAL_SWITCH, v->trigger_volume_index))
			continue;
		volume_middle(v->trigger_volume_index, &middle);
		d = point ? distance_squared3d(&middle, point) : 0.0f;
		if (d < best_d)
			best_d = d, best = v->trigger_volume_index;
	}
	return best;
}

/* whether a sleeping script still waits for the player in (or out of) a volume */
static boolean volume_still_waited(long volume)
{
	short volumes[64];
	char const *scripts[64];
	long count = hs_runtime_waited_volumes(volumes, scripts, 64), k;
	struct scenario *scenario = global_scenario_get();

	for (k = 0; k < count; k++)
		if (volumes[k] == volume)
			return TRUE;
	/* (a switch volume: kept while it is the way) */
	for (k = 0; k < scenario->bsp_switch_trigger_volumes.count; k++)
		if (*(short const *)TAG_BLOCK_GET_ELEMENT(&scenario->bsp_switch_trigger_volumes, k, short) == volume)
			return TRUE;
	/* (one to leave: the waits' text names it under a not) */
	if (volume_get(volume))
	{
		char needle[80];

		snprintf(needle, sizeof(needle), "(not (volume_test_objects %s ", volume_name(volume));
		if (waits_text(needle))
			return TRUE;
		snprintf(needle, sizeof(needle), "(not (volume_test_object %s ", volume_name(volume));
		return waits_text(needle);
	}
	return FALSE;
}

/* the sleeping waits' texts (hs_runtime_play_waits), gathered for the hints below */
static struct { char script[48]; char text[3000]; } wait_texts[40];
static int wait_text_count;

static void wait_text_add(char const *script, char const *condition, char const *stand_ins, void *data)
{
	(void)stand_ins;
	(void)data;
	if (wait_text_count >= 40)
		return;
	snprintf(wait_texts[wait_text_count].script, sizeof(wait_texts[0].script), "%s", script ? script : "");
	snprintf(wait_texts[wait_text_count].text, sizeof(wait_texts[0].text), "%s", condition);
	wait_text_count++;
}

/* whether a script's wait on a volume is held by something else it
needs first: "(and <global> .. (volume_test_objects V (players)))" with one of
those globals false - 01b's 1st_mission waits for "(and mark_1st_blast
(volume_test_objects tv_1st_exit (players)))", the room behind the bulkhead
before it is blown; the walker went for that volume, pressed against the
closed door and died at its blast every time (retail kills a player there too:
the Xbox game). A player does not walk to a door before it opens.
HALO_H2_PLAY_AND_WAIT_OLD=1: as before (the volume a goal whatever else) */
short hs_runtime_scenario_global(char const *name, long **value);

static boolean volume_wait_held(char const *script, char const *volume)
{
	int w;

	if (HALO_ENV_ONCE("HALO_H2_PLAY_AND_WAIT_OLD"))
		return FALSE;
	for (w = 0; w < wait_text_count; w++)
	{
		char needle[96];
		char const *at, *and_at, *p;

		if (strcmp(wait_texts[w].script, script ? script : ""))
			continue;
		snprintf(needle, sizeof(needle), "(volume_test_objects %s ", volume);
		if (!(at = strstr(wait_texts[w].text, needle)))
			continue;
		/* (the nearest "(and " before it, with only plain names between) */
		for (and_at = NULL, p = wait_texts[w].text; (p = strstr(p, "(and ")) != NULL && p < at; p++)
			and_at = p;
		if (!and_at)
			continue;
		for (p = and_at + 5; p < at; )
		{
			char name[64];
			size_t n;
			long *value;
			short type;

			while (p < at && *p == ' ')
				p++;
			if (p >= at || *p == '(' || *p == ')')
				break;
			n = strcspn(p, " ()");
			if (n == 0 || n >= sizeof(name))
				break;
			memcpy(name, p, n);
			name[n] = 0;
			p += n;
			type = hs_runtime_scenario_global(name, &value);
			if (type == _hs_type_boolean && value && !(*value & 0xFF))
				return TRUE;
		}
	}
	return FALSE;
}

/* whether a script waits for the players to be OUT of a volume only: "(= (volume_test_objects V (players))
#-256)" - false, 05a's ally_order_monitor on vol_lz_all, the whole landing zone - or "(not (volume_test_objects V ...":
no reason to walk into it. Before, the walker took vol_lz_all for a goal (its middle out of the BSP: "another BSP", by
the switch volume) and walked into the yard's Elites after every revert (death loops at -282 -252).
HALO_H2_PLAY_NEGATED_OLD=1: as before */
static boolean volume_wait_negated(char const *script, char const *volume)
{
	int w;
	boolean negated = FALSE;

	if (HALO_ENV_ONCE("HALO_H2_PLAY_NEGATED_OLD"))
		return FALSE;
	for (w = 0; w < wait_text_count; w++)
	{
		char needle[96];
		char const *at, *text = wait_texts[w].text;

		if (strcmp(wait_texts[w].script, script ? script : ""))
			continue;
		/* (the runtime's text: "(= (volume_test_objects vol_lz_all (players ) ) false )") */
		snprintf(needle, sizeof(needle), "(volume_test_objects %s ", volume);
		for (at = strstr(text, needle); at; at = strstr(at + 1, needle))
		{
			char const *p = at;
			int depth = 0;
			boolean false_test, not_test;

			/* (past the volume test's own closing parenthesis) */
			do
			{
				if (*p == '(')
					depth++;
				else if (*p == ')')
					depth--;
				p++;
			} while (*p && depth > 0);
			while (*p == ' ')
				p++;
			false_test = at - text >= 3 && !strncmp(at - 3, "(= ", 3) && (!strncmp(p, "false", 5) || !strncmp(p, "0 ", 2));
			not_test = at - text >= 5 && !strncmp(at - 5, "(not ", 5);
			if (false_test || not_test)
				negated = TRUE;
			else
				return FALSE;
		}
	}
	return negated;
}

/* (gathered at most every 10 ticks - writing out every sleeping wait is costly, and the harness asks many times a frame:
before this, 19 tutorial tests a frame each wrote them all) */
static long wait_texts_tick = -100000;

/* (each script thread's current wait: since when - a wait begun lately is the mission's step now, one waited since the
level began is a later area's: 01b's atr2_mission waits on the security room from the start, 1st_mission on the bulkhead
only once its fight is on) */
static struct { char script[48]; unsigned long hash; long since; } wait_ages[64];

static unsigned long text_hash(char const *text)
{
	unsigned long h = 2166136261UL;

	for (; *text; text++)
		h = (h ^ (unsigned char)*text) * 16777619UL;
	return h;
}

static void wait_texts_gather(void)
{
	long now = (long)game_time_get();
	int w;

	if (now - wait_texts_tick < 10 && now >= wait_texts_tick)
		return;
	if (now < wait_texts_tick)
		memset(wait_ages, 0, sizeof(wait_ages));
	wait_texts_tick = now;
	wait_text_count = 0;
	hs_runtime_play_waits(wait_text_add, NULL);
	for (w = 0; w < wait_text_count; w++)
	{
		unsigned long hash = text_hash(wait_texts[w].text);
		int k, free_slot = -1;

		if (!wait_texts[w].script[0])
			continue;
		for (k = 0; k < 64; k++)
		{
			if (!strcmp(wait_ages[k].script, wait_texts[w].script))
				break;
			if (free_slot < 0 && !wait_ages[k].script[0])
				free_slot = k;
		}
		if (k == 64)
		{
			if (free_slot < 0)
				continue;
			k = free_slot;
			snprintf(wait_ages[k].script, sizeof(wait_ages[k].script), "%s", wait_texts[w].script);
			wait_ages[k].hash = hash + 1;
		}
		if (wait_ages[k].hash != hash)
			wait_ages[k].hash = hash, wait_ages[k].since = now;
	}
}

/* how long a script has waited on its current wait (ticks; 0 not known) */
static long wait_age(char const *script)
{
	int k;

	for (k = 0; script && script[0] && k < 64; k++)
		if (!strcmp(wait_ages[k].script, script))
			return (long)game_time_get() - wait_ages[k].since;
	return 0;
}

/* whether a sleeping wait's text holds the needle (the gathered texts) */
static boolean waits_text(char const *needle)
{
	int w;

	wait_texts_gather();
	for (w = 0; w < wait_text_count; w++)
		if (strstr(wait_texts[w].text, needle))
			return TRUE;
	return FALSE;
}

static long volume_by_name(char const *name, size_t length)
{
	struct scenario *scenario = global_scenario_get();
	short v;

	for (v = 0; v < scenario->trigger_volumes.count; v++)
	{
		char const *n = volume_name(v);

		if (strlen(n) == length && !strncmp(n, name, length))
			return v;
	}
	return NONE;
}

/* in the waits: each volume tested under a not, whether as a wait to leave it (no if before the not) or as a tutorial's
prompt to get in (an if's condition: "(if (not (volume_test_objects tv_zapper (players))) (prompt_zapper_getin))");
mode 0 leave, 1 get in; the first such volume he is (1: not) in, NONE */
static long wait_text_volume(long unit, int mode, char const **script)
{
	int w;

	for (w = 0; w < wait_text_count; w++)
	{
		char const *at = wait_texts[w].text;

		if (script_is_housekeeping(wait_texts[w].script) && strncmp(wait_texts[w].script, "training", 8))
			continue;
		while ((at = strstr(at, "(not (volume_test_object")) != NULL)
		{
			boolean prompt = at - wait_texts[w].text >= 4 && !strncmp(at - 4, "(if ", 4);
			/* ("(if (not (volume_test_objects V (players ) ) ) (begin true )": out of it is what the wait wants - 01a's
			tv_start_spot -; a prompt's if does something else then) */
			{
				char const *close = strstr(at, "(players ) ) ) ");

				if (prompt && close && !strncmp(close + strlen("(players ) ) ) "), "(begin true", 11))
					prompt = FALSE;
			}
			char const *name = strchr(at + 20, ' ');
			size_t length;
			long v;

			at += 20;
			if (!name)
				break;
			name++;
			length = strcspn(name, " )");
			v = volume_by_name(name, length);
			if (v == NONE || prompt != (mode == 1) || given_up(mode ? GOAL_VOLUME : GOAL_LEAVE, v))
				continue;
			if (scenario_trigger_volume_test_object((short)v, unit) == (mode == 0))
			{
				*script = wait_texts[w].script;
				return v;
			}
		}
	}
	return NONE;
}

/* in the waits: an AI a tutorial wants him near - "(if (> (objects_distance_to_object (players ) (ai_get_object N ) ) D ) (begin
false" -: N, D (FALSE: none) */
static boolean wait_text_near_ai(long *ai, real *within)
{
	int w;

	for (w = 0; w < wait_text_count; w++)
	{
		char const *at = strstr(wait_texts[w].text, "(> (objects_distance_to_object (players ) (ai_get_object ");
		float d;
		long n;

		if (at && sscanf(at + strlen("(> (objects_distance_to_object (players ) (ai_get_object "), "%ld ) ) %f", &n, &d) == 2)
		{
			*ai = n, *within = d;
			return TRUE;
		}
	}
	return FALSE;
}

/* in the waits: an AI he is to look at - "(objects_can_see_object (player0 ) (ai_get_object N ) " - N (FALSE: none) */
static boolean wait_text_look_ai(long *ai)
{
	int w;

	for (w = 0; w < wait_text_count; w++)
	{
		/* (player0 is a script of Halo 2's levels - "(player0) " -, players a function - "(players ) ") */
		static char const *const patterns[] = { "(objects_can_see_object (player0) (ai_get_object ", "(objects_can_see_object (players ) (ai_get_object ",
			"(objects_can_see_object (player0 ) (ai_get_object " };
		int k;

		for (k = 0; k < 3; k++)
		{
			char const *at = strstr(wait_texts[w].text, patterns[k]);

			if (at && sscanf(at + strlen(patterns[k]), "%ld", ai) == 1)
				return TRUE;
		}
	}
	return FALSE;
}

/* a volume he stands in that a script waits for him to leave: a point out of it on the mesh (FALSE: none) */
static boolean leave_goal(long unit, real_point3d const *here)
{
	char const *script = "";
	long v = wait_text_volume(unit, 0, &script);
	int k;

	if (v == NONE)
		return FALSE;
	/* (ahead first, then the other ways: a point 2 units past the volume, on the mesh) */
	for (k = 0; k < 8; k++)
	{
		struct player_control *control = player_control_get(0);
		real yaw = (control ? (real)control->desired_angles.yaw : 0.0f) + (real)k * 0.785f, d;

		for (d = 2.0f; d <= 14.0f; d += 2.0f)
		{
			real_point3d p = *here;

			p.x += d * cosf(yaw), p.y += d * sinf(yaw);
			if (!scenario_trigger_volume_test_point((short)v, &p) && h2_ai_play_sector(&p) != NONE)
			{
				char text[128];

				p.x += 2.0f * cosf(yaw), p.y += 2.0f * sinf(yaw);
				snprintf(text, sizeof(text), "out of %s, which %s waits for him to leave", volume_name(v), script[0] ? script : "a script");
				goal_set(GOAL_LEAVE, v, &p, text);
				return TRUE;
			}
		}
	}
	return FALSE;
}

/* a tutorial's prompts: near the AI it wants him by, in the volume it prompts him into */
static boolean prompt_goal(long unit, real_point3d const *here)
{
	char const *script = "";
	long ai, v;
	real within;
	char text[128];

	if (wait_text_near_ai(&ai, &within))
	{
		long nearest;
		real_point3d at;
		char squad[32];

		short living = h2_ai_play_living(ai, here, &nearest, &at, squad, sizeof(squad));

		if (living <= 0 && now_tick() - hp.prompt_logged > 1800)
		{
			hp.prompt_logged = now_tick();
			h2_run_log("play", "prompt: a wait wants him within %.1f of ai %lx (%s): no living actor of it found", (double)within, ai, squad);
		}
		if (living > 0 && nearest != NONE &&
			sqrtf(distance_squared3d(&at, here)) > within - 0.3f && !given_up(GOAL_POINT, nearest))
		{
			snprintf(text, sizeof(text), "%s, whom a script wants him within %.1f of", squad, (double)within);
			goal_set(GOAL_POINT, nearest, &at, text);
			hp.goal_reach = MAX(within - 0.8f, 0.8f);
			hp.goal_hold = TRUE;
			return TRUE;
		}
	}
	v = wait_text_volume(unit, 1, &script);
	if (v != NONE)
	{
		real_point3d middle;

		volume_middle(v, &middle);
		snprintf(text, sizeof(text), "%s, which %s prompts him into", volume_name(v), script[0] ? script : "a script");
		goal_set(GOAL_VOLUME, v, &middle, text);
		hp.goal_hold = TRUE;
		return TRUE;
	}
	return FALSE;
}

/* whether he can walk straight to a point within 30 units: a floor (structure or an object - an instance's ramp,
which Halo 2's mesh leaves out) under every 0.75 units of the line, each no more than 0.9 over or 1.5 under the last, and
nothing in the way at knee and chest height. 07b's mesh route from the spawn led the walker onto the ledge by the pit
(sectors 107 -> 99 -> 97) while the retail player walks straight up the ramp (h2\instances\12) to the first fight */
static boolean straight_walkable(long unit, real_point3d const *here, real_point3d const *goal)
{
	unsigned long floor_flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_front_facing_surfaces_bit);
	real length = play_distance2d(here, goal), z = here->z;
	int steps, k;
	real_point3d last = *here;

	/* (a point under a unit away too - the route test's points up 01b's stairs, 0.3 to 0.8 apart, sent him back
	down the mesh's way and off the flight's side; HALO_H2_PLAY_STRAIGHT_NEAR_OLD=1: not under a unit) */
	if (length < (getenv("HALO_H2_PLAY_STRAIGHT_NEAR_OLD") ? 1.0f : 0.25f) || length > 30.0f)
		return FALSE;
	steps = (int)(length / 0.75f) + 1;
	for (k = 1; k <= steps; k++)
	{
		struct collision_result collision;
		real t = (real)k / (real)steps;
		real_point3d p, from;
		real_vector3d down = { 0.0f, 0.0f, -2.6f }, across;
		int h;

		p.x = here->x + (goal->x - here->x) * t, p.y = here->y + (goal->y - here->y) * t;
		from = p, from.z = z + 1.1f;
		if (!collision_test_vector(floor_flags, &from, &down, unit, &collision))
		{
			if (getenv("HALO_H2_PLAY_ROUTE_LOG"))
				h2_run_log("play", "straight: no floor at %.1f %.1f under %.1f (step %d of %d)", p.x, p.y, from.z, k, steps);
			return FALSE;
		}
		p.z = collision.point.z;
		if (p.z > z + 0.9f || p.z < z - 1.5f)
		{
			if (getenv("HALO_H2_PLAY_ROUTE_LOG"))
				h2_run_log("play", "straight: floor at %.1f %.1f is %.1f, last %.1f (step %d of %d)", p.x, p.y, p.z, z, k, steps);
			return FALSE;
		}
		for (h = 0; h < 2; h++)
		{
			real_point3d a = last;

			a.z += 0.5f + 0.6f * (real)h;
			across.i = p.x - last.x, across.j = p.y - last.y, across.k = p.z - last.z;
			if (collision_test_vector(floor_flags & ~FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
				&a, &across, unit, &collision))
			{
				if (getenv("HALO_H2_PLAY_ROUTE_LOG"))
					h2_run_log("play", "straight: %s in the way at %.1f %.1f %.1f (step %d of %d)", collision.type == _collision_result_object &&
						object_try_and_get(collision.object_index) ? tag_get_name(object_get(collision.object_index)->definition_index) : "the structure",
						collision.point.x, collision.point.y, collision.point.z, k, steps);
				return FALSE;
			}
		}
		z = p.z, last = p;
	}
	return TRUE;
}

/* (the H2 mesh found no route) the engine's own path search over the
level's pathfinding surfaces (path.c, as its Halo CE actors and the Halo 3
play harness walk): its steps, else the search's raw surface entry points
back from the goal (or the closest reached); how many */
static struct path_state play_path_state;

static short engine_route(long unit, real_point3d const *here, real_point3d const *goal_point, real_point3d *out, short room)
{
	struct path_input input;
	struct path_result result;
	real_point3d start, goal;
	long start_surface = ai_nav_ground_surface(here, &start), goal_surface = ai_nav_ground_surface(goal_point, &goal);
	short count = 0, k;
	boolean found;

	if (start_surface == NONE || goal_surface == NONE || start_surface == goal_surface)
		return 0;
	path_input_new(&input, 0.3f, FALSE, unit);
	path_input_set_start(&input, &start, start_surface);
	path_state_new(&input, &play_path_state, NULL);
	path_state_destination(&play_path_state, &goal, goal_surface, 1000.0f);
	found = path_state_find(&play_path_state);
	csmemset(&result, 0, sizeof(result));
	if (path_state_build_path(&play_path_state, &result) && result.step_count > 0)
	{
		for (k = 0; k < result.step_count && count < room; k++)
			out[count++] = result.steps[k].point;
		return count;
	}
	if (found || play_path_state.closest_node_index != NONE)
	{
		short node = path_node_from_hash_table(&play_path_state, goal_surface), n = 0;
		real_point3d reverse[64];

		if (node == NONE)
			node = play_path_state.closest_node_index;
		for (k = 0; node != NONE && node >= 0 && node < play_path_state.node_count && n < 64 && k < 1100; k++)
		{
			reverse[n++] = play_path_state.node_list[node].entry_point;
			node = play_path_state.node_list[node].parent_node_index;
		}
		for (k = 0; k < n && count < room; k++)
			out[count++] = reverse[n - 1 - k];
	}
	return count;
}

/* a script's encounter number: "e12_main" 12, else -1 */
static int encounter_number(char const *script)
{
	int number;

	if (!script || script[0] != 'e' || sscanf(script + 1, "%d", &number) != 1 || !strchr(script, '_'))
		return -1;
	return number;
}

/* (the encounter in play waits on its fight) the nearest living enemy within 70 units, walked to: TRUE when one is.
Only while an encounter thread of that number waits on AI counts, and none of its threads waits on a volume he is not in */
static boolean hunt_goal(long unit, real_point3d const *here, int encounter)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short team = object_get(unit)->object.owner_team_index;
	long best = NONE;
	real best_d = 70.0f * 70.0f;
	int w;
	boolean fight = FALSE;

	for (w = 0; w < wait_text_count; w++)
	{
		if (encounter_number(wait_texts[w].script) != encounter)
			continue;
		if (strstr(wait_texts[w].text, "ai_living_count") || strstr(wait_texts[w].text, "ai_strength") ||
			strstr(wait_texts[w].text, "spawn_ready") || strstr(wait_texts[w].text, "ai_fighting_count"))
			fight = TRUE;
	}
	/* (a volume of that encounter's waits he is not in: that first) */
	for (w = 0; w < wait_text_count && fight; w++)
	{
		char const *at = wait_texts[w].text;

		if (encounter_number(wait_texts[w].script) != encounter)
			continue;
		while ((at = strstr(at, "(volume_test_objects ")) != NULL)
		{
			boolean negated = at - wait_texts[w].text >= 5 && !strncmp(at - 5, "(not ", 5);
			char const *name = at + strlen("(volume_test_objects ");
			long v = volume_by_name(name, strcspn(name, " )"));

			at++;
			if (!negated && v != NONE && strstr(name, "(players") == name + strcspn(name, " )") + 1 &&
				!scenario_trigger_volume_test_object((short)v, unit) && !given_up(GOAL_VOLUME, v))
			{
				fight = FALSE;
				break;
			}
		}
	}
	if (!fight)
		return FALSE;
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real d;

		if (iterator.index == unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			!game_team_is_enemy(team, object->object.owner_team_index) || given_up(GOAL_SQUAD, iterator.index))
			continue;
		d = distance_squared3d(&object->object.position, here);
		if (d < best_d)
			best_d = d, best = iterator.index;
	}
	if (best == NONE)
		return FALSE;
	{
		char text[128];

		snprintf(text, sizeof(text), "an enemy of encounter %d's fight (%s), %.0f units off", encounter,
			tag_get_name(object_get(best)->definition_index), sqrtf(best_d));
		goal_set(GOAL_SQUAD, best, &object_get(best)->object.position, text);
	}
	return TRUE;
}

/* (a level whose threads are named by area) a thread's place in the story: its script's index in the scenario (01b
defines 1st, atr2, bay1, bay2, arm, atr1, trm1... in the order they are played); -1 for a numbered encounter's, the
mission thread's or one not found */
static long area_story_index(char const *script)
{
	struct scenario *scenario = global_scenario_get();
	short k;

	if (!script || !script[0] || encounter_number(script) >= 0 || !strncmp(script, "mission", 7) || script_is_housekeeping(script))
		return -1;
	for (k = 0; k < scenario->hs_scripts.count; k++)
		if (!strcmp(TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, k, struct hs_script)->name, script))
			return k;
	return -1;
}

/* (a level whose threads are named by area - 01b's bay1_mission, bay2_mission -, not numbered: no encounter in play.
Two areas' threads wait at once there - bay1's fight and bay2's hall volume - and a player plays the fight in front of
him: the nearest living actor of a squad an area thread waits to be few, within 25 units and on his level (2.5 up or
down), is walked to first; TRUE when one is. HALO_H2_PLAY_AREA_FIGHT_OLD=1: as before (he left bay1's fight for bay2's
hall)) */
/* (the nav assist for a place goal: the player put 2.5 units off the goal toward where he is, on the floor found there
within 3 units under the goal's height - else no assist) */
static boolean point_assist(long unit, real_point3d const *here)
{
	static real const turns[6] = { 0.0f, 0.8f, -0.8f, 1.6f, -1.6f, 3.14159f };
	static real const offs[2] = { 2.5f, 1.5f };
	real toward = atan2f(here->y - hp.goal.y, here->x - hp.goal.x);
	int o, t;

	/* (2.5 units off toward him first, then 1.5, turned up to half round: a balcony's edge has floor on one side only) */
	for (o = 0; o < 2; o++)
	{
		for (t = 0; t < 6; t++)
		{
			real_point3d at = hp.goal;
			real_vector3d down = { 0.0f, 0.0f, -3.0f };
			struct collision_result collision;
			real angle = toward + turns[t];

			at.x += cosf(angle) * offs[o], at.y += sinf(angle) * offs[o], at.z += 1.0f;
			if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_scenery_bit),
				&at, &down, unit, &collision))
				continue;
			at = collision.point;
			at.z += 0.2f;
			/* (a spot in the level only: 01b's elevator room has a floor found outside it - a balcony's far side, by its
			Covenant -, and he was put there, outside the BSP, and the life ended: a revert twice in two runs) */
			if (scenario_leaf_index_from_point(&at) == NONE)
				continue;
			hp.nav_assists++;
			if (hp.first_assist == NONE)
				hp.first_assist = now_tick();
			h2_run_log("play", "assist: nav #%ld: the player put by the %s goal, at %.1f %.1f %.1f", hp.nav_assists,
				hp.goal_kind == GOAL_SQUAD ? "squad" : "place", at.x, at.y, at.z);
			object_set_position(unit, &at, NULL, NULL);
			hp.goal_kind = GOAL_NONE;
			return TRUE;
		}
	}
	return FALSE;
}

/* (threads the scripts' log names: whether each still runs and when it last placed a squad - "script start/end NAME",
"squad ai_place SQUAD [THREAD]" -, from h2_run_log) */
static struct { char name[48]; boolean alive; long placed; } noted[48];
static int noted_count;

static int noted_slot(char const *name, size_t length)
{
	int n;

	if (length == 0 || length >= sizeof(noted[0].name))
		return -1;
	for (n = 0; n < noted_count; n++)
		if (strlen(noted[n].name) == length && !strncmp(noted[n].name, name, length))
			return n;
	if (noted_count >= 48)
		return -1;
	memcpy(noted[noted_count].name, name, length);
	noted[noted_count].name[length] = 0;
	noted[noted_count].alive = FALSE;
	noted[noted_count].placed = -100000;
	return noted_count++;
}

void h2_play_note(char const *kind, char const *text)
{
	int n;

	if (!strcmp(kind, "script") && (!strncmp(text, "start ", 6) || !strncmp(text, "end ", 4)))
	{
		char const *name = text + (text[0] == 's' ? 6 : 4);

		n = noted_slot(name, strlen(name));
		if (n >= 0)
			noted[n].alive = text[0] == 's';
	}
	else if (!strcmp(kind, "squad") && !strncmp(text, "ai_place ", 9))
	{
		char const *open = strrchr(text, '[');
		char const *close = open ? strchr(open, ']') : NULL;

		/* (the humans' squads - 01b's "_hum" and "_mar" names - are no fight) */
		if (open && close && game_in_progress() && !strstr(text, "_hum") && !strstr(text, "_mar"))
		{
			n = noted_slot(open + 1, (size_t)(close - open - 1));
			if (n >= 0)
				noted[n].alive = TRUE, noted[n].placed = (long)game_time_get();
		}
	}
}

/* (an earlier area's thread than story index "mine", still running, placed a squad within the last 90 s: its fight is
the one in front of him - 01b's elevator room, its Covenant placed as he came in, its next wait a sleep, not the squad) */
static boolean earlier_area_just_placed(long mine, char const *script)
{
	int n;
	long now = now_tick();
	size_t area = strcspn(script, "_");

	for (n = 0; n < noted_count; n++)
	{
		long theirs = noted[n].alive ? area_story_index(noted[n].name) : -1;

		/* (another area's: 01b's 1st_tram and 1st_mission are one area's) */
		if (theirs >= 0 && theirs < mine && now - noted[n].placed < 2700 && now >= noted[n].placed &&
			(strcspn(noted[n].name, "_") != area || strncmp(noted[n].name, script, area)))
			return TRUE;
	}
	return FALSE;
}

/* (an area thread - named by area, not the mission's - waits on a squad with an enemy living within 40 units, not given up
(an earlier area's than "before", if not -1):
01b's elevator room waits for its Covenant above while the gun room's volume, the mission thread's, is down the shaft) */
static boolean area_squad_pending(long unit, real_point3d const *here, long before)
{
	long ai[32];
	char const *ai_scripts[32];
	long waited = hs_runtime_waited_ai(ai, ai_scripts, 32), n;

	for (n = 0; n < waited; n++)
	{
		long nearest;
		real_point3d at;
		char squad[32];
		char const *script = ai_scripts[n];

		if (script && script[0] && area_story_index(script) >= 0 && (before < 0 || area_story_index(script) < before) &&
			h2_ai_play_living(ai[n], here, &nearest, &at, squad, sizeof(squad)) > 0 && nearest != NONE &&
			game_team_is_enemy(object_get(unit)->object.owner_team_index, object_get(nearest)->object.owner_team_index) &&
			!given_up(GOAL_SQUAD, nearest) && distance_squared3d(&at, here) < 40.0f * 40.0f)
			return TRUE;
	}
	return FALSE;
}

static boolean area_fight_goal(long unit, real_point3d const *here)
{
	long ai[32];
	char const *ai_scripts[32];
	long waited, n, best = NONE;
	real best_d = 25.0f * 25.0f;
	char const *best_script = NULL;
	char best_squad[32];

	if (getenv("HALO_H2_PLAY_AREA_FIGHT_OLD"))
		return FALSE;
	best_squad[0] = 0;
	waited = hs_runtime_waited_ai(ai, ai_scripts, 32);
	for (n = 0; n < waited; n++)
	{
		long nearest;
		real_point3d at;
		char squad[32];
		char const *script = ai_scripts[n];
		real d;

		if (!script || !script[0] || encounter_number(script) >= 0 || script_is_housekeeping(script) || !strncmp(script, "mission", 7) ||
			h2_ai_play_living(ai[n], here, &nearest, &at, squad, sizeof(squad)) <= 0 || nearest == NONE ||
			!game_team_is_enemy(object_get(unit)->object.owner_team_index, object_get(nearest)->object.owner_team_index) ||
			given_up(GOAL_SQUAD, nearest) || fabsf(at.z - here->z) > 2.5f)
			continue;
		d = distance_squared3d(&at, here);
		if (d < best_d)
		{
			best_d = d, best = nearest, best_script = script;
			snprintf(best_squad, sizeof(best_squad), "%s", squad);
		}
	}
	if (best == NONE)
		return FALSE;
	{
		char text[160];

		snprintf(text, sizeof(text), "squad %s, which %s waits to be few (the fight in front of him), %.0f units off", best_squad,
			best_script, sqrtf(best_d));
		goal_set(GOAL_SQUAD, best, &object_get(best)->object.position, text);
	}
	return TRUE;
}

/* (a test) HALO_H2_PLAY_ROUTE's points: TRUE while it is walked */
/* the instance census - a real test, not the flag the location
fallback clears (an earlier version counted _object_outside_of_map_bit): for each of
this BSP's instanced-geometry objects, from points in the open around it (its
sphere's middle, its origin, and half its radius from that middle along its
forward, left and up, each way), rays through the world's collision
(structure and objects, front faces) at its origin, at its sphere's middle,
and down and up: found when the first thing a ray meets is that object. "No point in the open": every point is in a solid or out of
the BSP (a piece set whole into a wall: nothing to walk on). "Not found":
there are points in the open but no ray from them meets it first - no
collision test finds it from the playable side, or something else stands in
front of it from every side. Logged at control and at each BSP switch
("census:" lines); HALO_H2_PLAY_INSTANCE_CENSUS=2 names every one not found */
static void instance_census(void)
{
	struct object_iterator iterator;
	struct object_datum *instance;
	long count = 0, found = 0, no_open = 0, not_found = 0, flagged = 0, named = 0;
	int every = HALO_ENV_ONCE("HALO_H2_PLAY_INSTANCE_CENSUS") ? atoi(HALO_ENV_ONCE("HALO_H2_PLAY_INSTANCE_CENSUS")) : 0;

	hp.census_bsp = global_structure_bsp_index_get();
	object_iterator_new(&iterator, _object_mask_scenery | _object_mask_machine, 0);
	while ((instance = object_iterator_next(&iterator)) != NULL)
	{
		real_point3d points[8];
		real_vector3d left;
		real_vector3d const *axes[3];
		int k, a, open = 0, hit = 0;

		if (strncmp(tag_get_name(instance->definition_index), "h2\\instances\\", 13))
			continue;
		count++;
		flagged += TEST_FLAG(instance->object.flags, _object_outside_of_map_bit) != 0;
		points[0] = instance->object.bounding_sphere_center;
		points[1] = instance->object.position;
		cross_product3d(&instance->object.up, &instance->object.forward, &left);
		axes[0] = &instance->object.forward, axes[1] = &left, axes[2] = &instance->object.up;
		for (a = 0; a < 3; a++)
		{
			for (k = 0; k < 2; k++)
			{
				real reach = 0.5f * instance->object.bounding_sphere_radius * (k ? 1.0f : -1.0f);
				real_point3d *p = &points[2 + 2 * a + k];

				p->x = instance->object.bounding_sphere_center.x + axes[a]->i * reach;
				p->y = instance->object.bounding_sphere_center.y + axes[a]->j * reach;
				p->z = instance->object.bounding_sphere_center.z + axes[a]->k * reach;
			}
		}
		/* (rays from each point in the open: at its origin, at its sphere's middle - which the level builder puts above
		its top, not in its geometry -, and from that middle straight down and up; and from each point down and up) */
		for (k = 0; k < 8 && !hit; k++)
		{
			int r;

			if (scenario_leaf_index_from_point(&points[k]) == NONE)
				continue;
			open++;
			for (r = 0; r < 4 && !hit; r++)
			{
				struct collision_result result;
				real_vector3d to;
				real_point3d const *target = r == 0 ? &instance->object.position : &instance->object.bounding_sphere_center;
				real span = 2.0f * instance->object.bounding_sphere_radius;

				if (r < 2)
				{
					to.i = 2.0f * (target->x - points[k].x), to.j = 2.0f * (target->y - points[k].y), to.k = 2.0f * (target->z - points[k].z);
					if (to.i * to.i + to.j * to.j + to.k * to.k < 0.01f)
						continue;
				}
				else
					to.i = 0.0f, to.j = 0.0f, to.k = r == 2 ? -span : span;
				if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
					&points[k], &to, NONE, &result) && result.type == _collision_result_object && result.object_index == iterator.index)
				{
					hit = 1;
				}
			}
		}
		if (hit)
			found++;
		else if (!open)
			no_open++;
		else
		{
			not_found++;
			if (named++ < 6 || every >= 2)
				h2_run_log("play", "census: instance %s at %.1f %.1f %.1f (radius %.1f) not found: %d of its points in the open, no ray from them meets it first%s",
					tag_get_name(instance->definition_index), instance->object.position.x, instance->object.position.y, instance->object.position.z,
					instance->object.bounding_sphere_radius, open, TEST_FLAG(instance->object.flags, _object_outside_of_map_bit) ? " (outside the map)" : "");
		}
	}
	h2_run_log("play", "census: instances of BSP %d: %ld; found by a ray from the open %ld, not found %ld, no point in the open %ld "
		"(outside-the-map flag set on %ld)", (int)hp.census_bsp, count, found, not_found, no_open, flagged);
}

static boolean route_test(long unit, real_point3d const *here)
{
	char const *setting = getenv("HALO_H2_PLAY_ROUTE");

	if (!setting || !setting[0] || hp.test_route_done)
		return FALSE;
	if (!hp.test_route_count)
	{
		char const *at = setting;

		while (*at && hp.test_route_count < 16)
		{
			real_point3d *p = &hp.test_route[hp.test_route_count];

			if (sscanf(at, " %f %f %f", &p->x, &p->y, &p->z) != 3)
				break;
			hp.test_route_count++;
			at = strchr(at, ';');
			if (!at)
				break;
			at++;
		}
		h2_run_log("play", "route test: %d points", (int)hp.test_route_count);
		if (!hp.test_route_count)
			return !(hp.test_route_done = TRUE);
	}
	if (!hp.test_route_placed)
	{
		real_point3d p = hp.test_route[0];

		/* (HALO_H2_PLAY_ROUTE_AT=<tick>: placed then, not at once - 01a's movement is off until its training lets it) */
		if (getenv("HALO_H2_PLAY_ROUTE_AT") && now_tick() < atol(getenv("HALO_H2_PLAY_ROUTE_AT")))
			return FALSE;

		p.z += 0.2f;
		object_set_position(unit, &p, NULL, NULL);
		hp.test_route_placed = TRUE;
		/* (HALO_H2_PLAY_ROUTE_EVAL="<command>": a script command evaluated then - a test, e.g. an object taken away) */
		if (getenv("HALO_H2_PLAY_ROUTE_EVAL"))
		{
			h2_run_log("play", "route test: evaluated %s", getenv("HALO_H2_PLAY_ROUTE_EVAL"));
			hs_compile_and_evaluate(getenv("HALO_H2_PLAY_ROUTE_EVAL"));
		}
		/* (HALO_H2_PLAY_ROUTE_DELETE="x y z r name": a test - the objects within r of the point whose tag name holds name
		taken away, to tell whether they block the way: 01b's h2\instances\145) */
		if (getenv("HALO_H2_PLAY_ROUTE_DELETE"))
		{
			struct object_iterator iterator;
			struct object_datum *object;
			real_point3d at;
			float r;
			char name[64];

			if (sscanf(getenv("HALO_H2_PLAY_ROUTE_DELETE"), "%f %f %f %f %63s", &at.x, &at.y, &at.z, &r, name) == 5)
			{
				object_iterator_new(&iterator, 0xFFFFFFFFUL, 0);
				while ((object = object_iterator_next(&iterator)) != NULL)
				{
					if (iterator.index == unit || !strstr(tag_get_name(object->definition_index), name) ||
						distance_squared3d(&object->object.bounding_sphere_center, &at) > r * r)
						continue;
					h2_run_log("play", "route test: deleted %s at %.1f %.1f %.1f (radius %.1f)", tag_get_name(object->definition_index),
						object->object.position.x, object->object.position.y, object->object.position.z, object->object.bounding_sphere_radius);
					object_delete(iterator.index);
				}
			}
		}
		hp.test_route_index = 1;
		hp.test_route_placed_at = now_tick();
		h2_run_log("play", "route test: the player placed at %.1f %.1f %.1f (a test, not play)", p.x, p.y, p.z);
		return TRUE;
	}
	/* (HALO_H2_PLAY_ROUTE_WAIT=<ticks>: he stands at the first point that long before walking - a test of what a while
	there does: the phantoms' 10 s refresh after an object is taken away) */
	if (getenv("HALO_H2_PLAY_ROUTE_WAIT") && now_tick() - hp.test_route_placed_at < atol(getenv("HALO_H2_PLAY_ROUTE_WAIT")) &&
		now_tick() >= hp.test_route_placed_at)
	{
		hp.goal_kind = GOAL_NONE;
		return TRUE;
	}
	if (now_tick() - hp.test_route_logged >= 30 || now_tick() < hp.test_route_logged)
	{
		hp.test_route_logged = now_tick();
		h2_run_log("play", "route test: at %.2f %.2f %.2f", here->x, here->y, here->z);
	}
	/* (HALO_H2_PLAY_ROUTE_REACH="xy z": how near a point counts as reached, 1.2 and 0.8 unless given - the
	stairs' points are 0.3 to 0.8 apart and 0.2 apart in height) */
	{
		float reach_xy = 1.2f, reach_z = 0.8f;

		if (getenv("HALO_H2_PLAY_ROUTE_REACH"))
			sscanf(getenv("HALO_H2_PLAY_ROUTE_REACH"), "%f %f", &reach_xy, &reach_z);
		/* (HALO_H2_PLAY_ROUTE_REACH_LAST="xy z" - the last point's own: a stand test's spot to a tenth) */
		if (getenv("HALO_H2_PLAY_ROUTE_REACH_LAST") && hp.test_route_index == hp.test_route_count - 1)
			sscanf(getenv("HALO_H2_PLAY_ROUTE_REACH_LAST"), "%f %f", &reach_xy, &reach_z);
	if (hp.test_route_index < hp.test_route_count && play_distance2d(here, &hp.test_route[hp.test_route_index]) < reach_xy &&
		fabsf(here->z - hp.test_route[hp.test_route_index].z) < reach_z)
	{
		h2_run_log("play", "route test: point %d reached at %.2f %.2f %.2f", (int)hp.test_route_index, here->x, here->y, here->z);
		hp.test_route_index++;
	}
	}
	if (hp.test_route_index >= hp.test_route_count)
	{
		hp.test_route_done = TRUE;
		hp.goal_kind = GOAL_NONE;
		h2_run_log("play", "route test: done");
		route_test_end_maybe();
		return FALSE;
	}
	goal_set(GOAL_ROUTE, hp.test_route_index, &hp.test_route[hp.test_route_index], "the test route");
	return TRUE;
}

/* the nearest control of a device group he can use - powered, offering a change - within `within` units (NONE) */
static long control_for_group(short group, real_point3d const *here, real within)
{
	struct object_iterator iterator;
	struct object_datum *control;
	long best = NONE;
	real best_d = within * within;

	if (group == NONE)
		return NONE;
	object_iterator_new(&iterator, _object_mask_control, 0);
	while ((control = object_iterator_next(&iterator)) != NULL)
	{
		real d = distance_squared3d(&control->object.position, here);

		int k;

		for (k = 0; k < hp.dead_group_count && hp.dead_groups[k] != group; k++)
			;
		if (k < hp.dead_group_count)
			return NONE;
		if (((struct device_datum *)control)->device.position_group_index == group && d < best_d && !given_up(GOAL_DEVICE, iterator.index) &&
			device_get_power(iterator.index) > 0.0f && device_can_change_position(iterator.index))
			best_d = d, best = iterator.index;
	}
	return best;
}

/* a sleeping wait on a device group (its control's value) or on a machine's position whose group a control works:
that control, within `within` units - FALSE: none */
static boolean control_goal(real_point3d const *here, real within)
{
	short names[32];
	char kinds[32];
	real values[32];
	char const *object_scripts[32];
	long objects = hs_runtime_waited_object_values(names, kinds, values, object_scripts, 32), n;

	for (n = 0; n < objects; n++)
	{
		short group = NONE;
		long control, machine = NONE;
		char text[160];
		real_point3d at;

		if (script_is_housekeeping(object_scripts[n]))
			continue;
		if (kinds[n] == 2)
			group = names[n];
		else if (kinds[n] == 1)
		{
			machine = object_index_from_name_index(names[n]);
			if (machine != NONE && object_try_and_get(machine) && (FLAG(object_get(machine)->object.type) & _object_mask_device))
				group = device_get(machine)->device.position_group_index;
		}
		control = control_for_group(group, here, within);
		if (control == NONE)
			continue;
		object_get_origin(control, &at);
		snprintf(text, sizeof(text), "the control of device group %d%s%s, which %s waits for (a control first)", (int)group,
			machine != NONE ? " that moves " : "", machine != NONE ? tag_get_name(object_get(machine)->definition_index) : "", object_scripts[n]);
		goal_set(GOAL_DEVICE, control, &at, text);
		return TRUE;
	}
	return FALSE;
}

/* what the scripts wait for, walked to: chosen every 1.5 s */
/* (the area holds below - an earlier area's fight or volume first - give way when they would leave him no goal at all:
choose() is run again without them) */
static boolean holds_off, holds_used;

static boolean hold(boolean held)
{
	if (holds_off)
		return FALSE;
	if (held)
		holds_used = TRUE;
	return held;
}

static void choose(long unit, real_point3d const *here)
{
	if (!holds_off)
		holds_used = FALSE;
	if (route_test(unit, here))
		return;
	/* (a test: HALO_H2_PLAY_DRIVE=1 - the nearest vehicle with a free seat, the driver's first, boarded by X) */
	if (getenv("HALO_H2_PLAY_DRIVE") && atoi(getenv("HALO_H2_PLAY_DRIVE")) && !hp.drive_done && object_get(unit)->object.parent_object_index == NONE)
	{
		long vehicle = vehicle_near(unit, here);

		if (vehicle != NONE)
		{
			real_point3d at;

			object_get_origin(vehicle, &at);
			goal_set(GOAL_VEHICLE, vehicle, &at, "the drive test's vehicle");
			return;
		}
	}
	{
	struct scenario *scenario = global_scenario_get();
	short volumes[64];
	char const *scripts[64];
	long count = hs_runtime_waited_volumes(volumes, scripts, 64), k, best = NONE;
	real best_score = 1.0e12f;
	char text[128];
	boolean seated = object_get(unit)->object.parent_object_index != NONE;
	char const *held_script;
	short held_volume;

	wait_texts_gather();
	if (leave_goal(unit, here) || prompt_goal(unit, here))
		return;
	/* (walker combat: ammunition - his weapon's reserve under one magazine and no enemy in sight: a weapon of
	the same kind lying within 10 units is walked over (this engine gives its rounds by walking over it).
	HALO_H2_PLAY_COMBAT_OLD set: not) */
	if (!HALO_ENV_ONCE("HALO_H2_PLAY_COMBAT_OLD") && hp.enemy == NONE && !seated)
	{
		struct unit_datum *u = (struct unit_datum *)object_get(unit);
		long held = u->unit.current_weapon_index != NONE ? unit_inventory_get_weapon(unit, u->unit.current_weapon_index) : NONE;
		struct weapon_datum *w = held != NONE ? weapon_try_and_get(held) : NULL;
		struct weapon_definition *wd = w ? weapon_definition_get(w->definition_index) : NULL;

		if (wd && wd->weapon.magazines.count > 0 &&
			w->weapon.magazines[0].rounds_total < TAG_BLOCK_GET_ELEMENT(&wd->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum)
		{
			struct object_iterator iterator;
			struct object_datum *o;
			long best = NONE;
			real best_d = 10.0f * 10.0f;

			object_iterator_new(&iterator, _object_mask_weapon, 0);
			while ((o = object_iterator_next(&iterator)) != NULL)
			{
				real d;

				if (o->object.parent_object_index != NONE || o->definition_index != w->definition_index || iterator.index == held ||
					given_up(GOAL_POINT, 300000 + DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index)) ||
					!((struct weapon_datum *)o)->weapon.magazines[0].rounds_total)
					continue;
				d = distance_squared3d(&o->object.position, here);
				if (d < best_d)
					best_d = d, best = iterator.index;
			}
			if (best != NONE)
			{
				real_point3d at;

				object_get_origin(best, &at);
				goal_set(GOAL_POINT, 300000 + DATUM_INDEX_TO_ABSOLUTE_INDEX(best), &at, "ammunition: a weapon of his kind lying here");
				return;
			}
		}
	}
	/* (a control of a device group a wait names, within 10 units and powered: before any volume - 06a's piston
	control 3 units from the spawn, 05a's bridge switch) */
	if (!getenv("HALO_H2_PLAY_CONTROLS_OLD") && control_goal(here, 10.0f))
		return;
	/* (a vehicle he is waited in: 4 s on) */
	if (!seated)
	{
		for (k = 0; k < count; k++)
		{
			long vehicle = NONE;

			if (volumes[k] != -1 && volumes[k] > -100)
				continue;
			if (hp.vehicle_wait_since == NONE)
				hp.vehicle_wait_since = now_tick();
			if (now_tick() - hp.vehicle_wait_since < 120)
				break;
			if (volumes[k] <= -100)
				vehicle = object_index_from_name_index((short)(-100 - volumes[k]));
			if (vehicle == NONE || !object_alive(vehicle) || given_up(GOAL_VEHICLE, vehicle))
				vehicle = vehicle_near(unit, here);
			if (vehicle != NONE)
			{
				real_point3d at;

				object_get_origin(vehicle, &at);
				snprintf(text, sizeof(text), "%s waits for him in a vehicle", scripts[k] && scripts[k][0] ? scripts[k] : "a command script");
				goal_set(GOAL_VEHICLE, vehicle, &at, text);
				return;
			}
		}
		if (k >= count)
			hp.vehicle_wait_since = NONE;
	}
	/* (the encounter in play: the lowest numbered of the sleeping encounter threads "eN_..." - its fight before a later
	encounter's volume: 03a's walker left the e1 rooftop's waves for e3's door, and e1 never ended) */
	{
		int w, lowest = 1000;

		for (w = 0; w < wait_text_count; w++)
		{
			int number = encounter_number(wait_texts[w].script), later = -1;
			char const *started = strstr(wait_texts[w].text, "g_e");

			/* (a thread that waits on a later encounter's start - 03a's e1_main and e2_main on g_e3_started - is done with
			its own: not the encounter in play) */
			if (started && sscanf(started, "g_e%d_started", &later) == 1 && later > number)
				continue;
			if (number >= 0 && number < lowest && !script_is_housekeeping(wait_texts[w].script))
				lowest = number;
		}
		hp.encounter_in_play = lowest;
		if (lowest < 1000 && hunt_goal(unit, here, lowest))
			return;
		if (lowest >= 1000 && area_fight_goal(unit, here))
			return;
	}
	/* (a mission step held by its own event - 01b's 1st_mission waits for "(and mark_1st_blast (volume_test_objects
	tv_1st_exit (players)))" while the boarding waves come: the step in front of him is not done. A later area's volume, one
	whose thread has waited longer than the held one - 01b's atr2_mission waits on the security room from the level's start -,
	and a BSP switch are no goal then until the mission has stood still a minute: he stays in the fight in front of him. Before,
	the walker went for the security room through the shut bulkhead, stood at it when the boarders blew it (shield 0, body 0.6)
	and died to the second wave every run (at tick 1808). HALO_H2_PLAY_HELD_OLD=1: as before) */
	held_script = NULL;
	held_volume = NONE;
	/* (a revert sends the tick back past the last beat: the hold's minute counts from the revert; and a revert gathers
	every wait afresh, so equal ages count as later - before, every life after the first went for the later area
	again: 01b's walker back at the bulkhead at its blast) */
	if (!HALO_ENV_ONCE("HALO_H2_PLAY_HELD_OLD") && now_tick() < hp.beat_time)
		hp.beat_time = now_tick();
	if (!HALO_ENV_ONCE("HALO_H2_PLAY_HELD_OLD") && now_tick() - hp.beat_time < 1800 && now_tick() >= hp.beat_time)
	{
		for (k = 0; k < count && !held_script; k++)
		{
			char const *script = scripts[k] ? scripts[k] : "";

			if (volumes[k] >= 0 && volumes[k] < scenario->trigger_volumes.count && script[0] && !script_is_housekeeping(script) &&
				!given_up(GOAL_VOLUME, volumes[k]) && volume_wait_held(script, volume_name(volumes[k])))
			{
				held_script = script;
				held_volume = volumes[k];
			}
		}
		if (held_script && (now_tick() - hp.held_logged > 300 || now_tick() < hp.held_logged))
		{
			hp.held_logged = now_tick();
			h2_run_log("play", "goal: %s's step is held by its own event (%ld s waited): no later area's goal - he stays in the fight in front of him",
				held_script, wait_age(held_script) / 30);
		}
		/* (and its volume is where that event comes - 01b's room behind the bulkhead, blown open by the boarders -: outside it,
		within 7 units, he steps back to 8 units from its middle first - the latest of his places that far, else straight away
		from it onto a floor -; inside it he stays, the step is his to finish) */
		if (held_script && held_volume != NONE && !scenario_trigger_volume_test_object(held_volume, unit) && !given_up(GOAL_POINT, 200000 + held_volume))
		{
			real_point3d middle, away;
			boolean found = FALSE;
			int t;

			volume_middle(held_volume, &middle);
			if (play_distance2d(here, &middle) < 7.0f)
			{
				for (t = 1; t <= hp.trail_count && !found; t++)
				{
					real_point3d *p = &hp.trail[(hp.trail_next - t + 64) % 32];

					if (play_distance2d(p, &middle) >= 8.0f && fabsf(p->z - here->z) < 1.5f)
						away = *p, found = TRUE;
				}
				for (t = 0; t < 7 && !found; t++)
				{
					static real const turns[7] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f };
					real angle = atan2f(here->y - middle.y, here->x - middle.x) + turns[t];
					struct collision_result below;
					real_point3d from;
					real_vector3d down = { 0.0f, 0.0f, -2.5f };

					from.x = middle.x + 8.5f * cosf(angle), from.y = middle.y + 8.5f * sinf(angle), from.z = here->z + 1.0f;
					if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from, &down,
						unit, &below) && below.point.z > here->z - 1.0f && scenario_leaf_index_from_point(&from) != NONE)
					{
						away = below.point, away.z += 0.1f, found = TRUE;
					}
				}
				if (found)
				{
					snprintf(text, sizeof(text), "8 units from %s, where %s's held step comes (its event to come)", volume_name(held_volume), held_script);
					goal_set(GOAL_POINT, 200000 + held_volume, &away, text);
					return;
				}
			}
		}
	}
	/* (a trigger volume: an encounter's own before the mission thread's, the nearest first, the encounter in play's first) */
	for (k = 0; k < count; k++)
	{
		real_point3d middle;
		real score;
		char const *script = scripts[k] ? scripts[k] : "";
		int number = encounter_number(script);

		boolean inside;

		if (volumes[k] < 0 || volumes[k] >= scenario->trigger_volumes.count || script_is_housekeeping(script) ||
			given_up(GOAL_VOLUME, volumes[k]) || volume_wait_held(script, volume_name(volumes[k])))
			continue;
		if (held_script && strcmp(script, held_script) && wait_age(script) >= wait_age(held_script))
			continue;
		if (volume_wait_negated(script, volume_name(volumes[k])))
			continue;
		/* (one he stands in, its wait not yet met - something else in it to come: 01b's bulkhead waits for the blast too -:
		he stays there first, 20 s, before he goes elsewhere; before, he walked between it and the next for good) */
		inside = scenario_trigger_volume_test_object(volumes[k], unit);
		/* (a later encounter's volume only once the mission has stood still a minute: a player plays the fight in front of
		him - 03a's walker left e1's rooftop for e3's door) */
		if (number > hp.encounter_in_play && hp.encounter_in_play < 1000 && now_tick() - hp.beat_time < 1800)
			continue;
		/* (the same for threads named by area: a later area's volume while an earlier area's thread waits on its own
		volume, only once the mission has stood still a minute - 01b wakes arm_mission and atr1_mission together, and the
		walker went to the atrium's floor past the armory. HALO_H2_PLAY_AREA_ORDER_OLD=1: as before) */
		if (!getenv("HALO_H2_PLAY_AREA_ORDER_OLD") && hp.encounter_in_play >= 1000 && now_tick() - hp.beat_time < 1800 &&
			area_story_index(script) >= 0)
		{
			long mine = area_story_index(script), j;
			boolean earlier = FALSE;

			for (j = 0; j < count && !earlier; j++)
			{
				long theirs = scripts[j] ? area_story_index(scripts[j]) : -1;

				if (theirs >= 0 && theirs < mine && volumes[j] >= 0 && volumes[j] < scenario->trigger_volumes.count &&
					!given_up(GOAL_VOLUME, volumes[j]) && !volume_wait_negated(scripts[j], volume_name(volumes[j])))
					earlier = TRUE;
			}
			/* (or on a squad still living: 01b's elevator room's Covenant on its balconies, and the lever room's volume
			down the stairs) */
			if (hold(earlier || area_squad_pending(unit, here, mine) || earlier_area_just_placed(mine, script)))
				continue;
		}
		/* (the mission thread's volume - the next area's way in - while an area thread waits for him near an object: the area
		first - 01b's lever room waits for him at the gun elevator's door, the gun room's volume is that elevator's way down) */
		if (!getenv("HALO_H2_PLAY_AREA_ORDER_OLD") && hp.encounter_in_play >= 1000 && !strncmp(script, "mission", 7))
		{
			short names[32];
			char kinds[32];
			real values[32];
			char const *object_scripts[32];
			long objects = hs_runtime_waited_object_values(names, kinds, values, object_scripts, 32), j;
			boolean near_first = FALSE;

			for (j = 0; j < objects && !near_first; j++)
			{
				long object = kinds[j] == 3 && object_scripts[j] && area_story_index(object_scripts[j]) >= 0 ?
					object_index_from_name_index(names[j]) : NONE;

				if (object != NONE && object_try_and_get(object) && !given_up(GOAL_POINT, object))
					near_first = TRUE;
			}
			if (hold(near_first || area_squad_pending(unit, here, -1) || earlier_area_just_placed(0x7fffffff, script)))
				continue;
		}
		volume_middle_here(volumes[k], &middle);
		score = (inside ? -1000.0f : 0.0f) + sqrtf(distance_squared3d(&middle, here)) + (!strncmp(script, "mission", 7) ? 400.0f : 0.0f) +
			/* (half a unit for each second the thread has waited on it, at most 300) */
			(real)MIN(wait_age(script), 600L * 30L) / 60.0f +
			(scenario_leaf_index_from_point(&middle) == NONE ? 2000.0f : 0.0f) +
			(number > hp.encounter_in_play && hp.encounter_in_play < 1000 ? 60.0f * (real)(number - hp.encounter_in_play) : 0.0f);
		if (score < best_score)
			best_score = score, best = k;
	}
	if (best != NONE)
	{
		real_point3d middle;

		volume_middle_here(volumes[best], &middle);
		/* (in another BSP: the switch volume toward it first) */
		if (scenario_leaf_index_from_point(&middle) == NONE)
		{
			long via = switch_volume_toward(&middle, NONE);

			if (via != NONE)
			{
				real_point3d at;

				volume_middle(via, &at);
				snprintf(text, sizeof(text), "toward %s (another BSP), which %s waits for", volume_name(volumes[best]), scripts[best]);
				goal_set(GOAL_SWITCH, via, &at, text);
				return;
			}
		}
		snprintf(text, sizeof(text), "%s, which %s waits for", volume_name(volumes[best]), scripts[best]);
		goal_set(GOAL_VOLUME, volumes[best], &middle, text);
		hp.goal_wait_age = wait_age(scripts[best]);
		hp.goal_encounter = encounter_number(scripts[best]);
		hp.goal_mission = scripts[best] && !strncmp(scripts[best], "mission", 7);
		return;
	}
	/* (a structure BSP a script waits for: its switch volume; not while the step in front of him is held) */
	for (k = 0; k < count && !held_script; k++)
	{
		short wanted = (short)(-2 - volumes[k]);
		long via;

		if (volumes[k] > -2 || volumes[k] <= -100 || wanted == global_structure_bsp_index_get() || !scripts[k] || !scripts[k][0] ||
			script_is_housekeeping(scripts[k]))
			continue;
		/* (the mission thread's next BSP while an area's fight is on: the fight first - 01b's walker was put through to the
		dock's BSP with the atrium's and the tram's threads still waiting) */
		if (hp.encounter_in_play >= 1000 && !strncmp(scripts[k], "mission", 7) && !getenv("HALO_H2_PLAY_AREA_ORDER_OLD") &&
			hold(area_squad_pending(unit, here, -1) || earlier_area_just_placed(0x7fffffff, scripts[k])))
			continue;
		via = switch_volume_toward(here, wanted);
		if (via != NONE)
		{
			real_point3d at;

			volume_middle(via, &at);
			snprintf(text, sizeof(text), "%s, toward BSP %d, which %s waits for", volume_name(via), (int)wanted, scripts[k]);
			goal_set(GOAL_SWITCH, via, &at, text);
			return;
		}
	}
	/* (an object value: a device's position, a group's control, an object to be near or to destroy) */
	{
		short names[32];
		char kinds[32];
		real values[32];
		char const *object_scripts[32];
		long objects = hs_runtime_waited_object_values(names, kinds, values, object_scripts, 32), n;

		for (n = 0; n < objects; n++)
		{
			long object = NONE;
			real_point3d at;

			if (script_is_housekeeping(object_scripts[n]))
				continue;
			if (kinds[n] == 4)
			{
				if (names[n] < 0 || names[n] >= scenario->cutscene_flags.count || given_up(GOAL_POINT, 100000 + names[n]))
					continue;
				memcpy(&at, (unsigned char const *)xbox_pointer(scenario->cutscene_flags.address) + 0x5C * names[n] + 0x24, sizeof(at));
				snprintf(text, sizeof(text), "a flag %s waits for him within %.1f of", object_scripts[n], (double)values[n]);
				goal_set(GOAL_POINT, 100000 + names[n], &at, text);
				return;
			}
			if (kinds[n] == 2)
			{
				struct object_iterator iterator;
				struct object_datum *control;
				real best_d = 1.0e12f;

				object = NONE;
				object_iterator_new(&iterator, _object_mask_control, 0);
				while ((control = object_iterator_next(&iterator)) != NULL)
				{
					real d = distance_squared3d(&control->object.position, here);

					/* (an unpowered control - no use offered: 01a's zapper switch before its prompt - is no goal yet) */
					if (((struct device_datum *)control)->device.position_group_index == names[n] && d < best_d &&
						!given_up(GOAL_DEVICE, iterator.index) && device_can_change_position(iterator.index))
						best_d = d, object = iterator.index;
				}
				if (object == NONE)
					continue;
				object_get_origin(object, &at);
				snprintf(text, sizeof(text), "the control of device group %d, which %s waits for", (int)names[n], object_scripts[n]);
				goal_set(GOAL_DEVICE, object, &at, text);
				return;
			}
			object = object_index_from_name_index(names[n]);
			if (object == NONE || !object_try_and_get(object))
				continue;
			object_get_origin(object, &at);
			if (kinds[n] == 3 && !given_up(GOAL_POINT, object))
			{
				snprintf(text, sizeof(text), "%s, which %s waits for him within %.1f of", tag_get_name(object_get(object)->definition_index),
					object_scripts[n], (double)values[n]);
				goal_set(GOAL_POINT, object, &at, text);
				return;
			}
			/* (a machine a control works - 05a's da_bridge and its da_bridge_switch -: the control, at any distance) */
			if (kinds[n] == 1 && !getenv("HALO_H2_PLAY_CONTROLS_OLD") && now_tick() - hp.beat_time > 150 && control_goal(here, 400.0f))
				return;
			/* (a door or a switch, not a tram or a Scarab: an object that big is no place to walk to) */
			if (kinds[n] == 1 && !given_up(GOAL_DEVICE, object) && now_tick() - hp.beat_time > 150 &&
				object_get(object)->object.bounding_sphere_radius < 5.0f)
			{
				snprintf(text, sizeof(text), "%s, whose position %.2f %s waits for", tag_get_name(object_get(object)->definition_index),
					(double)values[n], object_scripts[n]);
				goal_set(GOAL_DEVICE, object, &at, text);
				return;
			}
			if (kinds[n] == 0 && !given_up(GOAL_TARGET, object) && object_alive(object))
			{
				snprintf(text, sizeof(text), "%s, which %s waits to be destroyed", tag_get_name(object_get(object)->definition_index),
					object_scripts[n]);
				goal_set(GOAL_TARGET, object, &at, text);
				return;
			}
		}
	}
	/* (an object a script waits to lose its shield or its health - 06a's piston, (<= (object_get_shield piston) 0) -: shot) */
	{
		int w;

		for (w = 0; w < wait_text_count; w++)
		{
			static char const *const patterns[] = { "(<= (object_get_shield ", "(<= (object_get_health " };
			int k;

			if (script_is_housekeeping(wait_texts[w].script))
				continue;
			for (k = 0; k < 2; k++)
			{
				char const *at = strstr(wait_texts[w].text, patterns[k]);
				long constant, object;

				if (!at || sscanf(at + strlen(patterns[k]), "%ld", &constant) != 1)
					continue;
				object = object_index_from_name_index((short)(constant & 0xFFFF));
				if (object == NONE || !object_try_and_get(object) || given_up(GOAL_TARGET, object) ||
					(k == 0 ? object_get(object)->object.shield_vitality : object_get(object)->object.body_vitality) <= 0.0f)
					continue;
				{
					real_point3d at_point;

					object_get_origin(object, &at_point);
					snprintf(text, sizeof(text), "%s, whose %s %s waits to be spent", tag_get_name(object_get(object)->definition_index),
						k == 0 ? "shield" : "health", wait_texts[w].script[0] ? wait_texts[w].script : "a script");
					goal_set(GOAL_TARGET, object, &at_point, text);
					return;
				}
			}
		}
	}
	/* (the enemy squads a script waits to be few, 8 s on: toward the nearest) */
	if (now_tick() - hp.beat_time > 240)
	{
		long ai[32];
		char const *ai_scripts[32];
		long waited = hs_runtime_waited_ai(ai, ai_scripts, 32), n;
		/* (a level with threads named by area: the nearest squad of them all, not the first listed - 01b's walker went from
		the elevator room after the hangar's last Elite, 66 units off behind a shut door. HALO_H2_PLAY_AREA_ORDER_OLD=1: the
		first) */
		boolean nearest_of_all = hp.encounter_in_play >= 1000 && !getenv("HALO_H2_PLAY_AREA_ORDER_OLD");
		long best = NONE;
		real best_d = 1.0e12f;
		real_point3d best_at;

		for (n = 0; n < waited; n++)
		{
			long nearest;
			real_point3d at;
			char squad[32];

			if (script_is_housekeeping(ai_scripts[n]) ||
				h2_ai_play_living(ai[n], here, &nearest, &at, squad, sizeof(squad)) <= 0 || nearest == NONE ||
				!game_team_is_enemy(object_get(unit)->object.owner_team_index, object_get(nearest)->object.owner_team_index) ||
				given_up(GOAL_SQUAD, nearest))
				continue;
			if (nearest_of_all)
			{
				if (distance_squared3d(&at, here) < best_d)
				{
					best_d = distance_squared3d(&at, here), best = nearest, best_at = at;
					snprintf(text, sizeof(text), "squad %s, which %s waits to be few", squad, ai_scripts[n] && ai_scripts[n][0] ? ai_scripts[n] : "a command script");
				}
				continue;
			}
			snprintf(text, sizeof(text), "squad %s, which %s waits to be few", squad, ai_scripts[n] && ai_scripts[n][0] ? ai_scripts[n] : "a command script");
			goal_set(GOAL_SQUAD, nearest, &at, text);
			return;
		}
		if (best != NONE)
		{
			goal_set(GOAL_SQUAD, best, &best_at, text);
			return;
		}
	}
	/* (after 30 s standing still) */
	if (holds_used && !holds_off && now_tick() - hp.beat_time > 900)
	{
		holds_off = TRUE;
		choose(unit, here);
		holds_off = holds_used = FALSE;
		return;
	}
	if (hp.goal_kind != GOAL_NONE && hp.goal_kind != GOAL_ENEMY)
		h2_run_log("play", "goal: none (nothing he can walk to is waited for)");
	if (hp.goal_kind != GOAL_ENEMY)
		hp.goal_kind = GOAL_NONE;
	}
}

/* (a stall) each sleeping script's wait */
static void stall_wait(char const *script, char const *condition, char const *stand_ins, void *data)
{
	long *listed = (long *)data;

	if ((*listed)++ >= 30)
		return;
	h2_run_log("play", "stall #%ld:   %s waits for %.900s%s%s", hp.stalls, script && script[0] ? script : "(a command script)", condition,
		stand_ins[0] ? " -- stand-ins here: " : "", stand_ins);
}

static void stall_log(real_point3d const *here, boolean again)
{
	long listed = 0;

	if (!again)
		hp.stalls++;
	h2_run_log("play", "stall #%ld%s: no beat for %ld s; the player at %.1f %.1f %.1f (BSP %d), goal %s (%s)", hp.stalls, again ? " (still)" : "",
		(now_tick() - hp.beat_time) / 30, here->x, here->y, here->z, (int)global_structure_bsp_index_get(), goal_names[hp.goal_kind],
		hp.goal_kind != GOAL_NONE ? hp.goal_text : "-");
	hs_runtime_play_waits(stall_wait, &listed);
	h2_run_log("play", "stall #%ld: %ld sleeping waits", hp.stalls, listed);
}

/* (every 30 s) where he is, his goal, the sides near him */
static void census(long unit, real_point3d const *here)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short team = object_get(unit)->object.owner_team_index;
	long enemies = 0, enemies_near = 0, allies = 0, allies_near = 0;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		boolean near;

		if (iterator.index == unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		near = distance_squared3d(&object->object.position, here) < 15.0f * 15.0f;
		if (game_team_is_enemy(team, object->object.owner_team_index))
			enemies++, enemies_near += near;
		else
			allies++, allies_near += near;
	}
	h2_run_log("play", "census: at %.1f %.1f %.1f BSP %d, body %.2f shield %.2f%s; goal %s (%s); enemies %ld (%ld within 15), allies %ld (%ld within 15)",
		here->x, here->y, here->z, (int)global_structure_bsp_index_get(), object_get(unit)->object.body_vitality,
		object_get(unit)->object.shield_vitality, object_get(unit)->object.parent_object_index != NONE ? ", in a vehicle" : "",
		goal_names[hp.goal_kind], hp.goal_kind != GOAL_NONE ? hp.goal_text : "-", enemies, enemies_near, allies, allies_near);
}

/* the vehicles within 40 units: where, how fast, who sits in which seat (the player, or an AI unit of which
team) - with the census, or every 10 s under HALO_H2_PLAY_VEHICLES=1 (06b's Spectre: retail's allied Elite drives it) */
static void vehicles_log(long unit, real_point3d const *here)
{
	struct object_iterator iterator;
	struct object_datum *vehicle;
	int listed = 0;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((vehicle = object_iterator_next(&iterator)) != NULL && listed < 8)
	{
		struct object_iterator riders;
		struct object_datum *rider;
		char text[256];
		int at = 0;
		long vehicle_index = iterator.index;

		if (distance_squared3d(&vehicle->object.position, here) > 40.0f * 40.0f)
			continue;
		listed++;
		text[0] = 0;
		object_iterator_new(&riders, _object_mask_unit, 0);
		while ((rider = object_iterator_next(&riders)) != NULL && at < (int)sizeof(text) - 64)
		{
			if (rider->object.parent_object_index != vehicle_index)
				continue;
			at += snprintf(text + at, sizeof(text) - (size_t)at, " seat %d: %s (team %d)", (int)((struct unit_datum *)rider)->unit.parent_seat_index,
				riders.index == unit ? "the player" : strrchr(tag_get_name(rider->definition_index), '\\') ?
				strrchr(tag_get_name(rider->definition_index), '\\') + 1 : tag_get_name(rider->definition_index), (int)rider->object.owner_team_index);
		}
		h2_run_log("play", "vehicle: %s at %.1f %.1f %.1f, %.1f units off, speed %.2f;%s", tag_get_name(vehicle->definition_index),
			vehicle->object.position.x, vehicle->object.position.y, vehicle->object.position.z,
			sqrtf(distance_squared3d(&vehicle->object.position, here)), magnitude3d(&vehicle->object.translational_velocity) * 30.0f,
			text[0] ? text : " nobody in it");
	}
}

/* a BSP change: distinct seams and flip-backs */
static void bsp_changed(short from, short to)
{
	int k;
	boolean flip = from == to ? FALSE : (hp.last_from == to && now_tick() - hp.last_change_time < 150);

	hp.bsp_changes++;
	hp.flip_backs += flip;
	for (k = 0; k < hp.seam_count && !(hp.seams_from[k] == from && hp.seams_to[k] == to); k++)
		;
	if (k == hp.seam_count && hp.seam_count < SEAMS && !flip)
	{
		hp.seams_from[hp.seam_count] = from;
		hp.seams_to[hp.seam_count++] = to;
	}
	h2_run_log("play", "bsp: %d -> %d at tick %ld%s%s", (int)from, (int)to, now_tick(), flip ? " (a flip-back within 5 s)" : "",
		k == hp.seam_count - 1 && !flip ? " (a new seam)" : "");
	hp.last_from = from;
	hp.last_change_time = now_tick();
}

/* the tick a run stops counting as walked: its first nav assist, deathless tick or fall (-1: none) */
static long h2_play_walked_until(void)
{
	long until = -1;

	if (hp.first_assist != NONE)
		until = hp.first_assist;
	if (hp.first_deathless != NONE && (until < 0 || hp.first_deathless < until))
		until = hp.first_deathless;
	if (hp.first_fall != NONE && (until < 0 || hp.first_fall < until))
		until = hp.first_fall;
	return until;
}

void h2_play_summary(char const *why)
{
	char seams[400];
	int k, used = 0;

	if (!hp.on)
		return;
	seams[0] = 0;
	for (k = 0; k < hp.seam_count && used < (int)sizeof(seams) - 16; k++)
		used += snprintf(seams + used, sizeof(seams) - used, " %d>%d", (int)hp.seams_from[k], (int)hp.seams_to[k]);
	h2_run_log("play", "summary (%s): game %ld s; stalls %ld, forced waits 0, nav assists %ld, stuck %ld, goals given up %ld, deaths %ld, "
		"reverts %ld, falls %ld, deathless from tick %ld; BSP changes %ld (flip-backs %ld), distinct seams %d:%s; boardings %ld, action presses %ld, jumps %ld, "
		"grenades %ld, melees %ld; routes %ld (none %ld, by the engine's search %ld)", why, (now_tick() - hp.start) / 30, hp.stalls, hp.nav_assists, hp.stuck, hp.gave_up,
		hp.deaths, hp.reverts, hp.falls, hp.deathless_on ? hp.deathless_since : -1L, hp.bsp_changes, hp.flip_backs, hp.seam_count, seams, hp.boardings, hp.presses, hp.jumps, hp.grenades,
		hp.melees, hp.routes, hp.route_none, hp.engine_routes);
	h2_run_log("play", "summary (%s): mortal %ld s, deathless %ld s, forced reverts (deathless falls) %ld; walked until tick %ld (first nav assist %ld, "
		"first deathless %ld, first fall %ld; -1 none); steps refused at a drop %ld; backed off to recharge %ld", why, hp.mortal_ticks / 30, hp.deathless_ticks / 30, hp.forced_reverts,
		h2_play_walked_until(), hp.first_assist, hp.first_deathless, hp.first_fall, hp.drop_refusals, hp.retreats);
}

/* (the tutorial's tests) the buttons a waited player_action_test wants */
static int action_test_buttons(real *rx, real *ry, real *lx, real *ly)
{
	static struct { char const *text; int buttons; float rx, ry, lx, ly; } const tests[] =
	{
		{ "player_action_test_jump", PAD_JUMP, 0, 0, 0, 0 },
		{ "player_action_test_primary_trigger", PAD_FIRE, 0, 0, 0, 0 },
		{ "player_action_test_grenade_trigger", PAD_GRENADE, 0, 0, 0, 0 },
		{ "player_action_test_melee", PAD_MELEE, 0, 0, 0, 0 },
		{ "player_action_test_action", PAD_ACTION, 0, 0, 0, 0 },
		{ "player_action_test_accept", PAD_JUMP, 0, 0, 0, 0 },
		{ "player_action_test_back", 0, 0, 0, 0, 0 },
		{ "player_action_test_zoom", 32, 0, 0, 0, 0 },
		{ "player_action_test_rotate_weapons", 64, 0, 0, 0, 0 },
		{ "player_action_test_rotate_grenades", 512, 0, 0, 0, 0 },
		{ "player_action_test_vision_trigger", 256, 0, 0, 0, 0 },
		{ "player_action_test_lookstick_forward", 0, 0, 1, 0, 0 },
		{ "player_action_test_lookstick_backward", 0, 0, -1, 0, 0 },
		{ "player_action_test_look_relative_up", 0, 0, 1, 0, 0 },
		{ "player_action_test_look_relative_down", 0, 0, -1, 0, 0 },
		{ "player_action_test_look_relative_left", 0, -1, 0, 0, 0 },
		{ "player_action_test_look_relative_right", 0, 1, 0, 0, 0 },
		{ "player_action_test_look_relative_all", 0, 1, 1, 0, 0 },
		{ "player_action_test_move_relative_all", 0, 0, 0, 1, 1 },
		/* (the look training's up/down by the right stick, held - main.c's harness wrote the pitch before) */
		{ "player0_looking_up", 0, 0, 1, 0, 0 },
		{ "player0_looking_down", 0, 0, -1, 0, 0 },
	};
	int k;

	for (k = 0; k < (int)NUMBEROF(tests); k++)
	{
		if (waits_text(tests[k].text))
		{
			if (k >= 11 && k <= 17 && tests[k].rx == 1 && tests[k].ry == 1)
			{
				/* (every direction in turn) */
				int turn = (int)((now_tick() / 20) % 4);

				*rx = turn == 0 ? 1.0f : turn == 2 ? -1.0f : 0.0f;
				*ry = turn == 1 ? 1.0f : turn == 3 ? -1.0f : 0.0f;
			}
			else if (k == 18)
			{
				int turn = (int)((now_tick() / 20) % 4);

				*lx = turn == 0 ? 1.0f : turn == 2 ? -1.0f : 0.0f;
				*ly = turn == 1 ? 1.0f : turn == 3 ? -1.0f : 0.0f;
			}
			else
				*rx = tests[k].rx, *ry = tests[k].ry, *lx = tests[k].lx, *ly = tests[k].ly;
			/* (HALO_H2_PLAY_LOOK_INVERTED=1, a test: asked to look up or down he pushes the stick the other way, as
			a player who wants the look inverted does - the look training sets the invert from it) */
			if (k >= 19 && getenv("HALO_H2_PLAY_LOOK_INVERTED") && atoi(getenv("HALO_H2_PLAY_LOOK_INVERTED")))
				*ry = -*ry;
			return tests[k].buttons | 0x10000;
		}
	}
	return 0;
}

/* a door met at a stuck: the scripts' device_ calls that name it */
static struct { short name; char text[400]; int at; } door_calls;

static void door_call(char const *function, short name_index, void *data)
{
	(void)data;
	if (name_index == door_calls.name && door_calls.at < (int)sizeof(door_calls.text) - 48 && !strstr(door_calls.text, function))
		door_calls.at += snprintf(door_calls.text + door_calls.at, sizeof(door_calls.text) - (size_t)door_calls.at, " %s", function);
}

/* the machines within 5 units of him at a stuck: name, place, position, power, whether it opens by itself for
him, and the scripts' calls that name it */
static void doors_log(long unit, real_point3d const *here)
{
	struct object_iterator iterator;
	struct object_datum *object;
	struct scenario *scenario = global_scenario_get();
	int logged = 0;

	object_iterator_new(&iterator, _object_mask_machine, 0);
	while ((object = object_iterator_next(&iterator)) != NULL && logged < 4)
	{
		struct machine_datum *machine = (struct machine_datum *)object;
		short name = object->object.name_index;
		char const *name_text = name >= 0 && name < scenario->object_names.count ?
			TAG_BLOCK_GET_ELEMENT(&scenario->object_names, name, struct scenario_object_name)->name : "(unnamed)";

		if (distance_squared3d(&object->object.position, here) > 25.0f || iterator.index == unit)
			continue;
		memset(&door_calls, 0, sizeof(door_calls));
		door_calls.name = name;
		if (name >= 0)
			hs_runtime_play_device_calls(door_call, NULL);
		h2_run_log("play", "door: %s %s at %.1f %.1f %.1f, %.1f units off: position %.2f, power %.2f, group %d, %s, %s; the scripts name it in:%s",
			name_text, tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
			sqrtf(distance_squared3d(&object->object.position, here)), machine->device.position, machine->device.power,
			(int)machine->device.position_group_index,
			TEST_FLAG(machine->machine.flags, _machine_does_not_operate_automatically_bit) ? "does not open by itself" : "opens by itself (automatic)",
			device_can_change_position(iterator.index) ? "can change" : "cannot change now", door_calls.text[0] ? door_calls.text : " nothing");
		logged++;
	}
}

/* (a closed door the scripts open - a named machine, not automatic, within 1.5 units of him: the area assist does not put him
past it - 01b's door into the lever room opens once the elevator's Covenant are down, and the walker was put in early) */
static boolean closed_script_door_near(long unit, real_point3d const *here)
{
	struct object_iterator iterator;
	struct object_datum *object;

	object_iterator_new(&iterator, _object_mask_machine, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct machine_datum *machine = (struct machine_datum *)object;

		if (iterator.index != unit && object->object.name_index >= 0 && distance_squared3d(&object->object.position, here) < 2.25f &&
			machine->device.position < 0.05f && TEST_FLAG(machine->machine.flags, _machine_does_not_operate_automatically_bit))
			return TRUE;
	}
	return FALSE;
}

static void probe_floor(long unit, real_point3d const *point, char const *what)
{
	struct collision_result collision;
	real_point3d from = *point;
	real_vector3d down = { 0.0f, 0.0f, -50.0f };

	from.z += 0.5f;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from, &down, unit, &collision))
		h2_run_log("play", "probe: %s %.1f %.1f %.1f: structure floor at z %.2f (surface %ld, material %d, normal z %.2f)%s", what, point->x, point->y,
			point->z, collision.point.z, collision.surface_index, (int)collision.material_index, collision.plane.n.k,
			scenario_leaf_index_from_point(point) == NONE ? "; the point is outside the BSP" : "");
	else
		h2_run_log("play", "probe: %s %.1f %.1f %.1f: no structure floor within 50 under it%s", what, point->x, point->y, point->z,
			scenario_leaf_index_from_point(point) == NONE ? "; the point is outside the BSP" : "");
	if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
		FLAG(_collision_test_objects_controls_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from, &down,
		unit, &collision) && collision.type == _collision_result_object && object_try_and_get(collision.object_index))
		h2_run_log("play", "probe: %s: an object's floor at z %.2f: %s", what, collision.point.z, tag_get_name(object_get(collision.object_index)->definition_index));
	/* (and with back faces too: a mirrored instance's floor faces down) */
	if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
		FLAG(_collision_test_back_facing_surfaces_bit), &from, &down, unit, &collision) && collision.type == _collision_result_object &&
		object_try_and_get(collision.object_index))
		h2_run_log("play", "probe: %s: an object's BACK face under it at z %.2f: %s", what, collision.point.z,
			tag_get_name(object_get(collision.object_index)->definition_index));
}

static void probe_log(long unit)
{
	char const *setting = getenv("HALO_H2_PLAY_PROBE");

	while (setting && *setting)
	{
		real_point3d point;
		float r;
		struct object_iterator iterator;
		struct object_datum *object;
		int listed = 0;

		if (sscanf(setting, " %f %f %f %f", &point.x, &point.y, &point.z, &r) != 4)
			break;
		probe_floor(unit, &point, "point");
		{
			real floor_z = 0.0f;
			long sector = h2_ai_play_sector_at(&point, &floor_z);

			if (sector != NONE)
				h2_run_log("play", "probe: point %.1f %.1f %.1f: mesh sector %ld, its floor at z %.2f", point.x, point.y, point.z, sector, floor_z);
			else
				h2_run_log("play", "probe: point %.1f %.1f %.1f: no mesh sector", point.x, point.y, point.z);
		}
		object_iterator_new(&iterator, 0xFFFFFFFFUL, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && listed < 24)
		{
			struct object_definition *definition = object_definition_get(object->definition_index);

			if (distance_squared3d(&object->object.bounding_sphere_center, &point) > r * r)
				continue;
			listed++;
			h2_run_log("play", "probe: near %.1f %.1f %.1f: %s (type %d) at %.1f %.1f %.1f, radius %.1f, collision model %s; forward %.2f %.2f %.2f up %.2f %.2f %.2f scale %.2f",
				point.x, point.y, point.z, tag_get_name(object->definition_index), (int)object->object.type, object->object.position.x, object->object.position.y,
				object->object.position.z, object->object.bounding_sphere_radius, definition->object.collision_model.index != NONE ? "yes" : "none",
				object->object.forward.i, object->object.forward.j, object->object.forward.k, object->object.up.i, object->object.up.j, object->object.up.k,
				object->object.scale);
		}
		setting = strchr(setting, ';');
		if (setting)
			setting++;
	}
	/* (HALO_H2_PLAY_PROBE_SECTORS="n n ...": each mesh sector's flags, links and hops - why a route does not cross) */
	setting = getenv("HALO_H2_PLAY_PROBE_SECTORS");
	while (setting && *setting)
	{
		void h2_ai_play_sector_log(long sector);
		char *end;
		long sector = strtol(setting, &end, 10);

		if (end == setting)
			break;
		h2_ai_play_sector_log(sector);
		setting = end;
	}
	/* (HALO_H2_PLAY_PROBE_ROUTES="x y z x y z; ...": the walker's route between each pair, and whether the foot
	rules found it or only the old rule) */
	setting = getenv("HALO_H2_PLAY_PROBE_ROUTES");
	while (setting && *setting)
	{
		extern long h2_ai_play_route_loose;
		real_point3d a, b, out[64];
		unsigned char kinds[64];
		long loose = h2_ai_play_route_loose;
		short count, k;
		char line[900];
		int used = 0;

		if (sscanf(setting, " %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) != 6)
			break;
		count = h2_ai_play_route(&a, &b, out, 64, kinds);
		line[0] = 0;
		for (k = 0; k < count && used < (int)sizeof(line) - 40; k++)
			used += snprintf(line + used, sizeof(line) - used, " %.1f,%.1f,%.1f%s", out[k].x, out[k].y, out[k].z, kinds[k] ? "J" : "");
		h2_run_log("play", "probe: route %.1f %.1f %.1f to %.1f %.1f %.1f: %d points%s:%s", a.x, a.y, a.z, b.x, b.y, b.z, (int)count,
			h2_ai_play_route_loose != loose ? " (the old rule only)" : "", line);
		setting = strchr(setting, ';');
		if (setting)
			setting++;
	}
	setting = getenv("HALO_H2_PLAY_PROBE_VOLUMES");
	while (setting && *setting)
	{
		size_t length;
		long v;

		while (*setting == ' ')
			setting++;
		length = strcspn(setting, " ");
		if (!length)
			break;
		v = volume_by_name(setting, length);
		if (v != NONE)
		{
			struct scenario_trigger_volume *volume = volume_get(v);
			real_point3d middle;

			volume_middle(v, &middle);
			h2_run_log("play", "probe: volume %s: corner %.1f %.1f %.1f, extents %.1f %.1f %.1f, forward %.2f %.2f %.2f, up %.2f %.2f %.2f; middle %.1f %.1f %.1f",
				volume->name, volume->position.x, volume->position.y, volume->position.z, volume->extents.i, volume->extents.j, volume->extents.k,
				volume->forward.i, volume->forward.j, volume->forward.k, volume->up.i, volume->up.j, volume->up.k, middle.x, middle.y, middle.z);
			probe_floor(unit, &middle, volume->name);
		}
		setting += length;
	}
}

/* ---------- the device census (HALO_H2_PLAY_DEVICES=1) */

static unsigned char device_named_by_scripts[4096];

static void device_call(char const *function, short name_index, void *data)
{
	(void)function;
	(void)data;
	if (name_index >= 0 && name_index < (short)sizeof(device_named_by_scripts))
		device_named_by_scripts[name_index] = 1;
}

/* rays along one of a device's axes (0 forward, 1 side) through a grid across its middle - 5 offsets across, at 0.15,
0.3, 0.45 and 0.6 world units over its base (a Spartan's height) -: how many of the 20 meet it. A doorway's axis is the
one whose rays a shut door stops and an open one lets through */
static int device_rays(long device, int axis)
{
	struct object_datum *object = object_get(device);
	real r = MAX(object->object.bounding_sphere_radius, 0.5f);
	real_vector3d direction, across;
	int hits = 0, h, o;

	if (axis == 0)
		direction = object->object.forward;
	else
		cross_product3d(&object->object.up, &object->object.forward, &direction);
	cross_product3d(&object->object.up, &direction, &across);
	for (h = 1; h <= 4; h++)
	{
		for (o = -2; o <= 2; o++)
		{
			struct collision_result collision;
			real_point3d from = object->object.position;
			real_vector3d line;
			real lateral = 0.12f * r * (real)o;

			from.z += 0.15f * (real)h;
			from.x += across.i * lateral - direction.i * 1.3f * r;
			from.y += across.j * lateral - direction.j * 1.3f * r;
			line.i = direction.i * 2.6f * r, line.j = direction.j * 2.6f * r, line.k = direction.k * 2.6f * r;
			if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) |
				FLAG(_collision_test_objects_controls_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_back_facing_surfaces_bit), &from, &line, NONE, &collision) &&
				collision.type == _collision_result_object && collision.object_index == device)
				hits++;
		}
	}
	return hits;
}

/* a device put at a position now: through its position group, or (none: an automatic door's, a Scarab's) its own - as
h2_scripts.c's scripts move one */
void h2_object_sleep_wake(long object_index);

static void census_position_set(long device_index, real position)
{
	struct device_datum *device = device_get(device_index);

	h2_object_sleep_wake(device_index);
	if (device->device.position_group_index != NONE)
		device_set_actual_position(device_index, position);
	else
	{
		device->device.position = position;
		device->device.position_velocity = 0.0f;
		device->device.flags |= FLAG(2);
	}
}

static struct
{
	long devices[512];
	short names[512];
	int count, index, phase;
	long phase_time;
	real start_position;
	boolean could_change;
	real power;
	int rays[2][2];
	real position[2];
	real_point3d centre[2];
} hd;

/* the census: each machine (its rays shut and open, positions forced: device_set_actual_position, as a script's _immediate)
and control (its power, position, group), and the scripts' device names */
static void devices_census_update(void)
{
	struct scenario *scenario = global_scenario_get();

	if (!hp.census_done)
	{
		struct object_iterator iterator;
		struct object_datum *object;
		long calls, machines = 0, controls = 0, named = 0, k;

		if (now_tick() - hp.start < 60)
			return;
		hp.census_done = TRUE;
		memset(device_named_by_scripts, 0, sizeof(device_named_by_scripts));
		calls = hs_runtime_play_device_calls(device_call, NULL);
		for (k = 0; k < (long)sizeof(device_named_by_scripts); k++)
			named += device_named_by_scripts[k];
		object_iterator_new(&iterator, _object_mask_machine | _object_mask_control, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && hd.count < 512)
		{
			short name = NONE, n;

			if (strstr(tag_get_name(object->definition_index), "klaxon") || strstr(tag_get_name(object->definition_index), "light"))
				continue;
			for (n = 0; n < scenario->object_names.count && n < (short)sizeof(device_named_by_scripts); n++)
				if (object_index_from_name_index(n) == iterator.index)
				{
					name = n;
					break;
				}
			machines += object->object.type == _object_type_machine;
			controls += object->object.type == _object_type_control;
			hd.devices[hd.count] = iterator.index;
			hd.names[hd.count++] = name;
		}
		h2_run_log("play", "devices: %ld machines and %ld controls made (lights and klaxons left out); the scripts' device_ calls %ld, naming %ld objects",
			machines, controls, calls, named);
		hd.index = 0;
		hd.phase = 0;
		return;
	}
	if (hd.index >= hd.count)
	{
		if (hd.index == hd.count)
		{
			hd.index++;
			h2_run_log("play", "devices: done");
			h2_play_summary("devices done");
			exit(EXIT_SUCCESS);
		}
		return;
	}
	{
		long device = hd.devices[hd.index];
		struct object_datum *object = object_try_and_get(device);
		short name = hd.names[hd.index];
		char const *name_text = name != NONE ? TAG_BLOCK_GET_ELEMENT(&scenario->object_names, name, struct scenario_object_name)->name : "(unnamed)";
		char const *named = name != NONE && device_named_by_scripts[name] ? ", named by the scripts" : "";

		if (!object || !(FLAG(object->object.type) & _object_mask_device))
		{
			hd.index++, hd.phase = 0;
			return;
		}
		if (hd.phase == 0)
		{
			hd.start_position = device_get_position(device);
			hd.power = device_get_power(device);
			hd.could_change = device_can_change_position(device);
			if (object->object.type == _object_type_control)
			{
				h2_run_log("play", "device: control %s %s at %.1f %.1f %.1f, position %.2f, power %.2f, can change %d, group %d%s", name_text,
					tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
					hd.start_position, hd.power, (int)hd.could_change, (int)((struct device_datum *)object)->device.position_group_index, named);
				hd.index++;
				return;
			}
			census_position_set(device, 0.0f);
			hd.phase = 1;
			hd.phase_time = now_tick();
			return;
		}
		/* (ten ticks on: its nodes and collision at the forced position - set again each tick, an automatic door's own
		update would shut it with no one near) */
		if (now_tick() - hd.phase_time < 10 && now_tick() >= hd.phase_time)
		{
			census_position_set(device, hd.phase == 1 ? 0.0f : 1.0f);
			return;
		}
		if (hd.phase == 1)
		{
			hd.position[0] = device_get_position(device);
			hd.rays[0][0] = device_rays(device, 0), hd.rays[0][1] = device_rays(device, 1);
			hd.centre[0] = object->object.bounding_sphere_center;
			census_position_set(device, 1.0f);
			hd.phase = 2;
			hd.phase_time = now_tick();
			return;
		}
		hd.position[1] = device_get_position(device);
		hd.rays[1][0] = device_rays(device, 0), hd.rays[1][1] = device_rays(device, 1);
		hd.centre[1] = object->object.bounding_sphere_center;
		census_position_set(device, hd.start_position);
		h2_run_log("play", "device: machine %s %s at %.1f %.1f %.1f, radius %.1f%s; starts at %.2f, power %.2f, can change %d; at 0: rays forward %d/20 "
			"side %d/20; at 1: forward %d/20 side %d/20; middle moved %.2f; read %.2f and %.2f; machine flags %x, forward %.2f %.2f %.2f", name_text, tag_get_name(object->definition_index), object->object.position.x,
			object->object.position.y, object->object.position.z, object->object.bounding_sphere_radius, named, hd.start_position, hd.power,
			(int)hd.could_change, hd.rays[0][0], hd.rays[0][1], hd.rays[1][0], hd.rays[1][1], sqrtf(distance_squared3d(&hd.centre[0], &hd.centre[1])),
			hd.position[0], hd.position[1], (unsigned)((struct machine_datum *)object)->machine.flags, object->object.forward.i, object->object.forward.j,
			object->object.forward.k);
		hd.index++;
		hd.phase = 0;
	}
}

/* ---------- the play */

void h2_play_level(char const *level)
{
	char const *setting;

	memset(&hp, 0, sizeof(hp));
	memset(&hd, 0, sizeof(hd));
	hp.on = TRUE;
	snprintf(hp.level, sizeof(hp.level), "%s", level);
	hp.start = hp.last_tick = hp.beat_time = hp.census_time = now_tick();
	hp.beats = h2_run_beats;
	setting = getenv("HALO_H2_PLAY_STALL");
	hp.stall_seconds = setting && atol(setting) > 0 ? atol(setting) : 60;
	hp.enemy = NONE;
	hp.last_grenade = hp.last_melee = hp.route_time = -100000;
	hp.bsp = global_structure_bsp_index_get();
	hp.last_from = NONE;
	hp.vehicle_wait_since = NONE;
	hp.last_exit = -100000;
	memset(hp.enemy_given_up, 0xFF, sizeof(hp.enemy_given_up));
	hp.first_assist = hp.first_deathless = hp.first_fall = NONE;
	hp.last_forced_revert = -100000;
	setting = getenv("HALO_H2_PLAY_DEATHLESS");
	hp.deathless_whole_run = setting && atoi(setting);
	if (hp.deathless_whole_run)
		hp.first_deathless = now_tick();
	if (setting && atoi(setting))
		hs_compile_and_evaluate("cheat_deathless_player 1");
	else
		hs_compile_and_evaluate("cheat_deathless_player 0");
	setting = getenv("HALO_H2_PLAY_AMMO");
	hs_compile_and_evaluate(!setting || atoi(setting) ? "cheat_infinite_ammo 1" : "cheat_infinite_ammo 0");
	h2_run_log("play", "level %s: play mode (walks, fights, presses; no teleport, no forced wait, no kill for him), deathless %s, infinite ammo %s, "
		"nav assist %s, stall after %ld s; BSP %d", level, getenv("HALO_H2_PLAY_DEATHLESS") && atoi(getenv("HALO_H2_PLAY_DEATHLESS")) ? "on" : "off",
		!setting || atoi(setting) ? "on" : "off", getenv("HALO_H2_PLAY_NAV_ASSIST") && atoi(getenv("HALO_H2_PLAY_NAV_ASSIST")) ? "on" : "off",
		hp.stall_seconds, (int)hp.bsp);
	/* every HALO_H2_PLAY_* and HALO_H2_PHANTOM_* switch given */
	{
		extern char **environ;
		char line[1200];
		int at = 0;
		char **e;

		line[0] = 0;
		for (e = environ; e && *e && at < (int)sizeof(line) - 80; e++)
			if (!strncmp(*e, "HALO_H2_PLAY_", 13) || !strncmp(*e, "HALO_H2_PHANTOM", 15) || !strncmp(*e, "HALO_H2_RUN", 11))
				at += snprintf(line + at, sizeof(line) - (size_t)at, " %.200s", *e);
		h2_run_log("play", "switches:%s", at ? line : " (none)");
		h2_run_log("play", "disclosed: aim is written into the player's desired angles (not the right stick); the look training's "
			"stick (round 2: the right stick, no pitch write); a vehicle left by holding X; cinematics skipped as a player can");
	}
}

/* main.c, mode 3: once a frame while a level plays */
void h2_play_update(void)
{
	long unit = player_unit(), now = now_tick();
	struct object_datum *object;
	real_point3d here, eye, waypoint;
	int buttons = 0;
	real lx = 0.0f, ly = 0.0f, rx = 0.0f, ry = 0.0f;
	boolean seated, in_cinematic = cinematic_in_progress(), straight = FALSE;

	if (!hp.on)
		return;
	if (getenv("HALO_H2_PLAY_DEVICES") && atoi(getenv("HALO_H2_PLAY_DEVICES")))
	{
		devices_census_update();
		return;
	}
	/* (a revert: the game time went back) */
	if (now < hp.last_tick - 1)
	{
		hp.reverts++;
		h2_run_log("play", "revert #%ld: the game went back from tick %ld to %ld", hp.reverts, hp.last_tick, now);
		/* (only a revert after a death counts: a cinematic's skip goes back to its own save too - 04a's intro skipped
		four times turned deathless on at tick 12, a6-04a) */
		if (hp.died_since_revert)
		{
			hp.reverts_here = labs(now - hp.revert_tick) < 30 ? hp.reverts_here + 1 : 1;
			hp.revert_tick = now;
		}
		hp.died_since_revert = FALSE;
		/* (for HALO_H2_PLAY_DEATHLESS_SECONDS, 60, then mortal again - left on, a fall into a pit was no death and he
		stood there for the rest of the run, on 05a, 05b and 07b) */
		if (hp.reverts_here >= 4 && !hp.deathless_on && !getenv("HALO_H2_PLAY_NEVER_DEATHLESS"))
		{
			long seconds = getenv("HALO_H2_PLAY_DEATHLESS_SECONDS") ? atol(getenv("HALO_H2_PLAY_DEATHLESS_SECONDS")) : 60;

			hp.deathless_on = TRUE;
			hp.deathless_since = now;
			hp.deathless_left = seconds * 30;
			hp.reverts_here = 0;
			if (hp.first_deathless == NONE)
				hp.first_deathless = now;
			hs_compile_and_evaluate("cheat_deathless_player 1");
			h2_run_log("play", "deathless: on from game tick %ld for %ld s (4 deaths back to this checkpoint: the walker cannot win this fight)", now, seconds);
		}
		hp.life_started = FALSE;
		hp.beat_time = now;
		hp.ground_valid = FALSE;
		{
			int k;

			for (k = 0; k < GIVEN_UP; k++)
				hp.given_up[k].until = 0;
		}
		/* (he died standing at his goal: that goal waits 3 minutes - a player who died there keeps away a while) */
		if (hp.death_goal_kind != GOAL_NONE)
		{
			hp.given_up[hp.given_up_next % GIVEN_UP].kind = hp.death_goal_kind;
			hp.given_up[hp.given_up_next % GIVEN_UP].index = hp.death_goal_index;
			hp.given_up[hp.given_up_next % GIVEN_UP].until = now + 5400;
			hp.given_up_next++;
			h2_run_log("play", "revert: he died within 6 units of his %s goal (%s): it waits 3 minutes", goal_names[hp.death_goal_kind], hp.death_goal_text);
			hp.death_goal_kind = GOAL_NONE;
		}
		hp.goal_kind = GOAL_NONE;
	}
	/* (mortal and deathless game time apart; deathless off at its end - an explicit HALO_H2_PLAY_DEATHLESS=1 stays on) */
	if (now > hp.last_tick && now - hp.last_tick < 30)
	{
		if (hp.deathless_on || hp.deathless_whole_run)
			hp.deathless_ticks += now - hp.last_tick;
		else
			hp.mortal_ticks += now - hp.last_tick;
		/* (game time played, not the tick: a revert sends the tick back) */
		if (hp.deathless_on)
			hp.deathless_left -= now - hp.last_tick;
	}
	if (hp.deathless_on && hp.deathless_left <= 0)
	{
		hp.deathless_on = FALSE;
		hs_compile_and_evaluate("cheat_deathless_player 0");
		h2_run_log("play", "deathless: off at game tick %ld (on since %ld): mortal again", now, hp.deathless_since);
	}
	hp.last_tick = now;
	if (h2_run_beats != hp.beats)
	{
		hp.beats = h2_run_beats;
		hp.beat_time = now;
		hp.stall_logged = FALSE;
	}
	if (global_structure_bsp_index_get() != hp.bsp)
	{
		bsp_changed(hp.bsp, global_structure_bsp_index_get());
		hp.bsp = global_structure_bsp_index_get();
		hp.ground_valid = FALSE;
		hp.route_count = 0;
	}
	if (unit == NONE)
	{
		if (!hp.dead && local_player_get_player_index(0) != NONE)
		{
			hp.dead = TRUE;
			hp.deaths++, hp.died_since_revert = TRUE;
			h2_run_log("play", "death #%ld: the player's unit is gone (died) at %.1f %.1f %.1f (BSP %d; goal %s %s); %ld ticks after he had control", hp.deaths, hp.last_here.x,
				hp.last_here.y, hp.last_here.z, (int)global_structure_bsp_index_get(), goal_names[hp.goal_kind],
				hp.goal_kind != GOAL_NONE ? hp.goal_text : "", hp.life_started ? now - hp.life_start : -1L);
			if (hp.death_place_count < 8)
				hp.death_places[hp.death_place_count++] = hp.last_here;
			if (hp.goal_kind != GOAL_NONE && hp.goal_kind != GOAL_ENEMY && sqrtf(distance_squared3d(&hp.goal, &hp.last_here)) < 6.0f)
			{
				hp.death_goal_kind = hp.goal_kind, hp.death_goal_index = hp.goal_index;
				snprintf(hp.death_goal_text, sizeof(hp.death_goal_text), "%s", hp.goal_text);
			}
		}
		return;
	}
	object = object_get(unit);
	{
		boolean dead = TEST_FLAG(object->object.damage_flags, _object_dead_bit);

		object_get_origin(unit, &here);
		if (dead && !hp.dead)
		{
			hp.deaths++, hp.died_since_revert = TRUE;
			h2_run_log("play", "death #%ld: the player died at %.1f %.1f %.1f (BSP %d; goal %s %s); %ld ticks after he had control%s", hp.deaths, here.x, here.y, here.z,
				(int)global_structure_bsp_index_get(), goal_names[hp.goal_kind], hp.goal_kind != GOAL_NONE ? hp.goal_text : "",
				hp.life_started ? now - hp.life_start : -1L, hp.deathless_on ? " (deathless on)" : "");
		}
		if (dead && !hp.dead && hp.death_place_count < 8)
			hp.death_places[hp.death_place_count++] = here;
		if (dead && !hp.dead && hp.goal_kind != GOAL_NONE && hp.goal_kind != GOAL_ENEMY && sqrtf(distance_squared3d(&hp.goal, &here)) < 6.0f)
		{
			hp.death_goal_kind = hp.goal_kind, hp.death_goal_index = hp.goal_index;
			snprintf(hp.death_goal_text, sizeof(hp.death_goal_text), "%s", hp.goal_text);
		}
		hp.dead = dead;
		if (dead)
			return;
		hp.last_here = here;
	}
	eye = here;
	eye.z += 0.6f;
	seated = object->object.parent_object_index != NONE;

	/* the stall watch */
	if (!in_cinematic && !hp.stall_logged && now - hp.beat_time >= hp.stall_seconds * 30)
	{
		hp.stall_logged = TRUE;
		hp.stall_relogged = now;
		stall_log(&here, FALSE);
	}
	else if (hp.stall_logged && now - hp.stall_relogged >= 300 * 30)
	{
		hp.stall_relogged = now;
		stall_log(&here, TRUE);
	}
	if (in_cinematic)
	{
		hp.beat_time = MAX(hp.beat_time, now - 30 * 5);
		return;
	}
	if (!hp.life_started)
	{
		hp.life_started = TRUE;
		hp.life_start = now;
		h2_run_log("play", "life: he has control at tick %ld at %.1f %.1f %.1f", now, here.x, here.y, here.z);
		instance_census();
	}
	/* (a test: HALO_H2_PLAY_LINES="x y z x y z; ..." - every 15 ticks what each line meets first, front faces
	(an area of effect's test) and back faces: whether 01b's bulkhead door stands between its blast flags and the Grunts) */
	if (HALO_ENV_ONCE("HALO_H2_PLAY_LINES") && now % 15 == 0)
	{
		char const *at = HALO_ENV_ONCE("HALO_H2_PLAY_LINES");
		int line = 0;

		while (at && *at)
		{
			real_point3d a, b;
			real_vector3d v;
			int side;

			if (sscanf(at, " %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) != 6)
				break;
			vector_from_points3d(&a, &b, &v);
			for (side = 0; side < 2; side++)
			{
				struct collision_result r;
				unsigned long flags = FLAG(side ? _collision_test_back_facing_surfaces_bit : _collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_vehicles_bit) |
					FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit);

				if (collision_test_vector(flags, &a, &v, NONE, &r))
					h2_run_log("play", "line %d (%s faces): meets %s at %.2f", line, side ? "back" : "front",
						r.type == _collision_result_object && object_try_and_get(r.object_index) ? tag_get_name(object_get(r.object_index)->definition_index) : "the structure", r.t);
				else
					h2_run_log("play", "line %d (%s faces): clear", line, side ? "back" : "front");
			}
			line++;
			at = strchr(at, ';');
			if (at)
				at++;
		}
	}
	/* the instance census again at each BSP switch: every BSP's instances in one run */
	if (hp.life_started && global_structure_bsp_index_get() != hp.census_bsp)
		instance_census();
	/* (a test: HALO_H2_PLAY_PROBE="x y z r; ..." and HALO_H2_PLAY_PROBE_VOLUMES="name name": 2 s after he has
	control, for each point the floor under it (50 units down: structure, or an object) and the objects within r (tag,
	place, radius, collision model); for each volume its box, middle and the floor under the middle) */
	if (hp.life_started && now - hp.life_start >= 60 && !hp.probe_done)
	{
		hp.probe_done = TRUE;
		probe_log(unit);
	}
	/* (HALO_H2_PLAY_IDLE=1 - he stands still, no input: the time to death where he has control) */
	if (getenv("HALO_H2_PLAY_VEHICLES") && atoi(getenv("HALO_H2_PLAY_VEHICLES")) && (now_tick() - hp.vehicles_time >= 300 || now_tick() < hp.vehicles_time))
	{
		hp.vehicles_time = now_tick();
		vehicles_log(unit, &here);
	}
	if (getenv("HALO_H2_PLAY_IDLE") && atoi(getenv("HALO_H2_PLAY_IDLE")))
		return;
	/* (a test: HALO_H2_PLAY_ROUTE_STAY=1 - once his test route is walked he stands there, no input: 01b's
	bulkhead blast against a player standing at a spot, as retail's stand tests) */
	if (HALO_ENV_ONCE("HALO_H2_PLAY_ROUTE_STAY") && hp.test_route_done)
	{
		/* (a value over 1: that many ticks, then the run ends) */
		static long stay_since = -1;

		if (stay_since < 0)
			stay_since = now_tick();
		if (atol(HALO_ENV_ONCE("HALO_H2_PLAY_ROUTE_STAY")) > 1 && now_tick() - stay_since > atol(HALO_ENV_ONCE("HALO_H2_PLAY_ROUTE_STAY")))
		{
			h2_play_summary("route stay over");
			exit(EXIT_SUCCESS);
		}
		return;
	}
	/* (a test: HALO_H2_PLAY_DRIVE_AFTER=<tick> - he stands still until that game tick, then the drive test boards:
	06b's Spectre once the spec-ops Elites hold its driver seat, as retail's player found it) */
	if (getenv("HALO_H2_PLAY_DRIVE_AFTER") && now_tick() < atol(getenv("HALO_H2_PLAY_DRIVE_AFTER")))
		return;
	/* the ground; a fall */
	{
		struct collision_result collision;
		real_vector3d down = { 0.0f, 0.0f, -1.5f };
		real_point3d from = here;

		from.z += 0.3f;
		/* (and a machine's or a scenery's floor: an elevator going down - 01b's gun elevator - is ground, not a fall) */
		if (!seated && collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_scenery_bit), &from, &down,
			unit, &collision))
		{
			hp.ground = collision.point, hp.ground_valid = TRUE, hp.fall_logged = FALSE;
		}
		/* (deathless, a fall of 10 units or out of the world ends the life - the game's revert, forced and counted -:
		a mortal player would have died there) */
		/* (outside: his middle, 0.6 over his feet, outside the loaded BSP for 2 s in a row - his feet's point on a roof's
		floor read as outside on 03a's rooftop, s1-03a) */
		{
			real_point3d middle = here;

			middle.z += 0.6f;
			hp.outside_ticks = scenario_leaf_index_from_point(&middle) == NONE ? hp.outside_ticks + 1 : 0;
		}
		if ((hp.deathless_on || hp.deathless_whole_run) && !seated && now - hp.last_forced_revert > 90 &&
			((hp.ground_valid && here.z < hp.ground.z - 10.0f) || hp.outside_ticks > 60))
		{
			hp.last_forced_revert = now;
			hp.forced_reverts++;
			if (hp.first_fall == NONE)
				hp.first_fall = now;
			h2_run_log("play", "deathless fall: at %.1f %.1f %.1f, %s: the life ends (game_revert forced #%ld, a harness action)", here.x, here.y, here.z,
				hp.outside_ticks > 60 ? "outside the BSP 2 s" : "10 units under his last ground", hp.forced_reverts);
			hp.outside_ticks = 0;
			hp.deaths++, hp.died_since_revert = TRUE;
			hs_compile_and_evaluate("game_revert");
			return;
		}
		if (hp.ground_valid && !hp.fall_logged && here.z < hp.ground.z - 30.0f)
		{
			hp.fall_logged = TRUE;
			hp.falls++;
			if (hp.first_fall == NONE)
				hp.first_fall = now;
			h2_run_log("play", "fell #%ld: to %.1f %.1f %.1f from the ground at %.1f %.1f %.1f (goal %s %s)", hp.falls, here.x, here.y, here.z,
				hp.ground.x, hp.ground.y, hp.ground.z, goal_names[hp.goal_kind], hp.goal_kind != GOAL_NONE ? hp.goal_text : "");
		}
	}
	if (now - hp.census_time >= 900)
	{
		hp.census_time = now;
		census(unit, &here);
		vehicles_log(unit, &here);
		/* (the counts so far every 5 minutes: a run cut by its wall-clock limit still has them) */
		if (((now - hp.start) / 900) % 10 == 0)
			h2_play_summary("so far");
	}

	/* the fight (every half second): the nearest enemy he sees */
	if (now - hp.shots_ticks >= 15 || now < hp.shots_ticks)
	{
		long enemy = enemy_seen(unit, &eye);

		hp.shots_ticks = now;
		if (enemy != hp.enemy)
			hp.enemy = enemy, hp.enemy_since = now;
		if (enemy != NONE && now - hp.enemy_since > 1200)
		{
			hp.enemy_given_up[hp.enemy_given_up_next++ % 32] = enemy;
			hp.enemy = NONE;
		}
	}
	if (hp.enemy != NONE && object_alive(hp.enemy))
	{
		real_point3d at = object_get(hp.enemy)->object.bounding_sphere_center;
		real d = sqrtf(distance_squared3d(&at, &eye));
		/* (walker combat, HALO_H2_PLAY_COMBAT_OLD set: as before) the aim at a Grunt's or Jackal's head; a
		grenade only at a group (2 or more within 3 units of the target) or a shielded Elite, 6-20 units off; melee a
		Grunt or Jackal within 2 units, never a shielded Elite */
		boolean careful = !HALO_ENV_ONCE("HALO_H2_PLAY_COMBAT_OLD");
		int kind = enemy_kind(hp.enemy);

		if (careful)
			enemy_aim_point(hp.enemy, &at);
		face(&eye, &at);
		buttons |= PAD_FIRE;
		if (d > 6.0f && d < 20.0f && now - hp.last_grenade > 240 && !seated && !(getenv("HALO_H2_PLAY_GRENADES") && !atoi(getenv("HALO_H2_PLAY_GRENADES"))) &&
			(!careful || enemies_near_point(unit, &object_get(hp.enemy)->object.position, 3.0f) >= 2 || enemy_shielded_elite(hp.enemy)))
		{
			hp.last_grenade = now;
			hp.grenades++;
			buttons = PAD_GRENADE;
		}
		else if (d < 2.0f && now - hp.last_melee > 30 && !seated && (!careful || kind == 1 || kind == 2 || !enemy_shielded_elite(hp.enemy)))
		{
			hp.last_melee = now;
			hp.melees++;
			buttons = PAD_MELEE;
		}
		if (hp.goal_kind == GOAL_NONE || hp.goal_kind == GOAL_SQUAD || hp.goal_kind == GOAL_ENEMY)
		{
			/* (not on a shield under 60%, nor while backing off) */
			if (!getenv("HALO_H2_PLAY_FIGHT_OLD") && (hp.retreating || object->object.shield_vitality < 0.6f))
			{
				if (hp.goal_kind == GOAL_ENEMY)
					hp.goal_kind = GOAL_NONE;
			}
			else if (d > 12.0f && !(!HALO_ENV_ONCE("HALO_H2_PLAY_COMBAT_OLD") && enemy_shielded_elite(hp.enemy)))
				goal_set(GOAL_ENEMY, hp.enemy, &object_get(hp.enemy)->object.position, "an enemy he sees");
			else if (hp.goal_kind == GOAL_ENEMY)
				hp.goal_kind = GOAL_NONE;
		}
	}
	else
	{
		hp.enemy = NONE;
		if (hp.goal_kind == GOAL_ENEMY)
			hp.goal_kind = GOAL_NONE;
	}

	/* the tutorial's tests: the buttons pressed, the sticks pushed */
	{
		int tested = action_test_buttons(&rx, &ry, &lx, &ly);

		if (tested)
		{
			if (now - hp.action_time >= 30 || now < hp.action_time)
			{
				hp.action_time = now;
				hp.presses++;
				if (!(hp.action_turn++ % 10))
					h2_run_log("play", "input: a player_action_test waited on: buttons %x, look %.0f %.0f, move %.0f %.0f", tested & 0xFFFF, rx, ry, lx, ly);
			}
			/* (the buttons pulsed - a third of a second in two seconds, with the walk -: 01a's stealth monitor waits on the
			white button all mission long, and a held test kept him from walking anywhere (rt1-01a)); the sticks only
			while he has nowhere to walk */
			buttons |= (now % 60) < 10 ? (tested & 0xFFFF) : 0;
			if ((rx != 0.0f || ry != 0.0f || lx != 0.0f || ly != 0.0f) && hp.goal_kind == GOAL_NONE)
			{
				test_input_hold_pad(lx, ly, rx, ry, buttons, 3);
				return;
			}
			lx = ly = rx = ry = 0.0f;
		}
	}
	/* (a look test: (objects_can_see_object (player0) x), a flag) the thing faced, standing */
	if (hp.enemy == NONE && waits_text("objects_can_see_object"))
	{
		long ai, nearest;
		real_point3d at;

		wait_texts_gather();
		if (wait_text_look_ai(&ai) && h2_ai_play_living(ai, &here, &nearest, &at, NULL, 0) > 0 && nearest != NONE &&
			(now / 150) % 3 != 2 && (hp.goal_kind == GOAL_NONE || hp.at_goal_since != NONE))
		{
			face(&eye, &object_get(nearest)->object.bounding_sphere_center);
			if (now - hp.look_logged > 900 || now < hp.look_logged)
			{
				hp.look_logged = now;
				h2_run_log("play", "input: looks at %s (a script waits for him to see it)", tag_get_name(object_get(nearest)->definition_index));
			}
			return;
		}
	}
	if (hp.enemy == NONE && waits_text("objects_can_see_"))
	{
		long targets[4];
		char kinds[4];
		long looks = hs_runtime_waited_looks(targets, kinds, 4);

		if (looks > 0)
		{
			real_point3d at;
			boolean found = FALSE;

			if (kinds[0] == 2 && targets[0] < global_scenario_get()->cutscene_flags.count)
			{
				memcpy(&at, (unsigned char const *)xbox_pointer(global_scenario_get()->cutscene_flags.address) + 0x5C * targets[0] + 0x24, sizeof(at));
				found = TRUE;
			}
			else if (kinds[0] == 1 && object_index_from_name_index((short)targets[0]) != NONE)
			{
				at = object_get(object_index_from_name_index((short)targets[0]))->object.bounding_sphere_center;
				found = TRUE;
			}
			else if (kinds[0] == 0)
			{
				long nearest;

				found = h2_ai_play_living(targets[0], &here, &nearest, &at, NULL, 0) > 0 && nearest != NONE;
				if (found)
					at = object_get(nearest)->object.bounding_sphere_center;
			}
			if (found && sqrtf(distance_squared3d(&at, &eye)) < 60.0f && (now / 300) % 2 == 0 &&
				(hp.goal_kind == GOAL_NONE || hp.at_goal_since != NONE))
			{
				face(&eye, &at);
				return;
			}
		}
	}

	/* the goal, every 1.5 s - a volume goal still waited for is kept 10 s, and while he stands in it (20 s there, then
	given up): two waits' volumes side by side took turns every 1.5 s and he walked between them for good (t2-01b) */
	if (hp.goal_kind != GOAL_ENEMY && (hp.goal_kind == GOAL_NONE || now - hp.choose_time >= 45 || now < hp.choose_time))
	{
		boolean keep = FALSE;

		hp.choose_time = now;
		if ((hp.goal_kind == GOAL_VOLUME || hp.goal_kind == GOAL_SWITCH || hp.goal_kind == GOAL_LEAVE) && volume_still_waited(hp.goal_index))
			keep = now - hp.goal_since < 300 || (hp.at_goal_since != NONE && now - hp.at_goal_since < 600);
		if (!keep)
			choose(unit, &here);
	}
	if (seated != hp.seated)
	{
		if (seated)
		{
			hp.seated_since = now;
			hp.boardings++;
			hp.seated_vehicle = object->object.parent_object_index;
			h2_run_log("play", "vehicle: the player is in the %s (seat %d)", tag_get_name(object_get(object->object.parent_object_index)->definition_index),
				(int)((struct unit_datum *)object)->unit.parent_seat_index);
		}
		else
			h2_run_log("play", "vehicle: the player is out");
		hp.seated = seated;
	}
	/* in a vehicle: out when no script wants him in one and the goal makes no headway for 20 s, or a device is the goal */
	if (seated)
	{
		boolean wanted = waits_text("vehicle_test_seat") || waits_text("unit_in_vehicle");

		/* (a vehicle no script asks him to be in: out for a switch or after 20 s without headway; one a script waits on
		him in: out after 60 s without headway - 08b's walker sat in a Spectre 15 minutes, a8-08b) */
		if (hp.goal_kind != GOAL_NONE && hp.goal_kind != GOAL_VEHICLE && now - hp.last_exit > 300 &&
			((!wanted && (hp.goal_kind == GOAL_DEVICE || now - hp.headway_time > 600)) || now - hp.headway_time > 1800))
		{
			hp.last_exit = now;
			h2_run_log("play", "vehicle: the player gets out (%s; walking to the %s goal)", hp.goal_kind == GOAL_DEVICE ? "a switch" :
				"no headway", goal_names[hp.goal_kind]);
			/* (by the pad - X, the game's own exit, bipeds.c - not unit_scripting_exit_vehicle) */
			hp.exit_hold_until = now + 15;
		}
	}

	/* (a test) seated: 20 s of full throttle, then 40 s steered at HALO_H2_PLAY_DRIVE_TO="x y z" (if given); the
	vehicle's place every second and the distance it covered */
	if (seated && getenv("HALO_H2_PLAY_DRIVE") && atoi(getenv("HALO_H2_PLAY_DRIVE")) && !hp.drive_done)
	{
		long vehicle = object->object.parent_object_index;
		real_point3d at;
		long t;

		object_get_origin(vehicle, &at);
		if (!hp.drive_since)
		{
			hp.drive_since = now, hp.drive_from = at;
			h2_run_log("play", "drive test: in the %s seat %d (driver %d) at %.1f %.1f %.1f", tag_get_name(object_get(vehicle)->definition_index),
				(int)((struct unit_datum *)object)->unit.parent_seat_index, (int)unit_is_driver(unit), at.x, at.y, at.z);
		}
		t = now - hp.drive_since;
		if (now - hp.drive_logged >= 30 || now < hp.drive_logged)
		{
			hp.drive_logged = now;
			h2_run_log("play", "drive test: t %.1f s at %.1f %.1f %.1f, %.1f units from the start, speed %.2f", (double)t / 30.0, at.x, at.y, at.z,
				sqrtf(distance_squared3d(&at, &hp.drive_from)), magnitude3d(&object_get(vehicle)->object.translational_velocity));
		}
		/* (HALO_H2_PLAY_DRIVE_STRAIGHT=<s> the straight part, 20 unless given; HALO_H2_PLAY_DRIVE_TO="x y z; x y z;
		..": waypoints, each passed within 3 units in turn - 06b's Spectre along the way retail's Elite drove it) */
		{
			long straight = getenv("HALO_H2_PLAY_DRIVE_STRAIGHT") ? 30 * atol(getenv("HALO_H2_PLAY_DRIVE_STRAIGHT")) : 600;

		if (t < straight)
		{
			test_input_hold_pad(0.0f, 1.0f, 0.0f, 0.0f, 0, 3);
			return;
		}
		if (t < straight + 1200 + 600 * hp.drive_point && getenv("HALO_H2_PLAY_DRIVE_TO"))
		{
			real_point3d to;
			char const *points = getenv("HALO_H2_PLAY_DRIVE_TO");
			int k;

			for (k = 0; k < hp.drive_point && points; k++)
			{
				points = strchr(points, ';');
				if (points)
					points++;
			}
			if (points && sscanf(points, "%f %f %f", &to.x, &to.y, &to.z) == 3 && play_distance2d(&at, &to) <= 3.0f)
			{
				h2_run_log("play", "drive test: waypoint %d (%.1f %.1f %.1f) passed at t %.1f s", hp.drive_point, to.x, to.y, to.z, (double)t / 30.0);
				hp.drive_point++;
				return;
			}
			if (points && sscanf(points, "%f %f %f", &to.x, &to.y, &to.z) == 3 && play_distance2d(&at, &to) > 3.0f)
			{
				real_vector3d forward = object_get(vehicle)->object.forward;
				real off = atan2f(to.y - at.y, to.x - at.x) - atan2f(forward.j, forward.i);

				while (off > (real)_pi)
					off -= 2.0f * (real)_pi;
				while (off < -(real)_pi)
					off += 2.0f * (real)_pi;
				to.z = eye.z;
				face(&eye, &to);
				test_input_hold_pad(0.0f, fabsf(off) < 1.05f ? 1.0f : 0.4f, 0.0f, 0.0f, 0, 3);
				return;
			}
		}
		}
		hp.drive_done = TRUE;
		h2_run_log("play", "drive test: done after %.1f s at %.1f %.1f %.1f, %.1f units from the start", (double)t / 30.0, at.x, at.y, at.z,
			sqrtf(distance_squared3d(&at, &hp.drive_from)));
	}

	/* the walk */
	if (hp.goal_kind != GOAL_NONE)
	{
		real distance, reach;
		struct player_control *control = player_control_get(0);

		if (hp.goal_kind == GOAL_POINT && hp.goal_index < 100000 && object_alive(hp.goal_index))
			hp.goal = object_get(hp.goal_index)->object.position;
		if (hp.goal_kind == GOAL_ENEMY || hp.goal_kind == GOAL_SQUAD || hp.goal_kind == GOAL_TARGET)
		{
			if (!object_alive(hp.goal_index))
			{
				hp.goal_kind = GOAL_NONE;
				goto pad;
			}
			hp.goal = object_get(hp.goal_index)->object.position;
		}
		else if (hp.goal_kind == GOAL_VEHICLE)
		{
			if (!object_alive(hp.goal_index) || !seat_entrance(unit, hp.goal_index, &here, &hp.goal))
			{
				give_up("no free seat");
				goto pad;
			}
		}
		/* (the route, again every 4 s or at its end) */
		if (now - hp.route_time >= 120 || now < hp.route_time || (hp.route_count && hp.route_index >= hp.route_count && now - hp.route_time >= 30))
		{
			hp.route_time = now;
			hp.routes++;
			hp.route_count = h2_ai_play_route(&here, &hp.goal, hp.route, ROUTE_POINTS, hp.kinds);
			if (hp.route_count < 0)
				hp.route_count = 0, hp.route_none++;
			/* (off the mesh - on a lift, a tram -, the goal near: straight at it; the route snapped his start to a floor above
			or below and led him into the lift's walls: 01a's armory elevator, f2-01a) */
			straight = FALSE;
			if (!seated && !getenv("HALO_H2_PLAY_STRAIGHT_OLD") && straight_walkable(unit, &here, &hp.goal))
				hp.route_count = 0, hp.route_straight++, straight = TRUE;
			/* (or by one turn: a point to one side of the line - 2, 4 or 6 units at a third, half or two thirds of it - from
			which both legs are straight walks: round the crates at 07b's spawn) */
			else if (!seated && !getenv("HALO_H2_PLAY_STRAIGHT_OLD") && play_distance2d(&here, &hp.goal) <= 30.0f &&
				play_distance2d(&here, &hp.goal) > 1.0f)
			{
				static real const along[3] = { 0.5f, 0.33f, 0.67f }, side[6] = { 2.0f, -2.0f, 4.0f, -4.0f, 6.0f, -6.0f };
				real dx = hp.goal.x - here.x, dy = hp.goal.y - here.y, length = sqrtf(dx * dx + dy * dy);
				int a, b;

				for (a = 0; a < 3 && !straight; a++)
				{
					for (b = 0; b < 6 && !straight; b++)
					{
						real_point3d middle;

						middle.x = here.x + dx * along[a] - dy / length * side[b];
						middle.y = here.y + dy * along[a] + dx / length * side[b];
						middle.z = here.z + (hp.goal.z - here.z) * along[a];
						if (straight_walkable(unit, &here, &middle) && straight_walkable(unit, &middle, &hp.goal))
						{
							hp.route[0] = middle, hp.route[1] = hp.goal;
							hp.route_count = 2;
							memset(hp.kinds, 0, sizeof(hp.kinds));
							hp.route_straight++, straight = TRUE;
						}
					}
				}
			}
			if (straight)
				;
			else if (h2_ai_play_sector(&here) == NONE && sqrtf(distance_squared3d(&here, &hp.goal)) < 8.0f)
				hp.route_count = 0, hp.route_straight++, straight = TRUE;
			else if (hp.route_count > 0 && fabsf(hp.route[0].z - here.z) > 1.5f)
				hp.route_count = 0, hp.route_straight++, straight = TRUE;
			/* (none on the mesh, or its route ends short of the goal - the nearest it reached: 01b's balcony stairs -: the
			engine's search, taken when it ends nearer) */
			if (!straight && (hp.route_count == 0 || sqrtf(distance_squared3d(&hp.route[hp.route_count - 1], &hp.goal)) > 2.0f))
			{
				real_point3d other[ROUTE_POINTS];
				short count = engine_route(unit, &here, &hp.goal, other, ROUTE_POINTS);

				if (count > 0 && (hp.route_count == 0 || sqrtf(distance_squared3d(&other[count - 1], &hp.goal)) + 1.0f <
					sqrtf(distance_squared3d(&hp.route[hp.route_count - 1], &hp.goal))))
				{
					memcpy(hp.route, other, sizeof(real_point3d) * (size_t)count);
					hp.route_count = count;
					memset(hp.kinds, 0, sizeof(hp.kinds));
					hp.engine_routes++;
				}
			}
			if (getenv("HALO_H2_PLAY_ROUTE_LOG") || hp.goal_kind == GOAL_ROUTE)
			{
				char line[700];
				int at = 0, q;
				extern long h2_ai_play_route_loose;

				line[0] = 0;
				for (q = 0; q < hp.route_count && at < (int)sizeof(line) - 40; q++)
					at += snprintf(line + at, sizeof(line) - (size_t)at, " %.1f,%.1f,%.1f%s", hp.route[q].x, hp.route[q].y, hp.route[q].z,
						q < 64 && hp.kinds[q] ? "J" : "");
				h2_run_log("play", "route: from %.1f %.1f %.1f (sector %ld) to %.1f %.1f %.1f (sector %ld): %d points (loose so far %ld, engine %ld):%s",
					here.x, here.y, here.z, h2_ai_play_sector(&here), hp.goal.x, hp.goal.y, hp.goal.z, h2_ai_play_sector(&hp.goal),
					(int)hp.route_count, h2_ai_play_route_loose, hp.engine_routes, line);
			}
			else if (hp.route_count == 0 && !straight)
			{
				hp.route_failures++, hp.route_none++;
				if (hp.route_logged_goal != hp.goal_since)
				{
					hp.route_logged_goal = hp.goal_since;
					h2_run_log("play", "route: none on the mesh from %.1f %.1f %.1f (sector %ld) to the %s goal at %.1f %.1f %.1f (sector %ld): straight at it",
						here.x, here.y, here.z, h2_ai_play_sector(&here), goal_names[hp.goal_kind], hp.goal.x, hp.goal.y, hp.goal.z,
						h2_ai_play_sector(&hp.goal));
				}
			}
			hp.route_index = 0;
		}
		waypoint = hp.goal;
		while (hp.route_index < hp.route_count && play_distance2d(&here, &hp.route[hp.route_index]) < 0.8f &&
			fabsf(here.z - hp.route[hp.route_index].z) < 2.0f)
			hp.route_index++;
		if (hp.route_index < hp.route_count)
		{
			waypoint = hp.route[hp.route_index];
			/* (a jump or hoist hint's take-off: A) */
			if (hp.route_index < 64 && hp.kinds[hp.route_index] && play_distance2d(&here, &waypoint) < 1.6f && !seated)
			{
				buttons |= PAD_JUMP;
				hp.jumps++;
			}
		}
		if (hp.enemy != NONE || hp.goal_kind != GOAL_SQUAD)
			hp.squad_unseen_since = 0;
		distance = sqrtf(distance_squared3d(&here, &hp.goal));
		reach = hp.goal_kind == GOAL_DEVICE ? 1.2f : hp.goal_kind == GOAL_VEHICLE ? 0.7f : hp.goal_kind == GOAL_TARGET ? 10.0f :
			hp.goal_kind == GOAL_POINT ? 1.5f : hp.goal_kind == GOAL_SQUAD ? 8.0f : (hp.goal_kind == GOAL_VOLUME || hp.goal_kind == GOAL_SWITCH) ? 0.3f :
			/* (a route test's point walked to within 0.3 - at 1 he stood 0.9 short of a stair point and never reached it) */
			hp.goal_kind == GOAL_ROUTE && !getenv("HALO_H2_PLAY_ROUTE_REACH_OLD") ? 0.3f : 1.0f;
		if (hp.goal_reach > 0.0f)
			reach = hp.goal_reach;
		/* (a squad he cannot see from 8 units is walked to within 1.5 - 07a's council Brutes stood 7.5 units
		off behind the chamber's floor pieces, unseen and unfought, and the council door waited on them for good.
		HALO_H2_PLAY_SQUAD_REACH_OLD=1: 8 units) */
		if (hp.goal_kind == GOAL_SQUAD && hp.enemy == NONE && !getenv("HALO_H2_PLAY_SQUAD_REACH_OLD"))
			reach = 1.5f;
		/* (a trigger volume reached 1 unit inside its sides - at most a quarter of its width -, not at its edge; a BSP
		switch volume once in it) */
		if ((hp.goal_kind == GOAL_SWITCH && scenario_trigger_volume_test_object((short)hp.goal_index, unit)) ||
			(hp.goal_kind == GOAL_VOLUME && (getenv("HALO_H2_PLAY_VOLUME_EDGE") ? scenario_trigger_volume_test_object((short)hp.goal_index, unit) :
			volume_inside_inset(hp.goal_index, &here, 1.0f))))
			distance = 0.0f;
		if (hp.goal_kind == GOAL_LEAVE && !scenario_trigger_volume_test_object((short)hp.goal_index, unit) && distance < 2.5f)
			distance = 0.0f;
		if (distance > reach)
		{
			real move_yaw = atan2f(waypoint.y - here.y, waypoint.x - here.x);
			real face_yaw = control ? (real)control->desired_angles.yaw : move_yaw;
			real relative;

			if (!(buttons & PAD_FIRE))
			{
				real_point3d look = waypoint;

				look.z = eye.z;
				face(&eye, &look);
				face_yaw = move_yaw;
			}
			relative = move_yaw - face_yaw;
			ly = cosf(relative);
			lx = -sinf(relative);
			/* (no step toward a point 1 unit ahead with no floor within 3 units under it - structure or an object -
			unless the route's point is a jump or hoist hint; only while he stands on ground (in a lift's column he is carried).
			Refused steps logged and counted: 04a's and 07b's walkers walked off ledges toward volumes far below) */
			if (!seated && !getenv("HALO_H2_PLAY_DROPS_OLD") && !(hp.route_index < hp.route_count && hp.route_index < 64 && hp.kinds[hp.route_index]))
			{
				unsigned long floor_flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
					FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_front_facing_surfaces_bit);
				struct collision_result collision;
				real_point3d from = here, ahead = here;
				real_vector3d down = { 0.0f, 0.0f, -1.5f }, far_down = { 0.0f, 0.0f, -3.5f };

				from.z += 0.3f;
				ahead.x += cosf(move_yaw), ahead.y += sinf(move_yaw), ahead.z += 0.5f;
				/* (a point ahead outside the BSP is in a wall, not over a drop: he walks on and slides along it -
				01b's atrium door, its corner between him and the route's next point, refused every step for good.
				HALO_H2_PLAY_DROPS_WALL_OLD=1: refused as before) */
				if (collision_test_vector(floor_flags, &from, &down, unit, &collision) &&
					!collision_test_vector(floor_flags, &ahead, &far_down, unit, &collision) &&
					(scenario_leaf_index_from_point(&ahead) != NONE || getenv("HALO_H2_PLAY_DROPS_WALL_OLD")))
				{
					hp.drop_refusals++;
					if (now - hp.drop_logged > 300 || now < hp.drop_logged)
					{
						hp.drop_logged = now;
						h2_run_log("play", "drop: no step at %.1f %.1f %.1f toward the %s goal (%s): no floor within 3 units 1 unit ahead (refused %ld)",
							here.x, here.y, here.z, goal_names[hp.goal_kind], hp.goal_text, hp.drop_refusals);
					}
					lx = ly = 0.0f;
				}
			}
			/* (the driver steers by his aim - a Warthog, a Ghost turn toward where he looks -: he looks at the waypoint,
			fires only straight ahead, and throttles fully once the vehicle points within 60 degrees of it, a little while it turns) */
			if (seated && unit_is_driver(unit))
			{
				real_vector3d forward = object_get(object->object.parent_object_index)->object.forward;
				real heading = atan2f(forward.j, forward.i), off = move_yaw - heading;
				real_point3d look = waypoint;

				while (off > (real)_pi)
					off -= 2.0f * (real)_pi;
				while (off < -(real)_pi)
					off += 2.0f * (real)_pi;
				look.z = eye.z;
				face(&eye, &look);
				lx = 0.0f;
				ly = fabsf(off) < 1.05f ? 1.0f : 0.4f;
			}
		}
		else
		{
			if (hp.at_goal_since == NONE || hp.at_goal_since > now)
				hp.at_goal_since = now;
			if (hp.goal_kind == GOAL_DEVICE || hp.goal_kind == GOAL_VEHICLE)
			{
				real_point3d at = object_get(hp.goal_index)->object.bounding_sphere_center;

				/* (the engine offers a device to the action button when he aims at its bounding sphere) */
				if (hp.enemy == NONE)
					face(&eye, &at);
				/* (a device: pressed until its position moves - a control pressed again sends it back) */
				if (hp.goal_kind == GOAL_DEVICE && hp.at_goal_since == now)
					hp.device_start_position = device_get_position(hp.goal_index);
				if (hp.goal_kind == GOAL_DEVICE && fabsf(device_get_position(hp.goal_index) - hp.device_start_position) > 0.01f)
				{
					if (!hp.device_moved_said)
					{
						hp.device_moved_said = TRUE;
						h2_run_log("play", "device: %s moved (%.2f -> %.2f) after his press", tag_get_name(object_get(hp.goal_index)->definition_index),
							hp.device_start_position, device_get_position(hp.goal_index));
					}
				}
				else if ((now / 10) % 3 == 0)
				{
					buttons |= PAD_ACTION;
					if (now - hp.action_time >= 30 || now < hp.action_time)
					{
						hp.action_time = now;
						hp.presses++;
					}
				}
				if (hp.goal_kind == GOAL_DEVICE && hp.goal_index != NONE)
				{
					int slot = (int)(DATUM_INDEX_TO_ABSOLUTE_INDEX(hp.goal_index) % 1024);

					if (!hp.device_said[slot])
					{
						hp.device_said[slot] = 1;
						struct player_datum *player = player_get(local_player_get_player_index(0));

						h2_run_log("play", "device: the player at %s presses X (position %.2f, power %.2f, can change %d; the game offers: action %d on %s)",
							tag_get_name(object_get(hp.goal_index)->definition_index), device_get_position(hp.goal_index),
							device_get_power(hp.goal_index), (int)device_can_change_position(hp.goal_index), (int)player->action_result,
							player->action_object_index == hp.goal_index ? "this device" : player->action_object_index == NONE ? "nothing" : "another object");
					}
				}
				/* (a control the game offers no action on after 3 s of pressing - 06a's bullshit_switch on the piston's
				absorber ring, "action 0 on nothing"; retail's X there did nothing either - its whole group given up: the
				scripts' other way, the absorber's shield shot down, is then the goal. HALO_H2_PLAY_DEAD_CONTROLS_OLD=1: each
				control tried 20 s, as before) */
				if (hp.goal_kind == GOAL_DEVICE && hp.goal_index != NONE && now - hp.at_goal_since > 90 && !getenv("HALO_H2_PLAY_DEAD_CONTROLS_OLD") &&
					(FLAG(object_get(hp.goal_index)->object.type) & _object_mask_control) &&
					player_get(local_player_get_player_index(0))->action_object_index != hp.goal_index)
				{
					short group = ((struct device_datum *)object_get(hp.goal_index))->device.position_group_index;

					if (group != NONE && hp.dead_group_count < 16)
					{
						hp.dead_groups[hp.dead_group_count++] = group;
						h2_run_log("play", "device: the game offers no action at %s (group %d) after 3 s: the group's controls given up",
							tag_get_name(object_get(hp.goal_index)->definition_index), (int)group);
					}
					give_up("the game offers no action there");
				}
				else if (now - hp.at_goal_since > 600)
					give_up(hp.goal_kind == GOAL_DEVICE ? "pressed X there 20 s, the script still waits" : "pressed X at its seat 20 s, not in");
			}
			else if (hp.goal_kind == GOAL_TARGET)
			{
				real_point3d at = object_get(hp.goal_index)->object.bounding_sphere_center;

				face(&eye, &at);
				buttons |= PAD_FIRE;
				if (now - hp.at_goal_since > 1800)
					give_up("shot at it 60 s");
			}
			else if (hp.goal_kind == GOAL_POINT || hp.goal_kind == GOAL_VOLUME || hp.goal_kind == GOAL_SWITCH || hp.goal_kind == GOAL_LEAVE)
			{
				/* (there and the script still waits after 20 s: something else) */
				if (now - hp.at_goal_since > 600 && !hp.goal_hold)
					give_up("stood there 20 s, the script still waits");
			}
			/* (a squad's actor reached and not seen for 30 s - 01b's armory Elite on the landing over his head, 1 unit off
			across the floor -: given up for 2 minutes, the other goals first. HALO_H2_PLAY_SQUAD_UNSEEN_OLD=1: kept) */
			else if (hp.goal_kind == GOAL_SQUAD && hp.enemy == NONE && !getenv("HALO_H2_PLAY_SQUAD_UNSEEN_OLD"))
			{
				if (hp.squad_unseen_since <= 0 || hp.squad_unseen_since > now)
					hp.squad_unseen_since = now;
				if (now - hp.squad_unseen_since > 900)
				{
					hp.squad_unseen_since = 0;
					give_up("stood by it 30 s, never saw it");
				}
			}
		}

		/* headway: the goal 1 unit nearer within 5 s; else jump and side-step; 25 s: given up */
		if (distance + 1.0f < hp.best_distance)
		{
			hp.best_distance = distance;
			hp.headway_time = now;
		}
		else if (distance > reach && now - hp.headway_time > 150 && seated)
		{
			/* (seated, the stuck test too - what is ahead of the vehicle, logged after 25 s without headway; reversing
			3 s of every 9 to get off what holds it) */
			long stuck = now - hp.headway_time;
			long vehicle = object->object.parent_object_index;

			if ((stuck / 90) % 3 == 2)
				ly = -ly, lx = -lx;
			if (stuck > 750 && now - hp.seated_stuck > 750)
			{
				char ahead[300];
				real_point3d at, toward;
				real_vector3d forward = object_get(vehicle)->object.forward;

				hp.seated_stuck = now;
				hp.stuck++;
				object_get_origin(vehicle, &at);
				toward.x = at.x + forward.i * 3.0f, toward.y = at.y + forward.j * 3.0f, toward.z = at.z;
				ahead_text(vehicle, &at, &toward, ahead, sizeof(ahead));
				h2_run_log("play", "stuck #%ld (seated in the %s, seat %d): no headway toward the %s goal at %.1f %.1f %.1f for 25 s (%s); the vehicle at %.1f %.1f %.1f, "
					"facing %.2f %.2f, speed %.2f, %.1f units away; ahead of the vehicle: %s", hp.stuck, tag_get_name(object_get(vehicle)->definition_index),
					(int)((struct unit_datum *)object)->unit.parent_seat_index, goal_names[hp.goal_kind], hp.goal.x, hp.goal.y, hp.goal.z, hp.goal_text,
					at.x, at.y, at.z, forward.i, forward.j, magnitude3d(&object_get(vehicle)->object.translational_velocity), distance, ahead);
			}
		}
		else if (distance > reach && now - hp.headway_time > 150 && !seated)
		{
			long stuck = now - hp.headway_time;

			if (stuck % 60 < 8)
			{
				buttons |= PAD_JUMP;
				hp.jumps++;
			}
			if ((stuck / 120) % 2 == 1)
			{
				real s = ((stuck / 240) % 2) ? 1.0f : -1.0f, t = lx;

				lx = s * ly, ly = -s * t;
			}
			if (stuck > 750)
			{
				char ahead[300];

				ahead_text(unit, &here, &waypoint, ahead, sizeof(ahead));
				hp.stuck++;
				h2_run_log("play", "stuck #%ld: no headway toward the %s goal at %.1f %.1f %.1f for 25 s (%s); he is at %.1f %.1f %.1f (BSP %d, "
					"sector %ld), %.1f units away, route %d points (point %d); ahead: %s", hp.stuck, goal_names[hp.goal_kind], hp.goal.x, hp.goal.y,
					hp.goal.z, hp.goal_text, here.x, here.y, here.z, (int)global_structure_bsp_index_get(), h2_ai_play_sector(&here), distance,
					(int)hp.route_count, (int)hp.route_index, ahead);
				doors_log(unit, &here);
				/* (the goal's place: the floor under it and, for a volume, its box) */
				{
					struct collision_result collision;
					real_point3d from = hp.goal;
					real_vector3d down = { 0.0f, 0.0f, -12.0f };
					struct scenario_trigger_volume *volume = (hp.goal_kind == GOAL_VOLUME || hp.goal_kind == GOAL_SWITCH) ?
						volume_get(hp.goal_index) : NULL;

					from.z += 0.5f;
					h2_run_log("play", "stuck #%ld: the goal's floor %s%.1f; %s volume corner %.1f %.1f %.1f, extents %.1f %.1f %.1f, up %.2f %.2f %.2f",
						hp.stuck, collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from,
						&down, unit, &collision) ? "at z " : "none within 12 under it: ", collision_test_vector(FLAG(_collision_test_structure_bit) |
						FLAG(_collision_test_front_facing_surfaces_bit), &from, &down, unit, &collision) ? collision.point.z : from.z - 12.0f,
						volume ? "its" : "no", volume ? volume->position.x : 0.0f, volume ? volume->position.y : 0.0f, volume ? volume->position.z : 0.0f,
						volume ? volume->extents.i : 0.0f, volume ? volume->extents.j : 0.0f, volume ? volume->extents.k : 0.0f,
						volume ? volume->up.i : 0.0f, volume ? volume->up.j : 0.0f, volume ? volume->up.k : 0.0f);
				}
				if ((hp.goal_kind == GOAL_VOLUME && getenv("HALO_H2_PLAY_NAV_ASSIST") && atoi(getenv("HALO_H2_PLAY_NAV_ASSIST")) &&
					(hp.goal_wait_age < 180 * 30 || (hp.encounter_in_play >= 1000 && atoi(getenv("HALO_H2_PLAY_NAV_ASSIST")) >= 3)) &&
					((hp.goal_encounter >= 0 && hp.goal_encounter <= hp.encounter_in_play) ||
					(atoi(getenv("HALO_H2_PLAY_NAV_ASSIST")) >= 2 && (!hp.goal_mission || atoi(getenv("HALO_H2_PLAY_NAV_ASSIST")) >= 3) &&
					!closed_script_door_near(unit, &here)))) ||
					/* (=3: the mission thread's own volumes too - 06b's tv_vehicle_int, past a drop the walker will not step
					off - and a BSP switch volume - 01b's hangar catwalk, no way down found to the switch toward the armory) */
					(hp.goal_kind == GOAL_SWITCH && getenv("HALO_H2_PLAY_NAV_ASSIST") && atoi(getenv("HALO_H2_PLAY_NAV_ASSIST")) >= 3))
				{
					real_point3d middle;

					hp.nav_assists++;
					if (hp.first_assist == NONE)
						hp.first_assist = now;
					volume_middle(hp.goal_index, &middle);
					middle.z += 0.2f;
					h2_run_log("play", "assist: nav #%ld: the player put in %s", hp.nav_assists, volume_name(hp.goal_index));
					object_set_position(unit, &middle, NULL, NULL);
					hp.goal_kind = GOAL_NONE;
				}
				/* (=3, a level with threads named by area: a place to be near too - 01b's gun elevator door, over a shaft the
				walker fell down -, or a squad's actor - the elevator room's Covenant on balconies he found no way up to -, put
				2.5 units off it on his side, on a floor found there) */
				else if ((hp.goal_kind == GOAL_POINT || hp.goal_kind == GOAL_SQUAD) && hp.encounter_in_play >= 1000 && getenv("HALO_H2_PLAY_NAV_ASSIST") &&
					atoi(getenv("HALO_H2_PLAY_NAV_ASSIST")) >= 3 &&
					(hp.goal_kind == GOAL_POINT || distance_squared3d(&hp.goal, &here) < 40.0f * 40.0f) && point_assist(unit, &here))
				{
				}
				else
				{
					/* (the third "no headway" in a row at one spot, whatever the goal - 03a's walker against a wall corner
					by the hotel, every route's second point behind it -: he is put back on his trail 4 units or more away,
					counted as an assist. HALO_H2_PLAY_UNWEDGE_OLD=1: not) */
					hp.same_stuck = play_distance2d(&here, &hp.last_stuck_at) < 1.0f ? hp.same_stuck + 1 : 1;
					hp.last_stuck_at = here;
					if (hp.same_stuck >= 3 && !getenv("HALO_H2_PLAY_UNWEDGE_OLD"))
					{
						int t;

						for (t = 1; t <= hp.trail_count; t++)
						{
							real_point3d back = hp.trail[(hp.trail_next - t + 64) % 32];

							if (play_distance2d(&back, &here) >= 4.0f)
							{
								back.z += 0.2f;
								hp.nav_assists++;
								if (hp.first_assist == NONE)
									hp.first_assist = now;
								h2_run_log("play", "assist: nav #%ld: wedged (3 goals without headway at %.1f %.1f %.1f): put back on his trail at %.1f %.1f %.1f",
									hp.nav_assists, here.x, here.y, here.z, back.x, back.y, back.z);
								object_set_position(unit, &back, NULL, NULL);
								hp.same_stuck = 0;
								break;
							}
						}
					}
					give_up("no headway");
				}
			}
		}
	}
pad:
	/* fighting as a player does (HALO_H2_PLAY_FIGHT_OLD=1: as before - he stood and fired, and walked at an enemy
	over 12 units away whatever his shield). His ground every half second is kept (16 s). With an enemy in sight:
	- his shield under 25%: he backs off, still facing and firing, toward the latest of those places at least 4 units
	  away that the enemy cannot see (else the farthest), until the shield is back over 90% or 10 s have passed (counted:
	  "backed off to recharge");
	- else, standing to fight (no goal, or the enemy's): side-steps, left then right, a second and a half each, and
	  steps back from an enemy nearer than 4 units.
	The aim is the harness's (disclosed: desired angles), the moves the left stick's. */
	if (!seated && !getenv("HALO_H2_PLAY_FIGHT_OLD"))
	{
		if ((now - hp.trail_time >= 15 || now < hp.trail_time) && hp.ground_valid && fabsf(here.z - hp.ground.z) < 0.6f && play_distance2d(&here, &hp.ground) < 0.3f)
		{
			hp.trail_time = now;
			hp.trail[hp.trail_next] = here;
			hp.trail_next = (hp.trail_next + 1) % 32;
			if (hp.trail_count < 32)
				hp.trail_count++;
		}
		if (hp.enemy != NONE && object_alive(hp.enemy))
		{
			struct player_control *control = player_control_get(0);
			real_point3d enemy_eye = object_get(hp.enemy)->object.bounding_sphere_center;
			real shield = object->object.shield_vitality;
			real d = sqrtf(distance_squared3d(&enemy_eye, &here));
			real yaw = control ? (real)control->desired_angles.yaw : 0.0f;

			/* (walker combat: against a shielded Elite he backs off at half a shield; and with his body under half
			whatever the shield - Halo 2's body comes back too) */
			boolean careful = !HALO_ENV_ONCE("HALO_H2_PLAY_COMBAT_OLD");
			real back_at = careful && enemy_shielded_elite(hp.enemy) ? 0.5f : 0.25f;

			if (!hp.retreating && object->object.maximum_shield_vitality > 0.0f &&
				(shield < back_at || (careful && object->object.body_vitality < 0.5f && shield < 0.5f)))
			{
				hp.retreating = TRUE;
				hp.retreat_since = now;
				hp.retreats++;
				if (now - hp.retreat_logged > 300 || now < hp.retreat_logged)
				{
					hp.retreat_logged = now;
					h2_run_log("play", "fight: shield %.2f body %.2f, %s %.1f units off: he backs off to recharge (#%ld)", shield,
						object->object.body_vitality, tag_get_name(object_get(hp.enemy)->definition_index), d, hp.retreats);
				}
			}
			if (hp.retreating && (shield >= 0.9f || now - hp.retreat_since > 300 || now < hp.retreat_since))
				hp.retreating = FALSE;
			if (hp.retreating)
			{
				int k, best = -1, farthest = -1;
				real farthest_d = 0.0f;

				for (k = 1; k <= hp.trail_count; k++)
				{
					int at = (hp.trail_next - k + 64) % 32;
					real_point3d p = hp.trail[at];
					real away = play_distance2d(&p, &here);

					/* (only a place on his level with a floor under it now: 04b's silo platform carried him down and the old
					places he backed off to were over the shaft - he walked off it to his death) */
					{
						struct collision_result below;
						real_point3d from = p;
						real_vector3d down = { 0.0f, 0.0f, -2.5f };

						from.z = here.z + 1.0f;
						if (fabsf(p.z - here.z) > 1.0f || !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) |
							FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
							FLAG(_collision_test_front_facing_surfaces_bit), &from, &down, unit, &below) || below.point.z < here.z - 1.0f)
							continue;
					}
					if (away > farthest_d)
						farthest_d = away, farthest = at;
					p.z += 0.6f;
					if (away >= 4.0f && !sees(&enemy_eye, &p, hp.enemy))
					{
						best = at;
						break;
					}
				}
				if (best < 0)
					best = farthest;
				if (best >= 0 && play_distance2d(&hp.trail[best], &here) > 0.7f)
				{
					real relative = atan2f(hp.trail[best].y - here.y, hp.trail[best].x - here.x) - yaw;

					ly = cosf(relative), lx = -sinf(relative);
				}
				else
					lx = 0.0f, ly = 0.0f;
			}
			/* (a shielded Elite within 15 units in front of him: he does not walk on at it - he holds his ground,
			side-stepping, whatever his goal) */
			else if (hp.goal_kind == GOAL_NONE || hp.goal_kind == GOAL_ENEMY ||
				(careful && enemy_shielded_elite(hp.enemy) && d < 15.0f && hp.goal_kind != GOAL_VEHICLE))
			{
				/* (a side-step only onto a floor - on 07b's ramp and 04b's ledges the older side-steps took him off them -,
				the other way if that side has none, none if neither; and none within 4 units of the enemy - 08a's Brutes
				charged and meleed him while he strafed in their reach: there he only steps back.
				HALO_H2_PLAY_SIDESTEP_R3=1: the older side-steps) */
				if (HALO_ENV_ONCE("HALO_H2_PLAY_SIDESTEP_R3"))
					lx = ((now / 45) % 2) ? 0.8f : -0.8f;
				else if (d >= 4.0f)
				{
					int tries;
					real side = ((now / 45) % 2) ? 1.0f : -1.0f;

					for (tries = 0; tries < 2; tries++, side = -side)
					{
						struct collision_result below;
						real_point3d from = here;
						real_vector3d down = { 0.0f, 0.0f, -1.6f };

						/* (right of his facing is +lx: forward (cos, sin), right (sin, -cos)) */
						from.x += side * 1.2f * sinf(yaw), from.y -= side * 1.2f * cosf(yaw), from.z += 0.6f;
						if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) |
							FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit) |
							FLAG(_collision_test_front_facing_surfaces_bit), &from, &down, unit, &below) && below.point.z > here.z - 0.7f)
						{
							lx = 0.8f * side;
							break;
						}
					}
				}
				if (d < 4.0f)
					ly = -0.6f;
			}
		}
		else
			hp.retreating = FALSE;
	}
	/* (a place he died at, stood at again with no headway: stepped 4 units away from it, as a player who died there would) */
	{
		int k;

		for (k = 0; k < hp.death_place_count && hp.enemy == NONE; k++)
		{
			real_point3d *p = &hp.death_places[k];

			if (play_distance2d(&here, p) < 5.0f && fabsf(here.z - p->z) < 2.0f && now - hp.headway_time > 90)
			{
				struct player_control *control = player_control_get(0);
				real away = atan2f(here.y - p->y, here.x - p->x), relative = away - (control ? (real)control->desired_angles.yaw : away);

				ly = cosf(relative), lx = -sinf(relative);
				if (now - hp.avoid_logged > 900 || now < hp.avoid_logged)
				{
					hp.avoid_logged = now;
					h2_run_log("play", "avoid: he stands where he died (%.1f %.1f %.1f): a step away", p->x, p->y, p->z);
				}
				break;
			}
		}
	}
	/* (leaving a vehicle: X held half a second, no stick) */
	if (seated && now < hp.exit_hold_until)
		buttons = PAD_ACTION, lx = ly = 0.0f;
	/* (walker combat: his weapon empty - magazine and reserve - and another carried with rounds: Y, at most every
	2 s. HALO_H2_PLAY_COMBAT_OLD set: not) */
	if (!seated && !HALO_ENV_ONCE("HALO_H2_PLAY_COMBAT_OLD") && (now - hp.last_switch > 60 || now < hp.last_switch))
	{
		struct unit_datum *u = (struct unit_datum *)object_get(unit);
		long held = u->unit.current_weapon_index != NONE ? unit_inventory_get_weapon(unit, u->unit.current_weapon_index) : NONE;
		struct weapon_datum *w = held != NONE ? weapon_try_and_get(held) : NULL;

		if (w && !w->weapon.magazines[0].rounds_loaded && !w->weapon.magazines[0].rounds_total)
		{
			short slot;

			for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
			{
				long other = u->unit.weapon_object_indices[slot];
				struct weapon_datum *o = other != NONE && other != held ? weapon_try_and_get(other) : NULL;

				if (o && (o->weapon.magazines[0].rounds_loaded || o->weapon.magazines[0].rounds_total ||
					weapon_definition_get(o->definition_index)->weapon.magazines.count == 0))
				{
					hp.last_switch = now;
					buttons |= 64; /* (Y) */
					h2_run_log("play", "weapon: %s empty - switching to %s", tag_get_name(w->definition_index), tag_get_name(o->definition_index));
					break;
				}
			}
		}
	}
	if (lx != 0.0f || ly != 0.0f || buttons)
		test_input_hold_pad(lx, ly, 0.0f, 0.0f, buttons, 3);
}

#else

void h2_play_level(char const *level) { (void)level; }
void h2_play_update(void) {}
void h2_play_summary(char const *why) { (void)why; }

#endif
