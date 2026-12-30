/*
H2_PLAYER_PHYSICS.C

port: Halo 2's gravity on a Halo 2 level. Halo 2 sets its gravity in the engine
(its physics settings, reset for each level: 4.1712594 world units a second
squared, where Halo CE's is 3.2087), not in a tag, so a converted level gets it
here, when it is loaded, and any other map gets Halo CE's back. This one value
(HALO_H2_STOCK_PLAYER_PHYSICS: none of this player physics - this, the biped's
jump, landings and slopes and the globals' look and falls - for a comparison)
is what the biped's jump height, the fall of a grenade or a projectile, an
item's drop and the falling damage's speeds all follow (global_gravity, a
distance a tick squared): a Halo 2 jump of 3.08 world units a second rises
3.08^2 / (2 * 4.17) = 1.14 where Halo CE's 2.10 rises 0.69.
(Observed in the retail Xbox game: a standing jump
2.941 wu/s after its first tick, 0.139 wu/s less each tick - 4.17 wu/s^2 -,
its apex 1.086 wu up; this engine's the same tick for tick.)
*/

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "physics/physics.h"
#include "physics/collision_features.h"
#include "physics/collisions.h"
#include "h2_player_physics.h"
#include "game/game_engine.h"

#include <stdlib.h>
#include <string.h>

/* ---------- constants */

/* Halo CE's (physics.c) */
#define CE_GRAVITY 0.0035651792f

/* (the ground's hold) the steepest drop a walking biped is held to the ground
over, world units down for each one along (1: 45 degrees), and the most it is
pulled down in a tick */
#define GROUND_HOLD_SLOPE 1.0f
#define GROUND_HOLD_MAXIMUM 0.15f
/* (collision_bsp.c's surface flags) a climbable surface, ground at any slope */
#define COLLISION_SURFACE_CLIMBABLE_BIT 2

/* ---------- globals */

/* (not static - h2_level_fast.h reads it inline) */
boolean h2_player_physics_is_level;

/* ---------- public code */

void h2_player_physics_map_loaded(
	char const *scenario_name)
{
	h2_player_physics_is_level = scenario_name && !strncmp(scenario_name, "h2\\", 3) && !getenv("HALO_H2_STOCK_PLAYER_PHYSICS");
	global_gravity = h2_player_physics_is_level ?
		H2_GRAVITY_PER_SECOND / (real)(TICKS_PER_SECOND * TICKS_PER_SECOND) : CE_GRAVITY;
}

boolean h2_player_physics_level(
	void)
{
	return h2_player_physics_is_level;
}

/* (bipeds.c, a walking biped's move, when it met no ground) Halo 2 keeps a
walking character on the ground it runs over: across a rise, or along a
rock's steep face, its feet stay down and it walks on. Halo CE's move leaves
the ground at every rise it runs up and over and whenever all it touches is
too steep to stand on - a biped on a Halo 2 level's rolling ground
(Coagulation's) went airborne for a few ticks at each one, its legs in the
airborne pose, then back in the run from its first frame, again and again.
So on a Halo 2 level a biped that was on the ground and met none it can stand
on is moved down onto such ground within its tick's horizontal move
(GROUND_HOLD_SLOPE), if there is any, and its velocity off that ground taken
away: TRUE, that ground added after the collisions. Not off a ledge (no
ground that near), not once it jumps or is thrown (airborne already).
HALO_H2_GROUND_HOLD=0: as Halo CE */
boolean h2_player_physics_ground_hold(
	long biped_index,
	boolean walking,
	unsigned long collision_flags,
	real height,
	real width,
	real minimum_normal_k,
	real_point3d *position,
	real_vector3d *velocity,
	struct collision_plane *collisions,
	short collision_count)
{
	static int enabled = -1;
	struct collision_plane found[4];
	real_point3d down_position;
	real_vector3d down, down_velocity;
	real reach, away;
	short count, i, best = NONE;

	if (enabled < 0)
		enabled = !(getenv("HALO_H2_GROUND_HOLD") && !atoi(getenv("HALO_H2_GROUND_HOLD")));
	if (!h2_player_physics_is_level || !enabled || !walking)
		return FALSE;
	/* (ground met this tick: as Halo CE) */
	for (i = 0; i < collision_count; i++)
	{
		if (collisions[i].plane.n.k >= minimum_normal_k || TEST_FLAG(collisions[i].flags, COLLISION_SURFACE_CLIMBABLE_BIT))
			return FALSE;
	}
	reach = square_root(velocity->i * velocity->i + velocity->j * velocity->j) * GROUND_HOLD_SLOPE +
		MAX(velocity->k, 0.0f) + 0.01f;
	if (reach > GROUND_HOLD_MAXIMUM)
		reach = GROUND_HOLD_MAXIMUM;
	down.i = 0.0f;
	down.j = 0.0f;
	down.k = -reach;
	count = collision_move_pill(collision_flags, position, &down, height, width, biped_index, &down_position, &down_velocity,
		NUMBEROF(found), found);
	for (i = 0; i < count; i++)
	{
		if (found[i].plane.n.k >= minimum_normal_k && (best == NONE || found[i].plane.n.k > found[best].plane.n.k))
			best = i;
	}
	if (best == NONE)
		return FALSE;
	*position = down_position;
	away = dot_product3d(&found[best].plane.n, velocity);
	if (away > 0.0f)
	{
		velocity->i -= found[best].plane.n.i * away;
		velocity->j -= found[best].plane.n.j * away;
		velocity->k -= found[best].plane.n.k * away;
	}
	collisions[collision_count] = found[best];
	return TRUE;
}

/* (bipeds.c biped_falling_damage, a landing or a fall) Halo 2's falls. Halo 2
has no graded landing damage at all: its only falling rule is the fatal fall,
a walking biped falling faster than the globals' fatal speed is killed, and
multiplayer skips even that (kill volumes still kill).
Halo 2: kirklandsig/halo2-decompiled characters/bipeds.cpp:3750
biped_check_fatal_descent @0xe3700 ("if (g_current_game->game_mode ==
_game_mode_multiplayer) return;"), the same function unchanged in TU1 @0xe36e0,
TU2 @0xe39c0, TU3 @0xe4d30; the falling damage globals hold no landing-damage
use anywhere in the game code. This engine gave a hard landing Halo CE's
graded damage on a Halo 2 level, in multiplayer too.
H2_FALLS_ENGINE: not a Halo 2 level (Halo CE's own rule); H2_FALLS_FATAL_ONLY:
the fatal fall only (a campaign); H2_FALLS_NONE: nothing (multiplayer) */
long h2_player_physics_fall_rule(
	void)
{
	if (!h2_player_physics_is_level)
		return H2_FALLS_ENGINE;
	return game_engine_running() ? H2_FALLS_NONE : H2_FALLS_FATAL_ONLY;
}
