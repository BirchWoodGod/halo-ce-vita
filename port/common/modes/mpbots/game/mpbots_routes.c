/*
MPBOTS_ROUTES.C

(port) The multiplayer bots' routes (mpbots.c's bots): the setting mpbots.routes
and the map's lanes it spreads the attackers over.

- Direct (the default, the bots as they were: everyone the shortest way,
  down the middle of Blood Gulch into one war zone): nothing here changes a
  bot's way.
- Lanes: the attackers of each team (mpbots_roles.c's attackers and roamers,
  by their order in the team, two to a squad: mpbots_squads.c) take the first
  side lane, the second and the direct route in turn, a squad a lane; Mixed:
  the first squad the first side lane, then the direct, the second side lane,
  the direct - the second team's turn one on (its first squad down the
  middle: the two teams' first squads did not take a flag meeting head on in
  the one side lane). Without squads (HALO_MPBOT_SQUADS=0, a game without
  teams) each bot by its own rank: Lanes the direct, the first, the second;
  Mixed every third a side lane. A bot on a side lane goes on foot to a goal a long way off (25
  units) by the lane's waypoints: its path searches (the engine's, as ever)
  go to the next waypoint between it and its goal instead of the goal, and
  on from there as it comes to it. A waypoint it finds no way to, or does not
  come to in 40 seconds, and the lane is given up for that life: direct
  again. Fights, items, powerups and vehicles come first as before (a bot
  driving searches directly: driving routes stay direct).

The lanes, once a map (as the bots' first ticks of a game run, a bounded
step a tick: mpbots_tactics_update): the map's walkable graph - a node each
walkable surface of the structure (the AI's own, which the bots' searches
walk), joined across the edges they share with other walkable surfaces, but
those under a machine or a door (Sidewinder's blast door between the bases,
scenery that never opens) - and its two bases (the CTF flag stands, which
every stock map places in every gametype; else, or when there is no way
between them, the teams' starting locations - Prisoner's stands are on its
upper floor, which no walkable surface reaches - else the two starting
locations furthest apart). A search from the first base (Dijkstra's, the
surfaces' middles apart) finds the direct route to the second base; then a
search for each side lane the same, but each surface the dearer the nearer
it is to the direct route (up to seven times, within a fifth of its length)
and four times on the other side of it: the way round the side. A lane that
keeps near the direct route (8% of its length at most, 5 units) or is long
(2.2 times the direct route) is none, and so is a second lane by the first's
waypoints (10 units). A lane's waypoints are its surfaces a third and two
thirds of the way, those well off the direct route. debug.txt has the graph,
the direct route's points and each lane.

(debug) HALO_MPBOT_ROUTES_DUMP=<file> (a path the game's files take: in the
data folder) writes the graph's surfaces, the direct route and each lane's
surfaces, a line each, for a picture of them.
*/

#include "halo_port_features.h"

#if HALO_MPBOTS

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "devices/devices.h"
#include "devices/device_definitions.h"

#include "mpbots.h"
#include "mpbots_tactics.h"
#include "ai_nav.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

boolean halo3_mode_active(void);

/* ---------- constants */

/* a pathfinding surface's flag: walkable (path.c's) */
#define MPBOTS_ROUTES_WALKABLE_BIT 6
/* (a Halo 3 level's added surface: halo2/h3_level_nav.inc) */
#define MPBOTS_ROUTES_ADDED_BIT 5
/* the most walkable surfaces a map's graph takes (Blood Gulch has 2807);
more, and the map has no lanes nor vantage points */
#define MPBOTS_GRAPH_MAXIMUM_NODES 32768
/* the corners of a surface looked at (its ring of edges) */
#define MPBOTS_ROUTES_CORNERS 16
/* the work of a tick while the lanes are made: surfaces looked at, the
searches' surfaces taken, the nodes placed across the direct route */
#define MPBOTS_ROUTES_SURFACES_A_TICK 300
#define MPBOTS_ROUTES_POPS_A_TICK 80
#define MPBOTS_ROUTES_NODES_A_TICK 200
/* the machines (doors, lifts) whose ground the graph leaves out */
#define MPBOTS_ROUTES_MACHINES 32
/* a goal nearer than this is gone to directly */
#define MPBOTS_LANE_LEAST_DISTANCE 25.0f
/* how near a waypoint a bot has come to it, and how long it has to */
#define MPBOTS_LANE_WAYPOINT_REACHED 3.0f
#define MPBOTS_LANE_WAYPOINT_SECONDS 40

enum
{
	_routes_phase_idle = 0,
	_routes_phase_machines,
	_routes_phase_nodes,
	_routes_phase_links,
	_routes_phase_bases,
	_routes_phase_direct,
	_routes_phase_place,
	_routes_phase_lanes,
	_routes_phase_done,
	_routes_phase_none,
};

/* ---------- structures */

struct mpbots_lane_waypoint
{
	real_point3d point;
	long surface_index;
	/* how far along the direct route (0 to 1) */
	real along;
};

struct mpbots_lane
{
	boolean valid;
	long waypoint_count;
	struct mpbots_lane_waypoint waypoints[MPBOTS_LANE_WAYPOINTS];
	real length;
	real offset;
};

/* ---------- globals */

struct mpbots_graph mpbots_graph;
struct mpbots_routes_map mpbots_routes_map;

static struct
{
	short phase;
	short mode;
	struct structure_bsp const *structure;
	long surface_count;
	long *node_of_surface;
	long cursor;
	long link_capacity;
	long link_write;
	/* the search (Dijkstra's, an indexed binary heap): its costs, the way
	back, the heap and each node's place in it (NONE: not in it, -2: done) */
	real *cost;
	long *previous;
	long *heap;
	long *heap_position;
	long heap_count;
	long origin;
	long target;
	/* the bases' nodes, and which bases they are (mpbots_routes_find_bases'
	sets: the stands, the teams' starting locations, the two furthest apart) */
	long base_nodes[2];
	long base_set;
	/* the nodes' costs from the first base made (what is reached: the
	vantage points' spots, lanes or none) */
	boolean costs_made;
	/* the machines' spheres, whose ground the graph leaves out */
	long machine_count;
	real_point3d machine_centers[MPBOTS_ROUTES_MACHINES];
	real machine_radii[MPBOTS_ROUTES_MACHINES];
	long machine_surfaces;
	/* the side lane being searched (0 or 1), its side (-1 or 1) */
	long lane_index;
	real lane_side;
	real penalty_radius;
	/* the direct route's polyline (mpbots_routes_map.route_points): its parts'
	lengths, and the length to each point */
	real segment_lengths[MPBOTS_ROUTE_POINTS];
	real point_lengths[MPBOTS_ROUTE_POINTS];
	struct mpbots_lane lanes[MPBOTS_SIDE_LANES];
	/* (Halo 3 levels) the graph's walkable surfaces are the map's navigation's
	copy (ai_nav.c), and the tick its wait for that began */
	boolean nav_copy;
	long nav_wait_tick;
} mpbots_routes;

/* ---------- the setting */

