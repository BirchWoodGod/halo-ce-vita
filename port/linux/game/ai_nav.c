/*
AI_NAV.C

(port) A map's navigation for computer-controlled characters, beyond the
engine's own path searches: the knowledge of a level the multiplayer bots
were given (Chupathingy #1000), kept here so any AI can use it (Forge's
characters first; the bots' own searches can move onto it).

The engine's searches (source/ai/path.c) walk the level's walkable surfaces
across the edges they share, and nothing else: a ledge a player jumps onto,
a balcony he drops off, a railing he hops over are not ways to them, and
neither are the teleporters. A character whose goal was on ground its
search never reached walked as near as it came and on in a straight line,
into the wall between.

Here, once a map (a bounded step a tick, the same from run to run):

- The walkable copy: the level's walkable surfaces as path.c reads them,
  copied, less the surfaces under a machine that stands in the way (a door
  that never opens), less those with no room above them (under a ramp, in
  a wall's foot), plus the ramps a biped walks up that the AI's surfaces
  leave out. A second copy for vehicles. ai_nav_structure hands either to
  a path search (path_state's structure); the level itself is untouched.
- The regions: the walkable surfaces joined across their shared edges (a
  union of each with its walkable neighbours), so that whether a search can
  get from one surface to another is known before it is asked.
- The jumps: from each walkable surface's open edges (a wall's foot, a
  ledge's lip, a balcony's rail), a few points along each, the ground a few
  steps out beyond them looked for among the walkable surfaces (a grid of
  their extents; no rays): higher by no more than the biped jumps (its
  tag's jump velocity against the gravity, crouched in the air: the feet
  come up), lower by no more than it falls unharmed (the globals' falling
  damage), or level across a gap. One a place (three units) for each pair
  of regions and kind; those between regions first, then those within one
  (a shortcut). Each is tested with a few rays (room to rise at the edge,
  over the lip at the landing's height, nothing between the edge and the
  ground below, room to stand on the landing; a railing in the way a jump
  clears makes it a jump over the railing), and kept.
- The hops: the jumps, and the teleporters and ladders a user adds
  (ai_nav_add_teleporter); the way from one region to another is a search
  over them (Dijkstra's, straight lines between them): ai_nav_route gives
  the first hop to take, by the kinds of hops the caller takes.

A hop that fails a user (it does not come out where the hop goes) is left be
a while, and for the map after three failures with none taken.

What a user learns as it plays closes more of the copies, for the map: the
surfaces under scenery or a machine its path's obstacle avoidance found no
way past (ai_nav_close_object: Sidewinder's blast door is scenery, which the
level's surfaces run under), and those before a vehicle that stuck there,
to the vehicles' copy alone (ai_nav_close_for_vehicles: a bank a biped
walks up). A user whose searches run on another thread is told before the
copies are let go (ai_nav_set_release), and stops them.

Kept with no caller yet: ai_nav_jump_height. The multiplayer bots
(mpbots.c) search over the walkable copies and take the hops; Forge's characters (#1809) use ai_nav_route_kinds
(forge_ai_move.inc).
*/

#include "halo_port_features.h"

#if HALO_AI_NAV

#include "cseries.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "physics/physics.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "devices/devices.h"
#include "devices/device_definitions.h"
#include "objects/object_types.h"

#include "ai_nav.h"
#include "ai/path.h"
#include "game/players.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ai_nav_vita.h"
void platform_log(char const *format, ...);

/* ---------- constants */

/* a pathfinding surface's flag: walkable (path.c's) */
#define NAV_WALKABLE_BIT 6
/* (a Halo 3 level's added surface: halo2/h3_level_nav.inc) */
#define NAV_ADDED_BIT 5
/* the corners of a surface looked at (its ring of edges) */
#define NAV_CORNERS 16
/* the walkable surfaces' grid: cells this wide, hashed into these buckets */
#define NAV_CELL 2.0f
#define NAV_BUCKETS 16384
/* the work of a tick: surfaces joined, put in the grid, whose edges are
looked at; jumps tested (a few rays each) */
#define NAV_REGIONS_A_TICK 250
#define NAV_GRID_A_TICK 50
/* (and the work of a tick, whatever the surfaces: the grid's cells filled,
the edges' look-ups) */
#define NAV_GRID_WORK_A_TICK 300
#define NAV_EDGES_WORK_A_TICK 600
#define NAV_EDGES_A_TICK 30
#define NAV_TESTS_A_TICK 1
/* the jumps found, before they are tested: one a place this wide for each
two regions and kind */
#define NAV_CANDIDATES 3072
#define NAV_CANDIDATE_SLOTS 8192
#define NAV_PLACE 3.0f
/* a jump within one region is kept when it goes up or down this much at
least (else the walk is beside it) */
#define NAV_SAME_REGION_RISE 0.8f
/* the start regions whose reach is kept */
#define NAV_REACH_CACHE 16

enum
{
	_nav_phase_idle = 0,
	_nav_phase_regions,
	_nav_phase_grid,
	_nav_phase_edges,
	_nav_phase_tests,
	_nav_phase_done,
	_nav_phase_none,
};

struct nav_candidate
{
	long from_surface;
	long to_surface;
	long from_region;
	long to_region;
	real_point3d edge;
	real_vector3d out;
	real_point3d over;
	real_point3d landing;
	real distance;
	real rise;
	short kind;
};

/* ---------- globals */

static struct
{
	short phase;
	struct structure_bsp const *structure;
	long surface_count;
	long *region;
	long *parent;
	long region_count;
	long walkable_count;
	long largest_region;
	long largest_region_size;
	long cursor;
	/* the grid: a bucket's first entry, and the entries (a surface, the next) */
	long buckets[NAV_BUCKETS];
	long *entry_surface;
	long *entry_next;
	/* each surface's extent across (low x, low y, high x, high y), for the
	grid's look-ups to pass over those not under a point at once */
	real *extents;
	long entry_count;
	long entry_capacity;
	/* the jumps found, those between regions first: a slot's candidate */
	struct nav_candidate *candidates;
	long candidate_count;
	long *slots;
	long tested;
	long kept_by_kind[NUMBER_OF_AI_NAV_HOPS];
	long kept_joining;
	long rejected;
	long dropped;
	/* the hops (the teleporters and ladders added first), and by the region
	they are taken from: the first of each region's, in turn */
	struct ai_nav_hop hops[AI_NAV_MAXIMUM_HOPS];
	long hop_count;
	long hop_from_region[AI_NAV_MAXIMUM_HOPS];
	long hop_to_region[AI_NAV_MAXIMUM_HOPS];
	long *region_first_hop;
	long hop_order[AI_NAV_MAXIMUM_HOPS];
	boolean hops_indexed;
	/* the biped's jump */
	boolean biped_known;
	real jump_height;
	real crouch_gain;
	real safe_drop;
	real up_maximum;
	/* the least up a surface's normal is that the biped walks on (its tag's
	runtime minimum), and the surfaces so joined to the regions: a ramp the
	AI's walkable surfaces leave out (Prisoner's, Wizard's) */
	real minimum_normal_k;
	byte *ramp;
	long ramp_count;
	long ramp_cursor;
	long ramp_joins;
	long roof_cursor;
	long roofed_count;
	/* the regions a start region reaches (a bit each), the latest kept */
	struct
	{
		long start_region;
		long stamp;
		long hop_generation;
		unsigned long *bits;
	} reach[NAV_REACH_CACHE];
	long reach_stamp;
	long hop_generation;
	long started_tick;
	long made_tick;
	/* the work of the tick's step so far (NAV_*_WORK_A_TICK), and the
	surface's edge the edges' step goes on from */
	long work;
	long edge_cursor;

	/* debug.txt's line */
	long routes_asked;
	long routes_found;
	long routes_none;
	long hop_successes[NUMBER_OF_AI_NAV_HOPS];
	long hop_failures[NUMBER_OF_AI_NAV_HOPS];
} nav;

/* (the added floors, below) */
boolean halo3_mode_active(void);
boolean ai_nav_added_surfaces(void);

/* ---------- small helpers */

static real nav_distance3d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;

	return (real)sqrt(dx * dx + dy * dy + dz * dz);
}

static struct collision_bsp const *nav_bsp(void)
{
	if (!nav.structure || nav.structure->collision_bsp.count <= 0)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&nav.structure->collision_bsp, 0, struct collision_bsp);
}

/* (a Halo 3 level with added surfaces: those alone are the navigation's. The level's own walkable ones keep
their flag for the engine's actors, which stand on them and search across them as before; here their
copies among the added ones are walked in their place) */
static boolean nav_walkable(long surface_index)
{
	byte const *flags = (byte const *)xbox_pointer(nav.structure->pathfinding_surfaces.address);

	if (surface_index < 0 || surface_index >= nav.surface_count || !TEST_FLAG(flags[surface_index], NAV_WALKABLE_BIT))
		return FALSE;
	return TEST_FLAG(flags[surface_index], NAV_ADDED_BIT) || !ai_nav_added_surfaces();
}

/* a surface's corners (its ring of edges) and the surface across each edge
(NONE for none); 0 for one not the bsp's */
static long nav_corners(struct collision_bsp const *bsp, long surface_index, real_point3d *corners, long *neighbours)
{
	struct collision_surface const *surface;
	long edge_index, count = 0;

	if (surface_index < 0 || surface_index >= bsp->surfaces.count)
		return 0;
	surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);
	edge_index = surface->first_edge_index;
	do
	{
		struct collision_edge const *edge;
		boolean right;

		if (edge_index < 0 || edge_index >= bsp->edges.count)
			return 0;
		edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
		right = edge->surface_indices[1] == surface_index;
		if (!VALID_INDEX(edge->vertex_indices[right], bsp->vertices.count))
			return 0;
		corners[count] = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[right], struct collision_vertex)->point;
		if (neighbours)
			neighbours[count] = edge->surface_indices[!right];
		count++;
		edge_index = edge->edge_indices[right];
	} while (edge_index != surface->first_edge_index && count < NAV_CORNERS);
	return count;
}

/* the height of a surface (its corners' plane) at a point across, FALSE when
the point is not over it (or it stands on edge) */
static boolean nav_surface_height(real_point3d const *corners, long count, real x, real y, real *z)
{
	real_vector3d normal = { 0.0f, 0.0f, 0.0f };
	long index, previous;
	boolean inside = FALSE;

	for (index = 0, previous = count - 1; index < count; previous = index++)
	{
		real_point3d const *a = &corners[previous], *b = &corners[index];

		/* (Newell's normal) */
		normal.i += (a->y - b->y) * (a->z + b->z);
		normal.j += (a->z - b->z) * (a->x + b->x);
		normal.k += (a->x - b->x) * (a->y + b->y);
		if ((b->y > y) != (a->y > y) && x < (a->x - b->x) * (y - b->y) / (a->y - b->y) + b->x)
			inside = !inside;
	}
	if (!inside || fabs(normal.k) < 1e-5f)
		return FALSE;
	*z = corners[0].z - (normal.i * (x - corners[0].x) + normal.j * (y - corners[0].y)) / normal.k;
	return TRUE;
}

/* zeroed memory (the game's malloc, debug_memory.c's: its free takes no
other's - calloc is the C library's) */
static void *nav_zeroed(size_t count, size_t size)
{
	void *memory = malloc(count * size);

	if (memory)
		memset(memory, 0, count * size);
	return memory;
}

static unsigned long nav_bucket(long ix, long iy)
{
	return ((unsigned long)ix * 73856093UL ^ (unsigned long)iy * 19349663UL) & (NAV_BUCKETS - 1);
}

static long nav_cell(real value)
{
	return (long)floor(value / NAV_CELL);
}

/* ---------- the memory */

static void nav_free(void)
{
	long index;

	/* (the game's free, debug_memory.c's, takes no NULL) */
	if (nav.region)
		free(nav.region);
	if (nav.parent)
		free(nav.parent);
	if (nav.entry_surface)
		free(nav.entry_surface);
	if (nav.entry_next)
		free(nav.entry_next);
	if (nav.extents)
		free(nav.extents);
	if (nav.candidates)
		free(nav.candidates);
	if (nav.slots)
		free(nav.slots);
	if (nav.region_first_hop)
		free(nav.region_first_hop);
	if (nav.ramp)
		free(nav.ramp);
	for (index = 0; index < NAV_REACH_CACHE; index++)
	{
		if (nav.reach[index].bits)
			free(nav.reach[index].bits);
	}
	nav.region = NULL;
	nav.parent = NULL;
	nav.entry_surface = NULL;
	nav.entry_next = NULL;
	nav.extents = NULL;
	nav.candidates = NULL;
	nav.slots = NULL;
	nav.region_first_hop = NULL;
	nav.ramp = NULL;
	for (index = 0; index < NAV_REACH_CACHE; index++)
		nav.reach[index].bits = NULL;
}

void ai_nav_reset(void)
{
	nav_free();
	csmemset(&nav, 0, sizeof(nav));
	nav.phase = _nav_phase_idle;
}

void ai_nav_set_biped(long biped_definition_index)
{
	struct biped_definition const *definition;
	struct game_globals *globals = scenario_get_game_globals();
	real velocity, harmful = 3.0f;

	if (nav.biped_known || biped_definition_index == NONE)
		return;
	definition = biped_definition_get(biped_definition_index);
	velocity = definition->biped.jump_velocity;
	nav.jump_height = global_gravity > 0.0f ? velocity * velocity / (2.0f * global_gravity) : 0.0f;
	nav.crouch_gain = MAX(0.0f, definition->biped.collision_height_standing - definition->biped.collision_height_crouching);
	/* (the globals' falling damage: its distance's lower bound, a mirror of
	bipeds.c's block, whose first two words are unused) */
	if (globals && globals->falling_damage.count > 0)
	{
		real const *bounds = (real const *)((byte const *)TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0, byte) + 8);

		if (bounds[0] > 0.5f && bounds[0] < 20.0f)
			harmful = bounds[0];
	}
	nav.safe_drop = harmful * 0.9f;
	/* (a jump up kept a little short of the highest: the bot leaves the edge
	running, and lands with its feet tucked) */
	nav.up_maximum = PIN(nav.jump_height * 0.95f + nav.crouch_gain * 0.6f, 0.3f, 2.0f);
	nav.minimum_normal_k = definition->biped.runtime_minimum_normal_k > 0.1f ? definition->biped.runtime_minimum_normal_k :
		(real)cos(definition->biped.maximum_slope_angle);
	if (nav.minimum_normal_k < 0.3f || nav.minimum_normal_k > 0.99f)
		nav.minimum_normal_k = 0.7f;
	nav.biped_known = TRUE;
	platform_log("ai nav: the biped jumps %.2f (velocity %.3f, gravity %.5f), crouched %.2f higher, falls %.2f unharmed; "
		"jumps up %.2f at most, drops %.2f; walks up slopes of normal %.2f", nav.jump_height, velocity, global_gravity,
		nav.crouch_gain, harmful, nav.up_maximum, nav.safe_drop, nav.minimum_normal_k);
}

real ai_nav_jump_height(void)
{
	return nav.biped_known ? nav.jump_height : 0.6f;
}

/* ---------- the regions */

static long nav_find(long surface_index)
{
	while (nav.parent[surface_index] != surface_index)
	{
		nav.parent[surface_index] = nav.parent[nav.parent[surface_index]];
		surface_index = nav.parent[surface_index];
	}
	return surface_index;
}

static boolean nav_begin(void)
{
	struct structure_bsp const *structure = global_structure_bsp_get();
	struct collision_bsp const *bsp;
	long index;

	if (!structure || structure->collision_bsp.count <= 0 || structure->pathfinding_surfaces.count <= 0)
		return FALSE;
	nav.structure = structure;
	bsp = nav_bsp();
	nav.surface_count = MIN((long)bsp->surfaces.count, (long)structure->pathfinding_surfaces.count);
	if (nav.surface_count <= 0)
		return FALSE;
	nav.region = (long *)malloc(sizeof(long) * (size_t)nav.surface_count);
	nav.parent = (long *)malloc(sizeof(long) * (size_t)nav.surface_count);
	nav.ramp = (byte *)nav_zeroed((size_t)nav.surface_count, 1);
	/* (the grid's and the jumps' memory taken as their steps begin, each a
	tick of its own: all at once was the making's longest tick) */
	if (!nav.region || !nav.parent || !nav.ramp)
	{
		platform_log("ai nav: no memory for %ld surfaces", nav.surface_count);
		nav_free();
		return FALSE;
	}
	for (index = 0; index < nav.surface_count; index++)
	{
		nav.parent[index] = index;
		nav.region[index] = NONE;
	}
	nav.cursor = 0;
	return TRUE;
}

