/*
H3_SPEC_PHYSICS.C

port: Halo 3's movement and flight physics from the written Halo 3 behaviour
specs ("spec h3/physics.md P-n", "spec h3/animation.md AN-n"), built in the
clean-room builder round 7 from the spec files only. On a Halo 3 level only
(h3_spec_rules(): HALO_H3_SPEC_RULES=0 turns every rule here off too).

Each rule group has its own switch: HALO_H3_PHYS_<GROUP>=0 off, =1 on;
HALO_H3_SPEC_PHYSICS=0 turns the whole round off; HALO_H3_PHYS_LOG=1 logs.
Groups and defaults are in ph_groups below (ON by default only when its
proof passed on the round's committed binary: work notes, not the spec):
stick (P-6), steps (P-7, h3_anim.c's cycles), landing (P-5, AN-43), blast
(P-10, P-11), bodies (P-12, OFF), nadegrav (P-20), flight (P-21), bounce
and fuse (P-23), cannon (P-15), deaths (AN-46, AN-47's h_kill).

Already true before this round (measured, nothing changed): P-1 gravity
4.1712594 for units (h3_gameplay.c), P-2 the jump (3.08, apex 1.085 after
22 updates), P-3 air control (0.035 wu/s per update toward the stick's
target), P-4 crouch in the air (+0.225 over 6 updates, apex 1.31), P-15's
main cannons (the disc's phantom: 5 updates to 11.0 at 48 deg).
*/

#include "cseries.h"

#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/projectiles.h"
#include "items/projectile_definitions.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/object_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "h3_spec_rules.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

/* ---------- switches */

enum
{
	PH_STICK,       /* P-6: the stick in fifteenths, dead zone 7849 */
	PH_STEPS,       /* P-7: walk share / rate per stick step (h3_anim.c's cycles) */
	PH_LANDING,     /* P-5, AN-43: the landing after a fall */
	PH_BLAST,       /* P-10, P-11: blasts on living units */
	PH_BODIES,      /* P-12: dead bodies thrown by blasts */
	PH_NADEGRAV,    /* P-20: thrown grenades fall at 0.9 x gravity (3.754) */
	PH_FLIGHT,      /* P-21: speed by distance along the flight */
	PH_BOUNCE,      /* P-23: a grenade's contact keeps 35-50 % along the surface */
	PH_FUSE,        /* P-23: plasma / spike grenades count from rest */
	PH_CANNON,      /* P-15: man cannons */
	PH_DEATHS,      /* AN-46 / AN-47: a Spartan's death by the side hit, h_kill = blast death */
	NUMBER_OF_PH_GROUPS
};

static struct
{
	char const *name;
	char const *variable;
	boolean on_by_default;
} const ph_groups[NUMBER_OF_PH_GROUPS] =
{
	{ "stick", "HALO_H3_PHYS_STICK", TRUE },
	{ "steps", "HALO_H3_PHYS_STEPS", TRUE },
	{ "landing", "HALO_H3_PHYS_LANDING", TRUE },
	{ "blast", "HALO_H3_PHYS_BLAST", TRUE },
	{ "bodies", "HALO_H3_PHYS_BODIES", FALSE },
	{ "nadegrav", "HALO_H3_PHYS_NADEGRAV", TRUE },
	{ "flight", "HALO_H3_PHYS_FLIGHT", TRUE },
	{ "bounce", "HALO_H3_PHYS_BOUNCE", TRUE },
	{ "fuse", "HALO_H3_PHYS_FUSE", TRUE },
	{ "cannon", "HALO_H3_PHYS_CANNON", TRUE },
	{ "deaths", "HALO_H3_PHYS_DEATHS", TRUE },
};

static int ph_log_level = -1;

static int ph_log(void)
{
	if (ph_log_level < 0)
		ph_log_level = getenv("HALO_H3_PHYS_LOG") ? atoi(getenv("HALO_H3_PHYS_LOG")) : 0;
	return ph_log_level;
}

static boolean ph_on(int group)
{
	static signed char state[NUMBER_OF_PH_GROUPS];
	static int all = -1;

	if (all < 0)
	{
		int g;

		all = !(getenv("HALO_H3_SPEC_PHYSICS") && !atoi(getenv("HALO_H3_SPEC_PHYSICS")));
		for (g = 0; g < NUMBER_OF_PH_GROUPS; g++)
		{
			char const *value = getenv(ph_groups[g].variable);

			state[g] = value ? (atoi(value) != 0) : ph_groups[g].on_by_default;
			platform_log("h3 phys: %s %s%s", ph_groups[g].name, all && state[g] ? "on" : "off", value ? " (set)" : "");
		}
	}
	return all && state[group] && h3_spec_rules();
}

