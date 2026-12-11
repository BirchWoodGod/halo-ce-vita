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
  (B-21) - an enemy's grenade, not its own in its hand (round 3);
- tackle: a berserk Brute's melee reach 2.6 wu (B-22);
- melee: a Brute starts its swing within 1.6 wu (B-23: the swing's own
  motion carries it in; the hit at the animation's key frame);
- pack: when a Grunt pack's Brute dies, every Grunt of it backs off slowly
  (~0.27 wu/s, away from its target) for 15 s, throws no grenade and does
  not flee (spec h3/ai-grunt.md G-13, G-15);
- kamikaze: one Grunt of a pack whose Brute died goes kamikaze with chance
  0.15 (drawn once a pack; at most 0 / 1 / 2 / 2 at once Easy .. Legendary),
  runs at its target (round 3: at the flee run's 1.75 wu/s after 39 updates,
  steering round cover) and blows up as a plasma grenade (its detonation
  effect) within 1.6 wu of it or 200 updates after the leader's death
  (G-14, G-12);
- jackal: a Jackal turns to its target; its arm shield stops rounds arriving
  6-60 deg off its facing, 5 of 34 within 5 deg, 2 of 11 at 61-120: no
  damage, no reaction (spec h3/ai-jackal.md J-8; round 3);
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
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "units/units.h"
#include "units/bipeds.h"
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
#include "game/game_allegiance.h"
#include "items/projectiles.h"
#include "items/projectile_definitions.h"
#include "effects/effects.h"
#include "effects/effect_definitions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

/* (work notes, not the spec: the rules OFF by default until a test shows
them on one committed binary) */
/* (animation round 3, the Fable anim2 audit: stuck (H-2) and kamikaze (M-1)
fixed and shown - back ON; jackal (H-3) fixed, its centred rounds shown (30
of 37 reach the body, J-8 29 of 34), but the "about half of front rounds"
over a Jackal still turning to its shooter is not shown, and the turn to
the target changes how Jackals fight: OFF until it is) */
#define A3_OFF_BY_DEFAULT "allies", "tackle", "hunter", "accuracy", "jackal"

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
		int detour_side;            /* (G-14: the side it last went round cover, 0 none) */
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

/* (damage.c's categories: the rounds a shield or armour plate stops -
bullet, sniper, mounted weapon, plasma, needle, shotgun; not falling,
grenade, explosive, melee, flame, vehicle) */
static boolean a3_is_round(struct damage_data const *damage)
{
	struct damage_effect_definition const *definition = damage->definition_index != NONE ?
		(struct damage_effect_definition const *)tag_get('jpt!', damage->definition_index) : NULL;
	short category = definition ? definition->damage.category : -1;

	return category == 2 || category == 5 || category == 8 || category == 10 || category == 11 || category == 12;
}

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
	if (jackal)
	{
		/* (animation round 3, the Fable anim2 audit's H-3: J-8 measures
		against a Jackal that turns to face its shooter - 29 of 34 rounds
		arrived within 5 deg; this engine's Jackals fought with the body 8-53
		deg off, and every front round was stopped. Now the Jackal is turned
		to its target (a3_jackal_update) and the angle is read, as J-8 says,
		against its facing; rounds only - no melee, vehicle or blast) */
		if (!a3_is_round(damage))
			return FALSE;
	}
	dx = -damage->direction.i;
	dy = -damage->direction.j;
	length = sqrtf(fx * fx + fy * fy) * sqrtf(dx * dx + dy * dy);
	if (length < 1e-4f)
		return FALSE;
	angle = acosf(PIN((fx * dx + fy * dy) / length, -1.0f, 1.0f)) * 57.29578f;
	if (jackal)
	{
		/* J-8: within 5 deg 5 of 34 stopped (the shield's middle lets most
		centred rounds through), 6-60 deg every one, 61-120 2 of 11, from
		behind none. The two partial shares drawn per round (a3_roll on the
		tick, the unit and the round's direction) */
		real draw = a3_roll((long)game_time_get(), object_index ^ (long)(damage->direction.i * 4096.0f), 3);
		boolean stopped = angle < 6.0f ? draw < 5.0f / 34.0f : angle <= 60.0f ? TRUE : angle <= 120.0f ? draw < 2.0f / 11.0f : FALSE;

		if (a3.log)
			platform_log("h3 ai3 %ld: jackal %lx: a round %.0f deg off its facing %s", (long)game_time_get(),
				(unsigned long)object_index, angle, stopped ? "stopped by the arm shield" : "reaches the body");
		if (!stopped)
			return FALSE;
		a3.blocked_jackal++;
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

/* B-21: a grenade stuck to a Brute. (animation round 3, the Fable anim2
audit's H-2: a grenade being thrown is made attached to the thrower's hand -
units.c's throw - so "a projectile whose parent is a Brute" was every Brute's
own grenade: every Brute that threw went berserk.) Stuck = a grenade
projectile attached to the Brute that is not the one in its hand, thrown by
someone else of an enemy team (its owner object not the Brute) */
static void a3_stuck_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long host_index = object->object.parent_object_index;
		struct unit_datum *host = (struct unit_datum *)a3_living(host_index);
		char why[96];

		if (!host || !TEST_FLAG(_object_mask_unit, host->object.type) || !a3_is((struct object_datum *)host, "brute") ||
			!strstr(a3_short_name(object->definition_index), "grenade") || iterator.index == host->unit.grenade_object_index ||
			object->object.owner_object_index == host_index ||
			!game_team_is_enemy(host->object.owner_team_index, object->object.owner_team_index))
		{
			continue;
		}
		snprintf(why, sizeof(why), "%s stuck to it, thrown by %lx (B-21)", a3_short_name(object->definition_index),
			(unsigned long)object->object.owner_object_index);
		a3_berserk(host_index, why);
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
		/* (a target on a ledge above or below is not closed on: the Fable anim2 audit's L-1) */
		if (d <= A3_MELEE_END || d > 2.0f || fabsf(target->object.position.z - unit->object.position.z) > 0.6f)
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

/* the plasma grenade: its projectile (for the explosion's effect) and its
explosion damage, found once a level */
static struct
{
	unsigned long generation;
	long projectile, damage;
} a3_plasma = { ~0UL, NONE, NONE };

static void a3_plasma_find(void)
{
	extern unsigned long halo_map_generation;
	struct tag_iterator tags;
	long tag_index;

	if (a3_plasma.generation == halo_map_generation)
		return;
	a3_plasma.generation = halo_map_generation;
	a3_plasma.projectile = a3_plasma.damage = NONE;
	tag_iterator_new(&tags, 'jpt!');
	while ((tag_index = tag_iterator_next(&tags)) != NONE && a3_plasma.damage == NONE)
	{
		char const *name = tag_get_name(tag_index);

		if (name && (strstr(name, "plasma_grenade") || strstr(name, "plasma grenade")) && strstr(name, "\\explosion"))
			a3_plasma.damage = tag_index;
	}
	tag_iterator_new(&tags, 'proj');
	while ((tag_index = tag_iterator_next(&tags)) != NONE && a3_plasma.projectile == NONE)
	{
		char const *name = tag_get_name(tag_index);

		if (name && (strstr(name, "plasma_grenade") || strstr(name, "plasma grenade")))
			a3_plasma.projectile = tag_index;
	}
}

/* does the effect deal damage itself (a 'jpt!' part)? */
static boolean a3_effect_damages(long effect_index)
{
	struct effect_definition *effect = effect_index != NONE ? (struct effect_definition *)tag_get('effe', effect_index) : NULL;
	long e, p;

	for (e = 0; effect && e < effect->events.count; e++)
	{
		struct effect_event_definition *event = TAG_BLOCK_GET_ELEMENT(&effect->events, e, struct effect_event_definition);

		for (p = 0; p < event->parts.count; p++)
		{
			if (TAG_BLOCK_GET_ELEMENT(&event->parts, p, struct effect_part_definition)->reference.group_tag == 'jpt!')
				return TRUE;
		}
	}
	return FALSE;
}

/* G-14: the kamikaze blows up as a plasma grenade: the grenade's own
detonation effect (the picture and sound; its damage when the effect carries
it), else the explosion's damage dealt here (the audit's M-1: no effect was
played) */
static void a3_kamikaze_blow(long unit_index, struct object_datum *unit, char const *why)
{
	long effect;
	boolean effect_damages;
	char const *marker_names[2] = { "", "gravity" };
	real_point3d points[2];
	real_vector3d forwards[2];

	a3_plasma_find();
	effect = a3_plasma.projectile != NONE ? projectile_definition_get(a3_plasma.projectile)->projectile.effect.index : NONE;
	effect_damages = a3_effect_damages(effect);
	points[0] = points[1] = unit->object.bounding_sphere_center;
	forwards[0] = forwards[1] = *global_up3d;
	forwards[1].k = -1.0f;
	if (effect != NONE)
		effect_new_unattached_from_markers(effect, unit_index, NULL, 2, marker_names, points, forwards, 0.0f, 0.0f, NULL, NULL, TRUE);
	if (!effect_damages && a3_plasma.damage != NONE)
	{
		struct damage_data data;

		damage_data_new(&data, a3_plasma.damage);
		data.origin = data.epicenter = unit->object.bounding_sphere_center;
		data.location = unit->object.location;
		data.direction.i = data.direction.j = 0.0f;
		data.direction.k = -1.0f;
		data.owner_object_index = unit_index;
		area_of_effect_cause_damage(&data, NONE);
	}
	a3.blasts++;
	platform_log("h3 ai3 %ld: kamikaze grunt %lx blows up (%s): effect %s, damage %s", (long)game_time_get(), (unsigned long)unit_index, why,
		effect != NONE ? tag_get_name(effect) : "none", effect_damages ? "the effect's" : a3_plasma.damage != NONE ? tag_get_name(a3_plasma.damage) : "none");
}

/* (each update) a Grunt's own move speed while it backs off or runs at its
target (h3_anim.c h3_anim_ai_move_speeds): G-13's ~0.27 wu/s, G-14's run
(the flee stance's run, AN-16c 1.75); FALSE none */
static struct
{
	long unit[A3_UNITS];
	long tick[A3_UNITS];
	real speed[A3_UNITS];
} a3_moves;

H2_ALIGN boolean h3_ai3_move_speed(long unit_index, real *speed)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (A3_UNITS - 1);
	long tick = (long)game_time_get();

	if (a3_moves.unit[slot] != unit_index || a3_moves.tick[slot] != tick || !h3_level_direct_loaded())
		return FALSE;
	*speed = a3_moves.speed[slot];
	return TRUE;
}

/* the unit moved along the world direction (dx, dy) at speed this update:
its throttle is its own (forward, left: bipeds.c reads it against the
unit's facing - the audit's M-2: a world vector here sent the Grunts 21-69
deg off), full, and the speed set through h3_ai3_move_speed */
static void a3_move(long unit_index, struct unit_datum *unit, real dx, real dy, real speed, long tick)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (A3_UNITS - 1);
	real fx = unit->object.forward.i, fy = unit->object.forward.j;
	real fl = sqrtf(fx * fx + fy * fy), d = sqrtf(dx * dx + dy * dy);

	if (fl < 1e-4f || d < 1e-4f)
		return;
	fx /= fl;
	fy /= fl;
	dx /= d;
	dy /= d;
	unit->unit.throttle.i = dx * fx + dy * fy;
	unit->unit.throttle.j = dy * fx - dx * fy;
	unit->unit.throttle.k = 0.0f;
	a3_moves.unit[slot] = unit_index;
	a3_moves.tick[slot] = tick;
	a3_moves.speed[slot] = speed;
}

