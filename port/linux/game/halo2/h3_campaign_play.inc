/* h3_campaign_play.inc - a part of h3_campaign.c: the playability harness.

HALO_H3_RUN=play[:seconds] - a mission played as a player would, to find
what stops a real one: the player WALKS (the pad's stick, the engine's own
path searches over the made structure BSP) to what the scripts wait for -
the trigger volume a waiting script tests him in, the switch or door it
tests the position of (walked to, the action button pressed there), the
vehicle it wants him in (walked to, the action button pressed: the game's
own boarding), the enemy squads it waits to be few (walked toward) - and
fights the enemies he sees (faces and fires, throws a grenade now and
then). It never forces a script wait, never moves the player by setting his
position, never seats him, never kills or damages anything for him (the
fast harness's near-kills, squad kills, vehicle seating, giant engine and
zone set assists are all off). He keeps cheat_deathless_player and
cheat_infinite_ammo (a player who dies goes back to a checkpoint and plays
again: here he plays on).

What it logs ("h3 run: <s> <kind>: .."):
- "goal": what he walks to and why (the waiting script);
- "stuck": no headway toward a goal for 25 s - where he stands, the goal,
  and what a ray ahead of him meets (the structure, or an object by its
  tag: a door, a machine); the goal is given up ("nav limit");
- "stall": nothing in the scripts moved for HALO_H3_PLAY_STALL seconds
  (default 45): each waiting encounter thread, its wait, whether its value
  is known here (else the function or global not known), where he is;
- "fell": he fell 40 units under where he last stood (out of the level:
  killed, back to the checkpoint, as a player would be);
- "forced": a stall that went on HALO_H3_PLAY_FORCE seconds (default 120;
  0: never - the run ends "stalled" at its first stall) has its oldest wait
  passed, as the fast harness does, so the rest of the mission is seen too -
  counted, the number to bring to 0.
The summary's "play:" line counts them. */

#include "ai/path.h"
#include "ai_nav.h"
#include "game/player_control.h"

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);

enum
{
	_play_goal_none = 0,
	_play_goal_volume,
	_play_goal_device,
	_play_goal_vehicle,
	_play_goal_squad,
	_play_goal_enemy,
	_play_goal_giant,
	_play_goal_point,       /* (HALO_H3_PLAY_ROUTE's next point) */
	_play_goal_control,     /* (the control that opens a closed door in his way) */
	NUMBER_OF_PLAY_GOALS,
};

static char const *const play_goal_names[NUMBER_OF_PLAY_GOALS] = { "none", "trigger volume", "device", "vehicle", "squad", "enemy", "giant", "route point", "control" };

#define PLAY_BUTTON_FIRE 1
#define PLAY_BUTTON_GRENADE 2
#define PLAY_BUTTON_JUMP 8
/* (the combined build's Halo 3 pad layout puts the action button on RB (512), X is equipment: the
walker pressed X at 020's cave_a_door_command panel for 280 s with nothing, and boarded only by the button cycle's RB.
HALO_H3_PLAY_ACTION=128: X, as before) */
static int play_button_action(void)
{
	static int button = -1;

	if (button < 0)
		button = getenv("HALO_H3_PLAY_ACTION") ? atoi(getenv("HALO_H3_PLAY_ACTION")) : 512;
	return button;
}
#define PLAY_BUTTON_ACTION (play_button_action())

static struct
{
	boolean on;
	long stall_seconds, force_seconds;
	/* the goal */
	short goal_kind;
	long goal_index;        /* volume, device name, vehicle object, squad, enemy object */
	long goal_since;
	real_point3d goal;
	real_point3d goal_face;         /* (a device goal's point to face - the control pressed -, set with the goal) */
	char goal_why[96];
	/* the way */
	struct path_result path;
	boolean path_valid;
	/* (the search's own surfaces' entry points, when the engine's smoothed path is refused - its obstacle avoidance among
	the jungle's trees -: the bots' unsmoothed fallback) */
	real_point3d way[64];
	short way_count, way_index;
	long path_clock;
	long path_searches, path_failures, path_logged, path_raw;
	/* headway */
	real_point3d headway_point;
	long headway_clock;
	long stuck_count, gave_up, jumps, fell, presses, grenades, nav_assists;
	long seam_goal_logged;
	boolean fall_logged;
	/* deaths: each death of the player (any cause) and what came of it */
	boolean was_dead;
	long deaths;
	/* (his height the last 2 s, one a tick - the drop told with each death -, and the deaths at
	one place from one checkpoint: the third ends the run "death loop") */
	float z_ring[64];
	long z_ring_count;
	/* (the player's attackers as last seen alive, and their kinds - the death line names what hurt him) */
	struct unit_attacker attackers[MAXIMUM_ATTACKERS_PER_UNIT];
	long attacker_kind[MAXIMUM_ATTACKERS_PER_UNIT];
	real last_body, last_shield;
	long alive_time;
	long revert_time;   /* (the game time the last revert went back to: attackers before it not named) */
	real_point3d loop_place;
	long loop_checkpoint, loop_count;
	real_point3d last_alive;
	boolean alive_seen;
	unsigned long reverts_seen;
	long edge_refusals, edge_logged;    /* (steps not taken toward a kill volume) */
	long hop_refusals, hop_logged;      /* (hops not made over a lip at a drop) */
	long ride_machine, ride_since, ride_still;  /* (a platform he rides - h3d index + 1, 0 none -, since, ticks unmoved) */
	float ride_position;
	long lift_machine, lift_since;              /* (the platform of his last device goal - h3d index + 1, 0 none -, since) */
	float lift_position;
	long rides, device_assists;
	long drop_refusals, drop_logged, drop_sidesteps;    /* (steps not taken off a drop) */
	long steer_ticks, steer_jumps, steer_logged;  /* (obstacles walked around / jumped) */
	long seam_place_since;              /* (the goal_since the seam place below was found for) */
	short seam_place_kind;
	long seam_place_index;
	boolean seam_place_valid;
	real_point3d seam_place;
	long wrong_seat, wrong_seat_vehicle;  /* (a seat that is not his: count, vehicle) */
	long played_ticks;                  /* (ticks of play mode, not sent back by reverts) */
	boolean sub_valid;                  /* (the way's own end when not the goal - a zone-set volume, an AI's place) */
	long sub_volume;                    /* (that zone-set volume, NONE none) */
	real_point3d sub;
	float steer_side;
	long steer_until;
	/* (the last nav assist - its volume, clock and the put-backs then: one that ends in a put-back
	within 3 s is not made again) */
	long assist_volume, assist_clock, assist_put_backs, assist_deaths, assist_played;
	real_point3d assist_from;           /* (where the last nav assist took him from) */
	long giant_beside_since;            /* (by a giant - within 12 across - and not on it since, NONE not) */
	long giant_deck_assists;
	/* (HALO_H3_PLAY_ROUTE="x y z; x y z; ..": a test - placed at the first point, walked through the others in turn) */
	real_point3d route[16];
	short route_count, route_index;
	boolean route_placed, route_done;
	float best_distance;
	/* fight */
	long enemy;
	long enemy_since;
	long hunted;            /* (Firefight: the unseen enemy walked to, its index + 1; 0 none - play_hunt_enemy) */
	long last_grenade;
	boolean vehicle_told;
	int vehicle_button;
	boolean was_seated;
	long at_goal_since;
	long vehicle_given_up[16];
	int vehicle_given_up_next;
	long shots_held;
	/* stalls */
	unsigned long stall_progress;
	long stall_since;
	boolean stall_logged;
	long stalls;
	long forced, forced_unknown;
	/* the last ground he stood on */
	real_point3d ground;
	boolean ground_valid;
	/* what was given up for good (volumes, devices) */
	unsigned char volume_given_up[H3S_MAXIMUM_VOLUMES];
	unsigned char device_given_up[H3S_MAXIMUM_DEVICES];
	unsigned char device_pressed[H3S_MAXIMUM_DEVICES];
	long enemy_given_up[32];
	int enemy_given_up_next;
	char map[64];
} h3p;

static struct path_state h3p_state;
char play_wanted_seat[32];

static float play_distance2d(real_point3d const *a, real_point3d const *b)
{
	float dx = a->x - b->x, dy = a->y - b->y;

	return sqrtf(dx * dx + dy * dy);
}

static void play_goal_set(short kind, long index, real_point3d const *at, char const *why)
{
	if (h3p.goal_kind == kind && h3p.goal_index == index)
	{
		h3p.goal = *at;
		return;
	}
	/* (HALO_H3_PLAY_GOAL_HEADWAY=1: a goal within 5 units of the last keeps its headway clock - two waits
	whose volumes lie side by side (050's tv_wh_13a and tv_cortana_01) took turns every 3 s and he was never found stuck in
	800 s. Off by default: the harness's first behaviour, for runs like for like) */
	{
		static int keep = -1;
		boolean near;

		if (keep < 0)
			keep = getenv("HALO_H3_PLAY_GOAL_HEADWAY") && atoi(getenv("HALO_H3_PLAY_GOAL_HEADWAY"));
		near = keep && h3p.goal_kind != _play_goal_none && sqrtf(distance_squared3d(at, &h3p.goal)) < 5.0f;
		h3p.goal_kind = kind;
		h3p.goal_index = index;
		h3p.goal = *at;
		h3p.goal_since = h3s.clock;
		h3p.path_valid = FALSE;
		h3p.path_clock = -100000;
		if (!near)
		{
			h3p.best_distance = 1.0e9f;
			h3p.headway_clock = h3s.clock;
		}
	}
	h3p.vehicle_told = FALSE;
	h3p.at_goal_since = NONE;
	snprintf(h3p.goal_why, sizeof(h3p.goal_why), "%s", why);
	if (kind != _play_goal_enemy)
		run_event("goal", "%s %s at %.1f %.1f %.1f, %s", play_goal_names[kind],
			kind == _play_goal_volume ? h3s.volumes[index].name : kind == _play_goal_device ? h3s.objects[index].name :
			kind == _play_goal_squad ? h3s.squads[index].name : kind == _play_goal_vehicle ? tag_get_name(object_get(index)->definition_index) :
			kind == _play_goal_giant ? vehicle_short_name(h3sv.vehicles[index].palette) : "",
			at->x, at->y, at->z, why);
}

/* the made structure's ground under a point (and its surface), or the point */
static long play_ground(real_point3d const *point, real_point3d *ground)
{
	real_point3d from = *point;
	long surface;

	from.z += 1.0f;
	surface = ai_nav_ground_surface(&from, ground);
	if (surface == NONE)
		*ground = *point;
	return surface;
}

