/*
STUBBS_HORDE.C

Stubbs mode's brains and horde (Stubbs mode only: stubbs_mode.c; nothing here
runs outside it). Written from how the retail game plays and from its tags
(Sigmmma's reclaimer, GPL-3.0, names the Halo parts of them):

- Brains. The action key in front of a human in reach, who is stunned, not
  fighting, or facing away, eats him: Stubbs swings, the human dies in his
  grip, Stubbs's health fills, and the body is marked to rise. The scripts'
  (unit_finishing_move <unit>) does the same for a unit.
- Rising. A human killed by Stubbs or by a zombie rises a few seconds later
  as the zombie of his kind: his actor variant names it (the tag reference
  Halo's actor variant keeps unused, right after the major variant; every
  human of the retail maps has one: a cop rises as a zombie cop). The zombie
  is on the zombie team, allied with the players, and joins the squad the
  scripts named with (ai_set_resurrection_group <ai>), else the map's own
  zombie encounter, else no encounter at all.
- The horde. A zombie with nothing to fight walks after the nearest player
  and keeps near him; the actors' own AI does the fighting.

- Knocked out. Stubbs's punches and the zombies' blows don't kill: one that
  would knocks the victim out for five seconds instead, and Stubbs can eat
  his brains then. Losing a limb stuns a human for a while too.
  When the time is up the victim dies, else he gets back up.

The eats, the bodies waiting to rise, the zombies risen and the scripts'
resurrection group are in the game state (Stubbs mode only), with the
knocked out: a checkpoint put back or a saved game loaded has them as they
were, so a body still rises and the horde still follows.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "scenario/scenario_definitions.h"
#include "scenario/scenario.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "models/model_definitions.h"
#include "models/model_animation_definitions.h"
#include "saved games/game_state.h"
#include "physics/collision_model_definitions.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "units/bipeds.h"
#include "items/weapon_definitions.h"
#include "cseries/xbox_address.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/players.h"
#include "ai/ai_globals.h"
#include "ai/ai_scenario_definitions.h"
#include "ai/actors.h"
#include "ai/actions.h"
#include "ai/actor_definitions.h"
#include "ai/encounters.h"
#include "ai/ai_script.h"
#include "ai/path_structure_bsp.h"
#include "stubbs_mode.h"
#include "stubbs_horde.h"
#include "stubbs_engine.h"
#include "stubbs_functions.h"

#include <math.h>
#include <string.h>

boolean tag_index_is_group(long tag_index, long group_tag);

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty ones on a console) */

enum
{
	/* the retail game's teams, as its scripts name them (hs_compile.c) and
	its units' default teams have them in the twelve levels: default, player,
	civilian (Ted, Judy), cop, militia (the farmers), robot (the pumpbot),
	zombie (Stubbs and every zombie), security, army, possessed, scientist,
	sheep */
	STUBBS_TEAM_PLAYER = 1,
	STUBBS_TEAM_CIVILIAN = 2,
	STUBBS_TEAM_COP = 3,
	STUBBS_TEAM_MILITIA = 4,
	STUBBS_TEAM_ROBOT = 5,
	STUBBS_TEAM_ZOMBIE = 6,
	STUBBS_TEAM_SECURITY = 7,
	STUBBS_TEAM_ARMY = 8,
	STUBBS_TEAM_POSSESSED = 9,
	STUBBS_TEAM_SCIENTIST = 10,
	STUBBS_TEAM_SHEEP = 11,

	/* an eat: the swing, the bite that kills and heals, the rest of the
	animation before the player acts again */
	EAT_TICKS = 45,
	EAT_BITE_TICK = 18,
	/* a body rises this long after death */
	RISE_TICKS = 4 * TICKS_PER_SECOND,
	/* a zombie too far from its player walks to him, checked this often */
	FOLLOW_CHECK_TICKS = 10,
	/* his whistle and his shove (stubbs_mode.c puts their animations in
	Halo's signal slots, which a player's biped never plays): the ticks
	before he can do either again, how long a shoved zombie keeps going
	before it turns back to follow, and how many can be on their way */
	STUBBS_ANIMATION_SLOT_SHOVE = 32,
	STUBBS_ANIMATION_SLOT_WHISTLE = 33,
	CALL_TICKS = 45,
	SHOVE_TICKS = 8 * TICKS_PER_SECOND,
	MAXIMUM_SHOVED = 16,
	MAXIMUM_HORDE_LOCAL_PLAYERS = 4,

	MAXIMUM_EATS = 16,
	MAXIMUM_BODIES = 64,
	MAXIMUM_ZOMBIES = 128,
};

/* reach of the bite past the two bounding spheres, and how far a zombie
may fall behind (world units) */
#define EAT_REACH 0.45f
#define FOLLOW_DISTANCE 3.0f
#define FOLLOW_STOP_DISTANCE 1.8f
/* how far his whistle carries, how close past the two bounding spheres a
zombie must be to shove, and how far the shove sends it (world units). A
zombie following him stops FOLLOW_STOP_DISTANCE away (and waits up to
FOLLOW_DISTANCE away): the shove reaches one that stopped by him without
walking into it. a10's people's bounding spheres are 0.3 (their biped
tags), so one at 2.4 between centers is in reach (it was 1.5: he had to
touch it, and one that stopped by him was out of reach) */
#define WHISTLE_RADIUS 15.0f
#define SHOVE_REACH FOLLOW_STOP_DISTANCE
#define SHOVE_DISTANCE 6.0f
/* how much of his health a brain gives Stubbs (1 fills it) */
#define BRAIN_HEALTH 1.0f

/* what a victim's brains are worth: the retail game keeps it in the
victim's collision model, in bytes Halo's layout leaves unused (after the
shield recharge fields, which stubbs_mode.c's rewrite keeps as they are):
which special attack the body feeds (1 to 4, 0 none) and how many, the
health it gives (points: a civilian's 30 of Stubbs's hundred) and a
credit toward the attacks that regenerate (a civilian 2, a cop 1:
stubbs_engine_special_attack_credit) */
enum
{
	STUBBS_COLLISION_BRAINS_ATTACK_OFFSET = 0x1C4,
	STUBBS_COLLISION_BRAINS_COUNT_OFFSET = 0x1C6,
	STUBBS_COLLISION_BRAINS_HEALTH_OFFSET = 0x1C8,
	STUBBS_COLLISION_BRAINS_CREDIT_OFFSET = 0x1CC,
	STUBBS_COLLISION_BRAINS_SIZE = 0x1D0,
};

struct horde_brains
{
	short attack; /* (0-based, NONE for none) */
	short count;
	real health; /* (points) */
	real credit;
};

static boolean horde_victim_brains(
	long victim_index,
	struct horde_brains *brains)
{
	struct unit_datum *victim = unit_try_and_get(victim_index);
	struct object_definition *definition;
	unsigned char const *collision;
	short attack, count;

	brains->attack = NONE;
	brains->count = 0;
	brains->health = 0.f;
	brains->credit = 0.f;
	if (!victim)
		return FALSE;
	definition = object_definition_get(victim->definition_index);
	if (definition->object.collision_model.index == NONE)
		return FALSE;
	collision = (unsigned char const *)tag_get('coll', definition->object.collision_model.index);
	if (!collision)
		return FALSE;
	memcpy(&attack, collision + STUBBS_COLLISION_BRAINS_ATTACK_OFFSET, sizeof(attack));
	memcpy(&count, collision + STUBBS_COLLISION_BRAINS_COUNT_OFFSET, sizeof(count));
	memcpy(&brains->health, collision + STUBBS_COLLISION_BRAINS_HEALTH_OFFSET, sizeof(brains->health));
	memcpy(&brains->credit, collision + STUBBS_COLLISION_BRAINS_CREDIT_OFFSET, sizeof(brains->credit));
	if (attack >= 1 && attack <= STUBBS_MAXIMUM_SPECIAL_ATTACKS && count > 0)
	{
		brains->attack = (short)(attack - 1);
		brains->count = count;
	}
	/* (values that aren't these fields) */
	if (!(brains->health >= 0.f && brains->health <= 1000.f))
		brains->health = 0.f;
	if (!(brains->credit >= 0.f && brains->credit <= 1000.f))
		brains->credit = 0.f;
	return TRUE;
}

struct horde_eat
{
	long player_index; /* NONE when free */
	long eater_unit_index;
	long victim_unit_index;
	long started_tick;
	boolean bitten;
};

struct horde_body
{
	long unit_index; /* NONE when free */
	long zombie_variant_index; /* the actor variant it rises as */
	long rise_tick;
};

/* what a checkpoint or a saved game must bring back (in the game state:
stubbs_horde_knockout_initialize) */
struct stubbs_horde_state
{
	struct horde_eat eats[MAXIMUM_EATS];
	struct horde_body bodies[MAXIMUM_BODIES];
	long zombies[MAXIMUM_ZOMBIES];
	long resurrection_ai_reference;
	/* each local player's last whistle or shove, and the zombies shoved
	(they go where they were sent until then, or until whistled back) */
	long call_tick[MAXIMUM_HORDE_LOCAL_PLAYERS];
	struct
	{
		long unit_index; /* NONE when free */
		long until_tick;
	} shoved[MAXIMUM_SHOVED];
};
typedef char stubbs_horde_state_size_assert[!(sizeof(struct stubbs_horde_state) & 3) ? 1 : -1];

/* (the game state's, once the game has made it; until then the lists
outside it) */
static struct stubbs_horde_state horde_state_outside;
static struct stubbs_horde_state *horde_state = &horde_state_outside;
static struct horde_eat *eats = horde_state_outside.eats;
static struct horde_body *bodies = horde_state_outside.bodies;
static long *zombies = horde_state_outside.zombies;
static boolean horde_ready;
static boolean logged_no_zombie_encounter;

/* ---------- housekeeping */

static void horde_reset(
	void)
{
	long index;

	for (index = 0; index < MAXIMUM_EATS; index++)
		eats[index].player_index = NONE;
	for (index = 0; index < MAXIMUM_BODIES; index++)
		bodies[index].unit_index = NONE;
	for (index = 0; index < MAXIMUM_ZOMBIES; index++)
		zombies[index] = NONE;
	horde_state->resurrection_ai_reference = NONE;
	for (index = 0; index < MAXIMUM_HORDE_LOCAL_PLAYERS; index++)
		horde_state->call_tick[index] = -CALL_TICKS;
	for (index = 0; index < MAXIMUM_SHOVED; index++)
		horde_state->shoved[index].unit_index = NONE;
	logged_no_zombie_encounter = FALSE;
	horde_ready = TRUE;
}

