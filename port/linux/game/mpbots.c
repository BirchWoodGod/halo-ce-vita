/*
MPBOTS.C

Computer players (bots) for multiplayer games: a local (split screen)
game's lobby takes as many as the settings ask for (mpbots.count, 0 by
default; mpbots_lobby.c adds and removes them, each the one player of a
virtual machine of the game's server), and each plays as a player does -
spawns, respawns, scores, is in the scores and the game's rules (Slayer, CTF, King of the Hill, Oddball, Race) - with its
controls from here instead of a controller: the game tick takes every bot's
action from mpbots_update_actions (players_update_before_game), where a
player's comes from its pad. A bot has no view: nothing is drawn for it.

What a bot does each tick, in a player's terms:

- It goes where the game's nav points show its team (and only
  that player): the flag to take or the base to bring it to, the hill, the
  ball or its carrier, the race's next point (game_engine_port_player_goals);
  in Slayer, about the map (the player starting locations, the weapon and
  item spawns).
- It walks the paths the campaign's AI finds: the engine's own pathfinding
  over the level's walkable surfaces (source/ai/path.c), which every stock
  multiplayer map carries (tool builds it with the structure BSP: Blood
  Gulch has 2807 walkable surfaces of 4916; only the AI's placements,
  encounters and firing positions, are missing). A bot that stops moving
  jumps and sidesteps, then finds another path. The multiplayer maps were
  never made for the AI, and the bots' searches read the map's navigation's
  copy of the walkable surfaces (ai_nav.c): those with no room above them (a
  floor going on under a wall: Longest's bases) closed a few a tick from the
  game's start, and those under scenery or a machine the path's obstacle
  avoidance once found no way past (Sidewinder's blast door between the
  bases) closed from then on. A goal on ground the walkable surfaces do not
  reach is gone to through a teleporter (Chiron TL34's rooms), else as near
  as they go and on with jumps. Bots in each other's way give way by their
  order.
- Ladders (port): Halo has climbable surfaces (collision_bsp's flag; a
  biped that jumps onto one it faces goes up it: bipeds.c) - Boarding
  Action has sixteen ladders, Wizard four, Longest two - and the walkable
  surfaces never
  go up one, so a ladder (its foot and the landing at its top found once a
  map) is to the searches as a teleporter: gone to when the goal is beyond
  the ground the search walks, climbed facing it with a jump now and then,
  then on to the landing. One no bot gets up after three tries (Damnation's
  climbable pipes) is left be. There is no other climbing: a stuck bot
  jumps and sidesteps as before (debug.txt's moves line counted what stood
  before stuck bots: low walls a jump clears were a few in a hundred).
- Regions, jumps and getting unstuck (port: ai_nav.c). The searches walk
  the AI's walkable surfaces alone; the bots know the level's regions (those
  surfaces joined across their edges, with the ramps and sills a biped walks
  on that the AI's leave out - opened to the bots' searches too - and none
  with no room above), and the hops between them: the teleporters, the
  ladders, and the jumps and drops a player takes (onto a crate or a ledge,
  over a railing, off a balcony), found from the regions' open edges and
  tested with rays, as high as the biped jumps crouched and as low as it
  falls unharmed. A goal in another region is gone to by the hops (a search
  over them), each taken at its entrance (a jump pressed at the edge, the
  feet tucked; a drop walked off); one no hop reaches is given up a while
  (the game's goals, a roaming place - none
  chosen again while it has no way), where a bot once walked as near as its
  search came and on into the wall between. Within a region a jump or a
  drop is taken as a shortcut when it is much shorter than the walk. A bot
  barely moving at a low wall jumps it at once; stuck a second, it jumps a
  low wall, walks round a tall one to the open side, then backs off aslant
  the other way, and gives its goal up a while the third time.
  debug.txt's play line has the goals with no way, the
  walls jumped and the shortcuts; the nav line the
  routes asked and the hops taken and failed.
- Weapons (port: mpbots_bot_weapons). A bot keeps the weapons it spawned
  with, and changes to the other when the one it holds is empty.

The simulation: a bot decides from the game state at the tick and its own
random numbers (seeded per bot and game), so the bots do the same in two
runs of the same input (HALO_TICK_HASH's fixed ticks). Nothing of a bot is in
the game state: multiplayer games are never saved. Bots are in local games
alone, which no other machine sees: no message of the network protocol
changes.

Bots are never players of the statistics: a game with bots in it, or one
they were in since its map loaded, is not recorded for Delta Stats
(game_events.c: a recording under way when one joins is let go unsent) and
no game list report is sent of it (game_engine.c).

The path searches - the part a bot's tick spends most of its time in - run
on a helper thread of their own (on the cores the system gives it), on the
level's static data only: a search
asked at one tick is taken at a later tick, and the tick never waits for
one (with HALO_FIXED_TICK, for a hash run, they run in the tick instead, so
the bots stay the same from run to run). debug.txt has each minute of play's
bot line: their ticks' time (us/tick), the searches and how many failed;
port: and its moves line: the times a bot stood stuck and what was before
it, the ladders and
their climbs, the bots the teleporters sent as the last way or by chance,
with its teleporters line (each teleporter's bots sent). The map's
teleporters are logged once.
*/

#include "halo_port_features.h"

#if HALO_MPBOTS

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "physics/physics.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "physics/collisions.h"
#include "physics/breakable_surfaces.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "physics/collision_bsp_definitions.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "game/player_queues_new.h"
#include "ai/path.h"
#include "devices/devices.h"
#include "devices/device_definitions.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "cache/cache_files.h"

#include "mpbots.h"

#include "ai_nav.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>

#include <xtl.h>

/* the platform layer's */
const char *config_string(char const *name);
long config_integer(char const *name);
void platform_log(char const *format, ...);
/* bumped as each map is loaded and unloaded (mpbots_initialize_for_new_map,
mpbots_dispose_from_old_map): what the bots found of a map is found again */
static unsigned long mpbots_map_generation;

/* a monotonic clock in microseconds, for the bots' own timings (debug.txt):
the performance counter (the platform layer's on the desktop ports) */
unsigned long long mpbots_time_us(void)
{
	LARGE_INTEGER counter, frequency;

	if (!QueryPerformanceCounter(&counter) || !QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
		return 0;
	return (unsigned long long)(counter.QuadPart / frequency.QuadPart) * 1000000ULL +
		(unsigned long long)(counter.QuadPart % frequency.QuadPart) * 1000000ULL / (unsigned long long)frequency.QuadPart;
}
/* game_engine.c's (port): the nav points a player is shown */
long game_engine_port_player_goals(long player_index, real_point3d *positions, long maximum);

/* ---------- constants */

#define MPBOTS_PI 3.14159265f
#define MPBOTS_DEGREES (MPBOTS_PI / 180.0f)
/* the most places a bot roams to (player starting locations, item spawns) */
#define MPBOTS_MAXIMUM_ROAM_POINTS 96
/* the path searches asked for at once, whose answers wait for their bots
(a search's state is 80 KB: the engine's 1024 nodes, heap and table) */
#define MPBOTS_SEARCH_SLOTS 3
/* the bots' size as the path searches know it (a biped's radius) */
#define MPBOTS_PATH_RADIUS 0.25f
/* the most teleporters a map's bots use (Chiron TL34 has 30), and ladders
(port: Boarding Action has 12) */
#define MPBOTS_MAXIMUM_TELEPORTERS 64
/* how near a path's step a bot is when it has reached it (across) */
#define MPBOTS_STEP_REACHED 0.35f
/* a pathfinding surface's flag: walkable (path.c's) */
#define MPBOTS_PATHFINDING_WALKABLE_BIT 6
/* a collision surface's flag: climbable (collision_bsp.c's) */
#define MPBOTS_COLLISION_SURFACE_CLIMBABLE_BIT 2
/* port: a biped's knees and chest above its feet (a unit is three metres:
the Master Chief stands 0.7), the heights a stuck bot looks for a wall at;
a wall below the chest is one a jump clears */
#define MPBOTS_KNEE_HEIGHT 0.15f
#define MPBOTS_CHEST_HEIGHT 0.4f

/* where a bot is going */
enum
{
	_mpbots_goal_none = 0,
	_mpbots_goal_objective,
	_mpbots_goal_roam,
};

/* port: what stands before a stuck bot (mpbots_stuck_obstacle) */
enum
{
	_mpbots_obstacle_none = 0,
	_mpbots_obstacle_low,
	_mpbots_obstacle_tall,
};

/* a path search's state (the helper thread's hand-off) */
enum
{
	_mpbots_search_idle = 0,
	_mpbots_search_waiting,
	_mpbots_search_running,
	_mpbots_search_done,
};

/* port: what a path search is for: the bot's path */
enum
{
	_mpbots_search_for_path = 0,
	/* port: the bot's path to a hop's entrance (ai_nav.c: a jump, a drop,
	a teleporter or a ladder on the way to a region its search does not
	walk to) */
	_mpbots_search_for_hop,
};

/* port: how a bot came to go through a teleporter (debug.txt's census) */
enum
{
	_mpbots_through_last_way = 0,
	_mpbots_through_by_chance,
	NUMBER_OF_BOTS_THROUGH,
};

/* ---------- structures */

/* a path search, for the helper thread (or the tick) */
struct mpbots_search
{
	volatile long state;
	/* the asking: from where, to where, by whom (the unit: what the search
	ignores in the way) */
	long bot_index;
	long unit_index;
	real_point3d start_point;
	long start_surface_index;
	real_point3d goal_point;
	long goal_surface_index;
	/* asked at this tick, for this goal (the bot's goal serial); port: and
what for (_mpbots_search_for_path ...) */
	long asked_tick;
	long goal_serial;
	short purpose;
	/* the walkable copy it walks (ai_nav_structure, as it was asked: the
	bipeds'), NULL for the level's own */
	struct structure_bsp *structure;
	/* the answer */
	boolean found;
	struct path_state state_memory;
};

struct mpbots_bot
{
	long player_index;
	long unit_index;
	unsigned long random;

	/* where it looks (radians) */
	real yaw;
	real pitch;

	/* where it is going */
	short goal_kind;
	long goal_serial;
	real_point3d goal_point;
	long goal_surface_index;
	long goal_tick;
	/* the goal must be stood on (a flag stand, a flag to return): the last
	bit walked straight */
	boolean goal_exact;
	short roam_index;
	/* the roaming place is towards an enemy (looked at again sooner) */
	boolean hunting;
	/* the path there (steps of the engine's path), and when it was found */
	struct path_result path;
	long path_tick;
	long path_failures;
	/* off a surface closed to the searches (beside a door): away from what
	closed it, until then */
	long escape_until_tick;
	real escape_direction;
	/* its path goes to a teleporter (its goal is beyond, on ground the
	search does not walk to): onto it at the path's end, since then */
	boolean via_teleporter;
	real_point3d via_point;
	long via_tick;
	/* port: the teleporter (or ladder) it goes to; on a ladder: since when
	it climbs, 0 before, and since when it is over the top */
	long via_index;
	long via_climb_tick;
	long via_top_tick;
	/* port: on a teleporter's entrance since then (0 off it), stepped off
	it and back once, stepping off until then */
	long via_on_tick;
	boolean via_stepped_off;
	long via_step_off_until_tick;
	real via_step_off_direction;
	boolean ladder_jump;
	/* its path ends short of the goal (the search found no way there: a
	platform the walkable surfaces do not reach, Wizard's flags'); at its
	end, straight on with jumps until then, and the game's goals left a
	while after */
	boolean path_short;
	long climb_until_tick;
	long climb_start_tick;
	real climb_best_distance;
	long objective_rest_until_tick;
	/* where it was last tick (a teleporter's jump) */
	real_point3d last_position;
	/* whether it moves, checked once a second */
	real_point3d stuck_position;
	long stuck_tick;
	short stuck_count;
	long unstick_until_tick;
	real unstick_direction;
	/* port: since when it gets past, and whether with a jump */
	long unstick_from_tick;
	boolean unstick_jump;

	/* the buttons held last tick (a press is a tick held, then released) */
	unsigned long previous_control_flags;

	/* its path search (a slot of mpbots_globals.searches), NONE for none */
	long search_slot;

	/* the game's object it held last tick (debug.txt's objective count): 0
	none, 1 a flag, 2 a ball */
	short held_objective;
	/* CTF: at the other team's stand last tick */
	boolean at_enemy_stand;

	/* port: since when its unit lives (spawned) */
	long spawn_tick;
	/* port: the weapons' definitions it held last tick (debug.txt's play
	line: the weapons picked up) */
	long held_definitions[MAXIMUM_WEAPONS_PER_UNIT];
	/* port: the hop it goes for (ai_nav.c), NONE for none, and for which
	goal (its serial); since when it takes it at the entrance (0 before),
	when it jumped (0 before); the buttons the hop wants this tick; a
	teleporter or ladder hop handed to the teleporters' way (NONE for none),
	and the region it goes to */
	long hop_index;
	long hop_serial;
	long hop_take_tick;
	long hop_jump_tick;
	boolean hop_press_jump;
	boolean hop_crouch;
	long hop_via;
	/* port: the goal it last weighed the jumps and drops for, as shortcuts */
	long jump_weighed_serial;
	/* port: a goal it found no way to (the hops' regions: none joins them),
	not gone for again until then: a roaming place (nor
	any near it) */
	real_point3d avoid_point;
	long avoid_until_tick;
	/* port: how long it has stood still while it walks (ticks), and when it
	next looks at what stands before it; getting past: the way round it
	tried (a side, the time) */
	short slow_ticks;
	long probe_tick;
	long crouch_from_tick;
	long crouch_until_tick;
};

/* ---------- globals */

static struct
{
	boolean map_ready;
	long roam_point_count;
	real_point3d roam_points[MPBOTS_MAXIMUM_ROAM_POINTS];
	long roam_surfaces[MPBOTS_MAXIMUM_ROAM_POINTS];
	/* the teleporters: where each is entered (its ground and surface) and
	where it comes out; port: and the ladders (mpbots_prepare_ladders), entered
	at their foot and come out of at their top's landing, climbed facing
	them (the climb's direction) up to the top's height */
	long teleporter_count;
	struct
	{
		real_point3d entrance;
		long entrance_surface_index;
		real_point3d exit;
		boolean ladder;
		real climb_direction;
		real top_z;
		/* the times bots climbed it, and failed to (a climbable surface no
		biped goes up, Damnation's: left be after three, none up it) */
		long climbs;
		long failures;
		/* port: a teleporter's channel (its source flag's team index), the
		exit's ground and surface (the hop's exit: ai_nav.c), and the times it
		sent a bot, by how the bot came to it (debug.txt) */
		short channel;
		real_point3d exit_ground;
		long exit_surface_index;
		long through[NUMBER_OF_BOTS_THROUGH];
	} teleporters[MPBOTS_MAXIMUM_TELEPORTERS];
	struct mpbots_bot bots[MPBOTS_MAXIMUM];
	/* CTF: the flags (weapon_is_flag) among the weapons, in the objects'
	order, found once a tick when a bot first asks (every bot walked every
	weapon for them every tick before); nothing a bot does in its tick makes
	or deletes an object */
	boolean flags_found;
	boolean flags_overflow;
	long flag_count;
	long flag_indices[8];
	/* the path searches (allocated once a game has bots) */
	struct mpbots_search *search_slots;

	/* the statistics of debug.txt's line */
	unsigned long long tick_us;
	unsigned long long search_us;
	long ticks;
	long bot_ticks;
	long searches;
	long search_failures;
	/* searches that stopped short of the goal (a path to as near as they
	came), and those that ran out of nodes */
	long search_partials;
	long search_overflows;
	/* paths taken without the obstacle avoidance, which found no way */
	long search_unavoided;
	/* the paths whose smoothing went nowhere, taken unsmoothed */
	long search_unsmoothed;
	long flag_grabs;
	long ball_grabs;
	/* CTF: the times a bot stood at the other team's flag stand (with the
	flag there or not) */
	long stand_visits;
	long last_report_tick;
	/* port: the bots' moves (debug.txt's moves line, each minute): the times
	a bot stood stuck while it walked, by what was before it - a low wall
	(the level, scenery or a machine at its knees, nothing at its chest: a
	jump's height), a tall one, or nothing (another bot, a slope it slid
	on) - and the goals given up after three */
	long stuck_events;
	long stuck_low;
	long stuck_tall;
	long stuck_clear;
	long stuck_giveups;
	/* the level's climbable surfaces (a ladder: collision_bsp's climbable
	flag, which a biped walks up as it faces it: bipeds.c) */
	long climbable_surfaces;
	/* port: the ladders made of them, and the times a bot climbed one */
	long ladder_count;
	long ladder_tries;
	long ladder_climbs;
	/* port: the bots the teleporters sent through, by how they came (the
	last way to a goal the walkable surfaces do not reach, by chance) */
	long shortcut_through[NUMBER_OF_BOTS_THROUGH];
	/* port: the bots' play (debug.txt's play line, each minute): the times
	stuck while walking with no path; jumps (getting unstuck, a ledge, a
	ladder); weapons picked up, and of them power weapons (mpbots_weapon_power); the
	bot-ticks alive, holding a power weapon, and holding two weapons */
	struct
	{
		long stuck_pathless;
		long jumps_moving;
		long weapon_pickups;
		long power_pickups;
		long alive_ticks;
		long power_ticks;
		long two_weapon_ticks;
		/* port: goals found to have no way to them (no hop joins their
		region to the bot's), a low wall jumped as it came to it */
		long goals_unreachable;
		long walk_jumps;
		/* port: jumps and drops taken as shortcuts (mpbots_jump_shortcut) */
		long jump_shortcuts;
	} play;
} mpbots_globals;

/* what the bots learnt is in the way, its walkable surfaces closed to the
searches (mpbots_paths_learn: ai_nav_close_object) */
static struct
{
	long learned[32];
	long learned_count;
} mpbots_paths;

/* the helper thread */
static struct
{
	boolean started;
	boolean synchronous;
	pthread_t thread;
	pthread_mutex_t lock;
	pthread_cond_t wake;
	volatile long pending;
	volatile long generation;
	volatile unsigned long long helper_us;
} mpbots_helper = { FALSE, FALSE, 0, PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0, 0, 0 };

/* (HALO_TICK_PROFILE) the bots' tick by part, and the rays they cast, for
debug.txt's bots line */
enum
{
	_mpbots_part_goal = 0,
	_mpbots_part_take,
	_mpbots_part_walk,
	_mpbots_part_rest,
	_mpbots_part_scan,
	NUMBER_OF_BOTS_PARTS,
};

static struct
{
	int enabled;
	unsigned long long part_us[NUMBER_OF_BOTS_PARTS];
	/* rays down to the ground: cast, and their time */
	long below_rays;
	/* port: the longest step of the regions and the jumps (ai_nav.c) */
	unsigned long long nav_us_most;
	long nav_steps;
	long nav_steps_over_100;
	long nav_steps_over_200;
	unsigned long long below_us;
} mpbots_profile = { -1 };

static int mpbots_profile_enabled(void)
{
	if (mpbots_profile.enabled < 0)
	{
		char const *setting = getenv("HALO_TICK_PROFILE");

		mpbots_profile.enabled = setting && atoi(setting) ? 1 : 0;
	}
	return mpbots_profile.enabled;
}

/* a part's time to here from *started, which moves on to now */
static void mpbots_profile_part(int part, unsigned long long *started)
{
	unsigned long long now;

	if (!mpbots_profile.enabled)
		return;
	now = mpbots_time_us();
	mpbots_profile.part_us[part] += now - *started;
	*started = now;
}

/* ---------- settings */

long mpbots_wanted_count(void)
{
	long count = config_integer("mpbots.count");

	return count < 0 ? 0 : count > MPBOTS_MAXIMUM ? MPBOTS_MAXIMUM : count;
}

short mpbots_teams(void)
{
	return strcmp(config_string("mpbots.teams"), "against") ? _mpbots_teams_even : _mpbots_teams_against;
}

/* ---------- machines

The machine each bot plays on (NONE: that bot is in no game): the server's
virtual machines (mpbots_lobby.c), which only this machine knows are bots. */

static long mpbots_machines[MPBOTS_MAXIMUM] =
{
	NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE,
};

/* whether bots are in this game, or were since the map loaded (sticky, so a
game a bot left is still one bots played in) */
static boolean mpbots_played;

void mpbots_set_machine(long bot_index, long machine_index)
{
	if (bot_index >= 0 && bot_index < MPBOTS_MAXIMUM)
		mpbots_machines[bot_index] = machine_index;
}

long mpbots_machine(long bot_index)
{
	return bot_index >= 0 && bot_index < MPBOTS_MAXIMUM ? mpbots_machines[bot_index] : NONE;
}

long mpbots_bot_of_machine(long machine_index)
{
	long bot_index;

	if (machine_index == NONE)
		return NONE;
	for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
	{
		if (mpbots_machines[bot_index] == machine_index)
			return bot_index;
	}
	return NONE;
}

int mpbots_machine_is_bot(long machine_index)
{
	return mpbots_bot_of_machine(machine_index) != NONE;
}

int mpbots_player_is_bot(long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	return player && player->local_player_index == NONE &&
		mpbots_machine_is_bot(player->network_player_data.machine_index);
}

int mpbots_game_has_bots(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (mpbots_played)
		return TRUE;
	if (!player_data || !player_data->valid)
		return FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->local_player_index == NONE && mpbots_machine_is_bot(player->network_player_data.machine_index))
		{
			mpbots_played = TRUE;
			break;
		}
	}
	return mpbots_played;
}