/* (h3_anim.c) whether the per-step walk/run table P-7 drives the cycles */
boolean h3_phys_steps(void)
{
	return ph_on(PH_STEPS);
}

/* ---------- P-6: the stick */

/* spec h3/physics.md P-6: the dead zone d = 7849 of 32767 (fixed on each
axis by input_xbox.c's dead range; this game's own was 9000) */
#define PH_DEAD 7849
#define PH_DEAD_FRACTION (7849.0f / 32767.0f)

/* (input_xbox.c) the left stick's dead range on a Halo 3 level */
short h3_phys_left_stick_dead_range(short fallback)
{
	return ph_on(PH_STICK) ? (short)PH_DEAD : fallback;
}

/* P-6's measured diagonal row (forward-right, stick length -> wu/s) */
static real ph_diagonal_speed(real s)
{
	static real const length[] = { PH_DEAD_FRACTION, 12000.0f / 32767.0f, 16000.0f / 32767.0f, 20000.0f / 32767.0f,
		26000.0f / 32767.0f, 1.0f };
	static real const speed[] = { 0.0f, 0.207f, 0.636f, 1.061f, 1.908f, 2.244f };
	int i;

	if (s <= length[0])
		return 0.0f;
	for (i = 1; i < (int)NUMBEROF(length); i++)
	{
		if (s <= length[i])
			return speed[i - 1] + (speed[i] - speed[i - 1]) * (s - length[i - 1]) / (length[i] - length[i - 1]);
	}
	return speed[NUMBEROF(speed) - 1];
}

/* (player_control.c, a gamepad's throttle: forward, left; each axis already
past the dead range above) spec h3/physics.md P-6: the target speed is the
full speed x round(15 x (s - d) / (1 - d)) / 15, s the stick's length; the
diagonals follow P-6's measured row (between an axis and the diagonal: by
|sin 2 angle| - INFERRED, only the axes and the 45 deg line were measured) */
void h3_phys_throttle(real_vector2d *throttle)
{
	real raw_i, raw_j, s, q, angle, w, axis_speed, diagonal_speed, f_speed, s_speed, ratio;

	if (!ph_on(PH_STICK) || (throttle->i == 0.0f && throttle->j == 0.0f))
		return;
	/* (input_abstraction.c stretched the stick's square onto the disc: 1 / max(|sin|, |cos|) - undone) */
	{
		real a = atan2f(throttle->j, throttle->i);
		real stretch = MAX(fabsf(sinf(a)), fabsf(cosf(a)));

		throttle->i *= stretch;
		throttle->j *= stretch;
	}
	/* (the stick's own value back from past the dead range) */
	raw_i = throttle->i == 0.0f ? 0.0f : (throttle->i > 0.0f ? 1.0f : -1.0f) * (fabsf(throttle->i) * (1.0f - PH_DEAD_FRACTION) + PH_DEAD_FRACTION);
	raw_j = throttle->j == 0.0f ? 0.0f : (throttle->j > 0.0f ? 1.0f : -1.0f) * (fabsf(throttle->j) * (1.0f - PH_DEAD_FRACTION) + PH_DEAD_FRACTION);
	s = sqrtf(raw_i * raw_i + raw_j * raw_j);
	if (s > 1.0f)
		s = 1.0f;
	q = floorf(15.0f * (s - PH_DEAD_FRACTION) / (1.0f - PH_DEAD_FRACTION) + 0.5f) / 15.0f;
	q = PIN(q, 0.0f, 1.0f);
	angle = atan2f(raw_j, raw_i);
	throttle->i = q * cosf(angle);
	throttle->j = q * sinf(angle);
	w = fabsf(sinf(2.0f * angle));
	if (q <= 0.0f || w < 0.001f)
		return;
	/* (the speeds this game gives a throttle: bipeds.c's player block - 2.25 forward, 2 back and sideways) */
	f_speed = 2.25f;
	s_speed = 2.0f;
	axis_speed = sqrtf(throttle->i * f_speed * throttle->i * f_speed + throttle->j * s_speed * throttle->j * s_speed);
	diagonal_speed = ph_diagonal_speed(s);
	if (axis_speed < 0.001f)
		return;
	ratio = ((1.0f - w) * axis_speed + w * diagonal_speed) / axis_speed;
	throttle->i *= ratio;
	throttle->j *= ratio;
}

/* (player_control.c: a throttle longer than this is cut to 1, squared) P-6's
diagonal row runs to 2.244 wu/s, 1.054 of the throttle the axes give */
real h3_phys_throttle_most(void)
{
	return ph_on(PH_STICK) ? 1.06f * 1.06f : 1.0f;
}

