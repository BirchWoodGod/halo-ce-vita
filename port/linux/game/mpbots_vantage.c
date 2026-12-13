/*
MPBOTS_VANTAGE.C

(port) The multiplayer bots' vantage points (mpbots.c's bots; in every Bot routes
mode): the map's few standing spots that see the most of what the bots
fight over, found once a map, held a while by the bots holding a precision
weapon (a sniper rifle; a pistol, one near; mpbots.c's mpbots_weapon_precision,
from the weapon's tag) or a rocket launcher, by the snipers (mpbots_roles.c)
and by King of the Hill's defenders, over the hill.

The places that matter: the CTF flag stands, King of the Hill's hills, the
oddball's spawns (in those games), the direct route a quarter, half and
three quarters of the way between the bases, the side lanes' waypoints
(mpbots_routes.c), and as many of the weapon and item spawns as there is room
for (sixteen places in all; each the furthest from those taken: where the
players go, Sidewinder's field, whose stands and direct route are in its
bases and gullies). The spots: the map's walkable surfaces (mpbots_routes.c's
graph) reached from the bases, flat and a body's size at least, each scored
first by how high it stands above the walkable surfaces about it (the area's
mean height within a dozen units) and how many places lie within a rifle's
reach, the best thirty kept six units apart; then the AI's sight test (the
bots' line of sight: the level, scenery and machines) from each one's eyes
to each place within ninety units, and eight rays about it for how open it
is. A spot's score: the places it sees, by their weight and distance (best
from twelve to fifty units), its height and its openness; the best six that
see two places at least, twelve units apart, are the map's, each logged in
debug.txt. All of it a few hundred surfaces or two rays a tick as the bots'
first ticks of a game run (mpbots_tactics_update), nothing at the map's load:
Blood Gulch's take some 500 ticks, 10 ms on the harness in all, 20 us a tick
(the rays ten to fifteen each); its six are on the hills by the bases and
along the canyon's sides. Indoor maps have few (Damnation two, Prisoner, whose
upper floor no walkable surface reaches, none).

CTF's defenders' posts, the same: their team's stand, the best spot within
35 units that sees it, and the direct route a fifth of the way out.
*/

#include "halo_port_features.h"

#if HALO_MPBOTS

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"

#include "mpbots.h"
#include "mpbots_tactics.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

/* the spots looked at with rays, and how far apart */
#define MPBOTS_VANTAGE_CANDIDATES 30
#define MPBOTS_VANTAGE_CANDIDATE_SPACING 6.0f
/* the vantage points kept, how far apart */
#define MPBOTS_VANTAGE_SPACING 12.0f
/* the work of a tick: surfaces scored, rays cast */
#define MPBOTS_VANTAGE_NODES_A_TICK 200
#define MPBOTS_VANTAGE_RAYS_A_TICK 2
/* a bot's eyes above its feet, a place's middle above its ground */
#define MPBOTS_VANTAGE_EYE_HEIGHT 0.62f
#define MPBOTS_PLACE_HEIGHT 0.55f
/* how far a place is seen, and the openness rays' length */
#define MPBOTS_VANTAGE_SIGHT 90.0f
#define MPBOTS_VANTAGE_OPEN_RAYS 8
#define MPBOTS_VANTAGE_OPEN_LENGTH 15.0f
/* the height grid's cells (world units) */
#define MPBOTS_VANTAGE_CELL 8.0f
#define MPBOTS_VANTAGE_GRID_MAXIMUM 128
/* a defender's posts a team, how far from its stand the vantage post */
#define MPBOTS_POSTS 3
#define MPBOTS_POST_REACH 35.0f

enum
{
	_vantage_phase_idle = 0,
	_vantage_phase_bounds,
	_vantage_phase_grid,
	_vantage_phase_candidates,
	_vantage_phase_rays,
	_vantage_phase_done,
};

/* ---------- structures */

struct mpbots_vantage_spot
{
	real_point3d point;
	long surface_index;
	real height;
	real first_score;
	real score;
	unsigned long sees;
	short sees_count;
	short open;
};

/* ---------- globals */