/* a way from here to the goal by the engine's own path search (as its actors
walk): the path's steps, else straight at it */
static void play_path_search(long unit, real_point3d const *here)
{
	struct path_input input;
	real_point3d start, goal;
	long start_surface, goal_surface;

	h3p.path_clock = h3s.clock;
	h3p.path_valid = FALSE;
	h3p.sub_valid = FALSE;
	h3p.sub_volume = NONE;
	start_surface = play_ground(here, &start);
	goal_surface = play_ground(&h3p.goal, &goal);
	/* (to bring nav assists toward zero: a goal over no ground of the made BSP - in the next BSP, past a seam -:
	the made BSP's ground nearest it on the line back toward him, searched to, then straight on across the seam (before:
	straight at the goal from where he stood, into walls, and a nav assist). HALO_H3_PLAY_SEAM_GOAL=0: as before) */
	/* (the line back from such a goal met the made BSP's ground beside him - 100's beach: -207 108,
	under a cliff, 62 units from vol_cell_a_start; 010's 4>5: -62.6 36.0, a gap in both BSPs - and he walked at the cliff
	until an assist. A player goes the way the level opens: the zone-set trigger volume whose zone set holds the goal's BSP,
	on the made BSP's ground, nearest by him-to-it plus it-to-the-goal, is walked to first. HALO_H3_PLAY_SEAM_ZONE=0: not) */
	if (goal_surface == NONE && start_surface != NONE && !(HALO_ENV_TICK("HALO_H3_PLAY_SEAM_ZONE") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_SEAM_ZONE"))))
	{
		float p[3] = { h3p.goal.x, h3p.goal.y, h3p.goal.z + 0.3f };
		long goal_bsp = h3_level_point_bsp(p, 0xFFFFFFFFUL), k, best = NONE;
		float best_score = 1.0e9f;
		real_point3d best_ground;

		for (k = 0; goal_bsp >= 0 && goal_bsp < 32 && k < h3s.zone_set_volume_count; k++)
		{
			long volume = h3s.zone_set_volumes[k].volume, zone_set = h3s.zone_set_volumes[k].zone_set;
			real_point3d middle, ground;
			float score;

			if (volume < 0 || volume >= h3s.volume_count || zone_set < 0 || zone_set >= h3s.zone_set_count || zone_set == h3s.zone_set ||
				h3s.zone_set_volumes[k].disabled ||
				!(h3s.zone_set_bsps[zone_set] & (1UL << goal_bsp)) || h3p.volume_given_up[volume] || player_in_volume(volume))
				continue;
			volume_centre(volume, 0.5f, &middle);
			if (play_ground(&middle, &ground) == NONE || fabsf(ground.z - middle.z) > 6.0f)
				continue;
			score = sqrtf(distance_squared3d(here, &ground)) + sqrtf(distance_squared3d(&ground, &h3p.goal));
			if (score < best_score)
				best = volume, best_score = score, best_ground = ground;
		}
		if (best != NONE && best_score < 2.5f * sqrtf(distance_squared3d(here, &h3p.goal)) + 20.0f)
		{
			goal = best_ground;
			goal_surface = play_ground(&best_ground, &goal);
			h3p.sub = goal, h3p.sub_valid = TRUE, h3p.sub_volume = best;
			if (h3s.clock - h3p.seam_goal_logged >= 300)
			{
				h3p.seam_goal_logged = h3s.clock;
				run_event("path", "the goal at %.1f %.1f %.1f is in BSP %ld, not made: walks first to %s (zone set %s's trigger volume) at %.1f %.1f %.1f",
					h3p.goal.x, h3p.goal.y, h3p.goal.z, goal_bsp, h3s.volumes[best].name, "the next", goal.x, goal.y, goal.z);
			}
		}
	}
	/* (the goal's BSP in the zone set already - 100's beach and cell A, zone set 2 holds BSPs 0 and 2 -: the AI's own
	places - the objectives' firing positions - on the made BSP's ground, the one nearest the goal (and nearer it than he is),
	found once a goal; an AI stands there, so a person can walk there, and it is the made BSP's edge toward the goal.
	HALO_H3_PLAY_SEAM_PLACE=0: not) */
	if (goal_surface == NONE && start_surface != NONE && h3s.places && h3s.place_count > 0 &&
		!(HALO_ENV_TICK("HALO_H3_PLAY_SEAM_PLACE") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_SEAM_PLACE"))))
	{
		if (h3p.seam_place_since != h3p.goal_since || h3p.seam_place_kind != h3p.goal_kind || h3p.seam_place_index != h3p.goal_index)
		{
			float mine = play_distance2d(here, &h3p.goal), best_d = 1.0e9f;
			long k;

			h3p.seam_place_since = h3p.goal_since, h3p.seam_place_kind = h3p.goal_kind, h3p.seam_place_index = h3p.goal_index;
			h3p.seam_place_valid = FALSE;
			for (k = 0; k < h3s.place_count; k++)
			{
				real_point3d p, ground;
				float d;

				p.x = h3s.places[k][0], p.y = h3s.places[k][1], p.z = h3s.places[k][2];
				d = play_distance2d(&p, &h3p.goal);
				if (d >= best_d || d > mine - 5.0f || fabsf(p.z - h3p.goal.z) > 25.0f)
					continue;
				if (play_ground(&p, &ground) == NONE || fabsf(ground.z - p.z) > 1.5f)
					continue;
				best_d = d, h3p.seam_place = ground, h3p.seam_place_valid = TRUE;
			}
			if (h3p.seam_place_valid)
				run_event("path", "the goal at %.1f %.1f %.1f is over no ground of the made BSP: walks first to the AI's place nearest it on this BSP, "
					"%.1f %.1f %.1f (%.1f units from it)", h3p.goal.x, h3p.goal.y, h3p.goal.z, h3p.seam_place.x, h3p.seam_place.y, h3p.seam_place.z, best_d);
		}
		if (h3p.seam_place_valid && play_distance2d(here, &h3p.seam_place) > 1.5f)
		{
			goal = h3p.seam_place;
			goal_surface = play_ground(&h3p.seam_place, &goal);
			h3p.sub = goal, h3p.sub_valid = TRUE, h3p.sub_volume = NONE;
		}
	}
	if (goal_surface == NONE && start_surface != NONE && !(HALO_ENV_TICK("HALO_H3_PLAY_SEAM_GOAL") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_SEAM_GOAL"))))
	{
		float dx = here->x - h3p.goal.x, dy = here->y - h3p.goal.y, dz = here->z - h3p.goal.z;
		float d = sqrtf(dx * dx + dy * dy);
		int k, steps = d > 2.0f ? (int)(d / 2.0f) : 1;

		for (k = 1; k <= steps && goal_surface == NONE; k++)
		{
			real_point3d p;
			float t = (float)k / (float)steps;

			p.x = h3p.goal.x + dx * t, p.y = h3p.goal.y + dy * t, p.z = h3p.goal.z + dz * t;
			goal_surface = play_ground(&p, &goal);
		}
		if (goal_surface != NONE && h3s.clock - h3p.seam_goal_logged >= 300)
		{
			h3p.seam_goal_logged = h3s.clock;
			run_event("path", "the goal at %.1f %.1f %.1f is over no ground of BSP %ld: searched to its ground nearest it, %.1f %.1f %.1f, then on",
				h3p.goal.x, h3p.goal.y, h3p.goal.z, h3_level_parts_installed(), goal.x, goal.y, goal.z);
		}
	}
	/* (one surface: straight there) */
	if (start_surface == NONE || goal_surface == NONE || start_surface == goal_surface)
		return;
	h3p.path_searches++;
	path_input_new(&input, 0.3f, FALSE, unit);
	path_input_set_start(&input, &start, start_surface);
	path_state_new(&input, &h3p_state, NULL);
	/* (as the bots search: a path to as near the goal as the search reaches -
	a long way is more surfaces than one search holds -, searched again from
	its end) */
	path_state_destination(&h3p_state, &goal, goal_surface, 1000.0f);
	{
		boolean found = path_state_find(&h3p_state);

		csmemset(&h3p.path, 0, sizeof(h3p.path));
		h3p.way_count = h3p.way_index = 0;
		if (path_state_build_path(&h3p_state, &h3p.path) && h3p.path.step_count > 0)
			h3p.path_valid = TRUE;
		else if (found || h3p_state.closest_node_index != NONE)
		{
			/* (the raw way: from the goal's surface's node - else the closest reached - back by the parents) */
			short node = path_node_from_hash_table(&h3p_state, goal_surface), k, n = 0;
			real_point3d reverse[64];

			if (node == NONE)
				node = h3p_state.closest_node_index;
			for (k = 0; node != NONE && node >= 0 && node < h3p_state.node_count && n < 64 && k < 1100; k++)
			{
				reverse[n++] = h3p_state.node_list[node].entry_point;
				node = h3p_state.node_list[node].parent_node_index;
			}
			for (k = 0; k < n; k++)
				h3p.way[k] = reverse[n - 1 - k];
			h3p.way_count = n;
			h3p.path_valid = n > 0;
			h3p.path_raw++;
		}
		if (!h3p.path_valid)
		{
			h3p.path_failures++;
			if (h3s.clock - h3p.path_logged >= 300)
			{
				h3p.path_logged = h3s.clock;
				run_event("path", "none from surface %ld (%.1f %.1f %.1f) to surface %ld (%.1f %.1f %.1f): find %d, %d nodes, heap %d, the closest %.1f units "
					"from the goal", start_surface, start.x, start.y, start.z, goal_surface, goal.x, goal.y, goal.z, (int)found, (int)h3p_state.node_count,
					(int)h3p_state.heap_count, (double)h3p_state.closest_distance);
			}
		}
	}
}

/* the waypoint walked to now */
static void play_waypoint(real_point3d const *here, real_point3d *waypoint)
{
	*waypoint = h3p.goal;
	if (h3p.sub_valid && !h3p.path_valid)
		*waypoint = h3p.sub;
	if (!h3p.path_valid)
		return;
	if (h3p.way_count > 0)
	{
		while (h3p.way_index < h3p.way_count && play_distance2d(here, &h3p.way[h3p.way_index]) < 0.8f)
			h3p.way_index++;
		if (h3p.way_index < h3p.way_count)
			*waypoint = h3p.way[h3p.way_index];
		else
			h3p.path_clock = -100000;
		return;
	}
	while (h3p.path.step_index < h3p.path.step_count &&
		play_distance2d(here, &h3p.path.steps[(int)h3p.path.step_index].point) < 0.8f)
	{
		h3p.path.step_index++;
	}
	if (h3p.path.step_index < h3p.path.step_count)
		*waypoint = h3p.path.steps[(int)h3p.path.step_index].point;
	else
		h3p.path_clock = -100000;  /* (the path's end: searched again) */
}

/* (a wait's vehicle seat test) the vehicle it names - a vehicle made here, NONE - and the seat's name ("" any) */
static long play_wait_vehicle(unsigned long datum, char *seat, size_t size, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;

	if (!e || depth > 12 || !expression_is_group(e))
		return NONE;
	function = group_function(e, &argument);
	if (function == _h3s_vehicle_test_seat)
	{
		long vehicle = vehicle_of_expression(argument, NULL);
		unsigned char const *v = expression_at(argument);
		unsigned char const *seat_e = v ? expression_at(expression_next(v)) : NULL;

		if (vehicle != NONE && vehicle_there(&h3sv.vehicles[vehicle]))
		{
			snprintf(seat, size, "%s", seat_e && (get16(seat_e + 6) & 0xFF) == H3S_EXPRESSION_VALUE && strcmp(expression_text(seat_e), "?") ?
				expression_text(seat_e) : "");
			return vehicle;
		}
	}
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
	{
		long found = play_wait_vehicle(argument, seat, size, depth + 1);

		if (found != NONE)
			return found;
	}
	return NONE;
}

/* (on 070 he walked to a Mongoose and sat in it from 442 s to the end for b1_stay_in_turret_0's wait - (vehicle_test_seat
(object_get_turret b1_watchtower_pod 0) ? cov_b1_watchtower/0), an Elite's seat in its turret, not his - while mission_waste
waited for him in vol_sd_begin. A vehicle wait is his when the unit it tests is the player (players, player0, (unit ..) of
him) or it is any_players_in_vehicle. HALO_H3_PLAY_AI_SEATS=1: any vehicle wait, as before) */
static boolean play_wait_player_vehicle(unsigned long datum, int depth)
{
	unsigned char const *e = expression_at(datum);
	unsigned long argument;
	short function;
	static int any = -1;

	if (any < 0)
		any = getenv("HALO_H3_PLAY_AI_SEATS") && atoi(getenv("HALO_H3_PLAY_AI_SEATS"));
	if (any)
		return wait_mentions_vehicle(datum, depth);
	if (!e || depth > 12 || !expression_is_group(e))
		return FALSE;
	function = group_function(e, &argument);
	if (function == _h3s_any_players_in_vehicle)
		return TRUE;
	if (function == _h3s_unit_in_vehicle || function == _h3s_vehicle_test_seat)
	{
		unsigned char const *unit = expression_at(argument);

		if (function == _h3s_vehicle_test_seat)
		{
			unit = unit ? expression_at(expression_next(unit)) : NULL;
			unit = unit ? expression_at(expression_next(unit)) : NULL;
		}
		return unit && expression_is_player(unit, 0);
	}
	for (; argument != 0xFFFFFFFFUL && expression_at(argument); argument = expression_next(expression_at(argument)))
	{
		if (play_wait_player_vehicle(argument, depth + 1))
			return TRUE;
	}
	return FALSE;
}

/* a vehicle's seat to walk to: its driver's seat when free, else the
nearest free one - the engine's entrance point of it (the player enters
from there: unit_find_nearby_seat) - FALSE none */
/* a vehicle's seat k held by a living AI unit (no player) */
static boolean play_seat_ai_held(long vehicle, short k)
{
	long occupant = unit_seat_occupant(vehicle, k);
	struct unit_datum *u = occupant != NONE ? (struct unit_datum *)object_try_and_get(occupant) : NULL;

	return u && u->unit.player_index == NONE && u->unit.actor_index != NONE;
}

static boolean play_seat_entrance(long unit, long vehicle, real_point3d const *here, real_point3d *at, short *chosen)
{
	extern char play_wanted_seat[32];
	struct unit_definition *definition;
	float best = 1.0e9f;
	short k;

	*chosen = NONE;
	/* (a dropship stand-in is scenery, no unit: no seats. The walker's vehicle goal on 010's Pelican read its
	definition as a unit's - tag_get's halt, the "freeze" seen in two 010 runs (gdb: halt_and_catch_fire
	from tag_get('unit') in play_seat_entrance, 403.5 s) */
	if (!object_try_and_get(vehicle) || !((1 << object_get(vehicle)->object.type) & _object_mask_unit))
		return FALSE;
	definition = unit_definition_get(object_get(vehicle)->definition_index);
	for (k = 0; k < definition->unit.seats.count; k++)
	{
		struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat);
		real_point3d entrance, position;
		float d;

		/* (a driver's seat an AI holds is still walked to - the press asks him out (the engine's eviction): 100's cell B
		Hornet pilots sit in hornet_d until the player comes; with the driver-first rule now a near-tie only,
		standing at the passenger's entry gave the passenger's seat) */
		if ((unit_seat_filled(vehicle, k) && !(TEST_FLAG(seat->flags, _unit_seat_driver_bit) && play_seat_ai_held(vehicle, k))) ||
			!seat->label[0] || !unit_get_seat_entrance_point(unit, vehicle, k, &entrance, &position, NULL))
			continue;
		/* (a Halo 3 seat is taken from inside its entry marker's radius and cone - stand there) */
		{
			extern boolean h3_gameplay_seat_entry_point(long, struct unit_seat const *, real_point3d *);

			h3_gameplay_seat_entry_point(vehicle, seat, &entrance);
		}
		d = sqrtf(distance_squared3d(&entrance, here)) - (TEST_FLAG(seat->flags, _unit_seat_driver_bit) ? 1000.0f : 0.0f) -
			(play_wanted_seat[0] && vehicle_seat_is(seat, play_wanted_seat) ? 5000.0f : 0.0f);
		if (d < best)
			best = d, *at = entrance, *chosen = k;
	}
	return *chosen != NONE;
}

/* the eye's line to a point is clear of the structure */
static boolean play_sees(real_point3d const *eye, real_point3d const *point, long ignore)
{
	struct collision_result collision;
	real_vector3d to;

	static int cover = -1;

	/* (Firefight: scenery and machines block his sight too - an ODST level's instanced geometry is scenery here, and the last
	of a wave stands behind it: he shot into it for minutes. HALO_H3_PLAY_SEE_COVER=0: the structure alone, as the campaign's) */
	if (cover < 0)
		cover = !(getenv("HALO_H3_PLAY_SEE_COVER") && !atoi(getenv("HALO_H3_PLAY_SEE_COVER")));
	vector_from_points3d(eye, point, &to);
	return !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		(cover && h3_survival_state()->on ? FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) : 0), eye, &to, ignore, &collision);
}

/* the nearest living enemy he sees within 40 units (NONE) */
static long play_enemy(long unit, real_point3d const *eye, real_point3d *at)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short team = object_get(unit)->object.owner_team_index;
	long best = NONE;
	float best_d = 40.0f * 40.0f;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float d;
		int k;

		if (iterator.index == unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			object->object.owner_team_index == CE_TEAM_PLAYER || object->object.owner_team_index == CE_TEAM_HUMAN ||
			!game_team_is_enemy(team, object->object.owner_team_index))
			continue;
		d = distance_squared3d(&object->object.bounding_sphere_center, eye);
		if (d >= best_d)
			continue;
		for (k = 0; k < 32 && h3p.enemy_given_up[k] != iterator.index; k++)
			;
		if (k < 32)
			continue;
		if (!play_sees(eye, &object->object.bounding_sphere_center, unit))
			continue;
		best = iterator.index, best_d = d;
		*at = object->object.bounding_sphere_center;
	}
	return best;
}

/* (Firefight) the nearest living enemy, seen or not (NONE): the last of a wave hides behind cover the walker's eye never clears,
while the scripts wait for the wave to thin out */
static long play_hunt_enemy(long unit, real_point3d const *eye, real_point3d *at)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short team = object_get(unit)->object.owner_team_index;
	long best = NONE;
	float best_d = 1e30f;

	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float d;

		if (iterator.index == unit || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			object->object.owner_team_index == CE_TEAM_PLAYER || object->object.owner_team_index == CE_TEAM_HUMAN ||
			!game_team_is_enemy(team, object->object.owner_team_index))
			continue;
		d = distance_squared3d(&object->object.bounding_sphere_center, eye);
		if (d >= best_d)
			continue;
		best = iterator.index, best_d = d;
		*at = object->object.position;
	}
	return best;
}

static void play_face(real_point3d const *eye, real_point3d const *point)
{
	real_vector3d direction;
	struct player_control *control = player_control_get(0);

	vector_from_points3d(eye, point, &direction);
	if (normalize3d(&direction) <= 0.0f || !valid_real_normal3d(&direction))
		return;
	control->desired_angles.yaw = (real)atan2(direction.j, direction.i);
	if (control->desired_angles.yaw < 0.0f)
		control->desired_angles.yaw += 2.0f * _pi;
	if (!(control->desired_angles.yaw >= 0.0f && control->desired_angles.yaw < 2.0f * _pi))
		control->desired_angles.yaw = 0.0f;
	control->desired_angles.pitch = (real)asin(PIN(direction.k, -0.98f, 0.98f));
}

/* what a ray ahead of him meets (for the stuck line) */
static void play_ahead(long unit, real_point3d const *here, real_point3d const *toward, char *out, size_t size)
{
	struct collision_result collision;
	real_point3d from = *here;
	real_vector3d to;
	float length;

	from.z += 0.5f;
	to.i = toward->x - here->x, to.j = toward->y - here->y, to.k = 0.0f;
	length = sqrtf(to.i * to.i + to.j * to.j);
	if (length < 0.01f)
	{
		snprintf(out, size, "nothing (at the goal's place)");
		return;
	}
	to.i *= 2.0f / length, to.j *= 2.0f / length;
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_objects_bipeds_bit) |
		FLAG(_collision_test_front_facing_surfaces_bit), &from, &to, unit, &collision))
	{
		snprintf(out, size, "nothing within 2 units ahead (a ledge, a step or no floor)");
		return;
	}
	if (collision.type == _collision_result_object && object_try_and_get(collision.object_index))
		snprintf(out, size, "the object %s at %.1f %.1f %.1f", tag_get_name(object_get(collision.object_index)->definition_index),
			collision.point.x, collision.point.y, collision.point.z);
	else
		snprintf(out, size, "the structure (surface %ld, material %d%s) at %.1f %.1f %.1f", collision.surface_index, (int)collision.material_index,
			collision.breakable_surface_index != 255 && collision.breakable_surface_index != 0 ? ", breakable" : "", collision.point.x, collision.point.y,
			collision.point.z);
	/* (how high it is: the lowest height over his feet at which the way ahead is clear for 1.5 units - under the jump's
	1.09 a jump takes it; and whether there is a floor past it) */
	{
		float height;
		size_t at = strlen(out);

		for (height = 0.2f; height <= 3.01f; height += 0.2f)
		{
			real_point3d up = *here;
			real_vector3d ahead = to;

			up.z += height;
			ahead.i *= 0.75f, ahead.j *= 0.75f;
			if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
				FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &up, &ahead, unit, &collision))
				break;
		}
		if (height <= 3.01f)
			snprintf(out + at, size - at, "; clear from %.1f over his feet", height);
		else
			snprintf(out + at, size - at, "; a wall over 3 units high");
	}
}

/* the living actors of a squad: the nearest's place (FALSE: none) */
static boolean play_squad_actor(long squad, real_point3d const *here, real_point3d *at)
{
	struct h3s_squad const *q = &h3s.squads[squad];
	struct data_iterator iterator;
	struct actor_datum *actor;
	float best = 1.0e12f;
	boolean found = FALSE;

	if (!q->placed || q->encounter == NONE)
		return FALSE;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *object;
		float d;

		if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != q->encounter || actor->meta.unit_index == NONE ||
			!(object = object_try_and_get(actor->meta.unit_index)) || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		/* (a rider's object.position is its seat's - a 040 goal "tank_a_cov_ghosts at
		0.0 0.0 0.0": its world place) */
		{
			real_point3d world;

			object_get_origin(actor->meta.unit_index, &world);
			d = distance_squared3d(&world, here);
			if (d < best)
				best = d, *at = world, found = TRUE;
		}
	}
	return found;
}

static boolean play_thread_waits(struct h3s_script const *t, long at_least)
{
	return t->running && t->pc >= 0 && t->pc < h3s.step_count && h3s.steps[t->pc].kind == _step_wait && t->waiting_since != NONE &&
		h3s.clock - t->waiting_since >= at_least && run_thread_counts(t);
}

/* the goal chosen: what the scripts wait for, nearest first */
static boolean teleport_switch(long bsp);

/* (a test: HALO_H3_PLAY_ROUTE="x y z; x y z; ..") the player placed at the first point 2 s in (its BSP
switched to as a script's teleport is), then walked through the others; "route: done" at the last. A seam, a door or a
lift walked as a person would, without the mission's own way there */
static boolean play_route(long unit, real_point3d const *here)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_PLAY_ROUTE");

	if (!setting || !setting[0] || h3p.route_done)
		return FALSE;
	if (!h3p.route_count)
	{
		char const *at = setting;

		while (*at && h3p.route_count < 16)
		{
			real_point3d *p = &h3p.route[h3p.route_count];

			if (sscanf(at, " %f %f %f", &p->x, &p->y, &p->z) != 3)
				break;
			h3p.route_count++;
			at = strchr(at, ';');
			if (!at)
				break;
			at++;
		}
		run_event("route", "%d points", (int)h3p.route_count);
		if (!h3p.route_count)
		{
			h3p.route_done = TRUE;
			return FALSE;
		}
	}
	if (!h3p.route_placed)
	{
		float p[3];
		long bsp;

		if (h3s.clock < 60)
			return TRUE;
		/* (HALO_H3_PLAY_ROUTE_ZONE_SET=n - the zone set switched to first, so a seam is walked with its far
		BSP loaded or not) */
		if (HALO_ENV_TICK("HALO_H3_PLAY_ROUTE_ZONE_SET"))
		{
			long z = atol(HALO_ENV_TICK("HALO_H3_PLAY_ROUTE_ZONE_SET"));

			if (z >= 0 && z < h3s.zone_set_count && z != h3s.zone_set)
				zone_set_switch(z, "the test route");
			run_event("route", "zone set %ld: BSPs %lx", h3s.zone_set, h3s.zone_set >= 0 ? h3s.zone_set_bsps[h3s.zone_set] : 0UL);
		}
		p[0] = h3p.route[0].x, p[1] = h3p.route[0].y, p[2] = h3p.route[0].z + 0.3f;
		bsp = h3_level_point_bsp(p, 0xFFFFFFFFUL);
		if (bsp != NONE && h3_level_parts_on() && bsp != h3_level_parts_installed())
			teleport_switch(bsp);
		object_set_position(unit, &h3p.route[0], NULL, NULL);
		h3p.route_placed = TRUE;
		h3p.route_index = 1;
		run_event("route", "the player placed at %.1f %.1f %.1f (structure BSP %ld)", h3p.route[0].x, h3p.route[0].y, h3p.route[0].z,
			h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp());
		return TRUE;
	}
	if (h3p.route_index < h3p.route_count && play_distance2d(here, &h3p.route[h3p.route_index]) < 1.2f &&
		fabsf(here->z - h3p.route[h3p.route_index].z) < 2.5f)
	{
		run_event("route", "point %d reached at %.1f %.1f %.1f", (int)h3p.route_index, here->x, here->y, here->z);
		h3p.route_index++;
	}
	if (h3p.route_index >= h3p.route_count)
	{
		h3p.route_done = TRUE;
		h3p.goal_kind = _play_goal_none;
		run_event("route", "done");
		return FALSE;
	}
	play_goal_set(_play_goal_point, h3p.route_index, &h3p.route[h3p.route_index], "the test route");
	return TRUE;
}

