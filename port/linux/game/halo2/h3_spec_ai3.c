/*
H3_SPEC_AI3.C

port: Halo 3's AI behaviour rules (berserk, packs, kamikaze, shields, blows),
from written Halo 3 behaviour notes (measured on the retail game; the notes
are not in this repository), written clean-room together with the
animation rules. On a Halo 3 campaign level only.

- berserk: a Brute rolls for berserk once, in the update its shield breaks,
  only when the damage has an owner - chance 0.40 with the owner within 3 wu,
  0.05 at 10 wu and farther, a line between; at most 1 / 2 / 3 / 4 berserking
  Brutes in a group on Easy .. Legendary; 10 s before it rolls again.
  A shield broken by an unowned blast never makes
  it berserk (h3_ai.c's own shield roll stands down while this is on);
- stuck: a grenade stuck to a Brute makes it berserk at once, every update
  (an enemy's grenade, not its own in its hand);
- tackle: a berserk Brute's melee reach 2.6 wu;
- melee: a Brute starts its swing within 1.6 wu (the swing's own
  motion carries it in; the hit at the animation's key frame);
- pack: when a Grunt pack's Brute dies, every Grunt of it backs off slowly
  (~0.27 wu/s, away from its target) for 15 s, throws no grenade and does
  not flee;
- kamikaze: one Grunt of a pack whose Brute died goes kamikaze with chance
  0.15 (drawn once a pack; at most 0 / 1 / 2 / 2 at once Easy .. Legendary),
  runs at its target (at the flee run's 1.75 wu/s after 39 updates,
  steering round cover) and blows up as a plasma grenade (its detonation
  effect) within 1.6 wu of it or 200 updates after the leader's
  death;
- jackal: its arm shield stops rounds by the side they come from against
  its body facing one update before the round (-35..+15 deg 2 in 3,
  its left never): no damage, no reaction.
  The Jackal is no longer turned to its target (the
  original game does not: it keeps its own facing about half the time) -
  rule "jackalturn", OFF;
- blow: a Brute's melee blow is area damage at its own body -
  centred 0.05 wu ahead of its origin, 0.03 to its right, 0.28-0.37 up, for
  the five updates from the hit's update (17), every biped whose capsule is
  within 0.5 wu of the centre hit once a swing, full to 0.30 then less to the
  edge; the engine's own key-frame blow stands
  down for a Brute while it is on;
- hunter: a Hunter's front (within 72 deg of its facing, inferred between the
  measured 45 and 99) and its back plates (hits 0.9 wu or more above its
  feet from behind) take no damage from rounds; its sides and back take them
  in full;
- accuracy: an actor's aim error falls as it keeps one target - twice the
  variant's error on a new target, the variant's own after the difficulty's
  time (Normal 9 s, Heroic 6, Legendary 3); a new target starts it again
  (the error scale inferred from the
  2-4x hits per round);
- allies: Halo 3's allies follow the mission, not the player: h3_ai.c's
  follow-the-player ring stands down.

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
#include "scenario/scenario.h"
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
#include "items/projectiles.h"
#include "items/projectile_definitions.h"
#include "effects/effects.h"
#include "effects/effect_definitions.h"
#include "physics/collision_model_definitions.h"
#include "h3_spec_rules.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

/* (the rules OFF by default until a test shows
them on one committed binary) */
/* (stuck and kamikaze
fixed and shown - back ON; jackal rebuilt to the measured arc,
shares drawn per round (not yet the shield as geometry), and the turn to
the target changes how Jackals fight: OFF until it is shown) */
/* (the rules shown on a test binary come out of this list: blow (a landed
blow on the player and on a Marine), jackal (the arc with the facing one update earlier, no turn), accuracy (hits
per round rising over ~15 s and starting again on a new target). Still OFF: allies (the campaign's follow ring stands
down - not yet decided), tackle, hunter (not placeable by the test range), jackalturn (not what the original game does)) */
#define A3_OFF_BY_DEFAULT "allies", "tackle", "hunter", "jackalturn"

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
	unsigned long load_epoch;   /* (h3_spec_load_epoch at the last reset) */
	struct
	{
		long unit;
		long berserk_roll_tick;     /* (berserk: its last roll) */
		long leaderless_until;      /* (backing off until, its pack's Brute dead) */
		long kamikaze_since;        /* (kamikaze) NONE none */
		int detour_side;            /* (kamikaze: the side it last went round cover, 0 none) */
		long accuracy_target;       /* (accuracy) */
		long accuracy_since;
		real base_error, written_error;
		long blow_swing;            /* (blow) the tick its swing began */
		long blow_hit[8];           /* (blow) whom this swing has hit */
		short blow_hits;
	} u[A3_UNITS];
	struct
	{
		long leader_unit;           /* (a living Brute of a Grunt pack) */
		boolean drawn;
		real_point3d fallback;      /* (where the pack walks when its Brute dies) */
	} e[A3_ENCOUNTERS];
	long melee_hits;
	long berserks, rolls, blocked_jackal, blocked_hunter, packs, kamikazes, blasts;
	long rounds_seen;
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

/* ---------- berserk: the owned shield break (units.c unit_damage_aftermath,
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
	if (HALO_ENV_TICK("HALO_H3_AI3_BERSERK_CHANCE"))
		chance = (real)atof(HALO_ENV_TICK("HALO_H3_AI3_BERSERK_CHANCE"));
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

/* (h3_ai.c) its own shield-down roll stands down while the berserk rule is on */
H2_ALIGN boolean h3_ai3_owns_shield_berserk(void)
{
	return h3_ai3_on("berserk");
}

/* (h3_ai.c) its own per-follower kamikaze roll stands down while the kamikaze rule is on */
H2_ALIGN boolean h3_ai3_owns_kamikaze(void)
{
	return h3_ai3_on("kamikaze");
}

/* (h3_ai.c) its follow-the-player ring stands down while the allies rule is on */
H2_ALIGN boolean h3_ai3_allies_follow_mission(void)
{
	return h3_ai3_on("allies");
}

/* (h3_spec_ai.c) a Grunt does not flee when its leader dies */
H2_ALIGN boolean h3_ai3_grunts_never_flee(void)
{
	return h3_ai3_on("pack");
}

