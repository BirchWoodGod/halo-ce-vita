/*
SHADOWRUN_ABILITIES.C

The Shadowrun prototype's abilities on its units, in Shadowrun mode only
(shadowrun_mode.c). Its executable keeps them in its units' objects (0xA80
bytes there, Halo's biped 0x480); here they are a table of our own beside
the players' units, so Halo's unit layout and game state are as they were.
Read from its executable in Ghidra and written fresh on our engine.

Teleport (magic 1) first. Its data is the unit's magic1 tag: the biped's
srud (a reference in Halo's padding, 0x45C), whose magic1 (0x100) is an
m1ed: a cooldown (0x80, ticks), the tick of the blink (0x84, counted down
from it), the time unseen (0x88, seconds), the distance (0x8C) and three
pairs of an effect and a damage effect (windup 0x90/0xA0, before 0xB0/0xC0,
after 0xD0/0xE0). The cast (its 0x15FB50) takes the unit's direction: its
velocity, else straight up standing still (down while 0xAC4, its own
state, is set; along its throttle when it pushes); the blink (0x1585C0)
moves its middle that far along it and looks there, among 45 points around
it, for the first that is not in the level and has room to stand, else it
stays where it was.

The cast is the button its maps' controller preset (the globals'
Shadowrun block, 0x90: 15) puts on abstract button 13, the left trigger,
the one Halo's grenade throw is on too: a player's grenade button.

What a unit owns is bought (shadowrun_buy_menu.c): an ability is a count
(its unit's 0x490 int[18], one at most), a tech a level (0x4D8 int[16]).
Its selected slot (0x534) is 0 for the grenade, else an ability's index
plus one: the grenade button throws with the grenade selected and casts
with a magic (its 0x9B810). Casting costs essence (0xA74, a float from 0
at the unit's start): the m1ed's level block (0xF0, 0x200 each, by the
unit's level 0x730, 0 here) has the cost at 0x100 (2), none in a vehicle
seat; it comes back (its 0x168B60) at the srud level block's (0x160,
0xA00 each) 0x404 a second once 0x408 seconds have passed since the last
spend (0xA78 counts the ticks), up to 0x400 less what tech holds (0xA7C,
0xA6C: not yet, nothing holds any here).

Not yet: the damage effects (camera shakes), the unseen time's move out of
the level (0 on its maps: the blink is in one tick), its 0xAC4 state, the
other magic and the tech's effects. Kept outside the game state: a saved
game or a network client does not carry it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/errors.h"
#include "effects/effects.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "objects/object_types.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "game/players.h"
#include "halo_port_limits.h"
#include "shadowrun_mode.h"
#include "shadowrun_abilities.h"

#include <stddef.h>

#include <math.h>
#include <string.h>

/* ---------- constants */

enum
{
	SHADOWRUN_UNIT_DATA_TAG = 0x73727564,   /* 'srud' */
	SHADOWRUN_MAGIC1_TAG = 0x6D316564,      /* 'm1ed' */
	/* the biped's srud reference's index (its reference at 0x45C) */
	SHADOWRUN_BIPED_UNIT_DATA_INDEX = 0x468,
	/* the srud's magic1 reference's index (its reference at 0x100) */
	SHADOWRUN_UNIT_DATA_MAGIC1_INDEX = 0x10C,
	/* the selected magic slots (its unit's 0x534): 1 is Teleport */
	SHADOWRUN_MAGIC_TELEPORT = 1,
	/* its collision tests' flags (front-facing surfaces, the structure and
	water) */
	SHADOWRUN_TELEPORT_COLLISION_FLAGS = 0x61,
	NUMBER_OF_SHADOWRUN_TELEPORT_POINTS = 45,
};

/* ---------- structures */

