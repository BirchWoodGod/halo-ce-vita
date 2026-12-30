/*
H3_HITREG.C

Halo 3 games: what the host needs to register hits the way Halo 3 does
(network_damage.c's Halo 3 part, at its end), and the test aid that
measures it.

Halo 3's model (Aaron Summers' Halo 3 decomp, summers-aaron, commit f0728e3):

- A client fires its own shot at once and sends the host a weapon fire
  event (simulation_game_weapons.cpp:569, event_payload_encode). For a
  projectile that travels instantaneously (its flag 5) and hit an object in
  its first update, the event carries the impact: the object, its node, and
  the point in that node's space (weapons.cpp:5366-5392). Nothing else does.
- The host puts that point on its own copy of the object as the object is
  now, by the node's matrix now (simulation_game_weapons.cpp:1436), turns
  the shooter to the event's aim (:1456) and fires the weapon itself
  (:1489), each projectile aimed at its point (weapons.cpp:5236-5259). There
  is no history: the host's world is as it is when the event comes.
- Everything else is the host's own projectile: a shot that hit nothing in
  its first update, a rocket, a grenade, a plasma bolt. The client's own
  copy deals nothing (damage.cpp:381, game_uses_predicted_simulation).

Here:

- h3_hitreg_note_impact: each projectile impact's projectile, noted before
  its damage is dealt (h3_spec_weapons.c's h3_spec_projectile_scale, which
  projectiles.c asks for every impact's scale).
- h3_hitreg_instant_reach: how far a projectile that travels
  instantaneously, whose impact damage that is, goes in its first update
  (its initial speed: a tick's way); -1 for none. Found once a game for
  each damage (h3_hitreg_forget empties the table at a new game).
- h3_hitreg_test_update: the duel test aid (below).

The duel (HALO_NETWORK_TEST_DUEL=<distance in world units>, every machine
of a loopback match, tools/h2_loopback_match.py): player 0 shoots player 1.
- The host stands player 1 that far from player 0, in sight, whenever they
  are more than 3 world units off it or out of sight three seconds running
  (player 0 first at HALO_NETWORK_TEST_DUEL_SPOT="x y z", when given), gives
  player 0 the weapon HALO_NETWORK_TEST_DUEL_WEAPON names (its other weapons
  taken away, a new one when it is nearly empty), and logs each machine's
  host evidence counts every 5 seconds.
- Player 0's machine (HALO_NETWORK_TEST_DUEL_ROLE=shoot) turns to the
  center of player 1 as it has him each tick, and pulls the trigger every
  HALO_NETWORK_TEST_DUEL_FIRE_TICKS (18) while he is in sight and within
  4 world units of the distance; each pull is logged.
- Player 1's machine (HALO_NETWORK_TEST_DUEL_ROLE=strafe) faces player 0 and
  strafes left and right, turning every 10 to 30 ticks.
*/

#include "cseries.h"
#include "h2_projectiles.h"
#include "game/game.h"
#include "game/players.h"
#include "items/projectiles.h"
#include "items/projectile_definitions.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "physics/collisions.h"
#include "physics/collision_usage.h"
#include "scenario/scenario.h"
#include "cache/cache_files.h"
#include "tag_files/tag_files.h"
#include "units/units.h"
#include "../host_evidence.h"
#include "items/weapon_definitions.h"

#include <stdio.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
long distributed_latest_host_time(void);
boolean game_in_progress(void);
void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);

/* ---------- each impact's projectile */

static struct
{
	long time;
	long projectile_index;
	real_point3d point;
	real flown;
} h3_hitreg_impact = { NONE, NONE };

/* (HALO_H3_HITREG_DEBUG, read once) */
static int h3_hitreg_debug = -1;

boolean halo3_mode_active(void);