/* a living enemy squad the wait counts (ai_living_count, ai_task_count ..) that he can walk toward: the squad, its
actor's place in at; NONE none */
static long play_wait_enemies(struct h3s_script const *t, real_point3d const *here, real_point3d *at)
{
	unsigned long values[16];
	long count, k, squad;
	real_point3d where;
	struct scenario *scenario = global_scenario_get();

	count = wait_ai((unsigned long)h3s.steps[t->pc].a, values, 16, 0, 0);
	for (k = 0; k < count && scenario; k++)
	{
		for (squad = 0; squad < h3s.squad_count; squad++)
		{
			struct encounter_definition *encounter;

			if (!ai_value_names(values[k], squad) || squad_living(squad) < 1 || !play_squad_actor(squad, here, &where) ||
				h3s.squads[squad].encounter >= scenario->ai_encounters.count)
				continue;
			encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, h3s.squads[squad].encounter, struct encounter_definition);
			if (encounter->team_index == CE_TEAM_HUMAN || encounter->team_index == CE_TEAM_PLAYER)
				continue;
			if (at)
				*at = where;
			return squad;
		}
	}
	return NONE;
}

static long campaign_put_backs(void);
static void campaign_put_back_still(long unit);

/* a closed door within 4 units of him whose position group a powered control works: that control
(NONE), its place in at, the door's name in door */
static long play_door_control(real_point3d const *here, real_point3d *at, char const **door)
{
	long i, k, best = NONE;
	float best_d = 25.0f;

	for (i = 0; i < h3d.count; i++)
	{
		struct h3d_machine const *m = &h3d.machines[i];
		float dx = m->place[0] - here->x, dy = m->place[1] - here->y;

		if (m->type != 0 || m->position_group < 0 || DEVICE_OPENING(m) > 0.5f || sqrtf(dx * dx + dy * dy) > 4.0f || fabsf(m->place[2] - here->z) > 3.0f)
			continue;
		for (k = 0; k < h3dk.count; k++)
		{
			float cx = h3dk.c[k].place[0] - here->x, cy = h3dk.c[k].place[1] - here->y, d = sqrtf(cx * cx + cy * cy);

			if (h3dk.c[k].position_group != m->position_group || !devices_control_powered(k) || d >= best_d || h3s.clock - h3dk.c[k].last_use < 300)
				continue;
			/* (with the panels' front-side rule (h3_campaign_devices.inc), a control on his side of the door - in
			front of it -, and the place 0.7 units out in front of it as the goal) */
			if (control_front_sign(k) && (-cx * cosf(h3dk.c[k].yaw) - cy * sinf(h3dk.c[k].yaw)) * (float)control_front_sign(k) < -0.2f)
				continue;
			best = k, best_d = d;
			at->x = h3dk.c[k].place[0], at->y = h3dk.c[k].place[1], at->z = h3dk.c[k].place[2];
			if (control_front_sign(k))
				at->x += 0.7f * (float)control_front_sign(k) * cosf(h3dk.c[k].yaw), at->y += 0.7f * (float)control_front_sign(k) * sinf(h3dk.c[k].yaw);
			*door = m->name >= 0 && m->name < h3s.object_count ? h3s.objects[m->name].name : m->tag;
		}
	}
	return best;
}

static boolean play_newer_waits(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_PLAY_NEWER_WAITS") && !atoi(getenv("HALO_H3_PLAY_NEWER_WAITS")));
	return on != 0;
}

/* a boss fight under way: a scripted machine's stand-in shield (120's monitor_boss_device) still up, its boss
alive - that boss (NONE) */
static long play_boss(void)
{
	long i;

	for (i = 0; i < h3s.stand_in_count; i++)
	{
		long boss = h3s.stand_in[i].boss;

		if (boss != NONE && object_there(h3s.stand_in[i].name) && h3s.stand_in[i].logged >= 0.2f && object_try_and_get(boss) &&
			!TEST_FLAG(object_get(boss)->object.damage_flags, _object_dead_bit))
			return boss;
	}
	return NONE;
}

