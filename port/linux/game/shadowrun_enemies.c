/*
SHADOWRUN_ENEMIES.C

The Shadowrun prototype's enemies that cast, in Shadowrun mode only
(shadowrun_mode.c). Read from its 2005 executable (01.12.07.0132) in Ghidra
and in its bytes, written fresh on our engine.

Its actors' casting data is each actor variant's srac tag (the actv's
reference at 0x34): blocks of 0x200 and more, the first byte of each its
switch.
- Teleport (0x00): its minimum (0x0C) and most (0x10) distance, the
  seconds between two (0x14), the chance it teleports out of danger
  instead of diving (0x20, actor 0x7C3) and the chances it teleports along
  a new path: fight's (0x24, as it picks a firing position, 0x13D90),
  flee's (0x30, 0x145E0), uncover's (0x3C, 0x1A2B0) and avoid's (0x48,
  0x118B0), each the first of three (actor 0x7C0, 0x7C1, 0x7C2). The
  dodges are rolled once a danger (0x34B20): unrolled, both on, for a
  danger that is not an enemy's grenade. The way out of danger is looked
  for as far as the teleport's minimum, untested (0x1C8F0: Halo's dive's
  distance otherwise, 1 for most bipeds, which the teleport's range never
  allowed), and the teleport (0x1DC70, from danger avoidance 0x1F050,
  where Halo would dive) goes along it with Halo's "dive" line
  (communication 44). The move (0x11E80, 0x3D040) teleports toward where
  its path ends while that is between the minimum and the most. Its unit
  pays the teleport's essence (0x170900), gained from its start as a
  player's is.
- The tech dash (0xC00, its alternate dodge, actor 0x7CB, rolled with
  0xC20): its minimum (0xC0C), most (0xC10) and seconds between two
  (0xC14), cast with its unit's t1ed (0x1DAD0, 0x1676D0, 0x167DD0). Its
  switch is off in every srac of its maps, so no actor of theirs dashes;
  one whose dash roll wins over its teleport's does not dive either.
- Strangle (0x200): the seconds since its last (0x204, actor 0x7D8),
  the chance (0x20C) and the seconds between checks (0x210, actor 0x7DC)
  (its check 0x199B0, action 16 0x198C0, cast 0x3D260): at its target,
  seen, at least 3 away, a little ahead of where it moves, with FASA's
  new line (communication 64, vocalization 216). Its unit holds the cast
  (unit 0x554 = 4, 0x167570) and makes it at its animation's next key
  frame or end (0x1793D0); no animation of its own is started. Summon is
  held the same way (0x554 = 5, 0x1681A0).
- Resurrection (0x600): the seconds since its last (0x604, actor 0x7D0),
  the chance (0x608), the search radius (0x60C) and how long a body has
  lain (0x610) (check 0x18DC0 once a second, body 0x18C30, cast 0x3D140):
  a friend's body, with its new line (communication 62, vocalization 214).
  FASA's search reads every actor's props (0x53830); ours, whose actors
  keep no props of their friends, looks for the dead bipeds of the
  caster's team.
- Summon (0xA00): the seconds since its last (0xA04, actor 0x80C), the
  chance (0xA08), the seconds between checks (0xA0C, actor 0x810) (check
  0x19CD0, cast 0x3D350): with its new line (71, vocalization 226).

FASA's maps leave most of this off: in The Artifact only the Ninja's
teleport block (dodge 0.9, move 0.5, 2.5 to 5 away, 2 s apart) and the
Shaman's (elfmage: dodge 0.9, 2 to 5 away, 5 s apart) are on; the
Shaman's Strangle numbers are there (2 s, 0.5, 2 s) but its switch is
off, and its Resurrection and Summon blocks are empty. OURS, not FASA's
(shadowrun_enemy_values, in our data, the maps untouched): the Shaman's
Strangle switched on with FASA's own numbers; its Summon on (20 s after
the last, a 0.25 chance, 30 s between checks: its elfmage m2ed has the
spell). Its Resurrection stays off: the m2ed's zombie switch (0x104) is
off in both builds' maps, so its cast raises only players' bodies
(0x1607F0, 0x17D950), never an actor's.

The Firewall: the 2005 build's Strangle (0x177E40) where the m2ed has its
wall (the Shaman's elfmage tag; the players' magic2 has none): ten pieces
of its scenery (0x380) around the target point, a center and its eight
neighbors a half (0x3A4) apart, each moved up to 0.2 (0x3A8) at random,
dropped to the ground within 1.5 (0x3B4); each lasts 90 ticks (0x394)
and every 2 ticks hurts the bipeds of other teams within 1 of it (0x3BC)
with the tag's damage (0x3C4) at a twentieth (1 / 0x3C0) (its list
0x352390, update 0x167090, hurt 0x166F80). The cast's cooldown is 0x390.

The unused enemies: missionlet's actor palette has the Ninja
(characters\marine\ninja katana) no squad uses; sp2's has the claws
marine (characters\marine\marine claws teleport) and an empty "office"
encounter. Placed by the sr_place_ninjas command (in front of the first
player, in the nearest enemy encounter), and by the setting
shadowrun.unused_enemies (OURS: two Ninjas in The Artifact's Hall3, at two
of its firing positions; two claws marines in sp2's office, the room the
warehouse_floor encounter's "ninja" squad stands in, as members of that
squad: the office encounter has no squad of its own; they wake when the
script wakes that encounter). Each comes once its encounter has actors of
its own, so with the script's ai_place, not before. The command's are woken at once.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/errors.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "objects/damage.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "game/game.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/actor_types.h"
#include "ai/actor_placement.h"
#include "ai/ai_communication.h"
#include "ai/ai_scenario_definitions.h"
#include "ai/encounters.h"
#include "ai/props.h"
#include "memory/data.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "shadowrun_mode.h"
#include "shadowrun_abilities.h"
#include "shadowrun_enemies.h"

#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	SHADOWRUN_ACTOR_VARIANT_TAG = 0x61637476,  /* 'actv' */
	SHADOWRUN_ACTOR_DATA_TAG = 0x73726163,     /* 'srac' */
	SHADOWRUN_DIALOGUE_TAG = 0x75646C67,       /* 'udlg' */
	/* the actv's srac reference's index (its reference at 0x34) */
	SHADOWRUN_ACTOR_VARIANT_DATA_INDEX = 0x40,

	SRAC_TELEPORT = 0x00, SRAC_TELEPORT_MINIMUM = 0x0C, SRAC_TELEPORT_MAXIMUM = 0x10, SRAC_TELEPORT_DELAY = 0x14,
	SRAC_TELEPORT_DODGE_CHANCE = 0x20, SRAC_TELEPORT_MOVE_CHANCE = 0x24,
	/* (the move's chance as its flee 0x145E0 and 0x14830, uncover 0x1A2B0
	and avoid 0x118B0 pick their paths; 0x24 is fight's, 0x13D90. Each is
	the first of three: the teleport's 0x7C0, then 0x7C1 and 0x7C2) */
	SRAC_TELEPORT_FLEE_CHANCE = 0x30, SRAC_TELEPORT_UNCOVER_CHANCE = 0x3C, SRAC_TELEPORT_AVOID_CHANCE = 0x48,
	SRAC_STRANGLE = 0x200, SRAC_STRANGLE_DELAY = 0x204, SRAC_STRANGLE_CHANCE = 0x20C, SRAC_STRANGLE_COOLDOWN = 0x210,
	SRAC_RESURRECT = 0x600, SRAC_RESURRECT_DELAY = 0x604, SRAC_RESURRECT_CHANCE = 0x608, SRAC_RESURRECT_RADIUS = 0x60C,
	SRAC_RESURRECT_DEAD = 0x610,
	SRAC_SUMMON = 0xA00, SRAC_SUMMON_DELAY = 0xA04, SRAC_SUMMON_CHANCE = 0xA08, SRAC_SUMMON_COOLDOWN = 0xA0C,
	SRAC_DASH = 0xC00, SRAC_DASH_MINIMUM = 0xC0C, SRAC_DASH_MAXIMUM = 0xC10, SRAC_DASH_DELAY = 0xC14,
	SRAC_DASH_DODGE_CHANCE = 0xC20,

	/* the m2ed's wall of fire (the 2005 build's, 0x380 on) */
	FIREWALL_SCENERY = 0x380, FIREWALL_COOLDOWN = 0x390, FIREWALL_LIFETIME = 0x394, FIREWALL_RANGE = 0x398,
	FIREWALL_HEIGHT = 0x39C, FIREWALL_SPACING = 0x3A4, FIREWALL_JITTER = 0x3A8, FIREWALL_DROP = 0x3B4,
	FIREWALL_COUNT = 0x3B8, FIREWALL_RADIUS = 0x3BC, FIREWALL_DAMAGE_DIVISOR = 0x3C0, FIREWALL_DAMAGE = 0x3C4,
	FIREWALL_PIECES = 10,

	/* the casts' slots (an ability's index + 1) */
	SHADOWRUN_SLOT_TELEPORT = 1,
	SHADOWRUN_SLOT_RESURRECTION = 4,
	SHADOWRUN_SLOT_STRANGLE = 5,
	SHADOWRUN_SLOT_SUMMON = 6,

	/* FASA's new vocalizations (its dialogue table 0x2241E8, past Halo's
	209: communication 62 resurrect, 64 strangle, 71 summon) */
	SHADOWRUN_VOCALIZATION_RESURRECT = 214,
	SHADOWRUN_VOCALIZATION_STRANGLE = 216,
	SHADOWRUN_VOCALIZATION_SUMMON = 226,

	/* its checks */
	SHADOWRUN_CHECK_RESURRECT = 1,
	SHADOWRUN_CHECK_STRANGLE = 2,
	SHADOWRUN_CHECK_SUMMON = 4,

	MAXIMUM_SHADOWRUN_ENEMIES = 64,
	MAXIMUM_SHADOWRUN_FIRE = 64,
	MAXIMUM_SHADOWRUN_BODIES = 64,
	/* the collision tests of its wall's pieces (front-facing surfaces,
	the structure, water) */
	SHADOWRUN_FIREWALL_COLLISION_FLAGS = 0x61,
};