static short mpbots_routes_setting(void)
{
	char const *value = config_string("mpbots.routes");

	if (value && !strcmp(value, "lanes"))
		return _mpbots_routes_lanes;
	if (value && !strcmp(value, "mixed"))
		return _mpbots_routes_mixed;
	return _mpbots_routes_direct;
}

/* the setting, read once a second (the settings change it at any time) */
short mpbots_routes_mode(void)
{
	return mpbots_routes.mode;
}

void mpbots_routes_read_setting(void)
{
	mpbots_routes.mode = mpbots_routes_setting();
}

/* ---------- small helpers */

static real mpbots_routes_distance2d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y;

	return (real)sqrt(dx * dx + dy * dy);
}

static real mpbots_routes_distance3d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;

	return (real)sqrt(dx * dx + dy * dy + dz * dz);
}

long mpbots_routes_ground(real_point3d const *point, real_point3d *ground)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -6.0f };

	start.z += 0.4f;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&start, &down, NONE, &collision) && collision.type == _collision_result_structure)
	{
		/* (a Halo 3 level: an added surface there, or over it - its objects' floors, ai_nav.h) */
		long added = ai_nav_added_surface(&start, start.z - collision.point.z + 0.05f, &collision.point);

		if (ground)
			*ground = collision.point;
		return added != NONE ? added : collision.surface_index;
	}
	return ai_nav_added_surface(&start, 6.0f, ground);
}

/* the structure's collision bsp, NULL for none */
static struct collision_bsp const *mpbots_routes_bsp(void)
{
	struct structure_bsp const *structure = mpbots_routes.structure;

	if (!structure || structure->collision_bsp.count <= 0)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp);
}

/* whether a surface is walkable (the structure's pathfinding flags; on a
Halo 3 level the navigation's copy, which the bots' searches walk) */
static boolean mpbots_routes_walkable(long surface_index)
{
	byte const *flags = (byte const *)xbox_pointer(mpbots_routes.structure->pathfinding_surfaces.address);

	if (surface_index < 0 || surface_index >= mpbots_routes.surface_count)
		return FALSE;
	if (mpbots_routes.nav_copy)
		return ai_nav_walkable(surface_index, FALSE);
	if (!TEST_FLAG(flags[surface_index], MPBOTS_ROUTES_WALKABLE_BIT))
		return FALSE;
	/* (a Halo 3 level with added surfaces, before the navigation's copy is there: those alone, as in the
	copy - the level's own walkable ones are the engine's actors') */
	return TEST_FLAG(flags[surface_index], MPBOTS_ROUTES_ADDED_BIT) || !ai_nav_added_surfaces();
}

/* the surface's corners (at most MPBOTS_ROUTES_CORNERS) from its ring of edges,
and the surface across each edge (NONE for none); 0 for one not the bsp's */
static long mpbots_routes_corners(struct collision_bsp const *bsp, long surface_index, real_point3d *corners,
	long *neighbours)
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
	} while (edge_index != surface->first_edge_index && count < MPBOTS_ROUTES_CORNERS);
	return count;
}

/* ---------- the walkable graph */

static void mpbots_routes_free(void)
{
	/* (the game's free, debug_memory.c's, takes no NULL) */
	if (mpbots_routes.node_of_surface)
		free(mpbots_routes.node_of_surface);
	if (mpbots_graph.nodes)
		free(mpbots_graph.nodes);
	if (mpbots_graph.link_first)
		free(mpbots_graph.link_first);
	if (mpbots_graph.links)
		free(mpbots_graph.links);
	if (mpbots_routes.cost)
		free(mpbots_routes.cost);
	if (mpbots_routes.previous)
		free(mpbots_routes.previous);
	if (mpbots_routes.heap)
		free(mpbots_routes.heap);
	if (mpbots_routes.heap_position)
		free(mpbots_routes.heap_position);
	mpbots_routes.node_of_surface = NULL;
	mpbots_graph.nodes = NULL;
	mpbots_graph.link_first = NULL;
	mpbots_graph.links = NULL;
	mpbots_routes.cost = NULL;
	mpbots_routes.previous = NULL;
	mpbots_routes.heap = NULL;
	mpbots_routes.heap_position = NULL;
	mpbots_graph.node_count = 0;
	mpbots_graph.link_count = 0;
	mpbots_routes.link_capacity = 0;
}

/* the graph's memory let go (its answers, the lanes and the direct route,
kept) */
void mpbots_routes_release_graph(void)
{
	mpbots_routes_free();
}

void mpbots_routes_reset(void)
{
	mpbots_routes_free();
	csmemset(&mpbots_routes_map, 0, sizeof(mpbots_routes_map));
	csmemset(mpbots_routes.lanes, 0, sizeof(mpbots_routes.lanes));
	mpbots_routes.phase = _routes_phase_idle;
	mpbots_routes.costs_made = FALSE;
	mpbots_routes.structure = NULL;
	mpbots_routes.cursor = 0;
	mpbots_routes.nav_copy = FALSE;
	mpbots_routes.nav_wait_tick = NONE;
}

/* the graph begun: the walkable surfaces counted, the memory for them; FALSE
for a map without (or with too many) */
static boolean mpbots_routes_begin(void)
{
	struct structure_bsp const *structure = global_structure_bsp_get();
	struct collision_bsp const *bsp;
	long index, count = 0;

	if (!structure || structure->collision_bsp.count <= 0 || structure->pathfinding_surfaces.count <= 0)
	{
		platform_log("mpbots: routes: the level has no walkable surfaces: no lanes, no vantage points");
		return FALSE;
	}
	mpbots_routes.structure = structure;
	bsp = mpbots_routes_bsp();
	mpbots_routes.surface_count = MIN((long)bsp->surfaces.count, (long)structure->pathfinding_surfaces.count);
	mpbots_routes.nav_copy = halo3_mode_active() && ai_nav_map_ready() && ai_nav_structure(FALSE);
	for (index = 0; index < mpbots_routes.surface_count; index++)
	{
		if (mpbots_routes_walkable(index))
			count++;
	}
	if (count < 8 || count > MPBOTS_GRAPH_MAXIMUM_NODES)
	{
		platform_log("mpbots: routes: %ld walkable surfaces: no lanes, no vantage points", count);
		return FALSE;
	}
	mpbots_routes.node_of_surface = (long *)malloc(sizeof(long) * (size_t)mpbots_routes.surface_count);
	mpbots_graph.nodes = (struct mpbots_graph_node *)malloc(sizeof(struct mpbots_graph_node) * (size_t)count);
	mpbots_graph.link_first = (long *)malloc(sizeof(long) * (size_t)(count + 1));
	mpbots_routes.link_capacity = count * 6;
	mpbots_graph.links = (long *)malloc(sizeof(long) * (size_t)mpbots_routes.link_capacity);
	mpbots_routes.cost = (real *)malloc(sizeof(real) * (size_t)count);
	mpbots_routes.previous = (long *)malloc(sizeof(long) * (size_t)count);
	mpbots_routes.heap = (long *)malloc(sizeof(long) * (size_t)count);
	mpbots_routes.heap_position = (long *)malloc(sizeof(long) * (size_t)count);
	if (!mpbots_routes.node_of_surface || !mpbots_graph.nodes || !mpbots_graph.link_first || !mpbots_graph.links ||
		!mpbots_routes.cost || !mpbots_routes.previous || !mpbots_routes.heap || !mpbots_routes.heap_position)
	{
		platform_log("mpbots: routes: no memory for %ld walkable surfaces", count);
		mpbots_routes_free();
		return FALSE;
	}
	for (index = 0; index < mpbots_routes.surface_count; index++)
		mpbots_routes.node_of_surface[index] = NONE;
	mpbots_routes.base_set = 0;
	mpbots_routes.machine_surfaces = 0;
	mpbots_graph.node_count = 0;
	mpbots_graph.link_count = 0;
	mpbots_routes.cursor = 0;
	return TRUE;
}

