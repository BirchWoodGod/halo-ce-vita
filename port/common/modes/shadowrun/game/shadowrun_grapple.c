/*
SHADOWRUN_GRAPPLE.C

The Shadowrun prototype's Grapple, its 2005 build's tech (tech 5, its
slot item 6), as its executable has it: fired (its 0x15E9C0), a hook
flies along the aim; where it catches, the player is pulled to it and
hangs there; caught on another biped, that one is pulled to the player.
The biped's physics take the pull (its 0x162570, the states at its
unit's 0xBE4), its update counts the rope and the jump lets go (its
0x163ED0), its 0x15CA30 draws the line's scenery, its 0x15E8C0 lets go.

Its numbers are the unit data's second tech tag's (t2ed), the 2005
build's own fields (on a 2004 map, merged in by shadowrun_content.c):
0x180 its levels, 0x198 its hook (a projectile), 0x1A8 its line's scenery
("shadowrunstuff\grapple\grapple"), 0x1AC its range (15), 0x1B0 the
hook's speed (10 a second), 0x1B4 the pull's (8), 0x1B8 the velocity kept
when it lets go (0.4), 0x1BC the rope's ticks (30), effects at 0x1CC
(fire), 0x1DC and 0x1EC (caught), 0x1FC and 0x20C (bounced, material
31), 0x22C (the pull), 0x23C (arrived), 0x24C (let go hanging), 0x25C
(let go, or missed), 0x26C (the cable snapped), 0x380 the ticks a caught
biped is pulled (20), 0x390 its effect, 0x3A4 and 0x3AC its pull's speed
on the ground and in the air (4.5, 3).

States (its unit's 0xBE4): 0 none, 1 the hook flying, 2 pulled to it, 3
hanging there, 4 pulling a caught biped, 5 being pulled (that biped's).

Fired by grapple_request (the 2005 build fires it from the slot it is
put in, its 0x17AB30; until the slots take techs, the flashlight button
of a unit that has it). Not yet: the hook's projectile model and the
looping travel effects (its 0x750), which the line's scenery stands for.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "effects/effects.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "game/players.h"
#include "shadowrun_mode.h"
#include "shadowrun_abilities.h"
#include "shadowrun_grapple.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	SHADOWRUN_GRAPPLE_TECH = 5,
	SHADOWRUN_MAXIMUM_GRAPPLES = 32,
	/* (bipeds.c's: a biped's srud reference's index) */
	SHADOWRUN_GRAPPLE_BIPED_UNIT_DATA_INDEX = 0x468,
	/* the srud's t2ed reference's index */
	SHADOWRUN_GRAPPLE_UNIT_DATA_TECH2_INDEX = 0x14C,
	SHADOWRUN_GRAPPLE_COLLISION_FLAGS = 0x1000E9,
	/* its material that bounces the hook (31) */
	SHADOWRUN_GRAPPLE_BOUNCE_MATERIAL = 31,
	SHADOWRUN_GRAPPLE_COOLDOWN = 5,
	SHADOWRUN_GRAPPLE_STUCK_TICKS = 15,
};

/* the t2ed's fields */
enum
{
	_grapple_scenery = 0x1A8,
	_grapple_range = 0x1AC,
	_grapple_hook_speed = 0x1B0,
	_grapple_pull_speed = 0x1B4,
	_grapple_release_scale = 0x1B8,
	_grapple_rope_ticks = 0x1BC,
	_grapple_effect_fire = 0x1CC,
	_grapple_effect_caught_unit = 0x1DC,
	_grapple_effect_caught = 0x1EC,
	_grapple_effect_bounce_target = 0x1FC,
	_grapple_effect_bounce = 0x20C,
	_grapple_effect_pull = 0x22C,
	_grapple_effect_arrived = 0x23C,
	_grapple_effect_hang_release = 0x24C,
	_grapple_effect_release = 0x25C,
	_grapple_effect_snap = 0x26C,
	_grapple_target_ticks = 0x380,
	_grapple_effect_target = 0x390,
	_grapple_target_speed_ground = 0x3A4,
	_grapple_target_speed_air = 0x3AC,
};

enum
{
	_grapple_none = 0,
	_grapple_flying,
	_grapple_pulled,
	_grapple_hanging,
	_grapple_pulling,
	_grapple_being_pulled,
};

