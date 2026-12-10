/*
H3_SPEC_RULES.C

port: Halo 3's gameplay rules from the written Halo 3 behaviour specs
("spec h3/<file> <rule>": plain rules and numbers measured on the retail game; the spec files are not in this repository this round), one
function a rule, each citing its rule; built in the clean-room builder round
1.

On a Halo 3 level only (h3_spec_rules); HALO_H3_SPEC_RULES=0 turns every
rule here off (the level plays as before this round).

The rules here:
- damage that breaks the shield goes on to the body 1:1, at the body's own
  rate (spec h3/damage.md D-2, D-4; grenades.md X-3), except a rifle or
  pistol melee and the Banshee bomb, which stop at the shield (spec
  h3/animation-gameplay.md A-5; grenades.md X-3);
- an explosion's distance to a biped is measured to one point of its body:
  0.35 above its feet, 0.22 behind its origin (spec h3/grenades.md X-2);
- an explosion's damage on that distance: the high value to the inner
  radius, linear down to the low value at the outer radius, nothing beyond
  (spec h3/grenades.md section 1, X-1: this engine's own rule given the
  disc's values: damage minimum = low, both bounds = high, radii);
- a missile pod, Banshee bomb or Gauss explosion inside the body (within
  0.13 of the point) kills (spec h3/grenades.md X-4);
- multiplayer body regeneration: 90 ticks after the shield is full again,
  1/150 of the body a tick (spec h3/damage.md D-11); no falling damage in
  multiplayer (spec h3/damage.md D-16).
*/

#include "cseries.h"

#include "game/game_engine.h"
#include "objects/damage.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "h3_spec_rules.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

boolean halo3_mode_active(void);
boolean h3_level_direct_loaded(void);
void platform_log(char const *format, ...);

boolean h3_spec_rules(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_SPEC_RULES") && !atoi(getenv("HALO_H3_SPEC_RULES"));
	return !off && halo3_mode_active() && h3_level_direct_loaded();
}

boolean h3_spec_multiplayer(void)
{
	return h3_spec_rules() && game_engine_running();
}

/* ---------- damage kinds, by the made damage effect's name */

/* (h3_weapons.c names a weapon's made effects "h2\weapons\h3_<weapon> <part>") */
static boolean sr_named(long definition_index, char const *part)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;

	return name && strstr(name, part) != NULL;
}

/* spec h3/animation-gameplay.md A-5: a rifle-class (AR, BR, SMG, sniper,
shotgun, spike rifle ...) or pistol-class (magnum, plasma pistol, needler)
melee takes the whole shield and nothing more; the heavy ones (Spartan
laser, rocket launcher, gravity hammer) and the sword spill */
boolean h3_spec_damage_stops_at_shield(long definition_index)
{
	char const *name;
	size_t length;

	if (definition_index == NONE || !h3_spec_rules())
		return FALSE;
	name = tag_get_name(definition_index);
	if (!name)
		return FALSE;
	/* spec h3/grenades.md X-3: the Banshee bomb, no spill-over outside the body */
	if (strstr(name, "banshee") && strstr(name, "bomb"))
		return TRUE;
	length = strlen(name);
	if (strncmp(name, "h2\\weapons\\h3_", 14) || length < 6 || strcmp(name + length - 6, " melee"))
		return FALSE;
	return !strstr(name, "rocket_launcher") && !strstr(name, "spartan_laser") && !strstr(name, "gravity_hammer") &&
		!strstr(name, "energy_blade") && !strstr(name, "missile_pod") && !strstr(name, "brute_shot");
}

/* ---------- explosions */

/* spec h3/grenades.md X-2: the point of a biped an explosion's distance is
measured to: 0.35 above its feet, 0.22 behind its origin (the dummy facing
-x, origin x=24: explosions at 24.0/24.1/24.2/24.3 were 0.171/0.076/0.024/
0.124 away). A crouched biped's point no higher than its bounding centre.
Other objects: their bounding centre, as before. */
#define SR_POINT_HEIGHT 0.35f
#define SR_POINT_BEHIND 0.22f

