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

The current (h3_water_current): each volume's flow direction times
HALO_H3_WATER_CURRENT (0.5 wu/s), times 1 + HALO_H3_WATER_RAPID (4) x the
sine of its slope angle (Valhalla's rapid: 1.9 wu/s) - speeds are choices:
the map has a direction and an angle only. A biped wading takes up to
HALO_H3_WATER_BIPED_CURRENT (0.6) of it by its depth; a vehicle is dragged
toward it by its own water friction; a loose item by its drag.
Vehicles (HALO_H3_WATER_VEHICLES=0: the stand-in's values): each kind's
buoyancy and water drag from Halo 3's data - its physics model's hull
(mass, the shapes' volume and size: its density against the water
material's 1000 kg/m^3, or its own water density's flotation ratio) and the
water material's drag k and e - written into its made physics tag.
Items: flotation by their Halo 3 water density (the flotation ratios), drag
HALO_H3_WATER_ITEM_DRAG (0.06 a tick, a choice) and the current.
Ripples: rings for steps, wakes and splashes, drawn by the water pass.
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

/* (the level's make) an object's Halo 3 water density (its object
definition's 0x1B: 0 default, 1 super floater .. 5 super sinker, 6 none) by
its tag's name; the globals' water material's flotation ratios (super
floater .. super sinker) and drag (k, q, e) */
void h3_water_density_add(
	char const *name,
	int density);
void h3_water_material_set(
	float const flotation[5],
	float const drag[3]);

/* the current at a point: its velocity (world units a second; the volume's
flow direction times HALO_H3_WATER_CURRENT, more on a sloping volume) and
the depth there; FALSE over no volume */
boolean h3_water_current(
	float const point[3],
	float current[3],
	float *depth);

/* (rasterizer_xbox_water.c) the ripples nearest the camera, at most
maximum (16): x y, age in seconds, strength each (zeros past the count);
parameters their speed, width, fade a second and wave number. The count */
long h3_water_ripples(
	real camera_x,
	real camera_y,
	float ripples[][4],
	long maximum,
	float parameters[4]);

/* (halo2_mode.c) a tick: HALO_H3_WATER_LOG's objects in the water */
void h3_water_update(void);

#endif