/* (bipeds.c: a throttle under 0.1 is no throttle) the first fifteenth (0.067) moves a
Halo 3 player (P-6: stick 9000 -> 0.146 wu/s) */
boolean h3_phys_small_throttle(long biped_index, real magnitude)
{
	struct unit_datum *unit;

	if (magnitude < 0.5f / 15.0f || !ph_on(PH_STICK))
		return FALSE;
	unit = (struct unit_datum *)object_try_and_get(biped_index);
	return unit && unit->unit.player_index != NONE;
}

/* ---------- units: per biped state */

enum { PH_UNITS = 64 };

static struct
{
	long unit[PH_UNITS];
	boolean jumped[PH_UNITS];        /* airborne by its own jump */
	short lock[PH_UNITS];            /* P-5: updates the stick is still ignored */
	long lock_tick[PH_UNITS];
} ph_units;

static long ph_slot(long unit_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (PH_UNITS - 1);

	if (ph_units.unit[slot] != unit_index)
	{
		ph_units.unit[slot] = unit_index;
		ph_units.jumped[slot] = FALSE;
		ph_units.lock[slot] = 0;
		ph_units.lock_tick[slot] = NONE;
	}
	return slot;
}

/* (bipeds.c biped_jump, a jump made) */
void h3_phys_jumped(long biped_index)
{
	if (!h3_level_direct_loaded())
		return;
	ph_units.jumped[ph_slot(biped_index)] = TRUE;
}

/* (bipeds.c biped_start_landing, its landing speed in wu a tick) spec
h3/physics.md P-5 / animation.md AN-43: a player landing from a fall (not
his own jump) has the stick ignored for 1 update at 4.0 wu/s, 2 at 4.4, 3
from 5.2 (the disc's hard landing from 3.8, 0.1 s), ground friction 0.32 a
update meanwhile (h3_phys_movement), land_hard for an update (the engine's
hard landing, 2 updates of its counter), then
idle (h3_phys_landing_over); a jump's landing nothing at all (P-2: no slow-down). The edges
between the measured speeds are INFERRED: 3.8 / 4.2 / 4.8. TRUE: the
engine's own landing is not started */
boolean h3_phys_landing(long biped_index, real landing_velocity)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(biped_index);
	long slot;
	real v = landing_velocity * TICKS_PER_SECOND;
	short lock;
	boolean jumped;

	if (!biped || biped->unit.player_index == NONE || !ph_on(PH_LANDING))
		return FALSE;
	slot = ph_slot(biped_index);
	/* (the ground's own contacts call again every update: a landing's lock runs out first) */
	if (ph_units.lock[slot] > 0 && ph_units.lock_tick[slot] != NONE && (long)game_time_get() - ph_units.lock_tick[slot] <= ph_units.lock[slot])
		return TRUE;
	/* (standing or walking on the ground: no landing) */
	if (v < 1.0f && !ph_units.jumped[slot])
		return TRUE;
	jumped = ph_units.jumped[slot];
	ph_units.jumped[slot] = FALSE;
	lock = jumped || v < 3.8f ? 0 : v < 4.2f ? 1 : v < 4.8f ? 2 : 3;
	ph_units.lock[slot] = lock;
	ph_units.lock_tick[slot] = (long)game_time_get();
	if (lock > 0)
	{
		biped->biped.landing = 1;
		biped->biped.landing_recovery_counter = 0;
		biped->biped.landing_recovery_time = 2;
	}
	else
	{
		biped->biped.landing = NONE;
	}
	if (ph_log())
		platform_log("h3 phys %ld: %lx lands at %.2f wu/s (%s): stick off %d updates", (long)game_time_get(), (unsigned long)biped_index, v,
			jumped ? "its jump" : "a fall", (int)lock);
	return TRUE;
}

/* (bipeds.c biped_update_landing, the engine's landing just over) AN-43:
after land_hard the base plays idle for an update (the engine's own
choice there is land_soft), then the move cycle if the stick is held */
boolean h3_phys_landing_over(long biped_index)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(biped_index);
	long slot;

	if (!biped || biped->unit.player_index == NONE || !ph_on(PH_LANDING))
		return FALSE;
	slot = ph_slot(biped_index);
	return ph_units.lock_tick[slot] != NONE && (long)game_time_get() - ph_units.lock_tick[slot] <= 3;
}

