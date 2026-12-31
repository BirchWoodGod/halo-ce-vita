/*
H3_SPEC_PHYSICS.C

port: Halo 3's movement and flight physics from the written Halo 3 behaviour
notes (movement physics and animation), written clean-room from those
notes only, not from the game's code. On a Halo 3 level only
(h3_spec_rules(): HALO_H3_SPEC_RULES=0 turns every rule here off too).

Each rule group has its own switch: HALO_H3_PHYS_<GROUP>=0 off, =1 on;
HALO_H3_SPEC_PHYSICS=0 turns all of these rules off; HALO_H3_PHYS_LOG=1 logs.
Groups and defaults are in ph_groups below (ON by default only when its
rule passed its check in a test run of this port):
stick, steps (h3_anim.c's cycles), landing, blast
(living units), bodies (OFF), nadegrav, flight (speed by distance), bounce
and fuse, cannon, deaths (h_kill as the blast death).

Later fixes: the tables here
forget everything on a revert or a new map (ph_tables_check); the blast
push only for explosions; the stick read round from the raw stick, the
keys and vehicles kept off its steps (h3_phys_throttle); landings by speed
alone, with the engine's footstep and the landing animation's offsets
(h3_phys_landing, h3_phys_landing_animation); the man cannons on the
retail game's values, their launch running on to the top speed (h2_phantoms.c);
the rest fuse limited to 12 updates after the first contact.

Then: the stick by a 5-step
rule (per axis, fifteenths per axis, stepped heading); landings by the
measured speed edges and animation from +1, a crouch-release land_hard; a
melee pushes along the blow, a ram carries the victim, and
neither counts as a blast death; the man cannons push while overlapping
only (no run-on).

Already true before these rules (measured, nothing changed): gravity
4.1712594 for units (h3_gameplay.c), the jump (3.08, apex 1.085 after
22 updates), air control (0.035 wu/s per update toward the stick's
target), crouch in the air (+0.225 over 6 updates, apex 1.31), the
main cannons (the retail phantom: 5 updates to 11.0 at 48 deg).
Tests only: "@equip gp phys place|ledge|keys|revertland|landreset|otrace|object|unitset".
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
#include "physics/collisions.h"
#include "physics/physics_definitions.h"
#include "physics/mass_point_datum.h"
#include "h3_spec_rules.h"
#include "halo_keyboard.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);

/* ---------- switches */