/* ---------- globals */

/* OUR values where FASA's srac data leaves the Shaman's casting off (its
maps untouched; read through shadowrun_srac_real) */
static struct
{
	char const *srac;
	long offset;
	real value;
} const shadowrun_enemy_values[] =
{
	/* (Strangle: its switch; FASA's numbers are in the tag) */
	{ "characters\\marine\\elfmage", SRAC_STRANGLE, 1.0f },
	{ "characters\\marine\\elfmage", SRAC_SUMMON, 1.0f },
	{ "characters\\marine\\elfmage", SRAC_SUMMON_DELAY, 20.0f },
	{ "characters\\marine\\elfmage", SRAC_SUMMON_CHANCE, 0.25f },
	{ "characters\\marine\\elfmage", SRAC_SUMMON_COOLDOWN, 30.0f },
};

/* OUR places for the unused enemies (shadowrun.unused_enemies): the first
whose encounter and actor variant the open map has */
static struct
{
	char const *encounter;
	short squad_index;
	char const *variant;
	real_point3d spots[2];
	real facing;
} const shadowrun_unused_squads[] =
{
	/* The Artifact: Hall3's firing positions 0 and 3 */
	{ "Hall3", 0, "characters\\marine\\ninja katana", { { -37.9f, -20.3f, -15.5f }, { -36.7f, -21.4f, -15.5f } }, 1.57f },
	/* sp2: the office, where warehouse_floor's "ninja" squad stands */
	{ "warehouse_floor", 0, "characters\\marine\\marine claws teleport",
		{ { -1.28f, -22.91f, 4.0f }, { -4.35f, -23.12f, 4.0f } }, 3.14f },
};

/* the variants placed (sr_place_ninjas), the first the map has */
static char const *const shadowrun_unused_variants[] =
{
	"characters\\marine\\ninja katana",
	"characters\\marine\\marine claws teleport",
};

/* each casting actor's timers (its actor's 0x7BC on) */
static struct shadowrun_enemy
{
	long actor_index;
	long first_time;
	long teleport_time;          /* 0x7BC */
	boolean dodge_teleport;      /* 0x7C3 */
	boolean dodge_dash;          /* 0x7CB */
	long dash_time;              /* 0x7C4 */
	long dodge_danger_object;
	boolean move_teleport;       /* 0x7C0 */
	short firing_position;
	short move_action;
	long resurrect_time;         /* 0x7D0 */
	long resurrect_check_time;   /* 0x7D4 */
	long strangle_time;          /* 0x7D8 */
	long strangle_check_time;    /* 0x7DC */
	long summon_time;            /* 0x80C */
	long summon_check_time;      /* 0x810 */
} shadowrun_enemies[MAXIMUM_SHADOWRUN_ENEMIES];

/* the Firewall's burning pieces (its list at 0x352390) */
static struct
{
	long object_index;
	long end_time;
	long damage_index;
	real divisor;
	real radius;
	long owner_unit_index;
	short owner_team_index;
	boolean skip;
} shadowrun_fire[MAXIMUM_SHADOWRUN_FIRE];

static boolean shadowrun_unused_placed;

/* the bodies seen dead, and when (Resurrection's search) */
static struct
{
	long object_index;
	long time;
} shadowrun_bodies[MAXIMUM_SHADOWRUN_BODIES];

/* ---------- private code */

boolean actor_move_try_evasion_direction(long actor_index, real_vector2d *alignment_vector, real evade_distance,
	short *evade_direction, real ledge_avoidance_distance, boolean *is_ledge, void *collision_result);
void unit_speak(long unit_index, short play_type, struct unit_speech_item const *speech_item);
int config_boolean(char const *name);