/* the machines, and the scenery that is a door, whose ground the graph
leaves out: the way under Sidewinder's blast door between the bases, scenery
that never opens and that mpbots.c's searches learn to be in the way, would be
the direct route */
static void mpbots_routes_find_machines(void)
{
	struct object_iterator iterator;

	mpbots_routes.machine_count = 0;
	object_iterator_new(&iterator, _object_mask_machine | _object_mask_scenery, 0);
	while (object_iterator_next(&iterator) && mpbots_routes.machine_count < MPBOTS_ROUTES_MACHINES)
	{
		struct object_datum *object = object_get(iterator.index);
		char const *name = tag_get_name(object->definition_index);

		if (!object_try_and_get_and_verify_type(iterator.index, _object_mask_machine) && (!name || !strstr(name, "door")))
			continue;
		/* (a Halo 3 level: its instanced geometry past the scenery palette's
		room is made as machines that never move - Rat's Nest's walls and
		catwalks, a hundred kinds -, so a machine is one in the way as the
		navigation takes them, ai_nav.c: a pathfinding obstacle, not a lift) */
		if (halo3_mode_active())
		{
			struct machine_definition const *definition;

			if (!object_try_and_get_and_verify_type(iterator.index, _object_mask_machine))
				continue;
			definition = machine_definition_get(object->definition_index);
			if (!TEST_FLAG(definition->machine.flags, _machine_is_pathfinding_obstacle_bit) ||
				TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit))
			{
				continue;
			}
		}
		HALO2(if (__extension__ ({ extern boolean h2_bots_machine_open(long object_index); h2_bots_machine_open(iterator.index); /* port: a Halo 2 level's machine as the searches take it - Beaver Creek's two-way teleporters, two units behind the flag stands, left the floor under each flag out (h2_bots.c) */ })) continue;) mpbots_routes.machine_centers[mpbots_routes.machine_count] = object->object.bounding_sphere_center;
		mpbots_routes.machine_radii[mpbots_routes.machine_count] = object->object.bounding_sphere_radius;
		mpbots_routes.machine_count++;
	}
}

/* the nodes: a step of the walkable surfaces' middles, areas and slopes; TRUE
when all are made */
static boolean mpbots_routes_nodes_step(void)
{
	struct collision_bsp const *bsp = mpbots_routes_bsp();
	long last = MIN(mpbots_routes.cursor + MPBOTS_ROUTES_SURFACES_A_TICK, mpbots_routes.surface_count);

	for (; mpbots_routes.cursor < last; mpbots_routes.cursor++)
	{
		long surface_index = mpbots_routes.cursor;
		real_point3d corners[MPBOTS_ROUTES_CORNERS];
		long neighbours[MPBOTS_ROUTES_CORNERS];
		struct mpbots_graph_node *node;
		real_vector3d normal = { 0.0f, 0.0f, 0.0f };
		long count, corner;
		real reach;

		if (!mpbots_routes_walkable(surface_index))
			continue;
		count = mpbots_routes_corners(bsp, surface_index, corners, neighbours);
		if (count < 3)
			continue;
		node = &mpbots_graph.nodes[mpbots_graph.node_count];
		node->middle.x = node->middle.y = node->middle.z = 0.0f;
		for (corner = 0; corner < count; corner++)
		{
			node->middle.x += corners[corner].x / (real)count;
			node->middle.y += corners[corner].y / (real)count;
			node->middle.z += corners[corner].z / (real)count;
		}
		/* (the area and the normal: the fan of triangles from the first corner) */
		for (corner = 1; corner + 1 < count; corner++)
		{
			real_vector3d a, b, c;

			vector_from_points3d(&corners[0], &corners[corner], &a);
			vector_from_points3d(&corners[0], &corners[corner + 1], &b);
			cross_product3d(&a, &b, &c);
			normal.i += c.i;
			normal.j += c.j;
			normal.k += c.k;
		}
		/* (not under a machine: the surface reaching into its sphere) */
		reach = 0.0f;
		for (corner = 0; corner < count; corner++)
			reach = MAX(reach, mpbots_routes_distance2d(&node->middle, &corners[corner]));
		for (corner = 0; corner < mpbots_routes.machine_count; corner++)
		{
			real_point3d const *center = &mpbots_routes.machine_centers[corner];
			real radius = mpbots_routes.machine_radii[corner];

			if (mpbots_routes_distance2d(&node->middle, center) < radius * 0.8f + reach &&
				node->middle.z > center->z - radius - 1.0f && node->middle.z < center->z + radius)
			{
				break;
			}
		}
		if (corner < mpbots_routes.machine_count)
		{
			mpbots_routes.machine_surfaces++;
			continue;
		}
		node->area = 0.5f * (real)sqrt(normal.i * normal.i + normal.j * normal.j + normal.k * normal.k);
		node->normal_k = node->area > 0.0f ? (real)fabs(normal.k) * 0.5f / node->area : 0.0f;
		node->surface_index = surface_index;
		node->cost = REAL_MAX;
		node->route_distance = 0.0f;
		node->route_side = 0.0f;
		node->route_along = 0.0f;
		/* (its walkable neighbours' surfaces, made nodes' indices once all
		are made: mpbots_routes_links_step) */
		mpbots_graph.link_first[mpbots_graph.node_count] = mpbots_graph.link_count;
		for (corner = 0; corner < count; corner++)
		{
			if (!mpbots_routes_walkable(neighbours[corner]))
				continue;
			if (mpbots_graph.link_count >= mpbots_routes.link_capacity)
			{
				long capacity = mpbots_routes.link_capacity * 2;
				long *links = (long *)realloc(mpbots_graph.links, sizeof(long) * (size_t)capacity);

				if (!links)
					break;
				mpbots_graph.links = links;
				mpbots_routes.link_capacity = capacity;
			}
			mpbots_graph.links[mpbots_graph.link_count++] = neighbours[corner];
		}
		mpbots_routes.node_of_surface[surface_index] = mpbots_graph.node_count;
		mpbots_graph.node_count++;
	}
	if (mpbots_routes.cursor < mpbots_routes.surface_count)
		return FALSE;
	mpbots_graph.link_first[mpbots_graph.node_count] = mpbots_graph.link_count;
	return TRUE;
}