static struct
{
	short phase;
	long cursor;
	unsigned long long started_us;
	/* the places */
	long place_count;
	struct mpbots_place places[MPBOTS_PLACES_MAXIMUM];
	/* the height grid: its corner, size, and each cell's area and area-weighted
	height */
	real grid_x;
	real grid_y;
	real grid_x1;
	real grid_y1;
	real cell;
	long grid_width;
	long grid_height;
	real *grid_area;
	real *grid_height_sum;
	/* the spots scored */
	long candidate_count;
	struct mpbots_vantage_spot candidates[MPBOTS_VANTAGE_CANDIDATES];
	long rays;
	/* the vantage points, the bot going to each (NONE: none) */
	long count;
	struct mpbots_vantage_spot points[MPBOTS_VANTAGE_MAXIMUM];
	long claims[MPBOTS_VANTAGE_MAXIMUM];
	/* CTF: each team's defenders' posts */
	boolean posts_found[2];
	real_point3d posts[2][MPBOTS_POSTS];
	long post_surfaces[2][MPBOTS_POSTS];
	long post_count[2];
} mpbots_vantage;

/* ---------- small helpers */

static real mpbots_vantage_distance3d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;

	return (real)sqrt(dx * dx + dy * dy + dz * dz);
}

/* how much a place this far away counts: best from twelve to fifty units */
static real mpbots_vantage_range(real distance)
{
	if (distance < 5.0f)
		return 0.2f;
	if (distance < 12.0f)
		return 0.2f + 0.8f * (distance - 5.0f) / 7.0f;
	if (distance < 50.0f)
		return 1.0f;
	if (distance < MPBOTS_VANTAGE_SIGHT)
		return 1.0f - 0.7f * (distance - 50.0f) / (MPBOTS_VANTAGE_SIGHT - 50.0f);
	return 0.0f;
}

/* whether a ray from `from` to `to` meets nothing (the bots' line of sight
but for vehicles, which move) */
static boolean mpbots_vantage_clear(real_point3d const *from, real_point3d const *to)
{
	struct collision_result collision;
	real_vector3d vector;

	vector.i = to->x - from->x;
	vector.j = to->y - from->y;
	vector.k = to->z - from->z;
	mpbots_vantage.rays++;
	return !collision_test_vector(_collision_test_for_line_of_sight_flags & ~FLAG(_collision_test_objects_vehicles_bit),
		from, &vector, NONE, &collision);
}

static void mpbots_vantage_add_place(real_point3d const *point, real weight, char const *name)
{
	real_point3d ground;
	struct mpbots_place *place;

	if (mpbots_vantage.place_count >= MPBOTS_PLACES_MAXIMUM)
		return;
	place = &mpbots_vantage.places[mpbots_vantage.place_count];
	place->point = *point;
	if (mpbots_routes_ground(point, &ground) != NONE)
		place->point = ground;
	place->point.z += MPBOTS_PLACE_HEIGHT;
	place->weight = weight;
	place->name = name;
	mpbots_vantage.place_count++;
}