void mpbots_network_player(long bot_index, struct network_player *player)
{
	/* (the Marines of Halo's campaign; eleven characters at most) */
	static char const *const names[MPBOTS_MAXIMUM] =
	{
		"Johnson", "Jenkins", "Mendoza", "Bisenti", "Stacker", "Polaski", "Chips", "Kojo",
		"Rawley", "Riley", "Wellsley", "Hall", "Fitzgerald", "Locklear", "Mitchell",
	};
	char const *name = names[bot_index % MPBOTS_MAXIMUM];
	long index;

	csmemset(player, 0, sizeof(*player));
	for (index = 0; index < (long)NUMBEROF(player->name) - 1 && name[index]; index++)
		player->name[index] = (wchar_t)name[index];
	player->name[index] = 0;
	player->primary_color_index = NONE;
	player->icon_index = 0;
	player->machine_index = (char)mpbots_machine(bot_index);
	player->controller_index = 0;
	player->team_index = 0;
	player->player_list_index = NONE;
}

/* ---------- small helpers */

static unsigned long mpbots_random(struct mpbots_bot *bot)
{
	/* (xorshift32) */
	unsigned long x = bot->random ? bot->random : 0x9E3779B9UL;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	x &= 0xFFFFFFFFUL;
	bot->random = x;
	return x;
}

/* 0 to 1 */
static real mpbots_random_real(struct mpbots_bot *bot)
{
	return (real)(mpbots_random(bot) & 0xFFFFFF) / (real)0x1000000;
}

static real mpbots_angle_difference(real a, real b)
{
	real difference = (real)fmod(a - b, 2.0f * MPBOTS_PI);

	if (difference > MPBOTS_PI)
		difference -= 2.0f * MPBOTS_PI;
	else if (difference < -MPBOTS_PI)
		difference += 2.0f * MPBOTS_PI;
	return difference;
}

static real mpbots_distance2d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y;

	return (real)sqrt(dx * dx + dy * dy);
}

static real mpbots_distance3d(real_point3d const *a, real_point3d const *b)
{
	real dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;

	return (real)sqrt(dx * dx + dy * dy + dz * dz);
}

/* the answers of mpbots_surface_below's rays kept by the point they were cast
from, while the bots' tick runs (the stands, the nav points and the flags
lying still that the bots ask for every tick): a structure test's answer is a
function of the bsp, its flags, the breakable surfaces' state and the ray
alone (collisions.c's obstruction memo is kept so), and this one tests no
objects nor water, so a point asked again (the same bits) is answered as it
was while the bsp (global_structure_bsp_get), the map and the breakable
surfaces' flags (compared as each bots' tick starts; nothing in it breaks
one) are as they were */
#define MPBOTS_GROUND_MEMO_ENTRIES 64
static struct
{
	boolean active;
	unsigned long map_generation;
	void const *structure_bsp;
	byte breakable_surface_flags[MAXIMUM_BREAKABLE_SURFACES_PER_MAP / 8];
	struct
	{
		boolean used;
		unsigned long point[3];
		long surface_index;
		real_point3d ground;
	} entries[MPBOTS_GROUND_MEMO_ENTRIES];
} mpbots_ground_memo;

/* at a bots' tick's start: the answers kept dropped if the level changed */
static void mpbots_ground_memo_begin(void)
{
	byte const *flags = breakable_surface_flags_get();
	long index;

	if (mpbots_ground_memo.map_generation != mpbots_map_generation ||
		mpbots_ground_memo.structure_bsp != (void const *)global_structure_bsp_get() ||
		memcmp(mpbots_ground_memo.breakable_surface_flags, flags, sizeof(mpbots_ground_memo.breakable_surface_flags)))
	{
		for (index = 0; index < MPBOTS_GROUND_MEMO_ENTRIES; index++)
			mpbots_ground_memo.entries[index].used = FALSE;
		mpbots_ground_memo.map_generation = mpbots_map_generation;
		mpbots_ground_memo.structure_bsp = (void const *)global_structure_bsp_get();
		memcpy(mpbots_ground_memo.breakable_surface_flags, flags, sizeof(mpbots_ground_memo.breakable_surface_flags));
	}
	mpbots_ground_memo.active = TRUE;
}

/* the surface of the level under a point (a step up included), and the
ground point there; NONE over nothing */
static long mpbots_surface_below(real_point3d const *point, real_point3d *ground)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -6.0f };
	unsigned long long started;
	unsigned long bits[3];
	long entry_index = NONE;
	boolean hit;

	if (mpbots_ground_memo.active)
	{
		unsigned long hash = 2166136261UL;
		long index;

		memcpy(bits, point, sizeof(bits));
		for (index = 0; index < 3; index++)
			hash = (hash ^ bits[index]) * 16777619UL;
		entry_index = (long)((hash >> 8) % MPBOTS_GROUND_MEMO_ENTRIES);
		if (mpbots_ground_memo.entries[entry_index].used && !memcmp(mpbots_ground_memo.entries[entry_index].point, bits, sizeof(bits)))
		{
			if (mpbots_ground_memo.entries[entry_index].surface_index != NONE && ground)
				*ground = mpbots_ground_memo.entries[entry_index].ground;
			return mpbots_ground_memo.entries[entry_index].surface_index;
		}
	}
	started = mpbots_profile.enabled > 0 ? mpbots_time_us() : 0;
	start.z += 0.4f;
	hit = collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&start, &down, NONE, &collision) && collision.type == _collision_result_structure;
	if (started)
	{
		mpbots_profile.below_rays++;
		mpbots_profile.below_us += mpbots_time_us() - started;
	}
	if (entry_index != NONE)
	{
		mpbots_ground_memo.entries[entry_index].used = TRUE;
		memcpy(mpbots_ground_memo.entries[entry_index].point, bits, sizeof(bits));
		mpbots_ground_memo.entries[entry_index].surface_index = hit ? collision.surface_index : NONE;
		mpbots_ground_memo.entries[entry_index].ground = collision.point;
	}
	if (hit)
	{
		if (ground)
			*ground = collision.point;
		return collision.surface_index;
	}
	return NONE;
}

/* the surface a unit stands on (a biped's support surface), and its point */
static long mpbots_unit_surface(long unit_index, real_point3d *point)
{
	struct object_datum *object = object_get(unit_index);
	struct biped_datum *biped = biped_try_and_get(unit_index);

	*point = object->object.position;
	if (object->object.parent_object_index != NONE)
		return NONE;
	if (biped && biped->biped.support_surface_index != NONE)
		return biped->biped.support_surface_index;
	return mpbots_surface_below(&object->object.position, point);
}

/* the vehicle the unit rides in, NONE for none */
static long mpbots_unit_vehicle(long unit_index)
{
	struct object_datum *object = object_try_and_get(unit_index);

	if (!object || object->object.parent_object_index == NONE ||
		!object_try_and_get_and_verify_type(object->object.parent_object_index, _object_mask_vehicle))
	{
		return NONE;
	}
	return object->object.parent_object_index;
}

/* the unit's current weapon, NONE without one */
static long mpbots_current_weapon(struct unit_datum *unit)
{
	if (unit->unit.current_weapon_index < 0 || unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT)
		return NONE;
	return unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
}

static short mpbots_weapon_value(long definition_index);

/* whether a weapon has no rounds left (one with magazines) */
static boolean mpbots_weapon_empty(long weapon_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);

	/* port: (a battery's - the plasma pistol, the plasma rifle, whose
	magazine holds no rounds: spent with its age; such a weapon was taken
	for empty, and never changed to. Never the game's flag or ball, which
	has neither and is never put away) */
	if (weapon_is_flag(weapon_index) || mpbots_weapon_value(weapon->definition_index) < 0)
		return FALSE;
	if (definition->weapon.magazines.count <= 0 ||
		TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum <= 0)
	{
		return weapon->weapon.age >= 0.999f;
	}
	return weapon->weapon.magazines[0].rounds_loaded + weapon->weapon.magazines[0].rounds_total <= 0;
}

/* how full the weapon's magazine is, 0 to 1 (1 for one without) */
static real mpbots_weapon_loaded(long weapon_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);
	struct weapon_magazine_definition *magazine;

	if (definition->weapon.magazines.count <= 0)
		return 1.0f;
	magazine = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition);
	if (magazine->rounds_loaded_maximum <= 0)
		return 1.0f;
	return (real)weapon->weapon.magazines[0].rounds_loaded / (real)magazine->rounds_loaded_maximum;
}

/* how much a bot wants a weapon (the stock weapons, by their tags' names),
-1 for the game's own (a flag, a ball) */
static short mpbots_weapon_value_compute(long definition_index)
{
	static struct
	{
		char const *name;
		short value;
	} const values[] =
	{
		{ "grenade", 0 }, { "rocket", 9 }, { "sniper", 8 }, { "shotgun", 8 }, { "fuel rod", 7 }, { "plasma_cannon", 7 },
		{ "plasma pistol", 3 }, { "pistol", 7 }, { "assault rifle", 6 }, { "needler", 5 }, { "plasma rifle", 5 },
		{ "flamethrower", 4 }, { "flag", -1 }, { "ball", -1 }, { "skull", -1 },
	};
	char const *name = tag_get_name(definition_index);
	long index;

	if (!name)
		return 4;
	for (index = 0; index < (long)NUMBEROF(values); index++)
	{
		if (strstr(name, values[index].name))
			return values[index].value;
	}
	return 4;
}

/* what the bots know of a weapon definition (its value), made once a map: the
functions above read only its tag, its name and its trigger, which a map
never changes, and each answers the same for it every time (a bot asked them
of its weapon every tick: a dozen name searches and a few tag lookups) */
#define MPBOTS_WEAPON_KINDS 32
struct mpbots_weapon_kind
{
	long definition_index;
	short value;
	/* port: a power weapon (a rocket launcher, a sniper rifle, a shotgun, a
	fuel rod gun: mpbots_weapon_power) */
	boolean power;
};

static struct
{
	unsigned long map_generation;
	long count;
	struct mpbots_weapon_kind kinds[MPBOTS_WEAPON_KINDS];
	/* (the one made when the table is full) */
	struct mpbots_weapon_kind spare;
} mpbots_weapon_kinds;

static void mpbots_weapon_kinds_flush(void)
{
	mpbots_weapon_kinds.count = 0;
	mpbots_weapon_kinds.map_generation = mpbots_map_generation;
}

static struct mpbots_weapon_kind const *mpbots_weapon_kind(long definition_index)
{
	struct mpbots_weapon_kind *kind;
	long index;

	if (mpbots_weapon_kinds.map_generation != mpbots_map_generation)
		mpbots_weapon_kinds_flush();
	for (index = 0; index < mpbots_weapon_kinds.count; index++)
	{
		if (mpbots_weapon_kinds.kinds[index].definition_index == definition_index)
			return &mpbots_weapon_kinds.kinds[index];
	}
	kind = mpbots_weapon_kinds.count < MPBOTS_WEAPON_KINDS ? &mpbots_weapon_kinds.kinds[mpbots_weapon_kinds.count++] :
		&mpbots_weapon_kinds.spare;
	kind->definition_index = definition_index;
	kind->value = mpbots_weapon_value_compute(definition_index);
	{
		char const *name = tag_get_name(definition_index);

		kind->power = name && (strstr(name, "rocket") || strstr(name, "sniper") || strstr(name, "shotgun") ||
			strstr(name, "fuel rod") || strstr(name, "plasma_cannon"));
	}
	return kind;
}

static short mpbots_weapon_value(long definition_index)
{
	return mpbots_weapon_kind(definition_index)->value;
}

/* port: whether a weapon definition is a power weapon (one players go for:
the rocket launcher, the sniper rifle, the shotgun, the fuel rod gun) */
static boolean mpbots_weapon_power(long definition_index)
{
	return mpbots_weapon_kind(definition_index)->power;
}

/* ---------- the map */

static void mpbots_add_roam_point(real_point3d const *point)
{
	real_point3d ground;
	long surface_index;

	if (mpbots_globals.roam_point_count >= MPBOTS_MAXIMUM_ROAM_POINTS)
		return;
	surface_index = mpbots_surface_below(point, &ground);
	if (surface_index == NONE)
		return;
	mpbots_globals.roam_points[mpbots_globals.roam_point_count] = ground;
	mpbots_globals.roam_surfaces[mpbots_globals.roam_point_count] = surface_index;
	mpbots_globals.roam_point_count++;
}

static void mpbots_search_drop(struct mpbots_search *search);

/* ---------- the map's navigation (ai_nav.c)

The bots' searches walk ai_nav.c's copy of the level's walkable surfaces
(the machines in the way and the surfaces with no room above closed, the
ramps a biped walks up opened), stepped once a tick as the bots play
(ai_nav_map_update). What the bots learn is in the way as they play is
closed there too (mpbots_paths_close_object),
and before the copy is let go the searches reading it on the helper thread
are stopped (mpbots_paths_release, ai_nav_set_release). */

static void mpbots_prepare_map(void);
static long mpbots_surface_below(real_point3d const *point, real_point3d *ground);

/* the searches asked dropped (a running one waited for): nothing reads the
map's walkable copy */
static void mpbots_paths_release(void)
{
	long index;

	for (index = 0; mpbots_globals.search_slots && index < MPBOTS_SEARCH_SLOTS; index++)
		mpbots_search_drop(&mpbots_globals.search_slots[index]);
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
		mpbots_globals.bots[index].search_slot = NONE;
}

/* the walkable surfaces an object stands across closed to the searches, from
now on for the map (ai_nav_close_object), and the object remembered */
static void mpbots_paths_close_object(long object_index, char const *why)
{
	if (mpbots_paths.learned_count >= (long)NUMBEROF(mpbots_paths.learned))
		return;
	mpbots_paths.learned[mpbots_paths.learned_count++] = object_index;
	ai_nav_close_object(object_index, why);
}

/* the surface's corners (at most MPBOTS_SURFACE_CORNERS), from its ring of
edges; 0 for one not the bsp's */
#define MPBOTS_SURFACE_CORNERS 16
static long mpbots_surface_corners(struct collision_bsp const *bsp, long surface_index, real_point3d *corners)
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
	} while (edge_index != surface->first_edge_index && count < MPBOTS_SURFACE_CORNERS);
	return count;
}

static boolean mpbots_paths_learned(long object_index)
{
	long index;

	for (index = 0; index < mpbots_paths.learned_count; index++)
	{
		if (mpbots_paths.learned[index] == object_index)
			return TRUE;
	}
	return FALSE;
}

/* a path's obstacle avoidance found no way past where the bot is: the
scenery and machines about it (not the bipeds and vehicles, which move) are
in the way, their surfaces closed to the searches from now on (Sidewinder's
blast door between the bases is scenery: the search, over the structure
alone, goes through it, the shortest way, and the avoidance then finds no
way past; more than half of the searches across that map failed so). A
rock or a tree the avoidance goes around is never in the way */
/* whether the point is on or in the object (by its bounding sphere) */
static boolean mpbots_object_holds(struct object_datum *object, real_point3d const *point)
{
	return mpbots_distance2d(&object->object.bounding_sphere_center, point) < object->object.bounding_sphere_radius + 0.4f &&
		fabs(object->object.bounding_sphere_center.z - point->z) < object->object.bounding_sphere_radius + 1.0f;
}

/* the scenery or machine (with a collision model) the point is on or in,
the nearest; NONE for none */
static long mpbots_object_at(real_point3d const *point)
{
	struct object_iterator iterator;
	long best_index = NONE;
	real best_distance = REAL_MAX;

	object_iterator_new(&iterator, _object_mask_scenery | _object_mask_machine, 0);
	while (object_iterator_next(&iterator))
	{
		struct object_datum *object = object_get(iterator.index);
		real distance;

		if (object_definition_get(object->definition_index)->object.collision_model.index == NONE ||
			!mpbots_object_holds(object, point))
		{
			continue;
		}
		distance = mpbots_distance3d(&object->object.bounding_sphere_center, point);
		if (distance < best_distance)
		{
			best_distance = distance;
			best_index = iterator.index;
		}
	}
	return best_index;
}

/* whether one of the map's game places (a flag's stand, a teleporter, a
hill's corner, a ball's spawn) is on or in the object: never in the way */
static boolean mpbots_object_marks_place(struct object_datum *object)
{
	struct scenario *scenario = global_scenario_get();
	long index;

	for (index = 0; scenario && index < scenario->netgame_flags.count; index++)
	{
		struct scenario_netgame_flag *flag =
			TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

		if (mpbots_object_holds(object, &flag->position))
			return TRUE;
	}
	return FALSE;
}

/* port: whether the point stands on the object (the level or another object
under it first) */
static boolean mpbots_object_supports(long object_index, real_point3d const *point)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -1.2f };

	start.z += 0.4f;
	return collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit), &start, &down, NONE, &collision) &&
		collision.type == _collision_result_object && collision.object_index == object_index;
}

static long mpbots_paths_learn(real_point3d const *position, real_point3d const *goal)
{
	struct object_iterator iterator;
	long learned = 0;

	object_iterator_new(&iterator, _object_mask_scenery | _object_mask_machine, 0);
	while (object_iterator_next(&iterator))
	{
		struct object_datum *object = object_get(iterator.index);
		struct object_definition *definition = object_definition_get(object->definition_index);

		/* (not what the bot or its goal stands on or in: a flag's stand, a
		teleporter's base; port: what the bot stands beside, within its
		bounding sphere but on the level, is learnt - a bot pressed against
		Sidewinder's blast door before it was learnt never learnt it, and the
		flag carriers and their escorts stood there all game) */
		if (definition->object.collision_model.index == NONE ||
			mpbots_distance2d(&object->object.bounding_sphere_center, position) > object->object.bounding_sphere_radius + 4.5f ||
			fabs(object->object.bounding_sphere_center.z - position->z) > object->object.bounding_sphere_radius + 2.0f ||
			(mpbots_object_holds(object, position) && mpbots_object_supports(iterator.index, position)) ||
			mpbots_object_holds(object, goal) ||
			mpbots_paths_learned(iterator.index) || mpbots_object_marks_place(object))
		{
			continue;
		}
		mpbots_paths_close_object(iterator.index, "in the way");
		learned++;
	}
	return learned;
}

