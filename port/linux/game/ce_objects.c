/*
CE_OBJECTS.C

A Custom Edition 1.0.10 server's objects and players in our game
(ce_objects.h).

The server numbers its objects on the wire (1 to 511): each one it makes
(vehicle, biped, projectile, equipment, weapon, and the map's netgame items
by their place) is made here as the host's object of our own netcode's
client (network_objects_foreign_new), so the game itself deletes none of
them, and the map's own objects of those kinds go. Its updates move them
where it has them, its deletions delete them. Its players are ours by
their roster slot: a player's spawn gives that player the biped, its
weapons and its seat. The other players' actions drive their units as our
own netcode's relayed actions do (player_queues_new.c), and their places
put their units right.

Everything here comes from the server, so it is anyone's: a number past
the table, an object of the wrong kind, a definition that isn't a tag of
the right group, a place that isn't a number: refused, nothing changed.

Not yet (later steps): our own player's input and the server's corrections
of it, scores, kills and deaths, pickups' action results, reloads.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../include/halo_port_features.h"

#include "cseries.h"
#include "ce_objects.h"

#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)

#include "game/game.h"
#include "game/players.h"
#include "game/player_queues_new.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/biped_definitions.h"
#include "units/vehicle_definitions.h"
#include "items/items.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "items/equipment_definitions.h"
#include "items/projectile_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "network_distributed.h"
#include "../src/ce_correction.h"
#include "../src/ce_deltas.h"
#include "../src/ce_input.h"
#include "../src/ce_objects_read.h"

#include <math.h>
#include <stdio.h>

/* (elsewhere in the port) */
boolean tag_index_is_group(long tag_index, long group_tag);
void network_player_attach_unit(long player_index, long unit_index);
void network_player_detach_unit(long player_index);
void update_client_handle_relayed_action(short player_index, long update_number, struct player_action const *action,
	unsigned short const *control_flags, short count, boolean let_go_when_silent);

enum
{
	/* the server's object numbers: 9 bits, 0 none */
	CE_OBJECTS = 512,
	/* its player numbers: 5 bits */
	CE_PLAYERS = 32,
	/* a weapon index of 3 bits, a grenade's of 2: all set is none */
	CE_NO_WEAPON = 7,
	CE_NO_GRENADE = 3,
};

/* a place this far from the last (world units) is taken at once, nearer
is glided to */
#define CE_BLEND_DISTANCE 2.0f
/* the largest a place may be (the wire's own range) */
#define CE_WORLD_BOUND 5000.0f

enum
{
	DELTA_OBJECT_DELETION = 0,
	DELTA_PROJECTILE_UPDATE = 1,
	DELTA_EQUIPMENT_UPDATE = 2,
	DELTA_WEAPON_UPDATE = 3,
	DELTA_BIPED_UPDATE = 4,
	DELTA_VEHICLE_UPDATE = 5,
	DELTA_PLAYER_CREATE = 7,
	DELTA_PLAYER_SPAWN = 8,
	DELTA_PLAYER_EXIT_VEHICLE = 9,
	DELTA_UNIT_DROP_CURRENT_WEAPON = 27,
	DELTA_VEHICLE_NEW = 28,
	DELTA_BIPED_NEW = 29,
	DELTA_PROJECTILE_NEW = 30,
	DELTA_EQUIPMENT_NEW = 31,
	DELTA_WEAPON_NEW = 32,
	DELTA_REMOTE_PLAYER_ACTION = 37,
	DELTA_SUPER_REMOTE_PLAYERS_ACTION = 38,
	DELTA_REMOTE_PLAYER_POSITION = 39,
	DELTA_REMOTE_PLAYER_VEHICLE = 40,
	DELTA_REMOTE_PLAYER_TOTAL_BIPED = 41,
	DELTA_REMOTE_PLAYER_TOTAL_VEHICLE = 42,
	DELTA_NETGAME_EQUIPMENT_NEW = 47,
};

static struct
{
	boolean up;
	/* our player's roster slot */
	int our_slot;
	/* each number's object, NONE for none */
	long object[CE_OBJECTS];
	/* each server player number's roster slot (player_create), NONE: its
	own number */
	int slot[CE_PLAYERS];
	/* each server player number's handle (player_create), 0: not told */
	unsigned int handle[CE_PLAYERS];
	/* each player's last action (a partial update keeps the rest), and
	the updates relayed */
	struct ce_remote_player players[CE_PLAYERS];
	long action_number[CE_PLAYERS];
	/* statistics, for the log */
	long made, refused, deleted;
	/* our own actions as the server relays them back (it has them from our
	updates): all, those moving, those with the trigger's or the grenade's
	control flag */
	long ours_relayed, ours_moving, ours_firing, ours_throwing;
	/* other players' actions taken (and those firing), and action updates
	thrown away (another baseline, an old update, the first one) */
	long others_taken, others_firing, actions_dropped;
} ce_objects;