void h3_spec_explosion_point(long object_index, real_point3d *point)
{
	struct object_datum *object = object_get(object_index);
	real fi = object->object.forward.i, fj = object->object.forward.j, f;

	*point = object->object.bounding_sphere_center;
	if (!h3_spec_rules() || object->object.type != _object_type_biped || object->object.parent_object_index != NONE)
		return;
	f = sqrtf(fi * fi + fj * fj);
	if (f > 0.01f)
	{
		fi /= f;
		fj /= f;
	}
	else
		fi = 1.0f, fj = 0.0f;
	point->x = object->object.position.x - fi * SR_POINT_BEHIND;
	point->y = object->object.position.y - fj * SR_POINT_BEHIND;
	point->z = MIN(object->object.position.z + SR_POINT_HEIGHT, object->object.bounding_sphere_center.z);
}

/* spec h3/grenades.md X-4: missile pod, Banshee bomb and Gauss explosions
inside the body (within ~0.13 of the point) kill a full Spartan */
#define SR_DIRECT_RADIUS 0.13f

boolean h3_spec_explosion_kills_inside(long definition_index, real distance)
{
	char const *name;

	if (distance > SR_DIRECT_RADIUS || definition_index == NONE || !h3_spec_rules())
		return FALSE;
	name = tag_get_name(definition_index);
	return name && (strstr(name, "missile_pod") || (strstr(name, "banshee") && strstr(name, "bomb")) ||
		strstr(name, "gauss"));
}

/* ---------- falls */

/* spec h3/damage.md D-16: multiplayer (Slayer defaults) takes no falling
damage (landings up to 11.4 wu/s did nothing) */
boolean h3_spec_no_falling_damage(void)
{
	return h3_spec_multiplayer();
}

/* (tests: HALO_H3_SPEC_LOG=1) an explosion's distance to an object, as measured */
void h3_spec_log_explosion(long object_index, long definition_index, real distance, real scale)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG"));
	if (log)
	{
		struct object_datum *object = object_get(object_index);

		platform_log("h3 spec: explosion %s on %lx: distance %.3f scale %.3f (forward %.2f %.2f, pos %.3f %.3f %.3f, centre %.3f %.3f %.3f)",
			tag_get_name(definition_index), (unsigned long)object_index, distance, scale, object->object.forward.i, object->object.forward.j,
			object->object.position.x, object->object.position.y, object->object.position.z, object->object.bounding_sphere_center.x,
			object->object.bounding_sphere_center.y, object->object.bounding_sphere_center.z);
	}
}

/* ---------- grenade fuses */

#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "game/game.h"
#include "items/projectiles.h"
#include "items/weapons.h"
#include "items/projectile_definitions.h"
#include "memory/data.h"

extern struct game_globals *global_game_globals;

/* (projectiles.c's own flag bits) */
#define SR_PROJECTILE_COLLIDED_ONCE_BIT 2
#define SR_PROJECTILE_ATTACHED_BIT 3
#define SR_PROJECTILE_COUNTING_DOWN_BIT 5

/* spec h3/grenades.md X-8: a frag detonates 14 ticks after it first touches
anything, however long it flew; X-9: a plasma grenade 27 ticks after it
sticks to a unit, 31 after it first touches the ground (1 sample); the
spike grenade (X-10, 19-23 ticks after sticking) keeps its own timer (0.65
s, 20 ticks) */
#define SR_FRAG_FUSE 14
#define SR_PLASMA_UNIT_FUSE 27
#define SR_PLASMA_GROUND_FUSE 31
#define SR_MAXIMUM_GRENADES 64

static struct
{
	long object[SR_MAXIMUM_GRENADES];
	long contact_tick[SR_MAXIMUM_GRENADES];
	long detonate_tick[SR_MAXIMUM_GRENADES];
	short kind[SR_MAXIMUM_GRENADES];
} sr_nades;

static short sr_grenade_kind(long definition_index)
{
	struct game_globals *globals = global_game_globals;
	long k;

	if (!globals)
		return NONE;
	for (k = 0; k < globals->grenades.count && k < 2; k++)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade);

		if (grenade && grenade->projectile.index == definition_index)
			return (short)k;
	}
	return NONE;
}

static int sr_fuse_log = -1;

/* spec h3/grenades.md X-7: a thrown grenade falls under 3.64 wu/s per
second (vertical speed -0.18 -> -4.43 over 35 ticks); written into each
grenade kind's projectile once a level (its own scale times this engine's
gravity was 0.9 x 4.17 = 3.75) */
#define SR_GRENADE_GRAVITY 3.64f