/* the way off a closed surface: away from the nearest of what closed it */
static boolean mpbots_paths_escape_direction(real_point3d const *position, real *direction)
{
	long index, nearest = NONE;
	real nearest_distance = REAL_MAX;

	for (index = 0; index < mpbots_paths.learned_count; index++)
	{
		struct object_datum *object = object_try_and_get(mpbots_paths.learned[index]);
		real distance;

		if (!object)
			continue;
		distance = mpbots_distance2d(&object->object.bounding_sphere_center, position);
		if (distance < nearest_distance && distance < object->object.bounding_sphere_radius + 4.0f)
		{
			nearest_distance = distance;
			nearest = index;
		}
	}
	if (nearest == NONE)
		return FALSE;
	{
		struct object_datum *object = object_get(mpbots_paths.learned[nearest]);

		*direction = (real)atan2(position->y - object->object.bounding_sphere_center.y,
			position->x - object->object.bounding_sphere_center.x);
	}
	return TRUE;
}

/* port: the level's ladders, among the teleporters (mpbots_search_teleporter
goes up one as through a teleporter): its climbable surfaces (collision_bsp's
climbable flag) that stand upright, those one over another (a ladder's
pieces) and the two faces of one taken together; its foot the ground at its
bottom on the side a biped stands on (the level's surface there a walkable
one, as near the bottom as a step), its top's landing the ground beyond its
top (or before it) up at its top's height. One whose foot or landing is not
found is none. Made once a map */
#define MPBOTS_MAXIMUM_LADDER_PIECES 128
static void mpbots_prepare_ladders(struct collision_bsp const *bsp)
{
	struct
	{
		real_point3d middle;
		real_vector3d normal;
		real low, high;
	} pieces[MPBOTS_MAXIMUM_LADDER_PIECES];
	long piece_count = 0, surface_index, index;

	for (surface_index = 0; surface_index < bsp->surfaces.count; surface_index++)
	{
		real_point3d corners[MPBOTS_SURFACE_CORNERS], middle = { 0.0f, 0.0f, 0.0f };
		real_vector3d a, b, normal;
		real low = REAL_MAX, high = -REAL_MAX, length;
		long corner, count;

		if (!TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface)->flags,
			MPBOTS_COLLISION_SURFACE_CLIMBABLE_BIT))
		{
			continue;
		}
		count = mpbots_surface_corners(bsp, surface_index, corners);
		if (count < 3)
			continue;
		for (corner = 0; corner < count; corner++)
		{
			middle.x += corners[corner].x / (real)count;
			middle.y += corners[corner].y / (real)count;
			middle.z += corners[corner].z / (real)count;
			low = MIN(low, corners[corner].z);
			high = MAX(high, corners[corner].z);
		}
		vector_from_points3d(&corners[0], &corners[1], &a);
		vector_from_points3d(&corners[0], &corners[2], &b);
		cross_product3d(&a, &b, &normal);
		normal.k = 0.0f;
		length = magnitude3d(&normal);
		/* (upright, and a metre high at least) */
		if (length < 0.0001f || high - low < 0.3f)
			continue;
		normal.i /= length;
		normal.j /= length;
		/* (a piece over or under one, or its other face: the one ladder) */
		for (index = 0; index < piece_count; index++)
		{
			if (mpbots_distance2d(&pieces[index].middle, &middle) < 0.5f &&
				fabs(pieces[index].normal.i * normal.i + pieces[index].normal.j * normal.j) > 0.9f &&
				low <= pieces[index].high + 0.1f && high >= pieces[index].low - 0.1f)
			{
				pieces[index].low = MIN(pieces[index].low, low);
				pieces[index].high = MAX(pieces[index].high, high);
				break;
			}
		}
		if (index < piece_count || piece_count >= MPBOTS_MAXIMUM_LADDER_PIECES)
			continue;
		pieces[piece_count].middle = middle;
		pieces[piece_count].normal = normal;
		pieces[piece_count].low = low;
		pieces[piece_count].high = high;
		piece_count++;
	}
	mpbots_globals.ladder_count = 0;
	for (index = 0; index < piece_count && mpbots_globals.teleporter_count < MPBOTS_MAXIMUM_TELEPORTERS; index++)
	{
		long teleporter = mpbots_globals.teleporter_count;
		real_point3d foot = { 0.0f, 0.0f, 0.0f }, landing = { 0.0f, 0.0f, 0.0f }, ground;
		long foot_surface = NONE, landing_surface = NONE;
		real side, foot_side = 0.0f;
		boolean same_side = FALSE;

		for (side = -1.0f; side <= 1.0f; side += 2.0f)
		{
			real_point3d point;
			long surface;

			point.x = pieces[index].middle.x + pieces[index].normal.i * side * 0.4f;
			point.y = pieces[index].middle.y + pieces[index].normal.j * side * 0.4f;
			point.z = pieces[index].low + 0.3f;
			surface = mpbots_surface_below(&point, &ground);
			if (foot_surface == NONE && surface != NONE && fabs(ground.z - pieces[index].low) < 0.35f)
			{
				foot_surface = surface;
				foot = ground;
				foot_side = side;
			}
		}
		/* (the landing beyond the top first, as a ladder up a wall's face
		goes over it; else on the same side, a ladder up to a ledge; port: a
		little further on too, and a floor below the ladder's top - a ladder
		that goes on above the floor it comes up to, as a rail: Prisoner's
		four, which had no landing and so were no ladders) */
		for (side = -1.0f; side <= 1.0f && foot_surface != NONE; side += 2.0f)
		{
			real reach;

			for (reach = 0.6f; reach < 1.25f && landing_surface == NONE; reach += 0.4f)
			{
				real_point3d point;
				long surface;
				real way = side * foot_side;

				point.x = pieces[index].middle.x + pieces[index].normal.i * way * reach;
				point.y = pieces[index].middle.y + pieces[index].normal.j * way * reach;
				point.z = pieces[index].high + 0.5f;
				surface = mpbots_surface_below(&point, &ground);
				if (surface != NONE && ground.z < pieces[index].high + 0.5f && ground.z > pieces[index].high - 1.2f &&
					ground.z > pieces[index].low + 1.0f)
				{
					landing_surface = surface;
					landing = ground;
					same_side = way == foot_side;
				}
			}
		}
		if (getenv("HALO_MPBOT_TRACE"))
		{
			platform_log("mpbots: trace ladder at (%.1f %.1f) z %.1f to %.1f normal (%.2f %.2f): foot %s (%.1f %.1f %.1f), "
				"landing %s (%.1f %.1f %.1f)", pieces[index].middle.x, pieces[index].middle.y, pieces[index].low,
				pieces[index].high, pieces[index].normal.i, pieces[index].normal.j, foot_surface != NONE ? "yes" : "no",
				foot.x, foot.y, foot.z, landing_surface != NONE ? "yes" : "no", landing.x, landing.y, landing.z);
		}
		if (foot_surface == NONE || landing_surface == NONE)
			continue;
		csmemset(&mpbots_globals.teleporters[teleporter], 0, sizeof(mpbots_globals.teleporters[teleporter]));
		mpbots_globals.teleporters[teleporter].exit_surface_index = NONE;
		mpbots_globals.teleporters[teleporter].entrance = foot;
		mpbots_globals.teleporters[teleporter].entrance_surface_index = foot_surface;
		mpbots_globals.teleporters[teleporter].exit = landing;
		mpbots_globals.teleporters[teleporter].ladder = TRUE;
		/* (facing it from its foot) */
		mpbots_globals.teleporters[teleporter].climb_direction =
			(real)atan2(-pieces[index].normal.j * foot_side, -pieces[index].normal.i * foot_side);
		/* (port: a landing on the foot's side - a ladder up through a hole
		in the floor above, Prisoner's - is stepped back onto from above its
		floor; one beyond, over the top) */
		mpbots_globals.teleporters[teleporter].top_z = same_side ? MIN(pieces[index].high, landing.z + 0.3f) : pieces[index].high;
		mpbots_globals.teleporters[teleporter].climbs = 0;
		mpbots_globals.teleporters[teleporter].failures = 0;
		mpbots_globals.teleporter_count++;
		mpbots_globals.ladder_count++;
	}
}

/* the places a bot roams to: the player starting locations, the weapon and
item spawns, the hills (once the level's BSP is in) */
static void mpbots_prepare_map(void)
{
	struct scenario *scenario = global_scenario_get();
	long index;

	mpbots_globals.map_ready = TRUE;
	mpbots_globals.roam_point_count = 0;
	mpbots_paths_release();
	mpbots_paths.learned_count = 0;
	/* port: the map's weapons known at once, half the table at most (a
	vehicle's gun is a weapon too) */
	{
		struct tag_iterator tags;
		long tag_index;

		tag_iterator_new(&tags, WEAPON_DEFINITION_TAG);
		while (mpbots_weapon_kinds.count < MPBOTS_WEAPON_KINDS / 2 && (tag_index = tag_iterator_next(&tags)) != NONE)
			mpbots_weapon_kind(tag_index);
	}
	if (!scenario)
		return;
	for (index = 0; index < scenario->netgame_equipment.count; index++)
	{
		struct scenario_netgame_equipment *equipment =
			TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment, index, struct scenario_netgame_equipment);

		mpbots_add_roam_point(&equipment->position);
	}
	/* (the teleporters: a source flag's channel is its team index, and the
	target flag of that channel is where it comes out; port: the first of
	the channel's targets, in the flags' order, as the game sends a player
	to it alone - game_engine.c's game_engine_update_teleporter takes the
	first find_netgame_flags finds - so a channel with more exits than one
	sends every player to its first, and so the bots know it. A two-way
	teleporter is two sources, each with the other's channel; a one-way one
	a source alone, its target no entrance. Each logged, its exit's ground
	with it) */
	mpbots_globals.teleporter_count = 0;
	for (index = 0; index < scenario->netgame_flags.count && mpbots_globals.teleporter_count < MPBOTS_MAXIMUM_TELEPORTERS; index++)
	{
		struct scenario_netgame_flag *source =
			TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);
		long target_index, exits = 0;
		long teleporter = mpbots_globals.teleporter_count;
		boolean paired = FALSE;

		if (source->type != _netgame_flag_teleporter_source)
			continue;
		for (target_index = 0; target_index < scenario->netgame_flags.count; target_index++)
		{
			struct scenario_netgame_flag *target =
				TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, target_index, struct scenario_netgame_flag);

			if (target->type != _netgame_flag_teleporter_target || target->team_index != source->team_index)
				continue;
			exits++;
			if (paired)
				continue;
			paired = TRUE;
			csmemset(&mpbots_globals.teleporters[teleporter], 0, sizeof(mpbots_globals.teleporters[teleporter]));
			mpbots_globals.teleporters[teleporter].entrance_surface_index =
				mpbots_surface_below(&source->position, &mpbots_globals.teleporters[teleporter].entrance);
			mpbots_globals.teleporters[teleporter].exit = target->position;
			mpbots_globals.teleporters[teleporter].ladder = FALSE;
			mpbots_globals.teleporters[teleporter].channel = source->team_index;
			mpbots_globals.teleporters[teleporter].exit_surface_index =
				mpbots_surface_below(&target->position, &mpbots_globals.teleporters[teleporter].exit_ground);
		}
		if (!paired || mpbots_globals.teleporters[teleporter].entrance_surface_index == NONE)
		{
			platform_log("mpbots: teleporter at (%.1f %.1f %.1f) channel %d: %s", source->position.x, source->position.y,
				source->position.z, (int)source->team_index, paired ? "on no ground (left out)" : "no exit (left out)");
			continue;
		}
		mpbots_globals.teleporter_count++;
		platform_log("mpbots: teleporter %ld at (%.1f %.1f %.1f) to (%.1f %.1f %.1f) channel %d, %.0f units%s%s",
			teleporter + 1, source->position.x, source->position.y, source->position.z,
			mpbots_globals.teleporters[teleporter].exit.x, mpbots_globals.teleporters[teleporter].exit.y,
			mpbots_globals.teleporters[teleporter].exit.z, (int)source->team_index,
			(double)mpbots_distance3d(&source->position, &mpbots_globals.teleporters[teleporter].exit),
			exits > 1 ? " (the first of the channel's exits, as the game sends a player)" : "",
			mpbots_globals.teleporters[teleporter].exit_surface_index == NONE ? " (its exit on no ground)" : "");
	}
	for (index = 0; index < scenario->players.count; index += 2)
	{
		struct player_starting_location *location =
			TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);

		mpbots_add_roam_point(&location->position);
	}
	/* (debug: HALO_MPBOT_TRACE, the map's starting locations and netgame
	flags) */
	if (getenv("HALO_MPBOT_TRACE"))
	{
		for (index = 0; index < scenario->players.count; index++)
		{
			struct player_starting_location *location =
				TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);

			platform_log("mpbots: trace starting location %ld at (%.1f %.1f %.1f) team %d games %d %d %d %d", index,
				location->position.x, location->position.y, location->position.z, (int)location->team_index,
				(int)location->game_types[0], (int)location->game_types[1], (int)location->game_types[2],
				(int)location->game_types[3]);
		}
		for (index = 0; index < scenario->netgame_flags.count; index++)
		{
			struct scenario_netgame_flag *flag =
				TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

			platform_log("mpbots: trace netgame flag %ld at (%.1f %.1f %.1f) type %d team %d", index,
				flag->position.x, flag->position.y, flag->position.z, (int)flag->type, (int)flag->team_index);
		}
	}
	{
		real_point3d low = { REAL_MAX, REAL_MAX, REAL_MAX }, high = { -REAL_MAX, -REAL_MAX, -REAL_MAX };

		for (index = 0; index < mpbots_globals.roam_point_count; index++)
		{
			low.x = MIN(low.x, mpbots_globals.roam_points[index].x);
			low.y = MIN(low.y, mpbots_globals.roam_points[index].y);
			high.x = MAX(high.x, mpbots_globals.roam_points[index].x);
			high.y = MAX(high.y, mpbots_globals.roam_points[index].y);
		}
		platform_log("mpbots: %ld places to roam on this map, over %.0f units; %ld teleporters", mpbots_globals.roam_point_count,
			mpbots_globals.roam_point_count > 0 ? (double)mpbots_distance2d(&low, &high) : 0.0, mpbots_globals.teleporter_count);
	}
	/* port: (the level's ladders: climbable surfaces - Boarding Action's
	sides, Prisoner's, Sidewinder's - which the walkable surfaces never go up;
	the bots climb them as they go through teleporters) */
	{
		struct structure_bsp *structure = global_structure_bsp_get();

		mpbots_globals.climbable_surfaces = 0;
		if (structure && structure->collision_bsp.count > 0)
		{
			struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp);

			for (index = 0; index < bsp->surfaces.count; index++)
			{
				if (TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, index, struct collision_surface)->flags,
					MPBOTS_COLLISION_SURFACE_CLIMBABLE_BIT))
				{
					mpbots_globals.climbable_surfaces++;
					/* (debug: HALO_MPBOT_TRACE, each one's middle, size and slope) */
					if (getenv("HALO_MPBOT_TRACE"))
					{
						real_point3d corners[MPBOTS_SURFACE_CORNERS], middle = { 0.0f, 0.0f, 0.0f };
						long corner, count = mpbots_surface_corners(bsp, index, corners);
						real low = REAL_MAX, high = -REAL_MAX;
						real_vector3d a, b, normal;

						for (corner = 0; corner < count; corner++)
						{
							middle.x += corners[corner].x / (real)count;
							middle.y += corners[corner].y / (real)count;
							middle.z += corners[corner].z / (real)count;
							low = MIN(low, corners[corner].z);
							high = MAX(high, corners[corner].z);
						}
						normal.i = normal.j = normal.k = 0.0f;
						if (count >= 3)
						{
							vector_from_points3d(&corners[0], &corners[1], &a);
							vector_from_points3d(&corners[0], &corners[2], &b);
							cross_product3d(&a, &b, &normal);
							normalize3d(&normal);
						}
						platform_log("mpbots: trace climbable surface %ld at (%.1f %.1f %.1f) z %.1f to %.1f normal (%.2f %.2f %.2f)",
							index, middle.x, middle.y, middle.z, low, high, normal.i, normal.j, normal.k);
					}
				}
			}
			mpbots_prepare_ladders(bsp);
			/* port: (the teleporters and the ladders, hops between the
			regions: ai_nav.c) */
			for (index = 0; index < mpbots_globals.teleporter_count; index++)
			{
				real_point3d exit_ground;
				long exit_surface_index = mpbots_globals.teleporters[index].ladder ?
					mpbots_surface_below(&mpbots_globals.teleporters[index].exit, &exit_ground) :
					mpbots_globals.teleporters[index].exit_surface_index;

				if (!mpbots_globals.teleporters[index].ladder)
					exit_ground = mpbots_globals.teleporters[index].exit_ground;
				ai_nav_add_teleporter(index, mpbots_globals.teleporters[index].ladder,
					&mpbots_globals.teleporters[index].entrance, mpbots_globals.teleporters[index].entrance_surface_index,
					&exit_ground, exit_surface_index);
			}
			platform_log("mpbots: %ld climbable surfaces of %ld, %ld ladders", mpbots_globals.climbable_surfaces,
				(long)bsp->surfaces.count, mpbots_globals.ladder_count);
		}
	}
	/* (CTF: the teams' stands, the scenario's netgame flags, logged for the
	tests: each team spawns at its own) */
	if (game_engine_get_variant()->game_engine_index == game_engine_ctf)
	{
		real_point3d stands[2] = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } };

		for (index = 0; index < scenario->netgame_flags.count; index++)
		{
			struct scenario_netgame_flag *flag =
				TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

			if (flag->type == _netgame_flag_ctf_flag && (flag->team_index == 0 || flag->team_index == 1))
				stands[flag->team_index] = flag->position;
		}
		platform_log("mpbots: CTF%s, the stands: team 0 (%.1f %.1f %.1f) team 1 (%.1f %.1f %.1f)",
			game_engine_get_variant()->game_engine_variant.ctf.assault ? " (assault: each team's flag at the other's)" : "",
			stands[0].x, stands[0].y, stands[0].z, stands[1].x, stands[1].y, stands[1].z);
	}
}

void mpbots_initialize_for_new_map(void)
{
	long index;

	csmemset(mpbots_globals.bots, 0, sizeof(mpbots_globals.bots));
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		mpbots_globals.bots[index].player_index = NONE;
		mpbots_globals.bots[index].search_slot = NONE;
	}
	mpbots_globals.map_ready = FALSE;
	mpbots_map_generation++;
	mpbots_played = FALSE;
	mpbots_globals.roam_point_count = 0;
	mpbots_globals.tick_us = 0;
	mpbots_globals.search_us = 0;
	mpbots_globals.ticks = 0;
	mpbots_globals.bot_ticks = 0;
	mpbots_globals.searches = 0;
	mpbots_globals.search_failures = 0;
	mpbots_globals.search_partials = 0;
	mpbots_globals.search_overflows = 0;
	mpbots_globals.search_unavoided = 0;
	mpbots_globals.search_unsmoothed = 0;
	mpbots_globals.flag_grabs = 0;
	mpbots_globals.ball_grabs = 0;
	mpbots_globals.stand_visits = 0;
	csmemset(mpbots_profile.part_us, 0, sizeof(mpbots_profile.part_us));
	mpbots_profile.below_rays = 0;
	mpbots_profile.below_us = 0;
	mpbots_profile.nav_us_most = 0;
	mpbots_profile.nav_steps = mpbots_profile.nav_steps_over_100 = mpbots_profile.nav_steps_over_200 = 0;
	/* (the first line a minute into the game) */
	mpbots_globals.last_report_tick = 0;
	mpbots_globals.stuck_events = 0;
	mpbots_globals.stuck_low = 0;
	mpbots_globals.stuck_tall = 0;
	mpbots_globals.stuck_clear = 0;
	mpbots_globals.stuck_giveups = 0;
	mpbots_globals.climbable_surfaces = 0;
	mpbots_globals.ladder_count = 0;
	mpbots_globals.ladder_climbs = 0;
	mpbots_globals.ladder_tries = 0;
	csmemset(mpbots_globals.shortcut_through, 0, sizeof(mpbots_globals.shortcut_through));
	csmemset(&mpbots_globals.play, 0, sizeof(mpbots_globals.play));
	mpbots_helper.helper_us = 0;
	/* port: (the regions and hops: ai_nav.c) */
	ai_nav_reset();
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		mpbots_globals.bots[index].hop_index = NONE;
		mpbots_globals.bots[index].hop_via = NONE;
	}
}

