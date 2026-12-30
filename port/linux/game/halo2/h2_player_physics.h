/*
H2_PLAYER_PHYSICS.H

port: the physics a Halo 2 level plays by that Halo 2 keeps in the engine, not
in a tag: its gravity (h2_player_physics.c).
*/

#ifndef __H2_PLAYER_PHYSICS_H
#define __H2_PLAYER_PHYSICS_H

#include "cseries/cseries.h"

/* Halo 2's gravity, world units a second squared (its physics settings' first
value); Halo CE's is 3.2087 */
#define H2_GRAVITY_PER_SECOND 4.1712594f

/* a map was loaded (cache_files.c): on a converted Halo 2 level (scenario
h2\...) global_gravity is Halo 2's, on any other map Halo CE's */
void h2_player_physics_map_loaded(char const *scenario_name);

/* whether the loaded level is a converted Halo 2 one */
boolean h2_player_physics_level(void);

/* (bipeds.c) a walking biped that met no ground this tick held to the ground
it ran over (Halo 2's walking over a rise): TRUE, its position and velocity
set and the ground added after its collision_count collisions */
struct collision_plane;
boolean h2_player_physics_ground_hold(long biped_index, boolean walking, unsigned long collision_flags, real height, real width,
	real minimum_normal_k, real_point3d *position, real_vector3d *velocity, struct collision_plane *collisions, short collision_count);

/* (bipeds.c) Halo 2's falls on a Halo 2 level: no landing damage, and in
multiplayer no fatal fall either (h2_player_physics.c) */
enum
{
	H2_FALLS_ENGINE,
	H2_FALLS_FATAL_ONLY,
	H2_FALLS_NONE
};
long h2_player_physics_fall_rule(void);

#endif