void platform_log(char const *format, ...);

/* a refusal: counted, and the first few in the log (why) */
static void refuse(const struct ce_delta *delta, char const *why)
{
	ce_objects.refused++;
	if (ce_objects.refused <= 16)
		platform_log("ce objects: delta %d refused: %s", delta->type, why);
}

/* ---------- reading */

static boolean word_of(const struct ce_delta *delta, int field, unsigned int *out)
{
	int count;
	const unsigned int *value = ce_delta_value(delta, field, &count);

	if (!value || count != 1)
		return FALSE;
	*out = *value;
	return TRUE;
}

static boolean place_valid(real_point3d const *point)
{
	return fabsf(point->x) <= CE_WORLD_BOUND && fabsf(point->y) <= CE_WORLD_BOUND &&
		fabsf(point->z) <= CE_WORLD_BOUND;
}

/* forward and up as a pair the game takes (else the defaults) */
static void axes_make(real_vector3d *forward, real_vector3d *up)
{
	real dot = forward->i * up->i + forward->j * up->j + forward->k * up->k;
	real length;

	up->i -= forward->i * dot;
	up->j -= forward->j * dot;
	up->k -= forward->k * dot;
	length = (real)sqrt(up->i * up->i + up->j * up->j + up->k * up->k);
	if (!(length > 0.001f) || !(fabsf(forward->i) + fabsf(forward->j) + fabsf(forward->k) > 0.001f))
	{
		forward->i = 1.0f;
		forward->j = 0.0f;
		forward->k = 0.0f;
		up->i = 0.0f;
		up->j = 0.0f;
		up->k = 1.0f;
		return;
	}
	up->i /= length;
	up->j /= length;
	up->k /= length;
}

/* whether the server's player number is ours (by its roster slot) */
static boolean ours(int number)
{
	int slot;

	if (number < 0 || number >= CE_PLAYERS)
		return FALSE;
	slot = ce_objects.slot[number] != NONE ? ce_objects.slot[number] : number;
	return slot == ce_objects.our_slot;
}

/* ---------- objects */

/* the object a number names, of the kinds in mask (NONE: none) */
static long object_of(unsigned int number, unsigned long mask)
{
	long object_index;

	if (number == 0 || number >= CE_OBJECTS)
		return NONE;
	object_index = ce_objects.object[number];
	if (object_index == NONE || !object_try_and_get_and_verify_type(object_index, mask))
		return NONE;
	return object_index;
}

static long object_field(const struct ce_delta *delta, int field, unsigned long mask)
{
	unsigned int number;

	return word_of(delta, field, &number) ? object_of(number, mask) : NONE;
}

static void forget(unsigned int number)
{
	if (number == 0 || number >= CE_OBJECTS || ce_objects.object[number] == NONE)
		return;
	network_objects_foreign_delete(ce_objects.object[number]);
	ce_objects.object[number] = NONE;
	ce_objects.deleted++;
}

/* our player for the server's player number */
long ce_objects_player(int number)
{
	struct data_iterator iterator;
	int slot;

	if (!ce_objects.up || number < 0 || number >= CE_PLAYERS || !player_data)
		return NONE;
	slot = ce_objects.slot[number] != NONE ? ce_objects.slot[number] : number;
	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
	{
		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) == slot)
			return iterator.datum_index;
	}
	return NONE;
}

long ce_objects_player_handle(unsigned int handle)
{
	int number;

	if (!ce_objects.up || !handle)
		return NONE;
	for (number = 0; number < CE_PLAYERS; number++)
	{
		if (ce_objects.handle[number] == handle)
			return ce_objects_player(number);
	}
	return NONE;
}

void ce_objects_player_left(int slot)
{
	int number;

	if (!ce_objects.up)
		return;
	for (number = 0; number < CE_PLAYERS; number++)
	{
		int at = ce_objects.slot[number] != NONE ? ce_objects.slot[number] : number;

		if (at != slot)
			continue;
		ce_objects.slot[number] = NONE;
		ce_objects.handle[number] = 0;
		ce_remote_player_reset(&ce_objects.players[number]);
		ce_objects.action_number[number] = 0;
	}
}

static void weapon_rounds(long weapon_index, int magazine, int total, boolean have_loaded, int loaded);