/* the actor's srac tag and its name, NULL without one */
static byte const *shadowrun_srac(
	struct actor_datum *actor,
	char const **name)
{
	byte const *variant;
	long srac_index;

	if (actor->meta.variant_definition_index == NONE)
		return NULL;
	variant = (byte const *)tag_get(SHADOWRUN_ACTOR_VARIANT_TAG, actor->meta.variant_definition_index);
	srac_index = variant ? *(long const *)(variant + SHADOWRUN_ACTOR_VARIANT_DATA_INDEX) : NONE;
	if (srac_index == NONE)
		return NULL;
	if (name)
		*name = tag_get_name(srac_index);
	return (byte const *)tag_get(SHADOWRUN_ACTOR_DATA_TAG, srac_index);
}

/* a srac field: ours where shadowrun_enemy_values has one, else the
tag's (a switch, a byte, as 1 or 0) */
static real shadowrun_srac_real(
	byte const *srac,
	char const *name,
	long offset)
{
	long index;

	for (index = 0; index < (long)NUMBEROF(shadowrun_enemy_values); index++)
	{
		if (shadowrun_enemy_values[index].offset == offset && name &&
			!csstrcmp(shadowrun_enemy_values[index].srac, name))
		{
			return shadowrun_enemy_values[index].value;
		}
	}
	if ((offset & 0x1FF) == 0)
		return srac[offset] ? 1.0f : 0.0f;
	return *(real const *)(srac + offset);
}

/* the actor's timers, started when first asked for */
static struct shadowrun_enemy *shadowrun_enemy_get(
	long actor_index)
{
	long index;
	long free_index = NONE;
	long now = game_time_get();

	for (index = 0; index < MAXIMUM_SHADOWRUN_ENEMIES; index++)
	{
		if (shadowrun_enemies[index].actor_index == actor_index)
			return &shadowrun_enemies[index];
		if (free_index == NONE && (shadowrun_enemies[index].actor_index == NONE ||
			!actor_try_and_get(shadowrun_enemies[index].actor_index)))
		{
			free_index = index;
		}
	}
	if (free_index == NONE)
		return NULL;
	csmemset(&shadowrun_enemies[free_index], 0, sizeof(shadowrun_enemies[free_index]));
	shadowrun_enemies[free_index].actor_index = actor_index;
	shadowrun_enemies[free_index].first_time = now;
	shadowrun_enemies[free_index].teleport_time = now - 100000;
	shadowrun_enemies[free_index].resurrect_time = now;
	shadowrun_enemies[free_index].resurrect_check_time = now;
	shadowrun_enemies[free_index].strangle_time = now;
	shadowrun_enemies[free_index].strangle_check_time = now;
	shadowrun_enemies[free_index].summon_time = now;
	shadowrun_enemies[free_index].summon_check_time = now;
	shadowrun_enemies[free_index].dodge_danger_object = NONE;
	shadowrun_enemies[free_index].firing_position = NONE;
	shadowrun_enemies[free_index].move_action = NONE;
	return &shadowrun_enemies[free_index];
}

/* whether the seconds have passed since a time */
static boolean shadowrun_seconds_since(
	long time,
	real seconds)
{
	return seconds * (real)TICKS_PER_SECOND + (real)time <= (real)game_time_get();
}

static boolean shadowrun_chance(
	real chance)
{
	return real_random_range(0.0f, 1.0f) <= chance;
}

/* a line of the unit's dialogue past Halo's (FASA's new vocalizations: its
udlg's sound at 0x10 + 0x10 each), as its ai_communication_event plays them */
static void shadowrun_enemy_speak(
	long unit_index,
	short vocalization)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	byte const *dialogue;
	long sound_index;
	struct unit_speech_item speech_item;

	if (!unit || unit->unit.dialogue_index == NONE)
		return;
	dialogue = (byte const *)tag_get(SHADOWRUN_DIALOGUE_TAG, unit->unit.dialogue_index);
	sound_index = dialogue ? *(long const *)(dialogue + 0x10 + vocalization * 0x10 + 0xC) : NONE;
	if (sound_index == NONE)
		return;
	csmemset(&speech_item, 0, sizeof(speech_item));
	speech_item.priority = _unit_speech_shout;
	speech_item.vocalization_type = NONE;
	speech_item.sound_definition_index = sound_index;
	speech_item.pause_time = 24;
	ai_communication_packet_new(&speech_item.ai);
	/* (2: immediately, unit_dialogue.c's _unit_play_speech_immediate) */
	unit_speak(unit_index, 2, &speech_item);
	shadowrun_mode_log("enemies: unit %08lX says its line %d (%s)", (unsigned long)unit_index, vocalization,
		tag_get_name(sound_index));
}

/* the actor's target, a seen enemy (its 0xF2740 and the checks' tests:
enemy, line of sight clear), NULL without one */
static struct prop_datum *shadowrun_enemy_target(
	struct actor_datum *actor)
{
	struct prop_datum *prop = actor->target.target_prop_index != NONE ?
		prop_try_and_get(actor->target.target_prop_index) : NULL;

	if (!prop || !prop->enemy || prop->line_of_sight >= 1 || prop->dead || prop->unit_index == NONE ||
		!object_try_and_get(prop->unit_index))
	{
		return NULL;
	}
	return prop;
}

/* Teleport toward where its path ends, when it picked a new firing
position and its roll said so (its 0x13D90 and 0x2E040) */
static void shadowrun_enemy_move_teleport(
	long actor_index,
	struct actor_datum *actor,
	struct shadowrun_enemy *enemy,
	byte const *srac,
	char const *name)
{
	short position = actor->firing_positions.current_position_index;
	real_point3d const *body = &actor->input.position.body_position;
	real_point3d destination;
	real distance;

	short action = actor->state.action;

	if (action != _actor_action_fight)
		position = NONE;
	if (position != enemy->firing_position || action != enemy->move_action)
	{
		long chance = action == _actor_action_fight ? SRAC_TELEPORT_MOVE_CHANCE :
			action == _actor_action_flee ? SRAC_TELEPORT_FLEE_CHANCE :
			action == _actor_action_uncover ? SRAC_TELEPORT_UNCOVER_CHANCE :
			action == _actor_action_avoid ? SRAC_TELEPORT_AVOID_CHANCE : NONE;

		enemy->firing_position = position;
		enemy->move_action = action;
		enemy->move_teleport = chance != NONE && (position != NONE || action != _actor_action_fight) &&
			shadowrun_chance(shadowrun_srac_real(srac, name, chance));
	}

	if (!enemy->move_teleport || !actor->control.moving || !actor_path_has_path(actor_index) ||
		!shadowrun_seconds_since(enemy->teleport_time, shadowrun_srac_real(srac, name, SRAC_TELEPORT_DELAY)))
	{
		return;
	}
	destination = actor->control.path.path.endpoint.point;
	distance = square_root(distance_squared3d(body, &destination));
	if (distance <= shadowrun_srac_real(srac, name, SRAC_TELEPORT_MINIMUM) ||
		distance >= shadowrun_srac_real(srac, name, SRAC_TELEPORT_MAXIMUM))
	{
		return;
	}
	if (shadowrun_abilities_actor_cast(actor->meta.unit_index, SHADOWRUN_SLOT_TELEPORT, &destination))
	{
		enemy->teleport_time = game_time_get();
		enemy->move_teleport = FALSE;
		shadowrun_mode_log("enemies: actor %08lX teleports along its path (action %d), %.1f away, tick %ld",
			(unsigned long)actor_index, action, distance, game_time_get());
	}
}

