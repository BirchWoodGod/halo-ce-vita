/*
H3_SPEC_AI3.C

port: Halo 3's AI behaviour rules of the spec's round 3 (Milestone B batch),
from the written Halo 3 behaviour specs ("spec h3/<file> <rule>"; the spec
files are not in this repository), built in the clean-room animation + AI
builder round 2. On a Halo 3 campaign level only.

- berserk: a Brute rolls for berserk once, in the update its shield breaks,
  only when the damage has an owner - chance 0.40 with the owner within 3 wu,
  0.05 at 10 wu and farther, a line between; at most 1 / 2 / 3 / 4 berserking
  Brutes in a group on Easy .. Legendary; 10 s before it rolls again (spec
  h3/ai-brute.md B-20, B-14). A shield broken by an unowned blast never makes
  it berserk (h3_ai.c's own shield roll stands down while this is on);
- stuck: a grenade stuck to a Brute makes it berserk at once, every update
  (B-21);
- tackle: a berserk Brute's melee reach 2.6 wu (B-22);
- melee: a Brute starts its swing within 1.6 wu (B-23: the swing's own
  motion carries it in; the hit at the animation's key frame);
- pack: when a Grunt pack's Brute dies, every Grunt of it backs off slowly
  (~0.27 wu/s, away from its target) for 15 s, throws no grenade and does
  not flee (spec h3/ai-grunt.md G-13, G-15);
- kamikaze: one Grunt of a pack whose Brute died goes kamikaze with chance
  0.15 (drawn once a pack; at most 0 / 1 / 2 / 2 at once Easy .. Legendary),
  runs at its target and blows up as a plasma grenade within 1.6 wu of it
  or 200 updates after the leader's death (G-14, G-12);
- jackal: a Jackal's arm shield stops rounds arriving 6-60 deg off its
  facing: no damage, no reaction (spec h3/ai-jackal.md J-8);
- hunter: a Hunter's front (within 72 deg of its facing, INFERRED between the
  measured 45 and 99) and its back plates (hits 0.9 wu or more above its
  feet from behind) take no damage from rounds; its sides and back take them
  in full (spec h3/ai-hunter.md H-7);
- accuracy: an actor's aim error falls as it keeps one target - twice the
  variant's error on a new target, the variant's own after the difficulty's
  time (Normal 9 s, Heroic 6, Legendary 3); a new target starts it again
  (spec h3/ai-model.md AM-14, section 8; the error scale INFERRED from the
  2-4x hits per round);
- allies: Halo 3's allies follow the mission, not the player: h3_ai.c's
  follow-the-player ring stands down (spec h3/ai-allies.md AL-9).

HALO_H3_SPEC_AI3=0: none of it. HALO_H3_AI3_SKIP=a,b,..: those rules off;
HALO_H3_AI3_ON=a,b,..: rules OFF by default on (see A3_OFF_BY_DEFAULT).
HALO_H3_AI3_LOG=1: each event logged.
*/

#include "cseries.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "game/game.h"
#include "cache/cache_files.h"
#include "game/game_engine.h"
#include "memory/data.h"
#include "game/players.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "units/units.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/props.h"
#include "ai/actor_definitions.h"
#include "tag_files/tag_groups.h"
#include "physics/collisions.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "units/unit_definitions.h"
#include "models/model_animation_definitions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

/* (work notes, not the spec: the rules OFF by default until a test shows
them on one committed binary) */
#define A3_OFF_BY_DEFAULT "allies", "tackle", "hunter", "accuracy"

enum
{
	A3_UNITS = 2048,
	A3_ENCOUNTERS = 1024,
};

static struct
{
	short on;   /* -1 not asked */
	short log;
	char skip[160], also[160];
	long last_tick;
	void const *scenario;
	struct
	{
		long unit;
		long berserk_roll_tick;     /* (B-20: its last roll) */
		long leaderless_until;      /* (G-13) */
		long kamikaze_since;        /* (G-14) NONE none */
		long accuracy_target;       /* (AM-14) */
		long accuracy_since;
		real base_error, written_error;
	} u[A3_UNITS];
	struct
	{
		long leader_unit;           /* (a living Brute of a Grunt pack) */
		boolean drawn;
	} e[A3_ENCOUNTERS];
	long melee_hits;
	long berserks, rolls, blocked_jackal, blocked_hunter, packs, kamikazes, blasts;
} a3 = { .on = -1 };