long ce_objects_slot_player(int slot)
{
	struct data_iterator iterator;

	if (!ce_objects.up || slot < 0 || slot >= CE_PLAYERS || !player_data)
		return NONE;
	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
	{
		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) == slot)
			return iterator.datum_index;
	}
	return NONE;
}

void ce_objects_weapon_rounds(long weapon_index, int magazine, int total, boolean have_loaded, int loaded)
{
	if (ce_objects.up && magazine >= 0 && total >= 0 && loaded >= 0)
		weapon_rounds(weapon_index, magazine, total, have_loaded, loaded);
}

long ce_objects_object(int number)
{
	return number > 0 && number < CE_OBJECTS && ce_objects.up ? ce_objects.object[number] : NONE;
}

/* a new object's placement: its definition (a tag of group), owner team
and player, place, axes and motion as read */
static boolean placement_start(struct ce_object_new const *read, long group, struct object_placement_data *placement)
{
	if (!tag_index_is_group((long)read->definition, group))
		return FALSE;
	object_placement_data_new(placement, (long)read->definition, NONE);
	if (read->owner_team != -1)
		placement->owner_team_index = (short)read->owner_team;
	if (read->owner_player != -1)
		placement->owner_player_index = ce_objects_player(read->owner_player);
	if (read->have_position)
	{
		placement->position.x = read->position[0];
		placement->position.y = read->position[1];
		placement->position.z = read->position[2];
	}
	if (read->have_forward)
	{
		placement->forward.i = read->forward[0];
		placement->forward.j = read->forward[1];
		placement->forward.k = read->forward[2];
	}
	if (read->have_up)
	{
		placement->up.i = read->up[0];
		placement->up.j = read->up[1];
		placement->up.k = read->up[2];
	}
	if (read->have_velocity)
	{
		placement->translational_velocity.i = read->velocity[0];
		placement->translational_velocity.j = read->velocity[1];
		placement->translational_velocity.k = read->velocity[2];
	}
	if (read->have_angular_velocity)
	{
		placement->angular_velocity.i = read->angular_velocity[0];
		placement->angular_velocity.j = read->angular_velocity[1];
		placement->angular_velocity.k = read->angular_velocity[2];
	}
	return TRUE;
}

/* made at its number (whatever had it gone): the object, or NONE */
static long make(int number, struct object_placement_data *placement)
{
	long object_index;

	forget((unsigned int)number);
	axes_make(&placement->forward, &placement->up);
	object_index = network_objects_foreign_new(placement);
	if (object_index == NONE)
	{
		ce_objects.refused++;
		if (ce_objects.refused <= 16)
			platform_log("ce objects: object %d couldn't be made", number);
		return NONE;
	}
	ce_objects.object[number] = object_index;
	ce_objects.made++;
	return object_index;
}

/* a magazine's rounds as the server has them (within what the weapon's
magazine holds) */
static void weapon_rounds(long weapon_index, int magazine, int total, boolean have_loaded, int loaded)
{
	struct weapon_datum *weapon = (struct weapon_datum *)object_try_and_get_and_verify_type(weapon_index,
		_object_mask_weapon);
	struct weapon_definition *definition;
	struct weapon_magazine_definition *magazine_definition;
	struct weapon_magazine *state;
	short total_maximum;

	if (!weapon)
		return;
	definition = weapon_definition_get(weapon->definition_index);
	if (magazine >= definition->weapon.magazines.count || magazine >= 2)
		return;
	magazine_definition = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, magazine,
		struct weapon_magazine_definition);
	total_maximum = MAX(magazine_definition->rounds_total_maximum, magazine_definition->rounds_total_initial);
	state = &weapon->weapon.magazines[magazine];
	state->rounds_total = (short)MIN((long)total, (long)total_maximum);
	if (have_loaded)
		state->rounds_loaded = (short)MIN((long)loaded, (long)magazine_definition->rounds_loaded_maximum);
}

static void weapon_age(long weapon_index, real age)
{
	struct weapon_datum *weapon = (struct weapon_datum *)object_try_and_get_and_verify_type(weapon_index,
		_object_mask_weapon);

	if (weapon)
		weapon->weapon.age = age;
}

/* a unit's grenades and vitality, those had */
static void unit_state(long unit_index, boolean have_grenades, int const grenades[2], boolean have_body, real body,
	boolean have_shield, real shield)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);

	if (!unit)
		return;
	if (have_grenades)
	{
		unit->unit.grenade_counts[0] = (char)grenades[0];
		unit->unit.grenade_counts[1] = (char)grenades[1];
	}
	if (have_body)
		unit->object.body_vitality = body;
	if (have_shield)
		unit->object.shield_vitality = shield;
}