enum
{
	PH_STICK,       /* the stick in fifteenths, dead zone 7849 */
	PH_STEPS,       /* walk share / rate per stick step (h3_anim.c's cycles) */
	PH_LANDING,     /* the landing after a fall */
	PH_BLAST,       /* blasts on living units */
	PH_BODIES,      /* dead bodies thrown by blasts */
	PH_NADEGRAV,    /* thrown grenades fall at 0.9 x gravity (3.754) */
	PH_FLIGHT,      /* speed by distance along the flight */
	PH_BOUNCE,      /* a grenade's contact keeps 35-50 % along the surface */
	PH_FUSE,        /* plasma / spike grenades count from rest */
	PH_CANNON,      /* man cannons */
	PH_DEATHS,      /* a Spartan's death by the side hit, h_kill = blast death */
	PH_PUSH,        /* a vehicle's push keeps a biped on the near side of the level; a player inside it dies */
	PH_PIVOT,       /* a Banshee touching the level still turns */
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
	{ "push", "HALO_H3_PHYS_PUSH", TRUE },
	{ "pivot", "HALO_H3_PHYS_PIVOT", TRUE },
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

/* (h3_anim.c) whether the per-step walk/run table drives the cycles */
boolean h3_phys_steps(void)
{
	return ph_on(PH_STEPS);
}

/* ---------- the stick */

/* Halo 3's stick: the dead zone d = 7849 of 32767 (fixed on each
axis by input_xbox.c's dead range; this game's own was 9000) */
#define PH_DEAD 7849
#define PH_DEAD_FRACTION (7849.0f / 32767.0f)

static short ph_engine_dead = 9000; /* (input_xbox.c's own dead range, as it asks below) */

/* (input_xbox.c) the left stick's dead range on a Halo 3 level */
short h3_phys_left_stick_dead_range(short fallback)
{
	ph_engine_dead = fallback;
	return ph_on(PH_STICK) ? (short)PH_DEAD : fallback;
}

/* the throttle input_abstraction.c makes of a left stick at RAW_X, RAW_Y
(-32768..32767) with a dead range DEAD on each axis: fix_dead_zone, then
the square stretched onto the disc (1 / max(|sin|, |cos|)); i forward, j left */
static void ph_engine_throttle(short raw_x, short raw_y, short dead, real_vector2d *throttle)
{
	short fix_dead_zone(short value, short dead_range);
	real x = fix_dead_zone(raw_x, dead) * (1.0f / 32767.0f);
	real y = fix_dead_zone(raw_y, dead) * (1.0f / 32767.0f);
	real a = atan2f(y, x);
	real scale = 1.0f / MAX(fabsf(sinf(a)), fabsf(cosf(a)));

	x = PIN(x * scale, -1.0f, 1.0f);
	y = PIN(y * scale, -1.0f, 1.0f);
	throttle->i = y;
	throttle->j = -x;
}

static boolean ph_seated(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? (struct unit_datum *)object_try_and_get(unit_index) : NULL;

	return unit && TEST_FLAG(_object_mask_unit, unit->object.type) && unit->object.parent_object_index != NONE &&
		unit->unit.parent_seat_index != NONE;
}

/* Halo 3's stick rule: the stick per axis -> fifteenths -> a
heading in steps. A (forward, side) pair of per-axis deflections past the
dead zone (0..1) -> the throttle that gives that speed in bipeds.c's
player block (2.25 forward, 2 back and sideways: an ellipse) */
static void ph_stepped_throttle(real a_forward, real a_side, real forward_sign, real side_sign, real_vector2d *throttle)
{
	real m, length, fraction, f, side, top, along_f, along_s;
	short q_forward, q_side;

	a_forward = PIN(a_forward, 0.0f, 1.0f);
	a_side = PIN(a_side, 0.0f, 1.0f);
	/* 2. round to square: both by |(a_f, a_s)| / max */
	m = MAX(a_forward, a_side);
	if (m <= 0.0f)
	{
		throttle->i = throttle->j = 0.0f;
		return;
	}
	length = sqrtf(a_forward * a_forward + a_side * a_side) / m;
	a_forward *= length;
	a_side *= length;
	/* 3. whole fifteenths per axis (half up: the first step at 1/30), at most 15 */
	q_forward = (short)MIN(15.0f, floorf(15.0f * a_forward + 0.5f));
	q_side = (short)MIN(15.0f, floorf(15.0f * a_side + 0.5f));
	if (q_forward == 0 && q_side == 0)
	{
		throttle->i = throttle->j = 0.0f;
		return;
	}
	/* 4. the length in steps; 14 steps or more = full */
	length = sqrtf((real)(q_forward * q_forward + q_side * q_side));
	fraction = length >= 14.0f ? 1.0f : length / 15.0f;
	/* 5. the direction (q_f, q_s) exactly; the forward speed while it is within 47 deg of forward, else 2 for the whole */
	f = forward_sign * q_forward / length;
	side = side_sign * q_side / length;
	top = (f > 0.0f && atan2f((real)q_side, (real)q_forward) <= 47.0f * 0.017453292f) ? 2.25f : 2.0f;
	along_f = fraction * top * f;
	along_s = fraction * top * side;
	throttle->i = along_f / (along_f >= 0.0f ? 2.25f : 2.0f);
	throttle->j = along_s / 2.0f;
}

/* (player_control.c, a gamepad player's throttle: i forward, j left, as
input_abstraction.c made it from the stick, the d-pad or the keys; the
player's gamepad and unit) Halo 3's stick rule (it replaces
an earlier round-stick model and diagonal row - the
rule reproduces all 76 measured sticks):
1. each axis on its own past the dead zone 7849 (per axis: a side value up
   to 8600 walks straight); 2. both scaled by |a| / max(a) (round to
   square); 3. each to whole fifteenths; 4. length in steps / 15, 14 steps
   or more full; 5. heading (q_f, q_s), forward speed within 47 deg of
   forward, 2 beyond.
- A stick on the default layout: from the raw stick.
- Keys, the d-pad, other layouts: each axis's share of the throttle as the
  deflection (a key diagonal = both axes full: the full diagonal).
- Seated in a vehicle: the engine's own throttle (the vehicles' throttle curve
  was measured on it) */
void h3_phys_throttle(real_vector2d *throttle, short gamepad_index, long unit_index)
{
	void input_left_stick_raw(short gamepad_index, short *x, short *y);
	boolean input_abstraction_default_stick_layout(short controller_index);
	real_vector2d from_stick;
	short raw_x, raw_y;
	boolean stick;

	if (!ph_on(PH_STICK))
		return;
	input_left_stick_raw(gamepad_index, &raw_x, &raw_y);
	ph_engine_throttle(raw_x, raw_y, (short)PH_DEAD, &from_stick);
	stick = input_abstraction_default_stick_layout(gamepad_index) &&
		fabsf(from_stick.i - throttle->i) < 1e-3f && fabsf(from_stick.j - throttle->j) < 1e-3f;
	if (ph_seated(unit_index))
	{
		if (stick)
			ph_engine_throttle(raw_x, raw_y, ph_engine_dead, throttle);
		return;
	}
	if (stick)
	{
		real ax = MAX(0.0f, (fabsf((real)raw_x) - PH_DEAD) / (32767.0f - PH_DEAD));
		real ay = MAX(0.0f, (fabsf((real)raw_y) - PH_DEAD) / (32767.0f - PH_DEAD));

		/* (forward = the stick's y; left = its -x) */
		ph_stepped_throttle(ay, ax, raw_y >= 0 ? 1.0f : -1.0f, raw_x > 0 ? -1.0f : 1.0f, throttle);
	}
	else
	{
		real fi = fabsf(throttle->i), fj = fabsf(throttle->j), m = MAX(fi, fj), length = sqrtf(fi * fi + fj * fj);

		if (m <= 0.0f)
			return;
		/* (keys: (0.707, 0.707) is both axes full - each axis's share of the throttle's length) */
		ph_stepped_throttle(fi * length / m, fj * length / m, throttle->i >= 0.0f ? 1.0f : -1.0f, throttle->j >= 0.0f ? 1.0f : -1.0f,
			throttle);
	}
}

/* (player_control.c: a throttle longer than this is cut to 1, squared) the stick's
full-speed steps between 45 and 47 deg need up to 1.07 of the throttle
(the forward speed on the side part too): 1.08. A seated
player: 1 */
real h3_phys_throttle_most(long unit_index)
{
	return ph_on(PH_STICK) && !ph_seated(unit_index) ? 1.08f * 1.08f : 1.0f;
}

/* (bipeds.c: a throttle under 0.1 is no throttle) the first fifteenth (0.067) moves a
Halo 3 player (measured: stick 9000 -> 0.146 wu/s) */
boolean h3_phys_small_throttle(long biped_index, real magnitude)
{
	struct unit_datum *unit;

	if (magnitude < 0.5f / 15.0f || !ph_on(PH_STICK))
		return FALSE;
	unit = (struct unit_datum *)object_try_and_get(biped_index);
	return unit && unit->unit.player_index != NONE;
}

unsigned long halo2_test_keys; /* (xinput_sdl.c's halo_keyboard_actions, tests only: "phys keys") */
/* (the probes' state, tests only: "@equip gp phys ...", at the end of the file) */
static struct
{
	boolean trace;
	long object;
	long keys_ticks;
	boolean revert_landing;
	boolean reset_landing;
} ph_probe = { FALSE, NONE, 0, FALSE, FALSE };

/* ---------- units: per biped state */

enum { PH_UNITS = 64 };

static struct
{
	long unit[PH_UNITS];
	short lock[PH_UNITS];            /* updates the stick is still ignored */
	long lock_tick[PH_UNITS];
	long soft_tick[PH_UNITS];        /* a landing with no lock - its footstep, then idle */
	boolean crouch_landing[PH_UNITS]; /* a crouch let go just before the touch-down - land_hard for an update */
} ph_units;

static void ph_nades_forget(void);

/* the tables here are keyed
by object index: a checkpoint revert or a new round restores the same
indices, so a revert (game time going back) or a new map forgets them all -
as h3_spec_rules.c's fuse table does. Called by every entry that reads them */
static void ph_tables_check(void)
{
	extern unsigned long halo_map_generation;
	static unsigned long generation = ~0UL;
	static long last_tick = -1;
	long tick = (long)game_time_get();

	if (generation != halo_map_generation || tick < last_tick)
	{
		long k;

		for (k = 0; k < PH_UNITS; k++)
		{
			ph_units.unit[k] = NONE;
			ph_units.lock[k] = 0;
			ph_units.lock_tick[k] = NONE;
			ph_units.soft_tick[k] = NONE;
		}
		ph_nades_forget();
		/* (tests: keys held by "phys keys" let go on a new map) */
		if (generation != halo_map_generation)
			halo2_test_keys = 0, ph_probe.keys_ticks = 0;
		if (ph_log() && last_tick >= 0)
			platform_log("h3 phys %ld: tables forgotten (%s)", tick, generation != halo_map_generation ? "new map" : "time went back");
	}
	generation = halo_map_generation;
	last_tick = tick;
}

static long ph_slot(long unit_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) & (PH_UNITS - 1);