/* the srud's level block's element (0xA00 bytes) as far as essence
reads it */
enum
{
	SHADOWRUN_UNIT_DATA_LEVELS = 0x160,
	SHADOWRUN_UNIT_DATA_LEVEL_SIZE = 0xA00,
	SHADOWRUN_LEVEL_ESSENCE_MAXIMUM = 0x400,     /* long */
	SHADOWRUN_LEVEL_ESSENCE_PER_SECOND = 0x404,  /* real */
	SHADOWRUN_LEVEL_ESSENCE_DELAY = 0x408,       /* real, seconds */
	/* the m1ed's level block's element (0x200 bytes): the cast's cost */
	SHADOWRUN_MAGIC_LEVEL_SIZE = 0x200,
	SHADOWRUN_MAGIC_LEVEL_ESSENCE = 0x100,       /* long */
};

/* the m1ed tag, as far as Teleport reads it */
struct shadowrun_teleport_definition
{
	byte unknown00[0x80];
	long cooldown_ticks;               /* 0x80 */
	long blink_tick;                   /* 0x84 */
	real unseen_seconds;               /* 0x88 */
	real distance;                     /* 0x8C */
	struct tag_reference windup_effect;       /* 0x90 */
	struct tag_reference windup_damage;       /* 0xA0 */
	struct tag_reference before_effect;       /* 0xB0 */
	struct tag_reference before_damage;       /* 0xC0 */
	struct tag_reference after_effect;        /* 0xD0 */
	struct tag_reference after_damage;        /* 0xE0 */
	struct tag_block levels;                  /* 0xF0 */
};

typedef char verify_shadowrun_teleport_definition_after_damage[
	offsetof(struct shadowrun_teleport_definition, after_damage) == 0xE0 ? 1 : -1];

/* a player's unit's abilities (its own unit's 0x43C to 0x478, 0x534) */
struct shadowrun_unit_abilities
{
	long unit_index;
	long charges[NUMBER_OF_SHADOWRUN_ABILITIES]; /* 0x490 */
	long tech[NUMBER_OF_SHADOWRUN_TECH];          /* 0x4D8 */
	long selected_slot;                /* 0x534 */
	boolean cast_requested;
	char antimagic_grenades;           /* 0x2E4 */
	real essence;                      /* 0xA74 */
	long essence_ticks;                /* 0xA78 */
	long cooldown;                     /* 0x43C */
	real_vector3d direction;           /* 0x440 */
	real distance;                     /* 0x44C, 0: the tag's */
	boolean teleporting;               /* 0x450 */
	boolean unseen;                    /* 0x452 */
	long unseen_ticks;                 /* 0x454 */
	real_point3d start;                /* 0x464 */
	real_vector3d forward;             /* 0x470 */
};

/* ---------- globals */

/* the offsets around the blink's end it looks at, in its own frame, each
times 0.6 (its table at 0x2935E0) */
static real const shadowrun_teleport_points[NUMBER_OF_SHADOWRUN_TELEPORT_POINTS][3] =
{
	{ 1.0f, 0.0f, 0.0f }, { 1.0f, -1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 1.0f }, { 1.0f, -1.0f, 1.0f },
	{ 1.0f, 1.0f, 1.0f }, { 1.0f, 0.0f, -1.0f }, { 1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, -1.0f },
	{ 0.5f, 0.0f, 0.0f }, { 0.5f, -1.0f, 0.0f }, { 0.5f, 1.0f, 0.0f }, { 0.5f, 0.0f, 1.0f }, { 0.5f, -1.0f, 1.0f },
	{ 0.5f, 1.0f, 1.0f }, { 0.5f, 0.0f, -1.0f }, { 0.5f, -1.0f, -1.0f }, { 0.5f, 1.0f, -1.0f },
	{ 0.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, -1.0f, 1.0f },
	{ 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, -1.0f, -1.0f }, { 0.0f, 1.0f, -1.0f },
	{ -0.5f, 0.0f, 0.0f }, { -0.5f, -1.0f, 0.0f }, { -0.5f, 1.0f, 0.0f }, { -0.5f, 0.0f, 1.0f }, { -0.5f, -1.0f, 1.0f },
	{ -0.5f, 1.0f, 1.0f }, { -0.5f, 0.0f, -1.0f }, { -0.5f, -1.0f, -1.0f }, { -0.5f, 1.0f, -1.0f },
	{ -1.0f, 0.0f, 0.0f }, { -1.0f, -1.0f, 0.0f }, { -1.0f, 1.0f, 0.0f }, { -1.0f, 0.0f, 1.0f }, { -1.0f, -1.0f, 1.0f },
	{ -1.0f, 1.0f, 1.0f }, { -1.0f, 0.0f, -1.0f }, { -1.0f, -1.0f, -1.0f }, { -1.0f, 1.0f, -1.0f },
};