static void object_new_delta(const struct ce_delta *delta)
{
	static long const groups[] = { VEHICLE_DEFINITION_TAG, BIPED_DEFINITION_TAG, PROJECTILE_DEFINITION_TAG,
		EQUIPMENT_DEFINITION_TAG, WEAPON_DEFINITION_TAG };
	struct ce_object_new read;
	struct object_placement_data placement;
	long object_index;
	int magazine, index;

	if (!ce_object_new_read(delta, &read))
	{
		refuse(delta, "a new object's number or place");
		return;
	}
	if (read.type == DELTA_NETGAME_EQUIPMENT_NEW)
	{
		struct scenario *scenario = global_scenario_get();
		struct scenario_netgame_equipment *equipment;

		if (!scenario || read.netgame_item >= scenario->netgame_equipment.count ||
			(!tag_index_is_group((long)read.definition, WEAPON_DEFINITION_TAG) &&
				!tag_index_is_group((long)read.definition, EQUIPMENT_DEFINITION_TAG)))
		{
			refuse(delta, "a netgame item's definition or place");
			return;
		}
		equipment = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment, read.netgame_item,
			struct scenario_netgame_equipment);
		object_placement_data_new(&placement, (long)read.definition, NONE);
		placement.position = equipment->position;
		vector3d_from_angle(&placement.forward, equipment->facing);
		object_index = make(read.number, &placement);
		if (object_index != NONE)
		{
			object_set_garbage(object_index, FALSE);
			if (TEST_FLAG(equipment->flags, 0) /* (created at rest: game_engine.c) */)
				SET_FLAG(object_get(object_index)->object.flags, _object_at_rest_bit, TRUE);
		}
		return;
	}
	index = read.type - DELTA_VEHICLE_NEW;
	if (index < 0 || index >= (int)NUMBEROF(groups) || !placement_start(&read, groups[index], &placement))
	{
		refuse(delta, "a new object's definition");
		return;
	}
	if (read.have_colors)
		csmemcpy(placement.change_colors, read.colors, MIN(sizeof(placement.change_colors), sizeof(read.colors)));
	object_index = make(read.number, &placement);
	if (object_index == NONE)
		return;
	if (read.type == DELTA_BIPED_NEW)
	{
		unit_state(object_index, read.have_grenades, read.grenades, read.have_body, read.body, read.have_shield,
			read.shield);
	}
	if (read.type == DELTA_WEAPON_NEW)
	{
		for (magazine = 0; magazine < 2; magazine++)
		{
			if (read.have_total[magazine])
				weapon_rounds(object_index, magazine, read.total[magazine], read.have_loaded[magazine], read.loaded[magazine]);
		}
		if (read.have_age)
			weapon_age(object_index, read.age);
	}
}

/* an object moved: to its place (a partial update's: what it had kept),
turned and going as the server says */
static void move(long object_index, real_point3d const *position, real_vector3d const *forward,
	real_vector3d const *up, real_vector3d const *velocity, real_vector3d const *angular_velocity)
{
	struct object_datum *object = object_get(object_index);
	real_vector3d valid_forward = forward ? *forward : object->object.forward;
	real_vector3d valid_up = up ? *up : object->object.up;

	/* (one carried goes with its carrier, and one in a unit's inventory
is out of the world: the server's updates of its weapons say where the
unit is) */
	if (object->object.parent_object_index != NONE ||
		!TEST_FLAG(object->object.flags, _object_connected_to_map_bit))
	{
		return;
	}
	axes_make(&valid_forward, &valid_up);
	network_objects_reconcile(object_index, position, &valid_forward, &valid_up, velocity, angular_velocity,
		CE_BLEND_DISTANCE);
}