/* Strangle (its 0x199B0, then 0x198C0 and 0x3D260): the Firewall at its
target, a half ahead of where it moves */
static boolean shadowrun_enemy_strangle(
	long actor_index,
	struct actor_datum *actor,
	struct shadowrun_enemy *enemy,
	byte const *srac,
	char const *name)
{
	struct prop_datum *target;
	real_point3d point;
	real_vector3d ahead;

	if (shadowrun_srac_real(srac, name, SRAC_STRANGLE) == 0.0f || actor->state.combat_status < 1 ||
		!shadowrun_seconds_since(enemy->strangle_time, shadowrun_srac_real(srac, name, SRAC_STRANGLE_DELAY)) ||
		!shadowrun_seconds_since(enemy->strangle_check_time, shadowrun_srac_real(srac, name, SRAC_STRANGLE_COOLDOWN)))
	{
		return FALSE;
	}
	target = shadowrun_enemy_target(actor);
	if (!target || !shadowrun_chance(shadowrun_srac_real(srac, name, SRAC_STRANGLE_CHANCE)) || target->distance < 3.0f)
		return FALSE;
	enemy->strangle_check_time = game_time_get();
	object_get_origin(target->unit_index, &point);
	ahead = target->velocity;
	ahead.k = 0.0f;
	if (normalize3d(&ahead) != 0.0f)
	{
		point.x += ahead.i * 0.5f;
		point.y += ahead.j * 0.5f;
	}
	if (!shadowrun_abilities_actor_cast(actor->meta.unit_index, SHADOWRUN_SLOT_STRANGLE, &point))
		return FALSE;
	enemy->strangle_time = game_time_get();
	shadowrun_enemy_speak(actor->meta.unit_index, SHADOWRUN_VOCALIZATION_STRANGLE);
	shadowrun_mode_log("enemies: actor %08lX casts Strangle at its target %.1f away", (unsigned long)actor_index,
		target->distance);
	return TRUE;
}

/* how long a body has lain, from when it was first asked about */
static long shadowrun_body_lain(
	long object_index)
{
	long index, free_index = 0, oldest = 0x7FFFFFFF;
	long now = game_time_get();

	for (index = 0; index < MAXIMUM_SHADOWRUN_BODIES; index++)
	{
		if (shadowrun_bodies[index].object_index == object_index)
			return now - shadowrun_bodies[index].time;
		if (shadowrun_bodies[index].time < oldest)
		{
			oldest = shadowrun_bodies[index].time;
			free_index = index;
		}
	}
	shadowrun_bodies[free_index].object_index = object_index;
	shadowrun_bodies[free_index].time = now;
	return 0;
}

/* Resurrection (its 0x18DC0 once a second, the body 0x18C30, the cast
0x3D140): the nearest friend's body that has lain long enough */
static boolean shadowrun_enemy_resurrect(
	long actor_index,
	struct actor_datum *actor,
	struct shadowrun_enemy *enemy,
	byte const *srac,
	char const *name)
{
	real radius = shadowrun_srac_real(srac, name, SRAC_RESURRECT_RADIUS);
	real dead_ticks = shadowrun_srac_real(srac, name, SRAC_RESURRECT_DEAD) * (real)TICKS_PER_SECOND;
	real nearest_distance = radius * radius;
	struct object_iterator iterator;
	struct object_datum *object;
	struct unit_datum *caster = unit_get(actor->meta.unit_index);
	long body_unit_index = NONE;
	real_point3d body;

	if (shadowrun_srac_real(srac, name, SRAC_RESURRECT) == 0.0f || actor->state.combat_status <= 2 ||
		!shadowrun_seconds_since(enemy->resurrect_time, shadowrun_srac_real(srac, name, SRAC_RESURRECT_DELAY)) ||
		!shadowrun_seconds_since(enemy->resurrect_check_time, 1.0f))
	{
		return FALSE;
	}
	enemy->resurrect_check_time = game_time_get();
	/* (FASA's search reads every actor's props, its 0x53830: friends' bodies
	they know of. Our actors keep no props of their friends, so OURS: the
	dead bipeds of the caster's team, how long each has lain counted here
	from when it was first seen dead) */
	object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		long lain;
		real distance;


		if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			object->object.owner_team_index != caster->object.owner_team_index ||
			shadowrun_abilities_creature_caster(iterator.index) != NONE)
		{
			continue;
		}
		distance = distance_squared3d(&object->object.position, &actor->input.position.body_position);
		if (distance > radius * radius)
			continue;
		lain = shadowrun_body_lain(iterator.index);
		if ((real)lain > dead_ticks && distance <= nearest_distance)
		{
			nearest_distance = distance;
			body_unit_index = iterator.index;
			body = object->object.position;
		}
	}
	if (body_unit_index == NONE || !shadowrun_chance(shadowrun_srac_real(srac, name, SRAC_RESURRECT_CHANCE)))
		return FALSE;
	if (!shadowrun_abilities_actor_cast(actor->meta.unit_index, SHADOWRUN_SLOT_RESURRECTION, &body))
		return FALSE;
	enemy->resurrect_time = game_time_get();
	shadowrun_enemy_speak(actor->meta.unit_index, SHADOWRUN_VOCALIZATION_RESURRECT);
	shadowrun_mode_log("enemies: actor %08lX casts Resurrection at a body %.1f away", (unsigned long)actor_index,
		square_root(nearest_distance));
	return TRUE;
}

/* Summon (its 0x19CD0, then 0x3D350): an elemental toward its target */
static boolean shadowrun_enemy_summon(
	long actor_index,
	struct actor_datum *actor,
	struct shadowrun_enemy *enemy,
	byte const *srac,
	char const *name)
{
	struct prop_datum *target;
	real_point3d point;

	if (shadowrun_srac_real(srac, name, SRAC_SUMMON) == 0.0f || actor->state.combat_status < 1 ||
		!shadowrun_seconds_since(enemy->summon_time, shadowrun_srac_real(srac, name, SRAC_SUMMON_DELAY)) ||
		!shadowrun_seconds_since(enemy->summon_check_time, shadowrun_srac_real(srac, name, SRAC_SUMMON_COOLDOWN)))
	{
		return FALSE;
	}
	target = shadowrun_enemy_target(actor);
	if (!target || target->distance < 2.0f || !shadowrun_chance(shadowrun_srac_real(srac, name, SRAC_SUMMON_CHANCE)))
		return FALSE;
	enemy->summon_check_time = game_time_get();
	/* (halfway to its target, where the summon looks for ground) */
	object_get_origin(target->unit_index, &point);
	point.x = (point.x + actor->input.position.body_position.x) * 0.5f;
	point.y = (point.y + actor->input.position.body_position.y) * 0.5f;
	point.z = (point.z + actor->input.position.body_position.z) * 0.5f;
	if (!shadowrun_abilities_actor_cast(actor->meta.unit_index, SHADOWRUN_SLOT_SUMMON, &point))
		return FALSE;
	enemy->summon_time = game_time_get();
	shadowrun_enemy_speak(actor->meta.unit_index, SHADOWRUN_VOCALIZATION_SUMMON);
	shadowrun_mode_log("enemies: actor %08lX casts Summon", (unsigned long)actor_index);
	return TRUE;
}

