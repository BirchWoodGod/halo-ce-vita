/* mpbots_tactics.h: (port) the multiplayer bots' routes, vantage points and roles
(port/common/modes/mpbots/game/mpbots_routes.c, mpbots_vantage.c, mpbots_roles.c), for mpbots.c,
whose bots they steer: a bot's goal (a defender's post, a vantage point to
hold) and the way its path searches go there (a lane's waypoint). Nothing
here is game state: each map's lanes and vantage points are made again from
the level as the bots' first ticks of a game run, and each bot's part from
its index, its team and its own seeded random numbers, so the bots do the
same from run to run (HALO_FIXED_TICK). */
#ifndef HALO_MPBOTS_TACTICS_H
#define HALO_MPBOTS_TACTICS_H

/* ---------- the setting (mpbots.routes) */

enum
{
	/* every bot the shortest way (the bots before: all down the middle) */
	_mpbots_routes_direct = 0,
	/* the attackers spread over the map's lanes: the direct route and up to
	two side lanes */
	_mpbots_routes_lanes,
	/* most the direct route, every third attacker a side lane */
	_mpbots_routes_mixed,
	NUMBER_OF_BOTS_ROUTES,
};

/* a bot's part in its team (mpbots_roles.c) */
enum
{
	/* the game's objective (the flag, the hill, the ball, the race) */
	_mpbots_role_attacker = 0,
	/* CTF: about its team's flag stand; King of the Hill: over the hill from
	a vantage point */
	_mpbots_role_defender,
	/* a vantage point held, scanning, then another */
	_mpbots_role_sniper,
	/* Slayer: about the map, after the enemy */
	_mpbots_role_roamer,
	NUMBER_OF_BOTS_ROLES,
};

/* what kind of a precision weapon the bot holds (mpbots.c's
mpbots_weapon_precision, from the weapon's tag) */
enum
{
	/* none: the bot as before */
	_mpbots_precision_none = 0,
	/* a zoom and a bullet (the pistol): a vantage point near, held a little
	while, by a roamer */
	_mpbots_precision_mid,
	/* a scope and a bullet (the sniper rifle): a vantage point, held */
	_mpbots_precision_long,
	/* a zoom and one slow projectile (the rocket launcher) */
	_mpbots_precision_heavy,
};

/* the most waypoints a lane goes by, side lanes, vantage points kept a map,
places they are scored by (the flag stands, the hills, the ball's spawns,
the direct route), and points of the direct route kept */
#define MPBOTS_LANE_WAYPOINTS 2
#define MPBOTS_SIDE_LANES 2
#define MPBOTS_VANTAGE_MAXIMUM 6
#define MPBOTS_PLACES_MAXIMUM 16
#define MPBOTS_ROUTE_POINTS 17

/* ---------- what mpbots.c tells */

/* a map's start and end (mpbots.c's mpbots_initialize_for_new_map and
mpbots_dispose_from_old_map): all forgotten; the walkable graph's memory let go */
void mpbots_tactics_initialize_for_new_map(void);
void mpbots_tactics_dispose_from_old_map(void);
/* once a bots' tick, before the bots: the setting, the map's lanes and
vantage points made a bounded step a tick, and the teams' roles */
void mpbots_tactics_update(void);
/* a bot made for a player (mpbots_bot_reset: its index, its player), and a bot
dead (its vantage point let go, its lane's waypoints forgotten) */
void mpbots_tactics_bot_reset(long bot_index, long player_index);
void mpbots_tactics_bot_dead(long bot_index);

/* mpbots_choose_goal: a defender's post or a vantage point the bot goes to (and
holds), with its surface; FALSE for none (the game's goals as before) */
boolean mpbots_tactics_goal(long bot_index, long player_index, real_point3d const *position, real_point3d *goal,
	long *surface_index);