static void object_update_delta(const struct ce_delta *delta)
{
	static unsigned long const masks[] = { _object_mask_projectile, _object_mask_equipment, _object_mask_weapon,
		_object_mask_biped, _object_mask_vehicle };
	struct ce_object_update read;
	struct object_datum *object;
	long object_index;
	int index = delta->type - DELTA_PROJECTILE_UPDATE;
	float last[3] = { 0.0f, 0.0f, 0.0f };
	unsigned int number = 0;

	/* (the object first: an offset is from its place now) */
	if (index >= 0 && index < (int)NUMBEROF(masks))
	{
		int count;
		const unsigned int *value = ce_delta_value(delta, delta->type == DELTA_VEHICLE_UPDATE ? 2 : 0, &count);

		if (value && count == 1)
			number = *value;
	}
	object_index = index >= 0 && index < (int)NUMBEROF(masks) ? object_of(number, masks[index]) : NONE;
	if (object_index == NONE)
	{
		refuse(delta, "an update of an object we don't have");
		return;
	}
	object = object_get(object_index);
	last[0] = object->object.position.x;
	last[1] = object->object.position.y;
	last[2] = object->object.position.z;
	if (!ce_object_update_read(delta, last, &read))
	{
		refuse(delta, "an update's object number");
		return;
	}
	if (read.have_position)
	{
		real_point3d position;
		real_vector3d velocity, angular_velocity, forward = object->object.forward, up = object->object.up;

		position.x = read.position[0];
		position.y = read.position[1];
		position.z = read.position[2];
		velocity.i = read.velocity[0];
		velocity.j = read.velocity[1];
		velocity.k = read.velocity[2];
		angular_velocity.i = read.angular_velocity[0];
		angular_velocity.j = read.angular_velocity[1];
		angular_velocity.k = read.angular_velocity[2];
		if (read.have_forward)
		{
			forward.i = read.forward[0];
			forward.j = read.forward[1];
			forward.k = read.forward[2];
		}
		if (read.have_up)
		{
			up.i = read.up[0];
			up.j = read.up[1];
			up.k = read.up[2];
		}
		move(object_index, &position, &forward, &up, read.have_velocity ? &velocity : NULL,
			read.have_angular_velocity ? &angular_velocity : NULL);
	}
	if (read.have_at_rest)
		SET_FLAG(object->object.flags, _object_at_rest_bit, read.at_rest ? TRUE : FALSE);
	if (read.type == DELTA_WEAPON_UPDATE)
	{
		struct weapon_datum *weapon = weapon_get(object_index);
		int magazine;

		for (magazine = 0; magazine < 2; magazine++)
		{
			if (read.have_total[magazine])
				weapon_rounds(object_index, magazine, read.total[magazine], FALSE, weapon->weapon.magazines[magazine].rounds_loaded);
		}
		if (read.have_age)
			weapon_age(object_index, read.age);
	}
	if (read.type == DELTA_BIPED_UPDATE)
	{
		unit_state(object_index, read.have_grenades, read.grenades, read.have_body, read.body, read.have_shield,
			read.shield);
	}
}

/* ---------- players */

static void player_spawn_delta(const struct ce_delta *delta)
{
	struct ce_player_spawn_read read;
	long player_index, unit_index, vehicle_index;
	struct player_datum *player;
	short slot;

	/* (the numbers in range: ce_objects_read.c) */
	if (!ce_player_spawn_read(delta, &read))
	{
		refuse(delta, "a spawn's player or biped number");
		return;
	}
	player_index = ce_objects_player(read.number);
	/* (a player spawns as a biped: a vehicle is no player's body) */
	unit_index = object_of((unsigned int)read.biped, _object_mask_biped);
	if (player_index == NONE || unit_index == NONE)
	{
		platform_log("ce objects: spawn of player %d refused: %s", read.number,
			player_index == NONE ? "no such player here" : "no such biped");
		refuse(delta, "a spawn");
		return;
	}
	platform_log("ce objects: player %d spawned%s", read.number, ours(read.number) ? " (ours)" : "");
	player = player_get(player_index);
	/* (no two players share a unit: another player's goes from them first) */
	{
		long holder_index = unit_get(unit_index)->unit.player_index;

		if (holder_index != NONE && holder_index != player_index && player_try_and_get(holder_index) &&
			player_get(holder_index)->unit_index == unit_index)
		{
			network_player_detach_unit(holder_index);
		}
	}
	if (player->unit_index != NONE && player->unit_index != unit_index)
		network_player_detach_unit(player_index);
	if (player->unit_index != unit_index)
		network_player_attach_unit(player_index, unit_index);
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT && slot < CE_OBJECTS_WEAPONS; slot++)
	{
		long weapon_index = object_of((unsigned int)read.weapons[slot], _object_mask_weapon);

		if (weapon_index != NONE)
			network_objects_foreign_set_weapon(unit_index, slot, weapon_index);
	}
	if (read.weapon >= 0 && read.weapon < MAXIMUM_WEAPONS_PER_UNIT &&
		unit_get(unit_index)->unit.weapon_object_indices[read.weapon] != NONE)
	{
		unit_get(unit_index)->unit.desired_weapon_index = (short)read.weapon;
	}
	vehicle_index = read.vehicle ? object_of((unsigned int)read.vehicle, _object_mask_unit) : NONE;
	if (vehicle_index != NONE)
		network_objects_set_seat(unit_index, vehicle_index, (short)read.seat);
}