/* the places that matter in this game */
static void mpbots_vantage_find_places(void)
{
	struct scenario *scenario = global_scenario_get();
	long game = mpbots_tactics_game();
	long index, lane, waypoint;
	real_point3d point;

	mpbots_vantage.place_count = 0;
	if (!scenario)
		return;
	for (index = 0; index < scenario->netgame_flags.count; index++)
	{
		struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

		if (flag->type == _netgame_flag_ctf_flag && (flag->team_index == 0 || flag->team_index == 1))
			mpbots_vantage_add_place(&flag->position, game == game_engine_ctf ? 3.0f : 1.5f, flag->team_index ? "stand 1" : "stand 0");
	}
	if (game == game_engine_king)
	{
		/* (a hill's markers share its team index: their middle) */
		for (index = 0; index < 8; index++)
		{
			real_point3d sum = { 0.0f, 0.0f, 0.0f };
			long marker, count = 0;

			for (marker = 0; marker < scenario->netgame_flags.count; marker++)
			{
				struct scenario_netgame_flag *flag =
					TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, marker, struct scenario_netgame_flag);

				if (flag->type == _netgame_flag_hill && flag->team_index == index)
				{
					sum.x += flag->position.x;
					sum.y += flag->position.y;
					sum.z += flag->position.z;
					count++;
				}
			}
			if (count)
			{
				sum.x /= (real)count;
				sum.y /= (real)count;
				sum.z /= (real)count;
				mpbots_vantage_add_place(&sum, 3.0f, "hill");
			}
		}
	}
	if (game == game_engine_oddball)
	{
		long count = 0;

		for (index = 0; index < scenario->netgame_flags.count && count < 4; index++)
		{
			struct scenario_netgame_flag *flag =
				TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

			if (flag->type == _netgame_flag_oddball_ball_spawn)
			{
				mpbots_vantage_add_place(&flag->position, 2.0f, "ball spawn");
				count++;
			}
		}
	}
	if (mpbots_routes_map.route_point_count == MPBOTS_ROUTE_POINTS)
	{
		for (index = 4; index <= 12; index += 4)
			mpbots_vantage_add_place(&mpbots_routes_map.route_points[index], 2.0f, "route");
	}
	for (lane = 0; lane < MPBOTS_SIDE_LANES; lane++)
	{
		for (waypoint = 0; mpbots_routes_lane_waypoint(lane, waypoint, &point); waypoint++)
			mpbots_vantage_add_place(&point, 1.0f, "lane");
	}
	/* the weapon and item spawns, where the players go (Sidewinder's field,
	whose stands and direct route are in its bases and gullies), as many as
	there is room for, each the furthest from those taken */
	{
		long first = mpbots_vantage.place_count, count;

		for (count = 0; mpbots_vantage.place_count < MPBOTS_PLACES_MAXIMUM && count < 8; count++)
		{
			long best = NONE;
			real best_distance = -1.0f;

			for (index = 0; index < scenario->netgame_equipment.count; index++)
			{
				struct scenario_netgame_equipment *equipment =
					TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment, index, struct scenario_netgame_equipment);
				real nearest = REAL_MAX;
				long place;

				for (place = 0; place < mpbots_vantage.place_count; place++)
				{
					real distance = mpbots_vantage_distance3d(&mpbots_vantage.places[place].point, &equipment->position);

					if (place >= first || distance < 2.0f)
						nearest = MIN(nearest, distance);
				}
				if (nearest > best_distance && nearest > 6.0f)
				{
					best_distance = nearest;
					best = index;
				}
			}
			if (best == NONE)
				break;
			mpbots_vantage_add_place(&TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment, best,
				struct scenario_netgame_equipment)->position, 1.0f, "item");
		}
	}
}

static void mpbots_vantage_free(void)
{
	/* (the game's free, debug_memory.c's, takes no NULL) */
	if (mpbots_vantage.grid_area)
		free(mpbots_vantage.grid_area);
	if (mpbots_vantage.grid_height_sum)
		free(mpbots_vantage.grid_height_sum);
	mpbots_vantage.grid_area = NULL;
	mpbots_vantage.grid_height_sum = NULL;
}

/* ---------- making them */

void mpbots_vantage_dispose(void)
{
	long index;

	mpbots_vantage_free();
	mpbots_vantage.phase = _vantage_phase_idle;
	mpbots_vantage.count = 0;
	mpbots_vantage.candidate_count = 0;
	mpbots_vantage.place_count = 0;
	mpbots_vantage.rays = 0;
	mpbots_vantage.posts_found[0] = mpbots_vantage.posts_found[1] = FALSE;
	mpbots_vantage.post_count[0] = mpbots_vantage.post_count[1] = 0;
	for (index = 0; index < MPBOTS_VANTAGE_MAXIMUM; index++)
		mpbots_vantage.claims[index] = NONE;
}

void mpbots_vantage_begin(void)
{
	mpbots_vantage_dispose();
	mpbots_vantage.phase = _vantage_phase_bounds;
	mpbots_vantage.cursor = 0;
	mpbots_vantage.grid_x = mpbots_vantage.grid_y = REAL_MAX;
	mpbots_vantage.grid_x1 = mpbots_vantage.grid_y1 = -REAL_MAX;
	mpbots_vantage.grid_width = mpbots_vantage.grid_height = 0;
	mpbots_vantage_find_places();
}

/* the height grid's cell of a point (NONE outside) */
static long mpbots_vantage_cell(real x, real y)
{
	long cx = (long)((x - mpbots_vantage.grid_x) / mpbots_vantage.cell);
	long cy = (long)((y - mpbots_vantage.grid_y) / mpbots_vantage.cell);

	if (cx < 0 || cy < 0 || cx >= mpbots_vantage.grid_width || cy >= mpbots_vantage.grid_height)
		return NONE;
	return cy * mpbots_vantage.grid_width + cx;
}