/* the grid's memory (its first step), the jumps' (theirs): FALSE for none */
static boolean nav_grid_begin(void)
{
	long index;

	nav.entry_capacity = nav.surface_count * 10 + 64;
	nav.entry_surface = (long *)malloc(sizeof(long) * (size_t)nav.entry_capacity);
	nav.entry_next = (long *)malloc(sizeof(long) * (size_t)nav.entry_capacity);
	nav.extents = (real *)malloc(sizeof(real) * 4 * (size_t)nav.surface_count);
	if (!nav.entry_surface || !nav.entry_next || !nav.extents)
		return FALSE;
	for (index = 0; index < NAV_BUCKETS; index++)
		nav.buckets[index] = NONE;
	return TRUE;
}

static boolean nav_edges_begin(void)
{
	long index;

	nav.candidates = (struct nav_candidate *)malloc(sizeof(struct nav_candidate) * NAV_CANDIDATES);
	nav.slots = (long *)malloc(sizeof(long) * NAV_CANDIDATE_SLOTS);
	if (!nav.candidates || !nav.slots)
		return FALSE;
	for (index = 0; index < NAV_CANDIDATE_SLOTS; index++)
		nav.slots[index] = NONE;
	return TRUE;
}

/* whether a surface is one the biped walks on though not one of the AI's
walkable ones: facing up, no steeper than the biped climbs (a ramp) */
static boolean nav_ramp_surface(struct collision_bsp const *bsp, long surface_index)
{
	real_point3d corners[NAV_CORNERS];
	real_vector3d normal = { 0.0f, 0.0f, 0.0f };
	long count, index, previous;
	real length;

	if (surface_index < 0 || surface_index >= nav.surface_count || nav_walkable(surface_index))
		return FALSE;
	/* (a Halo 3 level with added surfaces: every floor a biped walks is among them, and the level's own
	that face up are not walked here but their copies among the added - not ramps left out) */
	if (ai_nav_added_surfaces())
		return FALSE;
	count = nav_corners(bsp, surface_index, corners, NULL);
	if (count < 3)
		return FALSE;
	for (index = 0, previous = count - 1; index < count; previous = index++)
	{
		real_point3d const *a = &corners[previous], *b = &corners[index];

		normal.i += (a->y - b->y) * (a->z + b->z);
		normal.j += (a->z - b->z) * (a->x + b->x);
		normal.k += (a->x - b->x) * (a->y + b->y);
	}
	length = (real)sqrt(normal.i * normal.i + normal.j * normal.j + normal.k * normal.k);
	/* (the ring's turn: a surface's corners go round it one way, seen from
	its front; up-facing either way taken, the steepness the measure) */
	return length > 1e-4f && (real)fabs(normal.k) / length >= nav.minimum_normal_k;
}

/* a surface the regions take: walkable or a ramp, with room above it (the
level half a biped's height over its middle closes it: a floor going on
under a wall, which joined rooms the wall parts - Chiron TL34's) */
static boolean nav_standable(long surface_index)
{
	return surface_index >= 0 && surface_index < nav.surface_count && nav.ramp[surface_index] != 2 &&
		(nav.ramp[surface_index] == 1 || nav_walkable(surface_index));
}

/* whether a point on a walkable surface has no room above it: the level
within 0.4 over it. On a Halo 3 level a floor carries plates and trims a
hand's breadth thick, each its own piece of the level over the floor that
goes on under it (Orbital's corridors: half its walkable surfaces were
closed so, and its two halves had no way between them): there the point is
open when the first ground looking down from above it is such a tread, no
higher than a step, with room over it. A wall over the floor still closes
it: looking down from above, its top is too high, or the floor itself is
met first */
#define NAV_ROOF_REACH 0.35f
#define NAV_TREAD_HEIGHT 0.4f
#define NAV_TREAD_LOOK_FROM 1.2f
boolean halo3_mode_active(void);

static boolean nav_roofed(real_point3d const *point)
{
	unsigned long both = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_back_facing_surfaces_bit);
	real_vector3d up = { 0.0f, 0.0f, NAV_ROOF_REACH };
	real_vector3d down = { 0.0f, 0.0f, 0.0f };
	struct collision_result collision;
	real_point3d start = *point, tread;

	start.z += 0.05f;
	if (!collision_test_vector(both, &start, &up, NONE, &collision))
		return FALSE;
	if (!halo3_mode_active())
		return TRUE;
	start.z = point->z + NAV_TREAD_LOOK_FROM;
	down.k = -(NAV_TREAD_LOOK_FROM - 0.02f);
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &start,
			&down, NONE, &collision) ||
		collision.plane.n.k < 0.7f || collision.point.z - point->z < 0.02f ||
		collision.point.z - point->z > NAV_TREAD_HEIGHT)
	{
		return TRUE;
	}
	tread = collision.point;
	tread.z += 0.05f;
	return collision_test_vector(both, &tread, &up, NONE, &collision);
}

#define NAV_ROOFS_A_TICK 16
static void nav_roof_test(struct collision_bsp const *bsp, long surface_index)
{
	real_point3d corners[NAV_CORNERS], middle = { 0.0f, 0.0f, 0.0f };
	long count, corner;

	count = nav_corners(bsp, surface_index, corners, NULL);
	if (count < 3)
		return;
	for (corner = 0; corner < count; corner++)
	{
		middle.x += corners[corner].x / (real)count;
		middle.y += corners[corner].y / (real)count;
		middle.z += corners[corner].z / (real)count;
	}
	if (nav_roofed(&middle))
	{
		nav.ramp[surface_index] = 2;
		nav.roofed_count++;
	}
}

/* a step of the unions: each walkable surface with its walkable neighbours,
and a ramp with its walkable or ramp neighbours; then the regions numbered
(the walkable surfaces'), their sizes */
static boolean nav_regions_step(void)
{
	struct collision_bsp const *bsp = nav_bsp();
	long last = MIN(nav.cursor + NAV_REGIONS_A_TICK, nav.surface_count);

	/* (the ramps first, a step a tick: what joins a surface's neighbours
	needs them all) */
	if (nav.ramp_cursor < nav.surface_count)
	{
		long end = MIN(nav.ramp_cursor + NAV_REGIONS_A_TICK, nav.surface_count);

		for (; nav.ramp_cursor < end; nav.ramp_cursor++)
		{
			if (nav_ramp_surface(bsp, nav.ramp_cursor))
			{
				nav.ramp[nav.ramp_cursor] = 1;
				nav.ramp_count++;
			}
		}
		return FALSE;
	}
	/* (then the room above each, a step a tick: a ray each) */
	if (nav.roof_cursor < nav.surface_count)
	{
		long end = nav.roof_cursor, tested = 0;

		for (; nav.roof_cursor < nav.surface_count && tested < NAV_ROOFS_A_TICK; nav.roof_cursor++)
		{
			if (nav.ramp[nav.roof_cursor] == 1 || nav_walkable(nav.roof_cursor))
			{
				nav_roof_test(bsp, nav.roof_cursor);
				tested++;
			}
		}
		(void)end;
		return FALSE;
	}

	for (; nav.cursor < last; nav.cursor++)
	{
		real_point3d corners[NAV_CORNERS];
		long neighbours[NAV_CORNERS];
		long count, corner;

		if (!nav_standable(nav.cursor))
			continue;
		count = nav_corners(bsp, nav.cursor, corners, neighbours);
		for (corner = 0; corner < count; corner++)
		{
			if (nav_standable(neighbours[corner]))
			{
				long a = nav_find(nav.cursor), b = nav_find(neighbours[corner]);

				if (a != b)
				{
					nav.parent[MAX(a, b)] = MIN(a, b);
					if (nav.ramp[nav.cursor] || nav.ramp[neighbours[corner]])
						nav.ramp_joins++;
				}
			}
		}
	}
	if (nav.cursor < nav.surface_count)
		return FALSE;
	{
		long index;
		long *sizes;

		nav.region_count = 0;
		nav.walkable_count = 0;
		for (index = 0; index < nav.surface_count; index++)
		{
			long root;

			if (!nav_walkable(index) || nav.ramp[index] == 2)
				continue;
			nav.walkable_count++;
			root = nav_find(index);
			if (nav.region[root] == NONE)
				nav.region[root] = nav.region_count++;
			nav.region[index] = nav.region[root];
		}
		/* (a ramp joined to walkable ground is in its region: a bot stands
		on one, a goal lies on one; one alone, in none) */
		for (index = 0; index < nav.surface_count; index++)
		{
			long root;

			if (nav.ramp[index] != 1)
				continue;
			root = nav_find(index);
			nav.region[index] = nav.region[root];
		}
		sizes = (long *)nav_zeroed((size_t)MAX(nav.region_count, 1), sizeof(long));
		if (sizes)
		{
			for (index = 0; index < nav.surface_count; index++)
			{
				if (nav.region[index] != NONE)
					sizes[nav.region[index]]++;
			}
			for (index = 0; index < nav.region_count; index++)
			{
				if (sizes[index] > nav.largest_region_size)
				{
					nav.largest_region_size = sizes[index];
					nav.largest_region = index;
				}
			}
			/* (debug: HALO_MPBOT_NAV_LOG, each region's size and extent) */
			if (getenv("HALO_MPBOT_NAV_LOG"))
			{
				long region;

				for (region = 0; region < nav.region_count; region++)
				{
					real_point3d low = { REAL_MAX, REAL_MAX, REAL_MAX }, high = { -REAL_MAX, -REAL_MAX, -REAL_MAX };

					for (index = 0; index < nav.surface_count; index++)
					{
						real_point3d corners[NAV_CORNERS];
						long count, corner;

						if (nav.region[index] != region)
							continue;
						count = nav_corners(bsp, index, corners, NULL);
						for (corner = 0; corner < count; corner++)
						{
							low.x = MIN(low.x, corners[corner].x);
							low.y = MIN(low.y, corners[corner].y);
							low.z = MIN(low.z, corners[corner].z);
							high.x = MAX(high.x, corners[corner].x);
							high.y = MAX(high.y, corners[corner].y);
							high.z = MAX(high.z, corners[corner].z);
						}
					}
					platform_log("ai nav: region %ld: %ld surfaces, (%.1f %.1f %.1f) to (%.1f %.1f %.1f)", region, sizes[region],
						low.x, low.y, low.z, high.x, high.y, high.z);
				}
			}
			free(sizes);
		}
	}
	free(nav.parent);
	nav.parent = NULL;
	nav.cursor = 0;
	return TRUE;
}

/* ---------- the grid */

static boolean nav_grid_step(void)
{
	struct collision_bsp const *bsp = nav_bsp();
	long last = MIN(nav.cursor + NAV_GRID_A_TICK, nav.surface_count);

	for (; nav.cursor < last && nav.work < NAV_GRID_WORK_A_TICK; nav.cursor++)
	{
		real_point3d corners[NAV_CORNERS];
		long count, corner, ix, iy;
		real low_x = REAL_MAX, low_y = REAL_MAX, high_x = -REAL_MAX, high_y = -REAL_MAX;

		if (nav.region[nav.cursor] == NONE)
			continue;
		count = nav_corners(bsp, nav.cursor, corners, NULL);
		if (count < 3)
			continue;
		for (corner = 0; corner < count; corner++)
		{
			low_x = MIN(low_x, corners[corner].x);
			low_y = MIN(low_y, corners[corner].y);
			high_x = MAX(high_x, corners[corner].x);
			high_y = MAX(high_y, corners[corner].y);
		}
		nav.extents[nav.cursor * 4 + 0] = low_x;
		nav.extents[nav.cursor * 4 + 1] = low_y;
		nav.extents[nav.cursor * 4 + 2] = high_x;
		nav.extents[nav.cursor * 4 + 3] = high_y;
		/* (a surface over a great many cells - a level's whole floor - in
		its cells all the same: at most 32 by 32) */
		for (ix = nav_cell(low_x); ix <= nav_cell(high_x) && ix - nav_cell(low_x) < 32; ix++)
		{
			for (iy = nav_cell(low_y); iy <= nav_cell(high_y) && iy - nav_cell(low_y) < 32; iy++)
			{
				unsigned long bucket = nav_bucket(ix, iy);

				if (nav.entry_count >= nav.entry_capacity)
				{
					long capacity = nav.entry_capacity * 2;
					long *surfaces = (long *)realloc(nav.entry_surface, sizeof(long) * (size_t)capacity);
					long *nexts = surfaces ? (long *)realloc(nav.entry_next, sizeof(long) * (size_t)capacity) : NULL;

					if (surfaces)
						nav.entry_surface = surfaces;
					if (!surfaces || !nexts)
						return TRUE;
					nav.entry_next = nexts;
					nav.entry_capacity = capacity;
				}
				nav.work++;
				nav.entry_surface[nav.entry_count] = nav.cursor;
				nav.entry_next[nav.entry_count] = nav.buckets[bucket];
				nav.buckets[bucket] = nav.entry_count++;
			}
		}
	}
	if (nav.cursor < nav.surface_count)
		return FALSE;
	nav.cursor = 0;
	return TRUE;
}

/* the walkable surface under a point across nearest its height (within
`above` over it and `below` under it), NONE for none, its height in *z */
static long nav_ground_at(real x, real y, real z, real above, real below, long except, real *ground_z)
{
	struct collision_bsp const *bsp = nav_bsp();
	unsigned long bucket = nav_bucket(nav_cell(x), nav_cell(y));
	long entry, best = NONE;
	real best_off = REAL_MAX;

	for (entry = nav.buckets[bucket]; entry != NONE; entry = nav.entry_next[entry])
	{
		long surface_index = nav.entry_surface[entry];

		nav.work++;
		real_point3d corners[NAV_CORNERS];
		long count;
		real height;

		if (surface_index == except || x < nav.extents[surface_index * 4 + 0] || y < nav.extents[surface_index * 4 + 1] ||
			x > nav.extents[surface_index * 4 + 2] || y > nav.extents[surface_index * 4 + 3])
		{
			continue;
		}
		count = nav_corners(bsp, surface_index, corners, NULL);
		if (count < 3 || !nav_surface_height(corners, count, x, y, &height))
			continue;
		if (height > z + above || height < z - below)
			continue;
		/* (the highest under the reach above, as a biped lands on the first
		it comes down onto: the nearest above or below, the higher first) */
		if (fabs(height - z) < best_off)
		{
			best_off = (real)fabs(height - z);
			best = surface_index;
			*ground_z = height;
		}
	}
	return best;
}

/* ---------- the jumps found */

static void nav_candidate_add(struct nav_candidate const *candidate)
{
	unsigned long key = (unsigned long)candidate->from_region * 2654435761UL ^ (unsigned long)candidate->to_region * 40503UL ^
		(unsigned long)(long)floor(candidate->edge.x / NAV_PLACE) * 73856093UL ^
		(unsigned long)(long)floor(candidate->edge.y / NAV_PLACE) * 19349663UL ^ (unsigned long)candidate->kind * 83492791UL;
	long slot = (long)(key & (NAV_CANDIDATE_SLOTS - 1)), probes;

	for (probes = 0; probes < 32; probes++, slot = (slot + 1) & (NAV_CANDIDATE_SLOTS - 1))
	{
		struct nav_candidate *other;

		if (nav.slots[slot] == NONE)
		{
			if (nav.candidate_count >= NAV_CANDIDATES)
			{
				nav.dropped++;
				return;
			}
			nav.candidates[nav.candidate_count] = *candidate;
			nav.slots[slot] = nav.candidate_count++;
			return;
		}
		other = &nav.candidates[nav.slots[slot]];
		if (other->from_region == candidate->from_region && other->to_region == candidate->to_region &&
			other->kind == candidate->kind && (long)floor(other->edge.x / NAV_PLACE) == (long)floor(candidate->edge.x / NAV_PLACE) &&
			(long)floor(other->edge.y / NAV_PLACE) == (long)floor(candidate->edge.y / NAV_PLACE))
		{
			/* (the shorter way across kept) */
			if (candidate->distance < other->distance)
				*other = *candidate;
			return;
		}
	}
	nav.dropped++;
}