/* the unit's weapon slot holding weapon_index (NONE: none) */
static short weapon_slot(long unit_index, long weapon_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	short slot;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		if (unit->unit.weapon_object_indices[slot] == weapon_index)
			return slot;
	}
	return NONE;
}

/* a remote player's action (ce_objects_read.c: a partial update's fields
not sent are its baseline's), relayed to its unit as our netcode's are */
static void remote_action(long player_index, const struct ce_delta *delta)
{
	struct player_action action;
	struct ce_remote_action *kept;
	unsigned short control_flags;
	int player;

	/* (onto the baseline the update names: ce_objects_read.c) */
	player = ce_remote_action_take(ce_objects.players, delta);
	if (player < 0)
	{
		ce_objects.actions_dropped++;
		return;
	}
	kept = &ce_objects.players[player].action;
	/* (ours, as the server has it from our updates: counted, for the log;
	our unit is our own input's, and the retail client takes none of these
	for its own player) */
	if (ours((int)player))
	{
		ce_objects.ours_relayed++;
		if (kept->control_flags & FLAG(_unit_control_weapon_primary_trigger_bit))
			ce_objects.ours_firing++;
		if (kept->control_flags & FLAG(_unit_control_throw_grenade_bit))
			ce_objects.ours_throwing++;
		if (fabsf(kept->forward) > 0.5f || fabsf(kept->left) > 0.5f)
			ce_objects.ours_moving++;
		return;
	}
	ce_objects.others_taken++;
	if (kept->control_flags & FLAG(_unit_control_weapon_primary_trigger_bit))
		ce_objects.others_firing++;
	csmemset(&action, 0, sizeof(action));
	action.control_flags = kept->control_flags;
	action.desired_facing.yaw = kept->yaw;
	action.desired_facing.pitch = kept->pitch;
	action.throttle.i = kept->forward;
	action.throttle.j = kept->left;
	action.primary_trigger = kept->primary_trigger ? 1.0f : 0.0f;
	action.desired_weapon_index = kept->weapon < 0 ? NONE : (short)kept->weapon;
	action.desired_grenade_index = kept->grenade < 0 ? NONE : (short)kept->grenade;
	action.desired_zoom_level = NONE;
	control_flags = (unsigned short)action.control_flags;
	ce_objects.action_number[player]++;
	update_client_handle_relayed_action((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index),
		ce_objects.action_number[player], &action, &control_flags, 1, FALSE);
}

/* a remote player's place: its unit's, or its vehicle's motion (read in
range by ce_objects_read.c, an offset from where it is now) */
static void remote_place(long player_index, int number, const struct ce_delta *delta)
{
	struct player_datum *player = player_get(player_index);
	long object_index = player->unit_index;
	struct ce_remote_place read;
	real_point3d position;
	real_vector3d velocity, angular_velocity, forward, up;
	float last[3];
	int vehicle;

	/* (ours: the server's corrections put it right, ce_session.c) */
	if (ours(number) || object_index == NONE || !object_try_and_get(object_index))
		return;
	vehicle = ce_remote_place_vehicle(delta);
	if (vehicle)
	{
		object_index = object_of((unsigned int)vehicle, _object_mask_vehicle);
		if (object_index == NONE)
			return;
	}
	else if (delta->type == DELTA_REMOTE_PLAYER_VEHICLE || delta->type == DELTA_REMOTE_PLAYER_TOTAL_VEHICLE ||
		object_get(object_index)->object.parent_object_index != NONE)
	{
		return;
	}
	position = object_get(object_index)->object.position;
	last[0] = position.x;
	last[1] = position.y;
	last[2] = position.z;
	if (!ce_remote_place_read(delta, last, &read))
		return;
	position.x = read.position[0];
	position.y = read.position[1];
	position.z = read.position[2];
	forward = object_get(object_index)->object.forward;
	up = object_get(object_index)->object.up;
	if (read.have_forward)
	{
		forward.i = read.forward[0];
		forward.j = read.forward[1];
		forward.k = read.forward[2];
	}
	if (read.have_up)
	{
		up.i = read.up[0];
		up.j = read.up[1];
		up.k = read.up[2];
	}
	velocity.i = read.velocity[0];
	velocity.j = read.velocity[1];
	velocity.k = read.velocity[2];
	angular_velocity.i = read.angular_velocity[0];
	angular_velocity.j = read.angular_velocity[1];
	angular_velocity.k = read.angular_velocity[2];
	move(object_index, &position, &forward, &up, read.have_velocity ? &velocity : NULL,
		read.have_angular_velocity ? &angular_velocity : NULL);
}