/* the links: a step of the nodes' neighbours' surfaces made nodes' indices
(those left out dropped, the links packed down in place); TRUE when all are */
static boolean mpbots_routes_links_step(void)
{
	long last = MIN(mpbots_routes.cursor + MPBOTS_ROUTES_SURFACES_A_TICK * 4, mpbots_graph.node_count);

	for (; mpbots_routes.cursor < last; mpbots_routes.cursor++)
	{
		long node_index = mpbots_routes.cursor;
		long first = mpbots_graph.link_first[node_index], end = mpbots_graph.link_first[node_index + 1], link;

		mpbots_graph.link_first[node_index] = mpbots_routes.link_write;
		for (link = first; link < end; link++)
		{
			long other = mpbots_routes.node_of_surface[mpbots_graph.links[link]];

			if (other != NONE)
				mpbots_graph.links[mpbots_routes.link_write++] = other;
		}
	}
	if (mpbots_routes.cursor < mpbots_graph.node_count)
		return FALSE;
	mpbots_graph.link_first[mpbots_graph.node_count] = mpbots_routes.link_write;
	mpbots_graph.link_count = mpbots_routes.link_write;
	return TRUE;
}

/* the node of the walkable surface under a point, else the nearest node's */
static long mpbots_routes_node_at(real_point3d const *point)
{
	long surface_index = mpbots_routes_ground(point, NULL);
	long index, best = NONE;
	real best_distance = REAL_MAX;

	if (surface_index >= 0 && surface_index < mpbots_routes.surface_count &&
		mpbots_routes.node_of_surface[surface_index] != NONE)
	{
		return mpbots_routes.node_of_surface[surface_index];
	}
	for (index = 0; index < mpbots_graph.node_count; index++)
	{
		real distance = mpbots_routes_distance3d(&mpbots_graph.nodes[index].middle, point);

		if (distance < best_distance)
		{
			best_distance = distance;
			best = index;
		}
	}
	return best;
}

/* the map's two bases: the CTF flag stands (every stock map has them, in
every gametype), else (set 1, or no way between those: Prisoner's on its
upper floor) the teams' starting locations' middles, else (set 2) the two
starting locations furthest apart; FALSE without */
static boolean mpbots_routes_find_bases(long set, real_point3d *bases)
{
	struct scenario *scenario = global_scenario_get();
	boolean found[2] = { FALSE, FALSE };
	real_point3d sums[2];
	long counts[2] = { 0, 0 };
	long index, other;
	real best = 0.0f;

	if (!scenario)
		return FALSE;
	for (index = 0; index < scenario->netgame_flags.count; index++)
	{
		struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

		if (flag->type == _netgame_flag_ctf_flag && (flag->team_index == 0 || flag->team_index == 1) &&
			!found[flag->team_index])
		{
			bases[flag->team_index] = flag->position;
			found[flag->team_index] = TRUE;
		}
	}
	if (found[0] && found[1] && set <= 0)
		return TRUE;
	csmemset(sums, 0, sizeof(sums));
	for (index = 0; index < scenario->players.count; index++)
	{
		struct player_starting_location *location =
			TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);

		if (location->team_index == 0 || location->team_index == 1)
		{
			sums[location->team_index].x += location->position.x;
			sums[location->team_index].y += location->position.y;
			sums[location->team_index].z += location->position.z;
			counts[location->team_index]++;
		}
	}
	if (counts[0] > 0 && counts[1] > 0)
	{
		for (index = 0; index < 2; index++)
		{
			bases[index].x = sums[index].x / (real)counts[index];
			bases[index].y = sums[index].y / (real)counts[index];
			bases[index].z = sums[index].z / (real)counts[index];
		}
		if (mpbots_routes_distance2d(&bases[0], &bases[1]) > 10.0f && set <= 1)
			return TRUE;
	}
	for (index = 0; index < scenario->players.count; index++)
	{
		struct player_starting_location *a = TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);

		for (other = index + 1; other < scenario->players.count; other++)
		{
			struct player_starting_location *b = TAG_BLOCK_GET_ELEMENT(&scenario->players, other, struct player_starting_location);
			real distance = mpbots_routes_distance2d(&a->position, &b->position);

			if (distance > best)
			{
				best = distance;
				bases[0] = a->position;
				bases[1] = b->position;
			}
		}
	}
	return best > 10.0f;
}

/* ---------- the searches (Dijkstra's, a step of surfaces a tick) */

/* what entering a node costs a lane's search: the nearer the direct route
the dearer, and the other side of it dearer still; neither near the bases
(the first and last sixth of the way, full from a third on), which every
way leaves and comes to */
static real mpbots_routes_weight(long node_index)
{
	struct mpbots_graph_node const *node = &mpbots_graph.nodes[node_index];
	real weight = 1.0f, middle;

	if (mpbots_routes.lane_side == 0.0f)
		return 1.0f;
	middle = MIN(node->route_along, 1.0f - node->route_along);
	middle = PIN((middle - 0.15f) / 0.15f, 0.0f, 1.0f);
	if (middle <= 0.0f)
		return 1.0f;
	if (node->route_distance < mpbots_routes.penalty_radius)
		weight += 4.0f * middle * (1.0f - node->route_distance / mpbots_routes.penalty_radius);
	if (node->route_side * mpbots_routes.lane_side < 0.0f && node->route_distance > 2.0f)
		weight += 10.0f * middle;
	return weight;
}

static boolean mpbots_routes_heap_less(long a, long b)
{
	return mpbots_routes.cost[mpbots_routes.heap[a]] < mpbots_routes.cost[mpbots_routes.heap[b]];
}

static void mpbots_routes_heap_swap(long a, long b)
{
	long node = mpbots_routes.heap[a];

	mpbots_routes.heap[a] = mpbots_routes.heap[b];
	mpbots_routes.heap[b] = node;
	mpbots_routes.heap_position[mpbots_routes.heap[a]] = a;
	mpbots_routes.heap_position[mpbots_routes.heap[b]] = b;
}

static void mpbots_routes_heap_up(long position)
{
	while (position > 0 && mpbots_routes_heap_less(position, (position - 1) / 2))
	{
		mpbots_routes_heap_swap(position, (position - 1) / 2);
		position = (position - 1) / 2;
	}
}

static void mpbots_routes_heap_down(long position)
{
	for (;;)
	{
		long child = position * 2 + 1, best = position;

		if (child < mpbots_routes.heap_count && mpbots_routes_heap_less(child, best))
			best = child;
		if (child + 1 < mpbots_routes.heap_count && mpbots_routes_heap_less(child + 1, best))
			best = child + 1;
		if (best == position)
			return;
		mpbots_routes_heap_swap(position, best);
		position = best;
	}
}

static void mpbots_routes_search_start(long origin, long target, real lane_side)
{
	long index;

	for (index = 0; index < mpbots_graph.node_count; index++)
	{
		mpbots_routes.cost[index] = REAL_MAX;
		mpbots_routes.previous[index] = NONE;
		mpbots_routes.heap_position[index] = NONE;
	}
	mpbots_routes.origin = origin;
	mpbots_routes.target = target;
	mpbots_routes.lane_side = lane_side;
	mpbots_routes.cost[origin] = 0.0f;
	mpbots_routes.heap[0] = origin;
	mpbots_routes.heap_position[origin] = 0;
	mpbots_routes.heap_count = 1;
}