/* a step of the surfaces' open edges: the ground beyond each looked for */
static boolean nav_edges_step(void)
{
	static real const steps[] = { 0.45f, 0.9f, 1.5f, 2.1f };
	struct collision_bsp const *bsp = nav_bsp();
	long last = MIN(nav.cursor + NAV_EDGES_A_TICK, nav.surface_count);

	if (nav.work >= NAV_EDGES_WORK_A_TICK)
		return FALSE;

	for (; nav.cursor < last && nav.work < NAV_EDGES_WORK_A_TICK; nav.cursor++, nav.edge_cursor = 0)
	{
		real_point3d corners[NAV_CORNERS], middle = { 0.0f, 0.0f, 0.0f };
		long neighbours[NAV_CORNERS];
		long count, corner, from_region = nav.region[nav.cursor];

		if (from_region == NONE)
			continue;
		count = nav_corners(bsp, nav.cursor, corners, neighbours);
		if (count < 3)
			continue;
		for (corner = 0; corner < count; corner++)
		{
			middle.x += corners[corner].x / (real)count;
			middle.y += corners[corner].y / (real)count;
			middle.z += corners[corner].z / (real)count;
		}
		/* (an edge at a time, the tick's work allowing: a surface of many
		long open edges over a crowded grid, Sidewinder's, took a ms) */
		for (corner = nav.edge_cursor; corner < count; corner++)
		{
			real_point3d const *a = &corners[corner], *b = &corners[(corner + 1) % count];
			real dx = b->x - a->x, dy = b->y - a->y, length = (real)sqrt(dx * dx + dy * dy);
			real_vector3d out;
			long samples, sample;

			if (nav.work >= NAV_EDGES_WORK_A_TICK)
			{
				nav.edge_cursor = corner;
				return FALSE;
			}

			/* (an edge to another walkable surface, or a ramp, is walked
			across) */
			if (nav_standable(neighbours[corner]) || length < 0.3f)
				continue;
			out.i = dy / length;
			out.j = -dx / length;
			out.k = 0.0f;
			if ((middle.x - a->x) * out.i + (middle.y - a->y) * out.j > 0.0f)
			{
				out.i = -out.i;
				out.j = -out.j;
			}
			samples = PIN((long)(length / 1.5f) + 1, 1, 4);
			for (sample = 0; sample < samples; sample++)
			{
				real along = ((real)sample + 0.5f) / (real)samples;
				struct nav_candidate candidate;
				long step;

				candidate.edge.x = a->x + (b->x - a->x) * along;
				candidate.edge.y = a->y + (b->y - a->y) * along;
				candidate.edge.z = a->z + (b->z - a->z) * along;
				for (step = 0; step < (long)NUMBEROF(steps); step++)
				{
					real x = candidate.edge.x + out.i * steps[step], y = candidate.edge.y + out.j * steps[step], z;
					long surface_index = nav_ground_at(x, y, candidate.edge.z, nav.up_maximum, nav.safe_drop, nav.cursor, &z);
					long to_region;
					real rise;

					if (surface_index == NONE)
						continue;
					to_region = nav.region[surface_index];
					rise = z - candidate.edge.z;
					/* (ground beside the edge, a step's height: walked onto
					already, or the wall's foot's own floor) */
					if (to_region == from_region && fabs(rise) < NAV_SAME_REGION_RISE)
						break;
					/* (up and across far: none; a level gap a short way only) */
					if ((rise > 0.25f && steps[step] > 1.6f) || (fabs(rise) <= 0.25f && steps[step] > 1.6f))
						break;
					candidate.from_surface = nav.cursor;
					candidate.to_surface = surface_index;
					candidate.from_region = from_region;
					candidate.to_region = to_region;
					candidate.out = out;
					candidate.over.x = x;
					candidate.over.y = y;
					candidate.over.z = z;
					candidate.landing = candidate.over;
					candidate.distance = steps[step];
					candidate.rise = rise;
					candidate.kind = rise > 0.25f ? _ai_nav_hop_jump_up : rise < -0.5f ? _ai_nav_hop_drop : _ai_nav_hop_gap;
					/* (the landing a little further on, when that is on it too) */
					{
						real further_z;
						long further = nav_ground_at(x + out.i * 0.35f, y + out.j * 0.35f, z, 0.3f, 0.3f, NONE, &further_z);

						if (further == surface_index || (further != NONE && nav.region[further] == to_region))
						{
							candidate.landing.x = x + out.i * 0.35f;
							candidate.landing.y = y + out.j * 0.35f;
							candidate.landing.z = further_z;
						}
					}
					nav_candidate_add(&candidate);
					break;
				}
			}
		}
	}
	if (nav.cursor < nav.surface_count)
		return FALSE;
	nav.cursor = 0;
	return TRUE;
}

/* ---------- the jumps tested */

static boolean nav_ray(real_point3d const *from, real_point3d const *to)
{
	struct collision_result collision;
	real_vector3d vector = { to->x - from->x, to->y - from->y, to->z - from->z };

	return !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_back_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
		FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit), from, &vector, NONE, &collision);
}

/* the ground under a point (rays: the level alone), its walkable region,
NONE for none */
static long nav_region_below(real_point3d const *point, real depth, real *z)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -depth };

	start.z += 0.3f;
	down.k -= 0.3f;
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&start, &down, NONE, &collision) || collision.type != _collision_result_structure)
	{
		collision.surface_index = ai_nav_added_surface(&start, -down.k, &collision.point);
		if (collision.surface_index == NONE)
			return NONE;
	}
	else
	{
		/* (an added surface there, or over it: that one) */
		long added = ai_nav_added_surface(&start, start.z - collision.point.z + 0.05f, &collision.point);

		if (added != NONE)
			collision.surface_index = added;
	}
	*z = collision.point.z;
	return collision.surface_index >= 0 && collision.surface_index < nav.surface_count ? nav.region[collision.surface_index] : NONE;
}

/* (debug: HALO_MPBOT_NAV_LOG) which of a jump's tests it failed, in their order */
static short nav_rejected_test;

static boolean nav_rejected(short test)
{
	nav_rejected_test = test;
	return FALSE;
}

/* a jump's rays: where it is taken from (on the ground of its region, back
from the edge), room to rise there, over the lip at the landing's height (a
railing in the way of a walk off it, cleared by a jump), nothing between
the edge and the ground below it, room to stand at the landing; the hop
made of it. FALSE for none */
static boolean nav_candidate_test(struct nav_candidate const *candidate, struct ai_nav_hop *hop)
{
	real_point3d takeoff, a, b;
	real z, top;
	boolean needs_jump = FALSE;
	long region;

	takeoff.x = candidate->edge.x - candidate->out.i * 0.35f;
	takeoff.y = candidate->edge.y - candidate->out.j * 0.35f;
	takeoff.z = candidate->edge.z;
	region = nav_region_below(&takeoff, 0.6f, &z);
	if (region != candidate->from_region || fabs(z - candidate->edge.z) > 0.35f)
	{
		takeoff.x = candidate->edge.x - candidate->out.i * 0.15f;
		takeoff.y = candidate->edge.y - candidate->out.j * 0.15f;
		region = nav_region_below(&takeoff, 0.6f, &z);
		if (region != candidate->from_region || fabs(z - candidate->edge.z) > 0.35f)
			return nav_rejected(1);
	}
	takeoff.z = z;
	/* (the landing's ground, and room to stand there: a biped's height) */
	region = nav_region_below(&candidate->landing, 0.6f, &z);
	if (region != candidate->to_region || fabs(z - candidate->landing.z) > 0.35f)
		return nav_rejected(2);
	a = candidate->landing;
	a.z = z + 0.1f;
	b = a;
	b.z += 0.65f;
	if (!nav_ray(&a, &b))
		return nav_rejected(3);
	if (candidate->kind == _ai_nav_hop_jump_up)
	{
		/* (room to rise at the edge, up to over the landing's floor with
		the body; then across at a knee's height over it) */
		top = candidate->landing.z + 0.75f;
		a = takeoff;
		a.z += 0.3f;
		b = takeoff;
		b.z = top;
		if (!nav_ray(&a, &b))
			return nav_rejected(4);
		a = takeoff;
		a.z = candidate->landing.z + 0.3f;
		b = candidate->landing;
		b.z += 0.3f;
		if (!nav_ray(&a, &b))
			return nav_rejected(5);
		needs_jump = TRUE;
	}
	else
	{
		/* (off the edge at a knee's height; else over a railing a jump
		clears) */
		a = takeoff;
		a.z += 0.3f;
		b = candidate->over;
		b.z = takeoff.z + 0.3f;
		if (!nav_ray(&a, &b))
		{
			a.z = takeoff.z + MIN(nav.jump_height * 0.8f, 0.8f);
			b.z = a.z;
			if (!nav_ray(&a, &b))
				return nav_rejected(6);
			/* (the fall after a hop is the higher: unharmed still) */
			if (-candidate->rise + nav.jump_height > nav.safe_drop)
				return nav_rejected(7);
			needs_jump = TRUE;
		}
		/* (down to the ground beyond: nothing between) */
		a = b;
		b = candidate->landing;
		b.z += 0.15f;
		if (candidate->rise < -0.3f && !nav_ray(&a, &b))
			return nav_rejected(8);
		if (candidate->kind == _ai_nav_hop_gap && candidate->distance > 0.8f)
			needs_jump = TRUE;
	}
	csmemset(hop, 0, sizeof(*hop));
	hop->kind = candidate->kind;
	hop->needs_jump = needs_jump;
	hop->teleporter_index = NONE;
	hop->entrance = takeoff;
	hop->entrance_surface_index = candidate->from_surface;
	hop->exit = candidate->landing;
	hop->exit_surface_index = candidate->to_surface;
	hop->edge = candidate->edge;
	hop->cost = nav_distance3d(&takeoff, &candidate->landing) + 1.0f;
	return TRUE;
}

static boolean nav_tests_step(void)
{
	long tests;

	for (tests = 0; tests < NAV_TESTS_A_TICK && nav.cursor < nav.candidate_count * 2; nav.cursor++)
	{
		/* (those between regions first, those within one after) */
		long index = nav.cursor % nav.candidate_count;
		boolean joining_pass = nav.cursor < nav.candidate_count;
		struct nav_candidate const *candidate = &nav.candidates[index];
		struct ai_nav_hop hop;

		if ((candidate->from_region != candidate->to_region) != joining_pass)
			continue;
		tests++;
		nav.tested++;
		if (nav.hop_count >= AI_NAV_MAXIMUM_HOPS)
		{
			nav.dropped++;
			continue;
		}
		if (!nav_candidate_test(candidate, &hop))
		{
			nav.rejected++;
			if (getenv("HALO_MPBOT_NAV_LOG"))
				platform_log("ai nav: no hop (test %d) %s from (%.2f %.2f %.2f) r%ld to (%.2f %.2f %.2f) r%ld, %.2f across, %+.2f",
					(int)nav_rejected_test, candidate->kind == _ai_nav_hop_jump_up ? "up" : candidate->kind == _ai_nav_hop_drop ? "drop" : "gap",
					candidate->edge.x, candidate->edge.y, candidate->edge.z, candidate->from_region, candidate->landing.x,
					candidate->landing.y, candidate->landing.z, candidate->to_region, candidate->distance, candidate->rise);
			continue;
		}
		nav.hops[nav.hop_count++] = hop;
		nav.kept_by_kind[hop.kind]++;
		if (candidate->from_region != candidate->to_region)
			nav.kept_joining++;
		/* (debug: HALO_MPBOT_NAV_LOG, each jump kept) */
		if (getenv("HALO_MPBOT_NAV_LOG"))
			platform_log("ai nav: hop %ld %s%s from (%.2f %.2f %.2f) r%ld to (%.2f %.2f %.2f) r%ld, %.2f across, %+.2f",
				nav.hop_count, hop.kind == _ai_nav_hop_jump_up ? "up" : hop.kind == _ai_nav_hop_drop ? "drop" : "gap",
				hop.needs_jump ? " (jumped)" : "", hop.entrance.x, hop.entrance.y, hop.entrance.z, candidate->from_region,
				hop.exit.x, hop.exit.y, hop.exit.z, candidate->to_region, candidate->distance, candidate->rise);
	}
	return nav.cursor >= nav.candidate_count * 2;
}

/* ---------- the hops by region */

static void nav_index_hops(void)
{
	long index, region;
	long *counts;

	if (nav.region_first_hop)
		free(nav.region_first_hop);
	nav.region_first_hop = (long *)nav_zeroed((size_t)nav.region_count + 2, sizeof(long));
	if (!nav.region_first_hop)
		return;
	counts = nav.region_first_hop;
	for (index = 0; index < nav.hop_count; index++)
	{
		nav.hop_from_region[index] = ai_nav_region(nav.hops[index].entrance_surface_index);
		nav.hop_to_region[index] = ai_nav_region(nav.hops[index].exit_surface_index);
		if (nav.hop_from_region[index] != NONE)
			counts[nav.hop_from_region[index] + 1]++;
	}
	for (region = 0; region < nav.region_count; region++)
		counts[region + 1] += counts[region];
	/* (a counting sort: each region's hops after the earlier regions') */
	{
		long *next = (long *)nav_zeroed((size_t)nav.region_count + 1, sizeof(long));

		if (!next)
			return;
		for (region = 0; region < nav.region_count; region++)
			next[region] = counts[region];
		for (index = 0; index < nav.hop_count; index++)
		{
			long from = nav.hop_from_region[index];

			if (from != NONE)
				nav.hop_order[next[from]++] = index;
		}
		free(next);
	}
	nav.hops_indexed = TRUE;
	nav.hop_generation++;
}

/* ---------- the tick's step */

static void nav_update_step(void)
{
	long now = game_time_get();

	nav.work = 0;
	switch (nav.phase)
	{
	case _nav_phase_idle:
		nav.started_tick = now;
		if (!nav_begin())
		{
			nav.phase = _nav_phase_none;
			platform_log("ai nav: the level has no walkable surfaces");
			return;
		}
		nav.phase = _nav_phase_regions;
		break;
	case _nav_phase_regions:
		if (nav.biped_known && nav_regions_step())
		{
			nav.phase = _nav_phase_grid;
			/* (the teleporters and ladders join regions already) */
			nav_index_hops();
		}
		break;
	case _nav_phase_grid:
		if (!nav.entry_surface)
		{
			if (!nav_grid_begin())
			{
				platform_log("ai nav: no memory for the grid");
				nav.phase = _nav_phase_none;
			}
			break;
		}
		if (nav_grid_step())
			nav.phase = _nav_phase_edges;
		break;
	case _nav_phase_edges:
		if (!nav.candidates)
		{
			if (!nav_edges_begin())
			{
				platform_log("ai nav: no memory for the jumps");
				nav.phase = _nav_phase_none;
			}
			break;
		}
		/* (the jumps wait for the biped's) */
		if (nav.biped_known && nav_edges_step())
			nav.phase = _nav_phase_tests;
		break;
	case _nav_phase_tests:
		if (nav.candidate_count <= 0 || nav_tests_step())
		{
			nav.phase = _nav_phase_done;
			nav.made_tick = now;
			nav_index_hops();
			/* (the memory of the making let go) */
			free(nav.candidates);
			free(nav.slots);
			free(nav.entry_surface);
			free(nav.entry_next);
			free(nav.extents);
			nav.extents = NULL;
			nav.candidates = NULL;
			nav.slots = NULL;
			nav.entry_surface = NULL;
			nav.entry_next = NULL;
			platform_log("ai nav: %ld walkable surfaces in %ld regions (the largest %ld surfaces; %ld ramps, %ld joins, %ld with no room above); jumps found %ld (%ld more "
				"dropped), tested %ld, kept %ld (up %ld, drops %ld, gaps %ld; %ld joining regions), %ld rejected; %ld hops with "
				"the teleporters and ladders; made in %ld ticks", nav.walkable_count, nav.region_count, nav.largest_region_size,
				MAX(nav.ramp_count, 0), nav.ramp_joins, nav.roofed_count, nav.candidate_count, nav.dropped, nav.tested,
				nav.kept_by_kind[_ai_nav_hop_jump_up] + nav.kept_by_kind[_ai_nav_hop_drop] + nav.kept_by_kind[_ai_nav_hop_gap],
				nav.kept_by_kind[_ai_nav_hop_jump_up], nav.kept_by_kind[_ai_nav_hop_drop], nav.kept_by_kind[_ai_nav_hop_gap],
				nav.kept_joining, nav.rejected, nav.hop_count, now - nav.started_tick);
		}
		break;
	default:
		break;
	}
}

/* A level with added floors (a Halo 3 level's: ten thousand surfaces and more, a thousand jumps to
test) is made several steps a tick: at a step a tick The Pit's hops were not known until two minutes
into a game, and a bot that began on a roof found no way down from it until then. */
#define NAV_STEPS_A_TICK_ADDED 4

void ai_nav_update(void)
{
	long steps = nav.phase != _nav_phase_done && nav.phase != _nav_phase_none && ai_nav_added_surfaces() ? NAV_STEPS_A_TICK_ADDED : 1;
	long step;

	for (step = 0; step < steps; step++)
	{
		nav_update_step();
		if (nav.phase == _nav_phase_done || nav.phase == _nav_phase_none)
			break;
	}
}

short ai_nav_phase(void)
{
	return nav.phase;
}

boolean ai_nav_ready(void)
{
	return nav.phase >= _nav_phase_grid && nav.phase != _nav_phase_none && nav.region;
}

