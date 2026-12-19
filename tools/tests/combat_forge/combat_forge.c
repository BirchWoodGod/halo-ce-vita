/*
COMBAT_FORGE.C

A test module for the dedicated server's combat log (never in a release:
configure.py --server-module tools/tests/combat_forge, with the bots'
module beside it): one bot played as a cheater. Its machine is looked at
as a Legacy client's (server_combat.c's client_of), and every ten seconds
of a game it

- kills another player outright, with its weapon's own damage times
  FORGE_MULTIPLIER and no shot fired (as a forged hit report would): the
  damage and no_shots flags;
- pulls its trigger every tick for a second, as the combat log hears it (a
  rate no weapon allows): the fire_rate flag;
- sends a burst of FORGE_REPORTS hit reports on another player's head, as
  a cheating client does (network_damage_forge_report: checked and dealt
  as any client's): the headshot_share and refused_share flags, and the
  reports' lines.

HALO_COMBAT_FORGE_ALL=1 instead looks at every bot as a Legacy client's and
forges nothing: their fair play, against the flags (none should fire).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "units/units.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "tag_files/tag_files.h"
#include "physics/collision_model_definitions.h"
#include "objects/damage_resistances.h"

#include <stdlib.h>
#include <string.h>

int server_bots_machine_is_bot(long machine_index);
boolean tag_index_is_group(long tag_index, long group_tag);
void server_combat_shots(long owner_object_index, long weapon_definition_index, short count);
void network_damage_forge_report(long machine_index, struct damage_data const *damage, long object_index,
	short material_index);

enum
{
	FORGE_PERIOD_TICKS = 10 * TICKS_PER_SECOND,
	FORGE_KILL_TICK = 3 * TICKS_PER_SECOND,
	FORGE_FIRE_TICK = 6 * TICKS_PER_SECOND,
	FORGE_MULTIPLIER = 25,
	FORGE_REPORT_TICK = 8 * TICKS_PER_SECOND,
	FORGE_REPORTS = 12,
};

static long forge_cheater_player = NONE;

static boolean forge_all(
	void)
{
	char const *all = getenv("HALO_COMBAT_FORGE_ALL");

	return all && all[0] == '1';
}

/* the cheater: the first bot */
static long forge_find_cheater(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!player_data)
		return NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!player->quit_out_of_game && server_bots_machine_is_bot(player->network_player_data.machine_index))
			return iterator.datum_index;
	}
	return NONE;
}

long combat_forge_cheater_machine(
	void)
{
	struct player_datum *player;

	if (forge_all())
		return -2;
	if (forge_cheater_player == NONE || !player_data)
		return NONE;
	player = (struct player_datum *)datum_try_and_get(player_data, forge_cheater_player);
	return player ? player->network_player_data.machine_index : NONE;
}

/* (every bot a Legacy client's, for HALO_COMBAT_FORGE_ALL) */
int combat_forge_machine_is_cheater(
	long machine_index)
{
	if (forge_all())
		return server_bots_machine_is_bot(machine_index) ? 1 : 0;
	return machine_index >= 0 && machine_index == combat_forge_cheater_machine();
}

/* the cheater's held weapon, and its first trigger's projectile's damage */
static long forge_weapon(
	struct unit_datum const *unit,
	long *damage_index)
{
	long weapon_index;
	struct object_datum *weapon;
	struct weapon_definition *definition;
	short trigger_index;

	*damage_index = NONE;
	if (unit->unit.current_weapon_index < 0 || unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT)
		return NONE;
	weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;
	if (!weapon || !tag_index_is_group(weapon->definition_index, WEAPON_DEFINITION_TAG))
		return NONE;
	definition = weapon_definition_get(weapon->definition_index);
	for (trigger_index = 0; trigger_index < definition->weapon.triggers.count; trigger_index++)
	{
		struct weapon_trigger_definition *trigger = TAG_BLOCK_GET_ELEMENT(
			&definition->weapon.triggers, trigger_index, struct weapon_trigger_definition);

		if (trigger->projectile.index != NONE && tag_index_is_group(trigger->projectile.index, PROJECTILE_DEFINITION_TAG))
		{
			struct projectile_definition *projectile = projectile_definition_get(trigger->projectile.index);

			*damage_index = projectile->projectile.impact_damage.index;
			break;
		}
	}
	return weapon->definition_index;
}