/* a step of the search; TRUE when done (every node reached taken, or the
target, when there is one) */
static boolean mpbots_routes_search_step(void)
{
	long pops;

	for (pops = 0; pops < MPBOTS_ROUTES_POPS_A_TICK && mpbots_routes.heap_count > 0; pops++)
	{
		long node_index = mpbots_routes.heap[0];
		real node_weight = mpbots_routes_weight(node_index);
		long link;

		mpbots_routes.heap_count--;
		if (mpbots_routes.heap_count > 0)
		{
			mpbots_routes.heap[0] = mpbots_routes.heap[mpbots_routes.heap_count];
			mpbots_routes.heap_position[mpbots_routes.heap[0]] = 0;
			mpbots_routes_heap_down(0);
		}
		mpbots_routes.heap_position[node_index] = -2;
		if (node_index == mpbots_routes.target)
			return TRUE;
		for (link = mpbots_graph.link_first[node_index]; link < mpbots_graph.link_first[node_index + 1]; link++)
		{
			long other = mpbots_graph.links[link];
			real cost;

			if (mpbots_routes.heap_position[other] == -2)
				continue;
			cost = mpbots_routes.cost[node_index] + mpbots_routes_distance3d(&mpbots_graph.nodes[node_index].middle,
				&mpbots_graph.nodes[other].middle) * 0.5f * (node_weight + mpbots_routes_weight(other));
			if (cost >= mpbots_routes.cost[other])
				continue;
			mpbots_routes.cost[other] = cost;
			mpbots_routes.previous[other] = node_index;
			if (mpbots_routes.heap_position[other] == NONE)
			{
				mpbots_routes.heap[mpbots_routes.heap_count] = other;
				mpbots_routes.heap_position[other] = mpbots_routes.heap_count;
				mpbots_routes.heap_count++;
			}
			mpbots_routes_heap_up(mpbots_routes.heap_position[other]);
		}
	}
	return mpbots_routes.heap_count <= 0;
}

/* ---------- the direct route */

void mpbots_routes_place_on_route(real_point3d const *point, real *along, real *offset)
{
	long index, best = 0;
	real best_distance = REAL_MAX, best_u = 0.0f, best_side = 1.0f;

	*along = 0.0f;
	*offset = 0.0f;
	if (mpbots_routes_map.route_point_count < 2 || mpbots_routes_map.route_length <= 0.0f)
		return;
	for (index = 0; index + 1 < mpbots_routes_map.route_point_count; index++)
	{
		real_point3d const *a = &mpbots_routes_map.route_points[index], *b = &mpbots_routes_map.route_points[index + 1];
		real dx = b->x - a->x, dy = b->y - a->y, px = point->x - a->x, py = point->y - a->y;
		real length2 = dx * dx + dy * dy;
		real u = length2 > 0.0001f ? (px * dx + py * dy) / length2 : 0.0f;
		real cx, cy, distance;

		u = PIN(u, 0.0f, 1.0f);
		cx = a->x + dx * u - point->x;
		cy = a->y + dy * u - point->y;
		distance = (real)sqrt(cx * cx + cy * cy);
		if (distance < best_distance)
		{
			best_distance = distance;
			best = index;
			best_u = u;
			best_side = dx * py - dy * px >= 0.0f ? 1.0f : -1.0f;
		}
	}
	*along = (mpbots_routes.point_lengths[best] + mpbots_routes.segment_lengths[best] * best_u) / mpbots_routes_map.route_length;
	*offset = best_distance * best_side;
}

/* the direct route from the search's way back from the second base: its
points every sixteenth of its length (2D), FALSE when the second base was
not reached */
static boolean mpbots_routes_make_direct(void)
{
	long node_index, count = 0, point;
	real total = 0.0f, walked = 0.0f;
	long *route;

	if (mpbots_routes.cost[mpbots_routes.target] >= REAL_MAX)
		return FALSE;
	for (node_index = mpbots_routes.target; node_index != NONE; node_index = mpbots_routes.previous[node_index])
		count++;
	route = (long *)malloc(sizeof(long) * (size_t)count);
	if (!route)
		return FALSE;
	point = count;
	for (node_index = mpbots_routes.target; node_index != NONE; node_index = mpbots_routes.previous[node_index])
		route[--point] = node_index;
	for (point = 0; point + 1 < count; point++)
		total += mpbots_routes_distance2d(&mpbots_graph.nodes[route[point]].middle, &mpbots_graph.nodes[route[point + 1]].middle);
	if (total < 1.0f || count < 2)
	{
		free(route);
		return FALSE;
	}
	mpbots_routes_map.route_points[0] = mpbots_graph.nodes[route[0]].middle;
	mpbots_routes_map.route_point_count = 1;
	for (point = 0; point + 1 < count && mpbots_routes_map.route_point_count < MPBOTS_ROUTE_POINTS; point++)
	{
		real_point3d const *a = &mpbots_graph.nodes[route[point]].middle, *b = &mpbots_graph.nodes[route[point + 1]].middle;
		real step = mpbots_routes_distance2d(a, b);

		while (step > 0.0f && mpbots_routes_map.route_point_count < MPBOTS_ROUTE_POINTS - 1 &&
			walked + step >= total * (real)mpbots_routes_map.route_point_count / (real)(MPBOTS_ROUTE_POINTS - 1))
		{
			real u = (total * (real)mpbots_routes_map.route_point_count / (real)(MPBOTS_ROUTE_POINTS - 1) - walked) / step;
			real_point3d *p = &mpbots_routes_map.route_points[mpbots_routes_map.route_point_count++];

			p->x = a->x + (b->x - a->x) * u;
			p->y = a->y + (b->y - a->y) * u;
			p->z = a->z + (b->z - a->z) * u;
		}
		walked += step;
	}
	mpbots_routes_map.route_points[mpbots_routes_map.route_point_count++] = mpbots_graph.nodes[route[count - 1]].middle;
	free(route);
	mpbots_routes_map.route_length = 0.0f;
	for (point = 0; point < mpbots_routes_map.route_point_count; point++)
	{
		mpbots_routes.point_lengths[point] = mpbots_routes_map.route_length;
		mpbots_routes.segment_lengths[point] = point + 1 < mpbots_routes_map.route_point_count ?
			mpbots_routes_distance2d(&mpbots_routes_map.route_points[point], &mpbots_routes_map.route_points[point + 1]) : 0.0f;
		mpbots_routes_map.route_length += mpbots_routes.segment_lengths[point];
	}
	return mpbots_routes_map.route_length > 1.0f;
}

/* a step of the nodes placed across the direct route; TRUE when done */
static boolean mpbots_routes_place_step(void)
{
	long last = MIN(mpbots_routes.cursor + MPBOTS_ROUTES_NODES_A_TICK, mpbots_graph.node_count);

	for (; mpbots_routes.cursor < last; mpbots_routes.cursor++)
	{
		struct mpbots_graph_node *node = &mpbots_graph.nodes[mpbots_routes.cursor];
		real offset;

		mpbots_routes_place_on_route(&node->middle, &node->route_along, &offset);
		node->route_distance = (real)fabs(offset);
		node->route_side = offset >= 0.0f ? 1.0f : -1.0f;
	}
	return mpbots_routes.cursor >= mpbots_graph.node_count;
}