/* (a new map starts the lists over: stubbs_horde_knockout_initialize_for_new_map.
A game state put back brings its own) */
static boolean horde_begin(
	void)
{
	struct scenario *scenario;

	if (!stubbs_mode_active())
		return FALSE;
	scenario = global_scenario_try_and_get();
	if (!scenario || !ai_globals || !ai_globals->ai_initialized_for_map)
		return FALSE;
	if (!horde_ready)
		horde_reset();
	return TRUE;
}

static struct biped_datum *horde_living_biped(
	long unit_index)
{
	struct biped_datum *biped = unit_index == NONE ? NULL : biped_try_and_get(unit_index);

	if (biped && TEST_FLAG(biped->object.damage_flags, _object_dead_bit))
		return NULL;
	return biped;
}

static boolean horde_team_is_human(
	short team_index)
{
	return team_index == STUBBS_TEAM_CIVILIAN || team_index == STUBBS_TEAM_COP ||
		team_index == STUBBS_TEAM_MILITIA || team_index == STUBBS_TEAM_SECURITY ||
		team_index == STUBBS_TEAM_ARMY || team_index == STUBBS_TEAM_SCIENTIST;
}

/* the zombie an actor variant's human rises as: the tag reference the
retail game keeps where Halo's actor variant has unused bytes */
static long horde_zombie_variant_of_variant(
	long actor_variant_index)
{
	struct actor_variant_definition const *variant;
	struct tag_reference const *zombie;

	if (actor_variant_index == NONE)
		return NONE;
	variant = actor_variant_definition_get(actor_variant_index);
	if (!variant)
		return NONE;
	zombie = (struct tag_reference const *)variant->unused;
	if (zombie->group_tag != ACTOR_VARIANT_DEFINITION_TAG || zombie->index == NONE ||
		!actor_variant_definition_get(zombie->index))
	{
		return NONE;
	}
	return zombie->index;
}

/* the zombie a unit rises as: by its actor's variant, else by the first
actor variant of the map's palette that is of its kind */
long stubbs_horde_palette_variant_for_unit(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct scenario *scenario = global_scenario_try_and_get();
	long index;

	long same_team = NONE;
	short team;

	if (!unit || !scenario)
		return NONE;
	team = unit_definition_get(unit->definition_index)->unit.default_team;
	for (index = 0; index < scenario->ai_actor_palette.count; index++)
	{
		struct tag_reference *entry = TAG_BLOCK_GET_ELEMENT(
			&scenario->ai_actor_palette, index, struct tag_reference);
		struct actor_variant_definition const *variant;

		if (!entry || entry->index == NONE)
			continue;
		variant = actor_variant_definition_get(entry->index);
		if (!variant || variant->unit_reference.index == NONE)
			continue;
		if (variant->unit_reference.index == unit->definition_index)
			return entry->index;
		/* (none of its own kind: one of its team, a zombie's for a zombie) */
		if (same_team == NONE && tag_index_is_group(variant->unit_reference.index, UNIT_DEFINITION_TAG) &&
			unit_definition_get(variant->unit_reference.index)->unit.default_team == team)
		{
			same_team = entry->index;
		}
	}
	return same_team;
}

/* the zombie a unit's kind rises as by the map's names: the actor variant
"characters\\beat_cop_zombie\\beat_cop_zombie" for the biped
"characters\\beat_cop\\beat_cop". A map whose variants keep no zombie of
their own (a10: Ted and the cops of the tutorial, whom the scripts then herd
as the zombies they became) has it as its own tag */
static long horde_zombie_variant_by_name(
	long unit_definition_index)
{
	char const *name = tag_get_name(unit_definition_index);
	char const *leaf;
	char zombie_name[256];
	size_t folder_length, leaf_length;
	static char const suffix[] = "_zombie";

	if (!name)
		return NONE;
	leaf = strrchr(name, '\\');
	if (!leaf || leaf == name)
		return NONE;
	folder_length = (size_t)(leaf - name);
	leaf++;
	leaf_length = strlen(leaf);
	if (leaf_length >= sizeof(suffix) - 1 && !strcmp(leaf + leaf_length - (sizeof(suffix) - 1), suffix))
		return NONE;
	if (folder_length + leaf_length * 2 + 2 * (sizeof(suffix) - 1) + 2 > sizeof(zombie_name))
		return NONE;
	/* (the folder holds the biped's own name: its last part becomes the
	zombie's folder) */
	if (folder_length < leaf_length || _strnicmp(name + folder_length - leaf_length, leaf, leaf_length) != 0)
		return NONE;
	memcpy(zombie_name, name, folder_length);
	sprintf(zombie_name + folder_length, "%s\\%s%s", suffix, leaf, suffix);
	return tag_loaded(ACTOR_VARIANT_DEFINITION_TAG, zombie_name);
}

static long horde_zombie_variant_of_unit(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct scenario *scenario = global_scenario_try_and_get();
	long zombie = NONE;
	long index;

	if (!unit)
		return NONE;
	if (unit->unit.actor_index != NONE)
	{
		struct actor_datum *actor = actor_try_and_get(unit->unit.actor_index);

		if (actor)
			zombie = horde_zombie_variant_of_variant(actor->meta.variant_definition_index);
	}
	for (index = 0; zombie == NONE && scenario && index < scenario->ai_actor_palette.count; index++)
	{
		struct tag_reference *entry = TAG_BLOCK_GET_ELEMENT(
			&scenario->ai_actor_palette, index, struct tag_reference);
		struct actor_variant_definition const *variant;

		if (!entry || entry->index == NONE)
			continue;
		variant = actor_variant_definition_get(entry->index);
		if (variant && variant->unit_reference.index == unit->definition_index)
			zombie = horde_zombie_variant_of_variant(entry->index);
	}
	if (zombie == NONE)
		zombie = horde_zombie_variant_by_name(unit->definition_index);
	return zombie;
}

/* whether a unit is one of Stubbs's zombies (risen here) */
static boolean stubbs_horde_unit_is_zombie(
	long unit_index)
{
	long index;

	if (unit_index == NONE)
		return FALSE;
	for (index = 0; index < MAXIMUM_ZOMBIES; index++)
	{
		if (zombies[index] == unit_index)
			return TRUE;
	}
	return FALSE;
}

/* Stubbs's side: a player's unit, or a zombie */
static boolean horde_unit_is_ours(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);

	if (!unit)
		return FALSE;
	return unit->unit.player_index != NONE ||
		unit->object.owner_team_index == STUBBS_TEAM_ZOMBIE ||
		stubbs_horde_unit_is_zombie(unit_index);
}

/* ---------- bodies */

static void horde_body_add(
	long unit_index,
	long zombie_variant_index)
{
	long index, free_index = NONE;

	for (index = 0; index < MAXIMUM_BODIES; index++)
	{
		if (bodies[index].unit_index == unit_index)
			return;
		if (bodies[index].unit_index == NONE && free_index == NONE)
			free_index = index;
	}
	if (free_index == NONE)
	{
		stubbs_mode_log("horde: no room for another body to rise");
		return;
	}
	bodies[free_index].unit_index = unit_index;
	bodies[free_index].zombie_variant_index = zombie_variant_index;
	bodies[free_index].rise_tick = game_time_get() + RISE_TICKS;
}

/* the encounter and squad a new zombie joins: the scripts' resurrection
group, else none (a map's own zombie encounter would send him to its
firing positions instead of after the player) */
static void horde_choose_squad(
	long *encounter_index,
	short *squad_index)
{
	struct scenario *scenario = global_scenario_try_and_get();

	*encounter_index = NONE;
	*squad_index = 0;
	if (!scenario)
		return;
	if (horde_state->resurrection_ai_reference != NONE)
	{
		long resurrection_ai_reference = horde_state->resurrection_ai_reference;
		long encounter = resurrection_ai_reference & UNSIGNED_SHORT_MAX;

		if (VALID_INDEX(encounter, scenario->ai_encounters.count))
		{
			*encounter_index = encounter;
			/* (a squad reference: type 2 in the top two bits, ai_script.c) */
			if (((unsigned long)resurrection_ai_reference >> 30) == 2)
				*squad_index = (short)((resurrection_ai_reference >> 16) & UNSIGNED_CHAR_MAX);
			return;
		}
	}
	if (!logged_no_zombie_encounter)
	{
		logged_no_zombie_encounter = TRUE;
		stubbs_mode_log("horde: no resurrection group set; risen zombies follow the player on their own");
	}
}

static void horde_zombie_add(
	long unit_index)
{
	long index;

	for (index = 0; index < MAXIMUM_ZOMBIES; index++)
	{
		if (zombies[index] == NONE || !horde_living_biped(zombies[index]))
		{
			zombies[index] = unit_index;
			return;
		}
	}
}

/* a body rises: the zombie of its kind stands where it lay, facing as it
did, an actor on the zombie team */
static void horde_body_rise(
	struct horde_body *body)
{
	struct object_datum *corpse = object_try_and_get(body->unit_index);
	struct actor_variant_definition const *variant;
	struct object_placement_data placement;
	real_point3d position;
	real_vector3d forward;
	long encounter_index, zombie_index, actor_index;
	short squad_index;

	if (!corpse || body->zombie_variant_index == NONE)
		return;
	variant = actor_variant_definition_get(body->zombie_variant_index);
	if (!variant || variant->unit_reference.index == NONE || variant->actor_reference.index == NONE)
		return;
	position = corpse->object.position;
	forward = corpse->object.forward;
	forward.k = 0.f;
	if (normalize3d(&forward) < 0.01f)
		vector3d_from_angle(&forward, 0.f);

	/* (the human's mind, kept braindead through the eat so his squad
	counted him dead: gone before his body is, else an actor without a
	unit looks about and halts) */
	{
		struct unit_datum *human = unit_try_and_get(body->unit_index);

		if (human && human->unit.actor_index != NONE)
		{
			actor_delete(human->unit.actor_index, FALSE);
			human->unit.actor_index = NONE;
		}
	}
	object_delete(body->unit_index);

	object_placement_data_new(&placement, variant->unit_reference.index, NONE);
	placement.position = position;
	placement.forward = forward;
	placement.owner_team_index = STUBBS_TEAM_ZOMBIE;
	zombie_index = object_new(&placement);
	if (zombie_index == NONE)
	{
		stubbs_mode_log("horde: no object for a zombie to rise as");
		return;
	}
	unit_get(zombie_index)->object.owner_team_index = STUBBS_TEAM_ZOMBIE;