/* a unit's head material (its collision model's), else 0 */
static short forge_head_material(
	long unit_index)
{
	struct object_datum *object = object_try_and_get(unit_index);
	struct object_definition const *definition;
	struct collision_model const *model;
	short index;

	if (!object)
		return 0;
	definition = object_definition_get(object->definition_index);
	if (definition->object.collision_model.index == NONE)
		return 0;
	model = collision_model_definition_get(definition->object.collision_model.index);
	for (index = 0; index < model->resistance.materials.count; index++)
	{
		struct damage_resistance_material const *material = TAG_BLOCK_GET_ELEMENT(
			&model->resistance.materials, index, struct damage_resistance_material);

		/* (the head bit, damage.c's _damage_material_head_bit, or its name) */
		if ((material->flags & 1) || strstr(material->name, "head"))
			return index;
	}
	return 0;
}

/* another player's living unit (a different one each time) */
static long forge_victim(
	long cheater)
{
	static long turn;
	struct data_iterator iterator;
	struct player_datum *player;
	long found = NONE, count = 0;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index == cheater || player->unit_index == NONE || !unit_try_and_get(player->unit_index))
			continue;
		if (count++ == turn % 15 || found == NONE)
			found = player->unit_index;
	}
	turn++;
	return found;
}

void combat_forge_frame(
	void)
{
	struct player_datum *player;
	struct unit_datum *unit;
	long phase = game_time_get() % FORGE_PERIOD_TICKS;
	long weapon_definition, damage_index;

	if (forge_all())
		return;
	if (forge_cheater_player == NONE || !player_data || !datum_try_and_get(player_data, forge_cheater_player))
		forge_cheater_player = forge_find_cheater();
	if (forge_cheater_player == NONE)
		return;
	player = (struct player_datum *)datum_get(player_data, forge_cheater_player);
	unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	if (!unit)
		return;
	weapon_definition = forge_weapon(unit, &damage_index);
	if (weapon_definition == NONE)
		return;
	if (phase == FORGE_KILL_TICK && damage_index != NONE)
	{
		long victim_index = forge_victim(forge_cheater_player);
		struct unit_datum *victim = victim_index != NONE ? unit_try_and_get(victim_index) : NULL;
		struct damage_data damage;

		if (!victim)
			return;
		damage_data_new(&damage, damage_index);
		SET_FLAG(damage.flags, _damage_from_weapon_bit, TRUE);
		damage.owner_player_index = forge_cheater_player;
		damage.owner_object_index = player->unit_index;
		damage.owner_team_index = unit->object.owner_team_index;
		damage.location = victim->object.location;
		damage.origin = unit->object.position;
		damage.epicenter = victim->object.position;
		damage.direction.i = victim->object.position.x - unit->object.position.x;
		damage.direction.j = victim->object.position.y - unit->object.position.y;
		damage.direction.k = victim->object.position.z - unit->object.position.z;
		normalize3d(&damage.direction);
		damage.multiplier = (real)FORGE_MULTIPLIER;
		object_cause_damage(&damage, victim_index, NONE, NONE, NONE, NULL);
	}
	else if (phase == FORGE_REPORT_TICK && damage_index != NONE)
	{
		long victim_index = forge_victim(forge_cheater_player);
		struct unit_datum *victim = victim_index != NONE ? unit_try_and_get(victim_index) : NULL;
		struct damage_data damage;
		short head = victim ? forge_head_material(victim_index) : 0;
		int report;

		if (!victim)
			return;
		damage_data_new(&damage, damage_index);
		SET_FLAG(damage.flags, _damage_from_weapon_bit, TRUE);
		damage.owner_player_index = forge_cheater_player;
		damage.owner_object_index = player->unit_index;
		damage.owner_team_index = unit->object.owner_team_index;
		damage.location = victim->object.location;
		damage.origin = victim->object.position;
		damage.epicenter = victim->object.position;
		damage.direction.i = victim->object.position.x - unit->object.position.x;
		damage.direction.j = victim->object.position.y - unit->object.position.y;
		damage.direction.k = victim->object.position.z - unit->object.position.z;
		normalize3d(&damage.direction);
		damage.scale = 1.0f;
		damage.multiplier = 1.0f;
		for (report = 0; report < FORGE_REPORTS; report++)
			network_damage_forge_report(player->network_player_data.machine_index, &damage, victim_index, head);
	}
	else if (phase >= FORGE_FIRE_TICK && phase < FORGE_FIRE_TICK + TICKS_PER_SECOND)
	{
		server_combat_shots(player->unit_index, weapon_definition, 1);
	}
}
