/*
H2_SWORD.C

port: Halo 2 mode, the energy sword (a weapon whose melee lunges,
_weapon_melee_lunges_bit, h2_weapons.c), and on a Halo 3 level its energy
sword and gravity hammer. It has no triggers of its own:
- its fire button swings it, as the melee button does;
- a swing with an enemy in its lunge's reach (port_lunge_range, within
  port_lunge_angle of the aim) and farther than a strike reaches carries
  the player to him first - the dash, Halo 2's lunge ease up to 12 world
  units a second (sword_ease) - and strikes when he is there, with the weapon's lunge damage
  (port_lunge_damage) where it has one;
- two swords swung at each other do not clash: the first blow kills, and
  the one killed strikes nothing (measured on Halo 2);
- each strike that lands takes its battery down (the weapon's age, by the
  age a strike h2_weapons.c keeps in the weapon's unused word); with its
  battery gone it still swings but no longer lunges;
- after a lunge the sword can't swing again (its fire or melee button)
  for 1.1 seconds, Halo 2's hold: a plain swing has none.
The host decides: a network client's swings are its player's presses,
which reach the host as any fire or melee does; the strike and its damage
are the host's (units.c), and the client sees the result.
HALO_H2_SWORD=0: none of it (the sword as before: no swing from the fire
button, no lunge). HALO_H2_SWORD_LOG=1: a line per swing, lunge and strike.
*/

#include "cseries.h"

#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/players.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "h2_level_fast.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);
boolean network_game_distributed_client(void);

enum
{
	SWORD_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	/* (a dash no longer than this: Halo 2's lunge gives up after 2 seconds) */
	SWORD_MAXIMUM_DASH_TICKS = 60,
	/* (the strike starts this many ticks before the dash would reach him:
	Halo 2's lunge ends 0.15 s short of its target, 0.22 s from a jump -
	h2_sword_melee_start) */
	SWORD_LUNGE_SHORT_TICKS = 5,
	SWORD_LUNGE_SHORT_AIRBORNE_TICKS = 7,
};
/* (world units: a strike's own reach - nearer than this it strikes where
it stands; and the dash's top speed a tick, 12 wu a second) */
#define SWORD_STRIKE_REACH 0.9f
#define SWORD_DASH_STEP (12.0f / 30.0f)
/* (seconds: after a lunge, no swing of the sword until they are up) */
#define SWORD_LUNGE_HOLD_SECONDS 1.1f
/* (the lunge's ease: the share of the gap it may cover in an update, and
the walk it brakes toward, 0.75 wu a second) */
#define SWORD_DASH_GAP_SHARE 0.375f
#define SWORD_DASH_SLOW (0.75f / 30.0f)
#define SWORD_GROUND_BRAKING (0.32f / 30.0f)

/* the dash's ease (Halo 2's melee physics mode, the one a lunge switches
the body to): the gap between the two bodies is closed at a speed that
climbs a third of its top an update, holds, and from where what is left is
its braking distance, or four updates before its time is up, falls off a
quarter of the way to a walk an update. Its top is 0.375 of the gap, at
most 12 wu/s for a sword's lunge (a plain strike's 8, h2_spec_play.c); its
time the updates the gap takes at the top past the climb and fall, and 13
(a sword's lunge 7 more than a strike's). It is over when the bodies touch,
when less than half an update at its top is left once braking, or 6
updates past its time */
struct sword_ease
{
	boolean braking;
	short count, duration;
	real contact, peak, speed, fall;
};

static struct
{
	long unit;
	long target;
	long until;          /* (the tick the dash gives up by) */
	boolean dashing;
	boolean lunged;      /* (the strike to come is a lunge's) */
	long hold_until;     /* (after a lunge: the tick a swing may start again) */
	long held;           /* (presses the hold took, for the log) */
	short short_ticks;   /* (the dash's ticks the strike overlaps) */
	boolean eased;       /* (the dash is Halo 2's ease, not the fixed step) */
	boolean by_trigger;  /* (the swing asked now is the fire button's, not the melee button's) */
	boolean plain;       /* (the strike to come is a Halo 3 hammer's melee button strike: no blast, no lunge) */
	struct sword_ease ease;
} sword[SWORD_PLAYERS];