void ai_nav_add_teleporter(long teleporter_index, boolean ladder, real_point3d const *entrance,
	long entrance_surface_index, real_point3d const *exit, long exit_surface_index)
{
	struct ai_nav_hop *hop;

	if (nav.hop_count >= AI_NAV_MAXIMUM_HOPS || entrance_surface_index == NONE || exit_surface_index == NONE)
		return;
	hop = &nav.hops[nav.hop_count++];
	csmemset(hop, 0, sizeof(*hop));
	hop->kind = ladder ? _ai_nav_hop_ladder : _ai_nav_hop_teleporter;
	hop->teleporter_index = teleporter_index;
	hop->entrance = *entrance;
	hop->entrance_surface_index = entrance_surface_index;
	hop->exit = *exit;
	hop->exit_surface_index = exit_surface_index;
	hop->edge = *entrance;
	/* (a teleporter's a moment; a ladder's climb, a unit a second) */
	hop->cost = ladder ? 2.0f + (real)fabs(exit->z - entrance->z) : 2.0f;
	if (nav.region)
		nav_index_hops();
}

boolean ai_nav_ramp(long surface_index)
{
	return nav.ramp && nav.phase >= _nav_phase_grid && nav.phase != _nav_phase_none && surface_index >= 0 &&
		surface_index < nav.surface_count && nav.ramp[surface_index] == 1;
}

long ai_nav_region(long surface_index)
{
	if (!nav.region || nav.phase < _nav_phase_grid || nav.phase == _nav_phase_none || surface_index < 0 ||
		surface_index >= nav.surface_count)
	{
		return NONE;
	}
	return nav.region[surface_index];
}

long ai_nav_hop_count(void)
{
	return nav.hop_count;
}

struct ai_nav_hop *ai_nav_hop_get(long hop_index)
{
	return hop_index >= 0 && hop_index < nav.hop_count ? &nav.hops[hop_index] : NULL;
}

boolean ai_nav_hop_usable(long hop_index, long now)
{
	struct ai_nav_hop const *hop = ai_nav_hop_get(hop_index);

	return hop && now >= hop->rest_until_tick && !(hop->failures >= 3 && !hop->successes);
}

void ai_nav_hop_result(long hop_index, boolean success, long now)
{
	struct ai_nav_hop *hop = ai_nav_hop_get(hop_index);

	if (!hop)
		return;
	if (success)
	{
		hop->successes++;
		nav.hop_successes[hop->kind]++;
		return;
	}
	hop->failures++;
	nav.hop_failures[hop->kind]++;
	hop->rest_until_tick = now + TICKS_PER_SECOND * 20;
	/* (the reach known changes with it) */
	if (hop->failures >= 3 && !hop->successes)
		nav.hop_generation++;
}

long ai_nav_next_jump_from(long region, long *cursor)
{
	if (!nav.hops_indexed || !nav.region_first_hop || region < 0 || region >= nav.region_count)
		return NONE;
	while (nav.region_first_hop[region] + *cursor < nav.region_first_hop[region + 1])
	{
		long hop_index = nav.hop_order[nav.region_first_hop[region] + (*cursor)++];

		if (nav.hops[hop_index].kind >= _ai_nav_hop_jump_up)
			return hop_index;
	}
	return NONE;
}

/* ---------- the way between regions */

struct nav_heap_item
{
	real key;
	long hop;
};

static void nav_heap_push(struct nav_heap_item *heap, long *count, real key, long hop)
{
	long position = (*count)++;

	while (position > 0)
	{
		long parent = (position - 1) / 2;

		if (heap[parent].key <= key)
			break;
		heap[position] = heap[parent];
		position = parent;
	}
	heap[position].key = key;
	heap[position].hop = hop;
}

static struct nav_heap_item nav_heap_pop(struct nav_heap_item *heap, long *count)
{
	struct nav_heap_item top = heap[0], last = heap[--(*count)];
	long position = 0;

	for (;;)
	{
		long child = position * 2 + 1;

		if (child >= *count)
			break;
		if (child + 1 < *count && heap[child + 1].key < heap[child].key)
			child++;
		if (heap[child].key >= last.key)
			break;
		heap[position] = heap[child];
		position = child;
	}
	if (*count > 0)
		heap[position] = last;
	return top;
}

long ai_nav_route(long start_surface_index, real_point3d const *start, long goal_surface_index,
	real_point3d const *goal, long now, real *cost)
{
	return ai_nav_route_kinds(start_surface_index, start, goal_surface_index, goal, now, cost, AI_NAV_ALL_HOPS);
}

long ai_nav_route_kinds(long start_surface_index, real_point3d const *start, long goal_surface_index,
	real_point3d const *goal, long now, real *cost, unsigned long kinds)
{
	/* (each hop, and the goal, pushed at most a few times) */
	static struct nav_heap_item heap[AI_NAV_MAXIMUM_HOPS * 4 + 8];
	real arrive[AI_NAV_MAXIMUM_HOPS];
	long first[AI_NAV_MAXIMUM_HOPS];
	long heap_count = 0, index;
	long start_region = ai_nav_region(start_surface_index), goal_region = ai_nav_region(goal_surface_index);
	real best = REAL_MAX;
	long best_first = AI_NAV_NO_WAY;

	if (start_region == NONE || goal_region == NONE || start_region == goal_region || !nav.hops_indexed ||
		!nav.region_first_hop)
	{
		return NONE;
	}
	nav.routes_asked++;
	for (index = 0; index < nav.hop_count; index++)
	{
		arrive[index] = REAL_MAX;
		first[index] = NONE;
	}
	for (index = nav.region_first_hop[start_region]; index < nav.region_first_hop[start_region + 1]; index++)
	{
		long hop_index = nav.hop_order[index];
		real key;

		if (!ai_nav_hop_usable(hop_index, now) || nav.hop_to_region[hop_index] == NONE ||
			!(kinds & (1UL << nav.hops[hop_index].kind)))
			continue;
		key = nav_distance3d(start, &nav.hops[hop_index].entrance) + nav.hops[hop_index].cost;
		if (key < arrive[hop_index])
		{
			arrive[hop_index] = key;
			first[hop_index] = hop_index;
			nav_heap_push(heap, &heap_count, key, hop_index);
		}
	}
	while (heap_count > 0)
	{
		struct nav_heap_item item = nav_heap_pop(heap, &heap_count);
		long to_region;

		if (item.key >= best)
			break;
		/* (the goal reached: the way's first hop) */
		if (item.hop < 0)
		{
			best = item.key;
			best_first = first[-item.hop - 1];
			break;
		}
		if (item.key > arrive[item.hop])
			continue;
		to_region = nav.hop_to_region[item.hop];
		if (to_region == goal_region)
		{
			real total = item.key + nav_distance3d(&nav.hops[item.hop].exit, goal);

			if (total < best && heap_count < (long)NUMBEROF(heap))
				nav_heap_push(heap, &heap_count, total, -item.hop - 1);
			continue;
		}
		for (index = nav.region_first_hop[to_region]; index < nav.region_first_hop[to_region + 1]; index++)
		{
			long hop_index = nav.hop_order[index];
			real key;

			if (!ai_nav_hop_usable(hop_index, now) || nav.hop_to_region[hop_index] == NONE ||
			!(kinds & (1UL << nav.hops[hop_index].kind)))
				continue;
			key = item.key + nav_distance3d(&nav.hops[item.hop].exit, &nav.hops[hop_index].entrance) + nav.hops[hop_index].cost;
			if (key < arrive[hop_index] && heap_count < (long)NUMBEROF(heap))
			{
				arrive[hop_index] = key;
				first[hop_index] = first[item.hop];
				nav_heap_push(heap, &heap_count, key, hop_index);
			}
		}
	}
	if (best_first == AI_NAV_NO_WAY)
		nav.routes_none++;
	else
		nav.routes_found++;
	if (cost)
		*cost = best;
	return best_first;
}

/* the regions a start region reaches, a bit each (kept for the latest few) */
static unsigned long const *nav_reach(long start_region, long now)
{
	long slot, oldest = 0, words = (nav.region_count + 31) / 32;
	long *queue;
	unsigned long *bits;
	long head = 0, tail = 0;

	for (slot = 0; slot < NAV_REACH_CACHE; slot++)
	{
		if (nav.reach[slot].bits && nav.reach[slot].start_region == start_region &&
			nav.reach[slot].hop_generation == nav.hop_generation)
		{
			nav.reach[slot].stamp = ++nav.reach_stamp;
			return nav.reach[slot].bits;
		}
		if (nav.reach[slot].stamp < nav.reach[oldest].stamp)
			oldest = slot;
	}
	if (!nav.reach[oldest].bits)
		nav.reach[oldest].bits = (unsigned long *)malloc(sizeof(unsigned long) * (size_t)MAX(words, 1));
	queue = (long *)malloc(sizeof(long) * (size_t)MAX(nav.region_count, 1));
	if (!nav.reach[oldest].bits || !queue)
	{
		if (queue)
			free(queue);
		return NULL;
	}
	bits = nav.reach[oldest].bits;
	csmemset(bits, 0, sizeof(unsigned long) * (size_t)MAX(words, 1));
	bits[start_region / 32] |= 1UL << (start_region % 32);
	queue[tail++] = start_region;
	while (head < tail)
	{
		long region = queue[head++], index;

		for (index = nav.region_first_hop[region]; index < nav.region_first_hop[region + 1]; index++)
		{
			long hop_index = nav.hop_order[index];
			long to = nav.hop_to_region[hop_index];

			/* (a hop resting now is one still: the reach is the map's) */
			if (to == NONE || (nav.hops[hop_index].failures >= 3 && !nav.hops[hop_index].successes))
				continue;
			if (!(bits[to / 32] & (1UL << (to % 32))))
			{
				bits[to / 32] |= 1UL << (to % 32);
				queue[tail++] = to;
			}
		}
	}
	free(queue);
	(void)now;
	nav.reach[oldest].start_region = start_region;
	nav.reach[oldest].hop_generation = nav.hop_generation;
	nav.reach[oldest].stamp = ++nav.reach_stamp;
	return bits;
}

boolean ai_nav_reachable(long start_surface_index, long goal_surface_index, long now)
{
	long start_region = ai_nav_region(start_surface_index), goal_region = ai_nav_region(goal_surface_index);
	unsigned long const *bits;

	if (start_region == NONE || goal_region == NONE || start_region == goal_region || !nav.hops_indexed ||
		!nav.region_first_hop)
	{
		return TRUE;
	}
	bits = nav_reach(start_region, now);
	return !bits || (bits[goal_region / 32] & (1UL << (goal_region % 32))) != 0;
}

void ai_nav_report(long now)
{
	if (nav.phase != _nav_phase_done)
		return;
	platform_log("ai nav at tick %ld: routes asked %ld, found %ld, none %ld; hops taken/failed: teleporter %ld/%ld, ladder %ld/%ld, "
		"up %ld/%ld, drop %ld/%ld, gap %ld/%ld", now, nav.routes_asked, nav.routes_found, nav.routes_none,
		nav.hop_successes[_ai_nav_hop_teleporter], nav.hop_failures[_ai_nav_hop_teleporter],
		nav.hop_successes[_ai_nav_hop_ladder], nav.hop_failures[_ai_nav_hop_ladder],
		nav.hop_successes[_ai_nav_hop_jump_up], nav.hop_failures[_ai_nav_hop_jump_up],
		nav.hop_successes[_ai_nav_hop_drop], nav.hop_failures[_ai_nav_hop_drop],
		nav.hop_successes[_ai_nav_hop_gap], nav.hop_failures[_ai_nav_hop_gap]);
}


/* ---------- the walkable copy */

/* a pathfinding surface's flag: walkable (path.c's) */
#define AI_NAV_WALKABLE_FLAG_BIT 6
#define AI_NAV_SURFACE_CORNERS 16
/* the surfaces looked at for room above them a tick */
#define AI_NAV_SCAN_A_TICK 32
/* the machines closed at most */
#define AI_NAV_MAXIMUM_CLOSED_OBJECTS 32

static struct
{
	struct structure_bsp *source;
	struct structure_bsp structure;
	byte *walkable;
	struct structure_bsp vehicle_structure;
	byte *vehicle_walkable;
	boolean machines_closed;
	long closed_count;
	long scan_index;
	boolean scan_done;
	long roofed_count;
	boolean ramps_opened;
	long ramps_open_count;
	long ramps_cursor;
	/* the tick the knowledge was last stepped at (once a tick) */
	long stepped_tick;
	boolean ready_logged;
	/* the surfaces closed to the vehicles' copy alone (a vehicle stuck before
	them: ai_nav_close_for_vehicles) */
	long vehicle_closed_count;
} ai_nav_paths;

/* the user's: its searches that read the copies stopped (ai_nav_set_release) */
static void (*ai_nav_paths_release)(void);

static real ai_nav_paths_distance3d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;

	return (real)sqrt(dx * dx + dy * dy + dz * dz);
}

static void ai_nav_paths_free(void)
{
	/* (a user's searches on another thread read the copies: stopped first) */
	if (ai_nav_paths.walkable && ai_nav_paths_release)
		ai_nav_paths_release();
	/* (the port's free halts on NULL) */
	if (ai_nav_paths.walkable)
		free(ai_nav_paths.walkable);
	if (ai_nav_paths.vehicle_walkable)
		free(ai_nav_paths.vehicle_walkable);
	csmemset(&ai_nav_paths, 0, sizeof(ai_nav_paths));
	ai_nav_paths.stepped_tick = NONE;
}

/* the copies made from this map's structure (FALSE: none to make) */
static boolean ai_nav_paths_copy(void)
{
	struct structure_bsp *structure = global_structure_bsp_get();
	long count;

	if (!structure || structure->pathfinding_surfaces.count <= 0 || structure->collision_bsp.count <= 0 ||
		(ai_nav_paths.source && ai_nav_paths.source != structure))
	{
		return FALSE;
	}
	if (ai_nav_paths.walkable)
		return TRUE;
	count = structure->pathfinding_surfaces.count;
	/* (the game's malloc, cseries.h's debug_malloc: system_malloc, the
	Xbox heap (xbox_heap.c), so in the 64-bit builds the copies are inside
	the Xbox window that xbox_address below needs) */
	ai_nav_paths.walkable = (byte *)malloc((size_t)count);
	ai_nav_paths.vehicle_walkable = (byte *)malloc((size_t)count);
	if (!ai_nav_paths.walkable || !ai_nav_paths.vehicle_walkable)
	{
		if (ai_nav_paths.walkable)
			free(ai_nav_paths.walkable);
		if (ai_nav_paths.vehicle_walkable)
			free(ai_nav_paths.vehicle_walkable);
		ai_nav_paths.walkable = ai_nav_paths.vehicle_walkable = NULL;
		return FALSE;
	}
	csmemcpy(ai_nav_paths.walkable, xbox_pointer(structure->pathfinding_surfaces.address), (size_t)count);
	csmemcpy(ai_nav_paths.vehicle_walkable, xbox_pointer(structure->pathfinding_surfaces.address), (size_t)count);
	/* (a Halo 3 level with added surfaces: the copies walk those alone, the level's own walkable ones
	closed in them - the structure's own flags, which the engine's actors read, are left as they are) */
	if (ai_nav_added_surfaces())
	{
		long surface_index;

		for (surface_index = 0; surface_index < count; surface_index++)
		{
			if (!TEST_FLAG(ai_nav_paths.walkable[surface_index], NAV_ADDED_BIT))
			{
				ai_nav_paths.walkable[surface_index] &= (byte)~FLAG(NAV_WALKABLE_BIT);
				ai_nav_paths.vehicle_walkable[surface_index] &= (byte)~FLAG(NAV_WALKABLE_BIT);
			}
		}
	}
	ai_nav_paths.structure = *structure;
	ai_nav_paths.structure.pathfinding_surfaces.address = xbox_address(ai_nav_paths.walkable);
	ai_nav_paths.vehicle_structure = *structure;
	ai_nav_paths.vehicle_structure.pathfinding_surfaces.address = xbox_address(ai_nav_paths.vehicle_walkable);
	ai_nav_paths.source = structure;
	return TRUE;
}

/* a surface's corners (at most AI_NAV_SURFACE_CORNERS), from its ring of
edges; 0 for one not the bsp's */
static long ai_nav_paths_corners(struct collision_bsp const *bsp, long surface_index, real_point3d *corners)
{
	struct collision_surface const *surface;
	long edge_index, count = 0;

	if (surface_index < 0 || surface_index >= bsp->surfaces.count)
		return 0;
	surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);
	edge_index = surface->first_edge_index;
	do
	{
		struct collision_edge const *edge;
		boolean right;

		if (edge_index < 0 || edge_index >= bsp->edges.count)
			return 0;
		edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
		right = edge->surface_indices[1] == surface_index;
		if (!VALID_INDEX(edge->vertex_indices[right], bsp->vertices.count))
			return 0;
		corners[count++] = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[right], struct collision_vertex)->point;
		edge_index = edge->edge_indices[right];
	} while (edge_index != surface->first_edge_index && count < AI_NAV_SURFACE_CORNERS);
	return count;
}