/* how high a spot stands above the walkable surfaces about it (the area's
mean height in the 3 by 3 cells about it) */
static real mpbots_vantage_height(real_point3d const *point)
{
	long cx = (long)((point->x - mpbots_vantage.grid_x) / mpbots_vantage.cell);
	long cy = (long)((point->y - mpbots_vantage.grid_y) / mpbots_vantage.cell);
	real area = 0.0f, sum = 0.0f;
	long x, y;

	for (y = cy - 1; y <= cy + 1; y++)
	{
		for (x = cx - 1; x <= cx + 1; x++)
		{
			if (x < 0 || y < 0 || x >= mpbots_vantage.grid_width || y >= mpbots_vantage.grid_height)
				continue;
			area += mpbots_vantage.grid_area[y * mpbots_vantage.grid_width + x];
			sum += mpbots_vantage.grid_height_sum[y * mpbots_vantage.grid_width + x];
		}
	}
	return area > 0.0f ? point->z - sum / area : 0.0f;
}

/* a spot kept among the candidates by its first score (a better one within
their spacing taking its place) */
static void mpbots_vantage_consider(struct mpbots_vantage_spot const *spot)
{
	long index, worst = NONE;

	for (index = 0; index < mpbots_vantage.candidate_count; index++)
	{
		struct mpbots_vantage_spot *other = &mpbots_vantage.candidates[index];

		if (mpbots_vantage_distance3d(&other->point, &spot->point) < MPBOTS_VANTAGE_CANDIDATE_SPACING)
		{
			if (other->first_score < spot->first_score)
				*other = *spot;
			return;
		}
	}
	if (mpbots_vantage.candidate_count < MPBOTS_VANTAGE_CANDIDATES)
	{
		mpbots_vantage.candidates[mpbots_vantage.candidate_count++] = *spot;
		return;
	}
	for (index = 0; index < mpbots_vantage.candidate_count; index++)
	{
		if (worst == NONE || mpbots_vantage.candidates[index].first_score < mpbots_vantage.candidates[worst].first_score)
			worst = index;
	}
	if (mpbots_vantage.candidates[worst].first_score < spot->first_score)
		mpbots_vantage.candidates[worst] = *spot;
}