static void sr_grenade_gravity(void)
{
	extern unsigned long halo_map_generation;
	extern real global_gravity;
	static unsigned long done = ~0UL;
	struct game_globals *globals = global_game_globals;
	long k;

	if (done == halo_map_generation || !globals || global_gravity <= 0.0f)
		return;
	done = halo_map_generation;
	for (k = 0; k < globals->grenades.count && k < 4; k++)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade);
		struct projectile_definition *definition;

		if (!grenade || grenade->projectile.index == NONE)
			continue;
		definition = (struct projectile_definition *)tag_get('proj', grenade->projectile.index);
		definition->projectile.air_gravity_scale = SR_GRENADE_GRAVITY / (TICKS_PER_SECOND * TICKS_PER_SECOND) / global_gravity;
		if (sr_fuse_log)
			platform_log("h3 spec: grenade %ld (%s) gravity scale %.4f", k, tag_get_name(grenade->projectile.index),
				definition->projectile.air_gravity_scale);
	}
}

void h3_spec_grenades_update(void)
{
	struct object_iterator iterator;
	struct projectile_datum *projectile;
	long tick = (long)game_time_get(), i;
	boolean seen[SR_MAXIMUM_GRENADES];

	if (!h3_spec_rules())
		return;
	if (sr_fuse_log < 0)
		sr_fuse_log = getenv("HALO_H3_SPEC_LOG") && atoi(getenv("HALO_H3_SPEC_LOG"));
	sr_grenade_gravity();
	/* (review B5: a revert - time going back - or a new level forgets the
	fuses; a grenade restored by a checkpoint counts from its next contact) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long generation = ~0UL;
		static long last_tick = -1;

		if (generation != halo_map_generation || tick < last_tick)
			memset(&sr_nades, 0, sizeof(sr_nades));
		generation = halo_map_generation;
		last_tick = tick;
	}
	for (i = 0; i < SR_MAXIMUM_GRENADES; i++)
		seen[i] = FALSE;
	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((projectile = (struct projectile_datum *)object_iterator_next(&iterator)) != NULL)
	{
		short kind = sr_grenade_kind(projectile->definition_index);
		long slot = NONE, free_slot = NONE;
		boolean attached, collided;

		if (kind == NONE)
			continue;
		for (i = 0; i < SR_MAXIMUM_GRENADES && slot == NONE; i++)
		{
			if (sr_nades.object[i] == iterator.index)
				slot = i;
			else if (free_slot == NONE && sr_nades.object[i] == 0)
				free_slot = i;
		}
		if (slot == NONE)
		{
			if (free_slot == NONE)
				continue;
			slot = free_slot;
			sr_nades.object[slot] = iterator.index;
			sr_nades.contact_tick[slot] = NONE;
			sr_nades.detonate_tick[slot] = NONE;
			sr_nades.kind[slot] = kind;
		}
		seen[slot] = TRUE;
		attached = TEST_FLAG(projectile->projectile.flags, SR_PROJECTILE_ATTACHED_BIT);
		collided = TEST_FLAG(projectile->projectile.flags, SR_PROJECTILE_COLLIDED_ONCE_BIT);
		/* (held in the thrower's hand: its parent is the thrower, not yet thrown) */
		if (sr_nades.contact_tick[slot] == NONE && (collided || (attached && projectile->object.parent_object_index != NONE)))
		{
			struct object_datum *parent = projectile->object.parent_object_index != NONE ?
				object_try_and_get(projectile->object.parent_object_index) : NULL;
			boolean on_unit = attached && parent && TEST_FLAG(_object_mask_unit, parent->object.type);

			sr_nades.contact_tick[slot] = tick;
			/* (this runs after the tick's projectile updates: the timer filled
			on tick D-1 detonates it in its update on tick D) */
			sr_nades.detonate_tick[slot] = tick - 1 + (kind == 0 ? SR_FRAG_FUSE : on_unit ? SR_PLASMA_UNIT_FUSE : SR_PLASMA_GROUND_FUSE);
			if (sr_fuse_log)
				platform_log("h3 spec: grenade %lx kind %d first contact at %ld (%s): detonates at %ld", (unsigned long)iterator.index,
					(int)kind, tick, on_unit ? "stuck to a unit" : attached ? "stuck" : "touched", sr_nades.detonate_tick[slot]);
		}
		if (sr_nades.detonate_tick[slot] == NONE)
			continue;
		if (tick >= sr_nades.detonate_tick[slot])
		{
			/* (its own timer full and armed: it detonates in its own update) */
			projectile->projectile.detonation_timer = 1.0f;
			projectile->projectile.arming_time = 1.0f;
			SET_FLAG(projectile->projectile.flags, SR_PROJECTILE_COUNTING_DOWN_BIT, TRUE);
		}
		else
		{
			/* (its own timer held back until then) */
			projectile->projectile.detonation_timer = 0.0f;
		}
	}
	for (i = 0; i < SR_MAXIMUM_GRENADES; i++)
	{
		if (!seen[i] && sr_nades.object[i] != 0)
		{
			if (sr_fuse_log && sr_nades.contact_tick[i] != NONE)
				platform_log("h3 spec: grenade %lx gone at %ld (%ld after its first contact)", (unsigned long)sr_nades.object[i], tick,
					tick - sr_nades.contact_tick[i]);
			sr_nades.object[i] = 0;
		}
	}
}