/* G-14's timing: the kamikaze plays go_kamikaze (39 updates) where it
stands, then runs at its target; it blows up within 1.6 wu of it, or 200
updates after the leader's death */
#define A3_KAMIKAZE_START 39
#define A3_KAMIKAZE_RUN 1.75f
#define A3_BACK_OFF 0.27f

static void a3_packs_update(long tick)
{
	extern boolean cinematic_in_progress(void);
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
		struct object_datum *was = a3.e[e].leader_unit != NONE ? object_try_and_get(a3.e[e].leader_unit) : NULL;

		/* (the audit's M-2: the pack's Brute "died" only when the Brute
		remembered has its dead bit - not when it left the encounter or a
		script erased it) */
		if (leader_now[e] != NONE || a3.e[e].leader_unit == NONE || !grunts_now[e] ||
			!(was && TEST_FLAG(_object_mask_unit, was->object.type) && TEST_FLAG(was->object.damage_flags, _object_dead_bit)))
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
		/* G-14: drawn once a pack (INFERRED from 2 of 18 packs and the disc's 0.15); no draw where the difficulty allows none */
		if (h3_ai3_on("kamikaze") && !a3.e[e].drawn && kamikaze_unit != NONE && kamikazing < most_kamikaze[a3_difficulty()])
		{
			real chance = 0.15f;

			if (getenv("HALO_H3_AI3_KAMIKAZE_CHANCE"))
				chance = (real)atof(getenv("HALO_H3_AI3_KAMIKAZE_CHANCE"));
			a3.e[e].drawn = TRUE;
			if (a3_roll(tick, e, 2) < chance)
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
	/* the leaderless and the kamikazes, each update (not in a cinematic or under a script's command list) */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)a3_living(actor->meta.unit_index);
		struct object_datum *target;
		long slot;
		boolean scripted;

		if (!unit || !a3_is((struct object_datum *)unit, "grunt"))
			continue;
		slot = a3_slot(actor->meta.unit_index);
		target = a3_living(a3_target_unit(actor));
		scripted = cinematic_in_progress() || actor->state.command_list_index != NONE || unit->object.parent_object_index != NONE;
		if (a3.u[slot].kamikaze_since != NONE)
		{
			long since = tick - a3.u[slot].kamikaze_since;

			if (target && a3_distance((struct object_datum *)unit, target) <= 1.6f)
				a3_kamikaze_blow(actor->meta.unit_index, (struct object_datum *)unit, "within 1.6 wu of its target");
			else if (since >= 200)
				a3_kamikaze_blow(actor->meta.unit_index, (struct object_datum *)unit, "200 updates after its leader's death");
			else
			{
				/* (the run: turned to its target, full throttle at the flee
				run's speed - the engine's berserk Grunt stood where it was,
				move_front at speed 0, c2-pack-k) */
				if (target && since >= A3_KAMIKAZE_START && !scripted)
				{
					real dx = target->object.position.x - unit->object.position.x, dy = target->object.position.y - unit->object.position.y;
					real d = sqrtf(dx * dx + dy * dy);

					if (d > 0.01f)
					{
						/* (straight at it; where cover stands in the way - a line 1.5 wu out from its chest meets the
						level or a scenery/instance object - the nearest way round of 30, 60, 90 deg, on the side it
						took last: a local steer, no path search - a STAND-IN for the engine's own path to the
						target, which its berserk charge never took (it stood where it was, c2-pack-k)) */
						real rx = dx / d, ry = dy / d;
						static real const offsets[] = { 0.0f, 30.0f, 60.0f, 90.0f, 120.0f };
						int k, side;
						long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
							FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
							FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit);
						boolean found = FALSE;

						for (k = 0; k < (int)NUMBEROF(offsets) && !found; k++)
						{
							for (side = 0; side < (k ? 2 : 1) && !found; side++)
							{
								real sign = (real)(a3.u[slot].detour_side ? a3.u[slot].detour_side : 1) * (side ? -1.0f : 1.0f);
								real angle = offsets[k] * 0.017453292f * sign;
								real ox = rx * cosf(angle) - ry * sinf(angle), oy = rx * sinf(angle) + ry * cosf(angle);
								real reach = MIN(1.5f, d);
								real_vector3d ray;
								struct collision_result collision;

								ray.i = ox * reach;
								ray.j = oy * reach;
								ray.k = 0.0f;
								if (!collision_test_vector(flags, &unit->object.bounding_sphere_center, &ray, actor->meta.unit_index, &collision))
								{
									found = TRUE;
									if (k)
									{
										if (a3.log && a3.u[slot].detour_side != (int)sign)
											platform_log("h3 ai3 %ld: kamikaze grunt %lx: cover ahead %.2f wu from its target, round it %.0f deg to the %s", tick,
												(unsigned long)actor->meta.unit_index, d, offsets[k], sign > 0.0f ? "left" : "right");
										a3.u[slot].detour_side = (int)sign;
									}
									rx = ox;
									ry = oy;
								}
							}
						}
						unit->unit.desired_facing_vector.i = rx;
						unit->unit.desired_facing_vector.j = ry;
						unit->unit.desired_facing_vector.k = 0.0f;
						a3_move(actor->meta.unit_index, unit, rx, ry, A3_KAMIKAZE_RUN, tick);
					}
					if (a3.log && since % 15 == 0)
						platform_log("h3 ai3 %ld: kamikaze grunt %lx runs: %.2f wu from its target (throttle %.2f %.2f, stun %.2f, state %d, flags %lx, velocity %.3f)",
							tick, (unsigned long)actor->meta.unit_index, d, unit->unit.throttle.i, unit->unit.throttle.j, unit->unit.body_stun,
							(int)unit->unit.animation.state, (unsigned long)((struct biped_datum *)unit)->biped.flags,
							sqrtf(unit->object.translational_velocity.i * unit->object.translational_velocity.i +
								unit->object.translational_velocity.j * unit->object.translational_velocity.j) * TICKS_PER_SECOND);
				}
				continue;
			}
			a3.u[slot].kamikaze_since = NONE;
			continue;
		}
		if (a3.u[slot].leaderless_until <= tick || tick < a3.u[slot].leaderless_until - 15 * TICKS_PER_SECOND)
			continue;
		/* (no grenade: the check never comes) */
		actor->control.grenade_last_check_time = tick;
		/* (backing off: straight away from its target at ~0.27 wu/s, its facing kept on the target) */
		if (target && !scripted)
		{
			real dx = unit->object.position.x - target->object.position.x, dy = unit->object.position.y - target->object.position.y;

			a3_move(actor->meta.unit_index, unit, dx, dy, A3_BACK_OFF, tick);
			if (a3.log && tick % 15 == 0)
			{
				real vx = unit->object.translational_velocity.i, vy = unit->object.translational_velocity.j;
				real v = sqrtf(vx * vx + vy * vy), d = sqrtf(dx * dx + dy * dy);

				platform_log("h3 ai3 %ld: grunt %lx backs off: %.2f wu from its target, %.3f wu/s, %.0f deg off straight away", tick,
					(unsigned long)actor->meta.unit_index, d, v * TICKS_PER_SECOND,
					v > 1e-4f && d > 1e-4f ? acosf(PIN((vx * dx + vy * dy) / (v * d), -1.0f, 1.0f)) * 57.29578f : -1.0f);
			}
		}
	}
}