	horde_choose_squad(&encounter_index, &squad_index);
	actor_index = actor_create_for_unit(
		FALSE,
		zombie_index,
		body->zombie_variant_index,
		encounter_index,
		squad_index,
		FALSE,
		NONE,
		FALSE,
		2, /* (actor_default_state_alert, actors.c) */
		0, /* (actor_default_state_none) */
		NONE,
		0);
	if (actor_index == NONE)
	{
		stubbs_mode_log("horde: no actor for a risen zombie; it stands there");
	}
	else
	{
		/* (an encounter's team is the map's; ours is the zombies') */
		unit_get(zombie_index)->object.owner_team_index = STUBBS_TEAM_ZOMBIE;
		actor_get(actor_index)->meta.team_index = STUBBS_TEAM_ZOMBIE;
	}
	/* the zombies and the players are one side */
	game_allegiance_create(STUBBS_TEAM_PLAYER, FALSE, STUBBS_TEAM_ZOMBIE, FALSE, NONE, NONE, FALSE);
	horde_zombie_add(zombie_index);
	stubbs_mode_log("horde: unit 0x%04lX rose as 0x%04lX (%s), actor 0x%04lX, encounter %ld squad %d",
		body->unit_index & UNSIGNED_SHORT_MAX, zombie_index & UNSIGNED_SHORT_MAX,
		tag_name_strip_path(tag_get_name(body->zombie_variant_index)),
		actor_index & UNSIGNED_SHORT_MAX, encounter_index, squad_index);
}

static void horde_bodies_update(
	long tick)
{
	long index;

	for (index = 0; index < MAXIMUM_BODIES; index++)
	{
		struct horde_body *body = &bodies[index];

		if (body->unit_index == NONE)
			continue;
		if (!object_try_and_get(body->unit_index))
		{
			stubbs_mode_log("horde: the body of unit 0x%04lX is gone before it could rise", body->unit_index & UNSIGNED_SHORT_MAX);
			body->unit_index = NONE;
			continue;
		}
		if (tick >= body->rise_tick)
		{
			horde_body_rise(body);
			body->unit_index = NONE;
		}
	}
}

/* ---------- brains */

/* whether a unit may eat another's brains now: a living human in reach and
in front, who is stunned, not fighting, or looking away */
static boolean horde_can_eat(
	long eater_index,
	long victim_index)
{
	struct biped_datum *eater = horde_living_biped(eater_index);
	struct biped_datum *victim = horde_living_biped(victim_index);
	real_vector3d delta;
	real distance, reach;

	if (!eater || !victim || eater_index == victim_index)
		return FALSE;
	/* (the hand takes heads, it doesn't eat: stubbs_possession.c) */
	if (stubbs_engine_unit_is_thrown(eater_index))
		return FALSE;
	if (!horde_team_is_human(victim->object.owner_team_index) || victim->unit.player_index != NONE)
		return FALSE;
	if (victim->object.parent_object_index != NONE || eater->object.parent_object_index != NONE)
		return FALSE;
	/* (the scripts' objects_cannot_be_finished: stubbs_functions.c) */
	if (stubbs_functions_object_cannot(victim_index, _stubbs_object_cannot_be_finished_bit))
		return FALSE;
	vector_from_points3d(&eater->object.bounding_sphere_center, &victim->object.bounding_sphere_center, &delta);
	distance = normalize3d(&delta);
	reach = eater->object.bounding_sphere_radius + victim->object.bounding_sphere_radius + EAT_REACH;
	if (distance > reach)
		return FALSE;
	/* (a player eats where he looks: his aim, which his body follows only
	once it has turned far enough; a zombie where it faces) */
	{
		real_vector3d facing = eater->object.forward;

		if (eater->unit.player_index != NONE)
		{
			facing = eater->unit.aiming_vector;
			facing.k = 0.f;
			if (normalize3d(&facing) == 0.f)
				facing = eater->object.forward;
		}
		if (dot_product3d(&facing, &delta) < 0.5f)
			return FALSE;
	}
	if (victim->unit.body_stun_ticks > 0 || stubbs_horde_knocked_out(victim_index))
		return TRUE;
	if (dot_product3d(&victim->object.forward, &delta) > 0.3f)
		return TRUE; /* (looking away from the eater) */
	if (victim->unit.actor_index == NONE || !actor_in_combat(victim->unit.actor_index))
		return TRUE;
	return FALSE;
}

/* the human in reach to eat (NONE) */
static long horde_find_victim(
	long eater_index)
{
	struct unit_datum *eater = unit_try_and_get(eater_index);
	long object_indices[16];
	long best = NONE;
	real best_distance = 0.f;
	short count, number;

	if (!eater)
		return NONE;
	count = objects_in_sphere(
		0,
		_object_mask_biped,
		&eater->object.location,
		&eater->object.bounding_sphere_center,
		eater->object.bounding_sphere_radius + 1.5f,
		object_indices,
		NUMBEROF(object_indices));
	for (number = 0; number < count; number++)
	{
		struct object_datum *object;
		real distance;

		if (!horde_can_eat(eater_index, object_indices[number]))
			continue;
		object = object_get(object_indices[number]);
		distance = distance_squared3d(&eater->object.bounding_sphere_center, &object->object.bounding_sphere_center);
		if (best == NONE || distance < best_distance)
		{
			best = object_indices[number];
			best_distance = distance;
		}
	}
	return best;
}

static struct horde_eat *horde_eat_of_unit(
	long unit_index)
{
	long index;

	for (index = 0; index < MAXIMUM_EATS; index++)
	{
		if (eats[index].player_index != NONE && eats[index].eater_unit_index == unit_index)
			return &eats[index];
	}
	return NULL;
}

/* an eat begins: the eater swings; the victim, grabbed, stops thinking */
static boolean horde_eat_start(
	long player_index,
	long eater_index,
	long victim_index)
{
	struct horde_eat *eat = NULL;
	struct unit_datum *eater = unit_try_and_get(eater_index);
	struct unit_datum *victim = unit_try_and_get(victim_index);
	long index;

	if (!eater || !victim)
		return FALSE;
	for (index = 0; index < MAXIMUM_EATS && !eat; index++)
	{
		if (eats[index].player_index == NONE)
			eat = &eats[index];
	}
	if (!eat)
		return FALSE;
	eat->player_index = player_index == NONE ? eater_index : player_index;
	eat->eater_unit_index = eater_index;
	eat->victim_unit_index = victim_index;
	eat->started_tick = game_time_get();
	eat->bitten = FALSE;
	/* (Halo's melee is its "use equipment" control) */
	SET_FLAG(eater->unit.control_flags, _unit_control_use_equipment_bit, TRUE);
	/* (the victim's mind goes blank while he is eaten; his actor stays
	until the bite kills him, so the encounter counts him as one of its
	dead: a10's stealth-kill tutorial waits on ai_living_fraction, which a
	deleted actor leaves at 1) */
	if (victim->unit.actor_index != NONE)
		actor_braindead(victim->unit.actor_index, TRUE);
	victim->unit.desired_facing_vector = eater->object.forward;
	scale_vector3d(&victim->unit.desired_facing_vector, -1.f, &victim->unit.desired_facing_vector);
	stubbs_mode_log("horde: unit 0x%04lX eats the brains of unit 0x%04lX",
		eater_index & UNSIGNED_SHORT_MAX, victim_index & UNSIGNED_SHORT_MAX);
	return TRUE;
}

static void horde_eats_update(
	long tick)
{
	long index;

	for (index = 0; index < MAXIMUM_EATS; index++)
	{
		struct horde_eat *eat = &eats[index];
		struct unit_datum *eater, *victim;

		if (eat->player_index == NONE)
			continue;
		eater = unit_try_and_get(eat->eater_unit_index);
		victim = unit_try_and_get(eat->victim_unit_index);
		if (!eater || !victim || TEST_FLAG(eater->object.damage_flags, _object_dead_bit))
		{
			eat->player_index = NONE;
			continue;
		}
		if (!eat->bitten && tick >= eat->started_tick + EAT_BITE_TICK)
		{
			long zombie = horde_zombie_variant_of_unit(eat->victim_unit_index);

			eat->bitten = TRUE;
			if (!TEST_FLAG(victim->object.damage_flags, _object_dead_bit))
			{
				SET_FLAG(victim->object.damage_flags, _object_cannot_take_damage_bit, FALSE);
				unit_kill(eat->victim_unit_index);
			}
			/* (the reward is the victim's: his health and his special attack
			count, as his collision model says; one with no such value fills
			Stubbs up. Only a player's own body is fed, as in the retail game) */
			{
				struct horde_brains brains;
				boolean known = horde_victim_brains(eat->victim_unit_index, &brains);
				long origin = eater->unit.player_index != NONE ?
					stubbs_engine_player_origin_unit(eater->unit.player_index) : NONE;

				real maximum = object_get_maximum_body_vitality(eat->eater_unit_index, FALSE);

				eater->object.body_vitality += known && brains.health > 0.f && maximum > 0.f ?
					brains.health / maximum : BRAIN_HEALTH;
				if (eater->object.body_vitality > 1.f)
					eater->object.body_vitality = 1.f;
				if (origin == eat->eater_unit_index)
				{
					if (brains.attack != NONE)
					{
						stubbs_engine_special_attack_set_count(origin, brains.attack,
							(short)(stubbs_engine_special_attack_get_count(origin, brains.attack) + brains.count));
					}
					stubbs_engine_special_attack_credit(origin, brains.credit);
				}
				stubbs_mode_log("horde: the brains of unit 0x%04lX: %.0f health of %.0f, attack %d x%d, credit %.1f",
					eat->victim_unit_index & UNSIGNED_SHORT_MAX, brains.health, maximum, (int)brains.attack,
					(int)brains.count, brains.credit);
			}
			if (zombie == NONE)
				stubbs_mode_log("horde: unit 0x%04lX has no zombie to rise as", eat->victim_unit_index & UNSIGNED_SHORT_MAX);
			horde_body_add(eat->victim_unit_index, zombie);
		}
		if (tick >= eat->started_tick + EAT_TICKS)
			eat->player_index = NONE;
	}
}

/* ---------- the horde following */

static long horde_nearest_player_unit(
	real_point3d const *position,
	real *distance_squared)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long best = NONE;

	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit;
		real distance;

		if (player->unit_index == NONE || !horde_living_biped(player->unit_index))
			continue;
		unit = unit_get(player->unit_index);
		distance = distance_squared3d(position, &unit->object.position);
		if (best == NONE || distance < *distance_squared)
		{
			best = player->unit_index;
			*distance_squared = distance;
		}
	}
	return best;
}

/* an actor's zombie: the living biped of an actor on the zombies' team
(risen here, placed by the map or attached by a script), standing on its
own. NULL for anyone else */
static struct biped_datum *horde_zombie_of_actor(
	long actor_index,
	struct actor_datum const *actor)
{
	struct biped_datum *zombie;