void h3_hitreg_note_impact(
	long projectile_index,
	real_point3d const *point)
{
	struct projectile_datum *projectile;

	/* (a Halo 3 game's only) */
	if (!halo3_mode_active())
		return;
	projectile = (struct projectile_datum *)object_try_and_get(projectile_index);
	if (!projectile || !point)
		return;
	h3_hitreg_impact.time = game_time_get();
	h3_hitreg_impact.projectile_index = projectile_index;
	h3_hitreg_impact.point = *point;
	h3_hitreg_impact.flown = projectile->projectile.odometer + distance3d(&projectile->object.position, point);
	if (h3_hitreg_debug < 0)
		h3_hitreg_debug = getenv("HALO_H3_HITREG_DEBUG") != NULL;
	if (h3_hitreg_debug)
		platform_log("h3 hitreg: impact of %s (owner player %lx) at %.2f flown (tick %ld)", tag_get_name(projectile->definition_index),
			(unsigned long)projectile->object.owner_player_index, (double)h3_hitreg_impact.flown, (long)h3_hitreg_impact.time);
}

/* whether the damage is the impact noted this tick (its origin the point),
and how far its projectile had flown */
boolean h3_hitreg_noted_impact(
	struct damage_data const *damage,
	real *flown)
{
	if (h3_hitreg_impact.time != game_time_get() || h3_hitreg_impact.projectile_index == NONE ||
		damage->origin.x != h3_hitreg_impact.point.x || damage->origin.y != h3_hitreg_impact.point.y ||
		damage->origin.z != h3_hitreg_impact.point.z)
	{
		return FALSE;
	}
	*flown = h3_hitreg_impact.flown;
	return TRUE;
}

/* ---------- a shot that travels instantaneously */

static real h3_hitreg_instant_reach_uncached(
	long damage_definition_index)
{
	struct tag_iterator iterator;
	long tag_index;

	tag_iterator_new(&iterator, PROJECTILE_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		struct projectile_definition const *definition = projectile_definition_get(tag_index);
		struct h2_projectile_port const *port = h2_projectile_port(definition);

		if (port && TEST_FLAG(port->flags, _h2_projectile_travels_instantaneously_bit) &&
			definition->projectile.impact_damage.index == damage_definition_index)
		{
			/* (world units a tick: its first update's way) */
			return definition->projectile.initial_velocity;
		}
	}
	return -1.0f;
}

/* (each damage's reach, found once a game: h3_hitreg_forget empties it) */
#define H3_HITREG_REACH_CACHE_SIZE 64
static struct
{
	long damage_definition_index;
	real reach;
} h3_hitreg_reaches[H3_HITREG_REACH_CACHE_SIZE];
static short h3_hitreg_reach_count;

real h3_hitreg_instant_reach(
	long damage_definition_index)
{
	short index;
	real reach;

	if (damage_definition_index == NONE)
		return -1.0f;
	for (index = 0; index < h3_hitreg_reach_count; index++)
	{
		if (h3_hitreg_reaches[index].damage_definition_index == damage_definition_index)
			return h3_hitreg_reaches[index].reach;
	}
	reach = h3_hitreg_instant_reach_uncached(damage_definition_index);
	if (h3_hitreg_reach_count < H3_HITREG_REACH_CACHE_SIZE)
	{
		h3_hitreg_reaches[h3_hitreg_reach_count].damage_definition_index = damage_definition_index;
		h3_hitreg_reaches[h3_hitreg_reach_count].reach = reach;
		h3_hitreg_reach_count++;
	}
	return reach;
}

/* (a new game, network_damage_new_game) the reaches and the impact noted,
forgotten: the next map's tags are not this one's */
void h3_hitreg_forget(
	void)
{
	h3_hitreg_reach_count = 0;
	h3_hitreg_impact.time = NONE;
	h3_hitreg_impact.projectile_index = NONE;
}

/* ---------- the duel test aid */

static struct
{
	int checked;
	real distance;
	int role; /* 0 the host's, 1 shoot, 2 strafe */
	long fire_ticks;
	long last_fire;
	long pulls;
	long stages;
	long strafe_until;
	float strafe;
	long last_evidence;
	long last_tick;
	long last_check;
	long unseen;
	boolean has_spot;
	real_point3d spot;
	long weapon_definition;
	char weapon[64];
	unsigned long seed;
} duel;