/* the vantage points chosen from the spots, and CTF's posts */
static void mpbots_vantage_choose_points(void)
{
	long index, other, team;

	for (index = 0; index < mpbots_vantage.candidate_count; index++)
	{
		struct mpbots_vantage_spot *spot = &mpbots_vantage.candidates[index];
		long place;

		spot->score = 0.8f * PIN(spot->height, 0.0f, 6.0f) + 2.5f * (real)spot->open / (real)MPBOTS_VANTAGE_OPEN_RAYS;
		spot->sees_count = 0;
		for (place = 0; place < mpbots_vantage.place_count; place++)
		{
			if (TEST_FLAG(spot->sees, place))
			{
				spot->score += mpbots_vantage.places[place].weight *
					mpbots_vantage_range(mpbots_vantage_distance3d(&spot->point, &mpbots_vantage.places[place].point));
				spot->sees_count++;
			}
		}
	}
	/* (debug: HALO_MPBOT_TRACE, every spot scored) */
	for (index = 0; getenv("HALO_MPBOT_TRACE") && index < mpbots_vantage.candidate_count; index++)
	{
		struct mpbots_vantage_spot const *spot = &mpbots_vantage.candidates[index];

		platform_log("mpbots: trace vantage spot (%.1f %.1f %.1f) height %.1f open %d sees %d (%lx) first %.1f score %.1f",
			spot->point.x, spot->point.y, spot->point.z, spot->height, (int)spot->open, (int)spot->sees_count, spot->sees,
			spot->first_score, spot->score);
	}
	for (index = 0; getenv("HALO_MPBOT_TRACE") && index < mpbots_vantage.place_count; index++)
		platform_log("mpbots: trace vantage place %ld %s (%.1f %.1f %.1f) weight %.1f", index, mpbots_vantage.places[index].name,
			mpbots_vantage.places[index].point.x, mpbots_vantage.places[index].point.y, mpbots_vantage.places[index].point.z,
			mpbots_vantage.places[index].weight);
	mpbots_vantage.count = 0;
	while (mpbots_vantage.count < MPBOTS_VANTAGE_MAXIMUM)
	{
		long best = NONE;

		for (index = 0; index < mpbots_vantage.candidate_count; index++)
		{
			struct mpbots_vantage_spot const *spot = &mpbots_vantage.candidates[index];
			boolean near = FALSE;

			if (spot->sees_count < 2 || (best != NONE && spot->score <= mpbots_vantage.candidates[best].score))
				continue;
			for (other = 0; other < mpbots_vantage.count && !near; other++)
				near = mpbots_vantage_distance3d(&mpbots_vantage.points[other].point, &spot->point) < MPBOTS_VANTAGE_SPACING;
			if (!near)
				best = index;
		}
		if (best == NONE)
			break;
		mpbots_vantage.points[mpbots_vantage.count] = mpbots_vantage.candidates[best];
		mpbots_vantage.claims[mpbots_vantage.count] = NONE;
		mpbots_vantage.count++;
	}
	for (index = 0; index < mpbots_vantage.count; index++)
	{
		struct mpbots_vantage_spot const *spot = &mpbots_vantage.points[index];
		char seen[200];
		int length = 0;
		long place;

		seen[0] = 0;
		for (place = 0; place < mpbots_vantage.place_count && length < (int)sizeof(seen) - 24; place++)
		{
			if (TEST_FLAG(spot->sees, place))
				length += snprintf(seen + length, sizeof(seen) - (size_t)length, "%s%s %.0f", length ? ", " : "",
					mpbots_vantage.places[place].name, mpbots_vantage_distance3d(&spot->point, &mpbots_vantage.places[place].point));
		}
		platform_log("mpbots: vantage point %ld at (%.1f %.1f %.1f): %.1f above its surroundings, open %d/%d, sees %d of %ld places "
			"(%s); score %.1f", index + 1, spot->point.x, spot->point.y, spot->point.z, spot->height, (int)spot->open,
			MPBOTS_VANTAGE_OPEN_RAYS, (int)spot->sees_count, mpbots_vantage.place_count, seen, spot->score);
	}
	/* CTF's posts: each team's stand, the best spot near it that sees it,
	and the direct route a fifth of the way out */
	for (team = 0; team < 2; team++)
	{
		long stand_place = NONE, best = NONE, count = 0;
		real_point3d ground;
		long surface_index;

		for (index = 0; index < mpbots_vantage.place_count; index++)
		{
			if (!strcmp(mpbots_vantage.places[index].name, team ? "stand 1" : "stand 0"))
				stand_place = index;
		}
		if (stand_place == NONE)
			continue;
		ground = mpbots_vantage.places[stand_place].point;
		ground.z -= MPBOTS_PLACE_HEIGHT;
		surface_index = mpbots_routes_ground(&ground, &ground);
		if (surface_index != NONE)
		{
			mpbots_vantage.posts[team][count] = ground;
			mpbots_vantage.post_surfaces[team][count] = surface_index;
			count++;
		}
		for (index = 0; index < mpbots_vantage.candidate_count; index++)
		{
			struct mpbots_vantage_spot const *spot = &mpbots_vantage.candidates[index];

			if (TEST_FLAG(spot->sees, stand_place) &&
				mpbots_vantage_distance3d(&spot->point, &mpbots_vantage.places[stand_place].point) < MPBOTS_POST_REACH &&
				mpbots_vantage_distance3d(&spot->point, &mpbots_vantage.places[stand_place].point) > 4.0f &&
				(best == NONE || spot->score > mpbots_vantage.candidates[best].score))
			{
				best = index;
			}
		}
		if (best != NONE)
		{
			mpbots_vantage.posts[team][count] = mpbots_vantage.candidates[best].point;
			mpbots_vantage.post_surfaces[team][count] = mpbots_vantage.candidates[best].surface_index;
			count++;
		}
		if (mpbots_routes_map.route_point_count == MPBOTS_ROUTE_POINTS && mpbots_routes_map.has_bases)
		{
			/* (the route's end nearer this team's stand) */
			real_point3d const *stand = &mpbots_vantage.places[stand_place].point;
			boolean first = mpbots_vantage_distance3d(stand, &mpbots_routes_map.bases[0]) <
				mpbots_vantage_distance3d(stand, &mpbots_routes_map.bases[1]);
			real_point3d point = mpbots_routes_map.route_points[first ? 3 : MPBOTS_ROUTE_POINTS - 4];

			point.z += 1.0f;
			surface_index = mpbots_routes_ground(&point, &ground);
			if (surface_index != NONE)
			{
				mpbots_vantage.posts[team][count] = ground;
				mpbots_vantage.post_surfaces[team][count] = surface_index;
				count++;
			}
		}
		mpbots_vantage.post_count[team] = count;
		mpbots_vantage.posts_found[team] = count > 0;
		for (index = 0; index < count; index++)
		{
			platform_log("mpbots: vantage: team %ld's defenders' post %ld at (%.1f %.1f %.1f)", team, index + 1,
				mpbots_vantage.posts[team][index].x, mpbots_vantage.posts[team][index].y, mpbots_vantage.posts[team][index].z);
		}
	}
	platform_log("mpbots: vantage: %ld points of %ld spots scored (%ld places, %ld rays)", mpbots_vantage.count,
		mpbots_vantage.candidate_count, mpbots_vantage.place_count, mpbots_vantage.rays);
}