static void remote_player_delta(const struct ce_delta *delta)
{
	unsigned int number;
	long player_index;

	if (!word_of(delta, 0, &number) || number >= CE_PLAYERS)
		return;
	player_index = ce_objects_player((int)number);
	if (player_index == NONE)
		return;
	switch (delta->type)
	{
	case DELTA_REMOTE_PLAYER_ACTION:
	case DELTA_SUPER_REMOTE_PLAYERS_ACTION:
		remote_action(player_index, delta);
		break;
	case DELTA_REMOTE_PLAYER_POSITION:
	case DELTA_REMOTE_PLAYER_VEHICLE:
		remote_place(player_index, (int)number, delta);
		break;
	case DELTA_REMOTE_PLAYER_TOTAL_BIPED:
	case DELTA_REMOTE_PLAYER_TOTAL_VEHICLE:
		remote_action(player_index, delta);
		remote_place(player_index, (int)number, delta);
		break;
	}
}

/* ---------- public code */

void ce_objects_begin(int our_player)
{
	int index;

	csmemset(&ce_objects, 0, sizeof(ce_objects));
	ce_objects.up = TRUE;
	ce_objects.our_slot = our_player;
	for (index = 0; index < CE_OBJECTS; index++)
		ce_objects.object[index] = NONE;
	for (index = 0; index < CE_PLAYERS; index++)
	{
		ce_objects.slot[index] = NONE;
		ce_remote_player_reset(&ce_objects.players[index]);
	}
}

void ce_objects_end(void)
{
	if (ce_objects.up)
	{
		platform_log("ce objects: %ld made, %ld deleted, %ld refused", ce_objects.made, ce_objects.deleted,
			ce_objects.refused);
	}
	/* (the objects themselves go with the map) */
	ce_objects.up = FALSE;
}

boolean ce_objects_delta(const struct ce_delta *delta)
{
	unsigned int number;
	long unit_index;

	if (!ce_objects.up)
		return FALSE;
	switch (delta->type)
	{
	case DELTA_OBJECT_DELETION:
		if (word_of(delta, 0, &number))
			forget(number);
		return TRUE;
	case DELTA_PROJECTILE_UPDATE:
	case DELTA_EQUIPMENT_UPDATE:
	case DELTA_WEAPON_UPDATE:
	case DELTA_BIPED_UPDATE:
	case DELTA_VEHICLE_UPDATE:
		object_update_delta(delta);
		return TRUE;
	case DELTA_VEHICLE_NEW:
	case DELTA_BIPED_NEW:
	case DELTA_PROJECTILE_NEW:
	case DELTA_EQUIPMENT_NEW:
	case DELTA_WEAPON_NEW:
	case DELTA_NETGAME_EQUIPMENT_NEW:
		object_new_delta(delta);
		return TRUE;
	case DELTA_PLAYER_CREATE:
	{
		/* (a roster slot's player number, in range: ce_objects_read.c) */
		struct ce_player_create create;

		if (ce_player_create_read(delta, &create))
		{
			int number;

			/* (a handle is one player's: one given again is the newer's) */
			for (number = 0; create.handle && number < CE_PLAYERS; number++)
			{
				if (ce_objects.handle[number] == create.handle)
					ce_objects.handle[number] = 0;
			}
			ce_objects.slot[create.number] = create.slot;
			ce_objects.handle[create.number] = create.handle;
			platform_log("ce objects: player %d is the roster's %d", create.number, create.slot);
		}
		else
			refuse(delta, "a player's slot or number");
		return TRUE;
	}
	case DELTA_PLAYER_SPAWN:
		player_spawn_delta(delta);
		return TRUE;
	case DELTA_PLAYER_EXIT_VEHICLE:
		unit_index = object_field(delta, 0, _object_mask_unit);
		if (unit_index != NONE && object_get(unit_index)->object.parent_object_index != NONE)
			network_objects_set_seat(unit_index, NONE, NONE);
		return TRUE;
	case DELTA_UNIT_DROP_CURRENT_WEAPON:
	{
		long weapon_index;
		short slot;

		unit_index = object_field(delta, 0, _object_mask_unit);
		weapon_index = object_field(delta, 1, _object_mask_weapon);
		if (unit_index != NONE && weapon_index != NONE && (slot = weapon_slot(unit_index, weapon_index)) != NONE)
			network_objects_foreign_set_weapon(unit_index, slot, NONE);
		return TRUE;
	}
	case DELTA_REMOTE_PLAYER_ACTION:
	case DELTA_SUPER_REMOTE_PLAYERS_ACTION:
	case DELTA_REMOTE_PLAYER_POSITION:
	case DELTA_REMOTE_PLAYER_VEHICLE:
	case DELTA_REMOTE_PLAYER_TOTAL_BIPED:
	case DELTA_REMOTE_PLAYER_TOTAL_VEHICLE:
		remote_player_delta(delta);
		return TRUE;
	}
	return FALSE;
}