/* ---------- structures */

struct shadowrun_grapple
{
	boolean used;
	long unit_index;
	long state;              /* 0xBE4 */
	real_point3d hook;       /* 0xBCC */
	real_vector3d direction; /* 0xBD8 */
	long cooldown;           /* 0xBB4 */
	long rope_ticks;         /* 0xBB8 */
	long stuck_ticks;        /* 0xBBC */
	real_point3d last_position;
	long target_index;       /* 0xBF8 */
	long target_ticks;       /* 0xBF4 */
	long line_index;         /* 0x78C */
	boolean requested;
	boolean light_held;
};

/* ---------- globals */

static struct shadowrun_grapple shadowrun_grapples[SHADOWRUN_MAXIMUM_GRAPPLES];

/* ---------- private code */

static struct shadowrun_grapple *grapple_get(
	long unit_index,
	boolean add)
{
	long index;
	struct shadowrun_grapple *free_slot = NULL;

	for (index = 0; index < SHADOWRUN_MAXIMUM_GRAPPLES; index++)
	{
		struct shadowrun_grapple *grapple = &shadowrun_grapples[index];

		if (grapple->used && grapple->unit_index == unit_index && unit_index != NONE)
			return grapple;
		if (!free_slot && (!grapple->used || !object_try_and_get(grapple->unit_index)))
			free_slot = grapple;
	}
	if (!add || !free_slot)
		return NULL;
	if (free_slot->used && free_slot->line_index != NONE && object_try_and_get(free_slot->line_index))
		object_delete(free_slot->line_index);
	csmemset(free_slot, 0, sizeof(*free_slot));
	free_slot->used = TRUE;
	free_slot->unit_index = unit_index;
	free_slot->target_index = NONE;
	free_slot->line_index = NONE;
	free_slot->rope_ticks = -1;
	return free_slot;
}

/* the unit's t2ed (its 0x165B60), NULL without one */
static byte const *grapple_tech(
	long unit_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	byte const *biped_definition;
	byte const *unit_data;
	long index;

	if (!unit || unit->object.type != _object_type_biped)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	index = *(long const *)(biped_definition + SHADOWRUN_GRAPPLE_BIPED_UNIT_DATA_INDEX);
	if (index == NONE)
		return NULL;
	unit_data = (byte const *)tag_get(0x73727564 /* 'srud' */, index);
	index = unit_data ? *(long const *)(unit_data + SHADOWRUN_GRAPPLE_UNIT_DATA_TECH2_INDEX) : NONE;
	return index != NONE ? (byte const *)tag_get(0x74326564 /* 't2ed' */, index) : NULL;
}

static real grapple_real(byte const *tech, long offset) { return *(real const *)(tech + offset); }
static long grapple_long(byte const *tech, long offset) { return *(long const *)(tech + offset); }

/* one of its effects on a unit (its 0x7E080) */
static void grapple_effect(
	byte const *tech,
	long offset,
	long unit_index)
{
	long definition_index = grapple_long(tech, offset);

	if (definition_index != NONE && unit_index != NONE && object_try_and_get(unit_index))
		effect_new_from_object(definition_index, unit_index, unit_index, NONE, 0.0f, 0.0f, NULL, NULL);
}

static boolean grapple_has_tech(
	long unit_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);

	return unit && unit->unit.player_index != NONE &&
		shadowrun_abilities_tech_level(unit->unit.player_index, SHADOWRUN_GRAPPLE_TECH) > 0;
}

/* lets go (its 0x15E8C0): what moves keeps scale of its velocity */
static void grapple_release(
	struct shadowrun_grapple *grapple,
	byte const *tech,
	real scale)
{
	struct object_datum *object = object_get(grapple->unit_index);

	if (grapple->state == _grapple_flying || grapple->state == _grapple_pulled || grapple->state == _grapple_pulling)
		grapple_effect(tech, _grapple_effect_release, grapple->unit_index);
	if (grapple->state == _grapple_hanging)
		grapple_effect(tech, _grapple_effect_hang_release, grapple->unit_index);
	if (grapple->state == _grapple_pulled || grapple->state == _grapple_hanging || grapple->state == _grapple_pulling)
		scale_vector3d(&object->object.translational_velocity, scale, &object->object.translational_velocity);
	if (grapple->target_index != NONE)
	{
		struct shadowrun_grapple *target = grapple_get(grapple->target_index, FALSE);
		struct object_datum *target_object = object_try_and_get(grapple->target_index);

		if (target)
			target->state = _grapple_none;
		if (target_object)
			scale_vector3d(&target_object->object.translational_velocity, scale,
				&target_object->object.translational_velocity);
	}
	if (grapple->state != _grapple_none)
		shadowrun_mode_log("grapple: unit %08lX lets go (state %ld)", (unsigned long)grapple->unit_index, grapple->state);
	grapple->state = _grapple_none;
	grapple->target_index = NONE;
}