	if (actor->meta.swarm || actor->meta.unit_index == NONE)
		return NULL;
	zombie = horde_living_biped(actor->meta.unit_index);
	if (!zombie || zombie->unit.actor_index != actor_index || zombie->unit.player_index != NONE ||
		zombie->object.parent_object_index != NONE)
	{
		return NULL;
	}
	if (actor->meta.team_index != STUBBS_TEAM_ZOMBIE && zombie->object.owner_team_index != STUBBS_TEAM_ZOMBIE &&
		!stubbs_horde_unit_is_zombie(actor->meta.unit_index))
	{
		return NULL;
	}
	return zombie;
}

/* whether a script is driving it (a command list, a recording, a custom
animation): such a zombie is left alone */
static boolean horde_zombie_scripted(
	struct actor_datum const *actor,
	struct biped_datum const *zombie)
{
	return actor->state.command_list_index != NONE ||
		TEST_FLAG(zombie->unit.flags, _unit_possessed_by_recording_bit) ||
		zombie->unit.animation.state == _unit_state_user_animation;
}

static long horde_shoved_slot(
	long unit_index)
{
	long index;

	for (index = 0; index < MAXIMUM_SHOVED; index++)
	{
		if (horde_state->shoved[index].unit_index == unit_index)
			return index;
	}
	return NONE;
}

/* a zombie sent toward a player, or toward a point on the ground from the
player: the AI only paths to a point on a pathfinding surface (with none,
the path is never built and the actor stands there), so the player's own
surface is taken, and a point away from him is walked to along the ground
from it (stopped short at a wall) */
static void horde_zombie_move(
	long actor_index,
	long player_unit_index,
	real_point3d const *point)
{
	real_point3d destination;
	long surface_index = NONE;

	if (biped_try_and_get(player_unit_index))
		surface_index = biped_find_pathfinding_surface_index(player_unit_index, &destination);
	if (surface_index == NONE)
	{
		object_get_origin(player_unit_index, &destination);
	}
	else if (point)
	{
		struct structure_bsp *structure = global_structure_bsp_get();
		real_point2d known, end;

		known.x = destination.x;
		known.y = destination.y;
		end.x = point->x;
		end.y = point->y;
		if (structure)
		{
			surface_index = structure_surface_index_from_point(structure, FALSE, &known, surface_index, &end);
			destination.x = end.x;
			destination.y = end.y;
		}
		else
		{
			surface_index = NONE;
		}
	}
	if (surface_index == NONE && point)
		destination = *point;
	actor_move_to_point(actor_index, &destination, surface_index, point ? NONE : player_unit_index);
}

/* where a player's body looks, flat */
static void horde_unit_facing(
	struct unit_datum const *unit,
	real_vector3d *facing)
{
	*facing = unit->unit.aiming_vector;
	facing->k = 0.f;
	if (normalize3d(facing) == 0.f)
	{
		*facing = unit->object.forward;
		facing->k = 0.f;
		normalize3d(facing);
	}
}

/* whether a zombie stands right in front of a unit: close enough to shove */
static boolean horde_zombie_in_front(
	struct unit_datum const *unit,
	struct biped_datum const *zombie,
	real *distance)
{
	real_vector3d delta, facing;

	vector_from_points3d(&unit->object.bounding_sphere_center, &zombie->object.bounding_sphere_center, &delta);
	*distance = normalize3d(&delta);
	if (*distance > unit->object.bounding_sphere_radius + zombie->object.bounding_sphere_radius + SHOVE_REACH)
		return FALSE;
	horde_unit_facing(unit, &facing);
	return dot_product3d(&facing, &delta) >= 0.5f;
}

/* a zombie follows its nearest player when it has nothing else to do: the
ones risen here, and the ones the map placed or a script attached (a10's
spare zombies for the whistle lesson), which are on the zombies' team too.
Not one a script is driving (a command list, a recording, a custom
animation), nor one asleep, fighting, charging, obeying, in a vehicle or
talking, nor one just shoved */
static void horde_zombies_update(
	long tick)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long index;

	/* (the risen list: the dead and the deleted out of it; a shove over) */
	for (index = 0; index < MAXIMUM_ZOMBIES; index++)
	{
		if (zombies[index] != NONE && !horde_living_biped(zombies[index]))
			zombies[index] = NONE;
	}
	for (index = 0; index < MAXIMUM_SHOVED; index++)
	{
		if (horde_state->shoved[index].unit_index != NONE &&
			(tick >= horde_state->shoved[index].until_tick || !horde_living_biped(horde_state->shoved[index].unit_index)))
		{
			horde_state->shoved[index].unit_index = NONE;
		}
	}
	data_iterator_new(&iterator, actor_data);
	while ((actor = data_iterator_next(&iterator)) != NULL)
	{
		struct biped_datum *zombie;
		long actor_index = iterator.datum_index;
		long player_unit_index;
		real distance_squared = 0.f;

		if ((tick + iterator.absolute_index) % FOLLOW_CHECK_TICKS != 0)
			continue;
		zombie = horde_zombie_of_actor(actor_index, actor);
		if (!zombie || horde_zombie_scripted(actor, zombie))
			continue;
		player_unit_index = horde_nearest_player_unit(&zombie->object.position, &distance_squared);
		if (player_unit_index == NONE)
			continue;
		/* (one right in front of a player: the shove is offered, for the
		scripts' player_action_test_shove_enabled) */
		{
			real distance;

			if (horde_zombie_in_front(unit_get(player_unit_index), zombie, &distance))
				stubbs_functions_action_note_shove_offered();
		}
		if (horde_shoved_slot(actor->meta.unit_index) != NONE)
			continue;
		switch (actor->state.action)
		{
		case _actor_action_sleep:
		case _actor_action_fight:
		case _actor_action_charge:
		case _actor_action_obey:
		case _actor_action_vehicle:
		case _actor_action_converse:
			continue;
		}
		if (actor_target_unit_index(actor_index) != NONE)
			continue;
		if (distance_squared > FOLLOW_DISTANCE * FOLLOW_DISTANCE)
			horde_zombie_move(actor_index, player_unit_index, NULL);
		else if (distance_squared < FOLLOW_STOP_DISTANCE * FOLLOW_STOP_DISTANCE &&
			actor->control.path.destination_orders.destination_type == _destination_raw_location)
		{
			actor_move_halt(actor_index);
		}
	}
}

/* ---------- the whistle and the shove

Stubbs's two ways of herding his zombies, on the action button when there
is nobody to eat and no limb to tear. With a zombie right in front of him
he shoves it: it walks off the way he is looking. Otherwise, and when Halo
has no use for the button either (a door, a vehicle), he whistles: every
zombie in earshot that a script isn't driving comes to him, the shoved ones
too. Only in his own body: the hand has no mouth, and a human he drives
reloads on that button. */

static boolean horde_call_ready(
	struct player_datum const *player,
	long tick)
{
	short local_player_index = player->local_player_index;

	if (local_player_index < 0 || local_player_index >= MAXIMUM_HORDE_LOCAL_PLAYERS)
		local_player_index = 0;
	if (tick < horde_state->call_tick[local_player_index] + CALL_TICKS)
		return FALSE;
	horde_state->call_tick[local_player_index] = tick;
	return TRUE;
}

static boolean horde_shove(
	long player_index,
	long unit_index)
{
	struct player_datum *player = player_get(player_index);
	struct unit_datum *unit = unit_get(unit_index);
	struct data_iterator iterator;
	struct actor_datum *actor;
	long best_actor_index = NONE, best_unit_index = NONE;
	real best_distance = 0.f;
	real_vector3d facing;
	real_point3d destination;
	long index, slot = NONE;

	data_iterator_new(&iterator, actor_data);
	while ((actor = data_iterator_next(&iterator)) != NULL)
	{
		struct biped_datum *zombie = horde_zombie_of_actor(iterator.datum_index, actor);
		real distance;

		if (!zombie || horde_zombie_scripted(actor, zombie) || !horde_zombie_in_front(unit, zombie, &distance))
			continue;
		if (best_actor_index == NONE || distance < best_distance)
		{
			best_actor_index = iterator.datum_index;
			best_unit_index = actor->meta.unit_index;
			best_distance = distance;
		}
	}
	if (best_actor_index == NONE)
		return FALSE;
	/* (one is offered: the button is his, even while the last call plays) */
	if (!horde_call_ready(player, game_time_get()))
		return TRUE;
	horde_unit_facing(unit, &facing);
	destination = unit->object.position;
	destination.x += facing.i * SHOVE_DISTANCE;
	destination.y += facing.j * SHOVE_DISTANCE;
	horde_zombie_move(best_actor_index, unit_index, &destination);
	slot = horde_shoved_slot(best_unit_index);
	for (index = 0; slot == NONE && index < MAXIMUM_SHOVED; index++)
	{
		if (horde_state->shoved[index].unit_index == NONE)
			slot = index;
	}
	if (slot != NONE)
	{
		horde_state->shoved[slot].unit_index = best_unit_index;
		horde_state->shoved[slot].until_tick = game_time_get() + SHOVE_TICKS;
	}
	stubbs_engine_unit_play_class_animation(unit_index, STUBBS_ANIMATION_SLOT_SHOVE);
	stubbs_functions_action_note_shove();
	stubbs_mode_log("horde: unit 0x%04lX shoves zombie 0x%04lX on its way",
		unit_index & UNSIGNED_SHORT_MAX, best_unit_index & UNSIGNED_SHORT_MAX);
	return TRUE;
}

boolean stubbs_horde_player_whistle(
	long player_index)
{
	struct player_datum *player;
	struct unit_datum *unit;
	struct data_iterator iterator;
	struct actor_datum *actor;
	long called = 0;

	if (!horde_begin())
		return FALSE;
	player = player_get(player_index);
	if (player->unit_index == NONE || !horde_living_biped(player->unit_index) ||
		player->unit_index != stubbs_engine_player_origin_unit(player_index) ||
		stubbs_engine_unit_is_thrown(player->unit_index))
	{
		return FALSE;
	}
	if (!horde_call_ready(player, game_time_get()))
		return TRUE;
	unit = unit_get(player->unit_index);
	data_iterator_new(&iterator, actor_data);
	while ((actor = data_iterator_next(&iterator)) != NULL)
	{
		struct biped_datum *zombie = horde_zombie_of_actor(iterator.datum_index, actor);
		long slot;

		if (!zombie || horde_zombie_scripted(actor, zombie) || actor->state.action == _actor_action_vehicle ||
			distance_squared3d(&zombie->object.position, &unit->object.position) > WHISTLE_RADIUS * WHISTLE_RADIUS)
		{
			continue;
		}
		slot = horde_shoved_slot(actor->meta.unit_index);
		if (slot != NONE)
			horde_state->shoved[slot].unit_index = NONE;
		horde_zombie_move(iterator.datum_index, player->unit_index, NULL);
		called++;
	}
	stubbs_engine_unit_play_class_animation(player->unit_index, STUBBS_ANIMATION_SLOT_WHISTLE);
	stubbs_functions_action_note_whistle();
	stubbs_mode_log("horde: unit 0x%04lX whistles: %ld zombies called",
		player->unit_index & UNSIGNED_SHORT_MAX, called);
	return TRUE;
}