/* ---------- Jackal shield, Hunter plates: rounds stopped (damage.c object_cause_damage) */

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
		/* (correcting an earlier 6-60 deg, which read the
		facing a hard ping had already turned: the arc is read against the
		Jackal's body facing in the update before the round; + = from its left)
		-35..+15 deg about 2 in 3 stopped (29 / 44), -60..-35 1 in 2, its left
		and back-left (+15..+180) never (0 / 41), right side and back-right 4 in
		24; rounds only (melee is not stopped), and none under 0.3 wu of
		its feet. The original game uses geometry (a shield part in front of it);
		drawn here per round from those shares (a3_roll on the tick, the unit
		and the round), a STAND-IN */
		boolean h3_anim_facing_before(long unit_index, real *i, real *j);
		boolean h3_anim_facing_earlier(long unit_index, real *i, real *j);
		real bx, by, signed_angle, draw, share;
		boolean stopped, known;
		static int earlier = -1;

		if (!a3_is_round(damage) || damage->epicenter.z - object->object.position.z < 0.3f)
			return FALSE;
		/* (the body facing one update earlier - as the tick before this one began -,
		so a facing the last update's hard ping or turn already moved is not the one read. HALO_H3_AI3_JACKAL_EARLIER=0:
		the facing as this tick began) */
		if (earlier < 0)
			earlier = !(getenv("HALO_H3_AI3_JACKAL_EARLIER") && !atoi(getenv("HALO_H3_AI3_JACKAL_EARLIER")));
		known = earlier ? h3_anim_facing_earlier(object_index, &bx, &by) : FALSE;
		if (!known)
			known = h3_anim_facing_before(object_index, &bx, &by);
		if (known && bx * bx + by * by > 1e-4f)
		{
			fx = bx;
			fy = by;
		}
		dx = -damage->direction.i;
		dy = -damage->direction.j;
		if (dx * dx + dy * dy < 1e-6f || fx * fx + fy * fy < 1e-6f)
			return FALSE;
		/* (from the facing to where the round came from, counter-clockwise = its left) */
		signed_angle = atan2f(fx * dy - fy * dx, fx * dx + fy * dy) * 57.29578f;
		share = signed_angle > 15.0f ? 0.0f : signed_angle >= -35.0f ? 29.0f / 44.0f : signed_angle >= -60.0f ? 0.5f : 4.0f / 24.0f;
		/* (each round its own draw: the rounds counted into the hash - the tick and the direction alone
		drew alike for the rounds of a burst, 65 of 80 front rounds stopped against the measured 2 in 3) */
		draw = a3_roll((long)game_time_get() * 64 + (a3.rounds_seen++ & 63), object_index, 3);
		stopped = draw < share;
		if (a3.log)
			platform_log("h3 ai3 %ld: jackal %lx: a round %+.0f deg off its facing (+ its left) %s (%.2f up)", (long)game_time_get(),
				(unsigned long)object_index, signed_angle, stopped ? "stopped by the arm shield" : "reaches the body",
				damage->epicenter.z - object->object.position.z);
		if (!stopped)
			return FALSE;
		a3.blocked_jackal++;
		return TRUE;
	}
	dx = -damage->direction.i;
	dy = -damage->direction.j;
	length = sqrtf(fx * fx + fy * fy) * sqrtf(dx * dx + dy * dy);
	if (length < 1e-4f)
		return FALSE;
	angle = acosf(PIN((fx * dx + fy * dy) / length, -1.0f, 1.0f)) * 57.29578f;
	if (angle > 72.0f && !(angle > 108.0f && damage->epicenter.z - object->object.position.z >= 0.9f))
		return FALSE;
	a3.blocked_hunter++;
	if (a3.log)
		platform_log("h3 ai3 %ld: hunter %lx: a round %.0f deg off its facing (%.2f up) on its armour (%ld)", (long)game_time_get(),
			(unsigned long)object_index, angle, damage->epicenter.z - object->object.position.z, a3.blocked_hunter);
	return TRUE;
}

/* ---------- the actors' variants: tackle and swing reach */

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
		/* the swing starts within 1.6 wu (the engine starts it inside this range plus the swing animation's own
		reach - 1.3 started them at 1.70-1.75 wu; 1.15 to start within 1.6) */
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
		/* the berserk tackle from 2.6 wu */
		if (h3_ai3_on("tackle"))
			variant->ranged_combat.berserk_melee_range = MAX(variant->ranged_combat.berserk_melee_range, 2.6f);
	}
}

/* ---------- each tick (h3_gameplay.c, after the actors' updates, before the objects') */

/* a grenade stuck to a Brute. (An earlier version
got this wrong: a grenade being thrown is made attached to the thrower's hand -
units.c's throw - so "a projectile whose parent is a Brute" was every Brute's
own grenade: every Brute that threw went berserk.) Stuck
= a live grenade projectile attached to the Brute, whoever threw it -
never the one it holds or is throwing (from its making in the throw until
it leaves the hand: units.c's grenade_object_index while the throw is on) */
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
			(object->object.owner_object_index == host_index && host->unit.animation.state == _unit_state_throw_grenade))
		{
			continue;
		}
		snprintf(why, sizeof(why), "%s stuck to it, thrown by %lx (B-21)", a3_short_name(object->definition_index),
			(unsigned long)object->object.owner_object_index);
		a3_berserk(host_index, why);
	}
}

/* a Brute's swing starts within ~1.6 wu and the hit lands 17 updates
after the animation starts, by when the Brute has closed to 0.38-0.70 wu
(median 0.44) - its swing's own motion carries it in. Here the made
animation carries nothing (an AI biped on this engine's physics), so the
Brute is moved along the line to its target over those 17 updates, to 0.45
wu from it (STAND-IN for the original game's root motion: no step over 0.12 wu, none
beyond 2.0 wu or through level geometry). The hit itself is the engine's, at
the animation's key frame (logged with its frame). */
#define A3_MELEE_HIT 17
#define A3_MELEE_END 0.45f

/* ---------- the Brute's blow as area damage at its own body

In the original game, for five consecutive updates from the update the
hit lands in (update 17 after the melee animation starts), the
brute_melee damage is applied as area damage centred 0.05 wu in front of the
Brute's origin, 0.03 to its right and 0.30-0.37 above its feet (rising 0.28
-> 0.37 over the five); a target is hit when the distance from the centre to
its body capsule is under 0.5 wu (the grenade rules' capsule: Spartan r 0.175,
axis 0.16-0.55), full damage to 0.30, then less to the edge: points = (25 +
20 f) x the difficulty's scale, f 1 at 0.30 and below, 0 at 0.50; each target
once a swing, in the first of the five updates it is in range. This engine's
own blow (units.c, at the made animation's key frame: area damage from the
Brute's bounding centre by the effect's own radii) stands down for a Brute
while this is on. Done as the engine's area damage does it: the damage effect
the engine's AI melee picks (the unit's melee damage, or its weapon's for
non-players), the AOE bit, scale = f - the engine's (1 - scale) x minimum +
scale x high, which is the measured 25 + 20 f where the effect is minimum 25,
high 45 (logged); the difficulty scale is the engine's own (ai_adjust_damage).
Capsules: Spartan / Brute / Grunt as in h3_spec_rules.c's table; a
Marine, ODST, Elite or Jackal the Spartan's (inferred: not measured).
The made Brute's melee damage effect is the stand-in's (1000 points),
so for the blow it is given the measured values for its one
application - minimum 25, high 45 - and put back (as h3_spec_rules.c's
landing does with the falling effect). The blow does not hurt the Brute's
own side (its team: inferred - only measured on the player). */
#define A3_BLOW_UPDATES 5
#define A3_BLOW_REACH 0.50f
#define A3_BLOW_FULL 0.30f