boolean ce_objects_correct_vehicle(long unit_index, struct ce_correction_motion const *motion)
{
	struct unit_datum *unit;
	long vehicle_index;
	real_point3d position;
	real_vector3d velocity, angular_velocity, forward, up;

	if (!ce_objects.up || motion->vehicle <= 0 || motion->vehicle >= CE_OBJECTS ||
		!object_try_and_get_and_verify_type(unit_index, _object_mask_unit))
	{
		return FALSE;
	}
	unit = unit_get(unit_index);
	vehicle_index = object_of((unsigned int)motion->vehicle, _object_mask_vehicle);
	/* (that vehicle, and we drive it: retail corrects only its driver) */
	if (vehicle_index == NONE || unit->object.parent_object_index != vehicle_index ||
		unit_get(vehicle_index)->unit.driver_object_index != unit_index)
	{
		return FALSE;
	}
	position.x = motion->position[0];
	position.y = motion->position[1];
	position.z = motion->position[2];
	velocity.i = motion->velocity[0];
	velocity.j = motion->velocity[1];
	velocity.k = motion->velocity[2];
	angular_velocity.i = motion->angular_velocity[0];
	angular_velocity.j = motion->angular_velocity[1];
	angular_velocity.k = motion->angular_velocity[2];
	forward.i = motion->forward[0];
	forward.j = motion->forward[1];
	forward.k = motion->forward[2];
	up.i = motion->up[0];
	up.j = motion->up[1];
	up.k = motion->up[2];
	/* (a direction the server hasn't sent yet: the vehicle's own) */
	if (forward.i * forward.i + forward.j * forward.j + forward.k * forward.k < 0.25f)
		forward = object_get(vehicle_index)->object.forward;
	if (up.i * up.i + up.j * up.j + up.k * up.k < 0.25f)
		up = object_get(vehicle_index)->object.up;
	if (!place_valid(&position))
		return FALSE;
	move(vehicle_index, &position, &forward, &up, &velocity, &angular_velocity);
	return TRUE;
}

void ce_objects_summary(char *out, int size)
{
	snprintf(out, (size_t)size, "objects %ld made, %ld deleted, %ld refused; our actions as the server relays them: "
		"%ld, %ld moving, %ld firing, %ld throwing; others' %ld (%ld firing), %ld thrown away", ce_objects.made,
		ce_objects.deleted, ce_objects.refused, ce_objects.ours_relayed, ce_objects.ours_moving, ce_objects.ours_firing,
		ce_objects.ours_throwing, ce_objects.others_taken, ce_objects.others_firing, ce_objects.actions_dropped);
}

void ce_objects_update(void)
{
	if (!ce_objects.up || !game_in_progress())
		return;
	network_objects_foreign_tick();
}

#else

void ce_objects_begin(int our_player)
{
	(void)our_player;
}

void ce_objects_end(void)
{
}

boolean ce_objects_delta(const struct ce_delta *delta)
{
	(void)delta;
	return FALSE;
}

void ce_objects_summary(char *out, int size)
{
	if (size > 0)
		out[0] = 0;
}

void ce_objects_update(void)
{
}

void ce_objects_player_left(int slot)
{
	(void)slot;
}

long ce_objects_slot_player(int slot)
{
	(void)slot;
	return NONE;
}

void ce_objects_weapon_rounds(long weapon_index, int magazine, int total, boolean have_loaded, int loaded)
{
	(void)weapon_index;
	(void)magazine;
	(void)total;
	(void)have_loaded;
	(void)loaded;
}

long ce_objects_object(int number)
{
	(void)number;
	return NONE;
}

long ce_objects_player(int number)
{
	(void)number;
	return NONE;
}

long ce_objects_player_handle(unsigned int handle)
{
	(void)handle;
	return NONE;
}

boolean ce_objects_correct_vehicle(long unit_index, struct ce_correction_motion const *motion)
{
	(void)unit_index;
	(void)motion;
	return FALSE;
}

#endif