H2_ALIGN boolean h3_ai3_on(char const *rule)
{
	if (a3.on < 0)
	{
		char const *v = getenv("HALO_H3_SPEC_AI3");

		a3.on = !(v && !atoi(v));
		a3.log = getenv("HALO_H3_AI3_LOG") && atoi(getenv("HALO_H3_AI3_LOG"));
		snprintf(a3.skip, sizeof(a3.skip), "%s", getenv("HALO_H3_AI3_SKIP") ? getenv("HALO_H3_AI3_SKIP") : "");
		snprintf(a3.also, sizeof(a3.also), "%s", getenv("HALO_H3_AI3_ON") ? getenv("HALO_H3_AI3_ON") : "");
	}
	if (!a3.on || !h3_level_direct_loaded() || game_engine_running())
		return FALSE;
	if (a3.skip[0] && strstr(a3.skip, rule))
		return FALSE;
	{
		static char const *const off[] = { A3_OFF_BY_DEFAULT };
		size_t k;

		for (k = 0; k < NUMBEROF(off); k++)
		{
			if (!strcmp(off[k], rule))
				return a3.also[0] && strstr(a3.also, rule) != NULL;
		}
	}
	return TRUE;
}

/* ---------- helpers */

static char const *a3_short_name(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name ? name : "-";
}

static boolean a3_is(struct object_datum const *object, char const *kind)
{
	return object && strstr(a3_short_name(object->definition_index), kind) != NULL;
}

static long a3_slot(long unit_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (A3_UNITS - 1);

	if (a3.u[slot].unit != unit_index)
	{
		memset(&a3.u[slot], 0, sizeof(a3.u[slot]));
		a3.u[slot].unit = unit_index;
		a3.u[slot].berserk_roll_tick = NONE;
		a3.u[slot].kamikaze_since = NONE;
		a3.u[slot].accuracy_target = NONE;
	}
	return slot;
}

/* a deterministic draw from the tick and the unit (not the game's random
seed: the engine's sequence stays the engine's; a revert draws again as the
first time) */
static real a3_roll(long tick, long index, int kind)
{
	unsigned long h = (unsigned long)tick * 2654435761UL ^ (unsigned long)index * 2246822519UL ^ (unsigned long)(kind + 7) * 3266489917UL;

	h ^= h >> 15;
	h *= 2246822519UL;
	h ^= h >> 13;
	return (real)((h >> 8) & 0xFFFF) / 65536.0f;
}

static struct object_datum *a3_living(long object_index)
{
	struct object_datum *object = object_index != NONE ? object_try_and_get(object_index) : NULL;

	return object && !TEST_FLAG(object->object.damage_flags, _object_dead_bit) ? object : NULL;
}

static real a3_distance(struct object_datum const *a, struct object_datum const *b)
{
	real dx = a->object.position.x - b->object.position.x, dy = a->object.position.y - b->object.position.y,
		dz = a->object.position.z - b->object.position.z;

	return sqrtf(dx * dx + dy * dy + dz * dz);
}

static short a3_difficulty(void)
{
	short d = game_difficulty_level_get();

	return (short)PIN(d, 0, 3);
}

/* the unit of the actor's target (NONE none) */
static long a3_target_unit(struct actor_datum const *actor)
{
	return actor->target.target_prop_index != NONE ? prop_get(actor->target.target_prop_index)->unit_index : NONE;
}

static long a3_berserking_in(short encounter)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	long count = 0;

	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (actor->meta.encounter_index == encounter && actor->emotions.berserk && a3_living(actor->meta.unit_index))
			count++;
	}
	return count;
}

static void a3_berserk(long unit_index, char const *why)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	struct actor_datum *actor = unit && unit->unit.actor_index != NONE ? actor_try_and_get(unit->unit.actor_index) : NULL;

	if (!actor || actor->emotions.berserk)
		return;
	actor_berserk(unit->unit.actor_index, TRUE);
	a3.berserks++;
	platform_log("h3 ai3 %ld: %s %lx goes berserk: %s", (long)game_time_get(), a3_short_name(unit->definition_index),
		(unsigned long)unit_index, why);
}

/* ---------- B-20: the owned shield break (units.c unit_damage_aftermath,
through h3_anim.c's hit note) */