/* a thread waits 5 s or more for him in a vehicle while he is in none: the vehicle is chosen over an enemy goal -
on 010 he fought the dam's Brutes from 377 s to the forced wait at 498 s while 010_jungle_mission_won waited for him in the
Pelican (an enemy goal is re-chosen only once 10 s old, and each new enemy seen made it new) */
static boolean play_vehicle_waited(void)
{
	long i, player = local_player_get_player_index(0), unit = player != NONE ? player_get(player)->unit_index : NONE;

	if (unit == NONE || !object_try_and_get(unit) || object_get(unit)->object.parent_object_index != NONE ||
		(HALO_ENV_TICK("HALO_H3_PLAY_VEHICLE_FIRST") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_VEHICLE_FIRST"))))
		return FALSE;
	for (i = 0; i < h3s.script_count; i++)
		if (play_thread_waits(&h3s.scripts[i], 150) && play_wait_player_vehicle((unsigned long)h3s.steps[h3s.scripts[i].pc].a, 0) &&
			play_wait_vehicle((unsigned long)h3s.steps[h3s.scripts[i].pc].a, play_wanted_seat, sizeof(play_wanted_seat), 0) != NONE)
			return h3p.goal_kind != _play_goal_vehicle;
	return FALSE;
}

static void play_choose(long unit, real_point3d const *here)
{
	long i;
	char why[96];

	if (play_route(unit, here))
		return;

	/* (a vehicle a script waits on him in, 5 s on: the nearest made he can drive) */
	if (object_get(unit)->object.parent_object_index == NONE)
	{
		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];

			if (play_thread_waits(t, 150) && play_wait_player_vehicle((unsigned long)h3s.steps[t->pc].a, 0))
			{
				long vehicle = play_wait_vehicle((unsigned long)h3s.steps[t->pc].a, play_wanted_seat, sizeof(play_wanted_seat), 0);
				int g;

				if (vehicle != NONE)
					vehicle = h3sv.vehicles[vehicle].object;
				else
				{
					play_wanted_seat[0] = 0;
					vehicle = vehicle_nearest_drivable(here, 120.0f);
				}
				for (g = 0; g < 16 && vehicle != NONE; g++)
					if (h3p.vehicle_given_up[g] == vehicle)
						vehicle = NONE;
				/* (a vehicle over no ground within 6 units - 070's background Banshees, flying - is not walked to:
				on 070 he went between one and its trigger volume every 4 s for 450 s, which kept the stuck clock from
				ever running out. HALO_H3_PLAY_AIR_VEHICLES=1: walked to, as before) */
				/* (not a dropship stand-in - 010's dam Pelican hovers at mid02 beside the dam's edge, over no ground:
				a 010 run dropped it as a goal 1.5 s after choosing it; it is walked toward - the path's "nearest ground" rule - and
				boarded from the edge) */
				if (vehicle != NONE && !(HALO_ENV_TICK("HALO_H3_PLAY_AIR_VEHICLES") && atoi(HALO_ENV_TICK("HALO_H3_PLAY_AIR_VEHICLES"))) &&
					((1 << object_get(vehicle)->object.type) & _object_mask_unit))
				{
					real_point3d at, ground;

					object_get_origin(vehicle, &at);
					if (play_ground(&at, &ground) == NONE || at.z - ground.z > 6.0f)
						vehicle = NONE;
				}
				if (vehicle != NONE)
				{
					real_point3d at;

					object_get_origin(vehicle, &at);
					snprintf(why, sizeof(why), "which %s waits on him in", t->name);
					play_goal_set(_play_goal_vehicle, vehicle, &at, why);
					return;
				}
			}
		}
	}
	/* (a giant's engine a waiting script wants destroyed, 5 s on: the giant walked to and shot, as a player does) */
	if (h3sv.giant_count && giants_standing())
	{
		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];
			long k;

			if (!play_thread_waits(t, 150))
				continue;
			/* (or the giant's squad counted - 040's (<= (ai_living_count scarab) 0)) */
			if (!wait_mentions_function((unsigned long)h3s.steps[t->pc].a, _h3s_target_destroyed, 0))
			{
				unsigned long values[16];
				long count = wait_ai((unsigned long)h3s.steps[t->pc].a, values, 16, 0, 0), n, g;
				boolean names = FALSE;

				for (n = 0; n < count && !names; n++)
					for (g = 0; g < h3sv.vehicle_count && !names; g++)
						names = h3sv.vehicles[g].live && h3sv.vehicles[g].palette >= H3SV_GIANT_FIRST && h3sv.vehicles[g].squad != NONE &&
							ai_value_names(values[n], h3sv.vehicles[g].squad);
				if (!names || (HALO_ENV_TICK("HALO_H3_GIANT_DEAD") && !atoi(HALO_ENV_TICK("HALO_H3_GIANT_DEAD"))))
					continue;
			}
			for (k = 0; k < h3sv.vehicle_count; k++)
			{
				struct h3sv_vehicle const *v = &h3sv.vehicles[k];
				real_point3d at;

				if (!v->live || v->palette < H3SV_GIANT_FIRST || v->gs.destroyed)
					continue;
				at.x = v->position[0], at.y = v->position[1], at.z = v->position[2];
				snprintf(why, sizeof(why), "whose engine %s waits to be destroyed", t->name);
				play_goal_set(_play_goal_giant, k, &at, why);
				return;
			}
		}
	}
	/* (a device goal still waited on is kept 30 s, as a volume goal is - on 070 he went between
	bb_player_door (070vd_scarab_over_wall_intro) and vol_abb_spawn_base every 1.5-6 s from 1774 s to the end, so neither
	was reached, assisted or given up. HALO_H3_PLAY_DEVICE_KEEP=0: not kept, as before) */
	if (h3p.goal_kind == _play_goal_device && h3s.clock >= h3p.goal_since && h3s.clock - h3p.goal_since < 900 &&
		!(HALO_ENV_TICK("HALO_H3_PLAY_DEVICE_KEEP") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_DEVICE_KEEP"))))
	{
		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];

			if (play_thread_waits(t, 0) && wait_device((unsigned long)h3s.steps[t->pc].a, h3p.device_given_up, 0) == h3p.goal_index)
				return;
		}
	}
	/* (a squad goal - enemies a thread waits to be few - kept 30 s while that squad lives, as a volume goal
	is: on 020 he went between hangar_a_cov_phantom01_drop_a and loop01_return_start_trig every 1.5-4.5 s from 543 s on (the
	fight-first rule drops the volume within 20 units of it, the squad goal was never kept), and neither was reached or
	assisted. HALO_H3_PLAY_SQUAD_KEEP=0: not kept, as before) */
	if (h3p.goal_kind == _play_goal_squad && h3s.clock >= h3p.goal_since && h3s.clock - h3p.goal_since < 900 &&
		h3p.goal_index >= 0 && h3p.goal_index < h3s.squad_count && squad_living(h3p.goal_index) > 0 &&
		!(HALO_ENV_TICK("HALO_H3_PLAY_SQUAD_KEEP") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_SQUAD_KEEP"))))
		return;
	/* (a trigger volume a waiting script tests him in: an encounter's own before the main thread's) */
	{
		long best = NONE, by = NONE, kept_by = NONE;
		float best_score = 0.0f;
		static int keep = -1;

		int pass;

		if (keep < 0)
			keep = getenv("HALO_H3_PLAY_GOAL_KEEP") ? (atoi(getenv("HALO_H3_PLAY_GOAL_KEEP")) == 1 ? 30 : atoi(getenv("HALO_H3_PLAY_GOAL_KEEP"))) : 30;
		/* (pass 1 the zone-set waits' volumes, only when no plain volume wait gave a goal) */
		for (pass = 0; pass < 2 && best == NONE; pass++)
		for (wait_volume_zone_sets = pass == 1, i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];
			long volume;
			real_point3d middle;
			float score;

			if (!play_thread_waits(t, 0))
				continue;
			volume = wait_volume((unsigned long)h3s.steps[t->pc].a, h3p.volume_given_up, 0);
			if (volume == NONE || strstr(h3s.volumes[volume].name, "out_of_bounds") || strstr(h3s.volumes[volume].name, "kill") ||
				strstr(h3s.volumes[volume].name, "oob") || player_in_volume(volume))
				continue;
			if (h3p.goal_kind == _play_goal_volume && volume == h3p.goal_index)
				kept_by = i;
			volume_centre(volume, 0.5f, &middle);
			/* (a wait on the volume and on enemy squads being few - 030's sc_drive_dialog_tether: (and (= (ai_task_count
			obj_drive_cov/main_gate) 0) (volume_test_players tv_drive_vista)) - with him within 20 units of it and those squads
			alive: the squads first (he stood 13 units off the volume for 400 s). HALO_H3_PLAY_FIGHT_FIRST=0: as before) */
			if (play_thread_waits(t, 240) && distance_squared3d(&middle, here) < 20.0f * 20.0f && play_wait_enemies(t, here, NULL) != NONE &&
				!(HALO_ENV_TICK("HALO_H3_PLAY_FIGHT_FIRST") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_FIGHT_FIRST"))))
				continue;
			score = sqrtf(distance_squared3d(&middle, here)) + (t->type == 0 ? 100000.0f : 0.0f);
			/* (a wait's age counts against it - 0.2 units a second waited: on 100 he, at 711 s, went back 210 units to
			the beach's vol_beach_banshee_fight (waited since 231 s) from lock A, where lock_a_nav_button waited for the tower's
			switch. HALO_H3_PLAY_NEWER_WAITS=0: by distance alone, as before) */
			if (play_newer_waits() && t->waiting_since != NONE && h3s.clock > t->waiting_since)
				score += 0.2f * (float)(h3s.clock - t->waiting_since) / 30.0f;
			if (best == NONE || score < best_score)
				best = volume, best_score = score, by = i;
		}
		wait_volume_zone_sets = FALSE;
		/* (a volume goal still waited for is kept 10 s - on 030 he went between tv_drive_vista and tv_drive_oc4 every
		1.5 s from 285 s to 405 s (the fight-first rule took vista out within 20 units of it, back in beyond), so the headway
		clock never ran out and nothing was reached: 120 s and a forced wait. HALO_H3_PLAY_GOAL_KEEP=0: as before) */
		/* (on 100 he went between vol_patha_flyby and vol_beach_banshee_fight every 10.5 s
		from 603 s to 900 s - each keep ran out before the 25 s headway clock could. Kept 30 s now, past that clock, so a goal
		not reached gets its assist or is given up. HALO_H3_PLAY_GOAL_KEEP=10: 10 s, as before) */
		if (keep && kept_by != NONE && best != h3p.goal_index && h3s.clock >= h3p.goal_since && h3s.clock - h3p.goal_since < 30 * keep)
			best = h3p.goal_index, by = kept_by;
		/* (a door or switch a thread began waiting on a minute or more after the chosen volume's: the device
		first - below) */
		if (best != NONE && play_newer_waits())
		{
			for (i = 0; i < h3s.script_count && best != NONE; i++)
			{
				struct h3s_script const *t = &h3s.scripts[i];

				if (play_thread_waits(t, 150) && t->waiting_since > h3s.scripts[by].waiting_since + 1800 &&
					wait_device((unsigned long)h3s.steps[t->pc].a, h3p.device_given_up, 0) != NONE)
					best = NONE;
			}
		}
		/* (a volume well over him - 6 units or more - within 30 units across of a platform (an elevator) another
		thread waits on to move: the platform first. On 100 he walked from tower 1's lift at lock A to vol_lock_a02_init, 17
		units up the lift's shaft, while lock_a_elevator_control waited for tower1_elevator to move, and was assisted up it;
		on 040 he walked under the crane to vol_scarab_crane_left (24 units from crane_elevator_left, along the crane's arm) while
		crane_ctrl waited for the crane's lift. HALO_H3_PLAY_LIFT_FIRST=0: as before) */
		if (best != NONE && !(HALO_ENV_TICK("HALO_H3_PLAY_LIFT_FIRST") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_LIFT_FIRST"))))
		{
			real_point3d middle;

			volume_centre(best, 0.5f, &middle);
			for (i = 0; i < h3s.script_count && best != NONE && middle.z > here->z + 6.0f; i++)
			{
				struct h3s_script const *t = &h3s.scripts[i];
				long device, m;

				if (!play_thread_waits(t, 150) || (device = wait_device((unsigned long)h3s.steps[t->pc].a, h3p.device_given_up, 0)) == NONE)
					continue;
				for (m = 0; m < h3d.count; m++)
				{
					float dx = h3d.machines[m].place[0] - middle.x, dy = h3d.machines[m].place[1] - middle.y;

					if (h3d.machines[m].name == device && h3d.machines[m].type == 1 && dx * dx + dy * dy < 30.0f * 30.0f)
					{
						if (h3p.goal_kind != _play_goal_device || h3p.goal_index != device)
							run_event("goal", "%s is %.0f units over him, up %s's shaft, which %s waits on: the lift first", h3s.volumes[best].name,
								middle.z - here->z, h3s.objects[device].name, t->name);
						best = NONE;
						break;
					}
				}
			}
		}
		if (best != NONE)
		{
			real_point3d middle;

			volume_centre(best, 0.3f, &middle);
			snprintf(why, sizeof(why), "which %s waits for", h3s.scripts[by].name);
			play_goal_set(_play_goal_volume, best, &middle, why);
			return;
		}
	}
	/* (a door or switch whose position a waiting script tests, 5 s on) */
	for (i = 0; i < h3s.script_count; i++)
	{
		struct h3s_script const *t = &h3s.scripts[i];
		long device;
		real_point3d at;

		if (!play_thread_waits(t, 150))
			continue;
		device = wait_device((unsigned long)h3s.steps[t->pc].a, h3p.device_given_up, 0);
		if (device == NONE)
			continue;
		at.x = h3s.objects[device].position[0], at.y = h3s.objects[device].position[1], at.z = h3s.objects[device].position[2];
		/* (a control - its front-side rule -: the place 0.7 units out in front of it; a machine worked by a
		powered control of its position group - 100's tower1_elevator, lock_a_elevator_control waits for it to move: a 100 run
		stood at the lift -: that control, the nearest, the same way. The control is faced) */
		{
			long k, best = NONE, m;
			float best_d = 1.0e9f;
			short group = -1;

			for (m = 0; h3s.objects[device].type == 7 && m < h3d.count; m++)
				if (h3d.machines[m].name == device)
					group = h3d.machines[m].position_group;
			for (k = 0; k < h3dk.count; k++)
			{
				float cx = h3dk.c[k].place[0] - here->x, cy = h3dk.c[k].place[1] - here->y, cz = h3dk.c[k].place[2] - here->z;
				float d = cx * cx + cy * cy + cz * cz;

				if ((h3dk.c[k].name == device || (group >= 0 && h3dk.c[k].position_group == group && devices_control_powered(k))) && d < best_d)
					best = k, best_d = d;
			}
			h3p.goal_face = at;
			if (best != NONE && (h3s.objects[device].type == 8 || group >= 0))
			{
				at.x = h3dk.c[best].place[0], at.y = h3dk.c[best].place[1], at.z = h3dk.c[best].place[2];
				h3p.goal_face = at;
				if (control_front_sign(best))
					at.x += 0.7f * (float)control_front_sign(best) * cosf(h3dk.c[best].yaw), at.y += 0.7f * (float)control_front_sign(best) * sinf(h3dk.c[best].yaw);
				/* (a platform's control that rides on it - 100's tower1_eleswitch_bottom, 0.5 units from tower1_elevator's
				place -: the goal is the platform itself, stood on, so the press takes him up with it. A 100 run pressed it from the
				floor 2.4 units under the lift and it went up and came back down without him. HALO_H3_PLAY_RIDE=0: as before) */
				for (m = 0; m < h3d.count; m++)
				{
					struct h3d_machine const *machine = &h3d.machines[m];
					float dx = machine->place[0] - h3dk.c[best].place[0], dy = machine->place[1] - h3dk.c[best].place[1];

					if (machine->name == device && machine->type == 1 && dx * dx + dy * dy < 2.5f * 2.5f &&
						fabsf(machine->place[2] - h3dk.c[best].place[2]) < 2.0f && !(HALO_ENV_TICK("HALO_H3_PLAY_RIDE") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_RIDE"))))
					{
						at.x = machine->place[0], at.y = machine->place[1], at.z = machine->place[2] + 0.1f;
						break;
					}
				}
			}
		}
		snprintf(why, sizeof(why), "whose position %s waits for", t->name);
		play_goal_set(_play_goal_device, device, &at, why);
		/* (a platform's: ridden once it moves - below) */
		{
			long m;

			for (m = 0; m < h3d.count; m++)
				if (h3d.machines[m].name == device && h3d.machines[m].type == 1 && h3p.lift_machine != m + 1)
				{
					h3p.lift_machine = m + 1;
					h3p.lift_since = h3s.clock;
					h3p.lift_position = h3d.machines[m].position;
				}
		}
		return;
	}
	/* (the enemy squads a script waits to be few, 8 s on: toward the nearest of them) */
	for (i = 0; i < h3s.script_count; i++)
	{
		struct h3s_script const *t = &h3s.scripts[i];
		unsigned long values[16];
		long count, k, squad;

		if (!play_thread_waits(t, 240))
			continue;
		count = wait_ai((unsigned long)h3s.steps[t->pc].a, values, 16, 0, 0);
		for (k = 0; k < count; k++)
		{
			for (squad = 0; squad < h3s.squad_count; squad++)
			{
				real_point3d at;

				if (!ai_value_names(values[k], squad) || squad_living(squad) < 1 || !play_squad_actor(squad, here, &at))
					continue;
				{
					struct scenario *scenario = global_scenario_get();
					struct encounter_definition *encounter;

					if (!scenario || h3s.squads[squad].encounter >= scenario->ai_encounters.count)
						continue;
					encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, h3s.squads[squad].encounter, struct encounter_definition);
					if (encounter->team_index == CE_TEAM_HUMAN || encounter->team_index == CE_TEAM_PLAYER)
						continue;
				}
				snprintf(why, sizeof(why), "which %s waits to be few", t->name);
				play_goal_set(_play_goal_squad, squad, &at, why);
				return;
			}
		}
	}
	if (h3p.goal_kind != _play_goal_none && h3p.goal_kind != _play_goal_enemy)
		run_event("goal", "none (nothing he can walk to is waited for)");
	h3p.goal_kind = _play_goal_none;
}

/* a goal given up: not walked to again in this mission */
static void play_give_up(char const *why)
{
	if (h3p.goal_kind == _play_goal_volume)
		h3p.volume_given_up[h3p.goal_index] = TRUE;
	else if (h3p.goal_kind == _play_goal_device)
		h3p.device_given_up[h3p.goal_index] = TRUE;
	else if (h3p.goal_kind == _play_goal_enemy)
		h3p.enemy_given_up[h3p.enemy_given_up_next++ % 32] = h3p.goal_index;
	else if (h3p.goal_kind == _play_goal_vehicle)
		h3p.vehicle_given_up[h3p.vehicle_given_up_next++ % 16] = h3p.goal_index;
	else if (h3p.goal_kind == _play_goal_point)
	{
		h3p.route_done = TRUE;
		run_event("route", "failed: point %d not reached (%s)", (int)h3p.route_index, why);
	}
	h3p.gave_up++;
	run_event("stuck", "gave up the %s goal (%s)", play_goal_names[h3p.goal_kind], why);
	h3p.goal_kind = _play_goal_none;
	h3p.path_valid = FALSE;
}

/* a forced wait's detail: for a kill or task count, the living actors of those squads - where,
how far from the player, whether a path from him to them is found -; for a zone set wait, the zone sets' trigger volumes the
player has entered and those he has not */
static void play_forced_detail(unsigned long datum, real_point3d const *here)
{
	unsigned long values[8];
	long count = wait_ai(datum, values, 8, 0, 0), listed = 0, alive = 0, q, v;

	if (count > 0)
	{
		struct data_iterator iterator;
		struct actor_datum *actor;

		data_iterator_new(&iterator, actor_data);
		while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
		{
			short encounter = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index);
			struct object_datum *body = actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;
			boolean named = FALSE;
			long which = NONE;

			for (q = 0; q < h3s.squad_count && !named; q++)
				if (h3s.squads[q].encounter == encounter && h3s.squads[q].placed)
					for (v = 0; v < count && !named; v++)
						if ((named = ai_value_names(values[v], q)) != FALSE)
							which = q;
			if (!named || !body || TEST_FLAG(body->object.damage_flags, _object_dead_bit))
				continue;
			alive++;
			if (listed < 8)
			{
				real_point3d from, to;
				long from_surface = play_ground(here, &from), to_surface = play_ground(&body->object.position, &to);
				boolean path = FALSE;

				if (from_surface != NONE && to_surface != NONE)
				{
					static struct path_state state;
					struct path_input input;
					long unit = player_get(local_player_get_player_index(0))->unit_index;

					path_input_new(&input, 0.3f, FALSE, unit);
					path_input_set_start(&input, &from, from_surface);
					path_state_new(&input, &state, NULL);
					path_state_destination(&state, &to, to_surface, 1000.0f);
					path = from_surface == to_surface || path_state_find(&state);
				}
				run_event("forced", "  %s %s at %.1f %.1f %.1f, %.1f units from the player, %s, path %s", which != NONE ? h3s.squads[which].name : "?",
					tag_get_name(body->definition_index), body->object.position.x, body->object.position.y, body->object.position.z,
					sqrtf(distance_squared3d(&body->object.position, here)), body->object.location.cluster_index != NONE ? "in the made BSP" :
					"outside the made BSP", path ? "found" : from_surface == NONE || to_surface == NONE ? "not searched (no ground)" : "none");
				listed++;
			}
		}
		run_event("forced", "  %ld living actors of its squads", alive);
		/* (040's button_pusher01 was forced with "0 living actors" while its count held: the count's own view, a
		squad at a time - its encounter's living count, a vehicles' squad's vehicles) */
		{
			char line[400];
			size_t at = 0;

			line[0] = 0;
			for (q = 0; q < h3s.squad_count && at < sizeof(line) - 80; q++)
			{
				long n;

				for (v = 0; v < count && !ai_value_names(values[v], q); v++)
					;
				if (v == count)
					continue;
				n = h3s.squads[q].vehicles && vehicles_squad_known(q) ? vehicles_squad_count(q) : h3s.squads[q].vehicles ? -1 : squad_living(q);
				if (n != 0)
					at += (size_t)snprintf(line + at, sizeof(line) - at, " %s:%ld%s%s", h3s.squads[q].name, n, h3s.squads[q].vehicles ? "(vehicles)" : "",
						h3s.squads[q].placed ? "" : "(not placed)");
			}
			run_event("forced", "  the count's squads not at 0:%s", line[0] ? line : " none");
		}
	}
	if (wait_mentions_function(datum, _h3s_current_zone_set, 0))
	{
		char in[400], out[400];
		size_t a = 0, b = 0;
		long k;

		in[0] = out[0] = 0;
		for (k = 0; k < h3s.zone_set_volume_count; k++)
		{
			long volume = h3s.zone_set_volumes[k].volume;
			char const *name = volume >= 0 && volume < h3s.volume_count ? h3s.volumes[volume].name : "?";

			if (h3s.zone_set_volumes[k].ever && a < sizeof(in) - 64)
				a += (size_t)snprintf(in + a, sizeof(in) - a, " %s(->%d)", name, (int)h3s.zone_set_volumes[k].zone_set);
			else if (!h3s.zone_set_volumes[k].ever && b < sizeof(out) - 64)
				b += (size_t)snprintf(out + b, sizeof(out) - b, " %s(->%d)", name, (int)h3s.zone_set_volumes[k].zone_set);
		}
		run_event("forced", "  zone set now %ld; its trigger volumes entered:%s; not entered:%s", h3s.zone_set, in, out);
	}
}

/* nothing in the scripts moved for a while: each waiting encounter thread */
static void play_stall_log(real_point3d const *here)
{
	long i, listed = 0;

	h3p.stalls++;
	run_event("stall", "#%ld: no script moved for %ld s; the player at %.1f %.1f %.1f (BSP %ld, zone set %ld %s), goal %s %s", h3p.stalls,
		h3p.stall_seconds, here->x, here->y, here->z, h3_level_made_bsp(), h3s.zone_set,
		h3s.zone_set != NONE ? h3s.zone_set_names[h3s.zone_set] : "", play_goal_names[h3p.goal_kind], h3p.goal_why);
	for (i = 0; i < h3s.script_count && listed < 24; i++)
	{
		struct h3s_script const *t = &h3s.scripts[i];
		char text[260];
		float value = 0.0f;
		boolean known;
		char const *what;
		long before = h3s_frame_script;

		if (!play_thread_waits(t, 0))
			continue;
		h3s_frame_script = i;
		known = evaluate((unsigned long)h3s.steps[t->pc].a, &value, 0);
		what = known ? NULL : unknown_name((unsigned long)h3s.steps[t->pc].a, 0);
		expression_print((unsigned long)h3s.steps[t->pc].a, text, sizeof(text), 0);
		h3s_frame_script = before;
		run_event("stall", "#%ld   %s (%s) waits since %.0f s: %s = %s%s", h3p.stalls, t->name, t->type == 0 ? "startup" : "thread",
			(double)t->waiting_since / 30.0, text, known ? (value != 0.0f ? "true" : "false") : "not known: ", known ? "" : what ? what : "a value");
		listed++;
	}
}


/* (play mode, every 30 s of the mission) the AI's census - an "AI
sanity" check: per side, the living actors by their action, those that sought
cover, berserked, threw grenades (a unit's grenade count down while it
lives), and how near the allies keep to the player ("h3 run: ai: ..") */
#define PLAY_AI_SLOTS 1024
static signed char play_ai_grenades[PLAY_AI_SLOTS];
static long play_ai_unit[PLAY_AI_SLOTS];

/* (every half second) the grenades in the air: a projectile whose tag is a grenade's, new since the last look, counted on
its thrower's side - this engine's actors have unlimited grenades (actor_has_unlimited_grenades), so their counts never go
down and only the projectiles show a throw */
static long play_grenade_seen[64];
static int play_grenade_seen_next;
static long play_grenades_by_side[2];

static void play_grenade_watch(long unit)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short our_team = object_get(unit)->object.owner_team_index;

	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *owner;
		int k;

		if (!strstr(tag_get_name(object->definition_index), "grenade") || object->object.owner_object_index == NONE ||
			object->object.owner_object_index == unit || !(owner = object_try_and_get(object->object.owner_object_index)))
			continue;
		for (k = 0; k < 64 && play_grenade_seen[k] != iterator.index; k++)
			;
		if (k < 64)
			continue;
		play_grenade_seen[play_grenade_seen_next++ % 64] = iterator.index;
		play_grenades_by_side[game_team_is_enemy(our_team, owner->object.owner_team_index) ? 0 : 1]++;
	}
}

static void play_ai_census(long unit, real_point3d const *here)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	short our_team = object_get(unit)->object.owner_team_index;
	long side_count[2] = { 0, 0 }, actions[2][NUMBER_OF_ACTOR_ACTIONS], cover[2] = { 0, 0 }, berserk[2] = { 0, 0 }, thrown[2] = { 0, 0 };
	long near_player[2] = { 0, 0 }, active[2] = { 0, 0 }, combat[2] = { 0, 0 }, carrying[2] = { 0, 0 };
	float distance[2] = { 0.0f, 0.0f };
	char kinds[2][120] = { "", "" };
	long now = (long)game_time_get();
	static long thrown_total[2];
	int side, k;

	memset(actions, 0, sizeof(actions));
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *object;
		long slot = iterator.absolute_index % PLAY_AI_SLOTS;
		int grenades = 0;
		short g;

		if (actor->meta.unit_index == NONE || !(object = object_try_and_get(actor->meta.unit_index)) ||
			TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.type != _object_type_biped)
			continue;
		side = game_team_is_enemy(our_team, object->object.owner_team_index) ? 0 : 1;
		side_count[side]++;
		/* (the kinds on each side, the first few) */
		{
			char const *name = tag_get_name(object->definition_index);

			name = strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
			if (!strstr(kinds[side], name) && strlen(kinds[side]) + strlen(name) + 2 < sizeof(kinds[side]))
			{
				strcat(kinds[side], " ");
				strcat(kinds[side], name);
			}
		}
		if (actor->state.action >= 0 && actor->state.action < NUMBER_OF_ACTOR_ACTIONS)
			actions[side][actor->state.action]++;
		active[side] += actor->meta.active;
		combat[side] += actor->state.combat_status >= 3;
		if ((actor->emotions.last_defensive_cover_seeking_time > 0 && actor->emotions.last_defensive_cover_seeking_time > now - 900) ||
			(actor->emotions.last_active_cover_seeking_time > 0 && actor->emotions.last_active_cover_seeking_time > now - 900))
			cover[side]++;
		berserk[side] += actor->emotions.berserk;
		{
			float d = sqrtf(distance_squared3d(&object->object.position, here));

			distance[side] += d;
			near_player[side] += d < 15.0f;
		}
		for (g = 0; g < NUMBER_OF_UNIT_GRENADE_TYPES; g++)
			grenades += ((struct unit_datum *)object)->unit.grenade_counts[g];
		carrying[side] += grenades > 0;
		if (play_ai_unit[slot] == actor->meta.unit_index && grenades < play_ai_grenades[slot])
			thrown[side] += play_ai_grenades[slot] - grenades;
		play_ai_unit[slot] = actor->meta.unit_index;
		play_ai_grenades[slot] = (signed char)grenades;
	}
	for (side = 0; side < 2; side++)
	{
		static long play_grenades_reported_store[2];
		long *play_grenades_reported = play_grenades_reported_store;
		char text[400];
		size_t at = 0;
		static char const *const names[NUMBER_OF_ACTOR_ACTIONS] = { "none", "sleep", "alert", "fight", "flee", "uncover", "guard", "search",
			"wait", "vehicle", "charge", "obey", "converse", "avoid" };

		thrown_total[side] += thrown[side];
		text[0] = 0;
		for (k = 0; k < NUMBER_OF_ACTOR_ACTIONS; k++)
			if (actions[side][k])
				at += (size_t)snprintf(text + at, sizeof(text) - at, " %s %ld", names[k], actions[side][k]);
		if (side_count[side])
			run_event("ai", "%s: %ld alive (%ld active, %ld in combat):%s; sought cover %ld, berserk %ld, grenades in the air %ld (mission %ld; %ld carry some); "
				"%ld within 15 units of the player, mean %.0f units; kinds:%s", side ? "allies" : "enemies", side_count[side], active[side], combat[side], text,
				cover[side], berserk[side], play_grenades_by_side[side] - play_grenades_reported[side], play_grenades_by_side[side], carrying[side], near_player[side], distance[side] / (float)side_count[side], kinds[side]);
		play_grenades_reported[side] = play_grenades_by_side[side];
	}
}