/* fired (its 0x15E9C0): with the rope out it lets go instead */
static void grapple_fire(
	struct shadowrun_grapple *grapple,
	byte const *tech)
{
	struct unit_datum *unit = unit_get(grapple->unit_index);

	if (grapple->cooldown > 0 || unit->object.parent_object_index != NONE)
		return;
	if (grapple->rope_ticks > 0)
	{
		grapple_release(grapple, tech, grapple_real(tech, _grapple_release_scale));
		return;
	}
	grapple_effect(tech, _grapple_effect_fire, grapple->unit_index);
	unit_get_camera_position(grapple->unit_index, &grapple->hook);
	grapple->direction = unit->unit.aiming_vector;
	grapple->target_index = NONE;
	grapple->cooldown = SHADOWRUN_GRAPPLE_COOLDOWN;
	grapple->rope_ticks = grapple_long(tech, _grapple_rope_ticks);
	grapple->state = _grapple_flying;
	shadowrun_mode_log("grapple: unit %08lX fires", (unsigned long)grapple->unit_index);
}

/* the hook's flight (its 0x162570's state 1): along its line at its speed
until it meets something, which it catches (or bounces off, or misses
into the sky); past the range, or with something between it and the
player, it lets go */
static void grapple_fly(
	struct shadowrun_grapple *grapple,
	byte const *tech)
{
	struct collision_result collision;
	real_vector3d step;
	real_vector3d back;
	real_point3d eye;
	real range = grapple_real(tech, _grapple_range);

	unit_get_camera_position(grapple->unit_index, &eye);
	scale_vector3d(&grapple->direction, grapple_real(tech, _grapple_hook_speed) / (real)TICKS_PER_SECOND, &step);
	if (!collision_test_vector(SHADOWRUN_GRAPPLE_COLLISION_FLAGS, &grapple->hook, &step, grapple->unit_index, &collision))
	{
		grapple->hook.x += step.i;
		grapple->hook.y += step.j;
		grapple->hook.z += step.k;
	}
	else
	{
		grapple->hook = collision.point;
		grapple->state = _grapple_none;
		if (collision.material_type == SHADOWRUN_GRAPPLE_BOUNCE_MATERIAL)
		{
			grapple_effect(tech, _grapple_effect_bounce, grapple->unit_index);
		}
		else if (collision.material_type == NONE)
		{
			grapple_effect(tech, _grapple_effect_release, grapple->unit_index);
		}
		else
		{
			struct object_datum *hit = collision.object_index != NONE ? object_try_and_get(collision.object_index) : NULL;

			grapple->state = _grapple_pulled;
			grapple_effect(tech, _grapple_effect_pull, grapple->unit_index);
			if (hit && hit->object.type == _object_type_biped)
			{
				struct shadowrun_grapple *target = grapple_get(collision.object_index, TRUE);

				if (target)
				{
					grapple->target_index = collision.object_index;
					grapple->state = _grapple_pulling;
					grapple->target_ticks = 0;
					target->state = _grapple_being_pulled;
					target->target_ticks = 0;
					vector_from_points3d(&hit->object.position, &object_get(grapple->unit_index)->object.position,
						&target->direction);
					normalize3d(&target->direction);
					grapple_effect(tech, _grapple_effect_target, collision.object_index);
				}
			}
			grapple_effect(tech, _grapple_effect_caught, grapple->unit_index);
			shadowrun_mode_log("grapple: unit %08lX caught %s at (%.2f %.2f %.2f)", (unsigned long)grapple->unit_index,
				grapple->state == _grapple_pulling ? "a biped" : "the world", grapple->hook.x, grapple->hook.y,
				grapple->hook.z);
		}
	}
	if (grapple->state == _grapple_none)
		return;
	if (distance_squared3d(&eye, &grapple->hook) > range * range)
	{
		grapple_release(grapple, tech, 1.0f);
		return;
	}
	vector_from_points3d(&grapple->hook, &eye, &back);
	if (collision_test_vector(SHADOWRUN_GRAPPLE_COLLISION_FLAGS, &grapple->hook, &back, grapple->unit_index, &collision) &&
		collision.object_index != grapple->target_index &&
		distance_squared3d(&collision.point, &grapple->hook) > 0.09f)
	{
		grapple_release(grapple, tech, 1.0f);
		grapple_effect(tech, _grapple_effect_snap, grapple->unit_index);
	}
}