/* a Shadowrun actor's checks after its Halo choice (skipped while it
flees, as its own skip action 4, or while its last cast lasts) */
static void shadowrun_enemy_checks(
	long actor_index,
	unsigned long checks)
{
	struct actor_datum *actor;
	struct shadowrun_enemy *enemy;
	byte const *srac;
	char const *name = NULL;

	if (!shadowrun_mode_active())
		return;
	actor = actor_get(actor_index);
	if (actor->meta.unit_index == NONE || actor->meta.swarm)
		return;
	srac = shadowrun_srac(actor, &name);
	if (!srac)
		return;
	enemy = shadowrun_enemy_get(actor_index);
	if (!enemy || actor->state.action == _actor_action_flee || shadowrun_abilities_actor_busy(actor->meta.unit_index))
		return;
	if ((checks & SHADOWRUN_CHECK_RESURRECT) && shadowrun_enemy_resurrect(actor_index, actor, enemy, srac, name))
		return;
	if ((checks & SHADOWRUN_CHECK_STRANGLE) && shadowrun_enemy_strangle(actor_index, actor, enemy, srac, name))
		return;
	if ((checks & SHADOWRUN_CHECK_SUMMON))
		shadowrun_enemy_summon(actor_index, actor, enemy, srac, name);
}

/* a burning piece's hurt (its 0x166F80): bipeds of other teams, alive,
within its radius */
static void shadowrun_fire_burn(
	long fire)
{
	struct object_datum *piece = object_try_and_get(shadowrun_fire[fire].object_index);
	struct object_iterator iterator;
	struct object_datum *object;

	if (!piece || shadowrun_fire[fire].damage_index == NONE)
		return;
	object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		struct damage_data damage;
		real radius = shadowrun_fire[fire].radius + object->object.bounding_sphere_radius;

		if (object->object.owner_team_index == shadowrun_fire[fire].owner_team_index ||
			TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			distance_squared3d(&object->object.bounding_sphere_center, &piece->object.position) > radius * radius)
		{
			continue;
		}
		damage_data_new(&damage, shadowrun_fire[fire].damage_index);
		damage.owner_object_index = shadowrun_fire[fire].owner_unit_index;
		damage.owner_team_index = shadowrun_fire[fire].owner_team_index;
		damage.owner_player_index = NONE;
		damage.location = object->object.location;
		damage.origin = piece->object.position;
		damage.epicenter = piece->object.position;
		damage.scale = shadowrun_fire[fire].divisor > 0.0f ? 1.0f / shadowrun_fire[fire].divisor : 1.0f;
		object_cause_damage(&damage, iterator.index, NONE, NONE, NONE, NULL);
	}
}

/* the variant of the scenario's actor palette by its tag's name, NONE */
static long shadowrun_palette_variant(
	char const *name)
{
	struct scenario *scenario = global_scenario_get();
	long index;

	for (index = 0; scenario && index < scenario->ai_actor_palette.count; index++)
	{
		struct tag_reference *entry = TAG_BLOCK_GET_ELEMENT(&scenario->ai_actor_palette, index, struct tag_reference);

		if (entry->index != NONE && !csstrcmp(tag_get_name(entry->index), name))
			return entry->index;
	}
	return NONE;
}

/* the encounter's datum by its scenario index, NONE */
static long shadowrun_encounter_datum(
	long scenario_encounter_index)
{
	struct data_iterator iterator;

	data_iterator_new(&iterator, encounter_data);
	while (data_iterator_next(&iterator))
	{
		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) == scenario_encounter_index)
			return iterator.datum_index;
	}
	return NONE;
}

/* an actor of the variant placed in an encounter's squad at a point */
static long shadowrun_unused_place(
	long variant_index,
	long scenario_encounter_index,
	short squad_index,
	real_point3d const *point,
	real facing)
{
	struct actor_starting_location location;
	long encounter_index = shadowrun_encounter_datum(scenario_encounter_index);
	long actor_index;

	if (encounter_index == NONE)
		return NONE;
	csmemset(&location, 0, sizeof(location));
	location.position = *point;
	location.facing = facing;
	location.cluster_index = NONE;
	location.noncombat_sequence_id = NONE;
	location.default_state = NONE;
	location.initial_state = NONE;
	location.actor_variant_index = NONE;
	location.command_list_index = NONE;
	actor_index = actor_place(variant_index, encounter_index, squad_index, &location, FALSE, NONE);
	shadowrun_mode_log("enemies: %s placed at (%.2f %.2f %.2f), encounter %ld squad %d: actor %08lX",
		tag_get_name(variant_index), point->x, point->y, point->z, scenario_encounter_index, squad_index,
		(unsigned long)actor_index);
	return actor_index;
}

/* the setting's squad, once a map, two seconds in */
static void shadowrun_unused_squad_update(
	void)
{
	struct scenario *scenario = global_scenario_get();
	long squad;

	if (shadowrun_unused_placed || game_time_get() < 2 * TICKS_PER_SECOND || !scenario ||
		!shadowrun_mode_option_boolean("shadowrun.unused_enemies"))
	{
		return;
	}
	for (squad = 0; squad < (long)NUMBEROF(shadowrun_unused_squads); squad++)
	{
		long encounter = encounter_get_by_name(shadowrun_unused_squads[squad].encounter);
		long variant = shadowrun_palette_variant(shadowrun_unused_squads[squad].variant);
		struct encounter_definition *definition;
		long encounter_index;
		long spot;

		if (encounter == NONE || variant == NONE)
			continue;
		definition = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter, struct encounter_definition);
		if (shadowrun_unused_squads[squad].squad_index >= definition->squads.count)
			continue;
		/* (they come with the encounter's own: once its script has placed
		some, ai_place, and not before) */
		encounter_index = shadowrun_encounter_datum(encounter);
		if (encounter_index == NONE || encounter_get(encounter_index)->current_count < 1)
			return;
		shadowrun_unused_placed = TRUE;
		shadowrun_mode_log("enemies: %s has %d of its own, tick %ld: its unused squad joins", shadowrun_unused_squads[squad].encounter,
			encounter_get(encounter_index)->current_count, game_time_get());
		for (spot = 0; spot < 2; spot++)
		{
			shadowrun_unused_place(variant, encounter, shadowrun_unused_squads[squad].squad_index,
				&shadowrun_unused_squads[squad].spots[spot], shadowrun_unused_squads[squad].facing);
		}
		return;
	}
	shadowrun_unused_placed = TRUE;
}