/* ---------- the hooks */


/* ---------- knocked out

The retail game keeps a stun on every object: its kind, the ticks left and
the object that caused it. Two things set one:
- Damage whose flags have the Stubbs-only "knocks out" bit (Stubbs's punches
  and the zombies' blows; not the flatulence, not the humans' blows), when a
  hit of it would kill a living object, knocks it out for five seconds
  instead (kind 3). A knocked-out object hit by anything again dies. Friendly
  damage kills as Halo's does.
- A region destroyed whose collision region has a stun time (a lower and an
  upper bound in seconds, kept by stubbs_mode.c's collision rewrite) stuns
  the object for a random time between them (kind 2): a human's arms 3 to 6
  seconds. Another region lost with under a second of it left kills.
A new stun takes over only when there is none, or when it is shorter than
what is left. When the time is up the stun ends, and the game's "deferred"
damage (the globals' falling damage block, where Halo has the flaming death
damage) hits the object, from whoever stunned it: a knocked-out human has no
health left, so it kills him. Anything still alive gets back up.

A knocked-out unit plays its weapon class's "stunned" animation (stubbs_mode.c
puts it in Halo's land mine slot, which Halo never plays) as a custom
animation, which holds it where it fell; getting up ends it. The list is in
the game state (Stubbs mode only), so a saved game or a revert brings it back.
Its room is 64 objects at once; one more is killed as Halo would. */

enum
{
	STUBBS_DAMAGE_KNOCKS_OUT_BIT = 14,
	STUBBS_STUN_REGION = 2,
	STUBBS_STUN_KNOCKED_OUT = 3,
	KNOCKED_OUT_TICKS = 150,
	/* (a region lost with less than this left of a region's stun kills) */
	REGION_STUN_KILL_TICKS = 31,
	MAXIMUM_KNOCKOUTS = 64,

	/* the stunned animation's weapon class slot (stubbs_mode.c) */
	STUBBS_ANIMATION_SLOT_STUNNED = 19,

	/* Halo's falling damage element: the flaming death damage (Stubbs's
	"deferred" damage) */
	FALLING_DAMAGE_DEFERRED_OFFSET = 0x6C,
};

/* a collision region as stubbs_mode.c rewrites it: Halo's 0x54 bytes, with
Stubbs's stun time, limb and limb weapon in Halo's unused bytes */
struct stubbs_collision_region
{
	char name[TAG_STRING_LENGTH+1];
	unsigned long flags;
	/* (the limb tear's: the limb this region is, 0 none, 1 the left arm, 2
	the right, 3 the head; how likely a tear takes it, in thousandths) */
	short limb;
	short tear_weight;
	real damage_threshold;
	real stun_time_lower;
	real stun_time_upper;
	/* (the weapon the torn limb becomes: a tag index, NONE for none) */
	long limb_weapon_index;
	struct tag_reference destroyed_effect;
	struct tag_block permutations;
};

/* a collision region's permutation, as Halo's: its name. After the block,
as many again: the names of the limb's permutations (stubbs_mode.c) */
struct stubbs_collision_permutation
{
	char name[TAG_STRING_LENGTH+1];
};

struct stubbs_knockout_list
{
	struct
	{
		long object_index; /* NONE when free */
		long attacker_object_index;
		short ticks;
		short kind;
	} entries[MAXIMUM_KNOCKOUTS];
};

static struct stubbs_knockout_list *knockouts;

void stubbs_horde_knockout_initialize(
	void)
{
	if (!stubbs_mode_active())
		return;
	knockouts = game_state_malloc("stubbs knockouts", "list", sizeof(*knockouts));
	/* (and the eats, the bodies and the horde) */
	horde_state = game_state_malloc("stubbs horde", "state", sizeof(*horde_state));
	eats = horde_state->eats;
	bodies = horde_state->bodies;
	zombies = horde_state->zombies;
	stubbs_horde_knockout_initialize_for_new_map();
}

void stubbs_horde_knockout_initialize_for_new_map(
	void)
{
	long index;

	horde_reset();
	if (!knockouts)
		return;
	for (index = 0; index < MAXIMUM_KNOCKOUTS; index++)
	{
		knockouts->entries[index].object_index = NONE;
		knockouts->entries[index].attacker_object_index = NONE;
		knockouts->entries[index].ticks = 0;
		knockouts->entries[index].kind = 0;
	}
}

static long knockout_find(
	long object_index)
{
	long index;

	if (!knockouts || object_index == NONE)
		return NONE;
	for (index = 0; index < MAXIMUM_KNOCKOUTS; index++)
	{
		if (knockouts->entries[index].object_index == object_index)
			return index;
	}
	return NONE;
}

/* the unit's stunned animation, held as a custom animation */
static void knockout_animation_start(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct unit_definition *unit_definition;
	struct animation_graph *graph;
	struct animation_graph_unit_seat *seat;
	struct animation_graph_weapon_class *weapon_class;
	long graph_index;
	short animation_index;

	if (!unit)
		return;
	unit_definition = unit_definition_get(unit->definition_index);
	graph_index = unit_definition->object.animation_graph.index;
	if (graph_index == NONE)
		return;
	graph = animation_graph_definition_get(graph_index);
	if (!VALID_INDEX(unit->unit.animation.seat_index, graph->unit_seats.count))
		return;
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	if (!VALID_INDEX(unit->unit.animation.weapon_index, seat->weapon_classes.count))
		return;
	weapon_class = TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index,
		struct animation_graph_weapon_class);
	if (STUBBS_ANIMATION_SLOT_STUNNED >= weapon_class->animations.count)
		return;
	animation_index = animation_graph_animation_index_get(&weapon_class->animations)[STUBBS_ANIMATION_SLOT_STUNNED].animation_index;
	if (!VALID_INDEX(animation_index, graph->animations.count))
		return;
	animation_index = animation_choose_random_permutation_internal(TRUE, graph_index, animation_index);
	object_start_interpolation(unit_index, 6);
	unit->unit.animation.state = _unit_state_user_animation;
	unit_set_animation_external(unit_index, graph_index, animation_index);
}