	ph_tables_check();
	if (ph_units.unit[slot] != unit_index)
	{
		ph_units.unit[slot] = unit_index;
		ph_units.lock[slot] = 0;
		ph_units.lock_tick[slot] = NONE;
		ph_units.soft_tick[slot] = NONE;
		ph_units.crouch_landing[slot] = FALSE;
	}
	return slot;
}

/* (bipeds.c, each biped's physics update before its landing: the
crouch's change of the feet this update, wu a tick - the engine adds it to
the velocity its landing speed is taken from): the
landing's impact speed is the body's fall; a crouch let go in the
air lowers the feet 1.125 wu/s on top of it (a crouch-jump on level ground
read 4.40 for a 3.18 fall and locked the stick) */
static struct { long unit[64]; long tick[64]; real velocity[64]; } ph_crouch;

void h3_phys_crouch_velocity(long biped_index, real crouch_velocity)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(biped_index) & 63;

	ph_crouch.unit[slot] = biped_index;
	ph_crouch.tick[slot] = (long)game_time_get();
	ph_crouch.velocity[slot] = crouch_velocity;
}

static real ph_crouch_share(long biped_index, real ground_k)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(biped_index) & 63;

	if (ph_crouch.unit[slot] != biped_index || ph_crouch.tick[slot] != (long)game_time_get())
		return 0.0f;
	/* (landing speed = -(v + crouch k) . n: the crouch's part is -crouch x n.k) */
	return -ph_crouch.velocity[slot] * ground_k;
}

/* (bipeds.c biped_jump, a jump made) kept for the hook; a
landing is judged by its speed alone - a jump lands at 3.2 wu/s,
already under the hard landing's 3.8, and a jump onto a man cannon pad landing at 7 wu/s
is a fall's landing too */
void h3_phys_jumped(long biped_index)
{
	(void)biped_index;
}

/* the updates since the landing's touch-down (0 = that update) when a landing with a lock is still running, else NONE */
static long ph_landing_age(long slot)
{
	long age;

	if (ph_units.lock[slot] <= 0 || ph_units.lock_tick[slot] == NONE)
		return NONE;
	age = (long)game_time_get() - ph_units.lock_tick[slot];
	return age >= 0 && age <= ph_units.lock[slot] ? age : NONE;
}

/* (bipeds.c biped_start_landing, its landing speed in wu a tick - which
the caller's own landing then uses) Halo 3's landing:
a player landing at 3.8 wu/s or more has the stick ignored for 1
update (4.0 wu/s measured), 2 (4.4) or 3 (5.2 and up) - the retail game's hard
landing from 3.8, 0.1 s; the edges between the measured speeds INFERRED:
3.8 / 4.2 / 4.8. By the speed alone (no "its own
jump" exception). Ground friction 0.32 a update meanwhile
(h3_phys_movement); the engine's hard landing state runs to the lock's
last update (its footstep at its counter's 2, h3_phys_landing_animation
the animation). Under 3.8: the engine's soft landing state for
one update - its landing footstep (without it a Guardian replay's
tick-9 random number differed) - with nothing slowed and no landing
animation: straight to idle, then the move cycle (the
retail Spartan's soft landing recovery 0 s). TRUE: the engine's own landing
is not started */
boolean h3_phys_landing(long biped_index, real *landing_velocity)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(biped_index);
	long slot;
	real v;
	short lock;

	if (!biped || biped->unit.player_index == NONE || !ph_on(PH_LANDING))
		return FALSE;
	slot = ph_slot(biped_index);
	/* (the ground's own contacts call again every update: a landing's lock runs out first) */
	if (ph_landing_age(slot) != NONE)
		return TRUE;
	/* (the body's fall, the crouch's change taken out) */
	v = (*landing_velocity - ph_crouch_share(biped_index, biped->biped.ground_plane.n.k)) * TICKS_PER_SECOND;
	if (ph_log() && fabsf(*landing_velocity * TICKS_PER_SECOND - v) > 0.01f)
		platform_log("h3 phys %ld: %lx landing speed %.2f wu/s of which the crouch %.2f: fall %.2f", (long)game_time_get(),
			(unsigned long)biped_index, *landing_velocity * TICKS_PER_SECOND, *landing_velocity * TICKS_PER_SECOND - v, v);
	/* (measured: 3.18 -> 0, 4.01 -> 1, 4.15-4.98 -> 2, 5.26 and more -> 3 by the downward speed; the edges
	between the measured speeds INFERRED: 3.8 (the retail hard landing; 3.2-4.0 not settled), 4.08, 5.12) */
	/* (the original game judges the downward speed in the update before the touch-down: the engine's figure is taken after
	that update's gravity - one update of 4.1712594 wu/s^2, 0.139 wu/s, less) */
	{
		real before = v - 4.1712594f / TICKS_PER_SECOND;

		lock = before < 3.8f ? 0 : before < 4.08f ? 1 : before < 5.12f ? 2 : 3;
	}
	/* (a crouch let go 0-6 updates before the touch-down - its stand-up still running - plays land_hard for one
	update and slows the run: the stick off for one update here (retail's lowest 1.74-1.85 from 2.25; one update gives
	1.93 - the nearest of this rule's steps)) */
	ph_units.crouch_landing[slot] = FALSE;
	if (lock == 0 && ph_crouch_share(biped_index, biped->biped.ground_plane.n.k) > 0.0f)
	{
		lock = 1;
		ph_units.crouch_landing[slot] = TRUE;
	}
	ph_units.lock[slot] = lock;
	ph_units.lock_tick[slot] = lock > 0 ? (long)game_time_get() : NONE;
	if (lock > 0)
	{
		biped->biped.landing = 1;
		biped->biped.landing_recovery_counter = 0;
		biped->biped.landing_recovery_time = (char)(lock + 1);
	}
	else
	{
		/* (the engine's soft landing at its least: above its soft landing speed, recovery 0 - biped_update_landing
		ends it in its first update, with the landing footstep) */
		struct biped_definition *definition = biped_definition_get(biped->definition_index);

		if (*landing_velocity < definition->biped.minimum_soft_landing_velocity * (1.0f / TICKS_PER_SECOND))
			return TRUE;
		biped->biped.landing = 0;
		biped->biped.landing_recovery_counter = 0;
		biped->biped.landing_recovery_time = 0;
		ph_units.soft_tick[slot] = (long)game_time_get();
	}