/* the line (its 0x15CA30): the scenery at the hook along its line, while
the rope is out */
static void grapple_line(
	struct shadowrun_grapple *grapple,
	byte const *tech)
{
	real_vector3d up = *global_up3d;

	if (grapple->state == _grapple_none || grapple->state == _grapple_being_pulled)
	{
		if (grapple->line_index != NONE && object_try_and_get(grapple->line_index))
			object_delete(grapple->line_index);
		grapple->line_index = NONE;
		return;
	}
	if (fabsf(grapple->direction.k) > 0.99f)
		up = *global_forward3d;
	if (grapple->line_index == NONE || !object_try_and_get(grapple->line_index))
	{
		struct object_placement_data placement;
		long definition_index = grapple_long(tech, _grapple_scenery);

		grapple->line_index = NONE;
		if (definition_index == NONE)
			return;
		object_placement_data_new(&placement, definition_index, grapple->unit_index);
		placement.position = grapple->hook;
		placement.forward = grapple->direction;
		placement.up = up;
		grapple->line_index = object_new(&placement);
		return;
	}
	object_set_position(grapple->line_index, &grapple->hook, &grapple->direction, &up);
}

/* ---------- public code */

void shadowrun_grapple_request(
	long unit_index)
{
	struct shadowrun_grapple *grapple = grapple_has_tech(unit_index) ? grapple_get(unit_index, TRUE) : NULL;

	if (grapple)
		grapple->requested = TRUE;
}

void shadowrun_grapple_unit_update(
	long unit_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	struct shadowrun_grapple *grapple;
	byte const *tech;
	boolean light;

	if (!shadowrun_mode_active() || !unit || unit->object.type != _object_type_biped)
		return;
	grapple = grapple_get(unit_index, FALSE);
	light = TEST_FLAG(unit->unit.control_flags, _unit_control_integrated_light_bit);
	/* (a test's switch: fires every so many seconds) */
	if (!grapple && grapple_has_tech(unit_index) &&
		(light || getenv("HALO_SHADOWRUN_TEST_GRAPPLE")))
	{
		grapple = grapple_get(unit_index, TRUE);
	}
	if (!grapple)
		return;
	tech = grapple_tech(unit_index);
	if (!tech || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		grapple->state = _grapple_none;
		if (tech)
			grapple_line(grapple, tech);
		return;
	}
	if (light && !grapple->light_held && grapple_has_tech(unit_index))
		grapple->requested = TRUE;
	grapple->light_held = light;
	{
		char const *test = getenv("HALO_SHADOWRUN_TEST_GRAPPLE");
		static unsigned long test_tick;

		if (test && unit->unit.player_index != NONE && grapple_has_tech(unit_index) &&
			++test_tick % (unsigned long)(MAX(atol(test), 1) * TICKS_PER_SECOND) == 0)
		{
			grapple->requested = TRUE;
		}
	}
	/* (its 0x163ED0: the cooldown, the rope's ticks; the jump lets go) */
	if (grapple->cooldown > 0)
		grapple->cooldown--;
	if (grapple->state == _grapple_flying || grapple->state == _grapple_pulled || grapple->state == _grapple_pulling)
		grapple->rope_ticks = grapple_long(tech, _grapple_rope_ticks);
	else if (grapple->rope_ticks >= 0)
		grapple->rope_ticks--;
	if (grapple->requested)
		grapple_fire(grapple, tech);
	grapple->requested = FALSE;
	if (TEST_FLAG(unit->unit.control_flags, _unit_control_jump_bit) &&
		(grapple->state == _grapple_pulled || grapple->state == _grapple_hanging || grapple->state == _grapple_pulling))
	{
		grapple_release(grapple, tech, grapple_real(tech, _grapple_release_scale));
	}
	/* (its flight counts nothing as stuck) */
	if (grapple->state == _grapple_flying)
	{
		grapple->stuck_ticks = 0;
		grapple_fly(grapple, tech);
	}
	if (grapple->state == _grapple_pulling)
	{
		struct object_datum *target = grapple->target_index != NONE ? object_try_and_get(grapple->target_index) : NULL;
		struct shadowrun_grapple *pulled = grapple->target_index != NONE ? grapple_get(grapple->target_index, FALSE) : NULL;

		grapple->target_ticks++;
		if (!target || !pulled || pulled->state != _grapple_being_pulled ||
			grapple->target_ticks >= grapple_long(tech, _grapple_target_ticks))
		{
			grapple_release(grapple, tech, grapple_real(tech, _grapple_release_scale));
		}
		else
		{
			grapple->hook = target->object.position;
			vector_from_points3d(&target->object.position, &unit->object.position, &pulled->direction);
			normalize3d(&pulled->direction);
		}
	}
	/* (its stuck count, 0xBBC: ticks it hardly moved) */
	if (grapple->state == _grapple_flying || distance_squared3d(&unit->object.position, &grapple->last_position) >= 2.5e-05f)
		grapple->stuck_ticks = 0;
	else
		grapple->stuck_ticks++;
	grapple->last_position = unit->object.position;
	grapple_line(grapple, tech);
}