void mpbots_dispose_from_old_map(void)
{
	/* (a search still running finishes on the old level's data, which is
	still loaded; the answers are dropped) */
	mpbots_paths_release();
	mpbots_paths.learned_count = 0;
	mpbots_globals.map_ready = FALSE;
	mpbots_map_generation++;
	ai_nav_map_reset();
}

/* ---------- path searches

A search's state changes under the helper's lock (the game's structures are
compiled for any alignment on some ports, where an atomic operation on them
would be a library call); the search itself runs outside it. The tick holds the lock only to look at or change a state. */

static long mpbots_search_state(struct mpbots_search *search)
{
	long state;

	pthread_mutex_lock(&mpbots_helper.lock);
	state = search->state;
	pthread_mutex_unlock(&mpbots_helper.lock);
	return state;
}

static void mpbots_search_set_state(struct mpbots_search *search, long state)
{
	pthread_mutex_lock(&mpbots_helper.lock);
	search->state = state;
	pthread_mutex_unlock(&mpbots_helper.lock);
}

static void mpbots_search_run(struct mpbots_search *search)
{
	struct path_input input;
	unsigned long long started = mpbots_time_us();

	path_input_new(&input, MPBOTS_PATH_RADIUS, FALSE, search->unit_index);
	path_input_set_start(&input, &search->start_point, search->start_surface_index);
	path_state_new(&input, &search->state_memory, NULL);
	/* (the walkable surfaces less those closed by what is in the way: the
	map's navigation's copy, taken when the search was asked; the copy is let
	go only once no search reads it, mpbots_paths_release) */
	if (search->structure)
		search->state_memory.structure = search->structure;
	/* (a path to as near the goal as the search reaches: a long way across a
	large level is more surfaces than a search holds, and the bot searches
	again from there) */
	path_state_destination(&search->state_memory, &search->goal_point, search->goal_surface_index, 1000.0f);
	path_state_find(&search->state_memory);
	search->found = TRUE;
	pthread_mutex_lock(&mpbots_helper.lock);
	mpbots_helper.helper_us += mpbots_time_us() - started;
	pthread_mutex_unlock(&mpbots_helper.lock);
}

static void *mpbots_helper_main(void *argument)
{
	(void)argument;
	for (;;)
	{
		long index;

		pthread_mutex_lock(&mpbots_helper.lock);
		while (!mpbots_helper.pending)
			pthread_cond_wait(&mpbots_helper.wake, &mpbots_helper.lock);
		mpbots_helper.pending = 0;
		pthread_mutex_unlock(&mpbots_helper.lock);
		for (index = 0; mpbots_globals.search_slots && index < MPBOTS_SEARCH_SLOTS; index++)
		{
			struct mpbots_search *search = &mpbots_globals.search_slots[index];
			boolean mine = FALSE;

			pthread_mutex_lock(&mpbots_helper.lock);
			if (search->state == _mpbots_search_waiting)
			{
				search->state = _mpbots_search_running;
				mine = TRUE;
			}
			pthread_mutex_unlock(&mpbots_helper.lock);
			if (mine)
			{
				mpbots_search_run(search);
				mpbots_search_set_state(search, _mpbots_search_done);
			}
		}
	}
	return NULL;
}

static void mpbots_helper_start(void)
{
	char const *fixed = getenv("HALO_FIXED_TICK");
	char const *threaded = getenv("HALO_MPBOT_THREAD");

	mpbots_helper.started = TRUE;
	/* (the map's navigation lets its walkable copy go only once the
	searches reading it are stopped) */
	ai_nav_set_release(mpbots_paths_release);
	mpbots_globals.search_slots = (struct mpbots_search *)calloc(MPBOTS_SEARCH_SLOTS, sizeof(struct mpbots_search));
	/* (no memory for the searches: the bots stand where they are, no path
	is asked for (mpbots_search_ask) and no helper thread starts) */
	if (!mpbots_globals.search_slots)
	{
		mpbots_helper.synchronous = TRUE;
		platform_log("mpbots: no memory for the path searches, the bots won't move");
		return;
	}
	/* (HALO_FIXED_TICK: the same bots in every run, the searches in the tick;
	HALO_MPBOT_THREAD=0 likewise, to compare) */
	mpbots_helper.synchronous = (fixed && atoi(fixed)) || (threaded && !atoi(threaded));
	if (!mpbots_helper.synchronous)
	{
		pthread_attr_t attributes;

		pthread_attr_init(&attributes);
		pthread_attr_setstacksize(&attributes, 256 * 1024);
		if (pthread_create(&mpbots_helper.thread, &attributes, mpbots_helper_main, NULL))
			mpbots_helper.synchronous = TRUE;
		pthread_attr_destroy(&attributes);
	}
	platform_log("mpbots: path searches %s", mpbots_helper.synchronous ? "in the tick" : "on a helper thread");
}

/* asks for a path from where the bot's unit is to its goal */

/* port: a goal the bot finds no way to (ai_nav.c: no hop joins its
region to the bot's): given up, and not gone for again a while - the
game's goals rested from, a roaming place (nor any near
it) avoided */
static void mpbots_goal_unreachable(struct mpbots_bot *bot, long now)
{
	mpbots_globals.play.goals_unreachable++;
	if (getenv("HALO_MPBOT_TRACE"))
		platform_log("mpbots: trace bot %ld finds no way to its goal %d at (%.1f %.1f %.1f) region %ld, from (%.1f %.1f %.1f) region %ld",
			(long)(bot - mpbots_globals.bots) + 1, (int)bot->goal_kind, bot->goal_point.x, bot->goal_point.y, bot->goal_point.z,
			ai_nav_region(bot->goal_surface_index), bot->last_position.x, bot->last_position.y, bot->last_position.z,
			ai_nav_region(mpbots_surface_below(&bot->last_position, NULL)));
	switch (bot->goal_kind)
	{
	case _mpbots_goal_objective:
		bot->objective_rest_until_tick = now + TICKS_PER_SECOND * 10;
		break;
	default:
		break;
	}
	bot->avoid_point = bot->goal_point;
	bot->avoid_until_tick = now + TICKS_PER_SECOND * 30;
	bot->goal_kind = _mpbots_goal_none;
	bot->path.valid = FALSE;
	bot->path_tick = now;
	bot->hop_index = NONE;
}

/* port: the hop the bot's search goes to first, its goal in another region
(ai_nav.c: a jump, a drop, a teleporter or a ladder); the one it has kept
while it is still on the way to it. FALSE when no way joins them (the goal
given up) */
static boolean mpbots_hop_choose(struct mpbots_bot *bot, long start_surface_index, real_point3d const *start)
{
	long now = game_time_get();
	struct ai_nav_hop const *hop = ai_nav_hop_get(bot->hop_index);
	long hop_index;
	real cost;

	if (hop && bot->hop_serial == bot->goal_serial && ai_nav_hop_usable(bot->hop_index, now) &&
		ai_nav_region(start_surface_index) == ai_nav_region(hop->entrance_surface_index))
	{
		return TRUE;
	}
	bot->hop_index = NONE;
	bot->hop_take_tick = 0;
	if (!ai_nav_ready())
		return TRUE;
	hop_index = ai_nav_route(start_surface_index, start, bot->goal_surface_index, &bot->goal_point, now, &cost);
	if (hop_index == NONE)
		return TRUE;
	if (hop_index == AI_NAV_NO_WAY)
	{
		mpbots_goal_unreachable(bot, now);
		return FALSE;
	}
	bot->hop_index = hop_index;
	bot->hop_serial = bot->goal_serial;
	bot->hop_take_tick = 0;
	bot->hop_jump_tick = 0;
	if (getenv("HALO_MPBOT_TRACE"))
	{
		hop = ai_nav_hop_get(hop_index);
		platform_log("mpbots: trace bot %ld to hop %ld (kind %d) at (%.1f %.1f %.1f) for goal (%.1f %.1f %.1f), the way %.0f",
			(long)(bot - mpbots_globals.bots) + 1, hop_index, (int)hop->kind, hop->entrance.x, hop->entrance.y, hop->entrance.z,
			bot->goal_point.x, bot->goal_point.y, bot->goal_point.z, (double)cost);
	}
	return TRUE;
}

static void mpbots_search_ask(struct mpbots_bot *bot, long unit_index)
{
	struct mpbots_search *search = NULL;
	real_point3d start;
	long start_surface_index;
	long slot;

	/* (one at a time a bot; a free slot, else again next tick) */
	if (bot->search_slot != NONE || !mpbots_globals.search_slots)
		return;
	for (slot = 0; slot < MPBOTS_SEARCH_SLOTS && !search; slot++)
	{
		if (mpbots_search_state(&mpbots_globals.search_slots[slot]) == _mpbots_search_idle)
			search = &mpbots_globals.search_slots[slot];
	}
	if (!search)
		return;
	start_surface_index = mpbots_unit_surface(unit_index, &start);
	if (start_surface_index == NONE || bot->goal_surface_index == NONE)
		return;
	/* (on a surface closed to the searches, whose way out may be closed
	too: away from what closed it first, a second) */
	if (ai_nav_structure(FALSE) && !ai_nav_walkable(start_surface_index, FALSE) &&
		mpbots_paths_escape_direction(&start, &bot->escape_direction))
	{
		bot->escape_until_tick = game_time_get() + TICKS_PER_SECOND;
		bot->path.valid = FALSE;
		bot->path_tick = game_time_get();
		return;
	}
	/* port: a goal in another region: the way there by the hops, the first
	hop's entrance searched for (none: the goal given up) */
	if (!bot->via_teleporter &&
		!mpbots_hop_choose(bot, start_surface_index, &start))
	{
		return;
	}
	bot->search_slot = (long)(search - mpbots_globals.search_slots);
	search->bot_index = (long)(bot - mpbots_globals.bots);
	search->unit_index = unit_index;
	search->start_point = start;
	search->start_surface_index = start_surface_index;
	search->goal_point = bot->goal_point;
	search->goal_surface_index = bot->goal_surface_index;
	search->purpose = _mpbots_search_for_path;
	/* port: to the hop's entrance (ai_nav.c) */
	if (bot->hop_index != NONE && ai_nav_hop_get(bot->hop_index))
	{
		search->purpose = _mpbots_search_for_hop;
		search->goal_point = ai_nav_hop_get(bot->hop_index)->entrance;
		search->goal_surface_index = ai_nav_hop_get(bot->hop_index)->entrance_surface_index;
	}
	search->asked_tick = game_time_get();
	search->goal_serial = bot->goal_serial;
	search->structure = ai_nav_structure(FALSE);
	search->found = FALSE;
	mpbots_globals.searches++;
	if (mpbots_helper.synchronous)
	{
		unsigned long long started = mpbots_time_us();

		mpbots_search_run(search);
		mpbots_globals.search_us += mpbots_time_us() - started;
		search->state = _mpbots_search_done;
		return;
	}
	pthread_mutex_lock(&mpbots_helper.lock);
	search->state = _mpbots_search_waiting;
	mpbots_helper.pending = 1;
	pthread_cond_signal(&mpbots_helper.wake);
	pthread_mutex_unlock(&mpbots_helper.lock);
}

/* (debug) HALO_MPBOT_PATH_LOG=1: each failed search's ask and answer, and for
one that reached its goal, the obstacles its path's avoidance met */
static void mpbots_search_log_failure(struct mpbots_bot *bot, struct mpbots_search *search, boolean reached)
{
	struct path_state *state = &search->state_memory;
	short reached_node = reached ? path_node_from_hash_table(state, search->goal_surface_index) : NONE;
	static struct path_debug_storage *debug;
	struct path_result again;
	long step;

	platform_log("mpbots: path failed bot %ld goal %d from (%.1f %.1f %.1f) s%ld to (%.1f %.1f %.1f) s%ld dist %.1f: "
		"nodes %d heap %d closest %.1f at (%.1f %.1f %.1f) reached %d",
		(long)(bot - mpbots_globals.bots) + 1, (int)bot->goal_kind,
		search->start_point.x, search->start_point.y, search->start_point.z, search->start_surface_index,
		search->goal_point.x, search->goal_point.y, search->goal_point.z, search->goal_surface_index,
		mpbots_distance3d(&search->start_point, &search->goal_point), (int)state->node_count, (int)state->heap_count,
		state->closest_distance, state->closest_point.x, state->closest_point.y, state->closest_point.z,
		(int)reached_node);
	if (reached_node == NONE)
		return;
	if (!debug)
		debug = (struct path_debug_storage *)calloc(1, sizeof(*debug));
	if (!debug)
		return;
	csmemset(debug, 0, sizeof(*debug));
	state->debug = debug;
	path_state_build_path(state, &again);
	state->debug = NULL;
	platform_log("mpbots:   depth %d build %d raw %d smoothed %d avoided %d", (int)state->node_list[reached_node].depth,
		(int)debug->path_build_result, (int)debug->raw_step_count, (int)debug->smoothed_step_count,
		(int)debug->avoided_step_count);
	for (step = 0; step < debug->avoidance_path_count && step < 4; step++)
	{
		struct obstacles *obstacles = &debug->avoidance_obstacles[step];
		long disc;

		platform_log("mpbots:   step %ld to (%.1f %.1f): %d obstacles", step, debug->smoothed_steps[step].point.x,
			debug->smoothed_steps[step].point.y, (int)obstacles->disc_count);
		for (disc = 0; disc < obstacles->disc_count && disc < 8; disc++)
		{
			struct object_datum *object = object_try_and_get(obstacles->discs[disc].object_index);

			platform_log("mpbots:     (%.1f %.1f) radius %.2f %s", obstacles->discs[disc].center.x,
				obstacles->discs[disc].center.y, obstacles->discs[disc].radius,
				object ? tag_get_name(object->definition_index) : "?");
		}
	}
}

/* the goal is on ground the search does not walk to from where the bot is
(Chiron TL34's rooms, joined by teleporters alone): a teleporter the search
reached whose exit is nearer the goal than the search came (two units at
least, so that a bot never goes round in teleporters), the one whose way
there and exit's distance to the goal are least; the path to it built.
TRUE when there is one */
static boolean mpbots_search_teleporter(struct mpbots_bot *bot, struct mpbots_search *search, struct path_result *path)
{
	struct path_state *state = &search->state_memory;
	long index, best = NONE;
	real best_cost = REAL_MAX;

	for (index = 0; index < mpbots_globals.teleporter_count; index++)
	{
		short node_index = path_node_from_hash_table(state, mpbots_globals.teleporters[index].entrance_surface_index);
		real beyond = mpbots_distance3d(&mpbots_globals.teleporters[index].exit, &search->goal_point);
		real cost;

		/* port: (a ladder no bot got up, tried three times: none) */
		if (mpbots_globals.teleporters[index].ladder && mpbots_globals.teleporters[index].failures >= 3 &&
			!mpbots_globals.teleporters[index].climbs)
		{
			continue;
		}
		if (node_index == NONE || beyond > state->closest_distance - 2.0f)
			continue;
		cost = state->node_list[node_index].path_distance_from_origin + beyond;
		if (cost < best_cost)
		{
			best_cost = cost;
			best = index;
		}
	}
	if (best == NONE)
		return FALSE;
	state->destination.point = mpbots_globals.teleporters[best].entrance;
	state->destination.surface_index = mpbots_globals.teleporters[best].entrance_surface_index;
	if (!path_state_build_path(state, path) || path->step_count <= 0)
	{
		/* (the bot on the teleporter already, as it comes out: onto it) */
		if (mpbots_distance2d(&search->start_point, &mpbots_globals.teleporters[best].entrance) > 1.0f)
			return FALSE;
		csmemset(path, 0, sizeof(*path));
	}
	bot->via_teleporter = TRUE;
	bot->via_point = mpbots_globals.teleporters[best].entrance;
	bot->via_tick = game_time_get();
	bot->via_index = best;
	bot->via_climb_tick = 0;
	bot->via_top_tick = 0;
	bot->via_on_tick = 0;
	bot->via_stepped_off = FALSE;
	bot->via_step_off_until_tick = 0;
	if (mpbots_globals.teleporters[best].ladder)
	{
		mpbots_globals.ladder_tries++;
		if (getenv("HALO_MPBOT_TRACE"))
			platform_log("mpbots: trace bot %ld to the ladder at (%.1f %.1f %.1f), for (%.1f %.1f %.1f)", (long)(bot - mpbots_globals.bots) + 1,
				bot->via_point.x, bot->via_point.y, bot->via_point.z, search->goal_point.x, search->goal_point.y, search->goal_point.z);
	}
	return TRUE;
}

/* the times a teleporter sent a bot, however it came to it */
static long mpbots_teleporter_sent(long index)
{
	long kind, sent = 0;

	for (kind = 0; kind < NUMBER_OF_BOTS_THROUGH; kind++)
		sent += mpbots_globals.teleporters[index].through[kind];
	return sent;
}

/* how far a search walked to a surface it came to, and on to the point on
it (the surfaces' entry points apart: the raw way, a little longer than the
smoothed path walked, as long for every way weighed); a negative for one it
did not come to */
static real mpbots_search_walk(struct path_state const *state, long surface_index, real_point3d const *point)
{
	short node_index = surface_index != NONE ? path_node_from_hash_table((struct path_state *)state, surface_index) : NONE;

	if (node_index == NONE || node_index < 0 || node_index >= state->node_count)
		return -1.0f;
	return state->node_list[node_index].path_distance_from_origin +
		mpbots_distance3d(&state->node_list[node_index].entry_point, point);
}

/* port: a search for the bot's path answered, the goal reached in it: the
jumps and drops of the bot's region (ai_nav.c) weighed against the walk,
as a player drops off a balcony instead of walking round to the stairs, or
jumps up a ledge: the walk to its entrance (the search's), the jump, and on
from its landing (a straight line, half as long again: a walk there is no
shorter); taken when that is 70% of the walk at most and 8 units shorter.
Once a goal; the hop is the bot's next search's goal (mpbots_hop_choose keeps
it), and from where it lands it searches on */
static void mpbots_jump_shortcut(struct mpbots_bot *bot, struct mpbots_search *search)
{
	struct path_state const *state = &search->state_memory;
	long now = game_time_get(), cursor = 0, hop_index, best = NONE;
	long region = ai_nav_region(search->start_surface_index);
	real walk, best_through = REAL_MAX;

	if (bot->jump_weighed_serial == bot->goal_serial || region == NONE || bot->hop_index != NONE ||
		search->purpose != _mpbots_search_for_path ||
		mpbots_distance3d(&search->goal_point, &bot->goal_point) > 0.5f ||
		(bot->goal_kind != _mpbots_goal_objective && bot->goal_kind != _mpbots_goal_roam))
	{
		return;
	}
	bot->jump_weighed_serial = bot->goal_serial;
	walk = mpbots_search_walk(state, search->goal_surface_index, &search->goal_point);
	if (walk < 16.0f)
		return;
	while ((hop_index = ai_nav_next_jump_from(region, &cursor)) != NONE)
	{
		struct ai_nav_hop const *hop = ai_nav_hop_get(hop_index);
		real entrance, through;

		if (!ai_nav_hop_usable(hop_index, now) || ai_nav_region(hop->exit_surface_index) != region)
			continue;
		entrance = mpbots_search_walk(state, hop->entrance_surface_index, &hop->entrance);
		if (entrance < 0.0f)
			continue;
		through = entrance + hop->cost + mpbots_distance3d(&hop->exit, &search->goal_point) * 1.5f;
		if (through <= walk * 0.7f && walk - through >= 8.0f && through < best_through)
		{
			best = hop_index;
			best_through = through;
		}
	}
	if (best == NONE)
		return;
	bot->hop_index = best;
	bot->hop_serial = bot->goal_serial;
	bot->hop_take_tick = 0;
	bot->hop_jump_tick = 0;
	mpbots_globals.play.jump_shortcuts++;
	if (getenv("HALO_MPBOT_TRACE"))
		platform_log("mpbots: trace bot %ld takes hop %ld (kind %d) as a shortcut: %.0f against the walk %.0f",
			(long)(bot - mpbots_globals.bots) + 1, best, (int)ai_nav_hop_get(best)->kind, (double)best_through, (double)walk);
	/* (its next search to the hop's entrance, at once) */
	bot->path_tick = now - TICKS_PER_SECOND * 4 - 1;
}