H2_ALIGN void h3_ai3_unit_damaged(long unit_index, long owner_index, unsigned long being_damaged_flags, boolean area)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	struct object_datum *owner;
	struct actor_datum *actor;
	long slot, tick = (long)game_time_get();
	real distance, chance;
	static short const most[4] = { 1, 2, 3, 4 };

	(void)area;
	if (!unit || !TEST_FLAG(_object_mask_unit, unit->object.type) || !a3_is((struct object_datum *)unit, "brute") ||
		!h3_ai3_on("berserk") || !TEST_FLAG(being_damaged_flags, _object_being_damaged_shield_depleted_bit) ||
		unit->unit.actor_index == NONE || !(actor = actor_try_and_get(unit->unit.actor_index)) || actor->emotions.berserk)
	{
		return;
	}
	slot = a3_slot(unit_index);
	if (owner_index == NONE || owner_index == unit_index || !(owner = object_try_and_get(owner_index)))
	{
		if (a3.log)
			platform_log("h3 ai3 %ld: brute %lx shield broken by no owner: no berserk roll", tick, (unsigned long)unit_index);
		return;
	}
	if (a3.u[slot].berserk_roll_tick != NONE && tick - a3.u[slot].berserk_roll_tick < 10 * TICKS_PER_SECOND && tick >= a3.u[slot].berserk_roll_tick)
		return;
	a3.u[slot].berserk_roll_tick = tick;
	distance = a3_distance((struct object_datum *)unit, owner);
	chance = distance <= 3.0f ? 0.40f : distance >= 10.0f ? 0.05f : 0.40f + (0.05f - 0.40f) * (distance - 3.0f) / 7.0f;
	if (getenv("HALO_H3_AI3_BERSERK_CHANCE"))
		chance = (real)atof(getenv("HALO_H3_AI3_BERSERK_CHANCE"));
	a3.rolls++;
	if (a3_roll(tick, unit_index, 1) >= chance)
	{
		if (a3.log)
			platform_log("h3 ai3 %ld: brute %lx shield broken by %s at %.1f wu: no berserk (chance %.2f)", tick, (unsigned long)unit_index,
				a3_short_name(owner->definition_index), distance, chance);
		return;
	}
	if (actor->meta.encounter_index != NONE && a3_berserking_in(actor->meta.encounter_index) >= most[a3_difficulty()])
	{
		if (a3.log)
			platform_log("h3 ai3 %ld: brute %lx: its group has its most berserking", tick, (unsigned long)unit_index);
		return;
	}
	{
		char why[96];

		snprintf(why, sizeof(why), "its shield broken by %s at %.1f wu (chance %.2f)", a3_short_name(owner->definition_index), distance, chance);
		a3_berserk(unit_index, why);
	}
}

/* (h3_ai.c) its own shield-down roll stands down while B-20's is on */
H2_ALIGN boolean h3_ai3_owns_shield_berserk(void)
{
	return h3_ai3_on("berserk");
}

/* (h3_ai.c) its own per-follower kamikaze roll stands down while G-14's is on */
H2_ALIGN boolean h3_ai3_owns_kamikaze(void)
{
	return h3_ai3_on("kamikaze");
}

/* (h3_ai.c) its follow-the-player ring stands down while AL-9's is on */
H2_ALIGN boolean h3_ai3_allies_follow_mission(void)
{
	return h3_ai3_on("allies");
}

/* (h3_spec_ai.c) G-15: a Grunt does not flee when its leader dies */
H2_ALIGN boolean h3_ai3_grunts_never_flee(void)
{
	return h3_ai3_on("pack");
}

/* ---------- J-8, H-7: rounds stopped (damage.c object_cause_damage) */

