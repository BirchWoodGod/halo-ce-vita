/*
SHADOWRUN_TEST_CARRY.C

A test's switch for the Shadowrun prototype (HALO_SHADOWRUN_TEST_CARRY=1,
logged): the first local player walks to the artifact, picks it up as any
player does (walking over it) and walks it to its capture point, on the
paths the campaign's AI searches (ai/path.c), with its own stick. Nothing is
moved by hand: a round won so is a real score, on a host or on a network
client of one (a dedicated server's game).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "math/real_math.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "items/weapons.h"
#include "physics/collisions.h"
#include "ai/path.h"
#include "shadowrun_mode.h"
#include "shadowrun_test_carry.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* (game_engine_shadowrun.c) the artifact's capture point */
boolean game_engine_shadowrun_capture_point_position(real_point3d *point);

static struct
{
	boolean logged;
	long next_search_tick;
	real_point3d waypoint;
	boolean have_waypoint;
	real_point3d last_position;
	long last_moved_tick;
	long jump_until_tick;
	long straight_until_tick;
	long near_tick;
	long side_until_tick;
	real side;
	real best_distance;
	long jumps;
	boolean carrying;
	long log_tick;
} carry;

static struct path_state carry_path_state;

/* the surface under a point (as the bots find theirs) */
static long carry_surface_below(
	real_point3d const *point,
	real_point3d *ground)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -6.0f };

	start.z += 0.4f;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			&start, &down, NONE, &collision) && collision.type == _collision_result_structure)
	{
		if (ground)
			*ground = collision.point;
		return collision.surface_index;
	}
	return NONE;
}

/* the artifact: one lying in the world (the weapon that is a flag, with no
parent), or TRUE in carried when the unit holds one */
static boolean carry_find_artifact(
	long unit_index,
	real_point3d *position,
	boolean *carried)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct object_iterator iterator;
	struct object_datum *object;
	short slot;

	*carried = FALSE;
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		if (unit->unit.weapon_object_indices[slot] != NONE && weapon_is_flag(unit->unit.weapon_object_indices[slot]))
		{
			*carried = TRUE;
			return TRUE;
		}
	}
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		if (object->object.parent_object_index == NONE && weapon_is_flag(iterator.index))
		{
			*position = object->object.position;
			return TRUE;
		}
	}
	return FALSE;
}

/* the next point on the way to goal (the path's first step not already
reached), straight at it when no path is found */
static void carry_search(
	long unit_index,
	real_point3d const *goal)
{
	struct object_datum *object = object_get(unit_index);
	struct biped_datum *biped = biped_try_and_get(unit_index);
	struct path_input input;
	struct path_result result;
	real_point3d start = object->object.position;
	real_point3d goal_ground = *goal;
	long start_surface_index = biped && biped->biped.support_surface_index != NONE ?
		biped->biped.support_surface_index : carry_surface_below(&start, &start);
	long goal_surface_index = carry_surface_below(goal, &goal_ground);
	short step;

	carry.waypoint = *goal;
	carry.have_waypoint = TRUE;
	if (start_surface_index == NONE || goal_surface_index == NONE)
		return;
	path_input_new(&input, 0.3f, FALSE, unit_index);
	path_input_set_start(&input, &start, start_surface_index);
	path_state_new(&input, &carry_path_state, NULL);
	path_state_destination(&carry_path_state, &goal_ground, goal_surface_index, 1000.0f);
	path_state_find(&carry_path_state);
	csmemset(&result, 0, sizeof(result));
	if (!path_state_build_path(&carry_path_state, &result) || result.step_count <= 0)
		return;
	for (step = 0; step < result.step_count; step++)
	{
		real dx = result.steps[step].point.x - start.x;
		real dy = result.steps[step].point.y - start.y;

		if (dx * dx + dy * dy > 0.6f * 0.6f)
		{
			carry.waypoint = result.steps[step].point;
			return;
		}
	}
}