/* the bot moved further than a step at once: sent by a teleporter when it
was at one's entrance and is at its exit (debug.txt's census, by how it came
to it) */
static void mpbots_teleporter_landed(struct mpbots_bot *bot, real_point3d const *from, real_point3d const *to, long now)
{
	long index, kind;

	/* port: (a teleporter hop taken, ai_nav.c) */
	if (bot->hop_via != NONE && ai_nav_hop_get(bot->hop_via) && ai_nav_hop_get(bot->hop_via)->kind == _ai_nav_hop_teleporter)
	{
		struct ai_nav_hop const *hop = ai_nav_hop_get(bot->hop_via);

		ai_nav_hop_result(bot->hop_via, mpbots_distance3d(to, &hop->exit) < 3.0f, now);
		bot->hop_via = NONE;
	}

	for (index = 0; index < mpbots_globals.teleporter_count; index++)
	{
		if (mpbots_globals.teleporters[index].ladder || mpbots_distance3d(&mpbots_globals.teleporters[index].exit, to) > 2.0f ||
			mpbots_distance2d(&mpbots_globals.teleporters[index].entrance, from) > 1.5f ||
			fabs(mpbots_globals.teleporters[index].entrance.z - from->z) > 2.0f)
		{
			continue;
		}
		break;
	}
	if (index >= mpbots_globals.teleporter_count)
		return;
	if (bot->via_teleporter && bot->via_index == index)
		kind = _mpbots_through_last_way;
	else
		kind = _mpbots_through_by_chance;
	mpbots_globals.teleporters[index].through[kind]++;
	mpbots_globals.shortcut_through[kind]++;
}

/* the search's way to its destination (or as near as it came): each
surface's entry point (path_state_build_path's raw steps, at most 64), the
endpoint last. TRUE with steps */
static boolean mpbots_path_raw_steps(struct path_state *state, struct path_step *raw_steps, short *raw_step_count,
	boolean *steps_finish_path, real_point3d *endpoint)
{
	short node_index, child_index = NONE;

	*steps_finish_path = TRUE;
	*raw_step_count = 0;
	if (!state->destination_valid || state->node_count <= 0)
		return FALSE;
	node_index = path_node_from_hash_table(state, state->destination.surface_index);
	*endpoint = state->destination.point;
	if (node_index == NONE)
	{
		node_index = state->closest_node_index;
		*endpoint = state->closest_point;
	}
	if (node_index < 0 || node_index >= state->node_count)
		return FALSE;
	*raw_step_count = (short)MIN(state->node_list[node_index].depth + 1, 64);
	while (node_index != NONE)
	{
		struct path_node *node;

		if (node_index < 0 || node_index >= state->node_count)
			return FALSE;
		node = &state->node_list[node_index];
		if (node->depth >= 64)
			*steps_finish_path = FALSE;
		else if (node->depth >= 0 && node->depth < *raw_step_count)
		{
			raw_steps[node->depth].surface_index = node->surface_index;
			raw_steps[node->depth].point = child_index == NONE ? *endpoint : state->node_list[child_index].entry_point;
		}
		else
			return FALSE;
		child_index = node_index;
		node_index = node->parent_node_index;
	}
	return *raw_step_count > 0;
}

/* the path as path_state_build_path makes it, the steps smoothed, but not
taken round the objects about (the obstacle avoidance found no way round:
the other bots crowding a narrow way out of a base, Longest's, all waiting
on each other); the bots push past each other, and one that stops moving
sidesteps and jumps. TRUE with a path */
static boolean mpbots_build_path_unavoided(struct path_state *state, struct path_result *path)
{
	struct path_step raw_steps[64];
	struct path_step smoothed_steps[MAXIMUM_SMOOTHED_PATH_STEPS];
	short raw_step_count, smoothed_step_count = 0;
	boolean steps_finish_path;
	real_point3d endpoint;

	csmemset(path, 0, sizeof(*path));
	if (!mpbots_path_raw_steps(state, raw_steps, &raw_step_count, &steps_finish_path, &endpoint))
		return FALSE;
	path_smooth(state, raw_step_count, raw_steps, &smoothed_step_count, smoothed_steps, &steps_finish_path);
	if (smoothed_step_count <= 0)
		return FALSE;
	smoothed_step_count = MIN(smoothed_step_count, MAXIMUM_SMOOTHED_PATH_STEPS);
	path->valid = TRUE;
	path->endpoint.point = endpoint;
	path->endpoint.surface_index = smoothed_steps[smoothed_step_count - 1].surface_index;
	path->steps_finish_path = steps_finish_path;
	path->step_count = (char)smoothed_step_count;
	path->step_index = 0;
	csmemcpy(path->steps, smoothed_steps, smoothed_step_count * sizeof(struct path_step));
	return TRUE;
}

/* a path that goes nowhere: short of its end, every step where the bot
stands. The smoothing (path_smooth) gave one at the foot of a steep bank:
all four of its steps the same point a few centimetres from the bot, which
it took as reached at once and searched again, the same, while it slid
about (Sidewinder's banks up to the side ledges, under Team Race's flags,
where the bots went round in circles: issue #40) */
static boolean mpbots_path_stalls(struct path_result const *path, real_point3d const *start)
{
	return path->valid && !path->steps_finish_path && path->step_count > 0 &&
		mpbots_distance2d(&path->steps[path->step_count - 1].point, start) <= MPBOTS_STEP_REACHED;
}

/* a stalling path's steps instead the search's own, unsmoothed: the next
surfaces' entry points beyond where the bot stands (up the bank), four at
most. TRUE when made */
static boolean mpbots_path_unsmoothed(struct path_state *state, real_point3d const *start, struct path_result *path)
{
	struct path_step raw_steps[64];
	short raw_step_count, step, count = 0;
	boolean steps_finish_path;
	real_point3d endpoint;
	struct path_result result;

	if (!mpbots_path_raw_steps(state, raw_steps, &raw_step_count, &steps_finish_path, &endpoint))
		return FALSE;
	csmemset(&result, 0, sizeof(result));
	for (step = 0; step < raw_step_count && count < (short)NUMBEROF(result.steps); step++)
	{
		if (!count && mpbots_distance2d(&raw_steps[step].point, start) <= MPBOTS_STEP_REACHED)
			continue;
		result.steps[count++] = raw_steps[step];
	}
	if (!count)
		return FALSE;
	result.valid = TRUE;
	result.steps_finish_path = steps_finish_path && step >= raw_step_count;
	result.step_count = (char)count;
	result.endpoint.point = endpoint;
	result.endpoint.surface_index = result.steps[count - 1].surface_index;
	*path = result;
	return TRUE;
}

/* a search's answer made a path: the way to the goal (or as near as the
search came), else through a teleporter when the goal is on ground the
search does not walk to; when the path's obstacle avoidance finds no way,
again with what the goal or the bot stands on (a flag's stand, a
teleporter's base) no obstacle, and failing that, the scenery and machines
about the bot are learnt to be in the way (the next searches go round them)
and this once the path is taken without the avoidance. TRUE with a path */
static boolean mpbots_search_build(struct mpbots_bot *bot, struct mpbots_search *search, boolean reached,
	struct path_result *path)
{
	struct path_state *state = &search->state_memory;
	long object_index;

	if (!search->found || state->node_count <= 0)
		return FALSE;
	/* (the search spent: every surface the bot walks to tried, the goal
	not among them) */
	if (!reached && state->heap_count <= 1 && mpbots_search_teleporter(bot, search, path))
		return TRUE;
	if (path_state_build_path(state, path) && path->step_count > 0)
		return TRUE;
	object_index = mpbots_object_at(&search->goal_point);
	if (object_index == NONE)
		object_index = mpbots_object_at(&search->start_point);
	if (object_index != NONE)
	{
		state->input.ignore_target_object_index = object_index;
		csmemset(path, 0, sizeof(*path));
		if (path_state_build_path(state, path) && path->step_count > 0)
			return TRUE;
	}
	/* (something new learnt: a new search, round it) */
	if (mpbots_paths_learn(&search->start_point, &search->goal_point) > 0)
		return FALSE;
	if (!mpbots_build_path_unavoided(state, path))
		return FALSE;
	mpbots_globals.search_unavoided++;
	return TRUE;
}

/* a search's answer taken (in the tick: the path's smoothing and the
objects it goes around are the tick's), into the bot's path */
static void mpbots_search_take(struct mpbots_bot *bot, boolean alive)
{
	struct mpbots_search *search;

	if (bot->search_slot == NONE)
		return;
	search = &mpbots_globals.search_slots[bot->search_slot];
	if (mpbots_search_state(search) != _mpbots_search_done)
		return;
	if (alive && search->goal_serial == bot->goal_serial)
	{
		struct path_state *state = &search->state_memory;
		struct path_result path;
		unsigned long long started = mpbots_time_us();
		boolean reached = state->node_count > 0 &&
			path_node_from_hash_table(state, search->goal_surface_index) != NONE;
		boolean to_hop = search->purpose == _mpbots_search_for_hop;

		/* port: (no way to the hop's entrance after all - its surface closed
		to the searches since: the hop failed, the way again next) */
		if (to_hop && !reached && state->heap_count <= 1 && state->node_count < PATH_NODE_LIST_SIZE)
		{
			if (getenv("HALO_MPBOT_TRACE"))
				platform_log("mpbots: trace bot %ld finds no way to hop %ld's entrance (%.1f %.1f %.1f) s%ld from (%.1f %.1f %.1f) s%ld",
					(long)(bot - mpbots_globals.bots) + 1, bot->hop_index, search->goal_point.x, search->goal_point.y,
					search->goal_point.z, search->goal_surface_index, search->start_point.x, search->start_point.y,
					search->start_point.z, search->start_surface_index);
			ai_nav_hop_result(bot->hop_index, FALSE, game_time_get());
			bot->hop_index = NONE;
			bot->path.valid = FALSE;
			bot->path_tick = game_time_get() - TICKS_PER_SECOND;
			bot->search_slot = NONE;
			mpbots_search_set_state(search, _mpbots_search_idle);
			mpbots_globals.search_failures++;
			return;
		}

		if (state->node_count >= PATH_NODE_LIST_SIZE)
			mpbots_globals.search_overflows++;
		if (!reached)
		{
			mpbots_globals.search_partials++;
			if (getenv("HALO_MPBOT_PATH_LOG") && atoi(getenv("HALO_MPBOT_PATH_LOG")) >= 2)
				platform_log("mpbots: path short bot %ld goal %d from (%.1f %.1f %.1f) to (%.1f %.1f %.1f) s%ld: nodes %d "
					"heap %d closest %.1f at (%.1f %.1f %.1f)", (long)(bot - mpbots_globals.bots) + 1, (int)bot->goal_kind,
					search->start_point.x, search->start_point.y, search->start_point.z, search->goal_point.x,
					search->goal_point.y, search->goal_point.z, search->goal_surface_index, (int)state->node_count,
					(int)state->heap_count, state->closest_distance, state->closest_point.x, state->closest_point.y,
					state->closest_point.z);
		}
		csmemset(&path, 0, sizeof(path));
		bot->via_teleporter = FALSE;
		if (mpbots_search_build(bot, search, reached, &path))
		{
			if (mpbots_path_stalls(&path, &search->start_point) &&
				mpbots_path_unsmoothed(&search->state_memory, &search->start_point, &path))
			{
				mpbots_globals.search_unsmoothed++;
			}
			bot->path = path;
			bot->path.step_index = 0;
			bot->path_failures = 0;
			/* (port: towards a teleporter's entrance it has yet to come to,
			no climbing on to the goal: the next search from nearer) */
			bot->path_short = !reached && !bot->via_teleporter && !to_hop;
			if (!bot->path_short)
				bot->climb_until_tick = 0;
		}
		else
		{
			bot->path.valid = FALSE;
			bot->path_failures++;
			mpbots_globals.search_failures++;
			if (getenv("HALO_MPBOT_PATH_LOG"))
				mpbots_search_log_failure(bot, search, reached);
		}
		bot->path_tick = game_time_get();
		/* port: the jumps and drops as shortcuts */
		if (bot->path.valid && reached)
			mpbots_jump_shortcut(bot, search);
		mpbots_globals.search_us += mpbots_time_us() - started;
	}
	bot->search_slot = NONE;
	mpbots_search_set_state(search, _mpbots_search_idle);
}

/* a search let go, its answer dropped (waiting for it if the helper is on
it: a search takes well under a millisecond) */
static void mpbots_search_drop(struct mpbots_search *search)
{
	for (;;)
	{
		pthread_mutex_lock(&mpbots_helper.lock);
		if (search->state != _mpbots_search_running)
		{
			search->state = _mpbots_search_idle;
			pthread_mutex_unlock(&mpbots_helper.lock);
			return;
		}
		pthread_mutex_unlock(&mpbots_helper.lock);
		sched_yield();
	}
}

/* ---------- perception */

static boolean mpbots_is_enemy(struct player_datum *player, struct player_datum *other)
{
	if (player == other || other->unit_index == NONE)
		return FALSE;
	if (game_engine_has_teams() && player->team_index == other->team_index)
		return FALSE;
	return TRUE;
}

/* ---------- moving */

static void mpbots_set_goal(struct mpbots_bot *bot, short kind, real_point3d const *point, long surface_index)
{
	/* (the same goal, near enough: the path stands) */
	if (bot->goal_kind == kind && bot->goal_surface_index == surface_index &&
		mpbots_distance3d(&bot->goal_point, point) < 1.5f)
	{
		return;
	}
	bot->goal_kind = kind;
	bot->goal_point = *point;
	bot->goal_surface_index = surface_index;
	bot->goal_tick = game_time_get();
	bot->goal_serial++;
	bot->path.valid = FALSE;
	bot->path_failures = 0;
	bot->climb_until_tick = 0;
}

/* port: whether a roaming place is one to go to: not by a goal given up a
while ago, and one the bot can get to (ai_nav.c) */
static boolean mpbots_roam_point_open(struct mpbots_bot const *bot, long index, long start_surface_index)
{
	if (game_time_get() < bot->avoid_until_tick && mpbots_distance3d(&mpbots_globals.roam_points[index], &bot->avoid_point) < 4.0f)
		return FALSE;
	return ai_nav_reachable(start_surface_index, mpbots_globals.roam_surfaces[index], game_time_get());
}

/* the next place to roam to: most often towards an enemy (the roaming place
nearest a living enemy, as a player knows where the other team's base is
and reads the motion tracker), else anywhere */
static void mpbots_pick_roam_goal(struct mpbots_bot *bot, real_point3d const *position)
{
	long tries;
	long start_surface_index = mpbots_surface_below(position, NULL);

	if (mpbots_globals.roam_point_count <= 0)
		return;
	bot->hunting = FALSE;
	if (mpbots_random_real(bot) < 0.65f)
	{
		struct player_datum *player = player_get(bot->player_index);
		struct data_iterator iterator;
		struct player_datum *other;
		long enemies[MPBOTS_MAXIMUM + MAXIMUM_LOCAL_PLAYERS];
		long enemy_count = 0;

		data_iterator_new(&iterator, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL &&
			enemy_count < (long)NUMBEROF(enemies))
		{
			if (mpbots_is_enemy(player, other))
				enemies[enemy_count++] = other->unit_index;
		}
		if (enemy_count > 0)
		{
			struct object_datum *enemy = object_get(enemies[mpbots_random(bot) % (unsigned long)enemy_count]);
			long index, nearest = NONE;
			real nearest_distance = REAL_MAX;

			for (index = 0; index < mpbots_globals.roam_point_count; index++)
			{
				real distance = mpbots_distance2d(&mpbots_globals.roam_points[index], &enemy->object.position) +
					mpbots_random_real(bot) * 6.0f;

				if (distance < nearest_distance && mpbots_distance2d(&mpbots_globals.roam_points[index], position) > 4.0f &&
					mpbots_roam_point_open(bot, index, start_surface_index))
				{
					nearest_distance = distance;
					nearest = index;
				}
			}
			if (nearest != NONE)
			{
				bot->roam_index = (short)nearest;
				bot->hunting = TRUE;
				mpbots_set_goal(bot, _mpbots_goal_roam, &mpbots_globals.roam_points[nearest], mpbots_globals.roam_surfaces[nearest]);
				return;
			}
		}
	}
	for (tries = 0; tries < 12; tries++)
	{
		short index = (short)(mpbots_random(bot) % (unsigned long)mpbots_globals.roam_point_count);

		/* (not where it is; port: nor where it cannot get) */
		if ((mpbots_distance2d(&mpbots_globals.roam_points[index], position) < 6.0f ||
			!mpbots_roam_point_open(bot, index, start_surface_index)) && tries < 11)
		{
			continue;
		}
		bot->roam_index = index;
		mpbots_set_goal(bot, _mpbots_goal_roam, &mpbots_globals.roam_points[index], mpbots_globals.roam_surfaces[index]);
		return;
	}
}

/* CTF: where a team's flag is at home, which is also where that team
captures the other's flag: its own stand (the scenario's netgame flag of its
team), but in an assault game (Invasion: ctf.assault) the other team's
stand - the flags change bases (ctf_engine_initialize_for_new_map's flag
slots), so a team takes the flag lying at its own base and runs it to the
other's (the bots took it and stood on the stand they took it from, issue
#40). FALSE for none */
static boolean mpbots_ctf_stand(long team_index, real_point3d *position)
{
	struct scenario *scenario = global_scenario_get();
	long index;

	if (game_engine_get_variant()->game_engine_index == game_engine_ctf &&
		game_engine_get_variant()->game_engine_variant.ctf.assault)
	{
		team_index = team_index ? 0 : 1;
	}
	for (index = 0; scenario && index < scenario->netgame_flags.count; index++)
	{
		struct scenario_netgame_flag *flag =
			TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

		if (flag->type == _netgame_flag_ctf_flag && flag->team_index == team_index)
		{
			*position = flag->position;
			return TRUE;
		}
	}
	return FALSE;
}

/* the flags among the weapons (weapon_is_flag: CTF's flags), in the objects'
order: found by the first bot to ask in a tick, the same for the others;
FALSE when there are more than kept (the weapons are walked then) */
static boolean mpbots_ctf_flags(void)
{
	if (!mpbots_globals.flags_found)
	{
		struct object_iterator iterator;

		mpbots_globals.flags_found = TRUE;
		mpbots_globals.flags_overflow = FALSE;
		mpbots_globals.flag_count = 0;
		object_iterator_new(&iterator, _object_mask_weapon, 0);
		while (object_iterator_next(&iterator))
		{
			if (!weapon_is_flag(iterator.index))
				continue;
			if (mpbots_globals.flag_count >= (long)NUMBEROF(mpbots_globals.flag_indices))
			{
				mpbots_globals.flags_overflow = TRUE;
				break;
			}
			mpbots_globals.flag_indices[mpbots_globals.flag_count++] = iterator.index;
		}
	}
	return !mpbots_globals.flags_overflow;
}