/* the unit's melee damage effect as unit_cause_melee_damage picks it */
static long a3_melee_effect(long unit_index, struct unit_datum *unit)
{
	struct unit_definition *definition = unit_definition_get(unit->definition_index);
	long effect = definition->unit.melee_damage.index;
	long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);

	if (weapon_index != NONE)
	{
		struct weapon_definition *weapon = weapon_definition_get(weapon_get(weapon_index)->definition_index);

		if (TEST_FLAG(weapon->weapon.flags, _weapon_non_players_use_melee_damage_bit))
			effect = weapon->weapon.melee_attack_damage.index;
	}
	return effect;
}

/* the distance from POINT to the biped's body capsule's surface (0 inside), the capsule's nearest axis point in *AT */
static real a3_capsule_distance(struct object_datum const *biped, real_point3d const *point, real_point3d *at)
{
	static struct { char const *name; real radius, bottom, top; } const capsules[] =
	{
		{ "brute", 0.220f, 0.22f, 0.53f }, { "grunt", 0.148f, 0.10f, 0.40f }, { "", 0.175f, 0.16f, 0.55f },
	};
	char const *name = a3_short_name(biped->definition_index);
	real dx, dy, dz, d;
	int k;

	for (k = 0; k < (int)NUMBEROF(capsules) - 1 && !strstr(name, capsules[k].name); k++)
		;
	at->x = biped->object.position.x;
	at->y = biped->object.position.y;
	at->z = PIN(point->z, biped->object.position.z + capsules[k].bottom, biped->object.position.z + capsules[k].top);
	dx = point->x - at->x;
	dy = point->y - at->y;
	dz = point->z - at->z;
	d = sqrtf(dx * dx + dy * dy + dz * dz) - capsules[k].radius;
	return MAX(d, 0.0f);
}

/* (a problem seen: "every Brute's blow is 25-45
points, whatever it holds" - a Chieftain's gravity hammer hit for 34.9. The
original game was measured with Brutes with spike rifles (the armored /
combat pistol melee); hammer Brutes were not measured:
a Brute holding a melee weapon - the gravity hammer, an energy sword - keeps
the engine's own strike, the weapon's (its melee damage, the hammer's strike
explosion: h3_weapons.c)) */
static boolean a3_holds_melee_weapon(long unit_index, struct unit_datum *unit)
{
	long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;
	char const *name = weapon ? tag_get_name(weapon->definition_index) : NULL;

	/* (HALO_H3_SPEC_ROUND9=0: the blow whatever it holds.
	Tested with a 070 Brute given the hammer by the probe `gp aigive`: handed back to the
	engine, the hammer swing hit the player for 775 points (the made Brute melee stand-in: a kill from full) - the
	engine's AI melee takes the unit's melee damage, not the hammer's strike explosion. So the hammer Brute keeps the
	blow (34.9 on Normal at full contact, the STAND-IN; no hammer-Brute number was measured);
	HALO_H3_AI3_HAMMER_ENGINE=1 hands it to the engine) */
	static int engine = -1;

	if (engine < 0)
		engine = getenv("HALO_H3_AI3_HAMMER_ENGINE") && atoi(getenv("HALO_H3_AI3_HAMMER_ENGINE"));
	return engine && h3_spec_round9() && name && (strstr(name, "gravity_hammer") || strstr(name, "energy_blade") || strstr(name, "energy_sword"));
}

/* ---------- a strike with the character's own melee damage

A made character's unit melee damage effect is the kit's stand-in (the stock
cyborg's, 1000 points): an AI whose strike falls to it - one with no weapon,
as a Flood combat form that carries none, or one whose weapon gives no melee
damage of its own, as a marine's rifle - killed a Spartan at full shield in
one blow (110_hc's pelican hill: the player dead 14 to 16 times in ten
minutes, each from full shield and body). Here that strike is this engine's
own, at its own key frame and reach, with the effect's three damage values
replaced for the one strike by the character's own melee damage effect's as
its Halo 3 biped names it (h3_characters.c reads them with the biped), and
put back. STAND-IN: the damage values alone are the character's - the
effect's material modifiers, its timing and its reach stay the kit's, and a
combat form's blow on the player has not been measured in the original game.
A character whose biped names no melee damage keeps the strike as it was.
Brutes have their own measured blow (above). HALO_H3_AI3_SKIP=strike: as
before. */
static boolean a3_own_strike(long unit_index, struct unit_datum *unit)
{
	boolean h3_characters_melee_damage(char const *biped_tag_name, float *damage);
	void unit_cause_melee_damage(long unit_index, boolean melee_hit, long target_object_index, short node_index, short region_index,
		short material_index, real_vector3d const *object_normal);
	long effect = a3_melee_effect(unit_index, unit);
	char const *effect_name = effect != NONE ? tag_get_name(effect) : NULL;
	struct damage_effect_definition *definition;
	struct damage_definition saved;
	float own[3];

	if (unit->unit.player_index != NONE || unit->unit.actor_index == NONE || !effect_name || !strstr(effect_name, "cyborg") ||
		!h3_ai3_on("strike") || !h3_characters_melee_damage(tag_get_name(unit->definition_index), own))
	{
		return FALSE;
	}
	definition = (struct damage_effect_definition *)tag_get('jpt!', effect);
	saved = definition->damage;
	definition->damage.damage_minimum = own[0];
	definition->damage.damage_lower_bound = own[1];
	definition->damage.damage_upper_bound = own[2];
	unit_cause_melee_damage(unit_index, FALSE, NONE, NONE, NONE, NONE, NULL);
	definition->damage = saved;
	if (a3.log)
		platform_log("h3 ai3 %ld: %s %lx strikes with its own melee damage (%.1f, %.1f..%.1f; the stand-in's %.0f)", (long)game_time_get(),
			a3_short_name(unit->definition_index), (unsigned long)unit_index, own[0], own[1], own[2], saved.damage_upper_bound);
	return TRUE;
}