/* ---------- semi-automatic and burst weapons: the fastest a shot follows
the last (spec h3/weapons.md section 1, W-2, W-3: the player tapping as
fast as the game takes it; automatic weapons keep their own rate) */

static struct sr_weapon_interval
{
	char const *name;
	short ticks;
	short burst;
} const sr_weapon_intervals[] =
{
	{ "h3_battle_rifle", 14, 3 },   /* W-3: a 3-round burst a pull (2 ticks apart: its own rate), the next burst 14 (-16) ticks after the last one's first round */
	{ "h3_magnum", 14, 1 },
	{ "h3_sniper_rifle", 24, 1 },
	{ "h3_shotgun", 32, 1 },
	{ "h3_brute_shot", 12, 1 },
	{ "h3_rocket_launcher", 34, 1 },
	{ "h3_missile_pod", 16, 1 },
	{ "h3_plasma_pistol", 4, 1 },
};

#define SR_MAXIMUM_WEAPONS 64

static struct
{
	long weapon[SR_MAXIMUM_WEAPONS];
	long last_start[SR_MAXIMUM_WEAPONS];
	short pending[SR_MAXIMUM_WEAPONS];
	long holder[SR_MAXIMUM_WEAPONS];        /* (build round 2: the unit that pulled; a burst ends with it) */
	long pending_tick[SR_MAXIMUM_WEAPONS];  /* (the last round of the burst) */
	long next;
	unsigned long generation;
	long last_tick;
} sr_weapons;

/* (build round 2, review B3/B5: a new level or a revert - time going back -
forgets every weapon's pace and pending burst: nothing carried into a
checkpoint's past or another game) */
static void sr_weapons_validate(void)
{
	extern unsigned long halo_map_generation;
	long now = (long)game_time_get();

	if (sr_weapons.generation != halo_map_generation || now < sr_weapons.last_tick)
	{
		memset(sr_weapons.weapon, 0, sizeof(sr_weapons.weapon));
		memset(sr_weapons.pending, 0, sizeof(sr_weapons.pending));
		sr_weapons.generation = halo_map_generation;
	}
	sr_weapons.last_tick = now;
}

/* (review B4: these intervals and bursts are the player's - spec
h3/weapons.md measures the player; the AI fires by spec h3/ai-model.md
AM-7, h3_spec_ai.c) the weapon's holder when a player's unit holds it */
static long sr_player_holder(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	struct unit_datum *unit;

	if (!weapon || weapon->object.parent_object_index == NONE ||
		!(unit = (struct unit_datum *)object_try_and_get(weapon->object.parent_object_index)) ||
		!TEST_FLAG(_object_mask_unit, unit->object.type) || unit->unit.player_index == NONE)
	{
		return NONE;
	}
	return weapon->object.parent_object_index;
}

/* (review B3) a pending burst ends when its weapon changes holder or is
dropped, reloads or runs dry, or no round followed for 6 ticks */
static void sr_burst_check(long i, long weapon_index)
{
	struct weapon_datum *weapon = (struct weapon_datum *)object_try_and_get(weapon_index);
	long now = (long)game_time_get();

	if (sr_weapons.pending[i] <= 0)
		return;
	if (!weapon || sr_player_holder(weapon_index) != sr_weapons.holder[i] || weapon->weapon.magazines[0].state != 0 ||
		weapon->weapon.magazines[0].rounds_loaded <= 0 || now - sr_weapons.pending_tick[i] > 6 || now < sr_weapons.pending_tick[i])
	{
		sr_weapons.pending[i] = 0;
	}
}

