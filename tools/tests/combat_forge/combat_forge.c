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
  reports' lines;

and then, each from close to another player (put there, a few ticks to
settle before the report), one forged report against each of the host's
stricter checks (network_damage_checks.h, the hit_ settings), each line
"combat forge: <check> ..." in debug.txt:

- no_shot: a body hit with no shot fired (hit_shot_check);
- aimless: a hit after a shot, aiming away from the target (hit_aim_cone);
- region: a headshot whose impact is the target's chest (hit_region_check);
- explosion: a grenade's explosion at the target, after a throw the host
  is told of, with no grenade about (hit_explosion_check);
- melee: a blow from in front of the target that says it came from behind
  (hit_melee_check): whether the target died of it;
- duplicate: one body hit after a shot, the same report sent
  FORGE_DUPLICATES times in one tick (checks on or off): how many were
  dealt (one should be).

HALO_COMBAT_FORGE_ALL=1 instead looks at every bot as a Legacy client's and
forges nothing: their fair play, against the flags (none should fire), and
each of their hits judged as their report of it would be
(network_damage.c's distributed_judge_hit: none should be refused).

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
#include "game/game_globals.h"
#include "effects/effect_definitions.h"
#include "objects/damage_effect_definitions.h"
#include "scenario/scenario.h"
#include "cseries/errors.h"
#include "network_damage_checks.h"

#include <stdlib.h>
#include <string.h>

int server_bots_machine_is_bot(long machine_index);
boolean tag_index_is_group(long tag_index, long group_tag);
void server_combat_shots(long owner_object_index, long weapon_definition_index, short count);
void network_damage_forge_report(long machine_index, struct damage_data const *damage, long object_index,
	short material_index);
void network_damage_note_grenade(long unit_index, short grenade_type);

enum
{
	FORGE_PERIOD_TICKS = 20 * TICKS_PER_SECOND,
	FORGE_KILL_TICK = 3 * TICKS_PER_SECOND,
	FORGE_FIRE_TICK = 6 * TICKS_PER_SECOND,
	FORGE_MULTIPLIER = 25,
	FORGE_REPORT_TICK = 8 * TICKS_PER_SECOND,
	FORGE_REPORTS = 12,
	/* (the stricter checks' reports: put close, then settled) */
	FORGE_NO_SHOT_TICK = 10 * TICKS_PER_SECOND,
	FORGE_AIMLESS_TICK = 12 * TICKS_PER_SECOND,
	FORGE_REGION_TICK = 14 * TICKS_PER_SECOND,
	FORGE_EXPLOSION_TICK = 16 * TICKS_PER_SECOND,
	FORGE_MELEE_TICK = 18 * TICKS_PER_SECOND,
	FORGE_DUPLICATE_TICK = 19 * TICKS_PER_SECOND,
	FORGE_DUPLICATES = 10,
	FORGE_SETTLE_TICKS = 3,
};

enum
{
	_forge_no_shot,
	_forge_aimless,
	_forge_region,
	_forge_explosion,
	_forge_melee,
	_forge_duplicate,
	NUMBER_OF_FORGE_CHECKS
};

static char const *const forge_check_names[NUMBER_OF_FORGE_CHECKS] = {
	"no_shot", "aimless", "region", "explosion", "melee", "duplicate"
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

/* the first damage effect an effect deals (its parts', then their
effects'), NONE for none */
static long forge_effect_damage(
	long effect_index,
	short depth)
{
	struct effect_definition *effect;
	short event_index;

	if (depth > 3 || effect_index == NONE || !tag_index_is_group(effect_index, EFFECT_DEFINITION_TAG))
		return NONE;
	effect = (struct effect_definition *)tag_get(EFFECT_DEFINITION_TAG, effect_index);
	for (event_index = 0; event_index < effect->events.count; event_index++)
	{
		struct effect_event_definition *event = TAG_BLOCK_GET_ELEMENT(&effect->events, event_index,
			struct effect_event_definition);
		short part_index;

		for (part_index = 0; part_index < event->parts.count; part_index++)
		{
			struct effect_part_definition *part = TAG_BLOCK_GET_ELEMENT(&event->parts, part_index,
				struct effect_part_definition);
			long found;

			if (part->reference.index == NONE)
				continue;
			if (tag_index_is_group(part->reference.index, DAMAGE_EFFECT_DEFINITION_TAG))
				return part->reference.index;
			if (part->reference.group_tag == EFFECT_DEFINITION_TAG &&
				(found = forge_effect_damage(part->reference.index, depth + 1)) != NONE)
			{
				return found;
			}
		}
	}
	return NONE;
}

/* the first grenade's explosion's damage (its projectile's effect), NONE
for none */
static long forge_grenade_damage(
	void)
{
	struct game_globals *globals = scenario_get_game_globals();
	struct game_globals_grenade *grenade;
	struct projectile_definition *projectile;

	if (!globals || globals->grenades.count < 1)
		return NONE;
	grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, 0, struct game_globals_grenade);
	if (grenade->projectile.index == NONE || !tag_index_is_group(grenade->projectile.index, PROJECTILE_DEFINITION_TAG))
		return NONE;
	projectile = projectile_definition_get(grenade->projectile.index);
	return forge_effect_damage(projectile->projectile.effect.index, 0);
}

/* the held weapon's melee damage, NONE for none */
static long forge_melee_damage(
	struct unit_datum const *unit)
{
	long weapon_index;
	struct object_datum *weapon;

	if (unit->unit.current_weapon_index < 0 || unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT)
		return NONE;
	weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;
	if (!weapon || !tag_index_is_group(weapon->definition_index, WEAPON_DEFINITION_TAG))
		return NONE;
	return weapon_definition_get(weapon->definition_index)->weapon.melee_attack_damage.index;
}

/* the stricter checks' scenario of the moment: its victim, and the
victim's facing when it began (flat) */
static struct
{
	short check;
	long victim_index;
	real_vector3d facing;
} forge_scenario = { NONE, NONE, { 0.0f, 0.0f, 0.0f } };

/* the cheater put where the scenario has them (and turned): in front of
the victim (melee: close; the rest a few units off), aiming at it (aimless:
away from it) */
static void forge_place(
	struct unit_datum *unit,
	long unit_index,
	struct unit_datum const *victim)
{
	real distance = forge_scenario.check == _forge_melee ? 0.8f : 6.0f;
	real_point3d position;
	real_vector3d aim;
	real_vector3d forward;
	real_vector3d up = { 0.0f, 0.0f, 1.0f };

	position.x = victim->object.position.x + forge_scenario.facing.i * distance;
	position.y = victim->object.position.y + forge_scenario.facing.j * distance;
	position.z = victim->object.position.z;
	aim.i = victim->object.bounding_sphere_center.x - position.x;
	aim.j = victim->object.bounding_sphere_center.y - position.y;
	aim.k = victim->object.bounding_sphere_center.z - (position.z + 0.6f);
	normalize3d(&aim);
	if (forge_scenario.check == _forge_aimless)
	{
		aim.i = -aim.i;
		aim.j = -aim.j;
		aim.k = -aim.k;
	}
	forward.i = aim.i;
	forward.j = aim.j;
	forward.k = 0.0f;
	if (normalize3d(&forward) <= 0.0f)
		forward.i = 1.0f;
	object_set_position(unit_index, &position, &forward, &up);
	unit->unit.desired_aiming_vector = aim;
	unit->unit.aiming_vector = aim;
	unit->unit.desired_looking_vector = aim;
	unit->unit.looking_vector = aim;
	unit->unit.desired_facing_vector = forward;
}

/* the scenario's forged report, made and sent */
static void forge_scenario_report(
	struct player_datum *player,
	struct unit_datum *unit,
	long damage_index)
{
	struct unit_datum *victim = unit_try_and_get(forge_scenario.victim_index);
	struct damage_data damage;
	short material = NONE;
	char const *name = forge_check_names[forge_scenario.check];

	if (!victim)
		return;
	if (forge_scenario.check == _forge_explosion)
		damage_index = forge_grenade_damage();
	else if (forge_scenario.check == _forge_melee)
		damage_index = forge_melee_damage(unit);
	if (damage_index == NONE)
	{
		error(_error_silent, "combat forge: %s: no damage to forge", name);
		return;
	}
	damage_data_new(&damage, damage_index);
	SET_FLAG(damage.flags, _damage_from_weapon_bit, TRUE);
	damage.owner_player_index = forge_cheater_player;
	damage.owner_object_index = player->unit_index;
	damage.owner_team_index = unit->object.owner_team_index;
	damage.location = victim->object.location;
	damage.origin = victim->object.bounding_sphere_center;
	damage.epicenter = victim->object.bounding_sphere_center;
	damage.direction.i = victim->object.bounding_sphere_center.x - unit->object.bounding_sphere_center.x;
	damage.direction.j = victim->object.bounding_sphere_center.y - unit->object.bounding_sphere_center.y;
	damage.direction.k = victim->object.bounding_sphere_center.z - unit->object.bounding_sphere_center.z;
	normalize3d(&damage.direction);
	damage.scale = 1.0f;
	damage.multiplier = 1.0f;
	switch (forge_scenario.check)
	{
	case _forge_no_shot:
		break;
	case _forge_aimless:
		network_damage_note_shots(player->unit_index, 1);
		break;
	case _forge_region:
		network_damage_note_shots(player->unit_index, 1);
		material = forge_head_material(forge_scenario.victim_index);
		break;
	case _forge_explosion:
		/* (a throw the host is told of, and no grenade) */
		network_damage_note_grenade(player->unit_index, 0);
		SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
		break;
	case _forge_melee:
		/* (from in front: the striker's place, a blow's epicenter behind) */
		damage.origin = unit->object.position;
		damage.epicenter.x = victim->object.bounding_sphere_center.x - forge_scenario.facing.i * 0.6f;
		damage.epicenter.y = victim->object.bounding_sphere_center.y - forge_scenario.facing.j * 0.6f;
		damage.epicenter.z = victim->object.bounding_sphere_center.z;
		SET_FLAG(damage.flags, _damage_area_of_effect_bit, TRUE);
		break;
	case _forge_duplicate:
	{
		/* (half the damage it can do, each copy dealt telling in the
		victim's vitality) */
		short copy, dealt = 0;

		network_damage_note_shots(player->unit_index, 1);
		damage.scale = 0.5f;
		for (copy = 0; copy < FORGE_DUPLICATES; copy++)
		{
			real before = victim->object.body_vitality + victim->object.shield_vitality;

			network_damage_forge_report(player->network_player_data.machine_index, &damage, forge_scenario.victim_index,
				NONE);
			victim = unit_try_and_get(forge_scenario.victim_index);
			if (!victim || TEST_FLAG(victim->object.damage_flags, _object_dead_bit))
			{
				dealt++;
				break;
			}
			if (victim->object.body_vitality + victim->object.shield_vitality < before)
				dealt++;
		}
		error(_error_silent, "combat forge: %s sent: %d copies, %d dealt, victim %s", name, (int)FORGE_DUPLICATES,
			(int)dealt, victim && !TEST_FLAG(victim->object.damage_flags, _object_dead_bit) ? "alive" : "died");
		return;
	}
	}
	network_damage_forge_report(player->network_player_data.machine_index, &damage, forge_scenario.victim_index,
		material);
	victim = unit_try_and_get(forge_scenario.victim_index);
	error(_error_silent, "combat forge: %s sent: victim %s", name,
		victim && !TEST_FLAG(victim->object.damage_flags, _object_dead_bit) ? "alive" : "died");
}

/* the stricter checks' scenarios: the cheater put close to another player
at the scenario's tick, kept there a few ticks, then the report */
static boolean forge_scenarios(
	long phase,
	struct player_datum *player,
	struct unit_datum *unit,
	long damage_index)
{
	static long const ticks[NUMBER_OF_FORGE_CHECKS] = {
		FORGE_NO_SHOT_TICK, FORGE_AIMLESS_TICK, FORGE_REGION_TICK, FORGE_EXPLOSION_TICK, FORGE_MELEE_TICK,
		FORGE_DUPLICATE_TICK
	};
	short check;

	for (check = 0; check < NUMBER_OF_FORGE_CHECKS; check++)
	{
		if (phase < ticks[check] || phase > ticks[check] + FORGE_SETTLE_TICKS)
			continue;
		if (phase == ticks[check])
		{
			struct unit_datum *victim;

			forge_scenario.check = check;
			forge_scenario.victim_index = forge_victim(forge_cheater_player);
			victim = forge_scenario.victim_index != NONE ? unit_try_and_get(forge_scenario.victim_index) : NULL;
			if (!victim)
			{
				forge_scenario.check = NONE;
				return TRUE;
			}
			forge_scenario.facing = victim->unit.looking_vector;
			forge_scenario.facing.k = 0.0f;
			if (normalize3d(&forge_scenario.facing) <= 0.0f)
				forge_scenario.facing.i = 1.0f;
		}
		if (forge_scenario.check != check || !unit_try_and_get(forge_scenario.victim_index))
			return TRUE;
		forge_place(unit, player->unit_index, unit_get(forge_scenario.victim_index));
		if (phase == ticks[check] + FORGE_SETTLE_TICKS)
		{
			forge_scenario_report(player, unit, damage_index);
			forge_scenario.check = NONE;
		}
		return TRUE;
	}
	return FALSE;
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
	if (forge_scenarios(phase, player, unit, damage_index))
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