static struct player_datum *duel_player(
	short absolute_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) == absolute_index)
			return player;
	}
	return NULL;
}

static long duel_living_unit(
	struct player_datum *player)
{
	struct object_datum *object;

	if (!player || player->unit_index == NONE || !(object = object_try_and_get(player->unit_index)) ||
		TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		return NONE;
	}
	return player->unit_index;
}

/* a clear line from the shooter's camera to the point (the structure and
scenery alone) */
static boolean duel_in_sight(
	long shooter_unit,
	real_point3d const *point)
{
	struct collision_result collision;
	real_point3d camera;
	boolean blocked;

	if (global_current_collision_user_depth >= MAXIMUM_COLLISION_USER_STACK_DEPTH)
		return FALSE;
	unit_get_camera_position(shooter_unit, &camera);
	global_current_collision_users[global_current_collision_user_depth++] = _collision_user_debugging;
	blocked = collision_test_line(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit), &camera, point,
		object_get_ultimate_parent(shooter_unit), &collision);
	--global_current_collision_user_depth;
	if (blocked && getenv("HALO_NETWORK_TEST_DUEL_SIGHT_LOG"))
		platform_log("network test: duel: sight blocked: type %d object %lx t %.2f at (%.2f %.2f %.2f) from (%.2f %.2f %.2f) to (%.2f %.2f %.2f)",
			(int)collision.type, (unsigned long)collision.object_index, (double)collision.t, (double)collision.point.x,
			(double)collision.point.y, (double)collision.point.z, (double)camera.x, (double)camera.y, (double)camera.z,
			(double)point->x, (double)point->y, (double)point->z);
	return !blocked;
}

/* (the host) player 1 stood the distance from player 0, in sight, on the
ground */
static void duel_stage(
	long shooter_unit,
	long target_unit)
{
	struct object_datum *shooter = object_get(shooter_unit);
	short attempt;

	/* (HALO_NETWORK_TEST_DUEL_SPOT="x y z": player 0 stood there first, the
	same place every time) */
	if (duel.has_spot && distance3d(&shooter->object.position, &duel.spot) > 1.0f)
	{
		object_set_position(shooter_unit, &duel.spot, NULL, NULL);
		platform_log("network test: duel: player 0 stood at the spot (host tick %ld)", (long)game_time_get());
	}

	for (attempt = 0; attempt < 72; attempt++)
	{
		/* (36 ways round, at the distance and 2 world units nearer) */
		real angle = (real)(duel.stages * 7 + attempt) * 0.1745329f;
		real distance = attempt < 36 ? duel.distance : duel.distance - 2.0f;
		real_point3d position = shooter->object.position;
		real_point3d center, below;
		struct location location;
		struct collision_result collision;
		boolean ground;

		position.x += cosf(angle) * distance;
		position.y += sinf(angle) * distance;
		position.z += 2.0f;
		center = position;
		center.z += 0.6f;
		scenario_location_from_point(&location, &position);
		if (location.cluster_index == NONE)
			continue;
		below = position;
		below.z -= 8.0f;
		if (global_current_collision_user_depth >= MAXIMUM_COLLISION_USER_STACK_DEPTH)
			return;
		global_current_collision_users[global_current_collision_user_depth++] = _collision_user_debugging;
		ground = collision_test_line(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit),
			&position, &below, NONE, &collision);
		--global_current_collision_user_depth;
		if (!ground)
			continue;
		position.z = collision.point.z + 0.1f;
		center = position;
		center.z += 0.6f;
		scenario_location_from_point(&location, &center);
		if (location.cluster_index == NONE || !duel_in_sight(shooter_unit, &center))
			continue;
		object_set_position(target_unit, &position, NULL, NULL);
		duel.stages++;
		platform_log("network test: duel: stage %ld: player 1 at %.1f wu from player 0 (host tick %ld)", duel.stages,
			(double)duel.distance, (long)game_time_get());
		return;
	}
	duel.stages++;
	platform_log("network test: duel: nowhere to stand player 1 (host tick %ld)", (long)game_time_get());
}