static short sr_weapon_burst = 1;

static short sr_weapon_interval(long weapon_index)
{
	struct object_datum *weapon = object_try_and_get(weapon_index);
	char const *name = weapon ? tag_get_name(weapon->definition_index) : NULL;
	long i;

	if (!name || strncmp(name, "h2\\weapons\\h3_", 14))
		return 0;
	for (i = 0; i < (long)NUMBEROF(sr_weapon_intervals); i++)
	{
		if (!strcmp(name + 11, sr_weapon_intervals[i].name))
		{
			sr_weapon_burst = sr_weapon_intervals[i].burst;
			return sr_weapon_intervals[i].ticks;
		}
	}
	return 0;
}

boolean h3_spec_player_may_fire(long weapon_index);

boolean h3_spec_weapon_may_fire(long weapon_index)
{
	short interval;
	long i, now;

	/* (build round 2, h3_spec_player.c: after a throw or a switch) */
	if (h3_spec_rules() && !h3_spec_player_may_fire(weapon_index))
		return FALSE;
	if (!h3_spec_rules() || (interval = sr_weapon_interval(weapon_index)) <= 0)
		return TRUE;
	if (sr_player_holder(weapon_index) == NONE)
	{
		/* (review B4: an AI's weapon keeps the AI's rules, h3_spec_ai.c) */
		static long logged[8];
		struct object_datum *w = object_try_and_get(weapon_index);
		long k;

		if (sr_fuse_log > 0 && w && w->object.parent_object_index != NONE)
		{
			for (k = 0; k < 8 && logged[k] && logged[k] != w->definition_index + 1; k++)
				;
			if (k < 8 && !logged[k])
			{
				logged[k] = w->definition_index + 1;
				platform_log("h3 spec: %s held by a non-player unit fires: the player's interval/burst rules not applied",
					tag_get_name(w->definition_index));
			}
		}
		return TRUE;
	}
	sr_weapons_validate();
	now = (long)game_time_get();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] == weapon_index)
		{
			sr_burst_check(i, weapon_index);
			return sr_weapons.pending[i] > 0 || now - sr_weapons.last_start[i] >= interval || now < sr_weapons.last_start[i];
		}
	}
	return TRUE;
}

boolean h3_spec_weapon_burst_pending(long weapon_index)
{
	long i;

	if (!h3_spec_rules())
		return FALSE;
	sr_weapons_validate();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] == weapon_index)
		{
			sr_burst_check(i, weapon_index);
			return sr_weapons.pending[i] > 0;
		}
	}
	return FALSE;
}

void h3_spec_weapon_fired(long weapon_index)
{
	long i, now = (long)game_time_get();

	if (!h3_spec_rules() || sr_player_holder(weapon_index) == NONE || sr_weapon_interval(weapon_index) <= 0)
		return;
	sr_weapons_validate();
	for (i = 0; i < SR_MAXIMUM_WEAPONS; i++)
	{
		if (sr_weapons.weapon[i] == weapon_index)
			break;
	}
	if (i == SR_MAXIMUM_WEAPONS)
	{
		i = sr_weapons.next++ % SR_MAXIMUM_WEAPONS;
		sr_weapons.weapon[i] = weapon_index;
		sr_weapons.pending[i] = 0;
	}
	sr_burst_check(i, weapon_index);
	if (sr_weapons.pending[i] > 0)
		sr_weapons.pending[i]--;
	else
	{
		/* (a new shot or burst: its first round) */
		sr_weapons.last_start[i] = now;
		sr_weapons.pending[i] = (short)(sr_weapon_burst - 1);
		sr_weapons.holder[i] = sr_player_holder(weapon_index);
	}
	sr_weapons.pending_tick[i] = now;
}