H2_ALIGN boolean h3_ai3_damage_blocked(struct damage_data const *damage, long object_index)
{
	struct object_datum *object = object_try_and_get(object_index);
	real fx, fy, dx, dy, length, angle;
	boolean jackal, hunter;

	if (!object || TEST_FLAG(damage->flags, _damage_area_of_effect_bit) || !TEST_FLAG(_object_mask_unit, object->object.type) ||
		TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		return FALSE;
	}
	jackal = a3_is(object, "jackal") && strstr(a3_short_name(object->definition_index), "sniper") == NULL;
	hunter = a3_is(object, "hunter");
	if (!(jackal && h3_ai3_on("jackal")) && !(hunter && h3_ai3_on("hunter")))
		return FALSE;
	/* (the angle between the unit's facing and where the round came from:
	the reverse of its travel) */
	fx = object->object.forward.i;
	fy = object->object.forward.j;
	dx = -damage->direction.i;
	dy = -damage->direction.j;
	length = sqrtf(fx * fx + fy * fy) * sqrtf(dx * dx + dy * dy);
	if (length < 1e-4f)
		return FALSE;
	angle = acosf(PIN((fx * dx + fy * dy) / length, -1.0f, 1.0f)) * 57.29578f;
	if (jackal)
	{
		/* (its arm shield: 6-60 deg; the shield's middle lets centred rounds through) */
		if (angle < 6.0f || angle > 60.0f)
			return FALSE;
		a3.blocked_jackal++;
		if (a3.log)
			platform_log("h3 ai3 %ld: jackal %lx: a round %.0f deg off its facing stopped by the arm shield (%ld)", (long)game_time_get(),
				(unsigned long)object_index, angle, a3.blocked_jackal);
		return TRUE;
	}
	if (angle > 72.0f && !(angle > 108.0f && damage->epicenter.z - object->object.position.z >= 0.9f))
		return FALSE;
	a3.blocked_hunter++;
	if (a3.log)
		platform_log("h3 ai3 %ld: hunter %lx: a round %.0f deg off its facing (%.2f up) on its armour (%ld)", (long)game_time_get(),
			(unsigned long)object_index, angle, damage->epicenter.z - object->object.position.z, a3.blocked_hunter);
	return TRUE;
}

/* ---------- the actors' variants: B-22, B-23 */

static void a3_variants_update(void)
{
	extern unsigned long halo_map_generation;
	static unsigned long generation = ~0UL;
	struct tag_iterator tags;
	long tag_index;

	if (generation == halo_map_generation)
		return;
	generation = halo_map_generation;
	tag_iterator_new(&tags, 'actr');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);
		struct actor_definition *definition = (struct actor_definition *)tag_get('actr', tag_index);

		if (!name || strncmp(name, "h3\\ai\\brute", 11))
			continue;
		/* B-23: the swing starts within 1.6 wu (the engine starts it inside this range plus the swing animation's own
		reach - 1.3 started them at 1.70-1.75 wu, run ai-brutes-m1; 1.15 to start within 1.6) */
		if (h3_ai3_on("melee"))
			definition->berserk.melee_attack_range = 1.15f;
		if (a3.log)
			platform_log("h3 ai3: %s: melee attack range %.2f", name, definition->berserk.melee_attack_range);
	}
	tag_iterator_new(&tags, 'actv');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);
		struct actor_variant_definition *variant = (struct actor_variant_definition *)tag_get('actv', tag_index);

		if (!name || strncmp(name, "h3\\ai\\brute", 11))
			continue;
		/* B-22: the berserk tackle from 2.6 wu */
		if (h3_ai3_on("tackle"))
			variant->ranged_combat.berserk_melee_range = MAX(variant->ranged_combat.berserk_melee_range, 2.6f);
	}
}

/* ---------- each tick (h3_gameplay.c, after the actors' updates, before the objects') */

static void a3_stuck_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *host = a3_living(object->object.parent_object_index);

		if (host && TEST_FLAG(_object_mask_unit, host->object.type) && a3_is(host, "brute"))
			a3_berserk(object->object.parent_object_index, "a grenade stuck to it (B-21)");
	}
}

/* B-23: a Brute's swing starts within ~1.6 wu and the hit lands 17 updates
after the animation starts, by when the Brute has closed to 0.38-0.70 wu
(median 0.44) - its swing's own motion carries it in. Here the made
animation carries nothing (an AI biped on this engine's physics), so the
Brute is moved along the line to its target over those 17 updates, to 0.45
wu from it (STAND-IN for the disc's root motion: no step over 0.12 wu, none
beyond 2.0 wu or through level geometry). The hit itself is the engine's, at
the animation's key frame (logged with its frame). */
#define A3_MELEE_HIT 17
#define A3_MELEE_END 0.45f