static boolean sword_switch_on(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H2_SWORD") && !atoi(getenv("HALO_H2_SWORD")) ? 0 : 1;
	/* (a Halo 3 level's energy sword and gravity hammer are made with the same lunge values, h3_weapons.c: without
	this their fire button did nothing there, and neither lunged) */
	return answer == 1 && (h2_player_physics_level_fast() || h3_level_direct_loaded());
}

static boolean sword_logging(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H2_SWORD_LOG") && atoi(getenv("HALO_H2_SWORD_LOG")) ? 1 : 0;
	return answer == 1;
}

/* the unit's weapon in hand if it is a sword, else NONE */
static long sword_in_hand(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	long weapon_index;

	if (!unit || unit->unit.current_weapon_index == NONE)
		return NONE;
	weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	if (weapon_index == NONE ||
		!TEST_FLAG(weapon_definition_get(weapon_get(weapon_index)->definition_index)->weapon.flags, _weapon_melee_lunges_bit))
	{
		return NONE;
	}
	return weapon_index;
}

static long sword_slot(long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	long slot;

	if (!unit || unit->unit.player_index == NONE)
		return NONE;
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	return slot >= 0 && slot < SWORD_PLAYERS ? slot : NONE;
}

/* (h2_spec_play.c, a player's action as the update applies it - the
host's, for every player) the fire button of a sword in hand is its swing:
the melee button's control, the trigger's let go */
void h2_sword_player_action(long unit_index, void *player_action)
{
	struct player_action *action = (struct player_action *)player_action;
	boolean trigger = TEST_FLAG(action->control_flags, _unit_control_weapon_primary_trigger_bit) || action->primary_trigger > 0.0f;
	long slot;

	if (!sword_switch_on() || sword_in_hand(unit_index) == NONE)
		return;
	if ((slot = sword_slot(unit_index)) != NONE)
		sword[slot].by_trigger = trigger;
	/* (Halo 2's hold after a lunge: neither button swings the sword until it is up) */
	if (slot != NONE && sword[slot].unit == unit_index &&
		(long)game_time_get() < sword[slot].hold_until &&
		/* (one left from a game before this one, whose clock began again: none) */
		sword[slot].hold_until - (long)game_time_get() <= (long)(SWORD_LUNGE_HOLD_SECONDS * TICKS_PER_SECOND + 1.0f))
	{
		if (trigger || TEST_FLAG(action->control_flags, _unit_control_use_equipment_bit))
		{
			if (sword_logging() && !sword[slot].held++)
				platform_log("h2 sword %ld: a swing held back, %ld ticks of the lunge's hold left", (long)game_time_get(),
					sword[slot].hold_until - (long)game_time_get());
		}
		SET_FLAG(action->control_flags, _unit_control_use_equipment_bit, FALSE);
		SET_FLAG(action->control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
		action->primary_trigger = 0.0f;
		return;
	}
	if (trigger)
	{
		SET_FLAG(action->control_flags, _unit_control_use_equipment_bit, TRUE);
		SET_FLAG(action->control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
		action->primary_trigger = 0.0f;
	}
}

/* the enemy a lunge goes at - a living biped of another team on foot or
seated, within the lunge's range and angle of the aim, the nearest - and
its distance; NONE none */
static long sword_lunge_target(long biped_index, struct weapon_definition const *definition, real *distance)
{
	struct unit_datum *unit = unit_get(biped_index);
	struct object_iterator iterator;
	struct object_datum *other;
	long best = NONE;
	/* (a Halo 3 level: the original's sword lunges at a Spartan 2.6 units away and not at 2.7, its hammer at 1.8 and not
	at 1.9, between the two bodies' origins - 0.12 past the weapons' own 2.5 and 1.75) */
	real range = definition->weapon.port_lunge_range + (h3_level_direct_loaded() && definition->weapon.port_lunge_range > 0.0f ? 0.12f : 0.0f);
	real angle = definition->weapon.port_lunge_angle;
	real best_distance = range, cosine;
	real_point3d eye = unit->object.bounding_sphere_center;
	real_vector3d aim = unit->unit.aiming_vector;

	if (range <= 0.0f)
		return NONE;
	/* (an angle this engine's aim assist would call none: a narrow cone) */
	cosine = cosf(angle > 0.01f && angle < 1.5f ? angle : 0.2f);
	if (normalize3d(&aim) < 0.001f)
		return NONE;
	object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
	while ((other = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		real_vector3d to;
		real d, along;

		if (iterator.index == biped_index || TEST_FLAG(other->object.damage_flags, _object_dead_bit) ||
			!game_team_is_enemy(unit->object.owner_team_index, other->object.owner_team_index))
		{
			continue;
		}
		to.i = other->object.bounding_sphere_center.x - eye.x;
		to.j = other->object.bounding_sphere_center.y - eye.y;
		to.k = other->object.bounding_sphere_center.z - eye.z;
		d = magnitude3d(&to);
		along = dot_product3d(&to, &aim);
		/* (within the cone, or the aim's line through his body: the
		reticle on any part of him) */
		if (d < 0.001f || d >= best_distance || along <= 0.0f ||
			(along < d * cosine && d * d - along * along > other->object.bounding_sphere_radius * other->object.bounding_sphere_radius))
		{
			continue;
		}
		best = iterator.index;
		best_distance = d;
	}
	*distance = best_distance;
	return best;
}

/* a biped's body radius (its definition's; a Spartan's 0.19 where it has none) */
static real sword_body_radius(struct object_datum const *object)
{
	real radius = object->object.type == _object_type_biped ? biped_definition_get(object->definition_index)->biped.collision_radius : 0.0f;

	return radius > 0.01f ? radius : 0.19f;
}

static void sword_ease_start(struct sword_ease *ease, real gap, real contact)
{
	ease->peak = MAX(MIN(gap * SWORD_DASH_GAP_SHARE, SWORD_DASH_STEP), 0.001f);
	ease->duration = (short)(13.0f + MAX(gap - 3.0f * ease->peak, 0.0f) / ease->peak);
	ease->count = 0;
	ease->braking = FALSE;
	ease->speed = ease->fall = 0.0f;
	ease->contact = contact;
}

/* one update of the ease with GAP left between the bodies: the distance
it covers (*step); FALSE: it is over */
static boolean sword_ease_step(struct sword_ease *ease, real gap, real *step)
{
	*step = 0.0f;
	if (gap <= 0.002f || ease->count >= ease->duration + 6 || (ease->braking && gap < 0.5f * ease->peak))
		return FALSE;
	if (!ease->braking && (1.5f * (ease->speed - ease->peak / 3.0f) > gap || ease->duration - ease->count <= 4))
	{
		ease->braking = TRUE;
		ease->fall = MAX(ease->speed - SWORD_DASH_SLOW, SWORD_DASH_SLOW) * 0.25f;
	}
	if (ease->braking)
		ease->speed = MAX(ease->speed - ease->fall, 0.0f);
	else if (ease->count < 5)
		ease->speed = MIN(ease->speed + ease->peak / 3.0f, ease->peak);
	ease->count++;
	if (ease->speed <= 0.001f)
		return FALSE;
	*step = MIN(ease->speed, gap);
	return TRUE;
}

/* the updates the ease takes over GAP to a body that stands still */
static long sword_ease_ticks(real gap, real contact)
{
	struct sword_ease ease;
	real step;
	long ticks = 0;

	sword_ease_start(&ease, gap, contact);
	while (ticks < SWORD_MAXIMUM_DASH_TICKS && sword_ease_step(&ease, gap, &step))
	{
		gap -= step;
		ticks++;
	}
	return ticks;
}

/* (a Halo 3 level's gravity hammer swung at no one in its lunge's reach) how many updates sooner its blow comes */
#define HAMMER_PLAIN_SWING_SOONER 2

/* (h2_spec_play.c's hook in bipeds.c, a player's melee starting: its
countdown *ticks, the blow at *attack_tick) a sword's swing: with an enemy
in its lunge's reach and beyond a strike's, the dash to him first - the
countdown made longer by the dash's ticks, so the blow lands when he is
reached. TRUE: a sword's swing (the other melee rules left out) */
boolean h2_sword_melee_start(long biped_index, long weapon_index, char *ticks, char *attack_tick)
{
	struct weapon_definition const *definition;
	struct unit_datum *unit;
	long slot, target;
	real distance = 0.0f;
	long dash_ticks;

	if (!sword_switch_on() || weapon_index == NONE || weapon_index != sword_in_hand(biped_index) ||
		(slot = sword_slot(biped_index)) == NONE)
	{
		return FALSE;
	}
	unit = unit_get(biped_index);
	definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);
	if (sword[slot].unit != biped_index)
		sword[slot].hold_until = 0;
	sword[slot].unit = biped_index;
	sword[slot].dashing = FALSE;
	sword[slot].lunged = FALSE;
	sword[slot].target = NONE;
	/* (a Halo 3 level's gravity hammer struck with the melee button: Halo 3 gives the fire button's swing the weapon's
	lunge damage and its explosion, and the melee button's strike the weapon's first melee damage alone - 80 points, a
	Spartan's shield and 10 more, where the swing kills. HALO_H3_HAMMER_MELEE=0: every strike a swing, as before) */
	sword[slot].plain = h3_level_direct_loaded() && !sword[slot].by_trigger && definition->weapon.port_melee_area_damage != NONE &&
		definition->weapon.port_melee_area_damage != 0 && !(HALO_ENV_ONCE("HALO_H3_HAMMER_MELEE") && !atoi(HALO_ENV_ONCE("HALO_H3_HAMMER_MELEE")));
	if (sword[slot].plain)
	{
		if (sword_logging())
			platform_log("h2 sword %ld: the melee button's strike: no blast, no lunge", (long)game_time_get());
		/* (not a swing: the level's other melee rules take it) */
		return FALSE;
	}
	/* (no lunge with the battery gone, nor from a seat) */
	target = weapon_get(weapon_index)->weapon.age < 1.0f && unit->object.parent_object_index == NONE ?
		sword_lunge_target(biped_index, definition, &distance) : NONE;
	/* (Halo 2 lunges only at an enemy farther than a strike's reach, the
	two bodies' origins over 0.9 wu apart; nearer, a plain swing) */
	if (target != NONE && distance3d(&object_get(target)->object.position, &unit->object.position) <= SWORD_STRIKE_REACH)
	{
		if (sword_logging())
			platform_log("h2 sword %ld: swing, %08lx within a strike's reach (%.2f wu)", (long)game_time_get(),
				(unsigned long)target, distance3d(&object_get(target)->object.position, &unit->object.position));
		return TRUE;
	}
	if (target == NONE)
	{
		/* (a Halo 3 level's gravity hammer swung at no one: the original's swing bursts 4 updates after the trigger; this
		engine's swing strikes 6 after it, so its blow comes two updates sooner. The swing is as long as before) */
		if (h3_level_direct_loaded() && definition->weapon.port_melee_area_damage != NONE && definition->weapon.port_melee_area_damage != 0 &&
			*attack_tick + HAMMER_PLAIN_SWING_SOONER < *ticks)
		{
			*attack_tick = (char)(*attack_tick + HAMMER_PLAIN_SWING_SOONER);
		}
		if (sword_logging())
			platform_log("h2 sword %ld: swing, no one in reach (%.2f wu, %.2f rad), the blow in %d", (long)game_time_get(),
				definition->weapon.port_lunge_range, definition->weapon.port_lunge_angle, (int)(*ticks - *attack_tick));
		return TRUE;
	}
	sword[slot].target = target;
	sword[slot].lunged = TRUE;
	/* (no swing for 1.1 s from the lunge's start) */
	sword[slot].hold_until = (long)game_time_get() + (long)(SWORD_LUNGE_HOLD_SECONDS * TICKS_PER_SECOND + 0.5f);
	sword[slot].held = 0;
	dash_ticks = distance > SWORD_STRIKE_REACH ? (long)ceilf((distance - SWORD_STRIKE_REACH) / SWORD_DASH_STEP) : 0;
	/* (Halo 2: the dash is the melee physics' ease over the gap between
	the two bodies, level, with a sword's lunge's top speed - Kirk's Halo 2
	decompilation, the biped's melee physics mode. HALO_H2_SWORD_DASH_OLD=1:
	12 wu/s from the first update to a strike's reach, as before) */
	sword[slot].eased = FALSE;
	if (!h3_level_direct_loaded() && !HALO_ENV_ONCE("HALO_H2_SWORD_DASH_OLD"))
	{
		struct object_datum const *other = object_get(target);
		real dx = other->object.position.x - unit->object.position.x, dy = other->object.position.y - unit->object.position.y;
		real contact = sword_body_radius((struct object_datum const *)unit) + sword_body_radius(other);
		real gap = sqrtf(dx * dx + dy * dy) - contact;

		if (gap > 0.002f)
		{
			sword[slot].eased = TRUE;
			sword_ease_start(&sword[slot].ease, gap, contact);
			dash_ticks = sword_ease_ticks(gap, contact);
		}
		else
			dash_ticks = 0;
	}
	/* (a Halo 3 level: the blow lands when the original's does. Its sword strikes 7 updates after the trigger out to
	1.5 units and an update later for each half unit past that (8 at 2, 9 at 2.5, 10 at 2.6); its hammer 8 updates
	after it out to 1.6 units and 9 at 1.7 and 1.8. This engine's swing strikes 7 and 6 updates after the trigger) */
	if (h3_level_direct_loaded())
	{
		if (definition->weapon.port_melee_area_damage != NONE && definition->weapon.port_melee_area_damage != 0)
			dash_ticks = distance > 1.65f ? 3 : 2;
		else
			dash_ticks = distance > 1.55f ? (long)ceilf((distance - 1.55f) / 0.5f) : 0;
	}
	if (dash_ticks > SWORD_MAXIMUM_DASH_TICKS)
		dash_ticks = SWORD_MAXIMUM_DASH_TICKS;
	/* (Halo 2's lunge hands over to the strike once it is 0.15 s from
	him - 0.22 s when airborne for 0.18 s or more -, and the body keeps
	closing in during the strike (Kirk's Halo 2 decompilation, the melee
	action's update): the blow lands that much sooner. HALO_H2_LUNGE_END_OLD=1:
	the whole dash first, as before) */
	if (!HALO_ENV_ONCE("HALO_H2_LUNGE_END_OLD"))
	{
		struct biped_datum const *biped = (struct biped_datum const *)unit;
		long shorter = unit->object.type == _object_type_biped && TEST_FLAG(biped->biped.flags, _biped_airborne_bit) &&
			biped->biped.airborne_ticks >= 5 ? SWORD_LUNGE_SHORT_AIRBORNE_TICKS : SWORD_LUNGE_SHORT_TICKS;

		sword[slot].short_ticks = (short)MIN(shorter, dash_ticks);
		dash_ticks -= sword[slot].short_ticks;
	}
	else
		sword[slot].short_ticks = 0;
	if (dash_ticks > 0 && *ticks + dash_ticks < 127)
		*ticks = (char)(*ticks + dash_ticks);
	/* (after him until the blow, so it lands where he is now, not where
	he stood when the lunge began) */
	sword[slot].dashing = TRUE;
	sword[slot].until = (long)game_time_get() + (*ticks - *attack_tick) + 1;
	if (sword_logging())
		platform_log("h2 sword %ld: lunge at %08lx %.2f wu away: %ld ticks' dash (%d overlapped by the strike), the blow in %d",
			(long)game_time_get(), (unsigned long)target, distance, dash_ticks, (int)sword[slot].short_ticks, (int)(*ticks - *attack_tick));
	return TRUE;
}

/* (each tick of a Halo 2 level, before the objects move) the dashes: the
body carried toward its target at the dash's speed and kept at a strike's
reach until the blow */
void h2_sword_update(void)
{
	long slot, now = (long)game_time_get();

	if (!sword_switch_on())
		return;
	for (slot = 0; slot < SWORD_PLAYERS; slot++)
	{
		struct unit_datum *unit;
		struct object_datum *target;
		real_vector3d to;
		real d;

		if (!sword[slot].dashing)
			continue;
		unit = unit_try_and_get(sword[slot].unit);
		target = object_try_and_get(sword[slot].target);
		if (!unit || !target || now > sword[slot].until || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
			TEST_FLAG(target->object.damage_flags, _object_dead_bit) || unit->object.parent_object_index != NONE)
		{
			sword[slot].dashing = FALSE;
			continue;
		}
		to.i = target->object.position.x - unit->object.position.x;
		to.j = target->object.position.y - unit->object.position.y;
		to.k = target->object.position.z - unit->object.position.z;
		d = magnitude3d(&to);
		if (sword_logging())
			platform_log("h2 sword %ld: dash, %.2f wu from him, moving %.2f wu/s", now, d,
				sqrtf(unit->object.translational_velocity.i * unit->object.translational_velocity.i +
				unit->object.translational_velocity.j * unit->object.translational_velocity.j) * TICKS_PER_SECOND);
		/* (faced at him the whole way) */
		if (d > 0.001f)
		{
			real_vector3d aim = to;

			normalize3d(&aim);
			unit->unit.desired_aiming_vector = aim;
			unit->unit.desired_facing_vector = aim;
		}
		if (sword[slot].eased)
		{
			real dx = to.i, dy = to.j, level = sqrtf(dx * dx + dy * dy), step;
			boolean airborne = unit->object.type == _object_type_biped && TEST_FLAG(((struct biped_datum const *)unit)->biped.flags, _biped_airborne_bit);

			if (level < 0.01f || !sword_ease_step(&sword[slot].ease, level - sword[slot].ease.contact, &step))
			{
				/* (over: stopped where it ended, on the ground) */
				if (!airborne)
					unit->object.translational_velocity.i = unit->object.translational_velocity.j = 0.0f;
				sword[slot].dashing = FALSE;
				continue;
			}
			/* (+ what the ground's braking takes off it this update on foot: 0.32 wu/s an update, as the plain
			strike's lunge) */
			unit->object.translational_velocity.i = dx / level * (step + (airborne ? 0.0f : SWORD_GROUND_BRAKING));
			unit->object.translational_velocity.j = dy / level * (step + (airborne ? 0.0f : SWORD_GROUND_BRAKING));
			SET_FLAG(unit->object.flags, _object_at_rest_bit, FALSE);
			if (sword_logging())
				platform_log("h2 sword %ld: dash update %d: %.3f wu (%.1f wu/s), %.2f wu between the bodies%s", (long)now,
					(int)sword[slot].ease.count, step, step * 30.0f, level - sword[slot].ease.contact, sword[slot].ease.braking ? ", braking" : "");
			continue;
		}
		if (d <= SWORD_STRIKE_REACH)
		{
			unit->object.translational_velocity.i = unit->object.translational_velocity.j = 0.0f;
			continue;
		}
		{
			real step = MIN(SWORD_DASH_STEP, d - SWORD_STRIKE_REACH + 0.05f);

			unit->object.translational_velocity.i = to.i / d * step;
			unit->object.translational_velocity.j = to.j / d * step;
			if (to.k > 0.0f && unit->object.translational_velocity.k < to.k / d * step)
				unit->object.translational_velocity.k = to.k / d * step;
			SET_FLAG(unit->object.flags, _object_at_rest_bit, FALSE);
		}
	}
}

/* A Halo 3 level's gravity hammer: every swing of it bursts. The original
makes the hammer's explosion half a world unit in front of the one who
swings it, a little to the right and a third of a unit above the feet,
whether the swing met anything or not: a Spartan 2 units away loses 37
points to a swing that never touched him, one at 1.9 units 44. A body the
swing does meet takes the blast (80, its most) and then the hammer's own
hit, which kills a Spartan the blast has stripped. The one who swings
takes nothing from the blast.
HALO_H3_HAMMER_BLAST=0: the swing's own hit alone, as before */
#define HAMMER_BLAST_FORWARD 0.5f
#define HAMMER_BLAST_RIGHT 0.15f
#define HAMMER_BLAST_UP 0.33f

static void hammer_blast(long unit_index, long damage_effect_index)
{
	static int off = -1;
	struct unit_datum *unit = unit_get(unit_index);
	struct damage_data damage;
	real_vector3d forward = unit->unit.aiming_vector;
	real_point3d point = unit->object.position;
	boolean guarded;

	if (off < 0)
		off = getenv("HALO_H3_HAMMER_BLAST") && !atoi(getenv("HALO_H3_HAMMER_BLAST"));
	if (off || !h3_level_direct_loaded() || damage_effect_index == NONE || damage_effect_index == 0)
		return;
	forward.k = 0.0f;
	if (normalize3d(&forward) < 0.001f)
	{
		forward = unit->object.forward;
		forward.k = 0.0f;
		normalize3d(&forward);
	}
	point.x += forward.i * HAMMER_BLAST_FORWARD + forward.j * HAMMER_BLAST_RIGHT;
	point.y += forward.j * HAMMER_BLAST_FORWARD - forward.i * HAMMER_BLAST_RIGHT;
	point.z += HAMMER_BLAST_UP;
	damage_data_new(&damage, damage_effect_index);
	damage.location = unit->object.location;
	damage.owner_object_index = unit_index;
	damage.owner_team_index = unit->object.owner_team_index;
	damage.owner_player_index = unit->unit.player_index;
	damage.origin = point;
	damage.epicenter = point;
	damage.direction = forward;
	guarded = TEST_FLAG(unit->object.damage_flags, _object_cannot_take_damage_bit);
	SET_FLAG(unit->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
	area_of_effect_cause_damage(&damage, NONE);
	unit = unit_get(unit_index);
	SET_FLAG(unit->object.damage_flags, _object_cannot_take_damage_bit, guarded);
	if (sword_logging())
		platform_log("h3 hammer %ld: the swing's blast at %.3f %.3f %.3f", (long)game_time_get(), point.x, point.y, point.z);
}

/* (units.c, a player's strike: its damage effect so far, and whether it
met anything) a sword's: a lunge's blow its lunge damage where the weapon
has one, and a strike that met something takes its battery - the weapon's
age by its age a strike (the weapon's unused word, ten-thousandths:
h2_weapons.c) */
long h2_sword_strike_damage(long unit_index, long damage_effect_index, long *hit_object_index, boolean hit_surface)
{
	long weapon_index, slot;
	struct weapon_datum *weapon;
	struct weapon_definition const *definition;
	boolean lunged, hit = *hit_object_index != NONE || hit_surface;

	if (sword_logging())
		platform_log("h2 melee %ld: a blow%s, %s", (long)game_time_get(), hit ? " that met something" : "",
			damage_effect_index != NONE ? tag_get_name(damage_effect_index) : "no damage");
	if (!sword_switch_on() || network_game_distributed_client())
		return damage_effect_index;
	if ((weapon_index = sword_in_hand(unit_index)) == NONE)
	{
		/* (any other weapon's blow on a Halo 3 level lands on the one its strike went at: h2_spec_play.c) */
		if (*hit_object_index == NONE && h3_level_direct_loaded())
		{
			long h3_spec_melee_blow_target(long unit_index);

			*hit_object_index = h3_spec_melee_blow_target(unit_index);
			if (sword_logging() && *hit_object_index != NONE)
				platform_log("h2 melee %ld: the blow lands on the strike's target %08lx", (long)game_time_get(), (unsigned long)*hit_object_index);
		}
		return damage_effect_index;
	}
	weapon = weapon_get(weapon_index);
	definition = weapon_definition_get(weapon->definition_index);
	slot = sword_slot(unit_index);
	lunged = slot != NONE && sword[slot].unit == unit_index && sword[slot].lunged;
	/* (Halo 2: of two swords swung at each other the first blow kills, and
	the one it killed strikes nothing - his blow comes to nothing even in the
	update that killed him) */
	if (TEST_FLAG(unit_get(unit_index)->object.damage_flags, _object_dead_bit))
	{
		if (slot != NONE)
			sword[slot].lunged = sword[slot].dashing = FALSE;
		*hit_object_index = NONE;
		if (sword_logging())
			platform_log("h2 sword %ld: the blow of a swordsman killed first: none", (long)game_time_get());
		return damage_effect_index;
	}
	/* (a lunge's blow that the strike's short rays missed - he moved, or
	stood lower or higher - lands on him all the same while he is still
	within a strike's reach and a little) */
	if (lunged && *hit_object_index == NONE)
	{
		struct object_datum *target = object_try_and_get(sword[slot].target);
		struct unit_datum *unit = unit_get(unit_index);

		if (target && !TEST_FLAG(target->object.damage_flags, _object_dead_bit) &&
			distance3d(&target->object.position, &unit->object.position) <=
				SWORD_STRIKE_REACH + 0.6f + sword[slot].short_ticks * SWORD_DASH_STEP)
		{
			*hit_object_index = sword[slot].target;
			hit = TRUE;
		}
	}
	if (slot != NONE)
	{
		sword[slot].lunged = FALSE;
		sword[slot].dashing = FALSE;
	}
	if (hit && definition->weapon.unused5 > 0)
	{
		weapon->weapon.age = MIN(weapon->weapon.age + (real)definition->weapon.unused5 / 10000.0f, 1.0f);
	}
	if (sword_logging())
		platform_log("h2 sword %ld: %s blow%s, battery %.0f%%", (long)game_time_get(), lunged ? "a lunge's" : "a swing's", hit ? " that met something" : "",
			(1.0f - weapon->weapon.age) * 100.0f);
	/* (a Halo 3 level's gravity hammer: its blast, then its hit - the melee button's strike has no blast) */
	if (slot == NONE || sword[slot].unit != unit_index || !sword[slot].plain)
		hammer_blast(unit_index, definition->weapon.port_melee_area_damage);
	if (lunged && definition->weapon.port_lunge_damage != NONE && definition->weapon.port_lunge_damage != 0)
		return definition->weapon.port_lunge_damage;
	return damage_effect_index;
}