/* (bipeds.c biped_update_moving, a player's movement before the physics:
wu a tick) the landing's updates with the stick ignored, the ground's own
0.32 wu/s a update slowing him (P-5, P-9: 9.6 wu/s^2) */
void h3_phys_movement(long biped_index, real_vector3d *movement_desired, real *acceleration_maximum)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(biped_index);
	long slot, tick = (long)game_time_get();

	if (!biped || biped->unit.player_index == NONE || !ph_on(PH_LANDING))
		return;
	slot = ph_slot(biped_index);
	if (!TEST_FLAG(biped->biped.flags, _biped_airborne_bit) && biped->biped.landing == 1 && ph_units.lock[slot] <= 0)
		biped->biped.landing = NONE;
	if (ph_units.lock[slot] <= 0 || ph_units.lock_tick[slot] == NONE)
		return;
	/* (the updates after the touch-down one: lock of them) */
	if (tick - ph_units.lock_tick[slot] > ph_units.lock[slot])
	{
		ph_units.lock[slot] = 0;
		return;
	}
	movement_desired->i = movement_desired->j = movement_desired->k = 0.0f;
	*acceleration_maximum = 9.6f / (TICKS_PER_SECOND * TICKS_PER_SECOND);
}

/* ---------- P-10, P-11: blasts on living units */

/* spec h3/physics.md P-T3: the disc's instantaneous acceleration of the
blasts this game's Halo 3 levels make (by the made tag's name) */
static real ph_effect_acceleration(long definition_index, real fallback)
{
	static struct
	{
		char const *name;
		real acceleration;
	} const effects[] =
	{
		{ "frag grenade\\explosion", 2.25f },          /* frag_grenade_explosion */
		{ "plasma grenade\\attached", 2.5f },          /* plasma_grenade_attached_explosion */
		{ "plasma grenade\\explosion", 2.0f },         /* plasma_grenade_explosion */
		{ "h3_rocket_launcher detonation", 3.0f },      /* rocket_launcher_explosion */
		{ "h3_brute_shot detonation", 2.0f },           /* shot_grenade_explosion */
		{ "h3_flak_cannon detonation", 2.25f },         /* flak_explosion */
		{ "h3_missile_pod detonation", 1.0f },          /* missile_pod_missile_explosion */
		{ "claymore_grenade detonation", 1.0f },        /* claymore_grenade_explosion (the spike grenade) */
		{ "h3_gravity_hammer detonation", 3.5f },       /* gravity_hammer_explosion */
	};
	char const *name = tag_get_name(definition_index);
	size_t k;

	for (k = 0; name && k < NUMBEROF(effects); k++)
	{
		if (strstr(name, effects[k].name))
			return effects[k].acceleration;
	}
	return fallback;
}

/* spec h3/physics.md P-T2: a biped's acceleration scale (pushes), by its kind */
static real ph_biped_scale(long definition_index, real fallback)
{
	static struct
	{
		char const *name;
		real scale;
	} const bipeds[] =
	{
		{ "cyborg", 1.2f }, { "spartan", 1.2f }, { "masterchief", 1.2f }, { "elite", 1.2f }, { "dervish", 1.2f },
		{ "brute", 1.1f }, { "grunt", 1.5f }, { "jackal", 1.5f }, { "marine", 1.35f }, { "odst", 1.35f },
		{ "hunter", 0.75f }, { "bugger", 1.4f },
	};
	char const *name = tag_get_name(definition_index);
	size_t k;

	for (k = 0; name && k < NUMBEROF(bipeds); k++)
	{
		if (strstr(name, bipeds[k].name))
			return bipeds[k].scale;
	}
	return fallback;
}