/* the swing's damage: the unit's melee damage effect (or its weapon's for
non-players, as the engine's AI melee picks it), dealt to the target */
static void a3_melee_update(long tick)
{
	struct data_iterator iterator;
	struct actor_datum *actor;

	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)a3_living(actor->meta.unit_index);
		struct object_datum *target;
		short frame;
		real dx, dy, d, step;

		if (!unit || !a3_is((struct object_datum *)unit, "brute") || unit->object.parent_object_index != NONE ||
			(unit->unit.animation.state != _unit_state_melee_attack && unit->unit.animation.state != _unit_state_melee_airborne))
		{
			continue;
		}
		frame = unit->object.animation.state.frame_index;
		target = a3_living(a3_target_unit(actor));
		if (frame == 0 && a3.log)
		{
			struct animation_graph *graph = animation_graph_definition_get(unit->object.animation.animation_graph_index);
			struct animation const *animation = graph && unit->object.animation.state.index != NONE ?
				TAG_BLOCK_GET_ELEMENT(&graph->animations, unit->object.animation.state.index, struct animation) : NULL;

			platform_log("h3 ai3 %ld: brute %lx swings (%s, key frame %d of %d) at %.2f wu", tick, (unsigned long)actor->meta.unit_index,
				animation ? animation->name : "-", animation ? (int)animation->private_key_frame_index : -1, animation ? (int)animation->frame_count : -1,
				target ? a3_distance((struct object_datum *)unit, target) : -1.0f);
		}
		if (target && frame == A3_MELEE_HIT && a3.log)
		{
			/* (the hit stays the engine's, at the made animation's key frame: a blow dealt here from update 17 - the
			unit's melee damage on the target - took 0.46 of the shield and the whole body of a campaign Spartan in one
			swing (run ai-brutes-m3), far over the measured 34.9 points; not used. B-23's hit timing: open) */
			dx = target->object.position.x - unit->object.position.x;
			dy = target->object.position.y - unit->object.position.y;
			platform_log("h3 ai3 %ld: brute %lx swing's update %d: target at %.2f wu", tick, (unsigned long)actor->meta.unit_index, A3_MELEE_HIT,
				sqrtf(dx * dx + dy * dy));
		}
		if (!target || frame >= A3_MELEE_HIT)
			continue;
		dx = target->object.position.x - unit->object.position.x;
		dy = target->object.position.y - unit->object.position.y;
		d = sqrtf(dx * dx + dy * dy);
		if (d <= A3_MELEE_END || d > 2.0f)
			continue;
		step = MIN(0.12f, (d - A3_MELEE_END) / (real)(A3_MELEE_HIT - frame));
		{
			real_point3d to = unit->object.position;
			real_vector3d move;
			struct collision_result collision;

			move.i = dx / d * step;
			move.j = dy / d * step;
			move.k = 0.0f;
			if (collision_test_vector(_collision_test_environment_flags, &unit->object.bounding_sphere_center, &move, NONE, &collision))
				continue;
			to.x += move.i;
			to.y += move.j;
			object_set_position(actor->meta.unit_index, &to, NULL, NULL);
		}
	}
}

static long a3_plasma_explosion(void)
{
	static unsigned long generation = ~0UL;
	static long found = NONE;
	extern unsigned long halo_map_generation;

	if (generation != halo_map_generation)
	{
		struct tag_iterator tags;
		long tag_index;

		generation = halo_map_generation;
		found = NONE;
		tag_iterator_new(&tags, 'jpt!');
		while ((tag_index = tag_iterator_next(&tags)) != NONE && found == NONE)
		{
			char const *name = tag_get_name(tag_index);

			if (name && (strstr(name, "plasma_grenade") || strstr(name, "plasma grenade")) && strstr(name, "\\explosion"))
				found = tag_index;
		}
	}
	return found;
}

static void a3_kamikaze_blow(long unit_index, struct object_datum *unit, char const *why)
{
	long effect = a3_plasma_explosion();

	if (effect != NONE)
	{
		struct damage_data data;

		damage_data_new(&data, effect);
		data.origin = data.epicenter = unit->object.position;
		data.location = unit->object.location;
		data.direction.i = data.direction.j = 0.0f;
		data.direction.k = -1.0f;
		data.owner_object_index = unit_index;
		area_of_effect_cause_damage(&data, NONE);
	}
	a3.blasts++;
	platform_log("h3 ai3 %ld: kamikaze grunt %lx blows up (%s)%s", (long)game_time_get(), (unsigned long)unit_index, why,
		effect == NONE ? ": no plasma grenade explosion on this level" : "");
}