/* the next flag (mpbots_ctf_flags) from *position on, or the next weapon
when they were too many; NONE after the last */
static long mpbots_ctf_next_flag(struct object_iterator *iterator, long *position)
{
	if (mpbots_globals.flags_overflow)
		return object_iterator_next(iterator) ? iterator->index : NONE;
	return *position < mpbots_globals.flag_count ? mpbots_globals.flag_indices[(*position)++] : NONE;
}

/* CTF's own goals: carrying the enemy flag, its team's stand (mpbots_ctf_stand:
the HUD's nav point is beside it, and a capture needs the carrier on it),
or, where a capture needs its own flag home (the variant's flag at home to
score; not CTF's or Invasion's own), its own flag's carrier while its own
flag is carried off; its own flag
lying away from home, there (touching it returns it); its own flag carried
off, after the carrier; the enemy flag carried by a teammate, along with the
carrier (not waiting at the empty stand: two teams each holding the other's
flag, where a capture needs the team's own flag home, stood there all game).
TRUE when set */
static boolean mpbots_ctf_goal(struct mpbots_bot *bot, struct player_datum *player, real_point3d const *position)
{
	struct unit_datum *unit = unit_get(player->unit_index);
	long weapon_index = mpbots_current_weapon(unit);
	real_point3d stand, ground;
	long surface_index;
	struct object_iterator iterator;
	long chase_index = NONE, escort_index = NONE;
	long flag_index, flag_position = 0;

	if (game_engine_get_variant()->game_engine_index != game_engine_ctf ||
		!mpbots_ctf_stand(player->team_index, &stand))
	{
		return FALSE;
	}
	mpbots_ctf_flags();
	if (weapon_index != NONE && weapon_is_flag(weapon_index))
	{
		/* (its own flag carried off where a capture needs it home - the
		variant's flag at home to score, as ctf_engine_player_update reads
		it: after its carrier; else straight to the capture) */
		struct ctf_variant const *rules = &game_engine_get_variant()->game_engine_variant.ctf;

		object_iterator_new(&iterator, _object_mask_weapon, 0);
		while (rules->flag_at_home_to_score && rules->single_flag_time == 0 &&
			(flag_index = mpbots_ctf_next_flag(&iterator, &flag_position)) != NONE)
		{
			struct weapon_datum *flag = weapon_get(flag_index);

			if (weapon_is_flag(flag_index) && flag->object.owner_team_index == player->team_index &&
				flag->object.parent_object_index != NONE &&
				object_try_and_get_and_verify_type(flag->object.parent_object_index, _object_mask_unit))
			{
				surface_index = mpbots_unit_surface(flag->object.parent_object_index, &ground);
				if (surface_index != NONE)
				{
					mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
					return TRUE;
				}
			}
		}
		surface_index = mpbots_surface_below(&stand, &ground);
		if (surface_index == NONE)
			return FALSE;
		mpbots_set_goal(bot, _mpbots_goal_objective, &stand, surface_index);
		bot->goal_exact = TRUE;
		return TRUE;
	}
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	flag_position = 0;
	while ((flag_index = mpbots_ctf_next_flag(&iterator, &flag_position)) != NONE)
	{
		struct weapon_datum *flag = weapon_get(flag_index);

		if (!weapon_is_flag(flag_index))
			continue;
		if (flag->object.parent_object_index != NONE)
		{
			struct object_datum *carrier = object_try_and_get_and_verify_type(flag->object.parent_object_index,
				_object_mask_unit);

			if (carrier && carrier != (struct object_datum *)unit)
			{
				if (flag->object.owner_team_index == player->team_index)
					chase_index = flag->object.parent_object_index;
				else
					escort_index = flag->object.parent_object_index;
			}
			continue;
		}
		if (flag->object.owner_team_index != player->team_index ||
			mpbots_distance3d(&flag->object.position, &stand) < 1.5f ||
			mpbots_distance3d(&flag->object.position, position) > 40.0f)
		{
			continue;
		}
		surface_index = mpbots_surface_below(&flag->object.position, &ground);
		if (surface_index == NONE)
			continue;
		mpbots_set_goal(bot, _mpbots_goal_objective, &flag->object.position, surface_index);
		bot->goal_exact = TRUE;
		return TRUE;
	}
	if (chase_index == NONE)
		chase_index = escort_index;
	if (chase_index != NONE)
	{
		surface_index = mpbots_unit_surface(chase_index, &ground);
		if (surface_index != NONE && mpbots_distance3d(&ground, position) > 2.0f)
		{
			mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
			return TRUE;
		}
		/* (beside the carrier: about it, not standing) */
		if (surface_index != NONE)
			return FALSE;
	}
	return FALSE;
}

/* where the bot goes: the game's nav points for it, or
about the map */
static void mpbots_choose_goal(struct mpbots_bot *bot, long player_index, real_point3d const *position)
{
	real_point3d goals[8];
	long goal_count;
	long now = game_time_get();

	bot->goal_exact = FALSE;
	/* (a while from the game's goals, which it found no way to) */
	if (now < bot->objective_rest_until_tick)
		goal_count = 0;
	else
	{
		if (mpbots_ctf_goal(bot, player_get(player_index), position))
			return;
		goal_count = game_engine_port_player_goals(player_index, goals, NUMBEROF(goals));
	}
	if (goal_count > 0)
	{
		long index, nearest = 0;
		real nearest_distance = REAL_MAX;
		real_point3d ground;
		long surface_index;

		for (index = 0; index < goal_count; index++)
		{
			real distance = mpbots_distance3d(&goals[index], position);

			if (distance < nearest_distance)
			{
				nearest_distance = distance;
				nearest = index;
			}
		}
		/* (a nav point floats above its place) */
		surface_index = mpbots_surface_below(&goals[nearest], &ground);
		if (surface_index != NONE)
		{
			mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
			/* (a hill is to be stood in, not beside: Chiron TL34's is a
			metre across, and a bot a metre from its middle held nothing) */
			bot->goal_exact = game_engine_get_variant()->game_engine_index == game_engine_king;
			return;
		}
	}
	if (bot->goal_kind != _mpbots_goal_roam || mpbots_distance2d(&bot->goal_point, position) < 1.5f ||
		now - bot->goal_tick > TICKS_PER_SECOND * (bot->hunting ? 12 : 40))
	{
		mpbots_pick_roam_goal(bot, position);
	}
}

/* port: whether a bot whose path stopped short goes on in a straight line,
jumping: its goal in its own region (a search out of nodes), or where the
regions are not known */
static boolean mpbots_climb_allowed(struct mpbots_bot *bot, long unit_index)
{
	real_point3d ground;
	long surface_index = mpbots_unit_surface(unit_index, &ground);
	long region = ai_nav_region(surface_index), goal_region = ai_nav_region(bot->goal_surface_index);

	return region == NONE || goal_region == NONE || region == goal_region;
}

/* port: a hop begun at its entrance: a teleporter or a ladder handed to
their way (mpbots_follow_path's via), a jump taken here */
static void mpbots_hop_begin(struct mpbots_bot *bot, long now)
{
	struct ai_nav_hop const *hop = ai_nav_hop_get(bot->hop_index);

	if (hop->kind == _ai_nav_hop_teleporter || hop->kind == _ai_nav_hop_ladder)
	{
		bot->via_teleporter = TRUE;
		bot->via_point = hop->entrance;
		bot->via_tick = now;
		bot->via_index = hop->teleporter_index;
		bot->via_climb_tick = 0;
		bot->via_top_tick = 0;
		bot->via_on_tick = 0;
		bot->via_stepped_off = FALSE;
		bot->via_step_off_until_tick = 0;
		if (hop->kind == _ai_nav_hop_ladder)
			mpbots_globals.ladder_tries++;
		bot->hop_via = bot->hop_index;
		bot->hop_index = NONE;
		return;
	}
	bot->hop_take_tick = now;
	bot->hop_jump_tick = 0;
	if (getenv("HALO_MPBOT_TRACE"))
		platform_log("mpbots: trace bot %ld takes hop %ld (kind %d%s) at tick %ld from (%.2f %.2f %.2f) over (%.2f %.2f %.2f) to (%.2f %.2f %.2f)",
			(long)(bot - mpbots_globals.bots) + 1, bot->hop_index, (int)hop->kind, hop->needs_jump ? ", jumped" : "", now,
			hop->entrance.x, hop->entrance.y, hop->entrance.z, hop->edge.x, hop->edge.y, hop->edge.z, hop->exit.x, hop->exit.y,
			hop->exit.z);
}

/* port: the hop ended: where the bot came out told (its region the hop's
landing's: taken), a new path from there */
static void mpbots_hop_end(struct mpbots_bot *bot, long hop_index, long unit_index, long now)
{
	struct ai_nav_hop const *hop = ai_nav_hop_get(hop_index);
	real_point3d ground;
	long surface_index = mpbots_unit_surface(unit_index, &ground);
	/* (into the landing's region; a drop or a jump within one, at the
	landing's height near it) */
	boolean at_landing = hop && fabs(ground.z - hop->exit.z) < 0.4f && mpbots_distance2d(&ground, &hop->exit) < 1.5f;
	boolean taken = hop && (at_landing || (ai_nav_region(surface_index) != NONE &&
		ai_nav_region(surface_index) == ai_nav_region(hop->exit_surface_index) &&
		ai_nav_region(hop->entrance_surface_index) != ai_nav_region(hop->exit_surface_index)));

	ai_nav_hop_result(hop_index, taken, now);
	if (getenv("HALO_MPBOT_TRACE") && hop)
		platform_log("mpbots: trace bot %ld hop %ld (kind %d) %s at (%.1f %.1f %.1f), landing (%.1f %.1f %.1f)",
			(long)(bot - mpbots_globals.bots) + 1, hop_index, (int)hop->kind, taken ? "taken" : "failed", ground.x, ground.y,
			ground.z, hop->exit.x, hop->exit.y, hop->exit.z);
	bot->hop_index = NONE;
	bot->hop_take_tick = 0;
	bot->path.valid = FALSE;
	bot->path_tick = now - TICKS_PER_SECOND;
	bot->stuck_position = ground;
	bot->stuck_tick = now;
}

/* port: taking a jump hop: on towards its landing; at the edge the jump
(an up jump, a gap, a railing first; the feet tucked in the air: crouched
from the jump's rise, as a player crouch-jumps onto a ledge), a drop walked
off; landed, or three seconds on, the hop ended. TRUE while under way */
static boolean mpbots_hop_take(struct mpbots_bot *bot, long unit_index, real_point3d const *position, real *direction)
{
	long now = game_time_get();
	struct ai_nav_hop const *hop = ai_nav_hop_get(bot->hop_index);
	struct biped_datum *biped = biped_try_and_get(unit_index);
	boolean airborne = biped && TEST_FLAG(biped->biped.flags, _biped_airborne_bit);
	real to_edge;

	if (!hop)
	{
		bot->hop_index = NONE;
		return FALSE;
	}
	to_edge = mpbots_distance2d(&hop->edge, position);
	*direction = (real)atan2(hop->exit.y - position->y, hop->exit.x - position->x);
	if (!bot->hop_jump_tick)
	{
		/* (at the edge, or a moment on: up; a drop: walked off, or hopped
		over its railing) */
		/* (port: at the edge itself - the wall's foot for a jump up - with
		the speed the walk there gave: from further back the jump rose and
		came down where it began, Wizard's platforms) */
		if (hop->needs_jump && (to_edge < 0.15f || now - bot->hop_take_tick > TICKS_PER_SECOND * 2 / 3) && !airborne)
		{
			bot->hop_press_jump = TRUE;
			bot->hop_jump_tick = now;
			if (hop->kind == _ai_nav_hop_jump_up || mpbots_distance2d(&hop->edge, &hop->exit) > 0.8f)
			{
				bot->crouch_from_tick = now + 3;
				bot->crouch_until_tick = now + 18;
			}
		}
		else if (!hop->needs_jump && (airborne || mpbots_distance2d(&hop->entrance, position) > mpbots_distance2d(&hop->entrance, &hop->edge) + 0.2f))
			bot->hop_jump_tick = now;
	}
	if (bot->hop_jump_tick && now - bot->hop_jump_tick > 5 && !airborne)
	{
		mpbots_hop_end(bot, bot->hop_index, unit_index, now);
		return FALSE;
	}
	if (now - bot->hop_take_tick > TICKS_PER_SECOND * 3)
	{
		mpbots_hop_end(bot, bot->hop_index, unit_index, now);
		return FALSE;
	}
	return TRUE;
}

/* the direction the bot walks (radians), following its path; FALSE when
it has nowhere to go */
static boolean mpbots_follow_path(struct mpbots_bot *bot, long unit_index, real_point3d const *position, real *direction)
{
	long now = game_time_get();

	if (bot->goal_kind == _mpbots_goal_none)
		return FALSE;
	if (now < bot->escape_until_tick)
	{
		*direction = bot->escape_direction;
		return TRUE;
	}
	/* port: taking a hop (ai_nav.c) */
	if (bot->hop_index != NONE && bot->hop_take_tick && mpbots_hop_take(bot, unit_index, position, direction))
		return TRUE;
	/* (at the end of a path short of its goal: straight on, jumping, while
	it comes nearer (the walkable surfaces miss ramps a biped walks up:
	Prisoner's, Wizard's); then the game's goals left a while) */
	if (bot->climb_until_tick)
	{
		real distance = mpbots_distance3d(&bot->goal_point, position);

		if (distance < bot->climb_best_distance - 0.5f && now - bot->climb_start_tick < TICKS_PER_SECOND * 20)
		{
			bot->climb_best_distance = distance;
			bot->climb_until_tick = now + TICKS_PER_SECOND * 3;
		}
		if (now < bot->climb_until_tick && distance > 1.0f)
		{
			*direction = (real)atan2(bot->goal_point.y - position->y, bot->goal_point.x - position->x);
			return TRUE;
		}
		bot->climb_until_tick = 0;
		if (distance > 1.0f)
		{
			if (bot->goal_kind == _mpbots_goal_objective)
				bot->objective_rest_until_tick = now + TICKS_PER_SECOND * 10;
			bot->goal_kind = _mpbots_goal_none;
			return FALSE;
		}
	}
	/* port: (at a ladder's foot: up it, facing it, until it is up to the
	top's height - a biped walks up a climbable surface it faces, bipeds.c
	- then on to the landing beyond, five and two seconds at most; a new
	path from there. Once at its foot, no new search: one's answer started
	the climb again from the foot) */
	if (bot->via_teleporter && bot->via_index >= 0 && bot->via_index < mpbots_globals.teleporter_count &&
		mpbots_globals.teleporters[bot->via_index].ladder && (bot->via_climb_tick || !bot->path.valid))
	{
		long ladder = bot->via_index;

		if (!bot->via_climb_tick && now - bot->via_tick < TICKS_PER_SECOND * 6 &&
			mpbots_distance2d(&bot->via_point, position) > 0.3f)
		{
			*direction = (real)atan2(bot->via_point.y - position->y, bot->via_point.x - position->x);
			return TRUE;
		}
		if (!bot->via_climb_tick)
			bot->via_climb_tick = now;
		if (!bot->via_top_tick && position->z < mpbots_globals.teleporters[ladder].top_z - 0.25f &&
			now - bot->via_climb_tick < TICKS_PER_SECOND * 8)
		{
			*direction = mpbots_globals.teleporters[ladder].climb_direction;
			/* (a jump onto it, now and then: walked into, it holds a
			biped at its foot) */
			if (!((now - bot->via_climb_tick) % 15))
				bot->ladder_jump = TRUE;
			return TRUE;
		}
		if (!bot->via_top_tick)
		{
			bot->via_top_tick = now;
			/* port: (turned at once to the landing, a player's flick: walked
			backwards off a ladder, a biped barely moves and falls back) */
			bot->yaw = (real)atan2(mpbots_globals.teleporters[ladder].exit.y - position->y,
				mpbots_globals.teleporters[ladder].exit.x - position->x);
			if (position->z >= mpbots_globals.teleporters[ladder].top_z - 0.25f)
			{
				mpbots_globals.ladder_climbs++;
				mpbots_globals.teleporters[ladder].climbs++;
			}
			else
				mpbots_globals.teleporters[ladder].failures++;
			if (getenv("HALO_MPBOT_TRACE"))
				platform_log("mpbots: trace bot %ld off the ladder at (%.1f %.1f %.1f), top %.1f, after %.1f s", (long)(bot - mpbots_globals.bots) + 1,
					position->x, position->y, position->z, mpbots_globals.teleporters[ladder].top_z,
					(real)(now - bot->via_climb_tick) / TICKS_PER_SECOND);
		}
		/* port: (a hop onto the landing, once turned to it) */
		if (now - bot->via_top_tick == 3)
			bot->ladder_jump = TRUE;
		if (now - bot->via_top_tick < TICKS_PER_SECOND * 2 &&
			mpbots_distance2d(&mpbots_globals.teleporters[ladder].exit, position) > 0.4f &&
			position->z >= mpbots_globals.teleporters[ladder].top_z - 0.5f)
		{
			*direction = (real)atan2(mpbots_globals.teleporters[ladder].exit.y - position->y,
				mpbots_globals.teleporters[ladder].exit.x - position->x);
			return TRUE;
		}
		bot->via_teleporter = FALSE;
		bot->path.valid = FALSE;
		bot->path_tick = now - TICKS_PER_SECOND;
		mpbots_search_ask(bot, unit_index);
	}
	/* (a new path now and then: the objects about move, and the goal) */
	if ((!bot->path.valid || now - bot->path_tick > TICKS_PER_SECOND * 4) &&
		now - bot->path_tick > TICKS_PER_SECOND / 3)
	{
		mpbots_search_ask(bot, unit_index);
	}
	if (bot->path.valid)
	{
		while (bot->path.step_index < bot->path.step_count)
		{
			struct path_step *step = &bot->path.steps[(long)bot->path.step_index];

			if (mpbots_distance2d(&step->point, position) > MPBOTS_STEP_REACHED)
				break;
			bot->path.step_index++;
		}
		if (bot->path.step_index >= bot->path.step_count)
		{
			bot->path.valid = FALSE;
			/* port: (at a hop's entrance: taken from next tick) */
			if (bot->hop_index != NONE && bot->hop_serial == bot->goal_serial && !bot->hop_take_tick &&
				mpbots_distance2d(&ai_nav_hop_get(bot->hop_index)->entrance, position) < 1.0f)
			{
				mpbots_hop_begin(bot, now);
				return mpbots_hop_take(bot, unit_index, position, direction);
			}
			/* (as near as the search came, the goal on above or beyond:
			on towards it; port: not when the goal is in another region,
			which a straight line jumping never reached: the wall between
			was most of the bots' stuck moments) */
			if (bot->path.steps_finish_path && bot->path_short && mpbots_distance3d(&bot->goal_point, position) > 1.5f &&
				!bot->climb_until_tick && mpbots_climb_allowed(bot, unit_index))
			{
				bot->climb_start_tick = now;
				bot->climb_until_tick = now + TICKS_PER_SECOND * 3;
				bot->climb_best_distance = mpbots_distance3d(&bot->goal_point, position);
				*direction = (real)atan2(bot->goal_point.y - position->y, bot->goal_point.x - position->x);
				return TRUE;
			}
			/* (the whole way walked: there, or at the teleporter) */
			if (bot->path.steps_finish_path && !bot->via_teleporter)
				return FALSE;
			if (!bot->via_teleporter)
				mpbots_search_ask(bot, unit_index);
		}
		else
		{
			struct path_step *step = &bot->path.steps[(long)bot->path.step_index];

			*direction = (real)atan2(step->point.y - position->y, step->point.x - position->x);
			return TRUE;
		}
	}
	/* (at the teleporter: onto it, a few seconds at most; port: a ladder's
	foot, up it next tick, above) */
	if (bot->via_teleporter && !mpbots_globals.teleporters[bot->via_index].ladder)
	{
		/* (port: on it a third of a second and not sent - just come out of
		it the other way, which keeps a player from going back until a unit
		off it (game_engine_update_teleporter's teleporter_index), or its
		exit taken by another: off it a step and back on, once; Chiron
		TL34's two-way teleporters held bots on them) */
		if (now - bot->via_tick < TICKS_PER_SECOND * 6)
		{
			real distance = mpbots_distance2d(&bot->via_point, position);

			if (now < bot->via_step_off_until_tick)
			{
				*direction = bot->via_step_off_direction;
				return TRUE;
			}
			/* (on it: within the game's half a unit of its flag, a little
			less; walked to its middle all the while) */
			if (distance > 0.35f)
				bot->via_on_tick = 0;
			else if (!bot->via_on_tick)
				bot->via_on_tick = now;
			if (distance > 0.1f && (!bot->via_on_tick || now - bot->via_on_tick <= TICKS_PER_SECOND / 3 || bot->via_stepped_off))
			{
				*direction = (real)atan2(bot->via_point.y - position->y, bot->via_point.x - position->x);
				return TRUE;
			}
			if (now - bot->via_on_tick > TICKS_PER_SECOND / 3 && !bot->via_stepped_off)
			{
				/* (the way off it that is open a unit and a half: teleporters
				stand against walls) */
				unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit);
				struct collision_result collision;
				real_point3d chest = *position;
				long turn;

				chest.z += MPBOTS_CHEST_HEIGHT;
				bot->via_step_off_direction = bot->yaw + MPBOTS_PI;
				for (turn = 0; turn < 8; turn++)
				{
					real angle = bot->yaw + MPBOTS_PI + (real)((turn + 1) / 2) * (turn & 1 ? 1.0f : -1.0f) * MPBOTS_PI * 0.25f;
					real_vector3d vector = { (real)cos(angle) * 1.5f, (real)sin(angle) * 1.5f, 0.0f };

					if (!collision_test_vector(flags, &chest, &vector, unit_index, &collision))
					{
						bot->via_step_off_direction = angle;
						break;
					}
				}
				bot->via_stepped_off = TRUE;
				bot->via_step_off_until_tick = now + TICKS_PER_SECOND * 2 / 3;
				bot->via_on_tick = 0;
				*direction = bot->via_step_off_direction;
				return TRUE;
			}
			if (now - bot->via_on_tick <= TICKS_PER_SECOND)
			{
				*direction = (real)atan2(bot->via_point.y - position->y, bot->via_point.x - position->x);
				return TRUE;
			}
		}
		bot->via_teleporter = FALSE;
		mpbots_search_ask(bot, unit_index);
	}
	/* port: (a hop's entrance: on to it, and taken there) */
	if (bot->hop_index != NONE && bot->hop_serial == bot->goal_serial && !bot->hop_take_tick)
	{
		struct ai_nav_hop const *hop = ai_nav_hop_get(bot->hop_index);

		if (mpbots_distance2d(&hop->entrance, position) < 0.6f)
		{
			mpbots_hop_begin(bot, now);
			if (bot->hop_index != NONE)
				return mpbots_hop_take(bot, unit_index, position, direction);
		}
		else if (mpbots_distance2d(&hop->entrance, position) < 4.0f)
		{
			*direction = (real)atan2(hop->entrance.y - position->y, hop->entrance.x - position->x);
			return TRUE;
		}
	}
	/* (no path yet, or none found: straight there) */
	if (mpbots_distance2d(&bot->goal_point, position) < 1.0f)
		return FALSE;
	*direction = (real)atan2(bot->goal_point.y - position->y, bot->goal_point.x - position->x);
	return TRUE;
}