/* (damage.c object_damage_aftermath, a biped hit by area damage, before
bipeds.c's biped_accelerate halves it for a living one: wu a tick) spec
h3/physics.md P-10: a blast pushes a living unit by 0.5 x its acceleration
scale x the effect's instantaneous acceleration, wherever it stands inside
the damage radius (outside: none - only damaged units come here); P-11:
away from the blast, aimed at a point 1.4 wu above the feet (1.07 for a
blast 0.75 away: between them by the distance - INFERRED). Dead bodies
(P-12) keep the engine's push unless "bodies" is on */
void h3_phys_blast_push(long object_index, long definition_index, unsigned long damage_flags, real_point3d const *epicenter,
	real_vector3d *acceleration)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(object_index);
	struct damage_effect_definition *effect;
	real_vector3d direction;
	real horizontal, height, magnitude;
	boolean dead;

	if (!biped || biped->object.type != _object_type_biped || !TEST_FLAG(damage_flags, 0) /* (_damage_area_of_effect_bit) */ ||
		definition_index == NONE || !ph_on(PH_BLAST))
	{
		return;
	}
	dead = TEST_FLAG(biped->object.damage_flags, _object_dead_bit) != 0;
	if (dead && !ph_on(PH_BODIES))
		return;
	effect = damage_effect_definition_get(definition_index);
	direction.i = biped->object.position.x - epicenter->x;
	direction.j = biped->object.position.y - epicenter->y;
	horizontal = sqrtf(direction.i * direction.i + direction.j * direction.j);
	height = horizontal >= 1.5f ? 1.4f : horizontal <= 0.75f ? 1.07f : 1.07f + 0.33f * (horizontal - 0.75f) / 0.75f;
	direction.k = biped->object.position.z + height - epicenter->z;
	if (normalize3d(&direction) <= 0.0f)
		direction.i = direction.j = 0.0f, direction.k = 1.0f;
	/* (wu/s; biped_accelerate halves a living one's) */
	magnitude = ph_biped_scale(biped->definition_index, object_definition_get(biped->definition_index)->object.acceleration_scale) *
		ph_effect_acceleration(definition_index, effect->damage.instantaneous_acceleration);
	if (dead)
	{
		/* (P-12: a body leaves at 1.0-1.6 wu/s sideways and 2.4-2.9 up and moves 0.4-0.85 wu in all: a
		fixed 1.3 sideways / 1.15 up here - the origin rises only 0.11-0.18 wu in P-12, which 2.4-2.9 up would not give a free body - INFERRED from the measured range, every blast alike) */
		horizontal = sqrtf(direction.i * direction.i + direction.j * direction.j);
		if (horizontal > 1e-4f)
			direction.i /= horizontal, direction.j /= horizontal;
		acceleration->i = direction.i * 1.3f / TICKS_PER_SECOND;
		acceleration->j = direction.j * 1.3f / TICKS_PER_SECOND;
		acceleration->k = 1.15f / TICKS_PER_SECOND;
	}
	else
	{
		scale_vector3d(&direction, magnitude / TICKS_PER_SECOND, acceleration);
	}
	if (ph_log())
		platform_log("h3 phys %ld: %lx %s pushed by %s: %.3f wu/s at %.0f deg up (%.2f wu away)", (long)game_time_get(),
			(unsigned long)object_index, dead ? "body" : "unit", tag_get_name(definition_index),
			dead ? magnitude3d(acceleration) * TICKS_PER_SECOND : 0.5f * magnitude, asinf(PIN(direction.k, -1.0f, 1.0f)) * 57.29578f, horizontal);
}

/* ---------- P-21: speed by distance along the flight */

static struct
{
	char const *name;           /* (in the projectile's tag name) */
	real initial, final, start, end;
} const ph_bands[] =
{
	/* spec h3/physics.md P-21 / P-T1 (disc speeds, bands measured) */
	{ "h3_rocket_launcher", 8.0f, 16.0f, 0.0f, 30.0f },
	{ "h3_brute_shot", 16.0f, 7.0f, 6.0f, 15.0f },
	{ "h3_missile_pod", 10.0f, 15.0f, 3.0f, 10.0f },
	{ "h3_spike_rifle", 25.0f, 17.5f, 0.0f, 6.0f },
};

static real ph_band_speed(int k, real distance)
{
	if (distance <= ph_bands[k].start)
		return ph_bands[k].initial;
	if (distance >= ph_bands[k].end)
		return ph_bands[k].final;
	return ph_bands[k].initial + (ph_bands[k].final - ph_bands[k].initial) * (distance - ph_bands[k].start) /
		(ph_bands[k].end - ph_bands[k].start);
}

static int ph_band_of(long definition_index)
{
	static long cached_definition[8] = { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE };
	static signed char cached_band[8];
	static unsigned long generation = ~0UL;
	extern unsigned long halo_map_generation;
	unsigned slot = (unsigned)definition_index & 7u;
	char const *name;
	int k;

	if (generation != halo_map_generation)
	{
		generation = halo_map_generation;
		for (k = 0; k < 8; k++)
			cached_definition[k] = NONE;
	}
	if (cached_definition[slot] == definition_index)
		return cached_band[slot];
	cached_definition[slot] = definition_index;
	cached_band[slot] = -1;
	name = tag_get_name(definition_index);
	for (k = 0; name && k < (int)NUMBEROF(ph_bands); k++)
	{
		if (strstr(name, ph_bands[k].name))
		{
			cached_band[slot] = (signed char)k;
			break;
		}
	}
	return cached_band[slot];
}