/* a step of the map's vantage points; TRUE once made (or none) */
boolean mpbots_vantage_step(void)
{
	switch (mpbots_vantage.phase)
	{
	case _vantage_phase_idle:
		mpbots_vantage_begin();
		break;
	case _vantage_phase_bounds:
	{
		long last;

		if (!mpbots_routes_graph_made() || mpbots_vantage.place_count < 2)
		{
			platform_log("mpbots: vantage: none (%s)", mpbots_routes_graph_made() ? "fewer than two places" : "no walkable graph");
			mpbots_vantage.phase = _vantage_phase_done;
			break;
		}
		last = MIN(mpbots_vantage.cursor + MPBOTS_VANTAGE_NODES_A_TICK * 4, mpbots_graph.node_count);
		for (; mpbots_vantage.cursor < last; mpbots_vantage.cursor++)
		{
			struct mpbots_graph_node const *node = &mpbots_graph.nodes[mpbots_vantage.cursor];

			mpbots_vantage.grid_x = MIN(mpbots_vantage.grid_x, node->middle.x);
			mpbots_vantage.grid_y = MIN(mpbots_vantage.grid_y, node->middle.y);
			mpbots_vantage.grid_x1 = MAX(mpbots_vantage.grid_x1, node->middle.x);
			mpbots_vantage.grid_y1 = MAX(mpbots_vantage.grid_y1, node->middle.y);
		}
		if (mpbots_vantage.cursor >= mpbots_graph.node_count)
		{
			real width = mpbots_vantage.grid_x1 - mpbots_vantage.grid_x;
			real height = mpbots_vantage.grid_y1 - mpbots_vantage.grid_y;
			long cells;

			mpbots_vantage.cell = MAX(MPBOTS_VANTAGE_CELL, MAX(width, height) / (real)MPBOTS_VANTAGE_GRID_MAXIMUM);
			mpbots_vantage.grid_width = (long)(width / mpbots_vantage.cell) + 1;
			mpbots_vantage.grid_height = (long)(height / mpbots_vantage.cell) + 1;
			cells = mpbots_vantage.grid_width * mpbots_vantage.grid_height;
			mpbots_vantage.grid_area = (real *)malloc((size_t)cells * sizeof(real));
			mpbots_vantage.grid_height_sum = (real *)malloc((size_t)cells * sizeof(real));
			if (mpbots_vantage.grid_area)
				csmemset(mpbots_vantage.grid_area, 0, (size_t)cells * sizeof(real));
			if (mpbots_vantage.grid_height_sum)
				csmemset(mpbots_vantage.grid_height_sum, 0, (size_t)cells * sizeof(real));
			if (!mpbots_vantage.grid_area || !mpbots_vantage.grid_height_sum)
			{
				mpbots_vantage_free();
				platform_log("mpbots: vantage: none (no memory for the height grid)");
				mpbots_vantage.phase = _vantage_phase_done;
				break;
			}
			mpbots_vantage.cursor = 0;
			mpbots_vantage.phase = _vantage_phase_grid;
		}
		break;
	}
	case _vantage_phase_grid:
	{
		long last = MIN(mpbots_vantage.cursor + MPBOTS_VANTAGE_NODES_A_TICK * 4, mpbots_graph.node_count);

		for (; mpbots_vantage.cursor < last; mpbots_vantage.cursor++)
		{
			struct mpbots_graph_node const *node = &mpbots_graph.nodes[mpbots_vantage.cursor];
			long cell = mpbots_vantage_cell(node->middle.x, node->middle.y);

			if (cell == NONE || node->cost >= REAL_MAX)
				continue;
			mpbots_vantage.grid_area[cell] += node->area;
			mpbots_vantage.grid_height_sum[cell] += node->area * node->middle.z;
		}
		if (mpbots_vantage.cursor >= mpbots_graph.node_count)
		{
			mpbots_vantage.cursor = 0;
			mpbots_vantage.candidate_count = 0;
			mpbots_vantage.phase = _vantage_phase_candidates;
		}
		break;
	}
	case _vantage_phase_candidates:
	{
		long last = MIN(mpbots_vantage.cursor + MPBOTS_VANTAGE_NODES_A_TICK, mpbots_graph.node_count);

		for (; mpbots_vantage.cursor < last; mpbots_vantage.cursor++)
		{
			struct mpbots_graph_node const *node = &mpbots_graph.nodes[mpbots_vantage.cursor];
			struct mpbots_vantage_spot spot;
			long place;

			/* (reached from the bases, flat, room to stand) */
			if (node->cost >= REAL_MAX || node->normal_k < 0.8f || node->area < 0.25f)
				continue;
			csmemset(&spot, 0, sizeof(spot));
			spot.point = node->middle;
			spot.surface_index = node->surface_index;
			spot.height = mpbots_vantage_height(&node->middle);
			spot.first_score = PIN(spot.height, -2.0f, 8.0f);
			for (place = 0; place < mpbots_vantage.place_count; place++)
			{
				spot.first_score += 0.25f * mpbots_vantage.places[place].weight *
					mpbots_vantage_range(mpbots_vantage_distance3d(&node->middle, &mpbots_vantage.places[place].point));
			}
			mpbots_vantage_consider(&spot);
		}
		if (mpbots_vantage.cursor >= mpbots_graph.node_count)
		{
			mpbots_vantage_free();
			mpbots_vantage.cursor = 0;
			mpbots_vantage.phase = _vantage_phase_rays;
		}
		break;
	}
	case _vantage_phase_rays:
	{
		long rays_a_spot = mpbots_vantage.place_count + MPBOTS_VANTAGE_OPEN_RAYS;
		long total = rays_a_spot * mpbots_vantage.candidate_count;
		long rays;

		for (rays = 0; rays < MPBOTS_VANTAGE_RAYS_A_TICK && mpbots_vantage.cursor < total; mpbots_vantage.cursor++)
		{
			struct mpbots_vantage_spot *spot = &mpbots_vantage.candidates[mpbots_vantage.cursor / rays_a_spot];
			long ray = mpbots_vantage.cursor % rays_a_spot;
			real_point3d eye = spot->point, to;

			eye.z += MPBOTS_VANTAGE_EYE_HEIGHT;
			if (ray < mpbots_vantage.place_count)
			{
				to = mpbots_vantage.places[ray].point;
				if (mpbots_vantage_distance3d(&eye, &to) > MPBOTS_VANTAGE_SIGHT || mpbots_vantage_distance3d(&eye, &to) < 1.0f)
					continue;
				rays++;
				if (mpbots_vantage_clear(&eye, &to))
					SET_FLAG(spot->sees, ray, TRUE);
			}
			else
			{
				real angle = (real)(ray - mpbots_vantage.place_count) * 2.0f * 3.14159265f / (real)MPBOTS_VANTAGE_OPEN_RAYS;

				to = eye;
				to.x += (real)cos(angle) * MPBOTS_VANTAGE_OPEN_LENGTH;
				to.y += (real)sin(angle) * MPBOTS_VANTAGE_OPEN_LENGTH;
				rays++;
				if (mpbots_vantage_clear(&eye, &to))
					spot->open++;
			}
		}
		if (mpbots_vantage.cursor >= total)
		{
			mpbots_vantage_choose_points();
			mpbots_vantage.phase = _vantage_phase_done;
		}
		break;
	}
	case _vantage_phase_done:
		return TRUE;
	}
	return FALSE;
}