/* (debug) HALO_MPBOT_ROUTES_DUMP=<file>: the walkable graph's nodes (where,
how far off the direct route, reached) and each lane's surfaces, for a
picture of them */
static void mpbots_routes_dump(char const *what, long const *route, long count)
{
	char const *name = getenv("HALO_MPBOT_ROUTES_DUMP");
	FILE *file;
	long index;

	if (!name || !name[0] || !(file = fopen(name, route ? "a" : "w")))
		return;
	if (!route)
	{
		for (index = 0; index < mpbots_graph.node_count; index++)
		{
			struct mpbots_graph_node const *node = &mpbots_graph.nodes[index];

			fprintf(file, "node %.2f %.2f %.2f %.2f %.0f %d\n", node->middle.x, node->middle.y, node->middle.z,
				node->route_distance, node->route_side, node->cost < REAL_MAX);
		}
		for (index = 0; index < mpbots_routes_map.route_point_count; index++)
			fprintf(file, "route %.2f %.2f %.2f\n", mpbots_routes_map.route_points[index].x, mpbots_routes_map.route_points[index].y,
				mpbots_routes_map.route_points[index].z);
	}
	for (index = 0; route && index < count; index++)
	{
		struct mpbots_graph_node const *node = &mpbots_graph.nodes[route[index]];

		fprintf(file, "%s %.2f %.2f %.2f\n", what, node->middle.x, node->middle.y, node->middle.z);
	}
	fclose(file);
}

/* ---------- the side lanes */

/* the lane's search done: its way back made the lane, if it is one */
static void mpbots_routes_make_lane(long lane_index)
{
	struct mpbots_lane *lane = &mpbots_routes.lanes[lane_index];
	long node_index, count = 0, point, waypoint, peak = NONE;
	real length = 0.0f, offset = 0.0f, walked;
	long *route;
	char const *why = NULL;

	csmemset(lane, 0, sizeof(*lane));
	if (mpbots_routes.cost[mpbots_routes.target] >= REAL_MAX)
	{
		platform_log("mpbots: routes: lane %ld: none (the second base not reached)", lane_index + 1);
		return;
	}
	for (node_index = mpbots_routes.target; node_index != NONE; node_index = mpbots_routes.previous[node_index])
		count++;
	route = (long *)malloc(sizeof(long) * (size_t)count);
	if (!route)
		return;
	point = count;
	for (node_index = mpbots_routes.target; node_index != NONE; node_index = mpbots_routes.previous[node_index])
		route[--point] = node_index;
	for (point = 0; point < count; point++)
	{
		struct mpbots_graph_node const *node = &mpbots_graph.nodes[route[point]];

		if (point > 0)
			length += mpbots_routes_distance3d(&mpbots_graph.nodes[route[point - 1]].middle, &node->middle);
		if (node->route_along > 0.15f && node->route_along < 0.85f && node->route_distance > offset)
		{
			offset = node->route_distance;
			peak = point;
		}
	}
	lane->length = length;
	lane->offset = offset;
	mpbots_routes_dump(lane_index ? "lane2" : "lane1", route, count);
	if (peak == NONE || offset < MAX(5.0f, mpbots_routes_map.route_length * 0.08f))
		why = "it keeps near the direct route";
	else if (length > mpbots_routes_map.route_length * 2.2f)
		why = "too long";
	/* the waypoints: its surfaces a third and two thirds of the way along
	it, those well off the direct route; else the one furthest off */
	if (!why)
	{
		static real const fractions[MPBOTS_LANE_WAYPOINTS] = { 0.33f, 0.67f };

		for (waypoint = 0; waypoint < MPBOTS_LANE_WAYPOINTS; waypoint++)
		{
			long best = NONE;
			real best_difference = REAL_MAX;

			walked = 0.0f;
			for (point = 0; point < count; point++)
			{
				struct mpbots_graph_node const *node = &mpbots_graph.nodes[route[point]];

				if (point > 0)
					walked += mpbots_routes_distance3d(&mpbots_graph.nodes[route[point - 1]].middle, &node->middle);
				if (node->route_distance >= offset * 0.5f && node->route_along > 0.1f && node->route_along < 0.9f &&
					fabs(walked / length - fractions[waypoint]) < best_difference)
				{
					best_difference = (real)fabs(walked / length - fractions[waypoint]);
					best = route[point];
				}
			}
			if (best == NONE || (lane->waypoint_count > 0 &&
				mpbots_routes_distance2d(&lane->waypoints[lane->waypoint_count - 1].point, &mpbots_graph.nodes[best].middle) < 8.0f))
			{
				continue;
			}
			lane->waypoints[lane->waypoint_count].point = mpbots_graph.nodes[best].middle;
			lane->waypoints[lane->waypoint_count].surface_index = mpbots_graph.nodes[best].surface_index;
			lane->waypoints[lane->waypoint_count].along = mpbots_graph.nodes[best].route_along;
			lane->waypoint_count++;
		}
		if (!lane->waypoint_count)
		{
			lane->waypoints[0].point = mpbots_graph.nodes[route[peak]].middle;
			lane->waypoints[0].surface_index = mpbots_graph.nodes[route[peak]].surface_index;
			lane->waypoints[0].along = mpbots_graph.nodes[route[peak]].route_along;
			lane->waypoint_count = 1;
		}
		/* (in order along the direct route) */
		if (lane->waypoint_count == 2 && lane->waypoints[0].along > lane->waypoints[1].along)
		{
			struct mpbots_lane_waypoint first = lane->waypoints[0];

			lane->waypoints[0] = lane->waypoints[1];
			lane->waypoints[1] = first;
		}
	}
	/* (the second lane by the first's waypoints: the same lane) */
	if (!why && lane_index == 1 && mpbots_routes.lanes[0].valid)
	{
		long a, b;

		for (a = 0; a < mpbots_routes.lanes[0].waypoint_count; a++)
		{
			for (b = 0; b < lane->waypoint_count; b++)
			{
				if (mpbots_routes_distance2d(&mpbots_routes.lanes[0].waypoints[a].point, &lane->waypoints[b].point) < 10.0f)
					why = "the first lane's";
			}
		}
	}
	free(route);
	if (why)
	{
		lane->waypoint_count = 0;
		platform_log("mpbots: routes: lane %ld: none (%s: %.0f units, %.0f off the direct route at most)", lane_index + 1, why,
			length, offset);
		return;
	}
	lane->valid = TRUE;
	mpbots_routes_map.lane_count++;
	if (lane->waypoint_count == 2)
	{
		platform_log("mpbots: routes: lane %ld by (%.1f %.1f %.1f) (%.1f %.1f %.1f): %.0f units (the direct route %.0f), %.0f off it at most",
			lane_index + 1, lane->waypoints[0].point.x, lane->waypoints[0].point.y, lane->waypoints[0].point.z,
			lane->waypoints[1].point.x, lane->waypoints[1].point.y, lane->waypoints[1].point.z, length,
			mpbots_routes_map.route_length, offset);
	}
	else
	{
		platform_log("mpbots: routes: lane %ld by (%.1f %.1f %.1f): %.0f units (the direct route %.0f), %.0f off it at most",
			lane_index + 1, lane->waypoints[0].point.x, lane->waypoints[0].point.y, lane->waypoints[0].point.z, length,
			mpbots_routes_map.route_length, offset);
	}
}