/* the retail game's stun: none on a dead object; one in place gives way only
to a shorter one */
static boolean knockout_set(
	long object_index,
	short ticks,
	long attacker_object_index,
	short kind)
{
	struct object_datum *object = object_try_and_get(object_index);
	long index;

	if (!knockouts || !object || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		return FALSE;
	if (ticks < 1)
		ticks = 1;
	index = knockout_find(object_index);
	if (index != NONE)
	{
		if (knockouts->entries[index].ticks > 0 && ticks >= knockouts->entries[index].ticks)
			return TRUE;
	}
	else
	{
		for (index = 0; index < MAXIMUM_KNOCKOUTS; index++)
		{
			if (knockouts->entries[index].object_index == NONE)
				break;
		}
		if (index == MAXIMUM_KNOCKOUTS)
		{
			static boolean logged;

			if (!logged)
			{
				logged = TRUE;
				stubbs_mode_log("knocked out: no room for more than %d at once", MAXIMUM_KNOCKOUTS);
			}
			return FALSE;
		}
		knockouts->entries[index].object_index = object_index;
	}
	knockouts->entries[index].ticks = ticks;
	knockouts->entries[index].attacker_object_index = attacker_object_index;
	knockouts->entries[index].kind = kind;
	if (kind == STUBBS_STUN_KNOCKED_OUT && TEST_FLAG(_object_mask_unit, object->object.type))
	{
		struct unit_datum *unit = unit_get(object_index);

		/* (its actor does nothing while it is out) */
		if (unit->unit.actor_index != NONE && actor_try_and_get(unit->unit.actor_index))
			actor_braindead(unit->unit.actor_index, TRUE);
		knockout_animation_start(object_index);
	}
	return TRUE;
}

boolean stubbs_horde_knock_out(
	long object_index,
	struct damage_definition const *damage_definition,
	struct damage_data const *damage,
	unsigned long being_damaged_flags,
	real damage_amount)
{
	long index;

	if (!stubbs_mode_active() || !knockouts || !damage_definition || !damage)
		return FALSE;
	if (!TEST_FLAG(damage_definition->flags, STUBBS_DAMAGE_KNOCKS_OUT_BIT) ||
		TEST_FLAG(being_damaged_flags, _object_being_damaged_by_friendly_bit))
	{
		return FALSE;
	}
	index = knockout_find(object_index);
	if (index != NONE && knockouts->entries[index].kind == STUBBS_STUN_KNOCKED_OUT && damage_amount != 0.f)
		return FALSE;
	if (!knockout_set(object_index, KNOCKED_OUT_TICKS, damage->owner_object_index, STUBBS_STUN_KNOCKED_OUT))
		return FALSE;
	stubbs_mode_log("knocked out: object 0x%04lX, by 0x%04lX", object_index & UNSIGNED_SHORT_MAX,
		damage->owner_object_index & UNSIGNED_SHORT_MAX);
	return TRUE;
}

void stubbs_horde_region_destroyed(
	long object_index,
	short region_index,
	long attacker_object_index)
{
	struct object_datum *object;
	struct object_definition *definition;
	struct collision_model *collision_model;
	struct stubbs_collision_region const *region;
	real lower, upper;

	if (!stubbs_mode_active() || !knockouts)
		return;
	object = object_try_and_get(object_index);
	if (!object)
		return;
	definition = object_definition_get(object->definition_index);
	if (definition->object.collision_model.index == NONE)
		return;
	collision_model = collision_model_definition_get(definition->object.collision_model.index);
	if (!VALID_INDEX(region_index, collision_model->resistance.regions.count))
		return;
	region = TAG_BLOCK_GET_ELEMENT(&collision_model->resistance.regions, region_index, struct stubbs_collision_region);
	lower = region->stun_time_lower;
	upper = region->stun_time_upper;
	if (!(upper > 0.f) || !(lower >= 0.f) || upper > 3600.f)
		return;
	if (knockout_set(object_index, (short)(real_random_range(lower, upper) * TICKS_PER_SECOND),
		attacker_object_index, STUBBS_STUN_REGION))
	{
		stubbs_mode_log("stunned: object 0x%04lX lost region %d", object_index & UNSIGNED_SHORT_MAX, region_index);
	}
}

boolean stubbs_horde_region_destroyed_kills(
	long object_index)
{
	long index = knockout_find(object_index);

	if (index == NONE || knockouts->entries[index].kind != STUBBS_STUN_REGION ||
		knockouts->entries[index].ticks >= REGION_STUN_KILL_TICKS)
	{
		return FALSE;
	}
	knockouts->entries[index].object_index = NONE;
	return TRUE;
}

boolean stubbs_horde_knocked_out(
	long object_index)
{
	long index = knockout_find(object_index);

	return index != NONE && knockouts->entries[index].kind == STUBBS_STUN_KNOCKED_OUT;
}

/* the time up: the deferred damage from whoever stunned it, else up again */
static void knockout_expire(
	long object_index,
	long attacker_object_index,
	short kind)
{
	struct game_globals *game_globals = scenario_get_game_globals();
	struct object_datum *object = object_try_and_get(object_index);
	long deferred = NONE;

	if (!object)
		return;
	if (game_globals && game_globals->falling_damage.count > 0)
	{
		unsigned char const *falling_damage = TAG_BLOCK_GET_ELEMENT(&game_globals->falling_damage, 0, unsigned char);
		struct tag_reference const *reference = (struct tag_reference const *)(falling_damage + FALLING_DAMAGE_DEFERRED_OFFSET);

		deferred = reference->index;
	}
	if (deferred != NONE)
	{
		struct object_datum *attacker = object_try_and_get(attacker_object_index);
		struct damage_data damage_data;

		damage_data_new(&damage_data, deferred);
		SET_FLAG(damage_data.flags, _damage_from_weapon_bit, TRUE);
		if (attacker)
		{
			damage_data.owner_player_index = attacker->object.owner_player_index;
			damage_data.owner_object_index = attacker->object.owner_object_index != NONE ?
				attacker->object.owner_object_index : attacker_object_index;
			damage_data.owner_team_index = attacker->object.owner_team_index;
		}
		object_cause_damage(&damage_data, object_index, NONE, NONE, NONE, NULL);
	}
	object = object_try_and_get(object_index);
	if (!object || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		stubbs_mode_log("knocked out: object 0x%04lX died", object_index & UNSIGNED_SHORT_MAX);
		return;
	}
	if (kind == STUBBS_STUN_KNOCKED_OUT && TEST_FLAG(_object_mask_unit, object->object.type))
	{
		struct unit_datum *unit = unit_get(object_index);

		unit_stop_custom_animation(object_index);
		if (unit->unit.actor_index != NONE && actor_try_and_get(unit->unit.actor_index))
			actor_braindead(unit->unit.actor_index, FALSE);
	}
	stubbs_mode_log("knocked out: object 0x%04lX got up", object_index & UNSIGNED_SHORT_MAX);
}

static void knockouts_update(
	void)
{
	long index;

	if (!stubbs_mode_active() || !knockouts)
		return;
	for (index = 0; index < MAXIMUM_KNOCKOUTS; index++)
	{
		long object_index = knockouts->entries[index].object_index;
		struct object_datum *object;
		long attacker_object_index;
		short kind;

		if (object_index == NONE)
			continue;
		object = object_try_and_get(object_index);
		if (!object || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		{
			knockouts->entries[index].object_index = NONE;
			continue;
		}
		if (--knockouts->entries[index].ticks > 0)
			continue;
		attacker_object_index = knockouts->entries[index].attacker_object_index;
		kind = knockouts->entries[index].kind;
		knockouts->entries[index].object_index = NONE;
		knockout_expire(object_index, attacker_object_index, kind);
	}
}


/* ---------- the limb tear

The retail game's: Stubbs, empty-handed, takes hold of a knocked-out,
stunned or unsuspecting human (one whose scripts let him lose regions) and tears off a
limb. A region of the human's collision model that is a limb (the left
arm, the right arm or the head) and is still on is picked at random by its
likelihood. Both play the paired animations for it (the moves two units
play together: stubbs_mode.c keeps them), Stubbs's part and the human's
from the pair of the same name ('zm' a man's, 'zl' the maul boss's), lined
up from Stubbs's place and facing. At the human's key frame the region is
torn off (as if destroyed, its stun with it), and the limb's weapon goes
into Stubbs's hands. The scripts' (player_action_test_limb_tear) is true
from the start.

In the maps only the left arm has tear animations (a man's, and the maul
boss's); a limb with no weapon still goes. Not in the game state: a saved game
loaded mid-tear forgets it (the torn limb and the weapon are objects, which
the state keeps). A human with no stun can be torn when he is taken
unawares (tear_victim_unsuspecting). The limb's weapon takes the
permutation that matches his clothes (tear_limb_permutation_set). */

enum
{
	MAXIMUM_TEARS = 4,
	TEAR_LIMB_LEFT_ARM = 1,
	TEAR_LIMB_HEAD = 3,
	/* the tear-left, tear-right and tear-head slots of a pair's animations */
	TEAR_PAIR_SLOT_FIRST = 9,
	/* a seat's paired action (0x40 bytes) */
	STUBBS_SEAT_PAIR_SIZE = 0x40,
	STUBBS_SEAT_PAIR_ROLE_OFFSET = 0x04,
	STUBBS_SEAT_PAIR_NAME_OFFSET = 0x08,
	STUBBS_SEAT_PAIR_ANIMATIONS_OFFSET = 0x34,
	/* (past the longer animation's end, the tear ends anyway) */
	TEAR_EXTRA_TICKS = 15,
};

struct horde_tear
{
	long stubbs_unit_index; /* NONE when free */
	long victim_unit_index;
	short region_index;
	short stubbs_animation_index;
	short victim_animation_index;
	short victim_key_frame;
	long stubbs_graph_index;
	long victim_graph_index;
	long started_tick;
	long end_tick;
	boolean torn;
};

static struct horde_tear tears[MAXIMUM_TEARS] =
{
	{ NONE }, { NONE }, { NONE }, { NONE },
};

static struct horde_tear *tear_of_unit(
	long unit_index)
{
	long index;

	for (index = 0; index < MAXIMUM_TEARS; index++)
	{
		if (tears[index].stubbs_unit_index != NONE &&
			(tears[index].stubbs_unit_index == unit_index || tears[index].victim_unit_index == unit_index))
		{
			return &tears[index];
		}
	}
	return NULL;
}

/* a unit's graph, and the pairs of its seat (else of the first seat that
has any): FALSE for none */
static boolean tear_unit_pairs(
	long unit_index,
	long *graph_index,
	unsigned long *count,
	unsigned long *address)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct animation_graph *graph;
	short seat_index;

	*graph_index = unit_definition_get(unit->definition_index)->object.animation_graph.index;
	if (*graph_index == NONE)
		return FALSE;
	if (stubbs_mode_animation_seat_pairs(*graph_index, unit->unit.animation.seat_index, count, address))
		return TRUE;
	graph = animation_graph_definition_get(*graph_index);
	for (seat_index = 0; seat_index < (short)graph->unit_seats.count; seat_index++)
	{
		if (stubbs_mode_animation_seat_pairs(*graph_index, seat_index, count, address))
			return TRUE;
	}
	return FALSE;
}

/* a pair's animation for a slot: NONE for none */
static short tear_pair_animation(
	unsigned char const *pair,
	short slot,
	long graph_index)
{
	unsigned long count, address;
	short animation_index;
	short const *animations;

	memcpy(&count, pair + STUBBS_SEAT_PAIR_ANIMATIONS_OFFSET, 4);
	memcpy(&address, pair + STUBBS_SEAT_PAIR_ANIMATIONS_OFFSET + 4, 4);
	if (slot < 0 || (unsigned long)slot >= count || count > 0x100 || !address)
		return NONE;
	animations = xbox_pointer(address);
	animation_index = animations[slot];
	if (!VALID_INDEX(animation_index, animation_graph_definition_get(graph_index)->animations.count))
		return NONE;
	return animation_index;
}

/* the paired animations of Stubbs's part (role 0) and the victim's (role
1) in a slot, from the first of Stubbs's pairs the victim has too */
static boolean tear_find_animations(
	struct horde_tear *tear,
	short slot)
{
	unsigned long stubbs_count, stubbs_address, victim_count, victim_address, index, other;
	unsigned char const *stubbs_pairs, *victim_pairs;

	if (!tear_unit_pairs(tear->stubbs_unit_index, &tear->stubbs_graph_index, &stubbs_count, &stubbs_address) ||
		!tear_unit_pairs(tear->victim_unit_index, &tear->victim_graph_index, &victim_count, &victim_address) ||
		stubbs_count > 0x100 || victim_count > 0x100)
	{
		return FALSE;
	}
	stubbs_pairs = xbox_pointer(stubbs_address);
	victim_pairs = xbox_pointer(victim_address);
	for (index = 0; index < stubbs_count; index++)
	{
		unsigned char const *pair = stubbs_pairs + index * STUBBS_SEAT_PAIR_SIZE;
		short role;

		memcpy(&role, pair + STUBBS_SEAT_PAIR_ROLE_OFFSET, 2);
		if (role != 0)
			continue;
		tear->stubbs_animation_index = tear_pair_animation(pair, slot, tear->stubbs_graph_index);
		if (tear->stubbs_animation_index == NONE)
			continue;
		for (other = 0; other < victim_count; other++)
		{
			unsigned char const *victim_pair = victim_pairs + other * STUBBS_SEAT_PAIR_SIZE;

			memcpy(&role, victim_pair + STUBBS_SEAT_PAIR_ROLE_OFFSET, 2);
			if (role != 1 || strncmp((char const *)pair + STUBBS_SEAT_PAIR_NAME_OFFSET,
				(char const *)victim_pair + STUBBS_SEAT_PAIR_NAME_OFFSET, TAG_STRING_LENGTH))
			{
				continue;
			}
			tear->victim_animation_index = tear_pair_animation(victim_pair, slot, tear->victim_graph_index);
			if (tear->victim_animation_index != NONE)
				return TRUE;
		}
	}
	return FALSE;
}

/* the limb a tear takes: a region still on, picked by its likelihood among
the ones with paired animations for both; FALSE for none */
static boolean tear_choose_region(
	struct horde_tear *tear)
{
	struct object_datum *victim = object_get(tear->victim_unit_index);
	struct object_definition *definition = object_definition_get(victim->definition_index);
	struct collision_model *collision_model;
	long total = 0, pick;
	short region_index;

	if (definition->object.collision_model.index == NONE)
		return FALSE;
	collision_model = collision_model_definition_get(definition->object.collision_model.index);
	for (region_index = 0; region_index < (short)MIN(collision_model->resistance.regions.count, 32); region_index++)
	{
		struct stubbs_collision_region const *region =
			TAG_BLOCK_GET_ELEMENT(&collision_model->resistance.regions, region_index, struct stubbs_collision_region);

		if (!TEST_FLAG(victim->object.regions_destroyed_flags, region_index) && region->tear_weight > 0 &&
			region->limb >= TEAR_LIMB_LEFT_ARM && region->limb <= TEAR_LIMB_HEAD)
		{
			total += region->tear_weight;
		}
	}
	if (total <= 0)
		return FALSE;
	pick = (long)(real_random_range(0.f, (real)total));
	for (region_index = 0; region_index < (short)MIN(collision_model->resistance.regions.count, 32); region_index++)
	{
		struct stubbs_collision_region const *region =
			TAG_BLOCK_GET_ELEMENT(&collision_model->resistance.regions, region_index, struct stubbs_collision_region);

		if (TEST_FLAG(victim->object.regions_destroyed_flags, region_index) || region->tear_weight <= 0 ||
			region->limb < TEAR_LIMB_LEFT_ARM || region->limb > TEAR_LIMB_HEAD)
		{
			continue;
		}
		pick -= region->tear_weight;
		if (pick < 0 && tear_find_animations(tear, (short)(TEAR_PAIR_SLOT_FIRST + region->limb - TEAR_LIMB_LEFT_ARM)))
		{
			tear->region_index = region_index;
			return TRUE;
		}
	}
	return FALSE;
}

/* a unit's part in the tear, as a custom animation from the shared place */
static void tear_animation_start(
	long unit_index,
	long graph_index,
	short animation_index,
	real_point3d const *position,
	real_vector3d const *forward)
{
	struct unit_datum *unit = unit_get(unit_index);
	real_vector3d up = { 0.f, 0.f, 1.f };

	object_start_interpolation(unit_index, 6);
	object_set_position(unit_index, position, forward, &up);
	unit->unit.desired_facing_vector = *forward;
	unit->unit.desired_aiming_vector = *forward;
	unit->unit.desired_looking_vector = *forward;
	unit->unit.animation.state = _unit_state_user_animation;
	unit_set_animation_external(unit_index, graph_index, animation_index);
}

/* the retail game's test for a human with no stun: whether he is taken
unawares. It is Halo's unit_unsuspecting (units.c) as Stubbs has it: from
behind him (he faces away from Stubbs), or asleep, or from well above (the
way to him more than 0.6 down); never a unit whose definition says it is
never unsuspecting. Unlike Halo's, the way is normalized and his facing is
his body's, not where he looks. */
static boolean tear_victim_unsuspecting(
	long victim_index,
	real_point3d const *stubbs_position)
{
	struct unit_datum *victim = unit_try_and_get(victim_index);
	struct unit_definition *definition;
	real_vector3d direction;

	if (!victim || victim->object.type != _object_type_biped)
		return FALSE;
	definition = unit_definition_get(victim->definition_index);
	if (TEST_FLAG(definition->unit.flags, _unit_never_unsuspecting_bit))
		return FALSE;
	vector_from_points3d(stubbs_position, &victim->object.bounding_sphere_center, &direction);
	normalize3d(&direction);
	if (direction.k < -0.6f)
		return TRUE;
	if (dot_product3d(&direction, &victim->object.forward) > 0.f)
		return TRUE;
	return victim->object.parent_object_index == NONE &&
		victim->unit.animation.base_seat_index == _unit_base_seat_asleep;
}

/* whether Stubbs can tear a limb off this unit now */
static boolean tear_can_start(
	long stubbs_index,
	long victim_index)
{
	struct biped_datum *stubbs = horde_living_biped(stubbs_index);
	struct biped_datum *victim = horde_living_biped(victim_index);
	real_vector3d delta;
	real distance;
	long index;

	if (!stubbs || !victim || stubbs_index == victim_index || tear_of_unit(stubbs_index) || tear_of_unit(victim_index))
		return FALSE;
	/* (empty-handed) */
	if (stubbs->unit.current_weapon_index != NONE &&
		stubbs->unit.weapon_object_indices[stubbs->unit.current_weapon_index] != NONE)
	{
		return FALSE;
	}
	if (stubbs_engine_unit_is_thrown(stubbs_index))
		return FALSE;
	/* (any team's: only the humans' limbs can be torn, by their regions'
	likelihoods and the paired animations) */
	if (victim->unit.player_index != NONE)
		return FALSE;
	if (victim->object.parent_object_index != NONE || stubbs->object.parent_object_index != NONE)
		return FALSE;
	/* (the scripts' objects_cannot_lose_regions: stubbs_functions.c) */
	if (stubbs_functions_object_cannot(victim_index, _stubbs_object_cannot_lose_regions_bit))
		return FALSE;
	/* (knocked out, or stunned by a lost region; or, with no stun, taken
	unawares) */
	index = knockout_find(victim_index);
	if (index != NONE)
	{
		if (knockouts->entries[index].kind != STUBBS_STUN_KNOCKED_OUT &&
			knockouts->entries[index].kind != STUBBS_STUN_REGION)
		{
			return FALSE;
		}
	}
	else if (!tear_victim_unsuspecting(victim_index, &stubbs->object.position))
	{
		return FALSE;
	}
	vector_from_points3d(&stubbs->object.bounding_sphere_center, &victim->object.bounding_sphere_center, &delta);
	distance = normalize3d(&delta);
	if (distance > stubbs->object.bounding_sphere_radius + victim->object.bounding_sphere_radius + EAT_REACH)
		return FALSE;
	{
		real_vector3d facing = stubbs->object.forward;

		if (stubbs->unit.player_index != NONE)
		{
			facing = stubbs->unit.aiming_vector;
			facing.k = 0.f;
			if (normalize3d(&facing) == 0.f)
				facing = stubbs->object.forward;
		}
		if (dot_product3d(&facing, &delta) < 0.5f)
			return FALSE;
	}
	return TRUE;
}

static long tear_find_victim(
	long stubbs_index)
{
	struct unit_datum *stubbs = unit_try_and_get(stubbs_index);
	long object_indices[16];
	long best = NONE;
	real best_distance = 0.f;
	short count, number;

	if (!stubbs)
		return NONE;
	count = objects_in_sphere(
		0,
		_object_mask_biped,
		&stubbs->object.location,
		&stubbs->object.bounding_sphere_center,
		stubbs->object.bounding_sphere_radius + 1.5f,
		object_indices,
		NUMBEROF(object_indices));
	for (number = 0; number < count; number++)
	{
		real distance;

		if (!tear_can_start(stubbs_index, object_indices[number]))
			continue;
		distance = distance_squared3d(&stubbs->object.bounding_sphere_center,
			&object_get(object_indices[number])->object.bounding_sphere_center);
		if (best == NONE || distance < best_distance)
		{
			best = object_indices[number];
			best_distance = distance;
		}
	}
	return best;
}

static boolean tear_start(
	long stubbs_index,
	long victim_index)
{
	struct horde_tear *tear = NULL;
	struct unit_datum *stubbs = unit_get(stubbs_index);
	struct unit_datum *victim = unit_get(victim_index);
	struct animation_graph *graph;
	struct animation const *animation;
	real_vector3d forward;
	real_point3d position;
	long index;

	for (index = 0; index < MAXIMUM_TEARS && !tear; index++)
	{
		if (tears[index].stubbs_unit_index == NONE)
			tear = &tears[index];
	}
	if (!tear)
		return FALSE;
	tear->stubbs_unit_index = stubbs_index;
	tear->victim_unit_index = victim_index;
	if (!tear_choose_region(tear))
	{
		tear->stubbs_unit_index = NONE;
		return FALSE;
	}
	/* (his stun ends: the tear holds him now) */
	index = knockout_find(victim_index);
	if (index != NONE)
		knockouts->entries[index].object_index = NONE;
	if (victim->unit.actor_index != NONE && actor_try_and_get(victim->unit.actor_index))
		actor_braindead(victim->unit.actor_index, TRUE);
	/* (both from Stubbs's place, facing the victim) */
	position = stubbs->object.position;
	vector_from_points3d(&stubbs->object.position, &victim->object.position, &forward);
	forward.k = 0.f;
	if (normalize3d(&forward) == 0.f)
		forward = stubbs->object.forward;
	tear_animation_start(stubbs_index, tear->stubbs_graph_index, tear->stubbs_animation_index, &position, &forward);
	tear_animation_start(victim_index, tear->victim_graph_index, tear->victim_animation_index, &position, &forward);
	graph = animation_graph_definition_get(tear->victim_graph_index);
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, tear->victim_animation_index, struct animation);
	tear->victim_key_frame = animation->private_key_frame_index > 0 ? animation->private_key_frame_index :
		(short)(animation->frame_count / 2);
	tear->end_tick = animation->frame_count;
	graph = animation_graph_definition_get(tear->stubbs_graph_index);
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, tear->stubbs_animation_index, struct animation);
	if (animation->frame_count > tear->end_tick)
		tear->end_tick = animation->frame_count;
	tear->started_tick = game_time_get();
	tear->end_tick += tear->started_tick + TEAR_EXTRA_TICKS;
	tear->torn = FALSE;
	stubbs_functions_action_note_limb_tear();
	stubbs_mode_log("limb tear: unit 0x%04lX takes hold of unit 0x%04lX (region %d, %s)",
		stubbs_index & UNSIGNED_SHORT_MAX, victim_index & UNSIGNED_SHORT_MAX, (int)tear->region_index,
		TAG_BLOCK_GET_ELEMENT(&graph->animations, tear->stubbs_animation_index, struct animation)->name);
	return TRUE;
}