static void a3_packs_update(long tick)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	static long leader_now[A3_ENCOUNTERS];
	static boolean grunts_now[A3_ENCOUNTERS];
	static short const most_kamikaze[4] = { 0, 1, 2, 2 };
	long e;

	for (e = 0; e < A3_ENCOUNTERS; e++)
	{
		leader_now[e] = NONE;
		grunts_now[e] = FALSE;
	}
	/* (the packs now: a living Brute, living Grunts) */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = a3_living(actor->meta.unit_index);

		/* (the encounter's datum index: its absolute index) */
		e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
		if (!unit || e < 0 || e >= A3_ENCOUNTERS)
			continue;
		if (a3_is(unit, "brute") && leader_now[e] == NONE)
			leader_now[e] = actor->meta.unit_index;
		else if (a3_is(unit, "grunt"))
			grunts_now[e] = TRUE;
	}
	for (e = 0; e < A3_ENCOUNTERS; e++)
	{
		long kamikaze_unit = NONE;
		real best = 1e9f;
		long count = 0, kamikazing = 0;

		if (leader_now[e] != NONE || a3.e[e].leader_unit == NONE || !grunts_now[e])
		{
			if (leader_now[e] != NONE)
				a3.e[e].drawn = FALSE;
			a3.e[e].leader_unit = grunts_now[e] ? leader_now[e] : NONE;
			continue;
		}
		/* G-13: the pack's Brute died this update */
		a3.packs++;
		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct object_datum *unit = a3_living(actor->meta.unit_index);
			struct object_datum *target;
			long slot;

			if (!unit || actor->meta.encounter_index == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != e ||
				!a3_is(unit, "grunt"))
				continue;
			slot = a3_slot(actor->meta.unit_index);
			if (h3_ai3_on("pack"))
				a3.u[slot].leaderless_until = tick + 15 * TICKS_PER_SECOND;
			if (a3.u[slot].kamikaze_since != NONE)
				kamikazing++;
			count++;
			target = a3_living(a3_target_unit(actor));
			if (target && a3_distance(unit, target) < best)
			{
				best = a3_distance(unit, target);
				kamikaze_unit = actor->meta.unit_index;
			}
		}
		platform_log("h3 ai3 %ld: encounter %ld: its Brute %lx died: %ld Grunts back off (G-13)", tick, e, (unsigned long)a3.e[e].leader_unit,
			count);
		/* G-14: drawn once a pack (INFERRED from 2 of 18 packs and the disc's 0.15) */
		if (h3_ai3_on("kamikaze") && !a3.e[e].drawn && kamikaze_unit != NONE)
		{
			real chance = 0.15f;

			if (getenv("HALO_H3_AI3_KAMIKAZE_CHANCE"))
				chance = (real)atof(getenv("HALO_H3_AI3_KAMIKAZE_CHANCE"));
			a3.e[e].drawn = TRUE;
			if (a3_roll(tick, e, 2) < chance && kamikazing < most_kamikaze[a3_difficulty()])
			{
				long slot = a3_slot(kamikaze_unit);

				a3.u[slot].kamikaze_since = tick;
				a3.u[slot].leaderless_until = 0;
				a3.kamikazes++;
				a3_berserk(kamikaze_unit, "kamikaze: its pack's Brute died (G-14)");
			}
			else if (a3.log)
				platform_log("h3 ai3 %ld: encounter %ld: no kamikaze (chance %.2f)", tick, e, chance);
		}
		a3.e[e].leader_unit = NONE;
	}
	/* the leaderless and the kamikazes, each update */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)a3_living(actor->meta.unit_index);
		struct object_datum *target;
		long slot;

		if (!unit || !a3_is((struct object_datum *)unit, "grunt"))
			continue;
		slot = a3_slot(actor->meta.unit_index);
		target = a3_living(a3_target_unit(actor));
		if (a3.u[slot].kamikaze_since != NONE)
		{
			if (target && a3_distance((struct object_datum *)unit, target) <= 1.6f)
				a3_kamikaze_blow(actor->meta.unit_index, (struct object_datum *)unit, "within 1.6 wu of its target");
			else if (tick - a3.u[slot].kamikaze_since >= 200)
				a3_kamikaze_blow(actor->meta.unit_index, (struct object_datum *)unit, "200 updates after its leader's death");
			else
				continue;
			a3.u[slot].kamikaze_since = NONE;
			continue;
		}
		if (a3.u[slot].leaderless_until <= tick || tick < a3.u[slot].leaderless_until - 15 * TICKS_PER_SECOND)
			continue;
		/* (no grenade: the check never comes) */
		actor->control.grenade_last_check_time = tick;
		/* (backing off: away from its target at ~0.27 wu/s - a throttle of 0.52 here (0.22 gave 0.16 wu/s, run
		ai-pack-p4; 0.37 gave 0.19-0.21, run c1-pack; INFERRED, tuned to the measured speed) */
		if (target)
		{
			real dx = unit->object.position.x - target->object.position.x, dy = unit->object.position.y - target->object.position.y;
			real d = sqrtf(dx * dx + dy * dy);

			if (d > 0.01f)
			{
				unit->unit.throttle.i = dx / d * 0.52f;
				unit->unit.throttle.j = dy / d * 0.52f;
				unit->unit.throttle.k = 0.0f;
			}
		}
	}
}