H2_ALIGN boolean h3_ai3_blow_owns(long unit_index)
{
	struct object_datum *unit = object_try_and_get(unit_index);

	if (!unit || !TEST_FLAG(_object_mask_unit, unit->object.type))
		return FALSE;
	if (a3_is(unit, "brute") && ((struct unit_datum *)unit)->unit.player_index == NONE && h3_ai3_on("blow") &&
		!a3_holds_melee_weapon(unit_index, (struct unit_datum *)unit))
	{
		return TRUE;
	}
	/* (any other AI's, and a Brute's with the blow off: its strike made here with its own damage) */
	return a3_own_strike(unit_index, (struct unit_datum *)unit);
}

/* (a problem seen: "with the blow on, a Brute's
melee hurts only bipeds on foot" - the engine's own blow stands down for
every Brute swing, so a player in a Mongoose or Ghost seat, a turret gunner
or a vehicle took nothing.) In the original game the blow is area
damage - the engine's area damage reaches a vehicle and, where the
vehicle's collision model lets its children take area damage (open seats:
the Mongoose, Ghost, turrets), the riders on it (objects/damage.c). Here the
same: a vehicle in reach (the distance from the blow's centre to its
surface: a ray from the centre to its bounding centre) and a rider of an
open vehicle (the distance to a capsule about its bounding centre, the
Spartan's radius and half height: inferred, a seated body was not
measured). The 0.5 reach and the falloff are the measured ones. Not the Brute's own
team's (a vehicle: its riders'). The distance to OBJECT's body from CENTRE,
or a negative number: not in reach / not a target */
static real a3_blow_target_distance(long unit_index, struct unit_datum *unit, long object_index, struct object_datum *object,
	real_point3d const *centre, real_point3d *at)
{
	/* (HALO_H3_SPEC_ROUND9=0: bipeds on foot only) */
	if (!h3_spec_round9() && (object->object.type != _object_type_biped || object->object.parent_object_index != NONE))
		return -1.0f;
	if (object->object.type == _object_type_biped)
	{
		if (object->object.parent_object_index == NONE)
			return a3_capsule_distance(object, centre, at);
		{
			/* (a rider: on an open vehicle only) */
			struct object_datum *parent = object_try_and_get(object->object.parent_object_index);
			struct object_definition *definition = parent ? object_definition_get(parent->definition_index) : NULL;
			struct collision_model *model = definition && definition->object.collision_model.index != NONE ?
				collision_model_definition_get(definition->object.collision_model.index) : NULL;
			real dx, dy, dz, d;

			if (!model || !TEST_FLAG(model->resistance.flags, 3 /* _damage_resistance_children_take_area_damage_bit, objects/damage.c */))
				return -1.0f;
			at->x = object->object.bounding_sphere_center.x;
			at->y = object->object.bounding_sphere_center.y;
			at->z = PIN(centre->z, object->object.bounding_sphere_center.z - 0.195f, object->object.bounding_sphere_center.z + 0.195f);
			dx = centre->x - at->x;
			dy = centre->y - at->y;
			dz = centre->z - at->z;
			d = sqrtf(dx * dx + dy * dy + dz * dz) - 0.175f;
			return MAX(d, 0.0f);
		}
	}
	if (object->object.type == _object_type_vehicle && object->object.parent_object_index == NONE)
	{
		struct collision_result collision;
		real_vector3d to;
		long rider;

		/* (not a vehicle of its own team's riders) */
		for (rider = object->object.first_child_object_index; rider != NONE; rider = object_get(rider)->object.next_object_index)
		{
			struct object_datum *child = object_get(rider);

			if (TEST_FLAG(_object_mask_unit, child->object.type) && child->object.owner_team_index == unit->object.owner_team_index)
				return -1.0f;
		}
		vector_from_points3d(centre, &object->object.bounding_sphere_center, &to);
		if (magnitude3d(&to) < 1e-4f)
		{
			*at = *centre;
			return 0.0f;
		}
		if (collision_test_vector(FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_vehicles_bit), centre, &to, unit_index,
			&collision) && collision.object_index != NONE && object_get_ultimate_parent(collision.object_index) == object_index)
		{
			*at = collision.point;
			return distance3d(centre, &collision.point);
		}
		/* (the centre inside the vehicle's hull: the ray leaves it unhit) */
		*at = *centre;
		return magnitude3d(&to) <= object->object.bounding_sphere_radius * 0.5f ? 0.0f : -1.0f;
	}
	return -1.0f;
}

static real a3_blow_nearest;
static char const *a3_blow_nearest_kind;