/* (each death of the player counted - what follows says whether it went back to a checkpoint or began the
mission again. Watched each tick before the harness's unit check - a dead player's unit is NONE at once, and earlier
mortal runs logged no death line of the harness at all; the place is where he last stood alive) */
static void play_death_watch(long unit)
{
	struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;
	boolean dead = !object || TEST_FLAG(object->object.damage_flags, _object_dead_bit);
	real_point3d here;

	if (!h3p.on || strcmp(h3p.map, h3s.map) || h3s.switching)
		return;
	/* (h3_campaign_update returns before the harness while no player stands in the level - a dead player's unit
	is gone at once, so the dead tick was never seen here and a mortal run logged no death line (six on 010). A revert since
	the last tick he was seen alive is his death) */
	if (h3p.alive_seen && !h3p.was_dead && h3p.reverts_seen != game_state_port_revert_count())
		dead = TRUE;
	if (h3p.reverts_seen != game_state_port_revert_count())
		h3p.revert_time = (long)game_time_get();
	h3p.reverts_seen = game_state_port_revert_count();
	if (!dead)
	{
		object_get_origin(unit, &here);
		h3p.last_alive = here;
		h3p.alive_seen = TRUE;
		h3p.z_ring[h3p.z_ring_count++ % 64] = here.z;
		h3p.was_dead = FALSE;
		{
			struct unit_datum *u = unit_get(unit);
			long a;

			for (a = 0; a < MAXIMUM_ATTACKERS_PER_UNIT; a++)
			{
				h3p.attackers[a] = u->unit.attackers[a];
				h3p.attacker_kind[a] = u->unit.attackers[a].object_index != NONE && object_try_and_get(u->unit.attackers[a].object_index) ?
					object_get(u->unit.attackers[a].object_index)->definition_index : NONE;
			}
			h3p.last_body = u->object.body_vitality, h3p.last_shield = u->object.shield_vitality;
			h3p.alive_time = (long)game_time_get();
		}
		return;
	}
	here = h3p.last_alive;
	if (h3p.alive_seen && !h3p.was_dead)
	{
		float top = here.z;
		long k, n = h3p.z_ring_count < 60 ? h3p.z_ring_count : 60;
		long cp = h3s.checkpoint.taken ? h3s.checkpoint.tick : -1L;

		for (k = 0; k < n; k++)
			if (h3p.z_ring[(h3p.z_ring_count - 1 - k) % 64] > top)
				top = h3p.z_ring[(h3p.z_ring_count - 1 - k) % 64];
		h3p.deaths++;
		run_event("death", "#%ld: the player died at %.1f %.1f %.1f (structure BSP %ld; the last checkpoint: game tick %ld in BSP %ld; dropped %.1f "
			"in the last 2 s)", h3p.deaths, here.x, here.y, here.z, h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp(), cp,
			h3s.checkpoint.taken ? h3s.checkpoint.bsp : -1L, top - here.z);
		/* (who hurt him last - the unit's attackers as last seen alive: kind, damage, how long before) */
		{
			char text[400];
			int used = 0;
			long a;

			text[0] = 0;
			for (a = 0; a < MAXIMUM_ATTACKERS_PER_UNIT && used < 340; a++)
			{
				if ((h3p.attackers[a].object_index == NONE && h3p.attackers[a].damage_inflicted <= 0.0f) ||
					(long)h3p.attackers[a].game_time_stamp < h3p.revert_time || (long)h3p.attackers[a].game_time_stamp > h3p.alive_time)
					continue;
				used += snprintf(text + used, sizeof(text) - used, " %s %.2f (%.1f s before)", h3p.attacker_kind[a] != NONE ?
					tag_get_name(h3p.attacker_kind[a]) : "(none)", h3p.attackers[a].damage_inflicted,
					(h3p.alive_time - (long)h3p.attackers[a].game_time_stamp) / 30.0f);
			}
			run_event("attackers", "death #%ld: last seen alive with body %.2f shield %.2f; his attackers:%s", h3p.deaths, h3p.last_body, h3p.last_shield,
				used ? text : " none");
		}
		if (h3p.loop_count && cp == h3p.loop_checkpoint && play_distance2d(&here, &h3p.loop_place) < 5.0f)
			h3p.loop_count++;
		else
		{
			h3p.loop_count = 1;
			h3p.loop_checkpoint = cp;
			h3p.loop_place = here;
		}
		if (h3p.loop_count >= 3 && !(HALO_ENV_TICK("HALO_H3_PLAY_DEATH_LOOP") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_DEATH_LOOP"))))
		{
			run_event("death", "death loop: %ld deaths within 5 units of %.1f %.1f %.1f from the checkpoint of game tick %ld - the run ends",
				h3p.loop_count, h3p.loop_place.x, h3p.loop_place.y, h3p.loop_place.z, cp);
			run_summary("death loop");
		}
	}
	h3p.was_dead = TRUE;
}

/* (on 050, gs_lb_kill_player - (sleep_until (volume_test_players volume_lakebed_b) 1) then
unit_kill of him - killed the walker 8 times from one checkpoint: the lakebed floor is the scripts' own kill volume, not a
kill trigger the edge guard knew. A point in the volume a waiting script named "..kill_player.." waits on is as one in a kill
volume to him) */
static boolean play_script_killed(real_point3d const *point)
{
	static unsigned char none[H3S_MAXIMUM_VOLUMES];
	long i;

	for (i = 0; i < h3s.script_count; i++)
	{
		struct h3s_script const *t = &h3s.scripts[i];
		long volume;

		if (!strstr(t->name, "kill_player") || !play_thread_waits(t, 0))
			continue;
		volume = wait_volume((unsigned long)h3s.steps[t->pc].a, none, 0);
		if (volume != NONE && volume_holds(volume, point))
			return TRUE;
	}
	return FALSE;
}

/* whether a step along yaw is blocked within reach at a height over his feet: structure or an object (not
himself); what blocked it in *object (NONE: the structure) */
static boolean play_blocked(long unit, real_point3d const *here, float yaw, float height, float reach, long *object)
{
	struct collision_result collision;
	real_point3d from = *here;
	real_vector3d to;

	from.z += height;
	to.i = reach * cosf(yaw), to.j = reach * sinf(yaw), to.k = 0.0f;
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_objects_bipeds_bit) |
		FLAG(_collision_test_front_facing_surfaces_bit), &from, &to, unit, &collision))
		return FALSE;
	if (object)
		*object = collision.type == _collision_result_object ? collision.object_index : NONE;
	return TRUE;
}