/* (projectiles.c, a projectile's move, before its own deceleration: speeds
in wu a tick, time_remaining the tick's share left) spec h3/physics.md
P-21: the speed is the initial speed until the band's start, then changes
linearly with the distance flown to the final speed at the band's end.
TRUE: the speed is set here (the engine's deceleration is skipped) */
boolean h3_phys_projectile_speed(long projectile_index, real time_remaining, real_vector3d *new_velocity,
	real_vector3d *average_velocity, real *average_speed)
{
	struct projectile_datum *projectile = (struct projectile_datum *)object_try_and_get(projectile_index);
	real now, next, length;
	int k;

	if (!projectile || !ph_on(PH_FLIGHT) || (k = ph_band_of(projectile->definition_index)) < 0)
		return FALSE;
	length = magnitude3d(new_velocity);
	if (length < 1e-6f)
		return FALSE;
	now = ph_band_speed(k, projectile->projectile.odometer) / TICKS_PER_SECOND;
	next = ph_band_speed(k, projectile->projectile.odometer + now * time_remaining) / TICKS_PER_SECOND;
	scale_vector3d(new_velocity, next / length, new_velocity);
	*average_velocity = *new_velocity;
	scale_vector3d(average_velocity, 0.5f * (now + next) / next, average_velocity);
	*average_speed = 0.5f * (now + next);
	return TRUE;
}

/* ---------- P-20: grenades' gravity */

/* (h3_spec_rules.c's grenade gravity, wu/s^2) spec h3/physics.md P-20: 4.171
x the grenade's air gravity scale 0.9 = 3.754 (round 1's 3.64 a coarse fit) */
real h3_phys_grenade_gravity(real fallback)
{
	return ph_on(PH_NADEGRAV) ? 4.1712594f * 0.9f : fallback;
}

/* ---------- P-23: plasma / spike grenades from rest */

/* (h3_spec_rules.c) the plasma grenade's fuse on the ground and the spike
grenade's: counted from the update it comes to rest, 27 (plasma, disc 0.9 s)
and 20 (spike, 0.65 s) - spec h3/physics.md P-23, answering grenades.md
X-9/X-10's open cause. FALSE: not this rule (the caller keeps its own) */
boolean h3_phys_grenade_at_rest(long projectile_index, short kind, long *detonate_tick)
{
	struct object_datum *projectile = object_try_and_get(projectile_index);
	real speed;

	if (!projectile || !ph_on(PH_FUSE) || (kind != 1 && kind != 2))
		return FALSE;
	speed = magnitude3d(&projectile->object.translational_velocity) * TICKS_PER_SECOND;
	if (*detonate_tick == NONE && (speed < 0.05f || TEST_FLAG(projectile->object.flags, _object_at_rest_bit) ||
		projectile->object.parent_object_index != NONE))
	{
		/* (this runs after the tick's projectile updates: the timer filled
		on tick D-1 detonates it in its update on tick D) */
		*detonate_tick = (long)game_time_get() - 1 + (kind == 1 ? 27 : 20);
		if (ph_log())
			platform_log("h3 phys %ld: grenade %lx kind %d at rest: detonates at %ld", (long)game_time_get(), (unsigned long)projectile_index,
				(int)kind, *detonate_tick);
	}
	return TRUE;
}

/* ---------- P-15: man cannons */

/* (h2_phantoms.c, a Halo 3 phantom type read: wu/s^2 and wu/s along its
direction) spec h3/physics.md P-15: a man cannon accelerates the unit for
5-6 updates and it leaves at 10.9-11.2 wu/s (main) / 8.8-9.0 (mini). The
disc's main cannon (60 wu/s^2 up to 11) already does (measured: +1.86 a
update for 5 updates, 11.0 at 48 deg); the mini (30 up to 9) gave 8 updates
to 7.95 - its push here 48 wu/s^2 (9 in ~6 updates, gravity's share
included: INFERRED from P-15's speeds and count; P-15's "+0.85 a update" is
read as one horizontal axis's share) */
void h3_phys_cannon_type(char const *kind_name, real *acceleration, real *maximum)
{
	if (!kind_name || !strstr(kind_name, "man_cannon_river_short") || !ph_on(PH_CANNON))
		return;
	if (*acceleration > 25.0f && *acceleration < 35.0f && *maximum > 8.5f && *maximum < 9.5f)
	{
		*acceleration = 48.0f;
		if (ph_log())
			platform_log("h3 phys: %s: direction push 48 wu/s^2 up to %.1f", kind_name, *maximum);
	}
}

/* ---------- P-23: a grenade's contacts */

enum { PH_NADES = 64 };

static struct
{
	long object[PH_NADES];
	real_vector3d velocity[PH_NADES];   /* (wu a tick, after its last update) */
	long contacts[PH_NADES];
	long first_contact_tick[PH_NADES];
	boolean rested[PH_NADES];
} ph_nades;