/* (the host) player 0 given the duel's weapon (HALO_NETWORK_TEST_DUEL_WEAPON, a
weapon tag's name has it), in hand, and a new one when it runs low */
static void duel_arm(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct object_placement_data data;
	long held = NONE;
	long weapon_index;
	short slot;

	if (duel.weapon_definition == NONE)
	{
		struct tag_iterator iterator;
		long tag_index;

		tag_iterator_new(&iterator, WEAPON_DEFINITION_TAG);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			if (strstr(tag_get_name(tag_index), duel.weapon))
			{
				duel.weapon_definition = tag_index;
				break;
			}
		}
		if (duel.weapon_definition == NONE)
		{
			platform_log("network test: duel: no weapon '%s'", duel.weapon);
			duel.weapon[0] = 0;
			return;
		}
	}
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long carried = unit->unit.weapon_object_indices[slot];

		if (carried != NONE && object_get(carried)->definition_index == duel.weapon_definition)
			held = carried;
		/* (no other weapon: the duel's is in hand) */
		else if (carried != NONE)
		{
			object_delete(carried);
			platform_log("network test: duel: player 0's other weapon taken away (host tick %ld)", (long)game_time_get());
		}
	}
	if (held != NONE)
	{
		struct weapon_datum *weapon = weapon_get(held);

		if (weapon->weapon.magazines[0].rounds_total + weapon->weapon.magazines[0].rounds_loaded >= 4)
			return;
		object_delete(held);
	}
	object_placement_data_new(&data, duel.weapon_definition, NONE);
	data.position = object_get(unit_index)->object.position;
	weapon_index = object_new(&data);
	if (weapon_index == NONE)
		return;
	if (!unit_add_weapon_to_inventory(unit_index, weapon_index, TRUE))
	{
		object_delete(weapon_index);
		return;
	}
	platform_log("network test: duel: player 0 given %s (host tick %ld)", tag_get_name(duel.weapon_definition),
		(long)game_time_get());
}