static void a3_blow_update(long unit_index, struct unit_datum *unit, long tick)
{
	long slot = a3_slot(unit_index), swing = tick - unit->object.animation.state.frame_index, effect;
	short frame = unit->object.animation.state.frame_index, step, hit = A3_MELEE_HIT;
	struct object_iterator iterator;
	struct object_datum *other;
	real fx = unit->object.forward.i, fy = unit->object.forward.j, fl = sqrtf(fx * fx + fy * fy);
	real_point3d centre;

	if (a3.u[slot].blow_swing != swing)
	{
		a3.u[slot].blow_swing = swing;
		a3.u[slot].blow_hits = 0;
	}
	/* (the hit's update: 17 for the swings measured (armored / combat melee); the berserk ones their own:
	the tackle 25 updates after it starts, the unarmed punch 9) */
	{
		struct animation_graph *graph = animation_graph_definition_get(unit->object.animation.animation_graph_index);
		struct animation const *animation = graph && unit->object.animation.state.index != NONE ?
			TAG_BLOCK_GET_ELEMENT(&graph->animations, unit->object.animation.state.index, struct animation) : NULL;

		if (animation && strstr(animation->name, "tackle"))
			hit = 25;
		else if (animation && strstr(animation->name, "berserk"))
			hit = 9;
	}
	if (frame < hit || frame >= hit + A3_BLOW_UPDATES || fl < 1e-4f || a3_holds_melee_weapon(unit_index, unit) ||
		(effect = a3_melee_effect(unit_index, unit)) == NONE)
	{
		return;
	}
	fx /= fl;
	fy /= fl;
	step = (short)(frame - hit);
	/* (0.05 ahead, 0.03 to its right - the right of a facing (fx, fy) is (fy, -fx) -, 0.28 -> 0.37 up over the five) */
	centre.x = unit->object.position.x + fx * 0.05f + fy * 0.03f;
	centre.y = unit->object.position.y + fy * 0.05f - fx * 0.03f;
	centre.z = unit->object.position.z + 0.28f + 0.09f * (real)step / (real)(A3_BLOW_UPDATES - 1);
	a3_blow_nearest = -1.0f;
	a3_blow_nearest_kind = "none";
	object_iterator_new(&iterator, FLAG(_object_type_biped) | FLAG(_object_type_vehicle), 0);
	while ((other = object_iterator_next(&iterator)) != NULL)
	{
		real_point3d at;
		real d, f;
		short k;
		struct damage_data data;
		real near = other->object.type == _object_type_vehicle ? 1.5f + other->object.bounding_sphere_radius : 1.5f;

		/* (riders of open vehicles and vehicles too - a3_blow_target_distance; the bounding centre: a
		rider's position is its seat's) */
		if (iterator.index == unit_index || TEST_FLAG(other->object.damage_flags, _object_dead_bit) ||
			(other->object.type == _object_type_biped && other->object.owner_team_index == unit->object.owner_team_index) ||
			fabsf(other->object.bounding_sphere_center.x - centre.x) > near || fabsf(other->object.bounding_sphere_center.y - centre.y) > near ||
			iterator.index == unit->object.parent_object_index)
		{
			continue;
		}
		d = a3_blow_target_distance(unit_index, unit, iterator.index, other, &centre, &at);
		/* (the nearest one out of reach, for the log) */
		if (d >= 0.0f && (a3_blow_nearest < 0.0f || d < a3_blow_nearest))
		{
			a3_blow_nearest = d;
			a3_blow_nearest_kind = other->object.type == _object_type_vehicle ? "vehicle" : other->object.parent_object_index != NONE ? "rider" : "biped";
		}
		if (d < 0.0f || d >= A3_BLOW_REACH)
			continue;
		for (k = 0; k < a3.u[slot].blow_hits && a3.u[slot].blow_hit[k] != iterator.index; k++)
			;
		if (k < a3.u[slot].blow_hits)
			continue;
		if (a3.u[slot].blow_hits < (short)NUMBEROF(a3.u[slot].blow_hit))
			a3.u[slot].blow_hit[a3.u[slot].blow_hits++] = iterator.index;
		f = d <= A3_BLOW_FULL ? 1.0f : (A3_BLOW_REACH - d) / (A3_BLOW_REACH - A3_BLOW_FULL);
		damage_data_new(&data, effect);
		SET_FLAG(data.flags, _damage_area_of_effect_bit, TRUE);
		data.location = unit->object.location;
		data.owner_object_index = unit_index;
		data.owner_team_index = unit->object.owner_team_index;
		data.owner_player_index = unit->unit.player_index;
		data.origin = data.epicenter = centre;
		vector_from_points3d(&centre, &at, &data.direction);
		if (normalize3d(&data.direction) < 1e-4f)
		{
			data.direction.i = fx;
			data.direction.j = fy;
			data.direction.k = 0.0f;
		}
		data.scale = f;
		{
			real shield = other->object.shield_vitality, body = other->object.body_vitality;
			real most_shield = object_get_maximum_shield_vitality(iterator.index, FALSE), most_body = object_get_maximum_body_vitality(iterator.index, FALSE);
			struct damage_effect_definition *definition = (struct damage_effect_definition *)tag_get('jpt!', effect);
			struct damage_definition saved = definition->damage;

			definition->damage.damage_minimum = 25.0f;
			definition->damage.damage_lower_bound = definition->damage.damage_upper_bound = 45.0f;
			{
				/* (a melee blow, not a blast - h3_spec_physics.c) */
				void h3_phys_not_blast(boolean begin);

				h3_phys_not_blast(TRUE);
				object_cause_damage(&data, iterator.index, NONE, NONE, NONE, NULL);
				h3_phys_not_blast(FALSE);
			}
			definition->damage = saved;
			a3.melee_hits++;
			platform_log("h3 ai3 %ld: brute %lx blow (update %d of the swing, %d of 5) hits %s %lx: %.2f wu from its capsule "
				"(origins %.2f apart), f %.2f (25 + 20 f = %.1f before the difficulty): shield %.3f -> %.3f (%.1f points), body %.3f -> %.3f (%.1f points)", tick,
				(unsigned long)unit_index, (int)frame, (int)step + 1, a3_short_name(other->definition_index), (unsigned long)iterator.index,
				d, sqrtf((other->object.position.x - unit->object.position.x) * (other->object.position.x - unit->object.position.x) +
					(other->object.position.y - unit->object.position.y) * (other->object.position.y - unit->object.position.y)),
				f, 25.0f + 20.0f * f, shield, other->object.shield_vitality, (shield - other->object.shield_vitality) * most_shield,
				body, other->object.body_vitality, (body - other->object.body_vitality) * most_body);
		}
	}
	if (a3.log && step == A3_BLOW_UPDATES - 1 && !a3.u[slot].blow_hits)
		platform_log("h3 ai3 %ld: brute %lx blow: nothing within %.2f wu in its five updates (the nearest this update: %s %.2f wu)", tick,
			(unsigned long)unit_index, A3_BLOW_REACH, a3_blow_nearest_kind, a3_blow_nearest);
}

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
			(unit->unit.animation.state != _unit_state_melee_attack && unit->unit.animation.state != _unit_state_melee_airborne &&
			unit->unit.animation.state != _unit_state_leap_melee))
		{
			continue;
		}
		frame = unit->object.animation.state.frame_index;
		if (h3_ai3_on("blow"))
			a3_blow_update(actor->meta.unit_index, unit, tick);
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
			swing, far over the measured 34.9 points; not used. The hit timing: not yet confirmed) */
			dx = target->object.position.x - unit->object.position.x;
			dy = target->object.position.y - unit->object.position.y;
			platform_log("h3 ai3 %ld: brute %lx swing's update %d: target at %.2f wu", tick, (unsigned long)actor->meta.unit_index, A3_MELEE_HIT,
				sqrtf(dx * dx + dy * dy));
		}
		if (!target || frame >= A3_MELEE_HIT || !h3_ai3_on("melee"))
			continue;
		dx = target->object.position.x - unit->object.position.x;
		dy = target->object.position.y - unit->object.position.y;
		d = sqrtf(dx * dx + dy * dy);
		/* (a target on a ledge above or below is not closed on) */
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

/* the kamikaze blows up as a plasma grenade: the grenade's own
detonation effect (the picture and sound; its damage when the effect carries
it), else the explosion's damage dealt here (the effect must be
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
target (h3_anim.c h3_anim_ai_move_speeds): ~0.27 wu/s backing off, the kamikaze run
(the flee stance's run, 1.75); FALSE none */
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
unit's facing - a world vector here sent the Grunts 21-69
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