static struct shadowrun_unit_abilities shadowrun_units[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];

/* ---------- private code */

/* the player's unit's abilities, started again for a new unit */
static struct shadowrun_unit_abilities *shadowrun_unit_abilities_get(
	long unit_index,
	long player_index)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct shadowrun_unit_abilities *abilities;

	if (!VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS))
		return NULL;
	abilities = &shadowrun_units[absolute_index];
	/* (a new unit owns nothing: its executable keeps all of it in the
	unit's object) */
	if (abilities->unit_index != unit_index)
	{
		csmemset(abilities, 0, sizeof(*abilities));
		abilities->unit_index = unit_index;
	}
	return abilities;
}

/* the player's unit's abilities, NULL without a unit */
static struct shadowrun_unit_abilities *shadowrun_player_abilities(
	long player_index)
{
	struct player_datum *player;

	if (!shadowrun_mode_active() || player_index == NONE)
		return NULL;
	player = player_try_and_get(player_index);
	if (!player || player->unit_index == NONE)
		return NULL;
	return shadowrun_unit_abilities_get(player->unit_index, player_index);
}

/* a tag block's element, NULL past its count */
static byte const *shadowrun_block_element(
	struct tag_block const *block,
	long index,
	long size)
{
	if (!block || index < 0 || index >= block->count || !block->address)
		return NULL;
	return (byte const *)tag_block_get_element_with_size(block, index, size);
}

/* the unit's srud level (its 0x156F10: the level block's element at the
unit's level, 0x730, 0 here) */
static byte const *shadowrun_unit_level(
	struct unit_datum *unit)
{
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;

	if (unit->object.type != _object_type_biped)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	if (unit_data_index == NONE)
		return NULL;
	unit_data = (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index);
	return unit_data ? shadowrun_block_element((struct tag_block const *)(unit_data + SHADOWRUN_UNIT_DATA_LEVELS),
		0, SHADOWRUN_UNIT_DATA_LEVEL_SIZE) : NULL;
}

/* essence back (its 0x168B60): once the delay has passed since the last
spend, the level's rate a second, up to its most; the delay counted
before that */
static void shadowrun_essence_update(
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	byte const *level = shadowrun_unit_level(unit);
	real maximum = level ? (real)*(long const *)(level + SHADOWRUN_LEVEL_ESSENCE_MAXIMUM) : 0.0f;
	real per_second = level ? *(real const *)(level + SHADOWRUN_LEVEL_ESSENCE_PER_SECOND) : 0.0f;
	real delay = level ? *(real const *)(level + SHADOWRUN_LEVEL_ESSENCE_DELAY) : 0.0f;

	if ((real)abilities->essence_ticks >= delay * (real)TICKS_PER_SECOND)
		abilities->essence = PIN(abilities->essence + per_second * (1.0f / (real)TICKS_PER_SECOND), 0.0f, maximum);
	else
		abilities->essence_ticks++;
}

/* essence spent (its 0x15CD00): FALSE, and nothing spent, without enough */
static boolean shadowrun_essence_spend(
	struct shadowrun_unit_abilities *abilities,
	real cost)
{
	if (cost == 0.0f)
		return TRUE;
	if (abilities->essence - cost < 0.0f)
		return FALSE;
	abilities->essence -= cost;
	abilities->essence_ticks = 0;
	return TRUE;
}

/* the unit's Teleport (its magic1 tag: its 0x157000), or NULL */
static struct shadowrun_teleport_definition const *shadowrun_teleport_definition(
	struct unit_datum *unit)
{
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;
	long magic_index;