/* (h3_spec_rules.c, each thrown frag / plasma grenade each tick after the
projectiles moved) spec h3/physics.md P-23: at its first contact the
grenade keeps 35-50 % of its speed along the surface (0.4 here) and bounces
up at most 0.5 wu/s (0.15 x its fall here, at most 0.5); it is at rest 1-12
updates after the first contact (grass: 3.5 wu/s on, rest 12 updates later,
0.9 wu) - after the first contact it loses 0.35 wu/s along the ground a
update (10.5 wu/s^2) and rests below 0.3. One rule for every material
(INFERRED: sand stops sooner, rock and metal differ - P-23's per-material
numbers are single trials). A contact: the engine turned its fall upward or
cut its speed by more than a quarter this update */
void h3_phys_grenade_contact(long projectile_index, boolean attached)
{
	struct object_datum *projectile = object_try_and_get(projectile_index);
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(projectile_index) & (PH_NADES - 1);
	real_vector3d *v, before;
	real before_speed, after_speed, horizontal;

	if (!projectile || !ph_on(PH_BOUNCE))
		return;
	v = &projectile->object.translational_velocity;
	if (ph_nades.object[slot] != projectile_index)
	{
		ph_nades.object[slot] = projectile_index;
		ph_nades.velocity[slot] = *v;
		ph_nades.contacts[slot] = 0;
		ph_nades.first_contact_tick[slot] = NONE;
		ph_nades.rested[slot] = FALSE;
		return;
	}
	before = ph_nades.velocity[slot];
	if (attached || projectile->object.parent_object_index != NONE)
	{
		ph_nades.velocity[slot] = *v;
		return;
	}
	if (ph_nades.rested[slot])
	{
		v->i = v->j = 0.0f;
		if (v->k > 0.0f)
			v->k = 0.0f;
		ph_nades.velocity[slot] = *v;
		return;
	}
	before_speed = magnitude3d(&before);
	after_speed = magnitude3d(v);
	if (ph_nades.contacts[slot] == 0 && before_speed > 0.2f / TICKS_PER_SECOND &&
		((before.k < -0.05f / TICKS_PER_SECOND && v->k > before.k + 0.3f / TICKS_PER_SECOND) || after_speed < 0.75f * before_speed))
	{
		horizontal = sqrtf(before.i * before.i + before.j * before.j);
		ph_nades.contacts[slot] = 1;
		ph_nades.first_contact_tick[slot] = (long)game_time_get();
		v->i = before.i * 0.4f;
		v->j = before.j * 0.4f;
		v->k = MIN(0.5f / TICKS_PER_SECOND, fabsf(before.k) * 0.15f);
		if (ph_log())
			platform_log("h3 phys %ld: grenade %lx first contact: %.2f wu/s (%.2f along) -> %.2f along, %.2f up", (long)game_time_get(),
				(unsigned long)projectile_index, before_speed * TICKS_PER_SECOND, horizontal * TICKS_PER_SECOND,
				horizontal * 0.4f * TICKS_PER_SECOND, v->k * TICKS_PER_SECOND);
	}
	else if (ph_nades.contacts[slot] > 0)
	{
		/* (along the ground after the first contact: slowed, then at rest) */
		horizontal = sqrtf(v->i * v->i + v->j * v->j);
		if (horizontal < (0.3f + 0.35f) / TICKS_PER_SECOND)
		{
			ph_nades.rested[slot] = TRUE;
			v->i = v->j = 0.0f;
			if (v->k > 0.0f)
				v->k = 0.0f;
			if (ph_log())
				platform_log("h3 phys %ld: grenade %lx at rest, %ld updates after its first contact", (long)game_time_get(),
					(unsigned long)projectile_index, (long)game_time_get() - ph_nades.first_contact_tick[slot]);
		}
		else
		{
			real scale = (horizontal - 0.35f / TICKS_PER_SECOND) / horizontal;

			v->i *= scale;
			v->j *= scale;
			if (v->k > 0.5f / TICKS_PER_SECOND)
				v->k = 0.5f / TICKS_PER_SECOND;
		}
	}
	ph_nades.velocity[slot] = *v;
}

/* ---------- AN-46 / AN-47: deaths */

static boolean ph_spartan(long unit_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	char const *name;

	if (!unit || !TEST_FLAG(_object_mask_unit, unit->object.type))
		return FALSE;
	name = tag_get_name(unit->definition_index);
	return name && (strstr(name, "cyborg") || strstr(name, "spartan") || strstr(name, "masterchief"));
}

/* (units.c unit_ping_animation) spec h3/animation.md AN-46: a Spartan's
death is chosen by the side hit, head hits included - multiplayer's own
"a head-shot kill falls left" is not Halo 3's. TRUE: that rule skipped */
boolean h3_phys_deaths_by_side(long unit_index)
{
	return ph_on(PH_DEATHS) && ph_spartan(unit_index);
}