static void a3_move_speed_set(long unit_index, real speed, long tick)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (A3_UNITS - 1);

	a3_moves.unit[slot] = unit_index;
	a3_moves.tick[slot] = tick;
	a3_moves.speed[slot] = speed;
}

/* the kamikaze's timing: the kamikaze plays go_kamikaze (39 updates) where it
stands, then runs at its target; it blows up within 1.6 wu of it, or 200
updates after the leader's death */
/* (measured: it stops, turns to face the player (14 updates),
plays go_kamikaze (39; the grenades in its hands at its frame 6), then runs
straight at ~1.8 wu/s; it blew up 191-192 updates after the grenades
appeared, ~1.5 wu from the player: within 1.6 wu or 192 updates after the
grenades, whichever first (inferred)) */
#define A3_KAMIKAZE_TURN 14
#define A3_KAMIKAZE_START (A3_KAMIKAZE_TURN + 39)
#define A3_KAMIKAZE_TIMEOUT (A3_KAMIKAZE_TURN + 6 + 192)
#define A3_KAMIKAZE_RUN 1.8f
/* 1 s~(~1 s~1 s crouched still, speeding up over 4 s, then a 1.2 wu/s walk) */
#define A3_BACK_OFF 1.2f
#define A3_BACK_OFF_STILL 30
#define A3_BACK_OFF_RAMP 120

/* (pack and kamikaze) the way (rx, ry) a unit runs to a point d wu off: straight,
or where cover stands in the way - a line 1.5 wu out from its chest meets the
level or a scenery/instance object - the nearest way round of 30, 60, 90,
120 deg, on the side it took last. A local steer, no path search: a STAND-IN
for the engine's own path, which these runs never took (the engine's
berserk Grunt stood where it was) */
/* is there ground under (x, y) within DROP below z (and not above z + 1)? its height in *GZ */
static boolean a3_ground_at(real x, real y, real z, real drop, real *gz)
{
	real_point3d from;
	real_vector3d ray;
	struct collision_result collision;

	from.x = x;
	from.y = y;
	from.z = z + 1.0f;
	ray.i = ray.j = 0.0f;
	ray.k = -(1.0f + drop);
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit), &from, &ray, NONE, &collision))
	{
		return FALSE;
	}
	*gz = collision.point.z;
	return TRUE;
}

