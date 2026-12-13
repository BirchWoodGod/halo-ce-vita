/*
POINT_LEAF_CACHE.H

(port) The cells of the structure's bsp the particles and contrail points
were last found in, for their point physics' collision tests:
point_leaf_cache.c
*/

#ifndef __POINT_LEAF_CACHE_H
#define __POINT_LEAF_CACHE_H
#pragma once

/* (behind HALO_CONSOLE_COLLISION_CACHES, halo_console_features.h: on the consoles
that turn the collision caches on; the desktop builds stay as they were) */
#ifdef HALO_CONSOLE_COLLISION_CACHES

/* ---------- constants */

/* whose cell (point_leaf_cache.c): the key is the kind (<< 16) and the
datum's absolute index; NONE none */
enum
{
	_point_leaf_particle,
	_point_leaf_contrail_point,
	NUMBER_OF_POINT_LEAF_KINDS
};

/* the absolute indices with a cell: the whole pool on a console (1024 particles
and 1024 contrail points: 64 KB of statics), the first 2048 and 1024 of a
desktop build's larger pools (96 KB), or the first HALO_CONSOLE_POINT_LEAF_CELLS
of each where the console says (the original Xbox's 256: 16 KB); later ones
walk */
#define POINT_LEAF_CELLS_UP_TO(pool, most) ((pool) < (most) ? (pool) : (most))
#ifdef HALO_CONSOLE_POINT_LEAF_CELLS
#define POINT_LEAF_PARTICLE_CELLS_MOST HALO_CONSOLE_POINT_LEAF_CELLS
#define POINT_LEAF_CONTRAIL_POINT_CELLS_MOST HALO_CONSOLE_POINT_LEAF_CELLS
#else
#define POINT_LEAF_PARTICLE_CELLS_MOST 2048
#define POINT_LEAF_CONTRAIL_POINT_CELLS_MOST 1024
#endif
enum
{
	POINT_LEAF_PARTICLE_CELLS = POINT_LEAF_CELLS_UP_TO(HALO_PORT_MAXIMUM_PARTICLES, POINT_LEAF_PARTICLE_CELLS_MOST),
	POINT_LEAF_CONTRAIL_POINT_CELLS =
		POINT_LEAF_CELLS_UP_TO(HALO_PORT_MAXIMUM_CONTRAIL_POINTS, POINT_LEAF_CONTRAIL_POINT_CELLS_MOST),
};

#define POINT_LEAF_KEY(kind, datum_index) (((long)(kind) << 16) | ((datum_index) & 0xFFFF))

/* ---------- structures */

/* (32 bytes: a particle's cell in one cache line) */
struct point_leaf_cell
{
	/* the walked point */
	real_point3d center;
	/* the least distance to the other planes, less the center's error; 0 or
	less: nothing known */
	real reach;
	long leaf_index;
	/* the nearest planes' indices, complemented (~) for their back sides */
	long signed_plane_indices[3];
};

/* ---------- globals */

/* (how many leaf lookups came to the cache, and how many it answered) */
extern unsigned long point_leaf_cache_points, point_leaf_cache_point_hits;

/* A port that runs the game's tick on a thread of its own, while another thread
could move particles too, points this at a function that says whether the
calling thread is the tick's: only that thread uses the cells, others walk as
before. NULL (the default): every thread is the tick's, as on every build today */
extern boolean (*point_leaf_cache_tick_thread)(void);

/* ---------- prototypes */

/* bsp3d_test_point(global_bsp3d_get(), 0, point), answered from the key's
cell when the point is well inside it (a walk otherwise, which the key's cell
then remembers) */
long point_leaf_cache_leaf_from_point(long key, real_point3d const *point);

/* bsp3d_test_point(global_bsp3d_get(), 0, point), its cell kept in the seed
for a datum yet to be made (point_leaf_cache_seed_store gives it the cell) */
long point_leaf_cache_seed(real_point3d const *point, struct point_leaf_cell *seed);
void point_leaf_cache_seed_store(long key, struct point_leaf_cell const *seed);

/* scenario_location_from_point, its leaf from point_leaf_cache_leaf_from_point
and point_leaf_cache_seed (scenario.c) */
struct location;
void scenario_location_from_point_keyed(struct location *location, real_point3d const *point, long key);
void scenario_location_from_point_seed(struct location *location, real_point3d const *point,
	struct point_leaf_cell *seed);

/* ---------- inline code */

/* on the tick's thread (or the only one): other threads walk as before */
static __inline__ boolean point_leaf_cache_usable(
	void)
{
	return !point_leaf_cache_tick_thread || point_leaf_cache_tick_thread();
}

#endif /* HALO_CONSOLE_COLLISION_CACHES */

#endif