#if !defined(HALO_RELEASE)
	if (lock > 0 && ph_probe.revert_landing)
	{
		/* (tests, "phys revertland": the game reverted the update after a locked landing) */
		void h2_range_inject(char const *command, long delay);

		ph_probe.revert_landing = FALSE;
		h2_range_inject("game_revert", 1);
		platform_log("gp %ld phys: revertland: game_revert asked", (long)game_time_get());
	}
	if (lock > 0 && ph_probe.reset_landing)
	{
		/* (tests, "phys landreset": a new weapon on the touch-down update - the unit's state NONE, as units.c sets it) */
		ph_probe.reset_landing = FALSE;
		biped->unit.animation.state = NONE;
		platform_log("gp %ld phys: landreset: the unit's state NONE at the touch-down", (long)game_time_get());
	}
#endif
	if (ph_log() && v >= 1.0f)
		platform_log("h3 phys %ld: %lx lands at %.2f wu/s: stick off %d updates%s", (long)game_time_get(), (unsigned long)biped_index, v,
			(int)lock, lock ? "" : " (the engine's soft landing)");
	return TRUE;
}

/* (bipeds.c biped_update_landing, after its counter moved: the animation
state it asks) on a landing with a lock of L updates the base plays
land_hard up to update L - 1 after the touch-down, idle at L, the move
cycle from L + 1 (the stick is ignored to L). Retail's 3-update landing
plays land_hard at +1 and +2 only: its touch-down update keeps what was
playing (measured +1 / +2; "+0 only" was measured for the
1-update one; the 2-update one +0 and +1 - INFERRED). TRUE: the state set */
boolean h3_phys_landing_animation(long biped_index, char *state_desired)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(biped_index);
	long slot, age;

	if (!biped || biped->unit.player_index == NONE || !ph_on(PH_LANDING))
		return FALSE;
	slot = ph_slot(biped_index);
	if (ph_units.soft_tick[slot] != NONE && (long)game_time_get() - ph_units.soft_tick[slot] <= 1)
	{
		/* (no landing animation - idle, the move cycle next) */
		*state_desired = _unit_state_idle;
		return TRUE;
	}
	if ((age = ph_landing_age(slot)) == NONE)
		return FALSE;
	/* (the touch-down update keeps the airborne animation; land_hard from +1 for N - 1 updates,
	idle at +N, the move cycle at +N + 1; a crouch let go just before: land_hard at +1) */
	if (age == 0)
	{
		/* (nothing playing: a new weapon or seat on this update set the unit's
		state to NONE (units.c), which the animation update refuses - a halt;
		the engine's own landing state then) */
		if (biped->unit.animation.state < 0 || biped->unit.animation.state >= NUMBER_OF_UNIT_STATES)
			return FALSE;
		*state_desired = biped->unit.animation.state;
	}
	else if (age >= ph_units.lock[slot] && !ph_units.crouch_landing[slot])
		*state_desired = _unit_state_idle;
	else
		*state_desired = _unit_state_land_hard;
	return TRUE;
}

/* (bipeds.c biped_update_moving, a player's movement before the physics:
wu a tick) the landing's updates with the stick ignored, the ground's own
0.32 wu/s a update slowing him (9.6 wu/s^2) */
void h3_phys_movement(long biped_index, real_vector3d *movement_desired, real *acceleration_maximum)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(biped_index);
	long slot, age;

	if (!biped || biped->unit.player_index == NONE || !ph_on(PH_LANDING))
		return;
	slot = ph_slot(biped_index);
	age = ph_landing_age(slot);
	if (age == NONE)
	{
		ph_units.lock[slot] = 0;
		/* (a hard landing state left over - a revert, a lock run out: not ours to keep) */
		if (!TEST_FLAG(biped->biped.flags, _biped_airborne_bit) && biped->biped.landing == 1 && ph_units.lock_tick[slot] != NONE)
			biped->biped.landing = NONE;
		return;
	}
	/* (the touch-down update and the lock's updates after it) */
	movement_desired->i = movement_desired->j = movement_desired->k = 0.0f;
	*acceleration_maximum = 9.6f / (TICKS_PER_SECOND * TICKS_PER_SECOND);
}

/* ---------- blasts on living units */

/* the retail game's instantaneous acceleration of the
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

/* a biped's acceleration scale (pushes), by its kind */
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

/* (h3_objphys.c: a corpse's push) the biped's acceleration scale */
real h3_phys_biped_scale(long definition_index, real fallback)
{
	return ph_biped_scale(definition_index, fallback);
}

