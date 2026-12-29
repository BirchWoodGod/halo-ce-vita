/*
STRUCTURE_CULLING.H

Conservative geometry tests for the structure's visible surface walk.
*/

#ifndef STRUCTURE_CULLING_H
#define STRUCTURE_CULLING_H

#include "cseries.h"
#include "math/real_math.h"

/* ---------- constants */

enum
{
	_structure_culling_triangle_frustum_bit,
	_structure_culling_bucket_facing_bit,
	_structure_culling_triangle_facing_bit,
	_structure_culling_finer_buckets_bit,
	_structure_culling_near_first_bit,
	NUMBER_OF_STRUCTURE_CULLING_TESTS
};

enum
{
	_structure_culling_facing_away,
	_structure_culling_facing_toward,
	_structure_culling_facing_mixed
};

/* ---------- structures */

struct structure_bsp;
struct profile_section;

struct structure_culling_cone
{
	real_point3d center;
	real radius;
	real_vector3d axis;
	real cutoff;
};

struct structure_culling_split_surface
{
	long surface_index;
	real_point3d centroid;
	real_vector3d normal;
	boolean facing_eligible;
};

struct structure_culling_pairing
{
	long surface_index;
	short material_index;
	boolean testable; /* ownerless or invalid-vertex subcluster pairings stay visible without triangle tests */
};

/* ---------- globals */

extern struct profile_section render_structure_visibility_subcluster_traversal;
extern struct profile_section render_structure_visibility_surface_traversal;

/* ---------- prototypes */

boolean structure_culling_triangle_outside(
	real_plane3d const planes[6], real_point3d const *point0, real_point3d const *point1, real_point3d const *point2);
boolean structure_culling_triangle_faces_away(
	real_point3d const *camera, real_point3d const *point0, real_point3d const *point1, real_point3d const *point2);
void structure_culling_cone_build(struct structure_culling_cone *cone, long triangle_count, real_point3d const *points);
/* away and toward apply to every triangle; mixed leaves each triangle to be tested */
short structure_culling_cone_facing(struct structure_culling_cone const *cone, real_point3d const *camera);
/* 0 is outside, 1 intersects a plane, and 2 is fully inside all six planes */
short structure_culling_box_test(real_plane3d const planes[6], real_rectangle3d const *box);
/* reserve one end slot per input surface; zero means there was not enough room */
long structure_culling_split(
	struct structure_culling_split_surface *surfaces, long surface_count, long *bucket_ends, long maximum_buckets);
/* the caller resolves group materials or first owners into the same flat table */
long structure_culling_gather_pairings(long const *list, long list_count, boolean from_surface_list,
	short group_material, long surface_count, short const *surface_materials, long const *material_vertex_counts,
	word const *surface_vertex_indices, struct structure_culling_pairing *pairings);
#ifdef HALO_XBOX_CONSOLE
/* (the original Xbox build draws the structure as the Xbox did: its 64 MB
has no room for the buckets, and the culling file isn't built there) */
#define structure_culling_structure_bsp_loaded() ((void)0)
#define structure_culling_load_settings() ((void)0)
#define structure_culling_dispose() ((void)0)
#define structure_culling_traverse(structure) ((void)(structure), FALSE)
#else
void structure_culling_structure_bsp_loaded(void);
void structure_culling_load_settings(void);
void structure_culling_dispose(void);
#endif
void structure_culling_order_clusters(short *order, real const *distances, short count);
#ifndef HALO_XBOX_CONSOLE
boolean structure_culling_traverse(struct structure_bsp *structure);
#endif
void structure_culling_set_tests(long tests);
void structure_culling_debug(boolean enable);
void structure_culling_render_debug(void);

/* (structure_culling.c) the culling's tests for the level loading: the build's setting, or on the Vita's Halo 2/3 build
on for a Halo 3 level */
#if defined(HALO_VITA) && defined(HALO_HALO2)
long structure_culling_h3_tests(long tests, long enabled);
#define STRUCTURE_CULLING_TESTS(tests, enabled) structure_culling_h3_tests((tests), (enabled))
#else
#define STRUCTURE_CULLING_TESTS(tests, enabled) (tests)
#endif

/* (structure_culling_console.inc, at the end of structure_culling.c) a console whose processor is what holds its frame
(HALO_CONSOLE_LEVEL_WALKS) walks the buckets a shorter way that submits the same surfaces: its own tables made after
the culling's, let go with them, and the walk taken in place of the one in structure_culling_traverse while they are
there and the debug view is off. Nothing elsewhere */
#ifdef HALO_CONSOLE_LEVEL_WALKS
void structure_culling_console_dispose(void);
void structure_culling_console_built(struct structure_bsp *structure);
boolean structure_culling_console_walk(struct structure_bsp *structure, real_plane3d *planes, short const *order);
/* the walk may run beside the frame on a thread of its own: over, and its surfaces marked, when this returns (before
anything reads render.environment_surface_flags or its count, and before the next visibility) */
void structure_culling_console_join(void);
#define STRUCTURE_CULLING_CONSOLE_JOIN() structure_culling_console_join();
#define STRUCTURE_CULLING_CONSOLE_DISPOSE() structure_culling_console_dispose();
#define STRUCTURE_CULLING_CONSOLE_BUILT(structure) structure_culling_console_built(structure);
#define STRUCTURE_CULLING_CONSOLE_WALK(structure, planes, order, section) \
	if (structure_culling_console_walk((structure), (planes), (order))) { profile_exit((*(section))); return TRUE; }
#else
#define STRUCTURE_CULLING_CONSOLE_DISPOSE()
#define STRUCTURE_CULLING_CONSOLE_BUILT(structure)
#define STRUCTURE_CULLING_CONSOLE_WALK(structure, planes, order, section)
#define STRUCTURE_CULLING_CONSOLE_JOIN()
#endif

/* (structure_culling.c) whether a structure BSP's tables are built as it loads: always, but on the Vita's Halo 2/3
build only while a test is on - a Halo 2 level's culling is off there, as Halo CE's, and the tables' build takes a
scratch sized for the worst case from the game's heap: 7.4 MB at Outskirts' first BSP and 8.4 MB at its intro's,
which found the heap full */
#if defined(HALO_VITA) && defined(HALO_HALO2)
#define STRUCTURE_CULLING_BUILT(tests) ((tests) != 0)
#else
#define STRUCTURE_CULLING_BUILT(tests) TRUE
#endif

#endif