/* a walkable surface of the copy: its corners, middle and how far its
corners are from it; FALSE for one not walkable */
static boolean ai_nav_paths_walkable_surface(struct collision_bsp const *bsp, long surface_index,
	real_point3d *corners, long *corner_count, real_point3d *middle, real *reach)
{
	long corner;

	if (surface_index >= ai_nav_paths.structure.pathfinding_surfaces.count ||
		!TEST_FLAG(ai_nav_paths.walkable[surface_index], AI_NAV_WALKABLE_FLAG_BIT))
	{
		return FALSE;
	}
	*corner_count = ai_nav_paths_corners(bsp, surface_index, corners);
	if (*corner_count < 3)
		return FALSE;
	middle->x = middle->y = middle->z = 0.0f;
	for (corner = 0; corner < *corner_count; corner++)
	{
		middle->x += corners[corner].x / (real)*corner_count;
		middle->y += corners[corner].y / (real)*corner_count;
		middle->z += corners[corner].z / (real)*corner_count;
	}
	*reach = 0.0f;
	for (corner = 0; corner < *corner_count; corner++)
		*reach = MAX(*reach, ai_nav_paths_distance3d(middle, &corners[corner]));
	return TRUE;
}

/* whether the object stands across the surface: a line over it at a biped's
knees or chest, from its middle to a little past an edge's, meets it, or
its middle is under it */
static boolean ai_nav_paths_surface_blocked(long object_index, real_point3d const *corners, long corner_count,
	real_point3d const *middle)
{
	static real const heights[] = { 0.35f, 1.0f };
	unsigned long flags = FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit);
	struct collision_result collision;
	real_point3d start = *middle;
	real_vector3d up = { 0.0f, 0.0f, 1.6f };
	long height, corner;

	start.z += 0.05f;
	if (collision_test_vector(flags, &start, &up, NONE, &collision) && collision.type == _collision_result_object &&
		collision.object_index == object_index)
	{
		return TRUE;
	}
	for (height = 0; height < (long)NUMBEROF(heights); height++)
	{
		start.z = middle->z + heights[height];
		for (corner = 0; corner < corner_count; corner++)
		{
			real_point3d const *a = &corners[corner], *b = &corners[(corner + 1) % corner_count];
			real_vector3d vector;
			real length, past;

			vector.i = 0.5f * (a->x + b->x) - start.x;
			vector.j = 0.5f * (a->y + b->y) - start.y;
			vector.k = 0.5f * (a->z + b->z) + heights[height] - start.z;
			/* (on a little past the edge: a door may stand on it) */
			length = (real)sqrt(vector.i * vector.i + vector.j * vector.j + vector.k * vector.k);
			if (length < 0.01f)
				continue;
			past = (length + 0.4f) / length;
			vector.i *= past;
			vector.j *= past;
			vector.k *= past;
			if (collision_test_vector(flags, &start, &vector, NONE, &collision) &&
				collision.type == _collision_result_object && collision.object_index == object_index)
			{
				return TRUE;
			}
		}
	}
	return FALSE;
}

/* the walkable surfaces an object stands across closed, in both copies */
static void ai_nav_paths_close_object(long object_index, char const *why)
{
	struct object_datum *object = object_get(object_index);
	struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&ai_nav_paths.structure.collision_bsp, 0, struct collision_bsp);
	long surface_index, closed = 0;

	for (surface_index = 0; surface_index < bsp->surfaces.count; surface_index++)
	{
		real_point3d corners[AI_NAV_SURFACE_CORNERS], middle;
		real reach;
		long corner_count;

		if (ai_nav_paths_walkable_surface(bsp, surface_index, corners, &corner_count, &middle, &reach) &&
			ai_nav_paths_distance3d(&middle, &object->object.bounding_sphere_center) <
				object->object.bounding_sphere_radius + reach + 0.5f &&
			ai_nav_paths_surface_blocked(object_index, corners, corner_count, &middle))
		{
			ai_nav_paths.walkable[surface_index] &= (byte)~FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			ai_nav_paths.vehicle_walkable[surface_index] &= (byte)~FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			closed++;
		}
	}
	ai_nav_paths.closed_count += closed;
	platform_log("ai nav: %s: %s at (%.1f %.1f %.1f): %ld walkable surfaces closed", why,
		tag_get_name(object->definition_index), object->object.bounding_sphere_center.x,
		object->object.bounding_sphere_center.y, object->object.bounding_sphere_center.z, closed);
}

/* the machines that stand in the way (pathfinding obstacles, not elevators,
not open doors that let a path through) */
static void ai_nav_paths_close_machines(void)
{
	struct object_iterator iterator;
	long closed = 0;

	ai_nav_paths.machines_closed = TRUE;
	object_iterator_new(&iterator, _object_mask_machine, 0);
	while (object_iterator_next(&iterator) && closed < AI_NAV_MAXIMUM_CLOSED_OBJECTS)
	{
		struct object_datum *object = object_get(iterator.index);
		struct machine_definition *definition = machine_definition_get(object->definition_index);

		if (!TEST_FLAG(definition->machine.flags, _machine_is_pathfinding_obstacle_bit) ||
			TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit) ||
			(device_get_position(iterator.index) > 0.5f &&
				TEST_FLAG(definition->machine.flags, _machine_is_not_pathfinding_obstacle_when_open_bit)))
		{
			continue;
		}
		ai_nav_paths_close_object(iterator.index, "a machine in the way");
		closed++;
	}
}

/* a bounded step of the surfaces with no room above them, closed */
static void ai_nav_paths_scan(void)
{
	struct collision_bsp const *bsp;
	long scanned;

	if (ai_nav_paths.scan_done)
		return;
	bsp = TAG_BLOCK_GET_ELEMENT(&ai_nav_paths.structure.collision_bsp, 0, struct collision_bsp);
	for (scanned = 0; scanned < AI_NAV_SCAN_A_TICK; scanned++)
	{
		long surface_index = ai_nav_paths.scan_index++;
		real_point3d corners[AI_NAV_SURFACE_CORNERS], middle;
		real reach;
		long corner_count, sample, covered = 0;

		if (surface_index >= bsp->surfaces.count || surface_index >= ai_nav_paths.structure.pathfinding_surfaces.count)
		{
			ai_nav_paths.scan_done = TRUE;
			platform_log("ai nav: %ld walkable surfaces with no room above closed", ai_nav_paths.roofed_count);
			return;
		}
		if (!ai_nav_paths_walkable_surface(bsp, surface_index, corners, &corner_count, &middle, &reach))
			continue;
		/* (the middle first: covered, the surface is; else most of the
		points between it and the corners) */
		for (sample = -1; sample < corner_count; sample++)
		{
			real_point3d point = middle;

			if (sample >= 0)
			{
				point.x = 0.5f * (middle.x + corners[sample].x);
				point.y = 0.5f * (middle.y + corners[sample].y);
				point.z = 0.5f * (middle.z + corners[sample].z);
			}
			if (nav_roofed(&point))
			{
				if (sample < 0)
				{
					covered = corner_count;
					break;
				}
				covered++;
			}
		}
		if (covered * 2 > corner_count)
		{
			ai_nav_paths.walkable[surface_index] &= (byte)~FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			ai_nav_paths.vehicle_walkable[surface_index] &= (byte)~FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			ai_nav_paths.roofed_count++;
		}
	}
}

/* the ramps a biped walks up (the regions join them), opened to the
bipeds' copy (not the vehicles'), 500 surfaces a tick; then the surfaces
with no room above looked at again with them */
static void ai_nav_paths_open_ramps(void)
{
	long surface_index, count;

	if (ai_nav_paths.ramps_opened || !ai_nav_ready())
		return;
	count = ai_nav_paths.structure.pathfinding_surfaces.count;
	for (surface_index = ai_nav_paths.ramps_cursor; surface_index < count && surface_index < ai_nav_paths.ramps_cursor + 500;
		surface_index++)
	{
		if (ai_nav_ramp(surface_index) && ai_nav_region(surface_index) != NONE &&
			!TEST_FLAG(ai_nav_paths.walkable[surface_index], AI_NAV_WALKABLE_FLAG_BIT))
		{
			ai_nav_paths.walkable[surface_index] |= (byte)FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			ai_nav_paths.ramps_open_count++;
		}
	}
	ai_nav_paths.ramps_cursor = surface_index;
	if (surface_index < count)
		return;
	ai_nav_paths.ramps_opened = TRUE;
	if (ai_nav_paths.ramps_open_count)
	{
		ai_nav_paths.scan_index = 0;
		ai_nav_paths.scan_done = FALSE;
	}
	platform_log("ai nav: %ld ramps opened to the searches", ai_nav_paths.ramps_open_count);
}

/* ---------- the added floors

A Halo 3 level's navigation has surfaces added past the level's own: the
tops of its instanced geometry, which this engine places as objects, and
the copies of the level's own walkable surfaces joined to them
(halo2/h3_level_nav.inc; their pathfinding flag has AI_NAV_ADDED_FLAG_BIT).
No collision test meets them - no leaf of the BSP lists them -, so a ray
down from a point finds the object, or the level's surface whose copy is
walked in its place (nav_walkable). ai_nav_added_surface finds the added surface under a point: the
highest one at or under it, within a depth. A grid of them across, made
when first asked for a structure. */

#define AI_NAV_ADDED_FLAG_BIT 5
#define AI_NAV_ADDED_CELL 2.0f
#define AI_NAV_ADDED_BUCKETS 4096

static struct
{
	struct structure_bsp const *structure;
	long surface_count;
	long tick;
	long count;
	long buckets[AI_NAV_ADDED_BUCKETS];
	long *entry_surface;
	long *entry_next;
	long entry_count;
} ai_nav_added;

static void ai_nav_added_free(void)
{
	if (ai_nav_added.entry_surface)
		free(ai_nav_added.entry_surface);
	if (ai_nav_added.entry_next)
		free(ai_nav_added.entry_next);
	csmemset(&ai_nav_added, 0, sizeof(ai_nav_added));
}

static unsigned long ai_nav_added_bucket(long ix, long iy)
{
	return ((unsigned long)ix * 73856093UL ^ (unsigned long)iy * 19349663UL) % AI_NAV_ADDED_BUCKETS;
}

/* an added surface's corners and its plane (facing up); 0 for one that is not such */
static long ai_nav_added_corners(struct structure_bsp const *structure, struct collision_bsp const *bsp, long surface_index,
	real_point3d *corners, real_plane3d *plane)
{
	byte const *flags = (byte const *)xbox_pointer(structure->pathfinding_surfaces.address);
	struct collision_surface const *surface;
	long edge_index, count = 0, plane_index;

	if (surface_index < 0 || surface_index >= bsp->surfaces.count || surface_index >= structure->pathfinding_surfaces.count ||
		!TEST_FLAG(flags[surface_index], AI_NAV_ADDED_FLAG_BIT))
	{
		return 0;
	}
	surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);
	plane_index = (long)(surface->plane_designator & 0x7FFFFFFF);
	if (plane_index >= bsp->bsp3d.planes.count)
		return 0;
	*plane = *TAG_BLOCK_GET_ELEMENT(&bsp->bsp3d.planes, plane_index, real_plane3d);
	if (plane->n.k < 0.5f)
		return 0;
	edge_index = surface->first_edge_index;
	do
	{
		struct collision_edge const *edge;
		boolean right;

		if (edge_index < 0 || edge_index >= bsp->edges.count)
			return 0;
		edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
		right = edge->surface_indices[1] == surface_index;
		if (!VALID_INDEX(edge->vertex_indices[right], bsp->vertices.count))
			return 0;
		corners[count++] = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[right], struct collision_vertex)->point;
		edge_index = edge->edge_indices[right];
	} while (edge_index != surface->first_edge_index && count < AI_NAV_SURFACE_CORNERS);
	return count;
}

/* the grid made for the level's structure (again for another, or a game begun again) */
static boolean ai_nav_added_ready(void)
{
	struct structure_bsp const *structure = global_structure_bsp_get();
	struct collision_bsp const *bsp;
	long now = game_time_get(), surface_index, pass, index;
	byte const *flags;

	if (!halo3_mode_active() || !structure || structure->collision_bsp.count <= 0 || structure->pathfinding_surfaces.count <= 0)
	{
		if (ai_nav_added.structure)
			ai_nav_added_free();
		return FALSE;
	}
	bsp = TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp);
	if (ai_nav_added.structure == structure && ai_nav_added.surface_count == bsp->surfaces.count && now >= ai_nav_added.tick)
	{
		ai_nav_added.tick = now;
		return ai_nav_added.count > 0;
	}
	ai_nav_added_free();
	ai_nav_added.structure = structure;
	ai_nav_added.surface_count = bsp->surfaces.count;
	ai_nav_added.tick = now;
	for (index = 0; index < AI_NAV_ADDED_BUCKETS; index++)
		ai_nav_added.buckets[index] = NONE;
	flags = (byte const *)xbox_pointer(structure->pathfinding_surfaces.address);
	/* (the entries counted, then made) */
	for (pass = 0; pass < 2; pass++)
	{
		long entries = 0;

		for (surface_index = 0; surface_index < bsp->surfaces.count && surface_index < structure->pathfinding_surfaces.count;
			surface_index++)
		{
			real_point3d corners[AI_NAV_SURFACE_CORNERS];
			real_plane3d plane;
			real low_x, high_x, low_y, high_y;
			long count, corner, x, y;

			if (!TEST_FLAG(flags[surface_index], AI_NAV_ADDED_FLAG_BIT))
				continue;
			count = ai_nav_added_corners(structure, bsp, surface_index, corners, &plane);
			if (count < 3)
				continue;
			low_x = high_x = corners[0].x;
			low_y = high_y = corners[0].y;
			for (corner = 1; corner < count; corner++)
			{
				low_x = MIN(low_x, corners[corner].x);
				high_x = MAX(high_x, corners[corner].x);
				low_y = MIN(low_y, corners[corner].y);
				high_y = MAX(high_y, corners[corner].y);
			}
			for (x = (long)floor(low_x / AI_NAV_ADDED_CELL); x <= (long)floor(high_x / AI_NAV_ADDED_CELL); x++)
			{
				for (y = (long)floor(low_y / AI_NAV_ADDED_CELL); y <= (long)floor(high_y / AI_NAV_ADDED_CELL); y++)
				{
					if (pass)
					{
						unsigned long bucket = ai_nav_added_bucket(x, y);

						ai_nav_added.entry_surface[entries] = surface_index;
						ai_nav_added.entry_next[entries] = ai_nav_added.buckets[bucket];
						ai_nav_added.buckets[bucket] = entries;
					}
					entries++;
				}
			}
			if (!pass)
				ai_nav_added.count++;
		}
		if (!pass)
		{
			if (!entries)
				break;
			ai_nav_added.entry_surface = (long *)malloc(sizeof(long) * (size_t)entries);
			ai_nav_added.entry_next = (long *)malloc(sizeof(long) * (size_t)entries);
			if (!ai_nav_added.entry_surface || !ai_nav_added.entry_next)
			{
				if (ai_nav_added.entry_surface)
					free(ai_nav_added.entry_surface);
				if (ai_nav_added.entry_next)
					free(ai_nav_added.entry_next);
				ai_nav_added.entry_surface = ai_nav_added.entry_next = NULL;
				ai_nav_added.count = 0;
				break;
			}
			ai_nav_added.entry_count = entries;
		}
	}
	if (ai_nav_added.count)
		platform_log("ai nav: %ld surfaces added to the level's for the searches (its objects' floors)", ai_nav_added.count);
	return ai_nav_added.count > 0;
}

boolean ai_nav_added_surfaces(void)
{
	return ai_nav_added_ready();
}

long ai_nav_added_surface(real_point3d const *from, real depth, real_point3d *ground)
{
	struct structure_bsp const *structure;
	struct collision_bsp const *bsp;
	long entry, best = NONE;
	real best_z = 0.0f;

	if (!ai_nav_added_ready())
		return NONE;
	structure = ai_nav_added.structure;
	bsp = TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp);
	for (entry = ai_nav_added.buckets[ai_nav_added_bucket((long)floor(from->x / AI_NAV_ADDED_CELL), (long)floor(from->y / AI_NAV_ADDED_CELL))];
		entry != NONE; entry = ai_nav_added.entry_next[entry])
	{
		real_point3d corners[AI_NAV_SURFACE_CORNERS];
		real_plane3d plane;
		long surface_index = ai_nav_added.entry_surface[entry];
		long count = ai_nav_added_corners(structure, bsp, surface_index, corners, &plane), corner;
		long left = 0, right = 0;
		real z;

		if (count < 3)
			continue;
		/* (inside across: on one side of every edge, or within a finger of it) */
		for (corner = 0; corner < count; corner++)
		{
			real_point3d const *a = &corners[corner], *b = &corners[(corner + 1) % count];
			real cross = (b->x - a->x) * (from->y - a->y) - (b->y - a->y) * (from->x - a->x);
			real length = (real)sqrt((b->x - a->x) * (b->x - a->x) + (b->y - a->y) * (b->y - a->y));

			if (cross > 0.02f * length)
				left++;
			else if (cross < -0.02f * length)
				right++;
		}
		if (left && right)
			continue;
		z = (plane.d - plane.n.i * from->x - plane.n.j * from->y) / plane.n.k;
		if (z > from->z || z < from->z - depth || (best != NONE && z <= best_z))
			continue;
		best = surface_index;
		best_z = z;
	}
	if (best != NONE && ground)
	{
		ground->x = from->x;
		ground->y = from->y;
		ground->z = best_z;
	}
	return best;
}