void h3_hitreg_test_update(
	boolean host)
{
	struct player_datum *shooter_player;
	struct player_datum *target_player;
	long shooter_unit, target_unit;
	long now = game_time_get();

	if (!duel.checked)
	{
		char const *distance = getenv("HALO_NETWORK_TEST_DUEL");
		char const *role = getenv("HALO_NETWORK_TEST_DUEL_ROLE");
		char const *fire = getenv("HALO_NETWORK_TEST_DUEL_FIRE_TICKS");

		duel.checked = 1;
		duel.distance = distance ? (real)atof(distance) : 0.0f;
		duel.role = host ? 0 : role && !strcmp(role, "shoot") ? 1 : role && !strcmp(role, "strafe") ? 2 : -1;
		duel.fire_ticks = fire && atoi(fire) > 0 ? atoi(fire) : 18;
		duel.last_fire = duel.last_evidence = duel.last_tick = duel.last_check = duel.weapon_definition = NONE;
		snprintf(duel.weapon, sizeof(duel.weapon), "%s", getenv("HALO_NETWORK_TEST_DUEL_WEAPON") ? getenv("HALO_NETWORK_TEST_DUEL_WEAPON") : "");
		duel.seed = 12345;
		{
			char const *spot = getenv("HALO_NETWORK_TEST_DUEL_SPOT");
			float x, y, z;

			duel.has_spot = spot && sscanf(spot, "%f %f %f", &x, &y, &z) == 3;
			if (duel.has_spot)
				duel.spot.x = x, duel.spot.y = y, duel.spot.z = z;
		}
		if (duel.distance > 0.0f)
			platform_log("network test: duel at %.1f wu, role %d, a pull every %ld ticks, weapon '%s'", (double)duel.distance,
				duel.role, duel.fire_ticks, duel.weapon);
	}
	/* (once a tick: the caller's is every frame) */
	if (!(duel.distance > 0.0f) || duel.role < 0 || !game_in_progress() || now == duel.last_tick)
		return;
	duel.last_tick = now;
	shooter_player = duel_player(0);
	target_player = duel_player(1);
	shooter_unit = duel_living_unit(shooter_player);
	target_unit = duel_living_unit(target_player);
	if (duel.role == 0)
	{
		/* (each machine's evidence, every 5 seconds) */
		if (duel.last_evidence == NONE || now - duel.last_evidence >= 5 * TICKS_PER_SECOND || now < duel.last_evidence)
		{
			long machine;

			duel.last_evidence = now;
			for (machine = 0; machine < 4; machine++)
			{
				if (!host_evidence_total(machine))
					continue;
				platform_log("network test: duel: evidence machine %ld: movement %lu vehicle %lu hit_report %lu clock %lu "
					"line_of_sight %lu malformed %lu line_of_sight_taken %lu (host tick %ld)", machine,
					host_evidence_count(machine, _host_evidence_movement), host_evidence_count(machine, _host_evidence_vehicle),
					host_evidence_count(machine, _host_evidence_hit_report), host_evidence_count(machine, _host_evidence_clock),
					host_evidence_count(machine, _host_evidence_line_of_sight),
					host_evidence_count(machine, _host_evidence_malformed),
					host_evidence_count(machine, _host_evidence_line_of_sight_taken), now);
			}
		}
		if (shooter_unit != NONE && duel.weapon[0])
			duel_arm(shooter_unit);
		if (shooter_unit != NONE && target_unit != NONE &&
			(duel.last_check == NONE || now - duel.last_check >= TICKS_PER_SECOND || now < duel.last_check))
		{
			struct object_datum *target = object_get(target_unit);
			real gap;

			duel.last_check = now;
			gap = distance3d(&object_get(shooter_unit)->object.position, &target->object.position);
			/* (out of sight three checks running, or off the distance) */
			duel.unseen = duel_in_sight(shooter_unit, &target->object.bounding_sphere_center) ? 0 : duel.unseen + 1;
			if (fabsf(gap - duel.distance) > 3.0f || duel.unseen >= 3)
			{
				duel.unseen = 0;
				duel_stage(shooter_unit, target_unit);
			}
		}
		return;
	}
	if (shooter_unit == NONE || target_unit == NONE)
	{
		test_input_hold_pad(0.0f, 0.0f, 0.0f, 0.0f, 0, 0);
		return;
	}
	{
		long own = duel.role == 1 ? shooter_unit : target_unit;
		long other = duel.role == 1 ? target_unit : shooter_unit;
		struct object_datum *other_object = object_get(other);
		real_point3d camera;
		real_vector3d facing;
		real gap;

		unit_get_camera_position(own, &camera);
		vector_from_points3d(&camera, &other_object->object.bounding_sphere_center, &facing);
		gap = normalize3d(&facing);
		if (gap > 0.0f)
			player_control_set_facing(0, &facing);
		if (duel.role == 2)
		{
			if (now >= duel.strafe_until || now < duel.strafe_until - TICKS_PER_SECOND)
			{
				duel.seed = duel.seed * 1103515245UL + 12345UL;
				duel.strafe = duel.strafe > 0.0f ? -1.0f : 1.0f;
				duel.strafe_until = now + 10 + (long)((duel.seed >> 16) % 21);
			}
			/* (held until the next tick's: a pad is read every frame) */
			test_input_hold_pad(duel.strafe, 0.0f, 0.0f, 0.0f, 0, 100000);
			return;
		}
		if (duel.last_fire != NONE && now - duel.last_fire < duel.fire_ticks && now >= duel.last_fire)
			return;
		if (fabsf(distance3d(&object_get(own)->object.position, &other_object->object.position) - duel.distance) > 4.0f ||
			!duel_in_sight(own, &other_object->object.bounding_sphere_center))
		{
			return;
		}
		duel.last_fire = now;
		duel.pulls++;
		test_input_hold_pad(0.0f, 0.0f, 0.0f, 0.0f, 1, 6);
		platform_log("network test: duel: pull %ld at %.1f wu (tick %ld, host tick %ld)", duel.pulls, (double)gap, now,
			distributed_latest_host_time());
	}
}