/* the limb's look: the retail game's. The region's permutation the victim
has on (his clothes: a jacket, a T-shirt) names, in Stubbs's collision
model, the permutation the limb's weapon takes in all its regions.
stubbs_mode.c keeps those names after the region's permutations. */
static void tear_limb_permutation_set(
	struct horde_tear const *tear,
	struct stubbs_collision_region const *region,
	long weapon_index)
{
	struct stubbs_collision_permutation const *permutations;
	char limb_permutation_name[sizeof(permutations->name)];
	byte const *region_permutations;
	short region_count;
	long permutation_index;

	if (region->permutations.count <= 0)
		return;
	region_permutations = object_get_region_permutations(tear->victim_unit_index, &region_count);
	permutation_index = region_permutations && tear->region_index < region_count ?
		region_permutations[tear->region_index] : 0;
	permutation_index = MIN(permutation_index, region->permutations.count - 1);
	permutations = TAG_BLOCK_GET_ELEMENT(&region->permutations, 0, struct stubbs_collision_permutation);
	/* (the names, after the block) */
	csstrncpy(limb_permutation_name, permutations[region->permutations.count + permutation_index].name,
		sizeof(limb_permutation_name) - 1);
	limb_permutation_name[sizeof(limb_permutation_name) - 1] = 0;
	if (limb_permutation_name[0])
		object_permute_region(weapon_index, limb_permutation_name, NONE, TRUE);
}