/* ---------- public code */

void shadowrun_ninja_decide_action(long actor_index)
{
	void elite_decide_action(long actor_index);

	elite_decide_action(actor_index);
	shadowrun_enemy_checks(actor_index, SHADOWRUN_CHECK_RESURRECT);
}

void shadowrun_mook_decide_action(long actor_index)
{
	void grunt_decide_action(long actor_index);

	grunt_decide_action(actor_index);
	shadowrun_enemy_checks(actor_index, SHADOWRUN_CHECK_RESURRECT | SHADOWRUN_CHECK_STRANGLE | SHADOWRUN_CHECK_SUMMON);
}

void shadowrun_caster_decide_action(long actor_index)
{
	void marine_decide_action(long actor_index);

	marine_decide_action(actor_index);
	shadowrun_enemy_checks(actor_index, SHADOWRUN_CHECK_RESURRECT | SHADOWRUN_CHECK_STRANGLE | SHADOWRUN_CHECK_SUMMON);
}

void shadowrun_necro_decide_action(long actor_index)
{
	void marine_decide_action(long actor_index);

	marine_decide_action(actor_index);
	shadowrun_enemy_checks(actor_index, SHADOWRUN_CHECK_RESURRECT | SHADOWRUN_CHECK_SUMMON);
}

void shadowrun_enemies_decide_action(
	long actor_index)
{
	struct actor_datum *actor;
	struct shadowrun_enemy *enemy;
	byte const *srac;
	char const *name = NULL;

	if (!shadowrun_mode_active())
		return;
	actor = actor_get(actor_index);
	if (actor->meta.unit_index == NONE || actor->meta.swarm)
		return;
	srac = shadowrun_srac(actor, &name);
	if (!srac || shadowrun_srac_real(srac, name, SRAC_TELEPORT) == 0.0f)
		return;
	enemy = shadowrun_enemy_get(actor_index);
	shadowrun_abilities_actor_prepare(actor->meta.unit_index);
	if (!enemy || shadowrun_abilities_actor_busy(actor->meta.unit_index))
		return;
	shadowrun_enemy_move_teleport(actor_index, actor, enemy, srac, name);
}

/* the dodges rolled once a danger (its 0x34B20, where Halo rolls its dive):
none for a danger on it; both, unrolled, for one that is not an enemy's
grenade (as Halo dives from those always); else the teleport's (0x20) and
the tech dash's (0xC20) chances */
static struct shadowrun_enemy *shadowrun_enemy_dodges(
	long actor_index,
	byte const **srac_reference,
	char const **name_reference)
{
	struct actor_datum *actor;
	struct shadowrun_enemy *enemy;
	byte const *srac;
	char const *name = NULL;

	if (!shadowrun_mode_active())
		return NULL;
	actor = actor_get(actor_index);
	srac = actor->meta.unit_index != NONE ? shadowrun_srac(actor, &name) : NULL;
	if (!srac || shadowrun_srac_real(srac, name, SRAC_TELEPORT) == 0.0f)
		return NULL;
	enemy = shadowrun_enemy_get(actor_index);
	if (!enemy)
		return NULL;
	if (enemy->dodge_danger_object != actor->danger_zone.object_index)
	{
		enemy->dodge_danger_object = actor->danger_zone.object_index;
		if (actor->danger_zone.attached_to_us)
		{
			enemy->dodge_teleport = FALSE;
			enemy->dodge_dash = FALSE;
		}
		else if (actor->danger_zone.hostility != 0 || actor->danger_zone.danger_type != _actor_danger_zone_projectile)
		{
			enemy->dodge_teleport = shadowrun_srac_real(srac, name, SRAC_TELEPORT_DODGE_CHANCE) > 0.0f;
			enemy->dodge_dash = shadowrun_srac_real(srac, name, SRAC_DASH_DODGE_CHANCE) > 0.0f;
		}
		else
		{
			enemy->dodge_teleport = shadowrun_chance(shadowrun_srac_real(srac, name, SRAC_TELEPORT_DODGE_CHANCE));
			enemy->dodge_dash = shadowrun_chance(shadowrun_srac_real(srac, name, SRAC_DASH_DODGE_CHANCE));
		}
	}
	*srac_reference = srac;
	*name_reference = name;
	return enemy;
}

boolean shadowrun_enemies_teleport_dodges(
	long actor_index)
{
	byte const *srac;
	char const *name;
	struct shadowrun_enemy *enemy = shadowrun_enemy_dodges(actor_index, &srac, &name);

	return enemy && (enemy->dodge_teleport || enemy->dodge_dash);
}

real shadowrun_enemies_escape_distance(
	long actor_index,
	boolean *untested)
{
	byte const *srac;
	char const *name;
	struct shadowrun_enemy *enemy = shadowrun_enemy_dodges(actor_index, &srac, &name);

	/* (its 0x1C8F0: the teleport's least distance, the way not tested;
	else the dash's, tested as Halo's dive is) */
	*untested = FALSE;
	if (!enemy)
		return -1.0f;
	if (enemy->dodge_teleport)
	{
		*untested = TRUE;
		return shadowrun_srac_real(srac, name, SRAC_TELEPORT_MINIMUM);
	}
	if (enemy->dodge_dash)
		return shadowrun_srac_real(srac, name, SRAC_DASH_MINIMUM);
	return -1.0f;
}