boolean shadowrun_grapple_biped_physics(
	long biped_index,
	boolean airborne,
	real_vector3d *velocity,
	real_vector3d *movement_desired)
{
	struct shadowrun_grapple *grapple;
	struct object_datum *object;
	byte const *tech;

	if (!shadowrun_mode_active() || !(grapple = grapple_get(biped_index, FALSE)) || grapple->state == _grapple_none ||
		!(tech = grapple_tech(biped_index)))
	{
		return FALSE;
	}
	object = object_get(biped_index);
	switch (grapple->state)
	{
	case _grapple_pulled:
	{
		real_vector3d toward;

		if (distance_squared3d(&object->object.position, &grapple->hook) < 0.1225f ||
			grapple->stuck_ticks > SHADOWRUN_GRAPPLE_STUCK_TICKS)
		{
			grapple->state = _grapple_hanging;
			grapple_effect(tech, _grapple_effect_arrived, biped_index);
			shadowrun_mode_log("grapple: unit %08lX hangs at (%.2f %.2f %.2f), %.2f from its hook%s", (unsigned long)biped_index,
				object->object.position.x, object->object.position.y, object->object.position.z,
				sqrtf(distance_squared3d(&object->object.position, &grapple->hook)),
				grapple->stuck_ticks > SHADOWRUN_GRAPPLE_STUCK_TICKS ? " (stuck)" : "");
			return FALSE;
		}
		vector_from_points3d(&object->object.position, &grapple->hook, &toward);
		normalize3d(&toward);
		scale_vector3d(&toward, grapple_real(tech, _grapple_pull_speed) / (real)TICKS_PER_SECOND, velocity);
		break;
	}
	case _grapple_hanging:
	{
		/* (until there is ground under it) */
		struct collision_result collision;
		real_point3d from = object->object.position;
		real_vector3d down = { 0.0f, 0.0f, -0.4f };

		from.z += 0.2f;
		*velocity = *global_zero_vector3d;
		if (collision_test_vector(SHADOWRUN_GRAPPLE_COLLISION_FLAGS, &from, &down, biped_index, &collision))
		{
			grapple_effect(tech, _grapple_effect_hang_release, biped_index);
			grapple->state = _grapple_none;
			return FALSE;
		}
		break;
	}
	case _grapple_being_pulled:
	{
		byte const *puller_tech = tech;

		grapple->target_ticks++;
		scale_vector3d(&grapple->direction, grapple_real(puller_tech, airborne ? _grapple_target_speed_air :
			_grapple_target_speed_ground) / (real)TICKS_PER_SECOND, velocity);
		break;
	}
	default:
		return FALSE;
	}
	*movement_desired = *global_zero_vector3d;
	return TRUE;
}

void shadowrun_grapple_reset(
	void)
{
	csmemset(shadowrun_grapples, 0, sizeof(shadowrun_grapples));
}