/* mpbots_search_ask, on foot to the goal given (an objective, a roaming place,
an enemy last seen): the waypoint of the bot's lane its search goes to
instead, into *goal and *surface_index; FALSE for the goal itself */
boolean mpbots_routes_search_goal(long bot_index, real_point3d const *start, real_point3d *goal, long *surface_index);
/* mpbots_follow_path, each tick: TRUE when the bot has come to its lane's
waypoint (or gave it up): a new path, on to the goal */
boolean mpbots_routes_waypoint_reached(long bot_index, real_point3d const *position);
/* mpbots_search_take: a search's answer for the goal it went to, reached or not
and its surfaces all tried (spent): TRUE when that was a waypoint or a
vantage point now given up (a new search, on to the goal) */
boolean mpbots_tactics_search_answer(long bot_index, real_point3d const *goal, boolean reached, boolean spent);
/* mpbots_bot_walk, standing (not moving): where the bot looks, at a vantage
point or a post (towards the places it watches), turned into *yaw and *pitch */
void mpbots_tactics_look(long bot_index, real_point3d const *position, long now, real *yaw, real *pitch);
/* mpbots_bot_update, fighting on foot: at its vantage point the bot stays
there (*moving, *direction and *throttle changed), and leaves it when the
enemy comes this near */
void mpbots_tactics_fight(long bot_index, real_point3d const *position, real target_distance, boolean *moving,
	real *direction, real *throttle);
/* mpbots_choose_goal, first: off its vantage point when it is time (its
weapon changed, nearly empty, hurt, its time up), whatever it goes for
meanwhile (a powerup, a vehicle); and whether it holds one now (mpbots_
powerup_goal: a health pack alone takes it off it) */
void mpbots_tactics_check(long bot_index, long player_index);
boolean mpbots_tactics_holding(long bot_index);
/* mpbots_choose_goal: the game's objective comes first now (the flag or the
ball carried, its own flag to bring back, its carrier to chase): off its
vantage point */
void mpbots_tactics_objective(long bot_index);
/* mpbots_target_score: how much further the bot sees an enemy (1 as before;
more through its scope at its vantage point) */
real mpbots_tactics_sight_scale(long bot_index);
/* mpbots_report, each minute: debug.txt's tactics line */
void mpbots_tactics_report(long now);

/* squads (mpbots_squads.c), team games: mpbots_bot_update, the enemy the bot
sees (or, hurt, where it is: enemy_player_index NONE) called out to its
team; mpbots_target_score, whether a teammate called this enemy out just now
(the bots fight the same one); mpbots_choose_goal, a place a teammate called
to help at and the squad's leader to follow (Slayer's roamers), and in CTF,
on the way to the enemy flag at home (`objective`), where an attacker holds
for its partner coming up behind - each TRUE with the goal and its surface */
void mpbots_squads_callout(long bot_index, long enemy_player_index, real_point3d const *point, long surface_index);
boolean mpbots_squads_focus(long bot_index, long enemy_player_index);
boolean mpbots_squads_help_goal(long bot_index, real_point3d const *position, real_point3d *goal, long *surface_index);
boolean mpbots_squads_follow_goal(long bot_index, real_point3d const *position, real_point3d *goal,
	long *surface_index);
boolean mpbots_squads_pace_goal(long bot_index, real_point3d const *position, real_point3d const *objective,
	real_point3d *goal, long *surface_index);
/* mpbots_ctf_goal: whether only the flag carrier's partner and the two bots
nearest it escort it (squads on), and whether the bot is the carrier's
partner (it escorts it before others) */
boolean mpbots_squads_escorts_limited(void);
boolean mpbots_squads_partner_of(long bot_index, long player_index);

/* ---------- between the three files */