	if (unit->object.type != _object_type_biped)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	if (unit_data_index == NONE)
		return NULL;
	unit_data = (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index);
	magic_index = unit_data ? *(long const *)(unit_data + SHADOWRUN_UNIT_DATA_MAGIC1_INDEX) : NONE;
	if (magic_index == NONE)
		return NULL;
	return (struct shadowrun_teleport_definition const *)tag_get(SHADOWRUN_MAGIC1_TAG, magic_index);
}

/* an effect on the unit, as its 0x79230 makes them */
static void shadowrun_unit_effect(
	long unit_index,
	struct tag_reference const *effect)
{
	if (effect->index != NONE)
		effect_new_from_object(effect->index, unit_index, unit_index, NONE, 0.0f, 0.0f, NULL, NULL);
}

/* the cast (its 0x15FB50): the direction now, the blink in the tag's ticks */
static void shadowrun_teleport_cast(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	struct shadowrun_teleport_definition const *teleport)
{
	real throttle_squared;

	byte const *level;
	real cost;

	if (abilities->cooldown >= 1)
		return;
	/* (its level's cost, none in a seat) */
	level = shadowrun_block_element(&teleport->levels, 0, SHADOWRUN_MAGIC_LEVEL_SIZE);
	cost = level && unit->object.parent_object_index == NONE ?
		(real)*(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0.0f;
	if (!shadowrun_essence_spend(abilities, cost))
	{
		shadowrun_mode_log("teleport: unit %08lX has %.2f essence, needs %.0f", (unsigned long)unit_index,
			abilities->essence, cost);
		return;
	}
	abilities->distance = 0.0f;
	abilities->unseen_ticks = (long)floorf(teleport->unseen_seconds * (real)TICKS_PER_SECOND + 0.5f);
	abilities->direction = unit->object.translational_velocity;
	throttle_squared = magnitude_squared3d(&unit->unit.throttle);
	if (magnitude_squared3d(&abilities->direction) >= 0.0003f)
	{
		normalize3d(&abilities->direction);
	}
	else if (throttle_squared <= 0.3f)
	{
		/* (standing still: straight up) */
		abilities->direction.i = 0.0f;
		abilities->direction.j = 0.0f;
		abilities->direction.k = 1.0f;
	}
	else
	{
		/* (along the throttle, level, turned as the unit faces) */
		real yaw = (real)atan2(unit->unit.throttle.j, unit->unit.throttle.i) +
			(real)atan2(unit->object.forward.j, unit->object.forward.i);

		abilities->direction.i = (real)cos(yaw);
		abilities->direction.j = (real)sin(yaw);
		abilities->direction.k = 0.0f;
	}
	abilities->cooldown = teleport->cooldown_ticks;
	abilities->teleporting = TRUE;
	shadowrun_unit_effect(unit_index, &teleport->windup_effect);
	shadowrun_mode_log("teleport: cast by unit %08lX, direction (%.2f %.2f %.2f)", (unsigned long)unit_index,
		abilities->direction.i, abilities->direction.j, abilities->direction.k);
}

/* the blink's end: the first of its points around the end with room, else
where it started */
static void shadowrun_teleport_arrive(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	struct shadowrun_teleport_definition const *teleport)
{
	real distance = abilities->distance == 0.0f ? teleport->distance : abilities->distance;
	real_point3d end;
	real_matrix4x3 frame;
	real_vector3d room;
	short point_index;

	end.x = abilities->start.x + distance * abilities->direction.i;
	end.y = abilities->start.y + distance * abilities->direction.j;
	end.z = abilities->start.z + distance * abilities->direction.k;
	matrix4x3_from_point_and_vectors(&frame, &end, &unit->object.forward, &unit->object.up);
	room.i = global_up3d->i * 0.35f;
	room.j = global_up3d->j * 0.35f;
	room.k = global_up3d->k * 0.35f;
	for (point_index = 0; point_index < NUMBER_OF_SHADOWRUN_TELEPORT_POINTS; point_index++)
	{
		real_point3d offset, candidate;
		struct collision_result collision;

		offset.x = shadowrun_teleport_points[point_index][0] * 0.6f;
		offset.y = shadowrun_teleport_points[point_index][1] * 0.6f;
		offset.z = shadowrun_teleport_points[point_index][2] * 0.6f;
		matrix4x3_transform_point(&frame, &offset, &candidate);
		if (collision_test_point(SHADOWRUN_TELEPORT_COLLISION_FLAGS, &candidate, NONE))
			continue;
		if (collision_test_pill(SHADOWRUN_TELEPORT_COLLISION_FLAGS, &candidate, &room, 0.1f, NONE, &collision))
			continue;
		object_set_position(unit_index, &candidate, &abilities->forward, NULL);
		shadowrun_mode_log("teleport: unit %08lX arrived at point %d (%.2f %.2f %.2f)", (unsigned long)unit_index,
			point_index, candidate.x, candidate.y, candidate.z);
		break;
	}
	if (point_index == NUMBER_OF_SHADOWRUN_TELEPORT_POINTS)
	{
		object_set_position(unit_index, &abilities->start, &abilities->forward, NULL);
		shadowrun_mode_log("teleport: unit %08lX found no room, stays", (unsigned long)unit_index);
	}
	shadowrun_unit_effect(unit_index, &teleport->after_effect);
}

/* the blink (its 0x1585C0), each tick of a cast */
static void shadowrun_teleport_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	struct shadowrun_teleport_definition const *teleport)
{
	if (abilities->cooldown == teleport->blink_tick + 1)
		shadowrun_unit_effect(unit_index, &teleport->before_effect);
	if (!abilities->teleporting)
		return;
	if (abilities->cooldown == teleport->blink_tick)
	{
		abilities->start = unit->object.bounding_sphere_center;
		abilities->forward = unit->object.forward;
		abilities->unseen = TRUE;
		/* (its own moves the unit out of the level while unseen; unseen
		for no time on its maps, so it is not moved here) */
		if (unit->object.parent_object_index != NONE)
			abilities->unseen_ticks = 0;
	}
	if (!abilities->unseen)
		return;
	if (abilities->unseen_ticks > 0)
	{
		abilities->unseen_ticks--;
		return;
	}
	abilities->unseen = FALSE;
	abilities->teleporting = FALSE;
	shadowrun_teleport_arrive(unit_index, unit, abilities, teleport);
}