static boolean a3_steer(long unit_index, struct unit_datum *unit, long slot, real *rx, real *ry, real d, char const *what, long tick)
{
	static real const offsets[] = { 0.0f, 30.0f, 60.0f, 90.0f, 120.0f };
	int k, side;
	long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit);
	boolean found = FALSE;
	real x = *rx, y = *ry;

	for (k = 0; k < (int)NUMBEROF(offsets) && !found; k++)
	{
		for (side = 0; side < (k ? 2 : 1) && !found; side++)
		{
			real sign = (real)(a3.u[slot].detour_side ? a3.u[slot].detour_side : 1) * (side ? -1.0f : 1.0f);
			real angle = offsets[k] * 0.017453292f * sign;
			real ox = x * cosf(angle) - y * sinf(angle), oy = x * sinf(angle) + y * cosf(angle);
			real reach = MIN(1.5f, d), ground_z;
			real_vector3d ray;
			struct collision_result collision;

			ray.i = ox * reach;
			ray.j = oy * reach;
			ray.k = 0.0f;
			/* (the pack's walk tests each step for ground too - 1 wu ahead, no drop past 1.2 wu - so it
			does not walk off a ledge or a bridge; the kamikaze's run does not) */
			if (!collision_test_vector(flags, &unit->object.bounding_sphere_center, &ray, unit_index, &collision) &&
				(strcmp(what, "pack") || a3_ground_at(unit->object.position.x + ox * MIN(1.0f, d), unit->object.position.y + oy * MIN(1.0f, d),
					unit->object.position.z, 1.2f, &ground_z)))
			{
				found = TRUE;
				if (k)
				{
					if (a3.log && a3.u[slot].detour_side != (int)sign)
						platform_log("h3 ai3 %ld: %s grunt %lx: cover ahead %.2f wu from where it goes, round it %.0f deg to the %s", tick, what,
							(unsigned long)unit_index, d, offsets[k], sign > 0.0f ? "left" : "right");
					a3.u[slot].detour_side = (int)sign;
				}
				*rx = ox;
				*ry = oy;
			}
		}
	}
	return found;
}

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

		/* (the pack's Brute "died" only when the Brute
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
		/* the pack's Brute died this update */
		a3.packs++;
		/* (the pack's fallback place - its Grunts' middle moved 13 wu
		on the side away from their targets' middle (the original game: "a common point
		12-15 wu away on the side away from the threat", for a build without
		the encounter's firing positions)) */
		{
			real cx = 0.0f, cy = 0.0f, cz = 0.0f, tx = 0.0f, ty = 0.0f, dx, dy, d;
			long n = 0, nt = 0;

			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
			{
				struct object_datum *unit = a3_living(actor->meta.unit_index), *target;

				if (!unit || actor->meta.encounter_index == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != e ||
					!a3_is(unit, "grunt"))
					continue;
				cx += unit->object.position.x;
				cy += unit->object.position.y;
				cz += unit->object.position.z;
				n++;
				if ((target = a3_living(a3_target_unit(actor))) != NULL)
				{
					tx += target->object.position.x;
					ty += target->object.position.y;
					nt++;
				}
			}
			if (n)
			{
				cx /= n;
				cy /= n;
				cz /= n;
				if (nt)
				{
					dx = cx - tx / nt;
					dy = cy - ty / nt;
				}
				else
				{
					dx = cx - was->object.position.x;
					dy = cy - was->object.position.y;
				}
				d = sqrtf(dx * dx + dy * dy);
				if (d < 0.01f)
					dx = 1.0f, dy = 0.0f, d = 1.0f;
				/* (the point is tested for ground - 13 wu, else nearer (10, 7,
				4); none: the pack's middle, where it stands) */
				{
					static real const reach[] = { 13.0f, 10.0f, 7.0f, 4.0f };
					int q;
					real gz = cz;

					a3.e[e].fallback.x = cx;
					a3.e[e].fallback.y = cy;
					a3.e[e].fallback.z = cz;
					for (q = 0; q < (int)NUMBEROF(reach); q++)
					{
						if (a3_ground_at(cx + dx / d * reach[q], cy + dy / d * reach[q], cz, 3.0f, &gz))
						{
							a3.e[e].fallback.x = cx + dx / d * reach[q];
							a3.e[e].fallback.y = cy + dy / d * reach[q];
							a3.e[e].fallback.z = gz;
							break;
						}
					}
					if (q)
						platform_log("h3 ai3 %ld: encounter %ld: no ground 13 wu away: fall back %s", tick, e,
							q < (int)NUMBEROF(reach) ? "nearer" : "nowhere (stands)");
				}
			}
		}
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
		platform_log("h3 ai3 %ld: encounter %ld: its Brute %lx died: %ld Grunts fall back to %.2f %.2f (G-13d)", tick, e,
			(unsigned long)a3.e[e].leader_unit, count, a3.e[e].fallback.x, a3.e[e].fallback.y);
		/* about 1 in 30 packs (2 in 58 leader deaths; the game data's 0.15 is not a per-pack draw at face value),
		drawn once a pack; no draw where the difficulty allows none */
		if (h3_ai3_on("kamikaze") && !a3.e[e].drawn && kamikaze_unit != NONE && kamikazing < most_kamikaze[a3_difficulty()])
		{
			real chance = 1.0f / 30.0f;

			if (HALO_ENV_TICK("HALO_H3_AI3_KAMIKAZE_CHANCE"))
				chance = (real)atof(HALO_ENV_TICK("HALO_H3_AI3_KAMIKAZE_CHANCE"));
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
			long since;

			/* (the timer and the blast stand down in a cinematic or under a
			script - the clock held where it was) */
			if (scripted)
			{
				a3.u[slot].kamikaze_since++;
				continue;
			}
			since = tick - a3.u[slot].kamikaze_since;
			/* (the 1.6-wu blow only once go_kamikaze has played and the run begun - go_kamikaze always plays
			first; a Grunt already beside the player blew in the update its leader died) */
			/* (the distance over the ground, within 2 wu of height: a run that came to 1.26 wu of a player standing a step
			above it read 1.67 by the origins and went on to the timer) */
			if (target && since >= A3_KAMIKAZE_START && fabsf(target->object.position.z - unit->object.position.z) < 2.0f &&
				sqrtf((target->object.position.x - unit->object.position.x) * (target->object.position.x - unit->object.position.x) +
					(target->object.position.y - unit->object.position.y) * (target->object.position.y - unit->object.position.y)) <= 1.6f)
				a3_kamikaze_blow(actor->meta.unit_index, (struct object_datum *)unit, "within 1.6 wu of its target");
			else if (since >= A3_KAMIKAZE_TIMEOUT)
				a3_kamikaze_blow(actor->meta.unit_index, (struct object_datum *)unit, "192 updates after its grenades");
			else
			{
				/* (first it stops and turns in place to face its target,
				then go_kamikaze plays where it stands) */
				if (target && since < A3_KAMIKAZE_START && !scripted)
				{
					real dx = target->object.position.x - unit->object.position.x, dy = target->object.position.y - unit->object.position.y;
					real d = sqrtf(dx * dx + dy * dy);

					if (d > 0.01f)
					{
						unit->unit.desired_facing_vector.i = dx / d;
						unit->unit.desired_facing_vector.j = dy / d;
						unit->unit.desired_facing_vector.k = 0.0f;
					}
					unit->unit.throttle.i = unit->unit.throttle.j = unit->unit.throttle.k = 0.0f;
				}
				/* (the run: turned to its target, full throttle at ~1.8 wu/s -
				the engine's berserk Grunt stood where it was, move_front at
				speed 0) */
				if (target && since >= A3_KAMIKAZE_START && !scripted)
				{
					real dx = target->object.position.x - unit->object.position.x, dy = target->object.position.y - unit->object.position.y;
					real d = sqrtf(dx * dx + dy * dy);

					if (d > 0.01f)
					{
						real rx = dx / d, ry = dy / d;

						a3_steer(actor->meta.unit_index, unit, slot, &rx, &ry, d, "kamikaze", tick);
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
		/* (the pack walks together to its fallback place - ~1 s still,
		speeding up over 4 s, then 1.2 wu/s, facing the way it walks; at the
		place it stands. An earlier 0.27 wu/s straight away was the rate the
		distance to the player grew, not the walk) */
		if (!scripted)
		{
			long e = actor->meta.encounter_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) : NONE;
			long since = tick - (a3.u[slot].leaderless_until - 15 * TICKS_PER_SECOND);
			real dx, dy, d, speed;

			if (e < 0 || e >= A3_ENCOUNTERS)
				continue;
			dx = a3.e[e].fallback.x - unit->object.position.x;
			dy = a3.e[e].fallback.y - unit->object.position.y;
			d = sqrtf(dx * dx + dy * dy);
			speed = since < A3_BACK_OFF_STILL ? 0.0f :
				A3_BACK_OFF * MIN(1.0f, (real)(since - A3_BACK_OFF_STILL) / (real)A3_BACK_OFF_RAMP);
			if (d < 1.0f || speed <= 0.0f)
			{
				unit->unit.throttle.i = unit->unit.throttle.j = unit->unit.throttle.k = 0.0f;
				a3_move_speed_set(actor->meta.unit_index, 0.04f, tick);
			}
			else
			{
				real rx = dx / d, ry = dy / d;

				if (a3_steer(actor->meta.unit_index, unit, slot, &rx, &ry, d, "pack", tick))
				{
					unit->unit.desired_facing_vector.i = rx;
					unit->unit.desired_facing_vector.j = ry;
					unit->unit.desired_facing_vector.k = 0.0f;
					a3_move(actor->meta.unit_index, unit, rx, ry, speed, tick);
				}
				else
				{
					/* (no way with ground under it - it stands) */
					unit->unit.throttle.i = unit->unit.throttle.j = unit->unit.throttle.k = 0.0f;
					a3_move_speed_set(actor->meta.unit_index, 0.04f, tick);
					if (a3.log && tick % 15 == 0)
						platform_log("h3 ai3 %ld: grunt %lx falls back: no step with ground under it: stands", tick, (unsigned long)actor->meta.unit_index);
				}
			}
			if (a3.log && tick % 15 == 0)
			{
				real vx = unit->object.translational_velocity.i, vy = unit->object.translational_velocity.j;

				platform_log("h3 ai3 %ld: grunt %lx falls back: %.2f wu from the place, %.3f wu/s (wanted %.2f)", tick,
					(unsigned long)actor->meta.unit_index, d, sqrtf(vx * vx + vy * vy) * TICKS_PER_SECOND, speed);
			}
		}
	}
}

/* the Jackal turns to face the shooter - the arm shield toward its
target. This engine's Jackals fight with the body 8-53 deg off their
target, so a Jackal with a living target
(not in a cinematic, a script's command list or a seat) is turned toward it
each update; the engine's own body turning (its biped's turning speed,
retail Jackal 300 deg/s) sets how fast. Its aim and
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
			if (a3.log && target != NONE)
				platform_log("h3 ai3 %ld: accuracy: actor %lx on a new target %lx: its error back to x2.00, x1 after %.0f s (AM-14)", tick,
					(unsigned long)actor->meta.unit_index, (unsigned long)target, settle_seconds[a3_difficulty()]);
			a3.u[slot].accuracy_target = target;
			a3.u[slot].accuracy_since = tick;
		}
		/* (a burst begun since: the engine wrote its own error) */
		if (actor->control.burst_error != a3.u[slot].written_error)
			a3.u[slot].base_error = actor->control.burst_error;
		t = PIN((real)(tick - a3.u[slot].accuracy_since) / (settle_seconds[a3_difficulty()] * TICKS_PER_SECOND), 0.0f, 1.0f);
		actor->control.burst_error = a3.u[slot].base_error * (2.0f - t);
		a3.u[slot].written_error = actor->control.burst_error;
		if (a3.log && target != NONE && (tick - a3.u[slot].accuracy_since) % 75 == 0 && tick > a3.u[slot].accuracy_since)
			platform_log("h3 ai3 %ld: accuracy: actor %lx %.1f s on its target: error x%.2f (%.2f deg)", tick, (unsigned long)actor->meta.unit_index,
				(real)(tick - a3.u[slot].accuracy_since) / TICKS_PER_SECOND, 2.0f - t, actor->control.burst_error * 57.29578f);
	}
}