/* ---------- making them: a step a tick */

static void mpbots_routes_log_direct(void)
{
	char line[600];
	int length = 0;
	long point;

	for (point = 0; point < mpbots_routes_map.route_point_count && length < (int)sizeof(line) - 30; point++)
		length += snprintf(line + length, sizeof(line) - (size_t)length, " (%.1f %.1f)", mpbots_routes_map.route_points[point].x,
			mpbots_routes_map.route_points[point].y);
	line[length] = 0;
	platform_log("mpbots: routes: walkable graph of %ld surfaces (%ld links; %ld under %ld machines left out), bases (%.1f %.1f %.1f) "
		"and (%.1f %.1f %.1f); the direct route %.0f units:%s", mpbots_graph.node_count, mpbots_graph.link_count,
		mpbots_routes.machine_surfaces, mpbots_routes.machine_count, mpbots_routes_map.bases[0].x,
		mpbots_routes_map.bases[0].y, mpbots_routes_map.bases[0].z, mpbots_routes_map.bases[1].x, mpbots_routes_map.bases[1].y,
		mpbots_routes_map.bases[1].z, mpbots_routes_map.route_length, line);
}

/* a step of the map's routes; TRUE once they are made (or the map has none) */
boolean mpbots_routes_step(void)
{
	switch (mpbots_routes.phase)
	{
	case _routes_phase_idle:
		/* (a Halo 3 level: the navigation made first - its walkable copy opens
		what the level's own flags close, Orbital's floors under their plates -,
		a minute at most) */
		if (halo3_mode_active() && !ai_nav_map_ready())
		{
			if (mpbots_routes.nav_wait_tick == NONE)
				mpbots_routes.nav_wait_tick = game_time_get();
			if (game_time_get() - mpbots_routes.nav_wait_tick < 60 * TICKS_PER_SECOND)
				break;
		}
		mpbots_routes.phase = mpbots_routes_begin() ? _routes_phase_machines : _routes_phase_none;
		break;
	case _routes_phase_machines:
		mpbots_routes_find_machines();
		mpbots_routes.phase = _routes_phase_nodes;
		break;
	case _routes_phase_nodes:
		if (mpbots_routes_nodes_step())
		{
			mpbots_routes.cursor = 0;
			mpbots_routes.link_write = 0;
			mpbots_routes.phase = _routes_phase_links;
		}
		break;
	case _routes_phase_links:
		if (mpbots_routes_links_step())
			mpbots_routes.phase = _routes_phase_bases;
		break;
	case _routes_phase_bases:
	{
		real_point3d bases[2];
		long a, b;

		if (mpbots_graph.node_count < 8 || !mpbots_routes_find_bases(mpbots_routes.base_set, bases))
		{
			platform_log("mpbots: routes: no bases found: no lanes");
			mpbots_routes.phase = _routes_phase_none;
			break;
		}
		a = mpbots_routes_node_at(&bases[0]);
		b = mpbots_routes_node_at(&bases[1]);
		if (a == NONE || b == NONE || a == b)
		{
			platform_log("mpbots: routes: the bases are on no walkable surface: no lanes");
			mpbots_routes.phase = _routes_phase_none;
			break;
		}
		mpbots_routes_map.bases[0] = mpbots_graph.nodes[a].middle;
		mpbots_routes_map.bases[1] = mpbots_graph.nodes[b].middle;
		mpbots_routes_map.base_surfaces[0] = mpbots_graph.nodes[a].surface_index;
		mpbots_routes_map.base_surfaces[1] = mpbots_graph.nodes[b].surface_index;
		mpbots_routes_map.has_bases = TRUE;
		mpbots_routes.base_nodes[0] = a;
		mpbots_routes.base_nodes[1] = b;
		/* (the whole graph from the first base: its costs say what is reached) */
		mpbots_routes_search_start(a, NONE, 0.0f);
		mpbots_routes.phase = _routes_phase_direct;
		break;
	}
	case _routes_phase_direct:
		if (mpbots_routes_search_step())
		{
			long index;

			for (index = 0; index < mpbots_graph.node_count; index++)
				mpbots_graph.nodes[index].cost = mpbots_routes.cost[index];
			mpbots_routes.costs_made = TRUE;
			mpbots_routes.target = mpbots_routes.base_nodes[1];
			/* (no way between them: the next bases) */
			if (mpbots_routes.cost[mpbots_routes.target] >= REAL_MAX && mpbots_routes.base_set < 2)
			{
				platform_log("mpbots: routes: no way between the bases (%.1f %.1f %.1f) and (%.1f %.1f %.1f): others",
					mpbots_routes_map.bases[0].x, mpbots_routes_map.bases[0].y, mpbots_routes_map.bases[0].z,
					mpbots_routes_map.bases[1].x, mpbots_routes_map.bases[1].y, mpbots_routes_map.bases[1].z);
				mpbots_routes.base_set++;
				mpbots_routes_map.has_bases = FALSE;
				mpbots_routes.phase = _routes_phase_bases;
				break;
			}
			if (!mpbots_routes_make_direct())
			{
				platform_log("mpbots: routes: no way between the bases: no lanes");
				mpbots_routes_map.has_bases = FALSE;
				mpbots_routes.phase = _routes_phase_none;
				break;
			}
			mpbots_routes_log_direct();
			mpbots_routes.cursor = 0;
			mpbots_routes.phase = _routes_phase_place;
		}
		break;
	case _routes_phase_place:
		if (mpbots_routes_place_step())
		{
			mpbots_routes_dump(NULL, NULL, 0);
			mpbots_routes.penalty_radius = PIN(mpbots_routes_map.route_length * 0.15f, 6.0f, 18.0f);
			mpbots_routes.lane_index = 0;
			mpbots_routes_search_start(mpbots_routes.base_nodes[0], mpbots_routes.base_nodes[1], 1.0f);
			mpbots_routes.phase = _routes_phase_lanes;
		}
		break;
	case _routes_phase_lanes:
		if (mpbots_routes_search_step())
		{
			mpbots_routes_make_lane(mpbots_routes.lane_index);
			if (++mpbots_routes.lane_index < MPBOTS_SIDE_LANES)
				mpbots_routes_search_start(mpbots_routes.base_nodes[0], mpbots_routes.base_nodes[1], -1.0f);
			else
			{
				/* (the second lane but not the first: it is the first) */
				if (!mpbots_routes.lanes[0].valid && mpbots_routes.lanes[1].valid)
				{
					mpbots_routes.lanes[0] = mpbots_routes.lanes[1];
					mpbots_routes.lanes[1].valid = FALSE;
				}
				mpbots_routes.phase = _routes_phase_done;
			}
		}
		break;
	case _routes_phase_done:
	case _routes_phase_none:
		mpbots_routes_map.ready = TRUE;
		return TRUE;
	}
	return FALSE;
}

