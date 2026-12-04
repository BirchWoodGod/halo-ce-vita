/*
H3_WATER.H

port: Halo 3's water volumes on a Halo 3 level (the structure design tag's
water instances: Valhalla's river and pools). Halo CE's water is a fog plane
a cluster names (scenario.c); Halo 3's is a list of convex volumes, each a
set of planes with one or more facing up (its surface), a flow direction and
a slope angle. h3_level.c reads them when it makes the level; the engine's
own water queries (scenario_location_water_depth, _underwater, the media
test of collisions.c) ask here first on a Halo 3 level, so everything that
already reacts to Halo CE's water - a vehicle's mass points' buoyancy and
drag (physics.c), a grenade's water gravity (projectiles.c), an underwater
sound or effect, an actor's "underwater" - reacts to Halo 3's.

Switches: HALO_H3_WATER=0 (no water: before), HALO_H3_WATER_LOG=1 (the
volumes read, and each biped's wading every second), HALO_H3_WATER_WADE=k (a
wading biped's speed scale at full depth: 1 - k; default 0.35, 0 none),
HALO_H3_WATER_SINK=v (a biped under the water sinks at most v world units
a second; default 1, 0 none). The wade and the sink are choices, not values
from the map.
*/

#ifndef __H3_WATER_H
#define __H3_WATER_H

#include "cseries.h"

enum
{
	H3_WATER_MAXIMUM_VOLUMES = 64,
	H3_WATER_MAXIMUM_PLANES = 12,
};

/* (the level's make) no volumes: a new level's list begun */
void h3_water_begin(void);

/* (the level's make) a volume: its planes (i j k d: inside where i x + j y +
k z <= d), its debug triangles' bounds (lo, hi; NULL: none), its flow
direction and slope angle (radians); FALSE if the list is full */
boolean h3_water_add(
	float const (*planes)[4],
	long plane_count,
	float const *lo,
	float const *hi,
	float const flow[3],
	float angle);

/* (the level's make, it made) the list begun is the level's */
void h3_water_commit(void);

/* the volumes the level has (0: none, or not a Halo 3 level) */
long h3_water_volume_count(void);

/* the water's depth at a point (positive under the surface, negative above
it, over a volume's footprint); FALSE if it is over none (and no Halo 3
water: not a Halo 3 level, HALO_H3_WATER=0) */
boolean h3_water_depth(
	float const point[3],
	float *depth);

/* (scenario.c) Halo CE's answers made Halo 3's on a Halo 3 level with
water: the depth (REAL_MIN outside every volume) and underwater */
real h3_water_depth_override(
	void const *point,
	real ce_depth);
boolean h3_water_underwater_override(
	void const *point,
	boolean ce_underwater);

/* (collisions.c) a vector from point through the water's surface: its t
(0..1 along vector, before *t), the surface's plane facing where it came
from; FALSE if it does not cross one (or is not a Halo 3 level) */
boolean h3_water_surface_crossing(
	void const *point,
	void const *vector,
	real *t,
	void *plane);

/* (bipeds.c) a player-physics biped's desired movement in a tick, slowed
when it wades (real_vector3d) */
void h3_water_biped_movement(
	long biped_index,
	void *movement);

/* (halo2_mode.c) a tick: HALO_H3_WATER_LOG's objects in the water */
void h3_water_update(void);

#endif