/* the key frame: the region torn off, its weapon in Stubbs's hands */
static void tear_limb(
	struct horde_tear *tear)
{
	struct object_datum *victim = object_get(tear->victim_unit_index);
	struct object_definition *definition = object_definition_get(victim->definition_index);
	struct stubbs_collision_region const *region;
	long weapon_definition_index, weapon_index = NONE;

	tear->torn = TRUE;
	if (definition->object.collision_model.index == NONE)
		return;
	region = TAG_BLOCK_GET_ELEMENT(&collision_model_definition_get(definition->object.collision_model.index)->resistance.regions,
		tear->region_index, struct stubbs_collision_region);
	weapon_definition_index = region->limb_weapon_index;
	if (weapon_definition_index != NONE && tag_index_is_group(weapon_definition_index, WEAPON_DEFINITION_TAG))
	{
		struct object_placement_data placement;

		object_placement_data_new(&placement, weapon_definition_index, tear->stubbs_unit_index);
		weapon_index = object_new(&placement);
		if (weapon_index != NONE)
			tear_limb_permutation_set(tear, region, weapon_index);
		if (weapon_index != NONE &&
			(object_get(weapon_index)->object.type != _object_type_weapon ||
			!unit_add_weapon_to_inventory(tear->stubbs_unit_index, weapon_index, _unit_add_weapon_replace)))
		{
			object_delete(weapon_index);
			weapon_index = NONE;
		}
	}
	stubbs_object_destroy_region(tear->victim_unit_index, tear->region_index, tear->stubbs_unit_index);
	stubbs_mode_log("limb tear: unit 0x%04lX tears region %d off unit 0x%04lX%s",
		tear->stubbs_unit_index & UNSIGNED_SHORT_MAX, (int)tear->region_index,
		tear->victim_unit_index & UNSIGNED_SHORT_MAX, weapon_index != NONE ? ", and holds it" : "");
}

static void tear_end(
	struct horde_tear *tear)
{
	struct unit_datum *stubbs = unit_try_and_get(tear->stubbs_unit_index);
	struct unit_datum *victim = unit_try_and_get(tear->victim_unit_index);

	if (stubbs && stubbs->object.animation.state.index == tear->stubbs_animation_index)
		unit_stop_custom_animation(tear->stubbs_unit_index);
	if (victim && !TEST_FLAG(victim->object.damage_flags, _object_dead_bit))
	{
		if (victim->object.animation.state.index == tear->victim_animation_index)
			unit_stop_custom_animation(tear->victim_unit_index);
		if (victim->unit.actor_index != NONE && actor_try_and_get(victim->unit.actor_index))
			actor_braindead(victim->unit.actor_index, FALSE);
	}
	tear->stubbs_unit_index = NONE;
}

static void tears_update(
	void)
{
	long index, tick = game_time_get();

	for (index = 0; index < MAXIMUM_TEARS; index++)
	{
		struct horde_tear *tear = &tears[index];
		struct unit_datum *stubbs, *victim;

		if (tear->stubbs_unit_index == NONE)
			continue;
		stubbs = unit_try_and_get(tear->stubbs_unit_index);
		victim = unit_try_and_get(tear->victim_unit_index);
		if (!stubbs || !victim || TEST_FLAG(stubbs->object.damage_flags, _object_dead_bit) || tick >= tear->end_tick)
		{
			tear_end(tear);
			continue;
		}
		if (!tear->torn && !TEST_FLAG(victim->object.damage_flags, _object_dead_bit) &&
			(victim->object.animation.state.index != tear->victim_animation_index ||
			victim->object.animation.state.frame_index >= tear->victim_key_frame))
		{
			tear_limb(tear);
		}
		/* (done when Stubbs's part is: his animation over) */
		if (tear->torn && (stubbs->unit.animation.state != _unit_state_user_animation ||
			stubbs->object.animation.state.index != tear->stubbs_animation_index))
		{
			tear_end(tear);
		}
	}
}

void stubbs_horde_update(
	void)
{
	long tick;

	knockouts_update();
	if (!horde_begin())
		return;
	tears_update();
	tick = game_time_get();
	horde_eats_update(tick);
	horde_bodies_update(tick);
	horde_zombies_update(tick);
}

boolean stubbs_horde_player_action(
	long player_index)
{
	struct player_datum *player;
	long victim;

	if (!horde_begin())
		return FALSE;
	player = player_get(player_index);
	if (player->unit_index == NONE)
		return FALSE;
	if (horde_eat_of_unit(player->unit_index) || tear_of_unit(player->unit_index))
		return TRUE;
	/* (the retail game's order: his brains first, else a limb) */
	victim = horde_find_victim(player->unit_index);
	if (victim != NONE)
		return horde_eat_start(player_index, player->unit_index, victim);
	victim = tear_find_victim(player->unit_index);
	if (victim != NONE)
		return tear_start(player->unit_index, victim);
	/* (nobody to eat or tear: a zombie in front of his own body is shoved) */
	if (player->unit_index != stubbs_engine_player_origin_unit(player_index) ||
		stubbs_engine_unit_is_thrown(player->unit_index))
	{
		return FALSE;
	}
	return horde_shove(player_index, player->unit_index);
}

void stubbs_horde_unit_damaged_to_death(
	long unit_index,
	struct damage_data const *damage_data)
{
	struct unit_datum *unit;
	long zombie;

	if (!horde_begin() || !damage_data)
		return;
	unit = unit_try_and_get(unit_index);
	if (!unit || !horde_team_is_human(unit->object.owner_team_index) || unit->unit.player_index != NONE)
		return;
	if (horde_eat_of_unit(unit_index))
		return;
	if (damage_data->owner_team_index != STUBBS_TEAM_ZOMBIE &&
		damage_data->owner_player_index == NONE &&
		!horde_unit_is_ours(damage_data->owner_object_index))
	{
		return;
	}
	zombie = horde_zombie_variant_of_unit(unit_index);
	if (zombie == NONE)
		return;
	horde_body_add(unit_index, zombie);
}

boolean stubbs_horde_unit_finishing_move(
	long unit_index)
{
	struct unit_datum *unit;
	long victim;

	if (!horde_begin())
		return FALSE;
	unit = unit_try_and_get(unit_index);
	if (!unit || horde_eat_of_unit(unit_index))
		return FALSE;
	victim = horde_find_victim(unit_index);
	if (victim == NONE)
		return FALSE;
	return horde_eat_start(unit->unit.player_index, unit_index, victim);
}

/* ---------- the horde across a structure bsp switch

A zombie encounter of Stubbs's maps can stand for the player's own zombies:
the maps mark it with a flag Halo's encounters don't use (bit 7: a10's
"zombies" and "zombies_plaza", b10's "zombies_start" and "zombies_end").
Such an encounter's squad of no actors with starting locations is where his
zombies arrive when a script places it: a10 places "zombies_plaza" after
its switch to the plaza's bsp, its six starting locations in a row behind
the flag the player is put at. The zombies following him (in an encounter
so marked, or in none) are moved there, one to a starting location, and
take that squad, as awake as it starts (not braindead in a10); the ones
past the starting locations stay where they were. Placing it again moves
only the ones not in it */

enum
{
	_stubbs_encounter_player_horde_bit = 7,
};

static boolean horde_encounter_is_players(
	long encounter_index)
{
	struct scenario *scenario = global_scenario_get();
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(encounter_index);
	struct encounter_definition const *definition;

	if (!VALID_INDEX(absolute_index, scenario->ai_encounters.count))
		return FALSE;
	definition = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, absolute_index, struct encounter_definition);
	return TEST_FLAG(definition->flags, _stubbs_encounter_player_horde_bit) &&
		definition->team_index == STUBBS_TEAM_ZOMBIE;
}

void stubbs_horde_encounter_placed(
	long ai_reference)
{
	struct scenario *scenario;
	struct encounter_definition const *definition;
	long encounter_index, absolute_index;
	short squad_index;

	if (!horde_begin() || ai_reference == NONE)
		return;
	scenario = global_scenario_get();
	encounter_index = ai_reference & UNSIGNED_SHORT_MAX;
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(encounter_index);
	if (!horde_encounter_is_players(encounter_index))
		return;
	definition = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, absolute_index, struct encounter_definition);
	for (squad_index = 0; squad_index < definition->squads.count; squad_index++)
	{
		struct squad_definition const *squad = TAG_BLOCK_GET_ELEMENT(
			&definition->squads, squad_index, struct squad_definition);
		struct data_iterator iterator;
		struct actor_datum *actor;
		short location_index = 0;

		if (squad->min_count != 0 || squad->max_count != 0 || squad->starting_locations.count <= 0)
			continue;
		data_iterator_new(&iterator, actor_data);
		while (location_index < squad->starting_locations.count &&
			(actor = data_iterator_next(&iterator)) != NULL)
		{
			long actor_index = iterator.datum_index;
			struct actor_starting_location const *location;
			struct biped_datum *zombie = horde_zombie_of_actor(actor_index, actor);
			real_vector3d forward;
			long unit_index;

			if (!zombie)
				continue;
			if (actor->meta.encounter_index != NONE)
			{
				if (DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) == absolute_index ||
					!horde_encounter_is_players(actor->meta.encounter_index))
				{
					continue;
				}
			}
			unit_index = actor->meta.unit_index;
			location = TAG_BLOCK_GET_ELEMENT(&squad->starting_locations, location_index,
				struct actor_starting_location);
			location_index++;
			/* (what a script had it doing was over there) */
			if (actor->state.action == _actor_action_obey)
				actor_action_change(actor_index, _actor_action_none, NULL);
			actor->state.command_list_index = NONE;
			forward.i = (real)cos(location->facing);
			forward.j = (real)sin(location->facing);
			forward.k = 0.f;
			object_reset(unit_index);
			zombie->unit.desired_facing_vector = forward;
			zombie->unit.desired_aiming_vector = forward;
			zombie->unit.desired_looking_vector = forward;
			object_set_position(unit_index, &location->position, &forward, NULL);
			actor_change_encounter(actor_index, encounter_index, squad_index);
			/* (and is as awake as the encounter it joins starts its own) */
			actor_braindead(actor_index, TEST_FLAG(definition->flags, _encounter_braindead_bit));
			stubbs_mode_log("horde: zombie 0x%04lX brought to %s/%s, starting location %d",
				unit_index & UNSIGNED_SHORT_MAX, definition->name, squad->name, location_index - 1);
		}
	}
}

void stubbs_horde_set_resurrection_group(
	long ai_reference)
{
	if (!horde_begin())
		return;
	horde_state->resurrection_ai_reference = ai_reference;
}

#endif