/* A point on the added floors kept a margin in from their open edges - the edges no walkable surface
is joined across: a drop's lip, a wall's foot. A search's steps are edges' middles, and where a floor
has a narrow strip along its lip (a kerb's top cut from it) the steps ran along the lip itself; a biped
walking them slipped off. The point is moved in by what it lacks from each such edge near its height
(the pushes of opposite edges set against each other: a walkway narrower than twice the margin keeps
its middle), and left where it was when no added floor is under where it would go. TRUE when moved. */
boolean ai_nav_added_edge_margin(real_point3d *point, real margin)
{
	struct structure_bsp const *structure;
	struct collision_bsp const *bsp;
	byte const *flags;
	real_point3d moved, ground;
	real last_x = 0.0f, last_y = 0.0f;
	long pass;
	boolean any = FALSE;

	if (margin <= 0.0f || !ai_nav_added_ready())
		return FALSE;
	structure = ai_nav_added.structure;
	bsp = TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp);
	flags = (byte const *)xbox_pointer(structure->pathfinding_surfaces.address);
	moved = *point;
	for (pass = 0; pass < 4; pass++)
	{
		long low_x = (long)floor((moved.x - margin) / AI_NAV_ADDED_CELL), high_x = (long)floor((moved.x + margin) / AI_NAV_ADDED_CELL);
		long low_y = (long)floor((moved.y - margin) / AI_NAV_ADDED_CELL), high_y = (long)floor((moved.y + margin) / AI_NAV_ADDED_CELL);
		real push_east = 0.0f, push_west = 0.0f, push_north = 0.0f, push_south = 0.0f, push_x, push_y;
		long x, y, entry;

		for (x = low_x; x <= high_x; x++)
		{
			for (y = low_y; y <= high_y; y++)
			{
				for (entry = ai_nav_added.buckets[ai_nav_added_bucket(x, y)]; entry != NONE; entry = ai_nav_added.entry_next[entry])
				{
					real_point3d corners[AI_NAV_SURFACE_CORNERS];
					long neighbours[AI_NAV_SURFACE_CORNERS];
					long surface_index = ai_nav_added.entry_surface[entry];
					long count = nav_corners(bsp, surface_index, corners, neighbours), corner;
					real middle_x = 0.0f, middle_y = 0.0f;

					if (count < 3 || count > AI_NAV_SURFACE_CORNERS)
						continue;
					for (corner = 0; corner < count; corner++)
					{
						middle_x += corners[corner].x / (real)count;
						middle_y += corners[corner].y / (real)count;
					}
					for (corner = 0; corner < count; corner++)
					{
						real_point3d const *a = &corners[corner], *b = &corners[(corner + 1) % count];
						long neighbour = neighbours[corner];
						real edge_x = b->x - a->x, edge_y = b->y - a->y;
						real length = (real)sqrt(edge_x * edge_x + edge_y * edge_y);
						real in_x, in_y, inside, along, near_x, near_y, near_z, distance, lack;

						/* (a walkable surface joined across it: no lip) */
						if (neighbour >= 0 && neighbour < structure->pathfinding_surfaces.count &&
							TEST_FLAG(flags[neighbour], AI_NAV_ADDED_FLAG_BIT) && TEST_FLAG(flags[neighbour], NAV_WALKABLE_BIT))
						{
							continue;
						}
						if (length < 0.0001f)
							continue;
						/* (the way in across the edge: towards the surface's middle) */
						in_x = -edge_y / length;
						in_y = edge_x / length;
						if ((middle_x - a->x) * in_x + (middle_y - a->y) * in_y < 0.0f)
						{
							in_x = -in_x;
							in_y = -in_y;
						}
						/* (the point on the surface's side of it, or on it: another floor's lip beyond a
						seam is not this point's) */
						inside = (moved.x - a->x) * in_x + (moved.y - a->y) * in_y;
						if (inside < -0.05f || inside >= margin)
							continue;
						along = ((moved.x - a->x) * edge_x + (moved.y - a->y) * edge_y) / (length * length);
						along = PIN(along, 0.0f, 1.0f);
						near_x = a->x + edge_x * along;
						near_y = a->y + edge_y * along;
						near_z = a->z + (b->z - a->z) * along;
						if (fabs(near_z - moved.z) > 0.6f)
							continue;
						distance = (real)sqrt((moved.x - near_x) * (moved.x - near_x) + (moved.y - near_y) * (moved.y - near_y));
						if (distance >= margin)
							continue;
						lack = margin - distance;
						/* (past the edge's end, round its corner: away from the corner) */
						if ((along <= 0.0f || along >= 1.0f) && distance > 0.01f)
						{
							in_x = (moved.x - near_x) / distance;
							in_y = (moved.y - near_y) / distance;
						}
						push_east = MAX(push_east, in_x * lack);
						push_west = MIN(push_west, in_x * lack);
						push_north = MAX(push_north, in_y * lack);
						push_south = MIN(push_south, in_y * lack);
					}
				}
			}
		}
		push_x = push_east + push_west;
		push_y = push_north + push_south;
		if (fabs(push_x) < 0.005f && fabs(push_y) < 0.005f)
			break;
		/* (back the way it came: between two lips, half the way each time) */
		if (pass && push_x * last_x + push_y * last_y < 0.0f)
		{
			push_x *= 0.5f;
			push_y *= 0.5f;
		}
		moved.x += push_x;
		moved.y += push_y;
		last_x = push_x;
		last_y = push_y;
		any = TRUE;
	}
	if (!any)
		return FALSE;
	moved.z = point->z + 0.4f;
	if (ai_nav_added_surface(&moved, 0.8f, &ground) == NONE)
		return FALSE;
	*point = ground;
	return TRUE;
}

/* Whether the straight way between two points keeps to the added floors: a place every tenth of a
unit along it with an added floor under it, near the height of the one before. A search's steps are
edges' middles, each one's straight way to the next inside one surface; a biped that takes a step as
reached from a little way off walks another line, which can leave the floor (round a platform's
corner, over the gap beside a ramp's top). TRUE as well when the first point is on no added floor:
nothing is known of it then. */
boolean ai_nav_added_walk_clear(real_point3d const *from, real_point3d const *to)
{
	real_point3d probe, ground;
	real across = (real)sqrt((to->x - from->x) * (to->x - from->x) + (to->y - from->y) * (to->y - from->y));
	long count = (long)ceil(across / 0.1f), index;

	if (!ai_nav_added_ready())
		return TRUE;
	probe = *from;
	probe.z += 0.5f;
	if (ai_nav_added_surface(&probe, 1.0f, &ground) == NONE)
		return TRUE;
	for (index = 1; index <= count && index <= 400; index++)
	{
		real part = (real)index / (real)count;

		probe.x = from->x + (to->x - from->x) * part;
		probe.y = from->y + (to->y - from->y) * part;
		probe.z = ground.z + 0.5f;
		if (ai_nav_added_surface(&probe, 1.0f, &ground) == NONE)
			return FALSE;
	}
	return TRUE;
}

/* ---------- the added floors for the engine's own searches

The engine's actors (a campaign's allies and enemies) search the level's structure itself, from the
surface they stand on to a firing position's or an order's - the level's own surfaces, which on a Halo 3
level are often no more than its shell: an actor on an instanced floor stood on nothing walkable, and a
way across such a floor was never found. Here a search's two ends are put on the added floors (path.c
asks as a search begins, a destination is given to one already made, or a distance is asked of one): the
added surface under each end's point, or beside it within a step. Both ends, or neither: when no added
floor is under an end that is on a walkable surface of the level's own, the search is left on the
level's own surfaces as before, so no actor is left with a start and a goal that no search joins. The
level's own flags stay as they are (bipeds.c's standing surfaces are the level's). A point's answer is
kept (a firing position is asked about again and again). HALO_H3_NAV_ACTORS=0: off. The bots' searches
have their own copies of the structure and are left alone, as is any search off the game's own thread
(the bots' helper). */

#define AI_NAV_ACTOR_MEMO 8192

static struct
{
	short enabled; /* 0: not read yet; 1 on; -1 off */
	const struct structure_bsp *structure;
	long surface_count;
	struct
	{
		real_point3d point;
		long given;
		long answer;
		boolean valid;
	} memo[AI_NAV_ACTOR_MEMO];
	/* debug.txt's line */
	long searches_added;
	long searches_own;
	long start_misses;
	long end_misses;
	long estimates_added;
	long bipeds_found;
	long reported_tick;
	long reported_total;
} ai_nav_actor;

static __thread boolean ai_nav_helper_thread_flag;

void ai_nav_helper_thread(void)
{
	ai_nav_helper_thread_flag = TRUE;
}

static boolean ai_nav_actor_surface_added(struct structure_bsp const *structure, long surface_index)
{
	byte const *flags = (byte const *)xbox_pointer(structure->pathfinding_surfaces.address);

	return surface_index >= 0 && surface_index < structure->pathfinding_surfaces.count &&
		TEST_FLAG(flags[surface_index], AI_NAV_ADDED_FLAG_BIT);
}

static boolean ai_nav_actor_surface_walkable(struct structure_bsp const *structure, long surface_index)
{
	byte const *flags = (byte const *)xbox_pointer(structure->pathfinding_surfaces.address);

	return surface_index >= 0 && surface_index < structure->pathfinding_surfaces.count &&
		TEST_FLAG(flags[surface_index], NAV_WALKABLE_BIT);
}

/* whether the engine's searches are put on the added floors here and now */
static boolean ai_nav_actor_on(void)
{
	/* (Halo 3: ODST's Firefight - HALO_H3_SURVIVAL=1 on an ODST level -: off unless HALO_H3_NAV_ACTORS=1. On sc120 every search
	from a wave's closet to the arena on the added floors failed - actor_move_to_point gave 0 and the wave never left its
	closets -; on the level's own floors the same searches succeed and it walks out) */
	static int firefight_asked = -1;
	extern boolean halo3odst_mode_active(void);

	if (firefight_asked < 0)
		firefight_asked = getenv("HALO_H3_SURVIVAL") && atoi(getenv("HALO_H3_SURVIVAL")) && !(getenv("HALO_H3_NAV_ACTORS") &&
			atoi(getenv("HALO_H3_NAV_ACTORS")));
	if (!ai_nav_actor.enabled)
	{
		char const *setting = getenv("HALO_H3_NAV_ACTORS");

		ai_nav_actor.enabled = setting && !atoi(setting) ? -1 : 1;
	}
	if (firefight_asked && halo3odst_mode_active())
		return FALSE;
	if (ai_nav_actor.enabled < 0 || ai_nav_helper_thread_flag || !ai_nav_added_ready())
		return FALSE;
	if (ai_nav_actor.structure != ai_nav_added.structure || ai_nav_actor.surface_count != ai_nav_added.surface_count)
	{
		long index;

		ai_nav_actor.structure = ai_nav_added.structure;
		ai_nav_actor.surface_count = ai_nav_added.surface_count;
		for (index = 0; index < AI_NAV_ACTOR_MEMO; index++)
			ai_nav_actor.memo[index].valid = FALSE;
	}
	return TRUE;
}

/* the added surface for a point given with a surface of the level's own (or none): the one under the
point, else under a place a step to a side of it; NONE for none */
static long ai_nav_actor_surface(real_point3d const *point, long surface_index)
{
	static real const sides[8][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f },
		{ 0.7f, 0.7f }, { -0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, -0.7f } };
	unsigned long key;
	real_point3d from = *point;
	long answer, ring, side;

	if (ai_nav_actor_surface_added(ai_nav_added.structure, surface_index))
		return surface_index;
	key = ((unsigned long)(long)floor(point->x * 16.0f) * 73856093UL ^ (unsigned long)(long)floor(point->y * 16.0f) * 19349663UL ^
		(unsigned long)(long)floor(point->z * 16.0f) * 83492791UL ^ (unsigned long)surface_index * 2654435761UL) % AI_NAV_ACTOR_MEMO;
	if (ai_nav_actor.memo[key].valid && ai_nav_actor.memo[key].given == surface_index &&
		ai_nav_actor.memo[key].point.x == point->x && ai_nav_actor.memo[key].point.y == point->y &&
		ai_nav_actor.memo[key].point.z == point->z)
	{
		return ai_nav_actor.memo[key].answer;
	}
	from.z += 0.35f;
	answer = ai_nav_added_surface(&from, 1.0f, NULL);
	for (ring = 1; ring <= 2 && answer == NONE; ring++)
	{
		for (side = 0; side < 8 && answer == NONE; side++)
		{
			from.x = point->x + sides[side][0] * 0.35f * (real)ring;
			from.y = point->y + sides[side][1] * 0.35f * (real)ring;
			answer = ai_nav_added_surface(&from, 1.0f, NULL);
		}
	}
	ai_nav_actor.memo[key].point = *point;
	ai_nav_actor.memo[key].given = surface_index;
	ai_nav_actor.memo[key].answer = answer;
	ai_nav_actor.memo[key].valid = TRUE;
	return answer;
}

static void ai_nav_actor_report(void)
{
	long now = game_time_get();
	long total = ai_nav_actor.searches_added + ai_nav_actor.searches_own + ai_nav_actor.estimates_added + ai_nav_actor.bipeds_found;

	if (now < ai_nav_actor.reported_tick)
		ai_nav_actor.reported_tick = now;
	if (now - ai_nav_actor.reported_tick < 30 * 30 || total == ai_nav_actor.reported_total)
		return;
	ai_nav_actor.reported_tick = now;
	ai_nav_actor.reported_total = total;
	platform_log("ai nav: actors at tick %ld: searches on the added floors %ld, left on the level's own %ld (no added floor "
		"under the start %ld, under the goal %ld); distances asked on the added floors %ld; bipeds and firing "
		"positions given an added surface %ld", now, ai_nav_actor.searches_added, ai_nav_actor.searches_own, ai_nav_actor.start_misses,
		ai_nav_actor.end_misses, ai_nav_actor.estimates_added, ai_nav_actor.bipeds_found);
}

/* (path.c: path_state_find as a search begins - begin -, and path_state_destination, whose state may be
one already searched) */
void ai_nav_actor_path(struct path_state *state, boolean begin)
{
	long start, end, start_added, end_added = NONE;

	if (!state || state->structure != global_structure_bsp_get() || !state->input.start_valid || !ai_nav_actor_on() ||
		state->structure != ai_nav_added.structure)
	{
		return;
	}
	start = state->input.start_surface_index;
	end = state->destination_valid ? state->destination.surface_index : NONE;
	if (!begin)
	{
		/* (a destination given to a search made already: put where the search went) */
		if (state->node_count > 0 && state->destination_valid && ai_nav_actor_surface_added(state->structure, start) &&
			!ai_nav_actor_surface_added(state->structure, end))
		{
			end_added = ai_nav_actor_surface(&state->destination.point, end);
			if (end_added != NONE)
				state->destination.surface_index = end_added;
			else
				ai_nav_actor.end_misses++;
		}
		return;
	}
	start_added = ai_nav_actor_surface(&state->input.start_point, start);
	if (state->destination_valid)
		end_added = ai_nav_actor_surface(&state->destination.point, end);
	if (start_added == NONE)
	{
		ai_nav_actor.searches_own++;
		ai_nav_actor.start_misses++;
	}
	else if (state->destination_valid && end_added == NONE && ai_nav_actor_surface_walkable(state->structure, end) &&
		ai_nav_actor_surface_walkable(state->structure, start) && !ai_nav_actor_surface_added(state->structure, start))
	{
		/* (the goal on a floor of the level's own with no added one under it: as before) */
		ai_nav_actor.searches_own++;
		ai_nav_actor.end_misses++;
	}
	else
	{
		state->input.start_surface_index = start_added;
		if (end_added != NONE)
			state->destination.surface_index = end_added;
		ai_nav_actor.searches_added++;
	}
	ai_nav_actor_report();
}