/* ---------- a bot's tick */

static void mpbots_bot_reset(struct mpbots_bot *bot, long player_index, long bot_index)
{
	long serial = bot->goal_serial;

	if (bot->search_slot != NONE && mpbots_globals.search_slots)
		mpbots_search_drop(&mpbots_globals.search_slots[bot->search_slot]);
	csmemset(bot, 0, sizeof(*bot));
	bot->search_slot = NONE;
	bot->player_index = player_index;
	bot->unit_index = NONE;
	bot->goal_surface_index = NONE;
	bot->goal_serial = serial + 1;
	bot->random = 0x2545F491UL * (unsigned long)(bot_index + 1) ^ (unsigned long)network_game_get_random_seed();
	/* port: (debug) HALO_MPBOT_SEED=<n>: the bots' numbers otherwise, for runs
	of the same input that differ (their statistics' spread) */
	if (getenv("HALO_MPBOT_SEED"))
		bot->random ^= (unsigned long)atol(getenv("HALO_MPBOT_SEED")) * 0x9E3779B9UL;
	bot->hop_index = NONE;
	bot->hop_via = NONE;
}

/* a bot's tick: what it knows of itself, and the controls it builds */
struct mpbots_tick
{
	struct player_datum *player;
	struct unit_datum *unit;
	struct object_datum *object;
	long now;
	real_point3d position;
	long weapon_index;
	/* the controls: buttons, where it walks, how hard */
	unsigned long flags;
	boolean moving;
	real move_direction;
	real throttle_scale;
	struct player_action *action;
};

/* walking to the goal, looking where it goes; there, a look about (and the
last bit straight onto a spot); a reload */
static void mpbots_bot_walk(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	real direction;

	if (mpbots_follow_path(bot, tick->player->unit_index, &tick->position, &direction))
	{
		real turn = 12.0f * MPBOTS_DEGREES;
		real off = mpbots_angle_difference(direction, bot->yaw);

		tick->move_direction = direction;
		tick->moving = TRUE;
		bot->yaw += PIN(off, -turn, turn);
		bot->pitch += PIN(-bot->pitch, -0.05f, 0.05f);
		if (bot->climb_until_tick && tick->now < bot->climb_until_tick && (bot->climb_until_tick - tick->now) % 20 == 0)
			tick->flags |= FLAG(_unit_control_jump_bit);
		if (bot->ladder_jump)
		{
			tick->flags |= FLAG(_unit_control_jump_bit);
			bot->ladder_jump = FALSE;
		}
	}
	else
	{
		bot->yaw += 2.0f * MPBOTS_DEGREES;
		if (bot->goal_kind == _mpbots_goal_roam)
			bot->goal_kind = _mpbots_goal_none;
		/* (on to a spot that must be stood on) */
		if (bot->goal_kind == _mpbots_goal_objective && bot->goal_exact &&
			mpbots_distance2d(&bot->goal_point, &tick->position) > 0.15f)
		{
			tick->move_direction = (real)atan2(bot->goal_point.y - tick->position.y, bot->goal_point.x - tick->position.x);
			tick->moving = TRUE;
			tick->throttle_scale = 0.5f;
		}
	}
	if (tick->weapon_index != NONE && mpbots_weapon_loaded(tick->weapon_index) < 0.4f)
	{
		tick->flags |= FLAG(_unit_control_weapon_reload_bit);
	}
}

/* the bots in each other's way (a team's bots leaving their base by the same
door, Longest's, jammed in it a whole game, each going round the others):
the one with the higher index steps back from the other, while the other
moves, so that the first goes through */
static void mpbots_bot_yield(struct mpbots_bot *bot, long bot_index, struct mpbots_tick *tick)
{
	long index;

	if (!tick->moving || tick->object->object.parent_object_index != NONE)
		return;
	for (index = 0; index < bot_index; index++)
	{
		struct mpbots_bot *other = &mpbots_globals.bots[index];
		struct object_datum *object;
		real dx, dy, distance, velocity;

		if (other->player_index == NONE || other->unit_index == NONE)
			continue;
		object = (struct object_datum *)object_try_and_get_and_verify_type(other->unit_index, _object_mask_unit);
		if (!object || object->object.parent_object_index != NONE)
			continue;
		dx = object->object.position.x - tick->position.x;
		dy = object->object.position.y - tick->position.y;
		distance = (real)sqrt(dx * dx + dy * dy);
		velocity = (real)sqrt(object->object.translational_velocity.i * object->object.translational_velocity.i +
			object->object.translational_velocity.j * object->object.translational_velocity.j);
		if (distance > 1.1f || distance < 0.01f || fabs(object->object.position.z - tick->position.z) > 1.5f ||
			velocity < 0.02f ||
			(dx * (real)cos(tick->move_direction) + dy * (real)sin(tick->move_direction)) < 0.3f * distance)
		{
			continue;
		}
		tick->move_direction = (real)atan2(-dy, -dx);
		tick->throttle_scale = 0.6f;
		return;
	}
}

/* weapons: the other one when this one is empty */
static void mpbots_bot_weapons(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	short current_slot = tick->unit->unit.current_weapon_index;

	if (tick->weapon_index != NONE && mpbots_weapon_empty(tick->weapon_index))
	{
		short slot;

		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long other = tick->unit->unit.weapon_object_indices[slot];

			if (slot != current_slot && other != NONE && !mpbots_weapon_empty(other))
			{
				tick->action->desired_weapon_index = slot;
				break;
			}
		}
	}
}

/* port: what stands before a stuck bot, the way it walks (debug.txt's
moves line): a ray at its knees and one at its chest, half a unit on, against
the level, scenery and machines (not the other bots); a low wall when the
first meets one and the second none */
static short mpbots_stuck_obstacle(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	real_vector3d vector = { (real)cos(tick->move_direction) * 0.6f, (real)sin(tick->move_direction) * 0.6f, 0.0f };
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit);
	struct collision_result collision;
	real_point3d knee = tick->position, chest = tick->position;
	boolean low, high;

	(void)bot;
	knee.z += MPBOTS_KNEE_HEIGHT;
	chest.z += MPBOTS_CHEST_HEIGHT;
	low = collision_test_vector(flags, &knee, &vector, tick->player->unit_index, &collision);
	high = collision_test_vector(flags, &chest, &vector, tick->player->unit_index, &collision);
	return high ? _mpbots_obstacle_tall : low ? _mpbots_obstacle_low : _mpbots_obstacle_none;
}

/* port: whether the way a bot would step aside to is open: a ray at its
chest a unit to that side (the level, scenery, machines) */
static boolean mpbots_side_open(struct mpbots_tick *tick, real direction)
{
	real_vector3d vector = { (real)cos(direction) * 1.0f, (real)sin(direction) * 1.0f, 0.0f };
	struct collision_result collision;
	real_point3d chest = tick->position;

	chest.z += MPBOTS_CHEST_HEIGHT;
	return !collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit), &chest, &vector, tick->player->unit_index, &collision);
}

/* port: the goal given up after three times stuck: not gone for again a
while (as one it finds no way to), another roaming place */
static void mpbots_goal_give_up(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	long now = tick->now;

	mpbots_globals.stuck_giveups++;
	switch (bot->goal_kind)
	{
	case _mpbots_goal_objective:
		bot->objective_rest_until_tick = now + TICKS_PER_SECOND * 5;
		break;
	default:
		break;
	}
	bot->avoid_point = bot->goal_point;
	bot->avoid_until_tick = now + TICKS_PER_SECOND * 20;
	bot->goal_kind = _mpbots_goal_none;
	bot->hop_index = NONE;
	bot->stuck_count = 0;
	if (mpbots_globals.roam_point_count > 0)
		mpbots_pick_roam_goal(bot, &tick->position);
}

/* stuck: not moving for a second while it walks - port: what stands before
it looked at, and got past as a player does: a low wall (a crate, a step, a
railing) jumped, the feet tucked; a tall one walked round, to the side that
is open; again, backed off and round the other way, jumping; the third
time the goal given up a while. A low wall met as it walks is jumped at
once (five ticks barely moving, a look ahead), before it is stuck */
static void mpbots_bot_unstick(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	long now = tick->now;
	struct biped_datum *biped = biped_try_and_get(tick->player->unit_index);
	boolean airborne = biped && TEST_FLAG(biped->biped.flags, _biped_airborne_bit);
	/* (port: on a ladder, or at a teleporter's entrance waiting to be sent
	or stepping off it and back: no getting past anything) */
	boolean ladder = (bot->via_teleporter && bot->via_climb_tick && !bot->via_top_tick) ||
		(bot->via_teleporter && bot->via_index >= 0 && bot->via_index < mpbots_globals.teleporter_count &&
			!mpbots_globals.teleporters[bot->via_index].ladder && mpbots_distance2d(&bot->via_point, &tick->position) < 2.0f);
	boolean hop = bot->hop_index != NONE && bot->hop_take_tick;
	real speed = (real)sqrt(tick->object->object.translational_velocity.i * tick->object->object.translational_velocity.i +
		tick->object->object.translational_velocity.j * tick->object->object.translational_velocity.j);

	if (tick->moving && !airborne && !ladder && !hop && now >= bot->unstick_until_tick &&
		tick->object->object.parent_object_index == NONE)
	{
		bot->slow_ticks = speed < 0.02f ? bot->slow_ticks + 1 : 0;
		if (bot->slow_ticks >= 5 && now >= bot->probe_tick)
		{
			bot->probe_tick = now + TICKS_PER_SECOND / 3;
			if (mpbots_stuck_obstacle(bot, tick) == _mpbots_obstacle_low)
			{
				tick->flags |= FLAG(_unit_control_jump_bit);
				bot->crouch_from_tick = now + 3;
				bot->crouch_until_tick = now + 16;
				mpbots_globals.play.walk_jumps++;
			}
		}
	}
	else
		bot->slow_ticks = 0;
	if (now - bot->stuck_tick >= TICKS_PER_SECOND)
	{
		if (tick->moving && mpbots_distance2d(&tick->position, &bot->stuck_position) < 0.4f &&
			tick->object->object.parent_object_index == NONE && !ladder && !hop)
		{
			short obstacle = mpbots_stuck_obstacle(bot, tick);
			real side = mpbots_random_real(bot) < 0.5f ? -1.0f : 1.0f;

			mpbots_globals.stuck_events++;
			if (!bot->path.valid)
				mpbots_globals.play.stuck_pathless++;
			if (obstacle == _mpbots_obstacle_low)
				mpbots_globals.stuck_low++;
			else if (obstacle == _mpbots_obstacle_tall)
				mpbots_globals.stuck_tall++;
			else
				mpbots_globals.stuck_clear++;
			bot->stuck_count++;
			if (getenv("HALO_MPBOT_STUCK_LOG"))
				platform_log("mpbots: stuck bot %ld at (%.1f %.1f %.1f) dir %.0f goal %d (%.1f %.1f %.1f) %.1f away path %s %d/%d%s%s%s obstacle %d count %d",
					(long)(bot - mpbots_globals.bots) + 1, tick->position.x, tick->position.y, tick->position.z,
					tick->move_direction / MPBOTS_DEGREES, (int)bot->goal_kind, bot->goal_point.x, bot->goal_point.y,
					bot->goal_point.z, mpbots_distance3d(&bot->goal_point, &tick->position), bot->path.valid ? "yes" : "no",
					(int)bot->path.step_index, (int)bot->path.step_count, bot->path_short ? " short" : "",
					bot->via_teleporter ? " via" : "", bot->climb_until_tick ? " climbing" : "",
					(int)obstacle, (int)bot->stuck_count);
			if (getenv("HALO_MPBOT_STUCK_LOG") && bot->path.valid)
				platform_log("mpbots: stuck bot %ld: hop %ld (kind %d)%s, step (%.1f %.1f %.1f), path tick %ld ago",
					(long)(bot - mpbots_globals.bots) + 1, bot->hop_index,
					bot->hop_index != NONE ? (int)ai_nav_hop_get(bot->hop_index)->kind : -1, bot->via_teleporter ? " via" : "",
					bot->path.steps[(long)bot->path.step_index].point.x, bot->path.steps[(long)bot->path.step_index].point.y,
					bot->path.steps[(long)bot->path.step_index].point.z, now - bot->path_tick);
			bot->path.valid = FALSE;
			bot->unstick_jump = FALSE;
			if (bot->stuck_count >= 3)
				mpbots_goal_give_up(bot, tick);
			else if (bot->stuck_count == 1 && obstacle == _mpbots_obstacle_low)
			{
				/* (a low wall: over it, the feet tucked) */
				bot->unstick_direction = tick->move_direction;
				bot->unstick_until_tick = now + TICKS_PER_SECOND / 2;
				bot->unstick_jump = TRUE;
			}
			else
			{
				/* (round it, to the open side: the first time sidestepping,
				the second backing off aslant, the other way, jumping) */
				if (mpbots_side_open(tick, tick->move_direction + side * MPBOTS_PI * 0.5f))
					;
				else if (mpbots_side_open(tick, tick->move_direction - side * MPBOTS_PI * 0.5f))
					side = -side;
				if (bot->stuck_count == 1)
				{
					bot->unstick_direction = tick->move_direction + side * MPBOTS_PI * 0.5f;
					bot->unstick_until_tick = now + TICKS_PER_SECOND * 2 / 3;
					bot->unstick_jump = obstacle == _mpbots_obstacle_none;
				}
				else
				{
					bot->unstick_direction = tick->move_direction + MPBOTS_PI - side * MPBOTS_PI * 0.3f;
					bot->unstick_until_tick = now + TICKS_PER_SECOND * 2 / 3;
					bot->unstick_jump = TRUE;
				}
			}
			bot->unstick_from_tick = now;
		}
		else
			bot->stuck_count = 0;
		bot->stuck_position = tick->position;
		bot->stuck_tick = now;
	}
	if (now < bot->unstick_until_tick)
	{
		tick->move_direction = bot->unstick_direction;
		tick->moving = TRUE;
		if (bot->unstick_jump && now - bot->unstick_from_tick == 2)
		{
			tick->flags |= FLAG(_unit_control_jump_bit);
			bot->crouch_from_tick = now + 3;
			bot->crouch_until_tick = now + 16;
		}
	}
}

/* (debug) HALO_MPBOT_TRACE=<seconds>: each bot's state that often */
static void mpbots_bot_trace(struct mpbots_bot *bot, long bot_index, struct mpbots_tick *tick)
{
	static long trace = -1;
	long now = tick->now;

	if (trace < 0)
	{
		char const *setting = getenv("HALO_MPBOT_TRACE");

		trace = setting ? atol(setting) * TICKS_PER_SECOND : 0;
	}
	if (trace <= 0 || now % trace != bot_index)
		return;
	platform_log("mpbots: trace %ld bot %ld at (%.1f %.1f %.1f) goal %d (%.1f %.1f %.1f) s%ld path %s %d/%d%s "
		"stuck %d yaw %.0f thr %.2f/%.2f flags %lx search %ld fail %ld",
		now, bot_index + 1, tick->position.x, tick->position.y, tick->position.z, (int)bot->goal_kind,
		bot->goal_point.x, bot->goal_point.y, bot->goal_point.z, bot->goal_surface_index,
		bot->path.valid ? "yes" : "no", (int)bot->path.step_index, (int)bot->path.step_count,
		bot->path.steps_finish_path ? " (all)" : "", (int)bot->stuck_count,
		bot->yaw / MPBOTS_DEGREES, tick->action->throttle.i, tick->action->throttle.j, tick->action->control_flags,
		bot->search_slot, bot->path_failures);
	if (bot->path.valid)
	{
		char steps[200];
		int length = 0;
		long step;

		for (step = 0; step < bot->path.step_count && length < (int)sizeof(steps) - 40; step++)
			length += snprintf(steps + length, sizeof(steps) - (size_t)length, " (%.1f %.1f %.1f)",
				bot->path.steps[step].point.x, bot->path.steps[step].point.y, bot->path.steps[step].point.z);
		platform_log("mpbots: trace path%s%s", steps, bot->via_teleporter ? " to a teleporter" : "");
	}
	if (tick->weapon_index != NONE)
	{
		struct weapon_datum *weapon = weapon_get(tick->weapon_index);
		short slot;

		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long other = tick->unit->unit.weapon_object_indices[slot];

			if (slot != tick->unit->unit.current_weapon_index && other != NONE)
				platform_log("mpbots: trace other weapon %s", tag_get_name(object_get(other)->definition_index));
		}
		platform_log("mpbots: trace weapon %s slot %d loaded %d total %d fired %ld ago",
			tag_get_name(weapon->definition_index), (int)tick->unit->unit.current_weapon_index,
			(int)weapon->weapon.magazines[0].rounds_loaded, (int)weapon->weapon.magazines[0].rounds_total,
			now - weapon->weapon.game_time_last_fired);
	}
}