boolean shadowrun_enemies_teleport_dodge(
	long actor_index,
	short escape_direction,
	real escape_distance,
	real_vector2d *alignment_vector,
	real ledge_avoidance_distance)
{
	struct actor_datum *actor = actor_get(actor_index);
	struct shadowrun_enemy *enemy = shadowrun_enemy_get(actor_index);
	char const *name = NULL;
	byte const *srac = shadowrun_srac(actor, &name);
	byte collision_result[0x1C];
	boolean is_ledge = FALSE;
	real_point3d destination;

	boolean dash = enemy && !enemy->dodge_teleport;

	/* (the teleport's, 0x1DC70; else the tech dash's, 0x1DAD0: its switch
	0xC00, off in every srac of its maps, so no actor of theirs dashes) */
	if (!enemy || !srac || actor->input.vehicle_index != NONE ||
		(!dash && (escape_distance > shadowrun_srac_real(srac, name, SRAC_TELEPORT_MAXIMUM) ||
			escape_distance < shadowrun_srac_real(srac, name, SRAC_TELEPORT_MINIMUM) ||
			!shadowrun_seconds_since(enemy->teleport_time, shadowrun_srac_real(srac, name, SRAC_TELEPORT_DELAY)))) ||
		(dash && (shadowrun_srac_real(srac, name, SRAC_DASH) == 0.0f ||
			escape_distance > shadowrun_srac_real(srac, name, SRAC_DASH_MAXIMUM) ||
			escape_distance < shadowrun_srac_real(srac, name, SRAC_DASH_MINIMUM) ||
			!shadowrun_seconds_since(enemy->dash_time, shadowrun_srac_real(srac, name, SRAC_DASH_DELAY)))) ||
		!actor_move_try_evasion_direction(actor_index, alignment_vector, escape_distance, &escape_direction,
			ledge_avoidance_distance, &is_ledge, collision_result))
	{
		return FALSE;
	}
	destination = actor->input.position.body_position;
	/* (left, right, then forward and back along it, as Halo's dive) */
	switch (escape_direction)
	{
	case 0: destination.x -= alignment_vector->j; destination.y += alignment_vector->i; break;
	case 1: destination.x += alignment_vector->j; destination.y -= alignment_vector->i; break;
	default: destination.x += alignment_vector->i; destination.y += alignment_vector->j; break;
	}
	if (dash)
	{
		if (!shadowrun_abilities_actor_dash(actor->meta.unit_index, &destination))
			return FALSE;
		enemy->dash_time = game_time_get();
	}
	else
	{
		if (!shadowrun_abilities_actor_cast(actor->meta.unit_index, SHADOWRUN_SLOT_TELEPORT, &destination))
			return FALSE;
		enemy->teleport_time = game_time_get();
	}
	ai_communication_event(_ai_communication_dive, actor->meta.unit_index, NONE, NONE, NONE, NONE, NULL);
	shadowrun_mode_log("enemies: actor %08lX %s out of danger (direction %d, %.1f away), tick %ld",
		(unsigned long)actor_index, dash ? "dashes" : "teleports", escape_direction, escape_distance, game_time_get());
	return TRUE;
}

boolean shadowrun_firewall_cast(
	long unit_index,
	byte const *magic,
	real_point3d const *target,
	long *cooldown)
{
	struct unit_datum *unit = unit_get(unit_index);
	long scenery_index = ((struct tag_reference const *)(magic + FIREWALL_SCENERY))->index;
	real spacing = *(real const *)(magic + FIREWALL_SPACING);
	real jitter = *(real const *)(magic + FIREWALL_JITTER);
	real drop = *(real const *)(magic + FIREWALL_DROP);
	real_point3d center;
	real_vector3d ahead, side;
	long piece, made = 0;

	if (scenery_index == NONE)
		return FALSE;
	*cooldown = *(long const *)(magic + FIREWALL_COOLDOWN);
	if (target)
	{
		center = *target;
	}
	else
	{
		/* (a player's: where its aim meets something in range) */
		real_point3d eye;
		real_vector3d reach;
		struct collision_result collision;
		real range = *(real const *)(magic + FIREWALL_RANGE);

		unit_get_camera_position(unit_index, &eye);
		reach.i = unit->unit.aiming_vector.i * range;
		reach.j = unit->unit.aiming_vector.j * range;
		reach.k = unit->unit.aiming_vector.k * range;
		if (!collision_test_vector(SHADOWRUN_FIREWALL_COLLISION_FLAGS, &eye, &reach, unit_index, &collision))
		{
			shadowrun_mode_log("firewall: unit %08lX aims at nothing in range", (unsigned long)unit_index);
			return TRUE;
		}
		center = collision.point;
	}
	center.z += *(real const *)(magic + FIREWALL_HEIGHT);
	ahead.i = center.x - unit->object.position.x;
	ahead.j = center.y - unit->object.position.y;
	ahead.k = 0.0f;
	if (normalize3d(&ahead) == 0.0f)
		ahead = unit->object.forward;
	side.i = ahead.j;
	side.j = -ahead.i;
	side.k = 0.0f;
	for (piece = 0; piece < FIREWALL_PIECES; piece++)
	{
		/* (its ten: the center twice, then its eight neighbors) */
		static signed char const grid[FIREWALL_PIECES][2] =
		{
			{ 0, 0 }, { 0, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, 0 }, { 1, -1 }, { -1, 1 }, { -1, 0 }, { -1, -1 },
		};
		real_point3d start;
		real_vector3d down;
		struct collision_result ground;
		struct object_placement_data placement;
		long object_index, fire;

		start.x = center.x + (ahead.i * grid[piece][0] + side.i * grid[piece][1]) * spacing +
			real_random_range(-jitter, jitter);
		start.y = center.y + (ahead.j * grid[piece][0] + side.j * grid[piece][1]) * spacing +
			real_random_range(-jitter, jitter);
		start.z = center.z;
		down.i = 0.0f;
		down.j = 0.0f;
		down.k = -drop;
		if (*(long const *)(magic + FIREWALL_COUNT) > 0 &&
			!collision_test_vector(SHADOWRUN_FIREWALL_COLLISION_FLAGS, &start, &down, unit_index, &ground))
		{
			continue;
		}
		object_placement_data_new(&placement, scenery_index, unit_index);
		placement.position = ground.point;
		placement.forward = ahead;
		placement.up = *global_up3d;
		object_index = object_new(&placement);
		if (object_index == NONE)
			continue;
		object_get(object_index)->object.owner_team_index = unit->object.owner_team_index;
		for (fire = 0; fire < MAXIMUM_SHADOWRUN_FIRE; fire++)
		{
			if (shadowrun_fire[fire].object_index == NONE || !object_try_and_get(shadowrun_fire[fire].object_index))
				break;
		}
		if (fire == MAXIMUM_SHADOWRUN_FIRE)
		{
			object_delete(object_index);
			continue;
		}
		shadowrun_fire[fire].object_index = object_index;
		shadowrun_fire[fire].end_time = game_time_get() + *(long const *)(magic + FIREWALL_LIFETIME);
		shadowrun_fire[fire].damage_index = ((struct tag_reference const *)(magic + FIREWALL_DAMAGE))->index;
		shadowrun_fire[fire].divisor = (real)*(long const *)(magic + FIREWALL_DAMAGE_DIVISOR);
		shadowrun_fire[fire].radius = *(real const *)(magic + FIREWALL_RADIUS);
		shadowrun_fire[fire].owner_unit_index = unit_index;
		shadowrun_fire[fire].owner_team_index = unit->object.owner_team_index;
		shadowrun_fire[fire].skip = FALSE;
		made++;
	}
	shadowrun_mode_log("firewall: cast by unit %08lX, %ld pieces at (%.2f %.2f %.2f), tick %ld", (unsigned long)unit_index, made,
		center.x, center.y, center.z, game_time_get());
	return TRUE;
}