void shadowrun_test_carry_input(
	short local_player_index,
	real *throttle_forward,
	real *throttle_left,
	unsigned long *unit_control_flags)
{
	long player_index;
	struct player_datum *player;
	struct unit_datum *unit;
	real_point3d artifact;
	real_point3d goal;
	real_point3d const *target;
	boolean carried;
	long now = game_time_get();
	real dx, dy, length, look_x, look_y, look_length;

	if (local_player_index != 0 || !shadowrun_mode_active() || !getenv("HALO_SHADOWRUN_TEST_CARRY"))
		return;
	player_index = local_player_get_player_index(local_player_index);
	if (player_index == NONE)
		return;
	player = player_get(player_index);
	if (player->unit_index == NONE)
		return;
	unit = unit_get(player->unit_index);
	if (!carry.logged)
	{
		shadowrun_mode_log("test: the first local player walks the artifact to its capture point "
			"(HALO_SHADOWRUN_TEST_CARRY)");
		carry.logged = TRUE;
	}
	if (!carry_find_artifact(player->unit_index, &artifact, &carried) ||
		!game_engine_shadowrun_capture_point_position(&goal))
	{
		return;
	}
	/* ("goal": straight to the capture point, artifact or not) */
	if (!strcmp(getenv("HALO_SHADOWRUN_TEST_CARRY"), "goal"))
		carried = TRUE;
	target = carried ? &goal : &artifact;
	if (carried != carry.carrying)
	{
		shadowrun_mode_log("test: carry: %s", carried ? "has the artifact, to the capture point" : "to the artifact");
		carry.carrying = carried;
		carry.next_search_tick = 0;
		carry.best_distance = 0.0f;
	}
	/* (a new game: its clock started over) */
	if (carry.next_search_tick > now + TICKS_PER_SECOND || carry.last_moved_tick > now)
	{
		carry.next_search_tick = 0;
		carry.last_moved_tick = now;
		carry.log_tick = 0;
		carry.jump_until_tick = 0;
		carry.straight_until_tick = 0;
		carry.best_distance = 0.0f;
	}
	if (now >= carry.next_search_tick || !carry.have_waypoint)
	{
		carry_search(player->unit_index, target);
		carry.next_search_tick = now + TICKS_PER_SECOND / 2;
	}
	/* (stuck: not moved for a while, or near the target and no nearer for
	longer, a wall or a step in the way: a jump, and near it, a step aside
	and then straight at it) */
	{
		real tx = target->x - unit->object.position.x;
		real ty = target->y - unit->object.position.y;
		real distance = (real)sqrt(tx * tx + ty * ty);
		real mx = unit->object.position.x - carry.last_position.x;
		real my = unit->object.position.y - carry.last_position.y;

		if (mx * mx + my * my > 0.3f * 0.3f)
		{
			carry.last_position = unit->object.position;
			carry.last_moved_tick = now;
		}
		if (distance > 4.0f || carry.best_distance <= 0.0f || distance < carry.best_distance - 0.3f)
		{
			carry.best_distance = distance;
			carry.near_tick = now;
		}
		if (now - carry.last_moved_tick > 3 * TICKS_PER_SECOND / 2 || now - carry.near_tick > 3 * TICKS_PER_SECOND)
		{
			carry.jump_until_tick = now + 6;
			if (distance <= 4.0f)
			{
				/* (near: a step aside, one way then the other, then at it) */
				carry.straight_until_tick = now + 2 * TICKS_PER_SECOND;
				carry.side_until_tick = now + TICKS_PER_SECOND;
				carry.side = (carry.jumps & 1) ? 1.0f : -1.0f;
			}
			carry.last_moved_tick = now;
			carry.near_tick = now;
			carry.best_distance = distance;
			carry.jumps++;
		}
	}
	if (now < carry.jump_until_tick)
		SET_FLAG(*unit_control_flags, _unit_control_jump_bit, TRUE);
	if (now < carry.straight_until_tick)
	{
		carry.waypoint = *target;
		carry.next_search_tick = carry.straight_until_tick;
		if (now < carry.side_until_tick)
		{
			real tx = target->x - unit->object.position.x;
			real ty = target->y - unit->object.position.y;
			real tl = (real)sqrt(tx * tx + ty * ty);

			if (tl > 0.01f)
			{
				carry.waypoint.x = unit->object.position.x + (tx / tl) * 0.3f - (ty / tl) * carry.side * 2.0f;
				carry.waypoint.y = unit->object.position.y + (ty / tl) * 0.3f + (tx / tl) * carry.side * 2.0f;
			}
		}
	}
	/* (the stick toward the waypoint, in the frame the player looks in) */
	dx = carry.waypoint.x - unit->object.position.x;
	dy = carry.waypoint.y - unit->object.position.y;
	length = (real)sqrt(dx * dx + dy * dy);
	look_x = unit->unit.looking_vector.i;
	look_y = unit->unit.looking_vector.j;
	look_length = (real)sqrt(look_x * look_x + look_y * look_y);
	if (length < 0.05f || look_length < 0.01f)
		return;
	dx /= length;
	dy /= length;
	look_x /= look_length;
	look_y /= look_length;
	*throttle_forward = dx * look_x + dy * look_y;
	*throttle_left = dx * -look_y + dy * look_x;
	SET_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
	if (now >= carry.log_tick)
	{
		shadowrun_mode_log("test: carry: at (%.2f %.2f %.2f), toward (%.2f %.2f %.2f), %.1f from the %s, %ld jumps",
			unit->object.position.x, unit->object.position.y, unit->object.position.z,
			carry.waypoint.x, carry.waypoint.y, carry.waypoint.z,
			(real)sqrt((target->x - unit->object.position.x) * (target->x - unit->object.position.x) +
				(target->y - unit->object.position.y) * (target->y - unit->object.position.y)),
			carried ? "capture point" : "artifact", carry.jumps);
		carry.log_tick = now + 2 * TICKS_PER_SECOND;
	}
}