/* ---------- the bots at them */

short mpbots_vantage_choose(long bot_index, real_point3d const *position, real_point3d const *objective,
	real maximum_distance)
{
	struct mpbots_tactics_bot *state = &mpbots_tactics_bots[bot_index];
	long index, best = NONE, objective_place = NONE;
	real best_score = -REAL_MAX;
	long now = game_time_get();

	/* (over the hill: the place nearest it, which the point must see) */
	if (objective)
	{
		real nearest = 15.0f;

		for (index = 0; index < mpbots_vantage.place_count; index++)
		{
			real distance = mpbots_vantage_distance3d(&mpbots_vantage.places[index].point, objective);

			if (distance < nearest)
			{
				nearest = distance;
				objective_place = index;
			}
		}
		if (objective_place == NONE)
			return NONE;
	}
	for (index = 0; index < mpbots_vantage.count; index++)
	{
		struct mpbots_vantage_spot const *spot = &mpbots_vantage.points[index];
		real score;

		if ((mpbots_vantage.claims[index] != NONE && mpbots_vantage.claims[index] != bot_index) ||
			(TEST_FLAG(state->failed_vantages, index) && now < state->failed_until_tick) ||
			(index == state->last_vantage && mpbots_vantage.count > 1) ||
			(objective_place != NONE && (!TEST_FLAG(spot->sees, objective_place) ||
				mpbots_vantage_distance3d(&spot->point, &mpbots_vantage.places[objective_place].point) > 40.0f)) ||
			mpbots_vantage_distance3d(&spot->point, position) > maximum_distance)
		{
			continue;
		}
		score = spot->score - mpbots_vantage_distance3d(&spot->point, position) / 10.0f +
			(real)(mpbots_tactics_random(state) & 0xFF) / 128.0f;
		if (score > best_score)
		{
			best_score = score;
			best = index;
		}
	}
	if (best != NONE)
		mpbots_vantage.claims[best] = bot_index;
	return (short)best;
}