/* (units.c, after h3_anim.c's ping rules) AN-46 / AN-47: no separate
head-shot death; h_kill (the engine's hard kill) is the blast death - a
Spartan killed by a round plays s_kill, by a blast h_kill */
void h3_phys_death_rules(long unit_index, boolean killed, boolean *hard_ping)
{
	boolean h3_anim_hit_was_blast(long unit_index);

	if (!killed || !h3_phys_deaths_by_side(unit_index))
		return;
	*hard_ping = h3_anim_hit_was_blast(unit_index);
	if (ph_log())
		platform_log("h3 phys %ld: spartan %lx killed by %s: %s", (long)game_time_get(), (unsigned long)unit_index,
			*hard_ping ? "a blast" : "a round", *hard_ping ? "h_kill" : "s_kill");
}

/* ---------- probes (tests only, "@equip gp phys ...": h3_gameplay.c) */

static struct
{
	boolean trace;
	long object;
} ph_probe = { FALSE, NONE };

boolean h3_phys_test_command(char const *command, long unit_index, struct unit_datum *unit)
{
	float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;

	if (strncmp(command, "phys ", 5))
		return FALSE;
	command += 5;
	if (sscanf(command, "place %f %f %f %f", &a, &b, &c, &d) == 4 && unit)
	{
		/* (the player put at X Y Z facing YAW, still: no ground search) */
		real_point3d at;
		real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

		at.x = a, at.y = b, at.z = c;
		forward.i = cosf(d * 0.017453292f), forward.j = sinf(d * 0.017453292f), forward.k = 0.0f;
		object_set_position(unit_index, &at, &forward, &up);
		unit->object.translational_velocity.i = unit->object.translational_velocity.j = unit->object.translational_velocity.k = 0.0f;
		{
			struct player_control *player_control_get(short local_player_index);
			struct player_control *control = player_control_get(0);

			if (control)
				control->desired_angles.yaw = d * 0.017453292f, control->desired_angles.pitch = 0.0f;
		}
		unit->unit.aiming_vector = forward;
		platform_log("gp %ld phys: placed %.2f %.2f %.2f yaw %.1f", (long)game_time_get(), a, b, c, d);
	}
	else if (sscanf(command, "ledge %f", &a) == 1 && unit)
	{
		/* (the player raised H, keeping his velocity: a walk off a ledge) */
		real_point3d at = unit->object.position;
		real_vector3d velocity = unit->object.translational_velocity;

		at.z += a;
		object_set_position(unit_index, &at, NULL, NULL);
		unit->object.translational_velocity = velocity;
		platform_log("gp %ld phys: ledge %.2f", (long)game_time_get(), a);
	}
	else if (sscanf(command, "otrace %f", &a) == 1)
	{
		ph_probe.trace = a != 0.0f;
	}
	else if (!strncmp(command, "object ", 7))
	{
		/* ("object N": the object of absolute index N traced) */
		ph_probe.object = atol(command + 7);
	}
	else if (sscanf(command, "unitset %f %f", &a, &b) == 2)
	{
		/* (the nearest other biped's shield and body fractions) */
		struct object_iterator iterator;
		struct object_datum *object;
		real best = 1e9f;
		struct object_datum *found = NULL;

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while (unit && (object = object_iterator_next(&iterator)) != NULL)
		{
			real dd = distance3d(&object->object.position, &unit->object.position);

			if (iterator.index != unit_index && dd < best && !TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
				((struct unit_datum *)object)->unit.player_index == NONE)
				best = dd, found = object;
		}
		if (found)
		{
			found->object.shield_vitality = a;
			found->object.body_vitality = b;
		}
		platform_log("gp phys: unitset %.2f %.2f (%s)", a, b, found ? "set" : "none");
	}
	else
		platform_log("gp phys: unknown %s", command);
	return TRUE;
}

/* (h3_gameplay.c each tick) */
void h3_phys_probe_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long tick = (long)game_time_get();

	if (!ph_probe.trace)
		return;
	/* (every biped but the player's, every object of the traced index) */
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *u = (struct unit_datum *)object;

		if (u->unit.player_index != NONE)
			continue;
		platform_log("gp %ld obj %lx biped: pos %.3f %.3f %.3f vel %.3f %.3f %.3f dead %d air %d anim %d", tick, (unsigned long)iterator.index,
			object->object.position.x, object->object.position.y, object->object.position.z,
			object->object.translational_velocity.i * TICKS_PER_SECOND, object->object.translational_velocity.j * TICKS_PER_SECOND,
			object->object.translational_velocity.k * TICKS_PER_SECOND, TEST_FLAG(object->object.damage_flags, _object_dead_bit) ? 1 : 0,
			TEST_FLAG(((struct biped_datum *)object)->biped.flags, _biped_airborne_bit) ? 1 : 0, (int)u->unit.animation.state);
	}
}