/* a bot's part: its role and lane, its lane's waypoints, its vantage point */
struct mpbots_tactics_bot
{
	long player_index;
	unsigned long random;
	/* its team (0 in a game without teams), its role, its lane (0 the direct
	route, 1 and 2 the side lanes) and its place among its team's attackers */
	long team;
	short role;
	short lane;
	short rank;
	/* lanes: the waypoint its searches go by (of its lane's, NONE for
	none), since when; the waypoints passed this life; the lane given up this
	life (a waypoint it found no way to, or did not come to) */
	short waypoint;
	long waypoint_tick;
	boolean passed[MPBOTS_LANE_WAYPOINTS];
	boolean lane_given_up;
	/* vantage: the point it goes to (NONE for none), since when, when it got
	there (0 before) and for how long it holds it; none until then (after
	one), the last held, and those it found no way to, not until then */
	short vantage;
	long vantage_tick;
	long hold_tick;
	long hold_ticks;
	long rest_until_tick;
	short last_vantage;
	unsigned long failed_vantages;
	long failed_until_tick;
	/* the precision weapon it holds the vantage point for (mpbots_weapon_
	precision: none for its role's, a sniper's or a King defender's) */
	short vantage_weapon;
	/* the precision weapon of the vantage point it rests from (a sniper
	rifle taken up after a pistol's: no rest) */
	short rest_weapon;
	/* looking about there: at which watched place, until when */
	short look_place;
	long look_until_tick;
	/* a defender's post (of its team's), until when */
	short post;
	long post_until_tick;
	/* squads (mpbots_squads.c; team games): its squad among its team's
	attackers or roamers (NONE for none), its partner there (a bot's index:
	the leader's its second, the others' the leader; NONE alone), whether
	it leads; the teammate it follows (where it last went to); the place a
	teammate called that it goes to, until when; when it last called out */
	short squad;
	long partner;
	boolean leader;
	real_point3d follow_point;
	long follow_surface;
	real_point3d help_point;
	long help_surface;
	long help_until_tick;
	long callout_tick;
	/* CTF: held for its partner (mpbots_squads_pace_goal): where, since when
	(0 not), the ticks held this life */
	real_point3d pace_point;
	long pace_surface;
	long pace_tick;
	long pace_ticks;
};

extern struct mpbots_tactics_bot mpbots_tactics_bots[];

/* the map's walkable graph, while the lanes and vantage points are made
(mpbots_routes.c; let go once made): a node a walkable surface of the
structure (its middle, area, how flat, reached from the first base), and its
neighbours, the walkable surfaces across its edges */
struct mpbots_graph_node
{
	real_point3d middle;
	real area;
	real normal_k;
	long surface_index;
	/* the cost of the way from the first base (REAL_MAX: not reached) */
	real cost;
	/* across the direct route: how far from it, on which side, and how far
	along it (0 at the first base, 1 at the second) */
	real route_distance;
	real route_side;
	real route_along;
};

struct mpbots_graph
{
	long node_count;
	struct mpbots_graph_node *nodes;
	long *link_first;
	long *links;
	long link_count;
};

extern struct mpbots_graph mpbots_graph;

/* the map's places the bots care about (mpbots_vantage.c): the vantage points
are scored by what they see of them, and look at them */
struct mpbots_place
{
	real_point3d point;
	real weight;
	char const *name;
};

/* what is known of the map once made (mpbots_routes.c): ready, the bases, the
direct route (points along it, its length), and whether it has lanes */
struct mpbots_routes_map
{
	boolean ready;
	boolean has_bases;
	real_point3d bases[2];
	long base_surfaces[2];
	long route_point_count;
	real_point3d route_points[MPBOTS_ROUTE_POINTS];
	real route_length;
	long lane_count;
};

extern struct mpbots_routes_map mpbots_routes_map;

/* mpbots_routes.c's: the setting (read once a second: mpbots_routes_read_setting);
the map's routes made a step a tick (TRUE once made), the graph let go
(once the vantage points are made too), all forgotten (a new map) */
short mpbots_routes_mode(void);
void mpbots_routes_read_setting(void);
boolean mpbots_routes_step(void);
boolean mpbots_routes_graph_made(void);
void mpbots_routes_release_graph(void);
void mpbots_routes_reset(void);
/* the lane (0 the direct route) of the bot of this rank among its team's
attackers without squads, and of the squad of this rank with them
(mpbots_squads.c: two bots a squad), by the setting; a lane's name; a side
lane's waypoint (FALSE past its last) */
short mpbots_routes_lane_for_rank(short rank);
short mpbots_routes_lane_for_squad(short squad, short team);
char const *mpbots_routes_lane_name(short lane);
boolean mpbots_routes_lane_waypoint(long lane_index, long waypoint, real_point3d *point);
/* a search to the bot's waypoint found no way: the lane given up (TRUE when
the goal was its waypoint) */
boolean mpbots_routes_search_failed(long bot_index, real_point3d const *goal);
/* the direct route's polyline: how far along (0 to 1) and
how far off it (signed: the side) a point is */
void mpbots_routes_place_on_route(real_point3d const *point, real *along, real *offset);
/* a point's ground: the walkable surface under it (NONE for none), and the
point there */
long mpbots_routes_ground(real_point3d const *point, real_point3d *ground);
/* (debug: HALO_MPBOT_ROLES=0, neither roles nor vantage points: the bots as
before but for their routes) */
boolean mpbots_tactics_enabled(void);
/* the gametype's engine (game_engine_ctf ...), read once a tick */
long mpbots_tactics_game(void);
/* mpbots.c's: the precision of a weapon object (NONE: none) */
short mpbots_weapon_precision(long weapon_index);
/* a bot's next random number (its own, seeded by its index and the game's) */
unsigned long mpbots_tactics_random(struct mpbots_tactics_bot *state);