/* (tests: HALO_H3_AI3_LOG=1, the "allies" rule on) every 5 s each living ally's place, how far it moved in those 5 s
and how far it is from the player: allies "hold their area" */
static void a3_allies_log(long tick)
{
	static long last_tick = -1;
	static real_point3d last[A3_UNITS];
	static long last_unit[A3_UNITS];
	struct data_iterator iterator;
	struct actor_datum *actor;
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct object_datum *player_unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
	long allies = 0, still = 0;
	real moved_sum = 0.0f;

	if (!a3.log || tick % 150 || tick == last_tick || !player_unit)
		return;
	last_tick = tick;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = a3_living(actor->meta.unit_index);
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.unit_index) & (A3_UNITS - 1);
		real moved = -1.0f;

		if (!unit || unit->object.owner_team_index != player_unit->object.owner_team_index)
			continue;
		if (last_unit[slot] == actor->meta.unit_index)
		{
			real dx = unit->object.position.x - last[slot].x, dy = unit->object.position.y - last[slot].y;

			moved = sqrtf(dx * dx + dy * dy);
			moved_sum += moved;
			still += moved < 0.5f;
		}
		allies++;
		platform_log("h3 ai3 %ld: ally %lx %s at %.1f %.1f %.1f: moved %.2f wu in 5 s, %.1f wu from the player%s", tick,
			(unsigned long)actor->meta.unit_index, a3_short_name(unit->definition_index), unit->object.position.x, unit->object.position.y,
			unit->object.position.z, moved, a3_distance(unit, player_unit), unit->object.parent_object_index != NONE ? " (seated)" : "");
		last_unit[slot] = actor->meta.unit_index;
		last[slot] = unit->object.position;
	}
	platform_log("h3 ai3 %ld: allies %ld, %ld moved under 0.5 wu in 5 s, %.1f wu moved in all", tick, allies, still, moved_sum);
}

H2_ALIGN void h3_ai3_update(void)
{
	long tick = (long)game_time_get();

	if (!h3_ai3_on("any"))
		return;
	/* (a revert or another level: everything forgotten) */
	/* (and any game state load - a revert to a checkpoint at this very update,
	a core load -, h3_spec_rules.c h3_spec_load_epoch) */
	if (tick < a3.last_tick || a3.scenario != (void const *)global_scenario_get() || a3.load_epoch != h3_spec_load_epoch())
	{
		a3.load_epoch = h3_spec_load_epoch();
		memset(a3.u, 0, sizeof(a3.u));
		memset(a3.e, 0, sizeof(a3.e));
		{
			long e;

			for (e = 0; e < A3_ENCOUNTERS; e++)
				a3.e[e].leader_unit = NONE;
		}
		a3.scenario = global_scenario_get();
		/* (a checkpoint taken during a kamikaze's run keeps the Grunt's
		berserk state, not this table's clock - it stood jogging on the spot after a revert, never blowing. While this
		rule owns the Grunts' berserk (h3_ai.c's own roll stands down), a berserk Grunt is a kamikaze: its run is
		taken up again at once, the rest of its timer from now) */
		if (h3_ai3_on("kamikaze"))
		{
			struct data_iterator iterator;
			struct actor_datum *actor;

			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
			{
				struct object_datum *unit = a3_living(actor->meta.unit_index);

				if (unit && a3_is(unit, "grunt") && actor->emotions.berserk)
				{
					long slot = a3_slot(actor->meta.unit_index);

					a3.u[slot].kamikaze_since = tick - A3_KAMIKAZE_START;
					platform_log("h3 ai3 %ld: kamikaze grunt %lx taken up again after a revert (its run, then %d updates to the blow)",
						tick, (unsigned long)actor->meta.unit_index, (int)(A3_KAMIKAZE_TIMEOUT - A3_KAMIKAZE_START));
				}
			}
		}
	}
	a3.last_tick = tick;
	a3_variants_update();
	if (h3_ai3_on("stuck"))
		a3_stuck_update();
	if (h3_ai3_on("pack") || h3_ai3_on("kamikaze"))
		a3_packs_update(tick);
	/* (the accuracy is h3_ai_round2.c's - its error from the game data's two patterns at the actor's accuracy) */
	if (h3_ai3_on("accuracy") && !__extension__ ({ boolean h3_ai2_accuracy_on(void); h3_ai2_accuracy_on(); }))
		a3_accuracy_update(tick);
	if (h3_ai3_on("jackal") && h3_ai3_on("jackalturn"))
		a3_jackal_update();
	if (h3_ai3_on("melee") || h3_ai3_on("blow"))
		a3_melee_update(tick);
	if (h3_ai3_on("allies"))
		a3_allies_log(tick);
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
boolean h3_ai3_blow_owns(long unit_index) { (void)unit_index; return FALSE; }
boolean h3_ai3_grunts_never_flee(void) { return FALSE; }
boolean h3_ai3_move_speed(long unit_index, real *speed) { (void)unit_index; (void)speed; return FALSE; }
struct damage_data;
boolean h3_ai3_damage_blocked(struct damage_data const *damage, long object_index) { (void)damage; (void)object_index; return FALSE; }
void h3_ai3_update(void) {}

#endif