static int ph_not_blast_depth; /* (h3_phys_not_blast: a melee blow is under way) */
static long ph_ram_vehicle = NONE; /* (h3_phys_ram: a vehicle running into a biped is under way) */

/* (physics.c, around a vehicle's collision damage to a biped: the vehicle; NONE after) */
void h3_phys_ram(long vehicle_index)
{
	ph_ram_vehicle = vehicle_index;
}

/* (physics.c physics_compute_biped_collision, a vehicle's push on a biped, and bipeds.c biped_update, the biped's own
move: the place he is put, his origin) Halo 3 has no such push in its game code: a vehicle and a biped meet as two
bodies in the physics world, whose level is fixed, so nothing a vehicle does moves a biped through the ground. Here
the push moves the biped's pill by twice its push and keeps any place where the pill tests clear, and the biped's
own move, started with his pill in a vehicle's, slides along the vehicle's surfaces: a Mongoose or a Warthog coming
down on a standing player put his feet under the ground a tick at a time and he fell through it to a surface 3 wu
under Valhalla (#4464). So a move that takes the centre of the pill's bottom sphere through the level's ground or a
wall (a front-facing surface; objects left out - the vehicle is one) stops there: the sphere rests on the surface it
met. A move the engine's own sweep made never meets one (it stops the sphere a radius off any surface) */
void h3_phys_push_clip(long biped_index, real_point3d *origin)
{
	struct object_datum *biped = object_try_and_get(biped_index);
	real_point3d base, from, to;
	real_vector3d line;
	real height, width;
	struct collision_result collision;

	if (!biped || biped->object.type != _object_type_biped || biped->object.parent_object_index != NONE ||
		!h3_level_direct_loaded() || !ph_on(PH_PUSH))
	{
		return;
	}
	biped_get_physics_pill(biped_index, &base, &height, &width);
	from = base;
	to.x = origin->x + base.x - biped->object.position.x;
	to.y = origin->y + base.y - biped->object.position.y;
	to.z = origin->z + base.z - biped->object.position.z;
	vector_from_points3d(&from, &to, &line);
	if (magnitude_squared3d(&line) < 1e-8f)
		return;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			&from, &line, biped_index, &collision))
	{
		real_point3d was = *origin;
		real lift = width + 0.005f;

		origin->x = collision.point.x + collision.plane.n.i * lift - (base.x - biped->object.position.x);
		origin->y = collision.point.y + collision.plane.n.j * lift - (base.y - biped->object.position.y);
		origin->z = collision.point.z + collision.plane.n.k * lift - (base.z - biped->object.position.z);
		if (ph_log())
			platform_log("h3 phys %ld: %08lx kept on the level: %.3f %.3f %.3f, not %.3f %.3f %.3f (from %.3f %.3f %.3f, normal k %.2f)",
				(long)game_time_get(), (unsigned long)biped_index, origin->x, origin->y, origin->z, was.x, was.y, was.z,
				biped->object.position.x, biped->object.position.y, biped->object.position.z, collision.plane.n.k);
	}
}

/* (physics.c physics_update_with_forces, before the hull's step) whether this is a Halo 3 fighter flying by its own
model: havok_vehicle_physics_update sets the body's spin from the fighter's torque, and the physics world's contacts
act on the body as it turns; here the mass points' contacts are springs and drags whose torque, on top of the spin
set, held a Banshee against a cliff nose up whatever it asked (its spin went against the one it wanted). So for one
the mass points' torque is left out (their forces kept), and the sweep keeps the hull out of the level as it turns
(h3_phys_hull_pivot) */
boolean h3_phys_hull_spin_set(long object_index)
{
	boolean h3vp_fighter_flying(long vehicle_index, real *boost);

	return h3_level_direct_loaded() && ph_on(PH_PIVOT) && h3vp_fighter_flying(object_index, NULL);
}

/* (physics.c physics_update_new, the hull's sweep: a mass point met the level this pass) Halo 3's fighter sets the
body's spin each tick (havok_vehicle_physics.cpp's havok_vehicle_physics_update) and the physics world keeps the body
out of the level while it turns, so a Banshee against a cliff pivots on the contact back toward the attitude it
asks for. This engine's sweep scales the turn by the time of the first contact, so a hull already touching can't
turn at all: one that met a cliff nose up kept that attitude, and its push along its nose took it up the face
(#4458). So for a Halo 3 fighter the turn this pass (its forward and up already turned) is kept where the hull,
turned, stands clear of the level where it is or moved a little away from the surface it met (1/32 to 1/4 wu along
its normal - the push out of the contact); FALSE (the engine's: the turn scaled) where it stands clear nowhere */
boolean h3_phys_hull_pivot(long object_index, struct physics_definition const *physics, struct mass_point_datum const *mass_points,
	short mass_point_count, real_point3d *position, real_vector3d const *forward, real_vector3d const *up, real_vector3d const *normal)
{
	static real const away[] = { 0.0f, 0.03125f, 0.0625f, 0.125f, 0.25f };
	boolean h3vp_fighter_flying(long vehicle_index, real *boost);
	short k, i;

	if (!h3_level_direct_loaded() || !ph_on(PH_PIVOT) || !h3vp_fighter_flying(object_index, NULL) || mass_point_count <= 0)
		return FALSE;
	for (k = 0; k < (short)NUMBEROF(away); k++)
	{
		real_point3d at;
		real_matrix4x3 world_matrix;
		real_point3d center_of_mass;
		boolean clear = TRUE;

		at.x = position->x + normal->i * away[k];
		at.y = position->y + normal->j * away[k];
		at.z = position->z + normal->k * away[k];
		matrix4x3_from_point_and_vectors(&world_matrix, &at, forward, up);
		set_real_point3d(&center_of_mass, -physics->center_of_mass.x, -physics->center_of_mass.y, -physics->center_of_mass.z);
		matrix4x3_transform_point(&world_matrix, &center_of_mass, &center_of_mass);
		world_matrix.position = center_of_mass;
		for (i = 0; i < mass_point_count && clear; i++)
		{
			struct mass_point_definition const *definition = TAG_BLOCK_GET_ELEMENT(&physics->mass_points, i,
				struct mass_point_definition);
			real_point3d swept;
			real_vector3d delta;
			struct collision_result collision;

			matrix4x3_transform_point(&world_matrix, &definition->position, &swept);
			vector_from_points3d(&mass_points[i].position, &swept, &delta);
			if (collision_test_vector(_collision_test_for_vehicles_flags | FLAG(_collision_test_front_facing_surfaces_bit),
					&mass_points[i].position, &delta, object_index, &collision))
			{
				clear = FALSE;
				if (ph_log() >= 3)
					platform_log("h3 phys %ld: %08lx pivot %.3f: mass point %d of %d meets %.2f %.2f %.2f at t %.3f (moving %.3f)",
						(long)game_time_get(), (unsigned long)object_index, away[k], (int)i, (int)mass_point_count,
						collision.plane.n.i, collision.plane.n.j, collision.plane.n.k, collision.t, magnitude3d(&delta));
			}
		}
		if (clear)
		{
			if (ph_log() >= 2)
				platform_log("h3 phys %ld: %08lx turns in contact, %.3f off the surface (normal %.2f %.2f %.2f)", (long)game_time_get(),
					(unsigned long)object_index, away[k], normal->i, normal->j, normal->k);
			*position = at;
			return TRUE;
		}
	}
	return FALSE;
}