/* ---------- public code */

void shadowrun_abilities_unit_update(
	long unit_index)
{
	struct unit_datum *unit;
	struct shadowrun_unit_abilities *abilities;
	struct shadowrun_teleport_definition const *teleport;

	if (!shadowrun_mode_active())
		return;
	unit = unit_get(unit_index);
	/* (a player's unit: the cast is a player's button) */
	if (unit->unit.player_index == NONE || unit->object.type != _object_type_biped)
		return;
	abilities = shadowrun_unit_abilities_get(unit_index, unit->unit.player_index);
	if (!abilities)
		return;
	shadowrun_essence_update(unit, abilities);
	teleport = shadowrun_teleport_definition(unit);
	/* (the cast: its 0x169A87, the button with a magic selected) */
	if (abilities->cast_requested && teleport &&
		abilities->selected_slot == SHADOWRUN_MAGIC_TELEPORT &&
		abilities->charges[_shadowrun_magic_teleport] > 0 &&
		!TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		shadowrun_teleport_cast(unit_index, unit, abilities, teleport);
	}
	abilities->cast_requested = FALSE;
	if (teleport && abilities->selected_slot == SHADOWRUN_MAGIC_TELEPORT)
		shadowrun_teleport_update(unit_index, unit, abilities, teleport);
	if (abilities->cooldown > 0)
		abilities->cooldown--;
}

void shadowrun_abilities_reset(
	void)
{
	csmemset(shadowrun_units, 0, sizeof(shadowrun_units));
}

long shadowrun_abilities_count(
	long player_index,
	long ability)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities && VALID_INDEX(ability, NUMBER_OF_SHADOWRUN_ABILITIES) ? abilities->charges[ability] : 0;
}