/* (path.c: path_state_estimated_distance) the surface a distance is asked to, where the search went */
long ai_nav_actor_path_end(struct path_state const *state, real_point3d const *point, long surface_index)
{
	long added;

	if (!state || !point || state->structure != global_structure_bsp_get() || !ai_nav_actor_on() ||
		state->structure != ai_nav_added.structure || !ai_nav_actor_surface_added(state->structure, state->input.start_surface_index) ||
		ai_nav_actor_surface_added(state->structure, surface_index))
	{
		return surface_index;
	}
	added = ai_nav_actor_surface(point, surface_index);
	if (added == NONE)
		return surface_index;
	ai_nav_actor.estimates_added++;
	return added;
}

/* (bipeds.c, and a firing position made ready: a biped or a point with no surface of the level's under
it - on an instanced floor) the added surface under it and the point on it; NONE for none */
long ai_nav_actor_ground_surface(real_point3d const *origin, real_point3d *point)
{
	real_point3d from = *origin, ground;
	long added;

	if (!ai_nav_actor_on())
		return NONE;
	from.z += 0.4f;
	added = ai_nav_added_surface(&from, 2.4f, &ground);
	if (added == NONE)
		return NONE;
	*point = ground;
	ai_nav_actor.bipeds_found++;
	return added;
}

/* ---------- the walkable copy: public code */

void ai_nav_set_release(void (*release)(void))
{
	ai_nav_paths_release = release;
}

boolean ai_nav_walkable(long surface_index, boolean vehicle)
{
	byte const *walkable = vehicle ? ai_nav_paths.vehicle_walkable : ai_nav_paths.walkable;

	if (!walkable || surface_index < 0 || surface_index >= ai_nav_paths.structure.pathfinding_surfaces.count)
		return FALSE;
	return TEST_FLAG(walkable[surface_index], AI_NAV_WALKABLE_FLAG_BIT) ? TRUE : FALSE;
}

void ai_nav_close_object(long object_index, char const *why)
{
	if (!ai_nav_paths.walkable || ai_nav_paths.source != global_structure_bsp_get() || !object_try_and_get(object_index))
		return;
	ai_nav_paths_close_object(object_index, why);
}

void ai_nav_close_for_vehicles(real_point3d const *point, real_point3d const *vehicle_point,
	real_point3d const *goal_point, real vehicle_radius)
{
	struct collision_bsp const *bsp;
	long surface_index, closed = 0;
	real about = MAX(1.5f, vehicle_radius);

	if (!ai_nav_paths.walkable || ai_nav_paths.source != global_structure_bsp_get())
		return;
	bsp = TAG_BLOCK_GET_ELEMENT(&ai_nav_paths.vehicle_structure.collision_bsp, 0, struct collision_bsp);
	for (surface_index = 0; surface_index < bsp->surfaces.count; surface_index++)
	{
		real_point3d corners[AI_NAV_SURFACE_CORNERS], middle;
		real reach;
		long corner_count;
		struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);
		struct collision_edge const *edge;
		struct collision_vertex const *vertex;

		if (surface_index >= ai_nav_paths.vehicle_structure.pathfinding_surfaces.count ||
			!TEST_FLAG(ai_nav_paths.vehicle_walkable[surface_index], AI_NAV_WALKABLE_FLAG_BIT) ||
			!VALID_INDEX(surface->first_edge_index, bsp->edges.count))
		{
			continue;
		}
		/* (a corner far off: the surface is, the corners of the near ones
		alone worked out) */
		edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, surface->first_edge_index, struct collision_edge);
		if (!VALID_INDEX(edge->vertex_indices[0], bsp->vertices.count))
			continue;
		vertex = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[0], struct collision_vertex);
		if ((real)hypot(vertex->point.x - point->x, vertex->point.y - point->y) > 8.0f ||
			!ai_nav_paths_walkable_surface(bsp, surface_index, corners, &corner_count, &middle, &reach))
		{
			continue;
		}
		if ((real)hypot(middle.x - point->x, middle.y - point->y) < about && fabs(middle.z - point->z) < 2.5f &&
			(real)hypot(middle.x - vehicle_point->x, middle.y - vehicle_point->y) > 1.2f &&
			(real)hypot(middle.x - goal_point->x, middle.y - goal_point->y) > 3.0f)
		{
			ai_nav_paths.vehicle_walkable[surface_index] &= (byte)~FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			closed++;
		}
	}
	ai_nav_paths.vehicle_closed_count += closed;
	platform_log("ai nav: a vehicle stuck at (%.1f %.1f %.1f): %ld walkable surfaces before it closed to vehicles (%ld in all)",
		vehicle_point->x, vehicle_point->y, vehicle_point->z, closed, ai_nav_paths.vehicle_closed_count);
}

void ai_nav_map_reset(void)
{
	ai_nav_added_free();
	ai_nav_paths_free();
	ai_nav_reset();
}

void ai_nav_map_update(long biped_definition_index)
{
	long now = game_time_get();

	/* (once a tick; a new structure or a game started again: made again) */
	if (ai_nav_paths.source && ai_nav_paths.source != global_structure_bsp_get())
		ai_nav_map_reset();
	if (ai_nav_paths.stepped_tick != NONE && now < ai_nav_paths.stepped_tick)
		ai_nav_map_reset();
	if (now == ai_nav_paths.stepped_tick || !ai_nav_paths_copy())
		return;
	ai_nav_paths.stepped_tick = now;
	if (!ai_nav_paths.machines_closed)
		ai_nav_paths_close_machines();
	ai_nav_set_biped(biped_definition_index);
	ai_nav_paths_scan();
	ai_nav_update();
	ai_nav_paths_open_ramps();
	if (ai_nav_map_ready() && !ai_nav_paths.ready_logged)
	{
		ai_nav_paths.ready_logged = TRUE;
		platform_log("ai nav: the map's navigation is made: %ld hops", ai_nav_hop_count());
	}
}

boolean ai_nav_map_ready(void)
{
	return ai_nav_paths.walkable && ai_nav_phase() >= 5 && ai_nav_paths.ramps_opened;
}

struct structure_bsp *ai_nav_structure(boolean vehicle)
{
	if (!ai_nav_paths.walkable || ai_nav_paths.source != global_structure_bsp_get())
		return NULL;
	return vehicle ? &ai_nav_paths.vehicle_structure : &ai_nav_paths.structure;
}

long ai_nav_ground_surface(real_point3d const *point, real_point3d *ground)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -6.0f };

	start.z += 0.4f;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&start, &down, NONE, &collision) && collision.type == _collision_result_structure)
	{
		/* (an added surface there, or over it: that one) */
		long added = ai_nav_added_surface(&start, start.z - collision.point.z + 0.05f, &collision.point);

		if (ground)
			*ground = collision.point;
		return added != NONE ? added : collision.surface_index;
	}
	return ai_nav_added_surface(&start, 6.0f, ground);
}

/* ---------- the test (debug: HALO_AI_NAV_TEST, in a network test's game) */

static struct
{
	boolean done;
	long biped;
} ai_nav_test;

void ai_nav_test_update(void)
{
	struct scenario *scenario;
	struct player_starting_location const *from = NULL, *to = NULL;
	real best = 0.0f;
	long index, other;

	if (ai_nav_test.done || !getenv("HALO_AI_NAV_TEST") || !(scenario = global_scenario_get()))
		return;
	/* (the biped: the first player's unit's) */
	if (ai_nav_test.biped == 0)
	{
		struct data_iterator iterator;
		struct player_datum *player;

		ai_nav_test.biped = NONE;
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (object_try_and_get(player->unit_index))
			{
				ai_nav_test.biped = object_get(player->unit_index)->definition_index;
				break;
			}
		}
		if (ai_nav_test.biped == NONE)
		{
			ai_nav_test.biped = 0;
			return;
		}
	}
	ai_nav_map_update(ai_nav_test.biped);
	if (!ai_nav_map_ready())
		return;
	ai_nav_test.done = TRUE;
	/* (the two starting locations furthest apart) */
	for (index = 0; index < scenario->players.count; index++)
	{
		for (other = index + 1; other < scenario->players.count; other++)
		{
			struct player_starting_location const *a =
				TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);
			struct player_starting_location const *b =
				TAG_BLOCK_GET_ELEMENT(&scenario->players, other, struct player_starting_location);
			real distance = ai_nav_paths_distance3d(&a->position, &b->position);

			if (distance > best)
			{
				best = distance;
				from = a;
				to = b;
			}
		}
	}
	if (!from)
	{
		platform_log("ai nav test: failed: the map has fewer than two starting locations");
		return;
	}
	{
		static struct path_state state;
		struct path_input input;
		real_point3d start, goal;
		long start_surface = ai_nav_ground_surface(&from->position, &start);
		long goal_surface = ai_nav_ground_surface(&to->position, &goal);
		long start_region = ai_nav_region(start_surface), goal_region = ai_nav_region(goal_surface);
		boolean found = FALSE;
		real cost = 0.0f;
		long hop = NONE;

		platform_log("ai nav test: %ld hops; from (%.1f %.1f %.1f) region %ld to (%.1f %.1f %.1f) region %ld, %.0f units apart",
			ai_nav_hop_count(), start.x, start.y, start.z, start_region, goal.x, goal.y, goal.z, goal_region, (double)best);
		if (start_surface == NONE || goal_surface == NONE || start_region == NONE || goal_region == NONE)
		{
			platform_log("ai nav test: failed: a starting location on no walkable ground");
			return;
		}
		if (start_region != goal_region)
		{
			/* (another region: the first hop of the way, by jumps, drops
			and gaps alone, then the search to its entrance) */
			hop = ai_nav_route_kinds(start_surface, &start, goal_surface, &goal, game_time_get(), &cost,
				(1UL << _ai_nav_hop_jump_up) | (1UL << _ai_nav_hop_drop) | (1UL << _ai_nav_hop_gap));
			if (hop < 0)
			{
				platform_log("ai nav test: failed: no way between the regions");
				return;
			}
			goal = ai_nav_hop_get(hop)->entrance;
			goal_surface = ai_nav_hop_get(hop)->entrance_surface_index;
		}
		/* (a long way across a large level is more surfaces than a search
		holds: each search goes as near as it reaches, and the next from
		there, as the bots search; 16 legs at most) */
		{
			long leg;
			real left = ai_nav_paths_distance3d(&start, &goal);

			for (leg = 0; leg < 16 && !found; leg++)
			{
				real now_left;

				path_input_new(&input, 0.25f, FALSE, NONE);
				path_input_set_start(&input, &start, start_surface);
				path_state_new(&input, &state, NULL);
				state.structure = ai_nav_structure(FALSE);
				path_state_destination(&state, &goal, goal_surface, 1000.0f);
				if (!state.structure || !path_state_find(&state))
					break;
				now_left = ai_nav_paths_distance3d(&state.closest_point, &goal);
				platform_log("ai nav test: leg %ld from (%.1f %.1f %.1f) reaches (%.1f %.1f %.1f), %.1f units from the goal",
					leg + 1, start.x, start.y, start.z, state.closest_point.x, state.closest_point.y, state.closest_point.z,
					(double)now_left);
				if (now_left < 1.5f)
					found = TRUE;
				else if (now_left > left - 0.5f)
					break;
				left = now_left;
				start_surface = ai_nav_ground_surface(&state.closest_point, &start);
				if (start_surface == NONE)
					break;
			}
		}
		platform_log("ai nav test: path %s%s%s", found ? "found" : "not found",
			hop != NONE ? " to the first hop" : " to the goal", hop != NONE ? ", the rest by hops" : "");
		platform_log("ai nav test: %s", found ? "passed" : "failed");
	}
}

#ifdef HALO_HALO2
/* (Halo 3 mode: a multiplayer level's door that a switch opens, halo2/h3_campaign_devices.inc) the walkable surfaces
the door's object stands across are closed in both copies while it is shut, and those are opened again once it is
open. Asked again and again by its number: nothing is done while the door is as it was last told; a copy made anew
has the door's surfaces open again, which is seen by the first of them. Not before the map's regions are made: they
are made with the way through the door, so a search after it opens is not refused as unreachable.
(At the file's end: the lines above keep their numbers, which the Halo 1 build's allocations carry.) */
enum
{
	AI_NAV_DOORS = 16,
	AI_NAV_DOOR_SURFACES = 128,
};

static struct
{
	boolean shut;
	long count;
	long surfaces[AI_NAV_DOOR_SURFACES];
} ai_nav_doors[AI_NAV_DOORS];

/* (the doors told shut or open so far: a way-point's walks measured before a change are measured again) */
static long ai_nav_guide_generation;

void ai_nav_door_set(long door, long object_index, boolean shut)
{
	struct collision_bsp const *bsp;
	struct object_datum *object;
	long surface_index, k;

	if (door < 0 || door >= AI_NAV_DOORS || !ai_nav_map_ready() || ai_nav_paths.source != global_structure_bsp_get())
		return;
	/* (a copy made anew: what was closed is open again) */
	if (ai_nav_doors[door].shut && (!ai_nav_doors[door].count || ai_nav_doors[door].surfaces[0] >= ai_nav_paths.structure.pathfinding_surfaces.count ||
		TEST_FLAG(ai_nav_paths.walkable[ai_nav_doors[door].surfaces[0]], AI_NAV_WALKABLE_FLAG_BIT)))
	{
		ai_nav_doors[door].shut = FALSE;
		ai_nav_doors[door].count = 0;
	}
	if (ai_nav_doors[door].shut == (shut != FALSE))
		return;
	if (!shut)
	{
		for (k = 0; k < ai_nav_doors[door].count; k++)
		{
			ai_nav_paths.walkable[ai_nav_doors[door].surfaces[k]] |= (byte)FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			ai_nav_paths.vehicle_walkable[ai_nav_doors[door].surfaces[k]] |= (byte)FLAG(AI_NAV_WALKABLE_FLAG_BIT);
		}
		platform_log("ai nav: door %ld is open: %ld walkable surfaces opened again", door, ai_nav_doors[door].count);
		ai_nav_doors[door].shut = FALSE;
		ai_nav_doors[door].count = 0;
		ai_nav_guide_generation++;
		return;
	}
	if (!(object = object_try_and_get(object_index)))
		return;
	bsp = TAG_BLOCK_GET_ELEMENT(&ai_nav_paths.structure.collision_bsp, 0, struct collision_bsp);
	for (surface_index = 0; surface_index < bsp->surfaces.count && ai_nav_doors[door].count < AI_NAV_DOOR_SURFACES; surface_index++)
	{
		real_point3d corners[AI_NAV_SURFACE_CORNERS], middle;
		real reach;
		long corner_count;

		if (ai_nav_paths_walkable_surface(bsp, surface_index, corners, &corner_count, &middle, &reach) &&
			ai_nav_paths_distance3d(&middle, &object->object.bounding_sphere_center) < object->object.bounding_sphere_radius + reach + 0.5f &&
			ai_nav_paths_surface_blocked(object_index, corners, corner_count, &middle))
		{
			ai_nav_paths.walkable[surface_index] &= (byte)~FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			ai_nav_paths.vehicle_walkable[surface_index] &= (byte)~FLAG(AI_NAV_WALKABLE_FLAG_BIT);
			ai_nav_doors[door].surfaces[ai_nav_doors[door].count++] = surface_index;
		}
	}
	ai_nav_doors[door].shut = ai_nav_doors[door].count > 0;
	if (ai_nav_doors[door].shut)
		platform_log("ai nav: door %ld is shut at (%.1f %.1f %.1f): %ld walkable surfaces closed until it opens", door,
		object->object.bounding_sphere_center.x, object->object.bounding_sphere_center.y, object->object.bounding_sphere_center.z,
		ai_nav_doors[door].count);
	ai_nav_guide_generation++;
}

/* (Halo 3 mode: a level with added floors) A way-point on the way to a goal a search fell short of. A
level's added floors are many small surfaces (Orbital's: about 8600, its corridors cut along every trim),
and a search holds 1024 of them: from one end of a corridor to the far end of another it ran out, and its
nearest point to the goal was a dead end beside it (the lower hallway's slope under the upper hallway,
which a wall parts from it). A search to a room whose door is shut stopped short as well: the regions are
made with the way through the door, so no jump was asked for, and the room's other way in is a jump. The
surfaces the searches walk are joined across their shared edges and by the navigation's jumps, and the walk
from every one of them to the goal's surface measured (middle to middle, and a jump's cost); from the
start's surface the way is followed towards the goal, and the surface some way along it is the way-point,
or the take-off of a jump met first. Measured again for another goal, when a door opens or shuts, and every
few seconds (the machines that close surfaces in the searches' copy, a jump that failed). FALSE: the goal
is near and no jump on the way, or it is not reached from the start, or none of this level. */
enum
{
	AI_NAV_GUIDES = 4,
	AI_NAV_GUIDE_SECONDS = 3,
};