/* (h3_gameplay.c, each tick: players_update_after_game's illegal position) Halo 3 kills a player whose unit is inside
the level for over half a second: unit_calculate_is_in_illegal_position (units.cpp 0x122b60) tests the centre of
mass of the unit's ultimate parent, and 0.2 wu over it, and both must be inside; players.cpp's update tests it every
16th tick (offset by the player's index) and every tick once it has counted, the count going to 0 when the test
fails, the unit killed past 15 ticks. Here the level's solid (its 3D BSP, not objects) and the bounding sphere's
centre stand in for the rigid body's centre of mass */
void h3_phys_illegal_positions(void)
{
	static unsigned char ticks[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static unsigned long generation = ~0UL;
	extern unsigned long halo_map_generation;
	struct data_iterator iterator;
	struct player_datum *player;
	long tick = (long)game_time_get();

	if (generation != halo_map_generation)
	{
		generation = halo_map_generation;
		memset(ticks, 0, sizeof(ticks));
	}
	if (!h3_level_direct_loaded() || !ph_on(PH_PUSH))
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		short index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		long root = player->unit_index;
		struct object_datum *object;
		real_point3d const *at;
		boolean inside = FALSE;

		if (index < 0 || index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
			continue;
		if (root == NONE || !(object = object_try_and_get(root)) || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		{
			ticks[index] = 0;
			continue;
		}
		while (object->object.parent_object_index != NONE && object_try_and_get(object->object.parent_object_index))
		{
			root = object->object.parent_object_index;
			object = object_get(root);
		}
		/* only a root in the map is tested, as unit_calculate_is_in_illegal_position does: active, connected to the
		map, and with a cluster. A structure BSP switch takes every object's cluster away and gives it back only where
		the new BSP has one (objects_dispose_from_old_structure_bsp, objects_initialize_for_new_structure_bsp), so a
		player left where a cinematic's BSP is solid is not judged against it until his own BSP is back */
		{
			struct object_header_datum const *header = object_header_get(root);

			if (!TEST_FLAG(header->flags, _object_header_active_bit) ||
				!TEST_FLAG(object->object.flags, _object_connected_to_map_bit) || header->cluster_index == NONE)
			{
				if (ph_log() && ((tick + index) % 16 == 0 || ticks[index] != 0))
					platform_log("h3 phys %ld: player %d not tested: not in the map (active %d, connected %d, cluster %d)", tick,
						(int)index, TEST_FLAG(header->flags, _object_header_active_bit) != 0,
						TEST_FLAG(object->object.flags, _object_connected_to_map_bit) != 0, (int)header->cluster_index);
				ticks[index] = 0;
				continue;
			}
		}
		at = &object->object.bounding_sphere_center;
		if ((tick + index) % 16 == 0 || ticks[index] != 0)
		{
			real_point3d center = *at;

			if (collision_test_point(FLAG(_collision_test_structure_bit), &center, NONE))
			{
				center.z += 0.2f;
				inside = collision_test_point(FLAG(_collision_test_structure_bit), &center, NONE);
			}
		}
		ticks[index] = inside ? (unsigned char)MIN(ticks[index] + 1, 254) : 0;
		if (inside && ph_log())
			platform_log("h3 phys %ld: player %d inside the level at %.3f %.3f %.3f (%d ticks)", tick, (int)index, at->x, at->y, at->z,
				(int)ticks[index]);
		if (ticks[index] > 15)
		{
			platform_log("h3 phys %ld: player %d killed inside the level at %.3f %.3f %.3f", tick, (int)index, at->x, at->y, at->z);
			ticks[index] = 0;
			unit_kill(player->unit_index);
		}
	}
}

/* (h3_anim.c's hit record) a melee blow or a ram under way: no blast (no h_kill for them) */
boolean h3_phys_in_not_blast(void)
{
	return ph_not_blast_depth > 0 || ph_ram_vehicle != NONE;
}

/* (h3_spec_ai3.c, around the Brute's blow - its melee made as area
damage, origin and epicentre alike) not a blast: the engine's push */
void h3_phys_not_blast(boolean begin)
{
	ph_not_blast_depth += begin ? 1 : -1;
	if (ph_not_blast_depth < 0)
		ph_not_blast_depth = 0;
}

/* (damage.c object_damage_aftermath, a biped hit by area damage, before
bipeds.c's biped_accelerate halves it for a living one: wu a tick) a
blast pushes a living unit by 0.5 x its acceleration
scale x the effect's instantaneous acceleration, wherever it stands inside
the damage radius (outside: none - only damaged units come here); it pushes
away from the blast, aimed at a point 1.4 wu above the feet (1.07 for a
blast 0.75 away: between them by the distance - INFERRED). Dead bodies
keep the engine's push unless "bodies" is on.
Explosions only: an
explosion's damage starts at its epicentre (effects.c, the kamikaze
blast, the grenades' own: origin = epicentre); a player's melee
(units.c: origin the swing's ray, epicentre his centre), a vehicle running
into a biped (physics.c: origin the biped, epicentre the vehicle) and the
Brute's blow (h3_phys_not_blast) also carry the area bit but keep the
engine's push - only blasts were measured (not melee / bumps) */
void h3_phys_blast_push(long object_index, struct damage_data const *damage, real_vector3d *acceleration)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get(object_index);
	struct damage_effect_definition *effect;
	real_vector3d direction;
	real horizontal, height, magnitude;
	boolean dead;
	long definition_index = damage->definition_index;
	real_point3d const *epicenter = &damage->epicenter;

	if (!biped || biped->object.type != _object_type_biped || !TEST_FLAG(damage->flags, 0) /* (_damage_area_of_effect_bit) */ ||
		definition_index == NONE || !ph_on(PH_BLAST))
	{
		return;
	}
	if (ph_ram_vehicle != NONE || ph_not_blast_depth > 0 || distance_squared3d(&damage->origin, &damage->epicenter) > 1e-6f)
	{
		struct object_datum *vehicle = ph_ram_vehicle != NONE ? object_try_and_get(ph_ram_vehicle) : NULL;

		if (TEST_FLAG(biped->object.damage_flags, _object_dead_bit))
			return;
		if (vehicle)
		{
			/* (a ram carries the victim with the vehicle - along its travel at about its speed, no
			upward kick: the victim's horizontal velocity becomes the vehicle's (x2: biped_accelerate halves a living
			one's), its vertical one is left alone) */
			acceleration->i = 2.0f * (vehicle->object.translational_velocity.i - biped->object.translational_velocity.i);
			acceleration->j = 2.0f * (vehicle->object.translational_velocity.j - biped->object.translational_velocity.j);
			acceleration->k = 0.0f;
		}
		else
		{
			/* (a melee pushes by the effect's instantaneous acceleration itself (x1), along the blow's
			direction, the part into the ground lost) */
			effect = damage_effect_definition_get(definition_index);
			direction = damage->direction;
			if (magnitude3d(&direction) < 1e-4f)
			{
				direction.i = biped->object.position.x - epicenter->x;
				direction.j = biped->object.position.y - epicenter->y;
				direction.k = 0.0f;
			}
			normalize3d(&direction);
			if (direction.k < 0.0f)
				direction.k = 0.0f;
			{
				/* (retail's hit update also takes that update's ground deceleration, 0.32 wu/s, off a victim on the
				ground: 0.75 -> 0.42-0.43, 0.106, 0; this push comes after the victim's own update, so a grounded
				victim gets it less one update of ground deceleration - the order compensated, INFERRED) */
				real push = effect->damage.instantaneous_acceleration;

				if (!TEST_FLAG(biped->biped.flags, _biped_airborne_bit))
					push = MAX(0.0f, push - 0.32f);
				scale_vector3d(&direction, 2.0f * push / TICKS_PER_SECOND, acceleration);
			}
		}
		if (ph_log())
			platform_log("h3 phys %ld: %lx hit by %s: %s: %.3f %.3f %.3f wu/s", (long)game_time_get(), (unsigned long)object_index,
				tag_get_name(definition_index), vehicle ? "a ram (carried along)" : "a melee blow (P-10b)",
				0.5f * acceleration->i * TICKS_PER_SECOND, 0.5f * acceleration->j * TICKS_PER_SECOND, 0.5f * acceleration->k * TICKS_PER_SECOND);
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
		/* (a body leaves at 1.0-1.6 wu/s sideways and 2.4-2.9 up and moves 0.4-0.85 wu in all: a
		fixed 1.3 sideways / 1.15 up here - the origin rises only 0.11-0.18 wu as measured, which 2.4-2.9 up would not give a free body - INFERRED from the measured range, every blast alike) */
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

/* ---------- speed by distance along the flight */

static struct
{
	char const *name;           /* (in the projectile's tag name) */
	real initial, final, start, end;
} const ph_bands[] =
{
	/* (retail speeds, bands measured) */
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
in wu a tick, time_remaining the tick's share left) Halo 3's flight:
the speed is the initial speed until the band's start, then changes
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
	/* (one that lost speed to a bounce: no slower than the band's end, and not back to what the distance gives. A spike
	bounced off a floor 3 units from the muzzle leaves at 17.5 in the game, not the 21 it came in at) */
	if (length < 0.97f * now)
		now = next = MAX(length, ph_band_speed(k, 1e6f) / TICKS_PER_SECOND);
	scale_vector3d(new_velocity, next / length, new_velocity);
	*average_velocity = *new_velocity;
	scale_vector3d(average_velocity, 0.5f * (now + next) / next, average_velocity);
	*average_speed = 0.5f * (now + next);
	return TRUE;
}

/* ---------- grenades' gravity */

/* (h3_spec_rules.c's grenade gravity, wu/s^2) 4.171
x the grenade's air gravity scale 0.9 = 3.754 (an earlier 3.64 was a coarse fit) */
real h3_phys_grenade_gravity(real fallback)
{
	return ph_on(PH_NADEGRAV) ? 4.1712594f * 0.9f : fallback;
}

/* ---------- plasma / spike grenades from rest */

/* (h3_spec_rules.c) the plasma grenade's fuse on the ground and the spike
grenade's: counted from the update it comes to rest, 27 (plasma, retail 0.9 s)
and 20 (spike, 0.65 s) - which explains the grenades'
fuse timing on the ground. FALSE: not this rule (the caller keeps its own) */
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

/* ---------- man cannons */

/* (h2_phantoms.c, a Halo 3 phantom type read: wu/s^2 and wu/s along its
direction) the retail game's values stand (main
60 wu/s^2 to 11, mini 30 to 9, vehicles' boxes 20 to 8 / 15 to 6) */
void h3_phys_cannon_type(char const *kind_name, real *acceleration, real *maximum)
{
	if (!kind_name || !strstr(kind_name, "man_cannon") || !ph_on(PH_CANNON) || !ph_log())
		return;
	platform_log("h3 phys: %s: direction push %.1f wu/s^2 up to %.1f (the disc's)", kind_name, *acceleration, *maximum);
}

/* (h2_phantoms.c, a Halo 3 phantom kind read) a man cannon
pushes whatever overlaps it each update, nothing after - the overlap taken
where the update's move started too (the engine's order) */
boolean h3_phys_cannon_kind(char const *kind_name)
{
	return kind_name && strstr(kind_name, "man_cannon") && ph_on(PH_CANNON);
}

/* ---------- a grenade's contacts */

enum { PH_NADES = 64 };

static struct
{
	long object[PH_NADES];
	real_vector3d velocity[PH_NADES];   /* (wu a tick, after its last update) */
	long contacts[PH_NADES];
	long first_contact_tick[PH_NADES];
	boolean rested[PH_NADES];
} ph_nades;

static void ph_nades_forget(void)
{
	long k;

	for (k = 0; k < PH_NADES; k++)
		ph_nades.object[k] = NONE;
}

/* (h3_spec_rules.c, each thrown frag / plasma grenade each tick after the
projectiles moved) at its first contact the
grenade keeps 35-50 % of its speed along the surface (0.4 here) and bounces
up at most 0.5 wu/s (0.15 x its fall here, at most 0.5); it is at rest 1-12
updates after the first contact (grass: 3.5 wu/s on, rest 12 updates later,
0.9 wu) - after the first contact it loses 0.35 wu/s along the ground a
update (10.5 wu/s^2) and rests below 0.3. One rule for every material
(INFERRED: sand stops sooner, rock and metal differ - the per-material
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
	ph_tables_check();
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

/* ---------- deaths */

static boolean ph_spartan(long unit_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get(unit_index);
	char const *name;

	if (!unit || !TEST_FLAG(_object_mask_unit, unit->object.type))
		return FALSE;
	name = tag_get_name(unit->definition_index);
	/* (and the multiplayer Elite: his sides are h3_anim.c's h3_anim_ping_rules) */
	return name && (strstr(name, "cyborg") || strstr(name, "spartan") || strstr(name, "masterchief") || strstr(name, "mp_elite"));
}

/* (units.c unit_ping_animation) a Spartan's
death is chosen by the side hit, head hits included - multiplayer's own
"a head-shot kill falls left" is not Halo 3's. TRUE: that rule skipped */
boolean h3_phys_deaths_by_side(long unit_index)
{
	return ph_on(PH_DEATHS) && ph_spartan(unit_index);
}

/* (units.c, after h3_anim.c's ping rules) no separate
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
	else if (!strncmp(command, "keys ", 5))
	{
		/* ("keys w+d N": the keyboard's actions held N game ticks, as a player's keys - KB/M tests) */
		char names[32] = "";
		long n = 0;
		char const *c;

		sscanf(command + 5, "%31s %ld", names, &n);
		halo2_test_keys = 0;
		for (c = names; *c; c++)
		{
			if (*c == 'w') halo2_test_keys |= 1UL << HALO_KEYBOARD_MOVE_FORWARD;
			if (*c == 's') halo2_test_keys |= 1UL << HALO_KEYBOARD_MOVE_BACKWARD;
			if (*c == 'a') halo2_test_keys |= 1UL << HALO_KEYBOARD_STRAFE_LEFT;
			if (*c == 'd') halo2_test_keys |= 1UL << HALO_KEYBOARD_STRAFE_RIGHT;
			/* (the weapons' keys: fire, grenade, action, switch weapon, flashlight; the modes' own - left hand,
			left fire, equipment) */
			if (*c == 'f') halo2_test_keys |= 1UL << HALO_KEYBOARD_FIRE;
			if (*c == 'g') halo2_test_keys |= 1UL << HALO_KEYBOARD_THROW_GRENADE;
			if (*c == 'e') halo2_test_keys |= 1UL << HALO_KEYBOARD_ACTION;
			if (*c == 'y') halo2_test_keys |= 1UL << HALO_KEYBOARD_SWITCH_WEAPON;
			if (*c == 't') halo2_test_keys |= 1UL << HALO_KEYBOARD_FLASHLIGHT;
			if (*c == 'k') halo2_test_keys |= 1UL << HALO_KEYBOARD_DUAL_WIELD;
			if (*c == 'l') halo2_test_keys |= 1UL << HALO_KEYBOARD_FIRE_LEFT;
			/* (reload, and the left weapon's reload) */
			if (*c == 'r') halo2_test_keys |= 1UL << HALO_KEYBOARD_RELOAD;
			if (*c == 'o') halo2_test_keys |= 1UL << HALO_KEYBOARD_RELOAD_LEFT;
			if (*c == 'q') halo2_test_keys |= 1UL << HALO_KEYBOARD_EQUIPMENT;
		}
		ph_probe.keys_ticks = n;
		if (n <= 0)
			halo2_test_keys = 0;
		platform_log("gp %ld phys: keys %s (%lx) for %ld ticks", (long)game_time_get(), names, halo2_test_keys, n);
	}
	else if (sscanf(command, "layout %f", &a) == 1)
	{
		/* ("layout N": the first pad's stick layout - 0 default, 1 southpaw, 2 legacy, 3 legacy southpaw) */
		void input_abstraction_test_stick_layout(short controller_index, short layout);

		input_abstraction_test_stick_layout(0, (short)a);
		platform_log("gp %ld phys: stick layout %d", (long)game_time_get(), (int)a);
	}
	else if (!strcmp(command, "revertland"))
	{
		ph_probe.revert_landing = TRUE;
		platform_log("gp %ld phys: revertland armed", (long)game_time_get());
	}
	else if (!strcmp(command, "landreset"))
	{
		ph_probe.reset_landing = TRUE;
		platform_log("gp %ld phys: landreset armed", (long)game_time_get());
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

	/* (a revert or a new map is seen every tick, not only inside a rule) */
	ph_tables_check();
	if (ph_probe.keys_ticks > 0 && --ph_probe.keys_ticks == 0)
	{
		halo2_test_keys = 0;
		platform_log("gp %ld phys: keys let go", tick);
	}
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