/* J-8: "the Jackal turns to face the shooter" - the arm shield toward its
target. This engine's Jackals fight with the body 8-53 deg off their
target (the Fable anim2 audit's H-3), so a Jackal with a living target
(not in a cinematic, a script's command list or a seat) is turned toward it
each update; the engine's own body turning (its biped's turning speed,
disc Jackal 300 deg/s - spec h3/animation.md) sets how fast. Its aim and
movement stay the engine's (it strafes with the shield forward) */
static void a3_jackal_update(void)
{
	extern boolean cinematic_in_progress(void);
	struct data_iterator iterator;
	struct actor_datum *actor;

	if (cinematic_in_progress())
		return;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)a3_living(actor->meta.unit_index);
		struct object_datum *target;
		real dx, dy, d;

		if (!unit || !a3_is((struct object_datum *)unit, "jackal") || strstr(a3_short_name(unit->definition_index), "sniper") ||
			unit->object.parent_object_index != NONE || actor->state.command_list_index != NONE ||
			!(target = a3_living(a3_target_unit(actor))))
		{
			continue;
		}
		dx = target->object.position.x - unit->object.position.x;
		dy = target->object.position.y - unit->object.position.y;
		d = sqrtf(dx * dx + dy * dy);
		if (d < 0.05f)
			continue;
		unit->unit.desired_facing_vector.i = dx / d;
		unit->unit.desired_facing_vector.j = dy / d;
		unit->unit.desired_facing_vector.k = 0.0f;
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
	if (h3_ai3_on("jackal"))
		a3_jackal_update();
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
boolean h3_ai3_move_speed(long unit_index, real *speed) { (void)unit_index; (void)speed; return FALSE; }
struct damage_data;
boolean h3_ai3_damage_blocked(struct damage_data const *damage, long object_index) { (void)damage; (void)object_index; return FALSE; }
void h3_ai3_update(void) {}

#endif