static void a3_accuracy_update(long tick)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	static float const settle_seconds[4] = { 9.0f, 9.0f, 6.0f, 3.0f };

	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long slot, target;
		real t;

		if (!a3_living(actor->meta.unit_index))
			continue;
		slot = a3_slot(actor->meta.unit_index);
		target = a3_target_unit(actor);
		if (target != a3.u[slot].accuracy_target)
		{
			a3.u[slot].accuracy_target = target;
			a3.u[slot].accuracy_since = tick;
		}
		/* (a burst begun since: the engine wrote its own error) */
		if (actor->control.burst_error != a3.u[slot].written_error)
			a3.u[slot].base_error = actor->control.burst_error;
		t = PIN((real)(tick - a3.u[slot].accuracy_since) / (settle_seconds[a3_difficulty()] * TICKS_PER_SECOND), 0.0f, 1.0f);
		actor->control.burst_error = a3.u[slot].base_error * (2.0f - t);
		a3.u[slot].written_error = actor->control.burst_error;
	}
}

H2_ALIGN void h3_ai3_update(void)
{
	long tick = (long)game_time_get();

	if (!h3_ai3_on("any"))
		return;
	/* (a revert or another level: everything forgotten) */
	if (tick < a3.last_tick || a3.scenario != (void const *)global_scenario_get())
	{
		memset(a3.u, 0, sizeof(a3.u));
		memset(a3.e, 0, sizeof(a3.e));
		{
			long e;

			for (e = 0; e < A3_ENCOUNTERS; e++)
				a3.e[e].leader_unit = NONE;
		}
		a3.scenario = global_scenario_get();
	}
	a3.last_tick = tick;
	a3_variants_update();
	if (h3_ai3_on("stuck"))
		a3_stuck_update();
	if (h3_ai3_on("pack") || h3_ai3_on("kamikaze"))
		a3_packs_update(tick);
	if (h3_ai3_on("accuracy"))
		a3_accuracy_update(tick);
	if (h3_ai3_on("melee"))
		a3_melee_update(tick);
	if (a3.log && tick % 900 == 0)
		platform_log("h3 ai3 %ld: melee hits %ld, berserks %ld (owned rolls %ld), jackal blocks %ld, hunter blocks %ld, packs leaderless %ld, kamikazes %ld, blasts %ld",
			tick, a3.melee_hits, a3.berserks, a3.rolls, a3.blocked_jackal, a3.blocked_hunter, a3.packs, a3.kamikazes, a3.blasts);
}

#else

boolean h3_ai3_on(char const *rule) { (void)rule; return FALSE; }
void h3_ai3_unit_damaged(long unit_index, long owner_index, unsigned long being_damaged_flags, boolean area)
{ (void)unit_index; (void)owner_index; (void)being_damaged_flags; (void)area; }
boolean h3_ai3_owns_shield_berserk(void) { return FALSE; }
boolean h3_ai3_owns_kamikaze(void) { return FALSE; }
boolean h3_ai3_allies_follow_mission(void) { return FALSE; }
boolean h3_ai3_grunts_never_flee(void) { return FALSE; }
struct damage_data;
boolean h3_ai3_damage_blocked(struct damage_data const *damage, long object_index) { (void)damage; (void)object_index; return FALSE; }
void h3_ai3_update(void) {}

#endif