/* ---------- campaign falls (spec h3/damage.md D-17: no damage landing at
up to 8.03 wu/s, 18.4 points (shield) at 9.00, a kill by 9.45 - the 13-wu
drop).

Review B8 (build round 2): the disc's falling block stays as the level's
loader wrote it (harmful 6..10, deadly 14: speeds 6.21 / 8.01 / 9.48 wu/s)
and every other biped (the AI) lands under it as before - kept out of this
rule. What the port got wrong is which of those speeds bound a player's
damage: Halo CE's meaning (damage from the first to the second) gave 7.53
wu/s 100.8 points. For a player on a campaign level the damage here runs
from the disc's second speed (8.01: none at 8.03 is then the spec's) to its
third (9.48: the deadly fall, the "distance" effect, a kill), linear between,
with the fall's effect made linear from 0 for that one hit (and put back):
18.4 points at 9.00 is scale 0.673 of 27.3 (INFERRED: one sample) */
#define SR_FALL_POINTS 27.3f

struct sr_falling_damage
{
	long unused0[2];
	real distance_lower, distance_upper;
	struct tag_reference falling_damage;
	long unused1[2];
	real maximum_distance;
	struct tag_reference distance_damage;
	struct tag_reference references[4];
	long unused7c[4];
	real runtime_maximum_falling_velocity;
	real runtime_minimum_damage_velocity;
	real runtime_maximum_damage_velocity;
};

static void sr_falls(void)
{
	extern unsigned long halo_map_generation;
	static unsigned long done = ~0UL;
	struct game_globals *globals = global_game_globals;
	struct sr_falling_damage *f;

	if (done == halo_map_generation || !globals || globals->falling_damage.count < 1 || h3_spec_multiplayer())
		return;
	done = halo_map_generation;
	f = TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0, struct sr_falling_damage);
	if (sr_fuse_log)
		platform_log("h3 spec: campaign falls: the disc's distances %.2f / %.2f: a player's damage from %.2f wu/s, a kill at %.2f",
			f->distance_upper, f->maximum_distance, f->runtime_maximum_damage_velocity * TICKS_PER_SECOND,
			f->runtime_maximum_falling_velocity * TICKS_PER_SECOND);
}

/* (bipeds.c biped_falling_damage: TRUE when the landing was handled here) */
boolean h3_spec_player_fall(long biped_index, real collision_velocity, boolean immune)
{
	struct game_globals *globals = global_game_globals;
	struct unit_datum *unit = (struct unit_datum *)object_get(biped_index);
	struct sr_falling_damage *f;
	struct damage_data damage;
	real lower, upper;

	if (!h3_spec_rules() || h3_spec_multiplayer() || unit->unit.player_index == NONE || !globals || globals->falling_damage.count < 1)
		return FALSE;
	f = TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0, struct sr_falling_damage);
	lower = f->runtime_maximum_damage_velocity;
	upper = f->runtime_maximum_falling_velocity;
	if (lower <= 0.0f || upper <= lower)
		return FALSE;
	if (immune || collision_velocity <= lower)
		return TRUE;
	if (collision_velocity >= upper)
	{
		if (f->distance_damage.index == NONE)
			return FALSE;
		damage_data_new(&damage, f->distance_damage.index);
		object_cause_damage(&damage, biped_index, NONE, NONE, NONE, NULL);
	}
	else
	{
		struct damage_effect_definition *d;
		struct damage_definition saved;

		if (f->falling_damage.index == NONE)
			return FALSE;
		d = damage_effect_definition_get(f->falling_damage.index);
		saved = d->damage;
		d->damage.damage_minimum = 0.0f;
		d->damage.damage_lower_bound = d->damage.damage_upper_bound = SR_FALL_POINTS;
		d->damage.material_modifiers[_material_cyborg_energy_shield] = 1.0f;
		d->damage.material_modifiers[_material_cyborg] = 1.0f;
		damage_data_new(&damage, f->falling_damage.index);
		damage.scale = (collision_velocity - lower) / (upper - lower);
		object_cause_damage(&damage, biped_index, NONE, NONE, NONE, NULL);
		d->damage = saved;
	}
	if (sr_fuse_log)
		platform_log("h3 spec: player fall %lx at %.2f wu/s: %s", (unsigned long)biped_index, collision_velocity * TICKS_PER_SECOND,
			collision_velocity >= upper ? "deadly" : "scaled");
	return TRUE;
}

void h3_spec_level_update(void)
{
	if (!h3_spec_rules())
		return;
	sr_falls();
}