long shadowrun_enemies_place_near_player(
	long count)
{
	struct scenario *scenario = global_scenario_get();
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct unit_datum *unit = player && player->unit_index != NONE ?
		(struct unit_datum *)object_try_and_get(player->unit_index) : NULL;
	long variant = NONE;
	long encounter, nearest = NONE, placed = 0, index;
	real nearest_distance = 0.0f;
	real_vector3d ahead, side;

	if (!shadowrun_mode_active() || !scenario || !unit)
		return 0;
	for (index = 0; index < (long)NUMBEROF(shadowrun_unused_variants) && variant == NONE; index++)
		variant = shadowrun_palette_variant(shadowrun_unused_variants[index]);
	if (variant == NONE)
	{
		shadowrun_mode_log("enemies: this map has no unused enemy to place");
		return 0;
	}
	/* (the nearest enemy encounter by its firing positions, with a squad) */
	for (encounter = 0; encounter < scenario->ai_encounters.count; encounter++)
	{
		struct encounter_definition *definition =
			TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter, struct encounter_definition);
		long position;

		if (definition->squads.count < 1 || definition->team_index == unit->object.owner_team_index)
			continue;
		for (position = 0; position < definition->firing_positions.count; position++)
		{
			struct firing_position_definition *firing = TAG_BLOCK_GET_ELEMENT(&definition->firing_positions, position,
				struct firing_position_definition);
			real distance = distance_squared3d(&firing->position, &unit->object.position);

			if (nearest == NONE || distance < nearest_distance)
			{
				nearest = encounter;
				nearest_distance = distance;
			}
		}
	}
	if (nearest == NONE)
		return 0;
	ahead = unit->unit.aiming_vector;
	ahead.k = 0.0f;
	if (normalize3d(&ahead) == 0.0f)
		ahead = *global_forward3d;
	side.i = -ahead.j;
	side.j = ahead.i;
	side.k = 0.0f;
	for (index = 0; index < count && index < 8; index++)
	{
		real_point3d point = unit->object.position;
		real across = ((real)index - (real)(count - 1) * 0.5f) * 1.5f;

		point.x += ahead.i * 5.0f + side.i * across;
		point.y += ahead.j * 5.0f + side.j * across;
		point.z += 0.3f;
		long actor_index = shadowrun_unused_place(variant, nearest, 0, &point, arctangent(-ahead.j, -ahead.i));

		/* (awake, though its encounter waits for its script: sp2's) */
		if (actor_index != NONE)
		{
			actor_braindead(actor_index, FALSE);
			placed++;
		}
	}
	return placed;
}

/* the 2004 build's campaign, sp2 on Longest, with pickups (port: FASA
placed none there, no weapon or item at all; a few of its own, placed as it
starts, by the encounters they come after: the start's room, the basement,
the warehouse floor and the roof) */
static struct
{
	unsigned long group_tag;
	char const *name;
	real x, y, z;
} const shadowrun_sp2_pickups[] =
{
	/* (the start, beside the containers) */
	{ 'weap', "weapons\\shotgun\\shotgun", 9.6f, -22.6f, -1.6f },
	{ 'eqip', "powerups\\shotgun ammo\\shotgun ammo", 9.6f, -23.4f, -1.6f },
	{ 'eqip', "powerups\\assault rifle ammo\\assault rifle ammo", 10.2f, -26.2f, -1.6f },
	{ 'eqip', "weapons\\frag grenade\\frag grenade", 10.8f, -26.4f, -1.6f },
	/* (the basement's first squad's place) */
	{ 'eqip', "powerups\\pistol ammo\\pistol ammo", 0.8f, -24.9f, -1.6f },
	{ 'eqip', "powerups\\assault rifle ammo\\assault rifle ammo", 1.0f, -23.4f, -1.6f },
	/* (the warehouse floor, upstairs) */
	{ 'weap', "weapons\\sniper rifle\\sniper rifle", -1.3f, -23.9f, 4.4f },
	{ 'eqip', "powerups\\sniper rifle ammo\\sniper rifle ammo", -1.8f, -24.4f, 4.4f },
	{ 'eqip', "weapons\\frag grenade\\frag grenade", -4.3f, -22.1f, 4.1f },
	/* (the roof, before the last squad) */
	{ 'weap', "weapons\\rocket launcher\\rocket launcher", -2.6f, -16.2f, 10.4f },
	{ 'eqip', "powerups\\rocket launcher ammo\\rocket launcher ammo", -3.2f, -16.6f, 10.4f },
};

static void shadowrun_sp2_pickups_place(
	void)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	short index;
	short placed = 0;

	if (!name || _stricmp(name, "levels\\test\\longest\\sp2") || game_engine_running())
		return;
	for (index = 0; index < (short)NUMBEROF(shadowrun_sp2_pickups); index++)
	{
		long definition_index = tag_loaded(shadowrun_sp2_pickups[index].group_tag, shadowrun_sp2_pickups[index].name);
		struct object_placement_data data;

		if (definition_index == NONE)
			continue;
		object_placement_data_new(&data, definition_index, NONE);
		data.position.x = shadowrun_sp2_pickups[index].x;
		data.position.y = shadowrun_sp2_pickups[index].y;
		data.position.z = shadowrun_sp2_pickups[index].z;
		if (object_new(&data) != NONE)
			placed++;
	}
	shadowrun_mode_log("campaign: sp2: %d of %d pickups placed", placed, (int)NUMBEROF(shadowrun_sp2_pickups));
}

void shadowrun_enemies_update(
	void)
{
	static long last_time = NONE;
	long fire;
	long now = game_time_get();

	/* (from the game engine's update and from each unit's: once a tick) */
	if (!shadowrun_mode_active() || now == last_time)
		return;
	last_time = now;
	/* (as the map starts, and again as it restarts) */
	if (now == 2)
		shadowrun_sp2_pickups_place();
	shadowrun_unused_squad_update();
	/* (its 0x167090: each piece hurts every other tick, and goes at its end) */
	for (fire = 0; fire < MAXIMUM_SHADOWRUN_FIRE; fire++)
	{
		if (shadowrun_fire[fire].object_index == NONE)
			continue;
		if (!object_try_and_get(shadowrun_fire[fire].object_index))
		{
			shadowrun_fire[fire].object_index = NONE;
			continue;
		}
		if (shadowrun_fire[fire].end_time < now)
		{
			object_delete(shadowrun_fire[fire].object_index);
			shadowrun_fire[fire].object_index = NONE;
			continue;
		}
		if (!shadowrun_fire[fire].skip)
			shadowrun_fire_burn(fire);
		shadowrun_fire[fire].skip = !shadowrun_fire[fire].skip;
	}
}

void shadowrun_enemies_reset(
	void)
{
	long index;

	for (index = 0; index < MAXIMUM_SHADOWRUN_ENEMIES; index++)
		shadowrun_enemies[index].actor_index = NONE;
	for (index = 0; index < MAXIMUM_SHADOWRUN_FIRE; index++)
		shadowrun_fire[index].object_index = NONE;
	for (index = 0; index < MAXIMUM_SHADOWRUN_BODIES; index++)
	{
		shadowrun_bodies[index].object_index = NONE;
		shadowrun_bodies[index].time = -0x7FFFFFFF;
	}
	shadowrun_unused_placed = FALSE;
}