/* port: the bot's play this tick counted (debug.txt's play line): the
jump pressed, the weapons it holds - one it did not hold
last tick picked up (not as it spawns: what it spawns with) - and whether
one is a power weapon, and two held */
static void mpbots_play_count(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	short slot, held = 0;
	boolean power = FALSE;

	if (TEST_FLAG(tick->flags, _unit_control_jump_bit))
		mpbots_globals.play.jumps_moving++;
	mpbots_globals.play.alive_ticks++;
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long weapon_index = tick->unit->unit.weapon_object_indices[slot];
		long definition_index = weapon_index != NONE ? object_get(weapon_index)->definition_index : NONE;
		short other;

		if (definition_index == NONE)
			continue;
		held++;
		if (mpbots_weapon_value(definition_index) >= 0 && mpbots_weapon_power(definition_index))
			power = TRUE;
		if (tick->now == bot->spawn_tick)
			continue;
		for (other = 0; other < MAXIMUM_WEAPONS_PER_UNIT; other++)
		{
			if (bot->held_definitions[other] == definition_index)
				break;
		}
		if (other >= MAXIMUM_WEAPONS_PER_UNIT && mpbots_weapon_value(definition_index) >= 0)
		{
			mpbots_globals.play.weapon_pickups++;
			if (mpbots_weapon_power(definition_index))
				mpbots_globals.play.power_pickups++;
		}
	}
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long weapon_index = tick->unit->unit.weapon_object_indices[slot];

		bot->held_definitions[slot] = weapon_index != NONE ? object_get(weapon_index)->definition_index : NONE;
	}
	if (power)
		mpbots_globals.play.power_ticks++;
	if (held >= 2)
		mpbots_globals.play.two_weapon_ticks++;
}

static void mpbots_bot_update(struct mpbots_bot *bot, long bot_index, struct player_action *action)
{
	struct mpbots_tick tick;
	unsigned long long started = mpbots_profile.enabled > 0 ? mpbots_time_us() : 0;
	long vehicle_index;

	csmemset(&tick, 0, sizeof(tick));
	tick.player = player_get(bot->player_index);
	tick.now = game_time_get();
	tick.throttle_scale = 1.0f;
	tick.action = action;
	csmemset(action, 0, sizeof(*action));
	action->desired_weapon_index = NONE;
	action->desired_grenade_index = NONE;
	action->desired_zoom_level = NONE;
	action->desired_facing.yaw = bot->yaw;
	action->desired_facing.pitch = bot->pitch;

	if (tick.player->unit_index == NONE)
	{
		/* (dead: it forgets its path and its search; the game
		respawns it) */
		mpbots_search_take(bot, FALSE);
		bot->unit_index = NONE;
		bot->path.valid = FALSE;
		bot->goal_kind = _mpbots_goal_none;
		bot->previous_control_flags = 0;
		/* port: (and its hop) */
		bot->hop_index = NONE;
		bot->hop_via = NONE;
		bot->crouch_until_tick = 0;
		return;
	}
	tick.unit = unit_get(tick.player->unit_index);
	tick.object = object_get(tick.player->unit_index);
	if (bot->unit_index != tick.player->unit_index)
	{
		/* (spawned: it looks the way its unit faces) */
		bot->unit_index = tick.player->unit_index;
		bot->yaw = (real)atan2(tick.object->object.forward.j, tick.object->object.forward.i);
		bot->pitch = 0.0f;
		bot->stuck_position = tick.object->object.position;
		bot->stuck_tick = tick.now;
		bot->stuck_count = 0;
		bot->goal_kind = _mpbots_goal_none;
		bot->climb_until_tick = 0;
		bot->path_short = FALSE;
		bot->via_teleporter = FALSE;
		bot->escape_until_tick = 0;
		bot->last_position = tick.object->object.position;
		bot->spawn_tick = tick.now;
		/* port: (the biped's jump, for the hops: ai_nav.c) */
		if (biped_try_and_get(tick.player->unit_index))
			ai_nav_set_biped(tick.object->definition_index);
		bot->hop_index = NONE;
		bot->hop_via = NONE;
		bot->slow_ticks = 0;
	}
	/* port: (in a vehicle all the same - it gets into none itself - it is
	where its unit is, and builds no controls but its look) */
	vehicle_index = mpbots_unit_vehicle(tick.player->unit_index);
	tick.position = tick.object->object.position;
	/* (through a teleporter: a new path from where it came out; port: which
	one and how it came to it, debug.txt's census) */
	if (mpbots_distance3d(&tick.position, &bot->last_position) > 3.0f && tick.object->object.parent_object_index == NONE)
		mpbots_teleporter_landed(bot, &bot->last_position, &tick.position, tick.now);
	if (mpbots_distance3d(&tick.position, &bot->last_position) > 3.0f && bot->goal_kind != _mpbots_goal_none &&
		tick.object->object.parent_object_index == NONE)
	{
		bot->via_teleporter = FALSE;
		bot->path.valid = FALSE;
		bot->path_tick = tick.now - TICKS_PER_SECOND;
		bot->stuck_position = tick.position;
	}
	bot->last_position = tick.position;

	tick.weapon_index = mpbots_current_weapon(tick.unit);
	/* (the flag or the ball taken: debug.txt's count) */
	{
		short held = 0;

		/* (the ball is a weapon_is_flag too) */
		if (tick.weapon_index != NONE &&
			(weapon_is_flag(tick.weapon_index) || mpbots_weapon_value(weapon_get(tick.weapon_index)->definition_index) < 0))
		{
			held = game_engine_get_variant()->game_engine_index == game_engine_ctf ? 1 : 2;
		}
		if (held && held != bot->held_objective)
		{
			if (held == 1)
				mpbots_globals.flag_grabs++;
			else
				mpbots_globals.ball_grabs++;
		}
		bot->held_objective = held;
	}
	/* (CTF: at the other team's stand, once a visit; debug.txt's count) */
	if (game_engine_get_variant()->game_engine_index == game_engine_ctf && (tick.now % 10) == (bot_index % 10))
	{
		real_point3d stand;
		boolean at = mpbots_ctf_stand(tick.player->team_index ? 0 : 1, &stand) &&
			mpbots_distance3d(&stand, &tick.position) < 1.5f;

		if (at && !bot->at_enemy_stand)
			mpbots_globals.stand_visits++;
		bot->at_enemy_stand = at;
	}
	mpbots_profile_part(_mpbots_part_rest, &started);
	/* port: (on foot alone) */
	if (vehicle_index == NONE)
	{
		/* the goal, and the path to it */
		mpbots_choose_goal(bot, bot->player_index, &tick.position);
		mpbots_profile_part(_mpbots_part_goal, &started);
		mpbots_search_take(bot, TRUE);
		mpbots_profile_part(_mpbots_part_take, &started);
		mpbots_bot_walk(bot, &tick);
		mpbots_bot_yield(bot, bot_index, &tick);
		mpbots_profile_part(_mpbots_part_walk, &started);
		mpbots_bot_weapons(bot, &tick);
		mpbots_bot_unstick(bot, &tick);
	}
	mpbots_profile_part(_mpbots_part_walk, &started);

	if (tick.moving)
	{
		real relative = mpbots_angle_difference(tick.move_direction, bot->yaw);

		action->throttle.i = (real)cos(relative) * tick.throttle_scale;
		action->throttle.j = (real)sin(relative) * tick.throttle_scale;
	}
	bot->pitch = PIN(bot->pitch, -1.4f, 1.4f);
	bot->yaw = mpbots_angle_difference(bot->yaw, 0.0f);
	action->desired_facing.yaw = bot->yaw;
	action->desired_facing.pitch = bot->pitch;

	/* port: a hop's jump, and the feet tucked in the air (a crouch jump: a
	hop's, or over a low wall); a teleporter or ladder hop come to its end,
	told (ai_nav.c) */
	if (bot->hop_press_jump)
	{
		tick.flags |= FLAG(_unit_control_jump_bit);
		bot->hop_press_jump = FALSE;
	}
	if (tick.now >= bot->crouch_from_tick && tick.now < bot->crouch_until_tick && vehicle_index == NONE)
		tick.flags |= FLAG(_unit_control_crouch_modifier_bit);
	/* (a teleporter's: told as the bot comes out of it, or its time up:
	mpbots_teleporter_landed, mpbots_follow_path; a search answered meanwhile
	ends the via for a moment, no failure) */
	if (bot->hop_via != NONE && !bot->via_teleporter && ai_nav_hop_get(bot->hop_via) &&
		ai_nav_hop_get(bot->hop_via)->kind == _ai_nav_hop_teleporter && tick.now - bot->via_tick > TICKS_PER_SECOND * 6)
	{
		ai_nav_hop_result(bot->hop_via, FALSE, tick.now);
		bot->hop_via = NONE;
	}
	if (bot->hop_via != NONE && !bot->via_teleporter && ai_nav_hop_get(bot->hop_via) &&
		ai_nav_hop_get(bot->hop_via)->kind != _ai_nav_hop_teleporter)
	{
		struct ai_nav_hop const *hop = ai_nav_hop_get(bot->hop_via);
		real_point3d ground;
		/* (the ground under it by a ray: the biped's support surface is the
		entrance's yet the tick it comes out of a teleporter) */
		long surface_index = vehicle_index == NONE ? mpbots_surface_below(&tick.position, &ground) : NONE;

		if (hop)
		{
			ai_nav_hop_result(bot->hop_via, mpbots_distance3d(&tick.position, &hop->exit) < 2.5f ||
				(ai_nav_region(surface_index) != NONE &&
					ai_nav_region(surface_index) == ai_nav_region(hop->exit_surface_index)), tick.now);
			if (getenv("HALO_MPBOT_TRACE"))
				platform_log("mpbots: trace bot %ld through hop %ld (kind %d) at (%.1f %.1f %.1f) region %ld, its exit's %ld",
					bot_index + 1, bot->hop_via, (int)hop->kind, tick.position.x, tick.position.y, tick.position.z,
					ai_nav_region(surface_index), ai_nav_region(hop->exit_surface_index));
		}
		bot->hop_via = NONE;
	}
	/* a press is one tick held and the next released (the jump, the reload,
	the action button), as a player's buttons are; the swap button may be
	held */
	{
		unsigned long pressed = FLAG(_unit_control_jump_bit) | FLAG(_unit_control_weapon_reload_bit) |
			FLAG(_unit_control_action_bit);

		tick.flags &= ~(bot->previous_control_flags & pressed);
		bot->previous_control_flags = tick.flags;
	}
	action->control_flags = tick.flags;
	mpbots_play_count(bot, &tick);
	mpbots_bot_trace(bot, bot_index, &tick);
	mpbots_profile_part(_mpbots_part_rest, &started);
}

static void mpbots_report(void)
{
	long now = game_time_get();
	long count = 0, index;
	char line[600];
	int length = 0;

	if (mpbots_globals.last_report_tick != NONE && now - mpbots_globals.last_report_tick < TICKS_PER_SECOND * 60)
		return;
	mpbots_globals.last_report_tick = now;
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		struct mpbots_bot *bot = &mpbots_globals.bots[index];
		struct player_datum *player = bot->player_index != NONE ? player_try_and_get(bot->player_index) : NULL;

		if (!player)
			continue;
		count++;
		if (length < (int)sizeof(line) - 40)
			length += snprintf(line + length, sizeof(line) - (size_t)length, " %ld:%d/%d", index + 1,
				(int)player->statistics.kills[0], (int)player->statistics.deaths);
	}
	line[length] = 0;
	if (!count || !mpbots_globals.ticks)
		return;
	platform_log("mpbots: tick %ld, %ld bots: %.0f us/tick (%.1f a bot), searches %ld (%ld failed, %ld short, %ld full, %ld unavoided, %ld unsmoothed, tick %.0f us, "
		"helper %.0f us), flag taken %ld (enemy stand reached %ld), ball taken %ld, kills/deaths%s", now, count,
		(double)mpbots_globals.tick_us / (double)mpbots_globals.ticks,
		mpbots_globals.bot_ticks ? (double)mpbots_globals.tick_us / (double)mpbots_globals.bot_ticks : 0.0,
		mpbots_globals.searches, mpbots_globals.search_failures, mpbots_globals.search_partials, mpbots_globals.search_overflows,
		mpbots_globals.search_unavoided, mpbots_globals.search_unsmoothed,
		(double)mpbots_globals.search_us / (double)mpbots_globals.ticks,
		(double)mpbots_helper.helper_us / (double)mpbots_globals.ticks, mpbots_globals.flag_grabs,
		mpbots_globals.stand_visits, mpbots_globals.ball_grabs, line);
	platform_log("mpbots: moves at tick %ld: stuck %ld (a low wall %ld, a tall one %ld, nothing %ld), goals given up %ld; "
		"ladders %ld, gone to %ld, climbed %ld; teleporters %ld (through as the last way %ld, by chance %ld)",
		now, mpbots_globals.stuck_events, mpbots_globals.stuck_low, mpbots_globals.stuck_tall, mpbots_globals.stuck_clear,
		mpbots_globals.stuck_giveups, mpbots_globals.ladder_count,
		mpbots_globals.ladder_tries, mpbots_globals.ladder_climbs, mpbots_globals.teleporter_count - mpbots_globals.ladder_count,
		mpbots_globals.shortcut_through[_mpbots_through_last_way],
		mpbots_globals.shortcut_through[_mpbots_through_by_chance]);
	/* port: (each teleporter's bots sent, by how they came to it: the map's
	teleporters' census; a line more for every ten or so - Chiron TL34's
	thirty) */
	if (mpbots_globals.teleporter_count > mpbots_globals.ladder_count)
	{
		length = 0;
		for (index = 0; index < mpbots_globals.teleporter_count; index++)
		{
			if (!mpbots_globals.teleporters[index].ladder)
			{
				length += snprintf(line + length, sizeof(line) - (size_t)length,
					"%s %ld sent %ld (last way %ld, chance %ld)", length ? ";" : "", index + 1,
					mpbots_teleporter_sent(index),
					mpbots_globals.teleporters[index].through[_mpbots_through_last_way],
					mpbots_globals.teleporters[index].through[_mpbots_through_by_chance]);
			}
			if (length > 0 && (length > (int)sizeof(line) - 100 || index + 1 >= mpbots_globals.teleporter_count))
			{
				line[MIN(length, (int)sizeof(line) - 1)] = 0;
				platform_log("mpbots: teleporters at tick %ld:%s", now, line);
				length = 0;
			}
		}
	}
	platform_log("mpbots: play at tick %ld: stuck walking with no path %ld; jumps "
		"moving %ld; weapons picked up %ld (power %ld); power weapon held %.1f%%, two weapons %.1f%% of the time; "
		"goals with no way %ld, low walls jumped %ld, jump shortcuts %ld",
		now, mpbots_globals.play.stuck_pathless,
		mpbots_globals.play.jumps_moving, mpbots_globals.play.weapon_pickups, mpbots_globals.play.power_pickups,
		mpbots_globals.play.alive_ticks ? 100.0 * mpbots_globals.play.power_ticks / mpbots_globals.play.alive_ticks : 0.0,
		mpbots_globals.play.alive_ticks ? 100.0 * mpbots_globals.play.two_weapon_ticks / mpbots_globals.play.alive_ticks : 0.0,
		mpbots_globals.play.goals_unreachable, mpbots_globals.play.walk_jumps,
		mpbots_globals.play.jump_shortcuts);
	ai_nav_report(now);
	if (mpbots_profile.enabled > 0)
	{
		double ticks = (double)mpbots_globals.ticks;

		platform_log("mpbots: tick %ld split (us/tick): goal %.1f take %.1f walk %.1f rest %.1f scan %.1f | "
			"rays a tick: down %.2f (%.1f us)", now,
			mpbots_profile.part_us[_mpbots_part_goal] / ticks, mpbots_profile.part_us[_mpbots_part_take] / ticks,
			mpbots_profile.part_us[_mpbots_part_walk] / ticks, mpbots_profile.part_us[_mpbots_part_rest] / ticks,
			mpbots_profile.part_us[_mpbots_part_scan] / ticks, mpbots_profile.below_rays / ticks,
			mpbots_profile.below_us / ticks);
	}
}

/* where bots play: a local (split screen) game's, and a network game's
host's (mpbots_lobby.c): the host alone runs them; its clients see players
driven by the input and the units the host sends, as any other machine's */
static boolean mpbots_play_here(void)
{
	return network_game_is_splitscreen_local() || global_network_game_server_get() != NULL;
}

void mpbots_update_actions(struct player_action *actions)
{
	struct data_iterator iterator;
	struct player_datum *player;
	unsigned long long started;
	long count = 0;

	if (!game_engine_running() || !mpbots_play_here())
		return;
	started = mpbots_time_us();
	mpbots_profile_enabled();
	mpbots_globals.flags_found = FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long bot_index;
		long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct mpbots_bot *bot;

		if (player->local_player_index != NONE || !mpbots_machine_is_bot(player->network_player_data.machine_index))
			continue;
		/* (the helper thread and the roaming places once a game has bots) */
		if (!mpbots_helper.started)
			mpbots_helper_start();
		if (!mpbots_globals.map_ready)
			mpbots_prepare_map();
		if (!count)
		{
			unsigned long long scan_started = mpbots_profile.enabled > 0 ? mpbots_time_us() : 0;

			mpbots_ground_memo_begin();
			/* port: the map's navigation (ai_nav.c: the walkable copy, the
			regions and the jumps, a bounded step a tick, the ramps opened to
			the searches) */
			{
				unsigned long long nav_started = mpbots_profile.enabled > 0 ? mpbots_time_us() : 0;
				short nav_phase = ai_nav_phase();

				ai_nav_map_update(NONE);
				if (nav_started)
				{
					unsigned long long spent = mpbots_time_us() - nav_started;

					if (nav_phase < 5)
					{
						mpbots_profile.nav_steps++;
						mpbots_profile.nav_steps_over_100 += spent > 100;
						mpbots_profile.nav_steps_over_200 += spent > 200;
						if (ai_nav_phase() >= 5)
							platform_log("mpbots: nav's steps: %ld ticks, %ld over 100 us, %ld over 200 us, the longest %llu us",
								mpbots_profile.nav_steps, mpbots_profile.nav_steps_over_100, mpbots_profile.nav_steps_over_200,
								MAX(spent, mpbots_profile.nav_us_most));
					}
					if (spent > mpbots_profile.nav_us_most)
					{
						mpbots_profile.nav_us_most = spent;
						platform_log("mpbots: nav's step at tick %ld (phase %d) took %llu us, the most so far", game_time_get(),
							(int)nav_phase, spent);
					}
				}
			}
			mpbots_profile_part(_mpbots_part_scan, &scan_started);
		}
		bot_index = mpbots_bot_of_machine(player->network_player_data.machine_index);
		bot = &mpbots_globals.bots[bot_index];
		if (bot->player_index != iterator.datum_index)
			mpbots_bot_reset(bot, iterator.datum_index, bot_index);
		if (absolute_index >= 0 && absolute_index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		{
			mpbots_bot_update(bot, bot_index, &actions[absolute_index]);
		}
		count++;
	}
	mpbots_ground_memo.active = FALSE;
	if (count)
	{
		mpbots_globals.tick_us += mpbots_time_us() - started;
		mpbots_globals.ticks++;
		mpbots_globals.bot_ticks += count;
		mpbots_report();
	}
}

#endif