/* (the first-half stall: in earlier runs he lost 25 s and an assist at each rock, crate or tree trunk the path
search does not know (010 object 14 and 277, 050 object 206 and 20, 070 object 27 and 33, 120 object 54: "ahead: the object
.."), walking into it until the headway rule gave up. A player walks around what is in his way, or hops over it when it is
low: blocked 0.9 units ahead at the knee and clear over 1.0 (under the jump's 1.09) - the jump; else the nearest way
within 90 degrees either side that is clear for 1.2 units and has no drop, the side kept for 2 s. HALO_H3_PLAY_STEER=0: walked
straight into it, as before) */
/* the device assist: the player put on the ground at his device goal's place (the place in front of a control),
when that place is in the made BSP's space; FALSE: not done */
static boolean play_device_assist(long unit, char const *ahead)
{
	real_point3d place = h3p.goal, top = h3p.goal;
	struct collision_result hit;
	struct location location;
	char const *name = h3p.goal_kind == _play_goal_control ? h3s.objects[h3dk.c[h3p.goal_index].name].name :
		h3p.goal_index >= 0 && h3p.goal_index < h3s.object_count ? h3s.objects[h3p.goal_index].name : "?";

	top.z += 1.0f;
	scenario_location_from_point(&location, &top);
	/* (why the device assist never ran before - 100's tower1_elevator at -161.9 5.1 27.5 and tower1_switch at
	-146.3 -10.5 56.2: their places are in no cluster of the made BSP (the lift's shaft, the tower's top), so this returned
	FALSE and the goal was given up as "nav limit", with no line. Now said, and a place in no cluster is taken when a probe 3
	units down from 2.5 over it meets a surface - the platform object itself, the shaft's floor -. HALO_H3_PLAY_DEVICE_ASSIST_ANY=0:
	as before) */
	if (location.cluster_index == NONE)
	{
		real_point3d high = h3p.goal;

		high.z += 2.5f;
		if ((HALO_ENV_TICK("HALO_H3_PLAY_DEVICE_ASSIST_ANY") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_DEVICE_ASSIST_ANY"))) || !floor_probe(&high, 5.5f, TRUE, TRUE, &hit))
		{
			run_event("assist", "no device assist at %s's place %.1f %.1f %.1f: in no cluster of the made BSP and no surface under it", name,
				h3p.goal.x, h3p.goal.y, h3p.goal.z);
			return FALSE;
		}
		place = hit.point;
		run_event("assist", "the device assist at %s: its place %.1f %.1f %.1f is in no cluster of the made BSP; the surface under it at z %.1f (%s)",
			name, h3p.goal.x, h3p.goal.y, h3p.goal.z, hit.point.z, hit.type == _collision_result_object ? "an object" : "the structure");
	}
	else if (floor_probe(&top, 3.0f, TRUE, FALSE, &hit))
		place = hit.point;
	place.z += 0.05f;
	h3p.nav_assists++;
	h3p.device_assists++;
	run_event("assist", "nav #%ld: the player put at %s's place %.1f %.1f %.1f (a device goal; no headway for 25 s; ahead: %s)", h3p.nav_assists, name,
		place.x, place.y, place.z, ahead);
	if (object_get(unit)->object.parent_object_index != NONE)
		unit_scripting_exit_vehicle(unit);
	object_get_origin(unit, &h3p.assist_from);
	object_set_position(unit, &place, NULL, NULL);
	campaign_put_back_still(unit);
	h3p.assist_volume = NONE;
	h3p.assist_clock = h3s.clock;
	h3p.assist_put_backs = campaign_put_backs();
	h3p.assist_deaths = h3p.deaths;
	h3p.assist_played = h3p.played_ticks;
	h3p.best_distance = 1.0e9f;
	h3p.headway_clock = h3s.clock;
	h3p.path_valid = FALSE;
	return TRUE;
}

static boolean play_hop_drop(real_point3d const *here, float yaw)
{
	static int on = -1;
	int n;

	if (on < 0)
		on = !(getenv("HALO_H3_PLAY_HOP_GUARD") && !atoi(getenv("HALO_H3_PLAY_HOP_GUARD")));
	if (!on)
		return FALSE;
	for (n = 0; n < 2; n++)
	{
		real_point3d beyond = *here;
		struct collision_result hit;

		beyond.x += (n ? 2.6f : 1.8f) * cosf(yaw), beyond.y += (n ? 2.6f : 1.8f) * sinf(yaw), beyond.z += 1.2f;
		boolean found = floor_probe(&beyond, 7.2f, TRUE, FALSE, &hit);

		/* (only ground found and more than 1.5 under - "not within 6" refused hops over 010's crater logs
		(object 91: the probe starts inside the log) and the sweep's 010 run gave tv_cc_08 up at 68 s) */
		if (found && here->z - hit.point.z > 1.5f)
		{
			if (h3s.clock - h3p.hop_logged >= 300 || h3s.clock < h3p.hop_logged)
			{
				h3p.hop_logged = h3s.clock;
				run_event("edge", "no hop over the lip at %.1f %.1f %.1f: the ground %.1f units on is %s (walks around it; %ld so far)", here->x, here->y,
					here->z, n ? 2.6 : 1.8, found ? "more than 1.5 under his feet" : "not within 6", h3p.hop_refusals + 1);
			}
			h3p.hop_refusals++;
			return TRUE;
		}
	}
	return FALSE;
}

static void play_steer(long unit, real_point3d const *here, float *lx, float *ly, int *buttons)
{
	static int on = -1;
	float face_yaw = (float)player_control_get(0)->desired_angles.yaw, yaw, best;
	long blocker = NONE;
	int k;

	if (on < 0)
		on = !(getenv("HALO_H3_PLAY_STEER") && !atoi(getenv("HALO_H3_PLAY_STEER")));
	if (!on || (*lx == 0.0f && *ly == 0.0f))
		return;
	yaw = face_yaw + atan2f(-*lx, *ly);
	if (!play_blocked(unit, here, yaw, 0.5f, 0.9f, &blocker))
		return;
	/* (not a lip at a ledge's edge - on 050 (the lakebed start) he hopped the knee-high lip of the ledge
	at -36.3 14.6 toward tv_lb_03 and the jump carried him down the slope into the lakebed's kill script, 3 times from one
	checkpoint: no hop where the ground 1.8 or 2.6 units on is more than 1.5 under his feet - he walks around it (below) as a
	player stays on the ledge. HALO_H3_PLAY_HOP_GUARD=0: hopped, as before) */
	if (!play_blocked(unit, here, yaw, 1.0f, 1.2f, NULL) && !play_blocked(unit, here, yaw, 1.6f, 1.2f, NULL) && !play_hop_drop(here, yaw))
	{
		if (h3s.clock % 15 < 4)
			*buttons |= PLAY_BUTTON_JUMP;
		if (h3s.clock % 15 == 0)
			h3p.steer_jumps++;
		return;
	}
	if (h3s.clock >= h3p.steer_until || h3s.clock + 60 < h3p.steer_until)
		h3p.steer_side = 0.0f;
	best = 1000.0f;
	for (k = 1; k <= 8 && best > 999.0f; k++)
	{
		int side;

		for (side = 0; side < 2; side++)
		{
			float sign = (side == 0) == (h3p.steer_side >= 0.0f) ? 1.0f : -1.0f;
			float turn = sign * 0.2f * (float)k, try_yaw = yaw + turn;
			real_point3d ahead = *here;
			struct collision_result hit;
			boolean gap = FALSE;
			int n;

			if (play_blocked(unit, here, try_yaw, 0.5f, 1.2f, NULL) || play_blocked(unit, here, try_yaw, 1.2f, 1.2f, NULL))
				continue;
			/* (and the made BSP's own ground 1.2 and 2.4 units that way, no deeper than 3 units, in its space - on 110 he fell
			through the seam beside 110's intro door, steered onto the door's frame) */
			for (n = 1; n <= 2 && !gap; n++)
			{
				struct location location;

				ahead = *here;
				ahead.x += 1.2f * (float)n * cosf(try_yaw), ahead.y += 1.2f * (float)n * sinf(try_yaw), ahead.z += 1.0f;
				scenario_location_from_point(&location, &ahead);
				gap = location.cluster_index == NONE || !floor_probe(&ahead, 4.5f, FALSE, FALSE, &hit);
			}
			if (gap)
				continue;
			best = try_yaw;
			h3p.steer_side = sign;
			break;
		}
	}
	if (best > 999.0f)
		return;
	h3p.steer_until = h3s.clock + 60;
	h3p.steer_ticks++;
	if (h3s.clock - h3p.steer_logged >= 900 || h3s.clock < h3p.steer_logged)
	{
		h3p.steer_logged = h3s.clock;
		run_event("steer", "walks around %s at %.1f %.1f %.1f (%+.0f degrees; %ld ticks so far)", blocker != NONE && object_try_and_get(blocker) ?
			tag_get_name(object_get(blocker)->definition_index) : "the structure", here->x, here->y, here->z, (double)((best - yaw) * 57.2958f),
			h3p.steer_ticks);
	}
	*ly = cosf(best - face_yaw);
	*lx = -sinf(best - face_yaw);
}

/* (each tick in play mode) */
static void play_update(long unit)
{
	struct object_datum *object = object_get(unit);
	real_point3d here, eye, waypoint, enemy_at;
	float waypoint_z = 0.0f;
	boolean waypoint_z_ok = FALSE;
	int buttons = 0;
	float lx = 0.0f, ly = 0.0f;
	boolean seated = object->object.parent_object_index != NONE;

	if (!h3p.on || strcmp(h3p.map, h3s.map))
	{
		char const *stall = HALO_ENV_TICK("HALO_H3_PLAY_STALL"), *force = HALO_ENV_TICK("HALO_H3_PLAY_FORCE");
		long s = h3p.stalls, f = h3p.forced, fu = h3p.forced_unknown;
		boolean chained = h3p.on;

		memset(&h3p, 0, sizeof(h3p));
		if (chained)
			(void)s, (void)f, (void)fu;
		h3p.on = TRUE;
		snprintf(h3p.map, sizeof(h3p.map), "%s", h3s.map);
		h3p.stall_seconds = stall ? atol(stall) : 45;
		h3p.force_seconds = force ? atol(force) : 120;
		h3p.enemy = NONE;
		h3p.giant_beside_since = NONE;
		h3p.last_grenade = -100000;
		h3p.path_clock = -100000;
		h3p.stall_since = h3s.clock;
		for (s = 0; s < 32; s++)
			h3p.enemy_given_up[s] = NONE;
		for (s = 0; s < 16; s++)
			h3p.vehicle_given_up[s] = NONE;
		run_event("harness", "play mode: walking, no forced waits until a stall of %ld s (%s)", h3p.force_seconds,
			h3p.force_seconds ? "then the oldest wait is passed and counted" : "the run ends at the first stall");
	}
	object_get_origin(unit, &here);
	eye = here;
	eye.z += 0.6f;
	if (h3s.clock < h3p.stall_since)
		h3p.stall_since = h3s.clock;

	/* the stall watch (a Halo 3 cinematic playing - h3cin - is not a stall) */
	if (h3s.progress != h3p.stall_progress || h3cin.playing != NONE || cinematic_in_progress())
	{
		h3p.stall_progress = h3s.progress;
		h3p.stall_since = h3s.clock;
		h3p.stall_logged = FALSE;
	}
	else if (!h3p.stall_logged && h3s.clock - h3p.stall_since >= h3p.stall_seconds * 30 && !cinematic_in_progress())
	{
		h3p.stall_logged = TRUE;
		play_stall_log(&here);
		if (!h3p.force_seconds)
			run_summary("stalled");
	}
	else if (h3p.stall_logged && h3p.force_seconds && h3s.clock - h3p.stall_since >= h3p.force_seconds * 30)
	{
		long i, oldest = NONE;

		for (i = 0; i < h3s.script_count; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];

			if (play_thread_waits(t, 0) && (oldest == NONE || t->waiting_since < h3s.scripts[oldest].waiting_since))
				oldest = i;
		}
		if (oldest == NONE)
			run_summary("nothing left: no encounter script waits for anything");
		{
			struct h3s_script *t = &h3s.scripts[oldest];
			char text[220];
			float value;
			boolean known;
			char const *what;
			long before = h3s_frame_script;

			h3s_frame_script = oldest;
			known = evaluate((unsigned long)h3s.steps[t->pc].a, &value, 0);
			what = known ? NULL : unknown_name((unsigned long)h3s.steps[t->pc].a, 0);
			expression_print((unsigned long)h3s.steps[t->pc].a, text, sizeof(text), 0);
			h3s_frame_script = before;
			run_event("forced", "(stall #%ld) %s, waiting since %.0f s (%s%s): %s; the player at %.1f %.1f %.1f", h3p.stalls, t->name,
				(double)t->waiting_since / 30.0, known ? "false" : "not known here: ", known ? "" : what ? what : "a value", text, here.x, here.y,
				here.z);
			play_forced_detail((unsigned long)h3s.steps[t->pc].a, &here);
			h3p.forced_unknown += !known;
			h3r.forced_unknown += !known;
			t->waiting_since = NONE;
			t->wait_deadline = 0;
			t->pc++;
			h3p.forced++;
			h3r.forced++;
			h3s.progress++;
		}
	}

	/* the ground he stands on; a fall out of the level */
	{
		real_point3d ground;

		if (!seated && play_ground(&here, &ground) != NONE && here.z - ground.z < 1.0f)
			h3p.ground = ground, h3p.ground_valid = TRUE, h3p.fall_logged = FALSE;
		/* (HALO_H3_PLAY_FALL_KILL=0: the harness does not kill him - the game's own rule must: campaign_kills_update) */
		if (h3p.ground_valid && here.z < h3p.ground.z - 40.0f && !TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
			HALO_ENV_TICK("HALO_H3_PLAY_FALL_KILL") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_FALL_KILL")))
		{
			if (!h3p.fall_logged)
			{
				h3p.fall_logged = TRUE;
				h3p.fell++;
				run_event("fell", "the player fell to %.1f %.1f %.1f from the ground at %.1f %.1f %.1f (goal %s %s): the harness leaves him to the game",
					here.x, here.y, here.z, h3p.ground.x, h3p.ground.y, h3p.ground.z, play_goal_names[h3p.goal_kind], h3p.goal_why);
			}
		}
		else if (h3p.ground_valid && here.z < h3p.ground.z - 40.0f && !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		{
			h3p.fell++;
			run_event("fell", "the player fell to %.1f %.1f %.1f from the ground at %.1f %.1f %.1f (goal %s %s): killed, back to the checkpoint",
				here.x, here.y, here.z, h3p.ground.x, h3p.ground.y, h3p.ground.z, play_goal_names[h3p.goal_kind], h3p.goal_why);
			h3p.ground_valid = FALSE;
			hs_compile_and_evaluate("cheat_deathless_player 0");
			unit_kill(unit);
			h3r.last_cheat = h3s.clock;
			return;
		}
	}

	if (h3p.assist_volume != NONE && h3p.assist_clock && h3s.clock >= h3p.assist_clock && h3s.clock - h3p.assist_clock <= 90 &&
		campaign_put_backs() != h3p.assist_put_backs && !(HALO_ENV_TICK("HALO_H3_ASSIST_REPEAT") && atoi(HALO_ENV_TICK("HALO_H3_ASSIST_REPEAT"))))
	{
		h3p.volume_given_up[h3p.assist_volume] = TRUE;
		run_event("assist", "the assist into %s ended in a put-back: not made again (the volume given up)", h3s.volumes[h3p.assist_volume].name);
		h3p.assist_volume = NONE;
	}
	/* (an assist followed by his death within 15 played s - on 050: put in tv_lb_01 on a platform over the lakebed,
	he went off it into volume_lakebed_b, gs_lb_kill_player's, the checkpoint saved between: the run ended at a death loop
	in a deathless run - is not made again either: the volume given up (it outlives the revert). HALO_H3_ASSIST_REPEAT=1: made
	again, as before) */
	h3p.played_ticks++;
	if (h3p.assist_volume != NONE && h3p.assist_clock && h3p.deaths != h3p.assist_deaths && h3p.played_ticks - h3p.assist_played <= 450 &&
		!(HALO_ENV_TICK("HALO_H3_ASSIST_REPEAT") && atoi(HALO_ENV_TICK("HALO_H3_ASSIST_REPEAT"))))
	{
		h3p.volume_given_up[h3p.assist_volume] = TRUE;
		run_event("assist", "the assist into %s ended in his death within 15 s: not made again (the volume given up)", h3s.volumes[h3p.assist_volume].name);
		h3p.assist_volume = NONE;
	}
	if (h3s.clock % 15 == 3)
		play_grenade_watch(unit);
	if (h3s.clock % 900 == 450)
		play_ai_census(unit, &here);
	if (cinematic_in_progress())
		return;

	/* the fight: the nearest enemy he sees (every half second) */
	if (h3s.clock % 15 == 0)
	{
		long enemy = play_enemy(unit, &eye, &enemy_at);

		if (enemy != h3p.enemy)
		{
			h3p.enemy = enemy;
			h3p.enemy_since = h3s.clock;
		}
		/* (one he has fired at for 40 s that is still there: out of reach - another) */
		if (enemy != NONE && h3s.clock - h3p.enemy_since > 1200)
		{
			h3p.enemy_given_up[h3p.enemy_given_up_next++ % 32] = enemy;
			h3p.enemy = NONE;
		}
	}
	/* (in a boss fight the boss is fought - on 120 he walked out of the control room to an older wait's volume while
		Guilty Spark's shield waits stood. HALO_H3_PLAY_BOSS=0: not) */
	{
		static int boss_on = -1;
		long boss;

		if (boss_on < 0)
			boss_on = !(getenv("HALO_H3_PLAY_BOSS") && !atoi(getenv("HALO_H3_PLAY_BOSS")));
		if (boss_on && (boss = play_boss()) != NONE)
		{
			real_point3d at;

			object_get_origin(boss, &at);
			if (distance_squared3d(&at, &here) < 40.0f * 40.0f)
			{
				h3p.enemy = boss;
				if (h3p.goal_kind != _play_goal_enemy || h3p.goal_index != boss)
					play_goal_set(_play_goal_enemy, boss, &at, "the boss whose stand-in shield the scripts wait on");
			}
		}
	}
	if (h3p.enemy != NONE && object_try_and_get(h3p.enemy) && !TEST_FLAG(object_get(h3p.enemy)->object.damage_flags, _object_dead_bit))
	{
		real_point3d at = object_get(h3p.enemy)->object.bounding_sphere_center;
		float d = sqrtf(distance_squared3d(&at, &eye));

		play_face(&eye, &at);
		buttons |= PLAY_BUTTON_FIRE;
		/* (a grenade at 6..20 units, every 8 s) */
		if (d > 6.0f && d < 20.0f && h3s.clock - h3p.last_grenade > 240)
		{
			h3p.last_grenade = h3s.clock;
			h3p.grenades++;
			buttons = PLAY_BUTTON_GRENADE;
		}
		/* (far: walked up to, as the goal while no script goal is near) */
		if (h3p.goal_kind == _play_goal_none || h3p.goal_kind == _play_goal_enemy || h3p.goal_kind == _play_goal_squad)
		{
			if (d > 12.0f)
				play_goal_set(_play_goal_enemy, h3p.enemy, &object_get(h3p.enemy)->object.position, "an enemy he sees");
			else if (h3p.goal_kind == _play_goal_enemy && h3p.enemy != play_boss())
				h3p.goal_kind = _play_goal_none;
		}
	}
	else
	{
		static int hunt_on = -1;

		h3p.enemy = NONE;
		if (h3p.goal_kind == _play_goal_enemy && !(h3p.hunted && h3p.goal_index == h3p.hunted - 1 && object_try_and_get(h3p.goal_index) &&
			!TEST_FLAG(object_get(h3p.goal_index)->object.damage_flags, _object_dead_bit)))
		{
			h3p.goal_kind = _play_goal_none;
			h3p.hunted = 0;
		}
		/* (Firefight: none seen for 15 s while the wave lives - its last hide in cover, and the scripts wait for it to thin out -: the
		nearest enemy walked to, as a player hunts the last of a wave, its place followed every 1.5 s. HALO_H3_PLAY_HUNT=0: not) */
		if (hunt_on < 0)
			hunt_on = !(getenv("HALO_H3_PLAY_HUNT") && !atoi(getenv("HALO_H3_PLAY_HUNT")));
		if (hunt_on && h3_survival_state()->on && h3s.clock % 45 == 0 && h3s.clock - h3p.enemy_since > 450 &&
			(h3p.goal_kind == _play_goal_none || (h3p.goal_kind == _play_goal_enemy && h3p.hunted)))
		{
			real_point3d hunt_at;
			long target = play_hunt_enemy(unit, &eye, &hunt_at);

			if (target != NONE)
			{
				if (!h3p.hunted || h3p.hunted - 1 != target)
					run_event("fight", "none seen for %ld s: the nearest enemy (%s) walked to", (h3s.clock - h3p.enemy_since) / 30,
						tag_get_name(object_get(target)->definition_index));
				play_goal_set(_play_goal_enemy, target, &hunt_at, "the nearest enemy, none seen (Firefight)");
				h3p.hunted = target + 1;
			}
		}
	}

	/* (HALO_H3_DEVICE_LOOK: a door opening near him looked at, standing, 4 s) */
	if (h3d.look_until > h3s.clock && h3d.look_until - h3s.clock <= 120 && h3p.enemy == NONE)
	{
		play_face(&eye, &h3d.look_point);
		test_input_hold_pad(0.0f, 0.0f, 0.0f, 0.0f, 0, 3);
		return;
	}
	/* the goal, every 1.5 s */
	/* (an enemy walked up to for 10 s gives way to what the scripts wait for - on 050 he walked from one far Flood
	form he saw to the next from 433 s to 702 s while enc_warehouse waited for him in tv_ta_01, never chosen: play_choose
	was not asked while the goal was an enemy. He still faces and fires at the enemy he sees. HALO_H3_PLAY_ENEMY_HOLD=1: as
	before) */
	static int enemy_hold = -1;

	if (enemy_hold < 0)
		enemy_hold = getenv("HALO_H3_PLAY_ENEMY_HOLD") && atoi(getenv("HALO_H3_PLAY_ENEMY_HOLD"));
	if (h3s.clock % 45 == 0 && h3p.goal_kind != _play_goal_control && !(h3p.goal_kind == _play_goal_enemy && h3p.goal_index == play_boss()) &&
		(h3p.goal_kind != _play_goal_enemy || (!enemy_hold && h3s.clock >= h3p.goal_since && h3s.clock - h3p.goal_since > 300) ||
		play_vehicle_waited()))
		play_choose(unit, &here);

	if (seated && !h3p.was_seated)
	{
		struct unit_definition *definition = unit_definition_get(object_get(object->object.parent_object_index)->definition_index);
		short seat = ((struct unit_datum *)object)->unit.parent_seat_index;

		/* (the seat's label too) */
		run_event("vehicle", "the player is in the %s (seat %d %s; the button last pressed %d)", tag_get_name(object_get(object->object.parent_object_index)->definition_index),
			(int)seat, seat >= 0 && seat < definition->unit.seats.count ? TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat)->label : "?",
			h3p.vehicle_button);
	}
	h3p.was_seated = seated;
	/* (TEST, HALO_H3_SEAT_LOG=1: at a vehicle goal, every 15 ticks: his and the vehicle's speeds, the engine's
	action result, each seat's entrance distance) */
	if (HALO_ENV_TICK("HALO_H3_SEAT_LOG") && h3p.goal_kind == _play_goal_vehicle && h3s.clock % 15 == 0 && h3p.goal_index != NONE &&
		object_try_and_get(h3p.goal_index) && ((1 << object_get(h3p.goal_index)->object.type) & _object_mask_unit))
	{
		struct object_datum *v = object_get(h3p.goal_index);
		struct unit_definition *definition = unit_definition_get(v->definition_index);
		long player = local_player_get_player_index(0);
		struct player_datum *pd = player != NONE ? player_get(player) : NULL;
		short s, found = NONE, state = unit_find_nearby_seat(unit, h3p.goal_index, &found);
		char text[600];
		int used = 0;

		for (s = 0; s < definition->unit.seats.count && used < 520; s++)
		{
			real_point3d entry, seat_point;
			struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, s, struct unit_seat);

			long occupant = NONE;
			boolean can = unit_can_enter_seat(unit, h3p.goal_index, s, &occupant);

			if (unit_get_seat_entrance_point(unit, h3p.goal_index, s, &entry, &seat_point, NULL))
				used += snprintf(text + used, sizeof(text) - used, " %s %.2f%s%s", seat->label, distance3d(&entry, &object->object.bounding_sphere_center),
					can ? "" : " (not free: ", can ? "" : occupant != NONE && object_try_and_get(occupant) ? tag_get_name(object_get(occupant)->definition_index) : "no occupant)");
		}
		platform_log("h3 seatlog %.1f: at %.2f %.2f %.2f seated %d; speed %.3f; vehicle at %.2f %.2f %.2f speed %.3f turn %.4f; "
			"nearby %d seat %d; action result %d object %08lx seat %d (vehicle %08lx); entrances:%s", h3s.clock / 30.0f,
			object->object.position.x, object->object.position.y, object->object.position.z, (int)seated,
			magnitude3d(&object->object.translational_velocity), v->object.position.x, v->object.position.y, v->object.position.z,
			magnitude3d(&v->object.translational_velocity), magnitude3d(&v->object.angular_velocity), (int)state, (int)found,
			pd ? (int)pd->action_result : -9, pd ? (unsigned long)pd->action_object_index : 0UL, pd ? (int)pd->action_seat_index : -9,
			(unsigned long)h3p.goal_index, text);
	}
	/* in a vehicle the scripts no longer want him in: out (the action button) */
	if (seated)
	{
		boolean wanted = FALSE;
		long i;

		boolean out_wanted = FALSE;

		for (i = 0; i < h3s.script_count && !wanted; i++)
			wanted = play_thread_waits(&h3s.scripts[i], 0) && play_wait_player_vehicle((unsigned long)h3s.steps[h3s.scripts[i].pc].a, 0);
		/* (a wait on him in a vehicle that still does not hold while he sits in one, 5 s on - 040's intro: (not
		(any_players_in_vehicle)) -: the script wants him out) */
		for (i = 0; i < h3s.script_count && !out_wanted; i++)
		{
			struct h3s_script const *t = &h3s.scripts[i];
			float value;

			long named = NONE;

			out_wanted = play_thread_waits(t, 150) && play_wait_player_vehicle((unsigned long)h3s.steps[t->pc].a, 0) &&
				evaluate((unsigned long)h3s.steps[t->pc].a, &value, 0) && value == 0.0f &&
				(named = play_wait_vehicle((unsigned long)h3s.steps[t->pc].a, play_wanted_seat, sizeof(play_wanted_seat), 0)) == NONE;
			/* (in the vehicle a wait names but another seat - 040's factory_a_start wants intro_hog's gunner -: out, to take it) */
			if (!out_wanted && named != NONE && h3sv.vehicles[named].object == object->object.parent_object_index && play_wanted_seat[0] &&
				play_thread_waits(t, 150))
			{
				struct unit_definition *definition = unit_definition_get(object_get(object->object.parent_object_index)->definition_index);
				short seat = ((struct unit_datum *)object)->unit.parent_seat_index;

				out_wanted = seat >= 0 && seat < definition->unit.seats.count &&
					!vehicle_seat_is(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat), play_wanted_seat);
			}
			/* (HALO_H3_PLAY_SEAT_LOG: why a vehicle wait does or does not want him out) */
			if (HALO_ENV_TICK("HALO_H3_PLAY_SEAT_LOG") && h3s.clock % 300 == 0 && t->running && t->pc >= 0 && t->pc < h3s.step_count &&
				h3s.steps[t->pc].kind == _step_wait && play_wait_player_vehicle((unsigned long)h3s.steps[t->pc].a, 0))
			{
				float v = -1.0f;
				boolean known = evaluate((unsigned long)h3s.steps[t->pc].a, &v, 0);

				run_event("vehicle", "seat log: %s waits %d (since %ld, counts %d), known %d value %.0f, names a vehicle %d -> out %d", t->name,
					(int)play_thread_waits(t, 150), t->waiting_since, (int)run_thread_counts(t), (int)known, v,
					(int)(play_wait_vehicle((unsigned long)h3s.steps[t->pc].a, play_wanted_seat, sizeof(play_wanted_seat), 0) != NONE), (int)out_wanted);
			}
		}
		if (out_wanted && h3s.clock % 90 == 45)
		{
			long vehicle = object->object.parent_object_index;

			unit_scripting_exit_vehicle(unit);
			run_event("vehicle", "the player got out of the vehicle (a script waits for him out of it)");
			/* (the third time out of one vehicle for a seat he does not get - on 040, the action button at
			intro_hog's gunner's entrance seats him as its passenger every time (the engine's nearest seat) - the vehicle is
			given up and the wait's other way walked (factory_a_start: vol_faa). A player takes the other way too.
			HALO_H3_PLAY_SEAT_RETRY=0: never given up, as before) */
			if (play_wanted_seat[0] && !(HALO_ENV_TICK("HALO_H3_PLAY_SEAT_RETRY") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_SEAT_RETRY"))))
			{
				h3p.wrong_seat = h3p.wrong_seat_vehicle == vehicle ? h3p.wrong_seat + 1 : 1;
				h3p.wrong_seat_vehicle = vehicle;
				if (h3p.wrong_seat >= 3)
				{
					h3p.vehicle_given_up[h3p.vehicle_given_up_next++ % 16] = vehicle;
					h3p.wrong_seat = 0;
					run_event("vehicle", "seated three times in a seat not the one wanted (%s): the vehicle given up", play_wanted_seat);
				}
			}
		}
		/* (a driver drives on to the goal; out for a switch, or when the vehicle makes no headway for 20 s, or a
		passenger's ride goes nowhere near it) */
		boolean driver = FALSE;
		{
			struct object_datum *vehicle = object_get(object->object.parent_object_index);
			struct unit_definition *definition = unit_definition_get(vehicle->definition_index);
			short seat = ((struct unit_datum *)object)->unit.parent_seat_index;

			driver = seat >= 0 && seat < definition->unit.seats.count &&
				TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat)->flags, _unit_seat_driver_bit);
		}
		if (!wanted && h3p.goal_kind != _play_goal_none && h3p.goal_kind != _play_goal_vehicle && h3s.clock % 90 == 0 &&
			(h3p.goal_kind == _play_goal_device || h3s.clock - h3p.headway_clock > 600))
		{
			unit_scripting_exit_vehicle(unit);  /* (the action button held: as the pad does it) */
			run_event("vehicle", "the player got out of the vehicle (%s; walking to the %s goal)", h3p.goal_kind == _play_goal_device ? "a switch" :
				driver ? "no headway driving" : "the ride goes elsewhere", play_goal_names[h3p.goal_kind]);
		}
	}

	/* the walk */
	if (h3p.goal_kind != _play_goal_none)
	{
		float distance, reach;
		struct player_control *control = player_control_get(0);

		if (h3p.goal_kind == _play_goal_enemy && object_try_and_get(h3p.goal_index))
			h3p.goal = object_get(h3p.goal_index)->object.position;
		else if (h3p.goal_kind == _play_goal_vehicle && object_try_and_get(h3p.goal_index))
		{
			short seat;

			if (!play_seat_entrance(unit, h3p.goal_index, &here, &h3p.goal, &seat))
			{
				long k;
				float reach;

				object_get_origin(h3p.goal_index, &h3p.goal);
				/* (a dropship stand-in: its nearest seat's entry marker, where a player boards it) */
				for (k = 0; k < h3sv.vehicle_count; k++)
					if (h3sv.vehicles[k].live && h3sv.vehicles[k].dropship && h3sv.vehicles[k].object == h3p.goal_index &&
						dropship_entry_nearest(&h3sv.vehicles[k], &here, &h3p.goal, &reach, NULL))
						break;
			}
		}
		else if (h3p.goal_kind == _play_goal_giant && h3p.goal_index < h3sv.vehicle_count)
		{
			struct h3sv_vehicle const *v = &h3sv.vehicles[h3p.goal_index];
			real_point3d core;
			boolean on = giant_player_on(v, &here), aim, rear = FALSE;
			static long rear_since = NONE;
			static float rear_damage = -1.0f;

			h3p.goal.x = v->position[0], h3p.goal.y = v->position[1], h3p.goal.z = v->position[2];
			/* (as in the original game: on it, the rear shield's weak spot shot, then the core; off it, a leg's knee - a broken leg
			buckles it, its deck comes down) */
			if (on)
				aim = giant_target_of_kind(v, v->gs.shield_broken ? H3SV_PART_ENGINE : H3SV_PART_SHIELD, &eye, &core) != NONE;
			else
			{
				/* (one leg until it breaks - the nearest leg target changed as he walked, and the rockets went
				25 a leg over four legs) */
				static short leg = NONE;
				long t = NONE;

				if (leg != NONE)
					t = giant_target_of(v, H3SV_PART_LEG, leg, &eye, &core);
				if (t == NONE && (t = giant_target_of_kind(v, H3SV_PART_LEG, &eye, &core)) != NONE)
					leg = h3sv.giants[giant_kind(v)].target_section[t];
				aim = v->gs.buckle_phase == 0 && t != NONE;
				/* (down - buckled, its rear lowered 6 -, the rear shield's weak spot from the ground behind it, 7 back from
				it along its middle's line: from the deck the weak spot sits under the deck's rear lip (on 040 every traced
				round ended on the deck 2.8 from its middle). 20 s of it with no damage to the shield: the deck, as before.
				HALO_H3_PLAY_GIANT_REAR=0: not) */
				if (v->gs.buckle_phase == 2 && !v->gs.shield_broken && !(HALO_ENV_TICK("HALO_H3_PLAY_GIANT_REAR") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_GIANT_REAR"))))
				{
					real_point3d spot;

					if (rear_since == NONE || rear_since > h3s.clock || v->gs.damage_total != rear_damage)
						rear_since = h3s.clock, rear_damage = v->gs.damage_total;
					if (h3s.clock - rear_since < 600 && giant_target_of_kind(v, H3SV_PART_SHIELD, &eye, &spot) != NONE)
					{
						float dx = spot.x - v->position[0], dy = spot.y - v->position[1], d = sqrtf(dx * dx + dy * dy);

						if (d > 0.5f)
						{
							core = spot;
							aim = rear = TRUE;
							h3p.goal.x = spot.x + dx * 7.0f / d, h3p.goal.y = spot.y + dy * 7.0f / d;
							h3p.goal.z = v->position[2] - giant_kneel_depth() * v->gs.buckle;
						}
					}
				}
				else
					rear_since = NONE;
			}
			if (!aim)
				core.x = v->position[0], core.y = v->position[1], core.z = v->position[2] + 6.0f;
			/* (the giant walked to and its parts shot. By it (16 across) and not on it 15 s - the walker cannot climb a
			Scarab: Halo 3's player boards it from a crane, a ledge, a buckled leg or a Hornet -: with HALO_H3_PLAY_NAV_ASSIST=1,
			put on its deck (a nav assist, cause "giant deck") - an attached volume of it with "top" in its name, else over it) */
			if (!on && aim && (h3p.enemy == NONE || rear) && sqrtf(distance_squared3d(&here, &core)) < 45.0f)
			{
				play_face(&eye, &core);
				buttons |= PLAY_BUTTON_FIRE;
			}
			if (on)
			{
				h3p.giant_beside_since = NONE;
				h3p.goal = here;
				/* (on it 20 s with no damage done to it - stuck on its deck's edge or in its hull (040 runs, some after
				it rose) -: with the assist on, put on the deck 4 short of the part he shoots, the surface found by a ray down
				(cause "giant deck")) */
				{
					static float damage_seen = -1.0f;
					static long damage_since;

					if (v->gs.damage_total != damage_seen)
						damage_seen = v->gs.damage_total, damage_since = h3s.clock;
					else if (aim && h3s.clock - damage_since >= 600 && HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST") && atoi(HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST")))
					{
						real_point3d from = core, spot;
						real_vector3d down = { 0.0f, 0.0f, -12.0f };
						struct collision_result hit;
						float d2 = play_distance2d(&here, &core);

						if (d2 > 0.1f)
							from.x += (here.x - core.x) * 4.0f / d2, from.y += (here.y - core.y) * 4.0f / d2;
						from.z += 4.0f;
						if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
							FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_vehicles_bit),
							&from, &down, unit, &hit))
						{
							spot = hit.point;
							spot.z += 0.1f;
							h3p.nav_assists++;
							h3p.giant_deck_assists++;
							run_event("assist", "nav #%ld: the player put on the %s's deck at %.1f %.1f %.1f (giant deck: on it 20 s, no damage to it; 4 "
								"short of the part he shoots)", h3p.nav_assists, vehicle_short_name(v->palette), spot.x, spot.y, spot.z);
							object_set_position(unit, &spot, NULL, NULL);
						}
						/* (and the other weapon (Y): two 040 runs spent the rockets on the leg and the shield, then fired nothing) */
						buttons |= 64;
						damage_since = h3s.clock;
					}
				}
				/* (on the deck, walked to within 4-5 across of the part he shoots - from the deck's middle his rounds ended at
				the hatches beside the rear shield's weak spot (hatch_r hit, the shield 3 of 200)) */
				if (aim && play_distance2d(&here, &core) > 5.0f)
				{
					h3p.goal.x = core.x + (here.x - core.x) * 4.0f / play_distance2d(&here, &core);
					h3p.goal.y = core.y + (here.y - core.y) * 4.0f / play_distance2d(&here, &core);
				}
				if (h3p.enemy == NONE || sqrtf(distance_squared3d(&here, &core)) < 12.0f)
				{
					/* (no grenade on the deck - its blast pushed him off it (off within 11 s of each deck assist) -,
					and no fire at a part within 2.5 units) */
					play_face(&eye, &core);
					if (sqrtf(distance_squared3d(&eye, &core)) > 2.5f)
						buttons |= PLAY_BUTTON_FIRE;
				}
			}
			else if (rear)
				h3p.giant_beside_since = NONE;
			else if (play_distance2d(&here, &h3p.goal) < 16.0f)
			{
				if (h3p.giant_beside_since == NONE || h3p.giant_beside_since > h3s.clock)
					h3p.giant_beside_since = h3s.clock;
				/* (a leg first - the deck assist once it is down (buckle_phase 2: not while it lowers - a 040 run was put on the standing deck as the leg
				broke and fell off as it knelt); once a leg has been
				broken, after 15 s by it as before; else after 120 s by it, as a player who cannot break one climbs on another way) */
				else if (v->gs.buckle_phase != 1 && h3s.clock - h3p.giant_beside_since >= (v->gs.buckle_phase == 2 ? 90 :
					v->gs.leg_broken_ever ? 450 : 3600) &&
					HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST") && atoi(HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST")))
				{
					real_point3d deck = core;
					long k, top = NONE, c;
					float base = v->position[2] - giant_kneel_depth() * v->gs.buckle;
					char const *where = "over its core";

					for (k = 0; k < h3s.volume_count && top == NONE; k++)
						if (h3s.volumes[k].object >= 0 && strstr(h3s.volumes[k].name, "top") && volume_attached_object(h3s.volumes[k].object) == v->object)
							top = k;
					/* (the deck found by a ray down from high over it - its middle, the top volume's middle, its core -:
					the first surface 5 or more over its feet; a 040 run fell off a place 1 unit over the top volume's middle within
					5 s, and ground 1.3 over its feet was taken for the deck) */
					for (c = 0; c < 3; c++)
					{
						real_point3d from, at;
						real_vector3d down = { 0.0f, 0.0f, -30.0f };
						struct collision_result hit;

						if (c == 0)
							from.x = v->position[0], from.y = v->position[1];
						else if (c == 1 && top != NONE)
							volume_centre(top, 0.5f, &at), from.x = at.x, from.y = at.y;
						else
							from.x = core.x, from.y = core.y;
						from.z = base + 20.0f;
						if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
							FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_vehicles_bit) |
							FLAG(_collision_test_objects_machines_bit), &from, &down, unit, &hit) && hit.point.z > base + 5.0f)
						{
							deck = hit.point;
							deck.z += 0.1f;
							where = c == 0 ? "its middle" : c == 1 ? h3s.volumes[top].name : "over its core";
							break;
						}
					}
					if (c == 3)
						deck.z += 2.0f;
					h3p.nav_assists++;
					h3p.giant_deck_assists++;
					run_event("assist", "nav #%ld: the player put on the %s's deck at %.1f %.1f %.1f (giant deck: beside it 15 s, the walker does not "
						"climb it; %s)", h3p.nav_assists, vehicle_short_name(v->palette), deck.x, deck.y, deck.z, where);
					object_set_position(unit, &deck, NULL, NULL);
					h3p.giant_beside_since = NONE;
				}
			}
			else
				h3p.giant_beside_since = NONE;
		}
		if (h3s.clock - h3p.path_clock >= 90)
			play_path_search(unit, &here);
		play_waypoint(&here, &waypoint);
		waypoint_z = waypoint.z, waypoint_z_ok = TRUE;
		distance = sqrtf(distance_squared3d(&here, &h3p.goal));
		/* (a device goal that is the place in front of a control: stood on - the press reaches 1.6 units from the
		control, 0.7 of them in front: on 010 he pressed the dam generator's from 1.9 units for 20 s) */
		reach = h3p.goal_kind == _play_goal_device && (h3p.goal_face.x != h3p.goal.x || h3p.goal_face.y != h3p.goal.y) ? 0.5f :
			h3p.goal_kind == _play_goal_control && control_front_sign(h3p.goal_index) ? 0.5f :
			h3p.goal_kind == _play_goal_device ? 1.2f : h3p.goal_kind == _play_goal_control ? 1.3f : h3p.goal_kind == _play_goal_vehicle ? 0.6f : h3p.goal_kind == _play_goal_giant ? 8.0f : 1.0f;
		/* (on a giant's deck, walking to the part he shoots: within 1 unit) */
		if (h3p.goal_kind == _play_goal_giant && h3p.goal_index < h3sv.vehicle_count && giant_player_on(&h3sv.vehicles[h3p.goal_index], &here))
			reach = 1.0f;
		/* (a volume: in it is there) */
		if (h3p.goal_kind == _play_goal_volume && player_in_volume(h3p.goal_index))
			distance = 0.0f;
		/* (a seat's entrance over the vehicle's bed - 040's intro_hog gunner, warthog_g - is reached standing beside
		it: within 0.9 units across and 2.2 up or down, as a player presses the action button there; on 040 he stood 2.4 units
		off it 25 s and gave the vehicle up. HALO_H3_PLAY_SEAT_REACH=0: 0.6 units in space, as before) */
		if (h3p.goal_kind == _play_goal_vehicle && fabsf(here.z - h3p.goal.z) < 2.2f && play_distance2d(&here, &h3p.goal) < 0.9f &&
			!(HALO_ENV_TICK("HALO_H3_PLAY_SEAT_REACH") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_SEAT_REACH"))))
			distance = 0.0f;
		/* (a dropship stand-in (no seats) is reached under it, at its seat's entry marker - within its
		entry radius, dropship_board_update's rule -: the action button there boards it) */
		if (h3p.goal_kind == _play_goal_vehicle && object_try_and_get(h3p.goal_index) &&
			!((1 << object_get(h3p.goal_index)->object.type) & _object_mask_unit))
		{
			long k;
			real_point3d entry;
			float reach;

			for (k = 0; k < h3sv.vehicle_count; k++)
				if (h3sv.vehicles[k].live && h3sv.vehicles[k].dropship && h3sv.vehicles[k].object == h3p.goal_index &&
					dropship_entry_nearest(&h3sv.vehicles[k], &here, &entry, &reach, NULL))
				{
					boolean reached = dropship_entry_reached(&here, &entry, reach - 0.2f);

					if (reached)
						distance = 0.0f;
					if (h3s.clock % 150 == 0 && HALO_ENV_TICK("HALO_H3_PLAY_SEAT_LOG"))
						run_event("vehicle", "at the dropship's seat entry %.1f %.1f %.1f: he at %.1f %.1f %.1f (%.1f across, %.1f up): %s; it %s",
							entry.x, entry.y, entry.z, here.x, here.y, here.z, play_distance2d(&here, &entry), entry.z - here.z - 0.6f,
							reached ? "in reach" : "not in reach", dropship_at_rest(&h3sv.vehicles[k]) ? "at rest" : "moving");
				}
		}
		/* (a platform stood on - the goal its place -: within 1 unit across and 1 up or down) */
		if (h3p.goal_kind == _play_goal_device && h3p.lift_machine > 0 && h3p.lift_machine <= h3d.count &&
			h3d.machines[h3p.lift_machine - 1].name == h3p.goal_index && fabsf(here.z - h3p.goal.z) < 1.0f && play_distance2d(&here, &h3p.goal) < 1.0f)
			distance = 0.0f;
		if (distance > reach)
		{
			float move_yaw = atan2f(waypoint.y - here.y, waypoint.x - here.x);
			float face_yaw = (float)control->desired_angles.yaw;
			float relative;

			/* (no enemy to face: he looks where he walks) */
			if (h3p.enemy == NONE && !(buttons & PLAY_BUTTON_FIRE))
			{
				real_point3d look = waypoint;

				look.z = eye.z;
				play_face(&eye, &look);
				face_yaw = move_yaw;
			}
			relative = move_yaw - face_yaw;
			ly = cosf(relative);
			lx = -sinf(relative);
		}
		else if (h3p.goal_kind == _play_goal_control)
		{
			/* (at the control: the action button pressed once a second (a press, not held) until it is used.
			Facing it - the combined build's panels need the player's aim within 60 degrees) */
			/* (faced while pressed even with an enemy in sight - on 040 he fired at a Grunt with the switch at aim
			0.07 for 20 s) */
			{
				real_point3d panel = h3p.goal;

				/* (the goal is the place in front of it: faced is the panel itself) */
				panel.x = h3dk.c[h3p.goal_index].place[0], panel.y = h3dk.c[h3p.goal_index].place[1], panel.z = h3dk.c[h3p.goal_index].place[2];
				play_face(&eye, &panel);
			}
			if (h3s.clock % 30 < 4)
				buttons |= PLAY_BUTTON_ACTION;
			if (h3p.at_goal_since == NONE || h3p.at_goal_since > h3s.clock)
				h3p.at_goal_since = h3s.clock;
			/* (pressed 5 s from 0.7 units in front with nothing - 040's factory_a_middle_switch03 -: from 1.3) */
			if (control_front_sign(h3p.goal_index) && h3p.at_goal_since != NONE && h3s.clock - h3p.at_goal_since == 150)
			{
				h3p.goal.x = h3dk.c[h3p.goal_index].place[0] + 1.3f * (float)control_front_sign(h3p.goal_index) * cosf(h3dk.c[h3p.goal_index].yaw);
				h3p.goal.y = h3dk.c[h3p.goal_index].place[1] + 1.3f * (float)control_front_sign(h3p.goal_index) * sinf(h3dk.c[h3p.goal_index].yaw);
				h3p.path_valid = FALSE;
			}
			if (h3dk.c[h3p.goal_index].last_use >= h3p.goal_since)
			{
				run_event("device", "the player opened the door by its control: walks on");
				h3p.goal_kind = _play_goal_none;
				h3p.path_valid = FALSE;
			}
			else if (h3s.clock - h3p.goal_since > 600)
				play_give_up("pressed the control 20 s, nothing");
		}
		else if (h3p.goal_kind == _play_goal_device || h3p.goal_kind == _play_goal_vehicle)
		{
			if (h3p.at_goal_since == NONE || h3p.at_goal_since > h3s.clock)
				h3p.at_goal_since = h3s.clock;
			/* (a switch faced while pressed, as a control) */
			/* (a control is faced even with an enemy in sight - on 010 he pressed dc_cov_dam_generator 17 s facing the dam's
			Brutes (aim 0.08-0.21, the press needs 0.5) and gave it up; its front side not told apart, so the goal was the
			control's own place and the rule above did not hold) */
			if (h3p.goal_kind == _play_goal_device && (h3p.enemy == NONE || h3p.goal_face.x != h3p.goal.x || h3p.goal_face.y != h3p.goal.y ||
				(h3p.goal_index >= 0 && h3p.goal_index < h3s.object_count && h3s.objects[h3p.goal_index].type == 8)))
			{
				/* (the goal may be the place in front of a control: faced is the control) */
				real_point3d device = h3p.goal_face;

				play_face(&eye, &device);
			}
			/* (there: the action button, as a player uses a switch or boards) */
			/* (at a vehicle's seat, the button held 1.5 s each 4 s (Halo 3 boards by a held RB, as the sweep's
			boarding does) and nothing while he is in it - the Hornet: on 100 he pressed at
			hornet_d's entrance (the engine's nearby seat hornet_d), and a press 1 s later, while the boarding animation played,
			moved him on to hornet_p_l, the seat beside it (the action button in a seat switches seats); three times, then the
			Hornet was given up. HALO_H3_PLAY_SEAT_PRESS_WAIT=0: a press each second, as before) */
			static int press_wait = -1;

			if (press_wait < 0)
				press_wait = !(getenv("HALO_H3_PLAY_SEAT_PRESS_WAIT") && !atoi(getenv("HALO_H3_PLAY_SEAT_PRESS_WAIT")));
			if (press_wait && h3p.goal_kind == _play_goal_vehicle && (object_get(unit)->object.parent_object_index != NONE || h3s.clock % 120 >= 45))
				;
			else if (h3s.clock % 30 < 10 || (press_wait && h3p.goal_kind == _play_goal_vehicle))
			{
				/* (a vehicle: the action button, else - none seats him in 3 s - the pad's other buttons in turn; the one that
				did is logged) */
				int const others[5] = { PLAY_BUTTON_ACTION, 64, 16, 256, 128 };

				h3p.vehicle_button = h3p.goal_kind == _play_goal_vehicle ? others[((h3s.clock - h3p.at_goal_since) / 90) % 5] : PLAY_BUTTON_ACTION;
				buttons |= h3p.vehicle_button;
				if (h3s.clock % 30 == 0)
				{
					h3p.presses++;
					if (h3p.goal_kind == _play_goal_vehicle && !h3p.vehicle_told &&
						((1 << object_get(h3p.goal_index)->object.type) & _object_mask_unit))
					{
						short seat = NONE, state = unit_find_nearby_seat(unit, h3p.goal_index, &seat);
						struct unit_definition *definition = unit_definition_get(object_get(h3p.goal_index)->definition_index);

						h3p.vehicle_told = TRUE;
						run_event("vehicle", "the player at the %s's seat entrance presses the action button: the engine's nearby seat %s (state %d)",
							tag_get_name(object_get(h3p.goal_index)->definition_index), seat >= 0 && seat < definition->unit.seats.count ?
							TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat)->label : "none", (int)state);
					}
					if (h3p.goal_kind == _play_goal_device && !h3p.device_pressed[h3p.goal_index])
					{
						h3p.device_pressed[h3p.goal_index] = TRUE;
						run_event("device", "the player at %s pressed the action button", h3s.objects[h3p.goal_index].name);
					}
				}
			}
			/* (20 s from the goal's choice gave up a device reached after a 23 s walk on its first tick there
			(010, the dam's generator): 20 s of it, and at least 10 s pressing at it) */
			if (h3s.clock - h3p.goal_since > 600 && h3s.clock - h3p.at_goal_since > 300 && h3p.goal_kind == _play_goal_device)
				play_give_up("pressed 20 s, the script still waits");
			/* (a vehicle he cannot get into: another goal - the wait's other way, a volume -) */
			if (h3p.goal_kind == _play_goal_vehicle && h3p.vehicle_told && h3s.clock - h3p.at_goal_since > 600)
				play_give_up("pressed 20 s at its seat, not in");
		}

		/* headway: the goal 1 unit nearer within 5 s; else jump, side-step; 25 s: given up */
		if (distance + 1.0f < h3p.best_distance)
		{
			h3p.best_distance = distance;
			h3p.headway_clock = h3s.clock;
		}
		else if (distance > reach && h3s.clock - h3p.headway_clock > 150 && !seated)
		{
			long stuck = h3s.clock - h3p.headway_clock;

			if (stuck % 60 < 8)
			{
				buttons |= PLAY_BUTTON_JUMP;
				if (stuck % 60 == 0)
					h3p.jumps++;
			}
			if ((stuck / 120) % 2 == 1)
			{
				/* (a side-step: the stick turned a quarter, the way changing every 8 s) */
				float s = ((stuck / 240) % 2) ? 1.0f : -1.0f;
				float t = lx;

				lx = s * ly, ly = -s * t;
			}
			if (stuck == 151)
				h3p.path_clock = -100000;
			/* (no headway for 8 s with a closed door beside him that a control works: the control
			walked to and pressed, as a player opens it. HALO_H3_PLAY_DOOR_CONTROLS=0: not) */
			if (stuck == 240 && h3p.goal_kind != _play_goal_control && !(HALO_ENV_TICK("HALO_H3_PLAY_DOOR_CONTROLS") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_DOOR_CONTROLS"))))
			{
				real_point3d at;
				char const *door = "";
				long control = play_door_control(&here, &at, &door);

				if (control != NONE)
				{
					char why[96];

					snprintf(why, sizeof(why), "which opens %s, shut in his way", door);
					play_goal_set(_play_goal_control, control, &at, why);
				}
			}
			if (stuck > 750)
			{
				char ahead[200];

				play_ahead(unit, &here, &waypoint, ahead, sizeof(ahead));
				h3p.stuck_count++;
				run_event("stuck", "no headway toward the %s goal at %.1f %.1f %.1f for 25 s (%s); he is at %.1f %.1f %.1f, %.1f units away, path %s "
					"(%d steps); ahead: %s", play_goal_names[h3p.goal_kind], h3p.goal.x, h3p.goal.y, h3p.goal.z, h3p.goal_why, here.x, here.y, here.z,
					distance, h3p.path_valid ? "found" : "none (straight at it)", h3p.path_valid ? (int)h3p.path.step_count : 0, ahead);
				/* (HALO_H3_PLAY_NAV_ASSIST=1: a trigger volume he cannot walk to - the harness's own navigation limit, or
				something in the way the stuck line names - he is put in it, counted, so the run sees what comes after;
				0 (the default): given up) */
				if (h3p.goal_kind == _play_goal_volume && HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST") && atoi(HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST")))
				{
					long volume = h3p.goal_index;

					/* (a goal in a BSP not made, walked toward by the zone set's trigger volume first: put in that volume,
					not past it - 070's assist into vol_bb_start passed bb_player_door, which 070vd_scarab_over_wall_intro waits to see
					open, and the door's BSP was never made again. HALO_H3_PLAY_ASSIST_ZONE_FIRST=0: the goal, as before) */
					if (h3p.sub_valid && h3p.sub_volume >= 0 && h3p.sub_volume < h3s.volume_count && !player_in_volume(h3p.sub_volume) &&
						!(HALO_ENV_TICK("HALO_H3_PLAY_ASSIST_ZONE_FIRST") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_ASSIST_ZONE_FIRST"))))
						volume = h3p.sub_volume;

					h3p.nav_assists++;
					run_event("assist", "nav #%ld: the player put in %s (no headway for 25 s; ahead: %s)", h3p.nav_assists, h3s.volumes[volume].name, ahead);
					if (object_get(unit)->object.parent_object_index != NONE)
						unit_scripting_exit_vehicle(unit);
					object_get_origin(unit, &h3p.assist_from);
					run_move(unit, volume, "the play harness's navigation assist");
					h3p.assist_volume = volume;
					h3p.assist_clock = h3s.clock;
					h3p.assist_put_backs = campaign_put_backs();
					h3p.assist_deaths = h3p.deaths;
					h3p.assist_played = h3p.played_ticks;
					h3p.goal_kind = _play_goal_none;
					h3p.path_valid = FALSE;
				}
				/* (a device or control goal - a switch, a lift's control - he cannot walk to: with the assist on, put
				on the place in front of it in this BSP, counted as an assist (100's tower1_eleswitch_bottom given up behind
				object 39 at lock A, 11 units off). HALO_H3_PLAY_DEVICE_ASSIST=0: given up, as before) */
				/* (a dropship's seat entry he cannot walk to - 010's Pelican hovers over the dam's edge, a run stuck
				16 units off behind the dam's walls -: with the assist on, put on the entry marker (cause "pelican bay"), where the
				held action button boards it) */
				else if (h3p.goal_kind == _play_goal_vehicle && distance < 60.0f && HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST") &&
					atoi(HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST")) && object_try_and_get(h3p.goal_index) &&
					!((1 << object_get(h3p.goal_index)->object.type) & _object_mask_unit))
				{
					real_point3d bay = h3p.goal;
					int ring;

					bay.z -= 0.5f;
					/* (the stand-in's bay cannot be stood on: ground beside the entry - 1.5 .. 2.5 units off, up to 4 under, not in
					a kill volume - when there is some (on 010 he fell through the bay into the dam's kill volume)) */
					for (ring = 0; ring < 16; ring++)
					{
						struct collision_result floor;
						real_point3d at = h3p.goal;
						float angle = (float)(ring % 8) * 0.785398f, r = ring < 8 ? 1.5f : 2.5f;

						at.x += r * cosf(angle), at.y += r * sinf(angle), at.z += 0.5f;
						if (floor_probe(&at, 5.0f, FALSE, FALSE, &floor) && !h3_campaign_point_killed(&floor.point))
						{
							bay = floor.point;
							bay.z += 0.05f;
							break;
						}
					}
					h3p.nav_assists++;
					run_event("assist", "nav #%ld: the player put at the dropship's seat entry %.1f %.1f %.1f (pelican bay; no headway for 25 s; ahead: %s)",
						h3p.nav_assists, bay.x, bay.y, bay.z, ahead);
					object_get_origin(unit, &h3p.assist_from);
					object_set_position(unit, &bay, NULL, NULL);
					campaign_put_back_still(unit);
					h3p.headway_clock = h3s.clock;
					h3p.best_distance = 1.0e9f;
				}
				else if ((h3p.goal_kind == _play_goal_device || h3p.goal_kind == _play_goal_control) && distance < 60.0f &&
					HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST") && atoi(HALO_ENV_TICK("HALO_H3_PLAY_NAV_ASSIST")) &&
					!(HALO_ENV_TICK("HALO_H3_PLAY_DEVICE_ASSIST") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_DEVICE_ASSIST"))) && play_device_assist(unit, ahead))
					;
				else
					play_give_up("nav limit");
			}
		}
	}
	/* (050's dock - with the ally rules on (with HALO_H3_ALLY_JOIN=0 and
	HALO_H3_ALLY_AWAKE_RANGE=0 the same binary walks it), the Arbiter no longer at his side, the walker stepped off the dock
	edge into kill_volume_workertown on the way to tv_wt_05, 38 times in a row in the mortal run. A player does not walk
	into a kill volume: a step whose ground 1.2 units ahead - or, with none within 40, the point 8 units under it - is in an
	enabled kill volume is not taken (the stick let go; the headway rule's side-steps and the nav limit go on).
	HALO_H3_PLAY_EDGE_GUARD=0: not) */
	/* (and at 2.5 units, and a jump not made then: 050's trace - he jumped at the dock's edge (the headway rule) and the jump
	carried him over it with the stick let go) */
	/* (the lift ridden - a platform he went to work for a waiting script (100's tower1_elevator by its bottom
	switch) that moves while he stands on it (within 3.5 units across of its place, his feet within 3 of its floor's height
	or over it): he stands still until it has not moved for 1 s, 25 s at most; before, the next goal (vol_lock_a02_init up
	the shaft) walked him off it as it rose. HALO_H3_PLAY_RIDE=0: walked on, as before) */
	if (h3p.lift_machine > 0 && h3p.lift_machine <= h3d.count && !(HALO_ENV_TICK("HALO_H3_PLAY_RIDE") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_RIDE"))))
	{
		struct h3d_machine const *m = &h3d.machines[h3p.lift_machine - 1];
		float dx = here.x - m->place[0], dy = here.y - m->place[1];

		if (h3p.ride_machine != h3p.lift_machine)
		{
			if (fabsf(m->position - h3p.lift_position) > 0.001f && dx * dx + dy * dy < 3.5f * 3.5f && here.z > m->place[2] - 3.0f && !seated)
			{
				h3p.ride_machine = h3p.lift_machine;
				h3p.ride_since = h3s.clock;
				h3p.ride_still = 0;
				h3p.ride_position = m->position;
				h3p.rides++;
				run_event("ride", "the player rides %s (position %.2f, he at %.1f %.1f %.1f)", m->name >= 0 && m->name < h3s.object_count ?
					h3s.objects[m->name].name : "?", (double)m->position, here.x, here.y, here.z);
			}
			else if (h3s.clock - h3p.lift_since > 1800 || h3s.clock < h3p.lift_since)
				h3p.lift_machine = 0;
		}
		if (h3p.ride_machine && h3p.ride_machine == h3p.lift_machine)
		{
			h3p.ride_still = fabsf(m->position - h3p.ride_position) < 0.0005f ? h3p.ride_still + 1 : 0;
			h3p.ride_position = m->position;
			if (h3p.ride_still >= 30 || h3s.clock - h3p.ride_since > 750 || h3s.clock < h3p.ride_since)
			{
				run_event("ride", "the ride ends (position %.2f after %.1f s; he at %.1f %.1f %.1f)", (double)m->position,
					(h3s.clock - h3p.ride_since) / 30.0, here.x, here.y, here.z);
				h3p.ride_machine = 0;
				h3p.lift_machine = 0;
				h3p.path_valid = FALSE;
				h3p.best_distance = 1.0e9f;
				h3p.headway_clock = h3s.clock;
			}
			else
			{
				lx = ly = 0.0f;
				buttons &= ~PLAY_BUTTON_JUMP;
				h3p.headway_clock = h3s.clock;
			}
		}
	}
	if (!seated && h3p.goal_kind != _play_goal_none)
		play_steer(unit, &here, &lx, &ly, &buttons);
	if ((lx != 0.0f || ly != 0.0f) && !seated && !(HALO_ENV_TICK("HALO_H3_PLAY_EDGE_GUARD") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_EDGE_GUARD"))))
	{
		float yaw = (float)player_control_get(0)->desired_angles.yaw + atan2f(-lx, ly);
		real_point3d ahead = here, land = here;
		struct collision_result hit;
		boolean killed = FALSE, drop = FALSE;
		int step;
		/* (a drop - ground more than 4 units under his feet, or none within 40 inside the made BSP's space - is not
		walked off unless his way goes down: the waypoint and the goal both lower. On 110 he walked off the reactor's platforms
		toward tv_re_02 over the goo, an earlier 010 fall at tv_jw_09: "straight on" at a goal over no ground. HALO_H3_PLAY_DROP_GUARD=0:
		not) */
		static int drop_guard = -1;
		boolean down = waypoint_z_ok && h3p.goal.z < here.z - 2.0f && waypoint_z < here.z - 2.0f;

		if (drop_guard < 0)
			drop_guard = !(getenv("HALO_H3_PLAY_DROP_GUARD") && !atoi(getenv("HALO_H3_PLAY_DROP_GUARD")));
		for (step = 0; step < 2 && !killed && !drop; step++)
		{
			float reach = step ? 2.5f : 1.2f;

			ahead = here;
			ahead.x += reach * cosf(yaw);
			ahead.y += reach * sinf(yaw);
			ahead.z += 1.0f;
			if (floor_probe(&ahead, 40.0f, TRUE, FALSE, &hit))
			{
				land = hit.point;
				drop = drop_guard && !down && here.z - hit.point.z > 4.0f;
			}
			else
			{
				struct location location;

				land = ahead, land.z -= 9.0f;
				scenario_location_from_point(&location, &ahead);
				drop = drop_guard && !down && location.cluster_index != NONE;
			}
			land.z += 0.3f;
			killed = h3_campaign_point_killed(&land) || (drop_guard && play_script_killed(&land));
		}
		/* (runs on 110 refused 1209 steps, on 120 1688, and stood until the assist. A refused
		step tries the ways 45 and 90 degrees to either side first: the first with ground within 4 units under it and no kill
		volume is walked. HALO_H3_PLAY_DROP_SIDESTEP=0: not, as before) */
		if (drop && !killed && !(HALO_ENV_TICK("HALO_H3_PLAY_DROP_SIDESTEP") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_DROP_SIDESTEP"))))
		{
			static float const turns[4] = { 0.785f, -0.785f, 1.571f, -1.571f };
			int t;

			for (t = 0; t < 4; t++)
			{
				float side = yaw + turns[t];
				boolean bad = FALSE;

				for (step = 0; step < 2 && !bad; step++)
				{
					real_point3d probe = here;
					struct collision_result under;

					probe.x += (step ? 2.5f : 1.2f) * cosf(side);
					probe.y += (step ? 2.5f : 1.2f) * sinf(side);
					probe.z += 1.0f;
					if (!floor_probe(&probe, 40.0f, TRUE, FALSE, &under) || here.z - under.point.z > 4.0f)
						bad = TRUE;
					else
					{
						under.point.z += 0.3f;
						bad = h3_campaign_point_killed(&under.point) || play_script_killed(&under.point);
					}
				}
				if (!bad)
				{
					float c = cosf(turns[t]), sn = sinf(turns[t]), nx, ny;

					/* (the stick turned by the same angle: yaw + atan2(-lx, ly)) */
					nx = lx * c - ly * sn;
					ny = lx * sn + ly * c;
					lx = nx, ly = ny;
					h3p.drop_sidesteps++;
					drop = FALSE;
					break;
				}
			}
		}
		if (drop && !killed)
		{
			buttons &= ~PLAY_BUTTON_JUMP;
			h3p.drop_refusals++;
			if (h3s.clock - h3p.drop_logged >= 300 || h3s.clock < h3p.drop_logged)
			{
				h3p.drop_logged = h3s.clock;
				run_event("edge", "the step toward %.1f %.1f %.1f is not taken: a drop (ground at %.1f, his feet at %.1f; %ld so far)", ahead.x, ahead.y,
					ahead.z - 1.0f, land.z - 0.3f, here.z, h3p.drop_refusals);
			}
			lx = ly = 0.0f;
		}
		if (killed)
		{
			buttons &= ~PLAY_BUTTON_JUMP;
			h3p.edge_refusals++;
			if (h3s.clock - h3p.edge_logged >= 300 || h3s.clock < h3p.edge_logged)
			{
				h3p.edge_logged = h3s.clock;
				run_event("edge", "the step toward %.1f %.1f %.1f is not taken: the ground ahead (%.1f %.1f %.1f) is in a kill volume (%ld so far)",
					ahead.x, ahead.y, ahead.z - 1.0f, land.x, land.y, land.z - 0.3f, h3p.edge_refusals);
			}
			lx = ly = 0.0f;
		}
	}
	/* (a test: HALO_H3_PLAY_HOLD_FIRE=1 - he never fires or throws: 120's boss fight must not end without a shot) */
	{
		static int hold_fire = -1;

		if (hold_fire < 0)
			hold_fire = getenv("HALO_H3_PLAY_HOLD_FIRE") && atoi(getenv("HALO_H3_PLAY_HOLD_FIRE"));
		if (hold_fire)
			buttons &= ~(unsigned long)(PLAY_BUTTON_FIRE | PLAY_BUTTON_GRENADE);
	}
	/* (firing an empty weapon - no round loaded, none left (on 040: the insertion's rocket launcher spent, he
	held the trigger on it for 6 minutes on the Scarab's deck) -: the other weapon (Y, 64), once every 2 s.
	HALO_H3_PLAY_EMPTY_SWITCH=0: not) */
	if ((buttons & PLAY_BUTTON_FIRE) && h3s.clock % 60 == 0 && !(HALO_ENV_TICK("HALO_H3_PLAY_EMPTY_SWITCH") && !atoi(HALO_ENV_TICK("HALO_H3_PLAY_EMPTY_SWITCH"))))
	{
		struct unit_datum *u = (struct unit_datum *)object_get(unit);
		short slot = u->unit.current_weapon_index;
		long weapon = slot >= 0 && slot < MAXIMUM_WEAPONS_PER_UNIT ? u->unit.weapon_object_indices[slot] : NONE;
		struct weapon_datum *w = weapon != NONE ? weapon_try_and_get(weapon) : NULL;

		if (w && weapon_definition_get(object_get(weapon)->definition_index)->weapon.magazines.count > 0 &&
			w->weapon.magazines[0].rounds_loaded <= 0 && w->weapon.magazines[0].rounds_total <= 0)
		{
			buttons = (buttons & ~(unsigned long)PLAY_BUTTON_FIRE) | 64;
			run_event("weapon", "his weapon is empty: the other one (Y)");
		}
	}
	if (lx != 0.0f || ly != 0.0f || buttons)
		test_input_hold_pad(lx, ly, 0.0f, 0.0f, buttons, 3);
}

static void play_summary_line(void)
{
	if (!h3p.on)
		return;
	run_event("summary", "play: nav assists %ld", h3p.nav_assists);
	run_event("summary", "play: steered around %ld ticks, hopped %ld, drops refused %ld (side steps %ld)", h3p.steer_ticks, h3p.steer_jumps,
		h3p.drop_refusals, h3p.drop_sidesteps);
	/* (the giant, lift and hop counts) */
	run_event("summary", "play: hops refused at a drop %ld, lifts ridden %ld, device assists %ld, giant deck assists %ld", h3p.hop_refusals, h3p.rides, h3p.device_assists, h3p.giant_deck_assists);
	run_event("summary", "play: stalls %ld, forced waits %ld (%ld of them on what is not known here), stuck %ld, goals given up %ld, "
		"falls %ld, jumps %ld, action presses %ld, grenades %ld, path searches %ld (%ld found none, %ld walked unsmoothed)", h3p.stalls, h3p.forced,
		h3p.forced_unknown, h3p.stuck_count, h3p.gave_up, h3p.fell, h3p.jumps, h3p.presses, h3p.grenades, h3p.path_searches,
		h3p.path_failures, h3p.path_raw);
}