/* whether the graph is there to read (the vantage points' making) */
boolean mpbots_routes_graph_made(void)
{
	return mpbots_routes.costs_made && mpbots_graph.nodes != NULL;
}

/* ---------- a bot's lane */

static boolean mpbots_routes_lane_valid(short lane)
{
	return lane >= 1 && lane <= MPBOTS_SIDE_LANES && mpbots_routes.lanes[lane - 1].valid;
}

/* the lane of the bot of this rank among its team's attackers (0 the direct
route), without squads (a game without teams, or HALO_MPBOT_SQUADS=0): Lanes
the direct, the first and the second in turn; Mixed every third a side lane,
the first and the second in turn */
short mpbots_routes_lane_for_rank(short rank)
{
	short lane = 0;

	if (mpbots_routes.mode == _mpbots_routes_lanes)
		lane = (short)(rank % 3);
	else if (mpbots_routes.mode == _mpbots_routes_mixed)
		lane = rank % 3 == 1 ? (short)((rank / 3) % 2 + 1) : 0;
	if (lane && !mpbots_routes_lane_valid(lane))
		lane = mpbots_routes_lane_valid(1) ? 1 : 0;
	return lane;
}

/* the lane of the squad of this rank among its team's squads (mpbots_squads.c:
two bots a squad): Lanes the first side lane, the second and the direct in
turn; Mixed the first side lane, the direct, the second, the direct, the
second team (`team` 1) one on in turn */
short mpbots_routes_lane_for_squad(short squad, short team)
{
	short lane = 0;

	if (mpbots_routes.mode == _mpbots_routes_lanes)
		lane = (short)((squad % 3 + 1) % 3);
	else if (mpbots_routes.mode == _mpbots_routes_mixed)
	{
		/* (the second team a squad on: its first squad down the middle) */
		short turn = (short)((squad + (team > 0 ? 1 : 0)) % 4);

		lane = turn == 0 ? 1 : turn == 2 ? 2 : 0;
	}
	if (lane && !mpbots_routes_lane_valid(lane))
		lane = mpbots_routes_lane_valid(1) ? 1 : 0;
	return lane;
}

boolean mpbots_routes_search_goal(long bot_index, real_point3d const *start, real_point3d *goal, long *surface_index)
{
	struct mpbots_tactics_bot *state;
	struct mpbots_lane const *lane;
	real start_along, goal_along, offset, travel;
	long index, best = NONE;

	if (bot_index < 0 || bot_index >= MPBOTS_MAXIMUM)
		return FALSE;
	state = &mpbots_tactics_bots[bot_index];
	if (mpbots_routes.mode == _mpbots_routes_direct || !mpbots_routes_map.ready || !mpbots_routes_lane_valid(state->lane) ||
		state->lane_given_up || state->vantage != NONE || mpbots_routes_distance2d(start, goal) < MPBOTS_LANE_LEAST_DISTANCE)
	{
		state->waypoint = NONE;
		return FALSE;
	}
	lane = &mpbots_routes.lanes[state->lane - 1];
	mpbots_routes_place_on_route(start, &start_along, &offset);
	mpbots_routes_place_on_route(goal, &goal_along, &offset);
	travel = goal_along - start_along;
	if (fabs(travel) >= 0.2f)
	{
		/* (the first waypoint on the way, in the way the bot goes) */
		for (index = 0; index < lane->waypoint_count && best == NONE; index++)
		{
			long waypoint = travel > 0.0f ? index : lane->waypoint_count - 1 - index;
			real along = lane->waypoints[waypoint].along;

			if (state->passed[waypoint])
				continue;
			if (travel > 0.0f ? along > start_along + 0.03f && along < goal_along - 0.03f :
				along < start_along - 0.03f && along > goal_along + 0.03f)
			{
				best = waypoint;
			}
		}
	}
	if (best == NONE)
	{
		state->waypoint = NONE;
		return FALSE;
	}
	if (state->waypoint != best)
	{
		state->waypoint = (short)best;
		state->waypoint_tick = game_time_get();
		mpbots_tactics_counts.lanes_taken++;
	}
	*goal = lane->waypoints[best].point;
	*surface_index = lane->waypoints[best].surface_index;
	return TRUE;
}

boolean mpbots_routes_waypoint_reached(long bot_index, real_point3d const *position)
{
	struct mpbots_tactics_bot *state;
	real_point3d const *point;

	if (bot_index < 0 || bot_index >= MPBOTS_MAXIMUM)
		return FALSE;
	state = &mpbots_tactics_bots[bot_index];
	if (state->waypoint == NONE || !mpbots_routes_lane_valid(state->lane))
		return FALSE;
	point = &mpbots_routes.lanes[state->lane - 1].waypoints[state->waypoint].point;
	if (mpbots_routes_distance2d(point, position) < MPBOTS_LANE_WAYPOINT_REACHED && fabs(point->z - position->z) < 2.5f)
	{
		state->passed[state->waypoint] = TRUE;
		state->waypoint = NONE;
		mpbots_tactics_counts.waypoints_passed++;
		return TRUE;
	}
	if (game_time_get() - state->waypoint_tick > TICKS_PER_SECOND * MPBOTS_LANE_WAYPOINT_SECONDS)
	{
		state->lane_given_up = TRUE;
		state->waypoint = NONE;
		mpbots_tactics_counts.lanes_given_up++;
		return TRUE;
	}
	return FALSE;
}

/* whether the goal a search went to is the bot's waypoint, given up then */
boolean mpbots_routes_search_failed(long bot_index, real_point3d const *goal)
{
	struct mpbots_tactics_bot *state = &mpbots_tactics_bots[bot_index];

	if (state->waypoint == NONE || !mpbots_routes_lane_valid(state->lane) ||
		mpbots_routes_distance3d(goal, &mpbots_routes.lanes[state->lane - 1].waypoints[state->waypoint].point) > 0.5f)
	{
		return FALSE;
	}
	state->lane_given_up = TRUE;
	state->waypoint = NONE;
	mpbots_tactics_counts.lanes_given_up++;
	return TRUE;
}

/* the lane's name for debug.txt */
char const *mpbots_routes_lane_name(short lane)
{
	return lane == 1 ? "lane 1" : lane == 2 ? "lane 2" : "direct";
}

/* a lane's waypoint (for the vantage points' places): FALSE past the last */
boolean mpbots_routes_lane_waypoint(long lane_index, long waypoint, real_point3d *point)
{
	if (lane_index < 0 || lane_index >= MPBOTS_SIDE_LANES || !mpbots_routes.lanes[lane_index].valid ||
		waypoint < 0 || waypoint >= mpbots_routes.lanes[lane_index].waypoint_count)
	{
		return FALSE;
	}
	*point = mpbots_routes.lanes[lane_index].waypoints[waypoint].point;
	return TRUE;
}

#endif