/* mpbots_squads.c's: the squads and partners made from the roles (mpbots_roles_
assign, once a second); a bot dead (its staging and help forgotten); all
forgotten (a new map); debug.txt's squads line (mpbots_tactics_report) */
void mpbots_squads_assign(void);
/* the squad of the attacker or roamer of this rank among its team's
`attackers`: two to a squad, an odd one out in the squad before it */
short mpbots_squads_squad_for(short rank, long attackers);
/* whether squads are on at all (HALO_MPBOT_SQUADS, not 0) */
boolean mpbots_squads_on(void);
void mpbots_squads_bot_dead(long bot_index);
void mpbots_squads_reset(void);
void mpbots_squads_report(long now);

/* mpbots_vantage.c's: the map's vantage points made after the routes, a step a
tick (TRUE when done); its memory let go; and a bot's vantage point let go */
void mpbots_vantage_begin(void);
boolean mpbots_vantage_step(void);
void mpbots_vantage_dispose(void);
void mpbots_vantage_release(long bot_index, char const *why);
/* the vantage point for a bot of the role: the best not another's, near
`position` and no further than `maximum_distance` from it (NONE for none);
for a defender, one over its team's stand (CTF, a sniper rifle's) or the hill
(King: the game's goal), `objective` */
short mpbots_vantage_choose(long bot_index, real_point3d const *position, real_point3d const *objective,
	real maximum_distance);
/* a team's flag stand (the place the vantage points see; FALSE for none) */
boolean mpbots_vantage_stand(long team, real_point3d *point);
/* a vantage point's ground and surface; a defender's post of its team */
void mpbots_vantage_point(short vantage, real_point3d *point, long *surface_index);
boolean mpbots_vantage_post(long team, short post, real_point3d *point, long *surface_index);
long mpbots_vantage_post_count(long team);
long mpbots_vantage_count(void);
/* the places a vantage point sees (a bit a place), and the places */
unsigned long mpbots_vantage_sees(short vantage);
long mpbots_places_count(void);
struct mpbots_place const *mpbots_place_get(long index);
/* why a bot left its vantage point */
enum
{
	_mpbots_vantage_left_time = 0,
	_mpbots_vantage_left_enemy,
	_mpbots_vantage_left_ammunition,
	_mpbots_vantage_left_hurt,
	/* its precision weapon dropped or swapped for another */
	_mpbots_vantage_left_weapon,
	/* the game's objective first (the flag, the ball) */
	_mpbots_vantage_left_objective,
	_mpbots_vantage_left_other,
	NUMBER_OF_BOTS_VANTAGE_LEFT,
};

/* the statistics of debug.txt's tactics line */
struct mpbots_tactics_counts
{
	long lanes_taken;
	long waypoints_passed;
	long lanes_given_up;
	long vantages_chosen;
	long vantages_reached;
	long vantage_leaves[NUMBER_OF_BOTS_VANTAGE_LEFT];
	long vantage_failures;
	long posts_taken;
};

extern struct mpbots_tactics_counts mpbots_tactics_counts;

/* the platform layer's */
const char *config_string(char const *name);
void platform_log(char const *format, ...);
unsigned long long mpbots_time_us(void);
/* whether HALO_MPBOT_TRACE is set, read once (mpbots.c) */
boolean mpbots_tracing(void);

#endif