static struct
{
	long goal_surface_index;
	long surface_count;
	byte const *walkable;
	long generation;
	long tick;
	real *distance;
	long *next;
	long *heap;
	/* the jump taken from a surface to its next (NONE: walked across their shared edge) */
	long *via_hop;
	long used_tick;
} ai_nav_guides[AI_NAV_GUIDES];

/* (a measure's) the jumps by the surface they land on: the first, and each one's next */
static long *ai_nav_guide_hop_first;
static long ai_nav_guide_hop_first_count;
static long ai_nav_guide_hop_next[AI_NAV_MAXIMUM_HOPS];

static void ai_nav_guide_middle(struct collision_bsp const *bsp, long surface_index, real_point3d *middle)
{
	real_point3d corners[AI_NAV_SURFACE_CORNERS];
	long count = ai_nav_paths_corners(bsp, surface_index, corners), k;

	middle->x = middle->y = middle->z = 0.0f;
	for (k = 0; k < count; k++)
	{
		middle->x += corners[k].x / (real)count;
		middle->y += corners[k].y / (real)count;
		middle->z += corners[k].z / (real)count;
	}
}

static boolean ai_nav_guide_walkable(long surface_index, long count)
{
	return surface_index >= 0 && surface_index < count && TEST_FLAG(ai_nav_paths.walkable[surface_index], AI_NAV_WALKABLE_FLAG_BIT);
}

/* a surface reached from another nearer the goal (by the walk or a jump): pushed, and up the heap */
static void ai_nav_guide_push(long slot, long *heap_count, long heap_size, long surface_index, long nearer, long hop_index, real d)
{
	real *distance = ai_nav_guides[slot].distance;
	long *heap = ai_nav_guides[slot].heap, i;

	if ((distance[surface_index] >= 0.0f && d >= distance[surface_index] - 1e-4f) || *heap_count >= heap_size)
		return;
	distance[surface_index] = d;
	ai_nav_guides[slot].next[surface_index] = nearer;
	ai_nav_guides[slot].via_hop[surface_index] = hop_index;
	for (i = (*heap_count)++; i > 0 && distance[heap[(i - 1) / 2]] > d; i = (i - 1) / 2)
		heap[i] = heap[(i - 1) / 2];
	heap[i] = surface_index;
}

/* the walk from every surface to the goal's (Dijkstra's, a binary heap of surfaces; a surface met again
nearer is pushed again), across the surfaces' shared edges and the jumps the navigation found (not the
teleporters and ladders: the bots take those their own way) */
static boolean ai_nav_guide_measure(long slot, struct collision_bsp const *bsp, long goal_surface_index, long count, long now)
{
	real *distance = ai_nav_guides[slot].distance;
	long *next = ai_nav_guides[slot].next, *heap = ai_nav_guides[slot].heap;
	long heap_count = 0, heap_size = count * 4, s, hop_count = MIN(ai_nav_hop_count(), (long)AI_NAV_MAXIMUM_HOPS);

	if (ai_nav_guide_hop_first_count != count)
	{
		if (ai_nav_guide_hop_first)
			free(ai_nav_guide_hop_first);
		ai_nav_guide_hop_first = (long *)malloc(sizeof(long) * (size_t)count);
		ai_nav_guide_hop_first_count = ai_nav_guide_hop_first ? count : 0;
	}
	if (ai_nav_guide_hop_first)
	{
		for (s = 0; s < count; s++)
			ai_nav_guide_hop_first[s] = NONE;
		for (s = 0; s < hop_count; s++)
		{
			struct ai_nav_hop const *hop = ai_nav_hop_get(s);

			ai_nav_guide_hop_next[s] = NONE;
			if (hop && hop->teleporter_index == NONE && ai_nav_hop_usable(s, now) && hop->exit_surface_index >= 0 &&
				hop->exit_surface_index < count && ai_nav_guide_walkable(hop->entrance_surface_index, count))
			{
				ai_nav_guide_hop_next[s] = ai_nav_guide_hop_first[hop->exit_surface_index];
				ai_nav_guide_hop_first[hop->exit_surface_index] = s;
			}
		}
	}
	for (s = 0; s < count; s++)
	{
		distance[s] = -1.0f;
		next[s] = NONE;
		ai_nav_guides[slot].via_hop[s] = NONE;
	}
	distance[goal_surface_index] = 0.0f;
	heap[heap_count++] = goal_surface_index;
	while (heap_count > 0)
	{
		long surface_index = heap[0], edge_index, guard = 0, i;
		struct collision_surface const *surface;
		real_point3d middle;

		/* (the nearest off the heap) */
		heap[0] = heap[--heap_count];
		for (i = 0;;)
		{
			long l = 2 * i + 1, r = l + 1, m = i;

			if (l < heap_count && distance[heap[l]] < distance[heap[m]])
				m = l;
			if (r < heap_count && distance[heap[r]] < distance[heap[m]])
				m = r;
			if (m == i)
				break;
			s = heap[i], heap[i] = heap[m], heap[m] = s;
			i = m;
		}
		if (surface_index < 0 || surface_index >= bsp->surfaces.count)
			continue;
		ai_nav_guide_middle(bsp, surface_index, &middle);
		surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);
		edge_index = surface->first_edge_index;
		do
		{
			struct collision_edge const *edge;
			boolean right;
			long across;

			if (edge_index < 0 || edge_index >= bsp->edges.count)
				break;
			edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
			right = edge->surface_indices[1] == surface_index;
			across = edge->surface_indices[!right];
			if (ai_nav_guide_walkable(across, count))
			{
				real_point3d other;

				ai_nav_guide_middle(bsp, across, &other);
				ai_nav_guide_push(slot, &heap_count, heap_size, across, surface_index, NONE,
					distance[surface_index] + ai_nav_paths_distance3d(&middle, &other));
			}
			edge_index = edge->edge_indices[right];
		} while (edge_index != surface->first_edge_index && ++guard < AI_NAV_SURFACE_CORNERS * 4);
		/* (the jumps that land on it: their take-off surfaces, by the walk to the take-off and the jump's cost) */
		for (i = ai_nav_guide_hop_first ? ai_nav_guide_hop_first[surface_index] : NONE; i != NONE; i = ai_nav_guide_hop_next[i])
		{
			struct ai_nav_hop const *hop = ai_nav_hop_get(i);
			real_point3d other;

			ai_nav_guide_middle(bsp, hop->entrance_surface_index, &other);
			ai_nav_guide_push(slot, &heap_count, heap_size, hop->entrance_surface_index, surface_index, i,
				distance[surface_index] + ai_nav_paths_distance3d(&middle, &hop->exit) + hop->cost +
				ai_nav_paths_distance3d(&hop->entrance, &other));
		}
	}
	return TRUE;
}

/* the walks to a goal's surface, measured (again when old); NONE: none of this level, or no memory */
static long ai_nav_guide_slot(long goal_surface_index, long now, struct collision_bsp const **bsp_out, long *count_out)
{
	struct collision_bsp const *bsp;
	long count, slot, oldest = 0, s;

	if (!ai_nav_added_surfaces() || !ai_nav_paths.walkable || ai_nav_paths.source != global_structure_bsp_get() ||
		ai_nav_paths.structure.collision_bsp.count <= 0)
	{
		return NONE;
	}
	bsp = TAG_BLOCK_GET_ELEMENT(&ai_nav_paths.structure.collision_bsp, 0, struct collision_bsp);
	count = MIN(ai_nav_paths.structure.pathfinding_surfaces.count, bsp->surfaces.count);
	*bsp_out = bsp;
	*count_out = count;
	if (!ai_nav_guide_walkable(goal_surface_index, count))
		return NONE;
	for (slot = 0; slot < AI_NAV_GUIDES; slot++)
	{
		if (ai_nav_guides[slot].distance && ai_nav_guides[slot].goal_surface_index == goal_surface_index &&
			ai_nav_guides[slot].surface_count == count && ai_nav_guides[slot].walkable == ai_nav_paths.walkable &&
			ai_nav_guides[slot].generation == ai_nav_guide_generation && now >= ai_nav_guides[slot].tick &&
			now - ai_nav_guides[slot].tick < TICKS_PER_SECOND * AI_NAV_GUIDE_SECONDS)
		{
			break;
		}
		if (ai_nav_guides[slot].used_tick < ai_nav_guides[oldest].used_tick)
			oldest = slot;
	}
	if (slot == AI_NAV_GUIDES)
	{
		slot = oldest;
		if (ai_nav_guides[slot].surface_count != count || !ai_nav_guides[slot].distance)
		{
			if (ai_nav_guides[slot].distance)
				free(ai_nav_guides[slot].distance);
			if (ai_nav_guides[slot].next)
				free(ai_nav_guides[slot].next);
			if (ai_nav_guides[slot].heap)
				free(ai_nav_guides[slot].heap);
			if (ai_nav_guides[slot].via_hop)
				free(ai_nav_guides[slot].via_hop);
			ai_nav_guides[slot].distance = (real *)malloc(sizeof(real) * (size_t)count);
			ai_nav_guides[slot].via_hop = (long *)malloc(sizeof(long) * (size_t)count);
			ai_nav_guides[slot].next = (long *)malloc(sizeof(long) * (size_t)count);
			ai_nav_guides[slot].heap = (long *)malloc(sizeof(long) * (size_t)count * 4);
			ai_nav_guides[slot].surface_count = count;
			if (!ai_nav_guides[slot].distance || !ai_nav_guides[slot].next || !ai_nav_guides[slot].heap || !ai_nav_guides[slot].via_hop)
			{
				if (ai_nav_guides[slot].distance)
					free(ai_nav_guides[slot].distance);
				if (ai_nav_guides[slot].next)
					free(ai_nav_guides[slot].next);
				if (ai_nav_guides[slot].heap)
					free(ai_nav_guides[slot].heap);
				if (ai_nav_guides[slot].via_hop)
					free(ai_nav_guides[slot].via_hop);
				csmemset(&ai_nav_guides[slot], 0, sizeof(ai_nav_guides[slot]));
				return NONE;
			}
		}
		ai_nav_guide_measure(slot, bsp, goal_surface_index, count, now);
		/* (debug: HALO_MPBOT_TRACE, each measure: the surfaces that reach the goal, and the jumps among them) */
		if (getenv("HALO_MPBOT_TRACE"))
		{
			long reached = 0, jumps = 0, linked = 0;

			for (s = 0; s < count; s++)
			{
				reached += ai_nav_guides[slot].distance[s] >= 0.0f;
				jumps += ai_nav_guides[slot].via_hop[s] != NONE;
				linked += ai_nav_guide_hop_first && ai_nav_guide_hop_first[s] != NONE;
			}
			platform_log("ai nav: way to s%ld measured: %ld surfaces reach it, %ld of them by a jump; %ld surfaces a jump lands on (%ld jumps)",
				goal_surface_index, reached, jumps, linked, ai_nav_hop_count());
		}
		ai_nav_guides[slot].goal_surface_index = goal_surface_index;
		ai_nav_guides[slot].walkable = ai_nav_paths.walkable;
		ai_nav_guides[slot].generation = ai_nav_guide_generation;
		ai_nav_guides[slot].tick = now;
	}
	ai_nav_guides[slot].used_tick = now;
	return slot;
}

/* the walk from a surface to a goal's over the searches' surfaces and the jumps (as ai_nav_guide measures it);
-1: not reached, or none of this level */
real ai_nav_guide_walk(long start_surface_index, long goal_surface_index, long now)
{
	struct collision_bsp const *bsp = NULL;
	long count = 0, slot = ai_nav_guide_slot(goal_surface_index, now, &bsp, &count);

	if (slot == NONE || !ai_nav_guide_walkable(start_surface_index, count))
		return -1.0f;
	return ai_nav_guides[slot].distance[start_surface_index];
}

/* whether opening a door a switch moves gives a way from one surface to another over the searches' surfaces and the
jumps (the door's surfaces taken as open; the copy itself is not changed: the searches read it meanwhile) */
boolean ai_nav_door_opens_way(long door, long start_surface_index, long goal_surface_index, long now)
{
	static byte *state;
	static long *queue, state_count;
	struct collision_bsp const *bsp;
	long count, head = 0, tail = 0, k, hop_count = MIN(ai_nav_hop_count(), (long)AI_NAV_MAXIMUM_HOPS);
	boolean found = FALSE;

	if (door < 0 || door >= AI_NAV_DOORS || !ai_nav_doors[door].shut || !ai_nav_added_surfaces() || !ai_nav_paths.walkable ||
		ai_nav_paths.source != global_structure_bsp_get() || ai_nav_paths.structure.collision_bsp.count <= 0)
	{
		return FALSE;
	}
	bsp = TAG_BLOCK_GET_ELEMENT(&ai_nav_paths.structure.collision_bsp, 0, struct collision_bsp);
	count = MIN(ai_nav_paths.structure.pathfinding_surfaces.count, bsp->surfaces.count);
	if (start_surface_index < 0 || start_surface_index >= count || goal_surface_index < 0 || goal_surface_index >= count)
		return FALSE;
	if (state_count != count)
	{
		if (state)
			free(state);
		if (queue)
			free(queue);
		state = (byte *)malloc((size_t)count);
		queue = (long *)malloc(sizeof(long) * (size_t)count);
		state_count = state && queue ? count : 0;
		if (!state_count)
			return FALSE;
	}
	/* (0 closed, 1 walkable, 2 met) */
	for (k = 0; k < count; k++)
		state[k] = TEST_FLAG(ai_nav_paths.walkable[k], AI_NAV_WALKABLE_FLAG_BIT) ? 1 : 0;
	for (k = 0; k < ai_nav_doors[door].count; k++)
		if (ai_nav_doors[door].surfaces[k] < count)
			state[ai_nav_doors[door].surfaces[k]] = 1;
	if (state[start_surface_index] != 1)
		return FALSE;
	state[start_surface_index] = 2;
	queue[tail++] = start_surface_index;
	while (head < tail && !found)
	{
		long surface_index = queue[head++], edge_index, guard = 0;
		struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);

		if (surface_index == goal_surface_index)
		{
			found = TRUE;
			break;
		}
		edge_index = surface->first_edge_index;
		do
		{
			struct collision_edge const *edge;
			boolean right;
			long across;

			if (edge_index < 0 || edge_index >= bsp->edges.count)
				break;
			edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
			right = edge->surface_indices[1] == surface_index;
			across = edge->surface_indices[!right];
			if (across >= 0 && across < count && state[across] == 1 && tail < count)
			{
				state[across] = 2;
				queue[tail++] = across;
			}
			edge_index = edge->edge_indices[right];
		} while (edge_index != surface->first_edge_index && ++guard < AI_NAV_SURFACE_CORNERS * 4);
		for (k = 0; k < hop_count; k++)
		{
			struct ai_nav_hop const *hop = ai_nav_hop_get(k);

			if (hop && hop->entrance_surface_index == surface_index && hop->teleporter_index == NONE && ai_nav_hop_usable(k, now) &&
				hop->exit_surface_index >= 0 && hop->exit_surface_index < count && state[hop->exit_surface_index] == 1 && tail < count)
			{
				state[hop->exit_surface_index] = 2;
				queue[tail++] = hop->exit_surface_index;
			}
		}
	}
	return found;
}

boolean ai_nav_guide(long start_surface_index, long goal_surface_index, real reach, long now, real_point3d *way_point,
	long *way_surface_index, long *way_hop_index)
{
	struct collision_bsp const *bsp = NULL;
	long count = 0, slot, s, steps;
	real walked = 0.0f;
	real_point3d at, middle;

	*way_hop_index = NONE;
	if (start_surface_index == goal_surface_index)
		return FALSE;
	slot = ai_nav_guide_slot(goal_surface_index, now, &bsp, &count);
	if (slot == NONE || !ai_nav_guide_walkable(start_surface_index, count))
		return FALSE;
	/* (not reached: the search to the goal itself) */
	if (ai_nav_guides[slot].distance[start_surface_index] < 0.0f)
		return FALSE;
	ai_nav_guide_middle(bsp, start_surface_index, &at);
	for (s = start_surface_index, steps = 0; s != NONE && s != goal_surface_index && walked < reach && steps < count; steps++)
	{
		long n = ai_nav_guides[slot].next[s];

		if (n == NONE)
			return FALSE;
		/* (a jump on the way: its take-off the way-point, and the jump) */
		if (ai_nav_guides[slot].via_hop[s] != NONE)
		{
			*way_point = ai_nav_hop_get(ai_nav_guides[slot].via_hop[s])->entrance;
			*way_surface_index = s;
			*way_hop_index = ai_nav_guides[slot].via_hop[s];
			return TRUE;
		}
		ai_nav_guide_middle(bsp, n, &middle);
		walked += ai_nav_paths_distance3d(&at, &middle);
		at = middle;
		s = n;
	}
	if (s == NONE || s == goal_surface_index)
		return FALSE;
	*way_point = at;
	*way_surface_index = s;
	return TRUE;
}
#endif

#endif