long shadowrun_abilities_selected(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities ? abilities->selected_slot : 0;
}

/* its 0x15D050: the first ability it has after the selected one; else the
grenade when it has any grenade; else the first it has up to the selected
one; else none (0) */
long shadowrun_abilities_next(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);
	struct player_datum *player;
	long slot;
	short grenade;

	if (!abilities)
		return 0;
	for (slot = abilities->selected_slot; slot < NUMBER_OF_SHADOWRUN_ABILITIES; slot++)
	{
		if (abilities->charges[slot] > 0)
			return slot + 1;
	}
	player = player_get(player_index);
	for (grenade = 0; grenade < NUMBER_OF_UNIT_GRENADE_TYPES; grenade++)
	{
		if (unit_get_grenade_count(player->unit_index, grenade) > 0)
			return 0;
	}
	if (abilities->antimagic_grenades > 0)
		return 0;
	for (slot = 0; slot <= abilities->selected_slot && slot < NUMBER_OF_SHADOWRUN_ABILITIES; slot++)
	{
		if (abilities->charges[slot] > 0)
			return slot + 1;
	}
	return 0;
}

void shadowrun_abilities_select(
	long player_index,
	long slot)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (abilities && slot >= 0 && slot <= NUMBER_OF_SHADOWRUN_ABILITIES &&
		(slot == 0 || abilities->charges[slot - 1] > 0))
	{
		abilities->selected_slot = slot;
	}
}

long shadowrun_abilities_tech_level(
	long player_index,
	long tech)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities && VALID_INDEX(tech, NUMBER_OF_SHADOWRUN_TECH) ? abilities->tech[tech] : 0;
}

boolean shadowrun_abilities_give(
	long player_index,
	long ability)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (!abilities || !VALID_INDEX(ability, NUMBER_OF_SHADOWRUN_ABILITIES) || abilities->charges[ability] == 1)
		return FALSE;
	abilities->charges[ability] = 1;
	shadowrun_mode_log("player %08lX has %s", (unsigned long)player_index, shadowrun_abilities_slot_name(ability + 1));
	return TRUE;
}

void shadowrun_abilities_give_tech(
	long player_index,
	long tech,
	boolean add)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (!abilities || !VALID_INDEX(tech, NUMBER_OF_SHADOWRUN_TECH))
		return;
	abilities->tech[tech] = MAX(abilities->tech[tech] + (add ? 1 : -1), 0);
	shadowrun_mode_log("player %08lX tech %ld at level %ld (its effect: not yet)", (unsigned long)player_index, tech,
		abilities->tech[tech]);
}

long shadowrun_abilities_antimagic_grenades(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities ? abilities->antimagic_grenades : 0;
}

void shadowrun_abilities_add_antimagic_grenade(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (abilities && abilities->antimagic_grenades < 2)
		abilities->antimagic_grenades++;
}

void shadowrun_abilities_request_cast(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (abilities)
		abilities->cast_requested = TRUE;
}

boolean shadowrun_abilities_essence(
	long player_index,
	real *essence,
	long *maximum)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);
	byte const *level;

	if (!abilities)
		return FALSE;
	level = shadowrun_unit_level(unit_get(abilities->unit_index));
	*essence = abilities->essence;
	*maximum = level ? *(long const *)(level + SHADOWRUN_LEVEL_ESSENCE_MAXIMUM) : 0;
	return TRUE;
}

char const *shadowrun_abilities_slot_name(
	long slot)
{
	static char const *const names[NUMBER_OF_SHADOWRUN_ABILITIES + 1] =
	{
		"Grenade", "Teleport", "Gust", "Tree of Life", "Resurrection", "Strangle", "Summon Elemental",
		"Spirit Animal", "Pillar of Salt", "Ghost", "magic_unused2", "magic_unused3", "magic_unused4",
		"magic_unused5", "magic_unused6", "magic_unused7", "magic_unused8", "magic_unused9", "magic_unused10",
	};

	return slot >= 0 && slot <= NUMBER_OF_SHADOWRUN_ABILITIES ? names[slot] : "";
}