void mpbots_vantage_release(long bot_index, char const *why)
{
	struct mpbots_tactics_bot *state = &mpbots_tactics_bots[bot_index];

	(void)why;
	if (state->vantage >= 0 && state->vantage < MPBOTS_VANTAGE_MAXIMUM && mpbots_vantage.claims[state->vantage] == bot_index)
		mpbots_vantage.claims[state->vantage] = NONE;
	if (state->vantage != NONE)
		state->last_vantage = state->vantage;
	state->vantage = NONE;
	state->vantage_weapon = _mpbots_precision_none;
	state->hold_tick = 0;
}

void mpbots_vantage_point(short vantage, real_point3d *point, long *surface_index)
{
	*point = mpbots_vantage.points[vantage].point;
	*surface_index = mpbots_vantage.points[vantage].surface_index;
}

boolean mpbots_vantage_post(long team, short post, real_point3d *point, long *surface_index)
{
	if (team < 0 || team > 1 || !mpbots_vantage.posts_found[team] || mpbots_vantage.post_count[team] <= 0)
		return FALSE;
	post = (short)(post % mpbots_vantage.post_count[team]);
	*point = mpbots_vantage.posts[team][post];
	*surface_index = mpbots_vantage.post_surfaces[team][post];
	return TRUE;
}

boolean mpbots_vantage_stand(long team, real_point3d *point)
{
	long index;

	for (index = 0; index < mpbots_vantage.place_count; index++)
	{
		if (!strcmp(mpbots_vantage.places[index].name, team ? "stand 1" : "stand 0"))
		{
			*point = mpbots_vantage.places[index].point;
			return team == 0 || team == 1;
		}
	}
	return FALSE;
}

long mpbots_vantage_post_count(long team)
{
	return team >= 0 && team <= 1 ? mpbots_vantage.post_count[team] : 0;
}

unsigned long mpbots_vantage_sees(short vantage)
{
	return vantage >= 0 && vantage < mpbots_vantage.count ? mpbots_vantage.points[vantage].sees : 0;
}

long mpbots_vantage_count(void)
{
	return mpbots_vantage.count;
}

long mpbots_places_count(void)
{
	return mpbots_vantage.place_count;
}

struct mpbots_place const *mpbots_place_get(long index)
{
	return &mpbots_vantage.places[index];
}

#endif
