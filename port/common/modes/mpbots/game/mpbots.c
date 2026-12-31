/*
MPBOTS.C

Computer players (bots) for multiplayer games: a local (split screen)
game's lobby takes as many as the settings ask for (mpbots.count, 0 by
default; mpbots_lobby.c adds and removes them, each the one player of a
virtual machine of the game's server), and each plays as a player does -
spawns, respawns, scores, is in the scores and the game's rules (Slayer,
CTF, King of the Hill, Oddball, Race) - with its
controls from here instead of a controller: the game tick takes every bot's
action from mpbots_update_actions (players_update_before_game), where a
player's comes from its pad. A bot has no view: nothing is drawn for it.

What a bot does each tick, in a player's terms:

- It looks for enemies (every few ticks, bots in turn): the nearest player
  of the other team (anyone in a game without teams) within its sight's
  reach and field of view whom a line of sight reaches (the AI's own sight
  test: the level, vehicles, scenery and machines block it), nearer for one
  in active camouflage; and it notices who shot it.
- It reacts after a moment (its skill's reaction time), then turns towards
  the target at a limited speed, with an aim error that settles while it
  keeps the target in sight (and leads a moving target by its weapon's
  projectile speed), and fires in bursts while its aim is on the target
  (released between bursts, so semi-automatic weapons fire too); it throws
  a grenade now and then at middle range and strikes with its weapon close
  up. It strafes while fighting, jumps now and then, and keeps its distance.
- Otherwise it goes where the game's nav points show its team (and only
  that player): the flag to take or the base to bring it to, the hill, the
  ball or its carrier, the race's next point (game_engine_port_player_goals);
  in Slayer, where an enemy was last seen, else about the map (the player
  starting locations, the weapon and item spawns), now and then picking up
  a weapon it walks onto (the action button, as a player holds X).
- Powerups (port): hurt - its body below its skill's mark, lower in a fight
  (where an easy bot never leaves it) - it goes for a health pack lying on
  the map (45 units at most, 15 in a fight, backing to it as it fights),
  before the game's goals but for the flag or the ball it carries; an
  overshield or camouflage near (12 units in a game with an objective) the
  same. A pack is an object only while it has spawned, so a bot never goes
  for one the game has yet to bring back; one another bot nearer goes for
  is that bot's; one it finds no way to, or stood at and did not get, it
  leaves be a while (a few remembered at once). The map's powerups are
  found once a second for every bot.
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
  as they go and on with jumps; an item on a ledge is left be. Bots in each
  other's way give way by their order.
- Vehicles (port: the bots' own; mpbots.vehicles false leaves them on
  foot):
  a bot whose goal is a long way off (35 units: Blood Gulch, Sidewinder)
  goes for an empty Warthog, Ghost or Scorpion on its way there, as driver,
  or for a Warthog's gunner's (else passenger's) seat when a teammate, bot
  or player, drives it (the seats as the campaign's AI weighs them,
  action_vehicle.c); a bot driver waits while a teammate it saw coming gets
  in. Port: a vehicle is worth what its kind is, as players weigh them - a
  Scorpion a walk of 50 units, back to it too when it is near (Blood Gulch's
  stand behind the bases, which bots leaving for the other flag never went
  back for), a Ghost 40, a Warthog 30 and only on the way - and a bot fresh
  from its base goes back for its base's vehicles; a bot much nearer to a
  seat a teammate bot set off for takes it over.
  It gets in where and when a player could (still at the seat's
  entrance: players.c's player_examine_nearby_vehicle), into the seat it
  chose, as the campaign's AI does (unit_enter_seat); a vehicle on its side
  it rights first, with the action button. A driver drives the same path
  searches over the walkable surfaces, as wide as the vehicle's own
  pathfinding radius (actor_moving.c's), steering as a player does, by
  where it looks: on to the game's objective while it fights, a driver that
  is also the gunner (Ghost, Scorpion) fighting from it otherwise, a
  Warthog's driver going round the enemy for its gunner (or at a lone enemy,
  to run it down); gunners and passengers shoot. One bot to a seat (a seat a
  bot goes for is its own), so no two go for the same one. Stuck, a driver
  backs off and turns, then goes on; scenery or a machine it drives into is
  learnt to be in the way (Sidewinder's blast door), and the level it drives
  into closed to the vehicles' searches alone (the banks a biped walks up;
  port: what is before it looked for past its front and low at its treads,
  and closed as far about as it is wide: a Scorpion's 2.2 units).
  A bot gets out when its vehicle lies on its side, sticks fast, has no
  driver, or near its goal when that wants it on foot (a flag, a hill, the
  ball), and leaves a vehicle that failed it alone a while. debug.txt has
  the game's vehicles (port), each entry and exit, and every ten seconds'
  census of them (bots riding, driving, gunning, the distance driven,
  getting in and out and why, kills riding; port: the entries by kind, the
  first's tick, the seconds riding, the seats taken over and the vehicles
  given up on the way).
  Turrets (port): a vehicle that does not move - the vehicle type turret,
  or one with a gunner's seat and no driver's (Custom Edition maps' gun
  towers and Shades; no stock map has one) - is manned by a bot on foot
  within 12 units of it with an enemy seen in the last five seconds no
  further than 60 from it, the turret's seat gone for as any other; it
  fights from it (a gun whose trigger charges held until charged) and gets
  off when no enemy has been before it six seconds, when the gun does not
  turn to the one it fights (out of its arc) for two, or when it is being
  killed on it, and leaves that turret be a while.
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
- Teleporters as shortcuts (port; mpbots_shortcut_weigh): a bot on foot whose
  goal the walkable surfaces do reach walked there before, through no
  teleporter however much shorter (Blood Gulch's, from beside each base's
  flag out to the middle of the canyon; Battle Creek's between the bases).
  Now, as a search to its goal answers, it weighs the map's teleporters
  (each source flag with the first target of its channel, the one the game
  sends a player to): the walk to an entrance and on from its exit against
  the walk the search found; the best, 80% of the walk at most and 15 units
  shorter, is weighed again with the walk from its exit measured by a search
  of its own, and taken: the bot goes onto the entrance and on from where
  it comes out. Never driving, never a defender, nor a bot on a side lane;
  to the objective, a roaming place or an enemy last seen alone (items,
  powerups and vehicles come first - a bot fresh from its base with a
  vehicle near weighs none for its first ten seconds - a fight stops its
  clock); two bots to a teleporter at most at once. One that fails a bot (not sent from its
  entrance, or not come to in time) is left be thirty seconds, for the map
  after three failures and none sent.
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
  (an item, the game's goals, an enemy's place, a roaming place - none
  chosen again while it has no way), where a bot once walked as near as its
  search came and on into the wall between. Within a region a jump or a
  drop is taken as a shortcut when it is much shorter than the walk. A bot
  barely moving at a low wall jumps it at once; stuck a second, it jumps a
  low wall, walks round a tall one to the open side, then backs off aslant
  the other way, and gives its goal up a while the third time. In a fight
  its strafe blocked turns the other way (it was stuck before, its path and
  goal dropped). debug.txt's play line has the goals with no way, the
  strafes blocked, the walls jumped and the shortcuts; the nav line the
  routes asked and the hops taken and failed.
- Item spawns and weapons (port: mpbots_spawn_goal). The bots know the map's
  item spawns in the gametype (its netgame equipment: what each gives, from
  its item collection) and when each next gives an item (the game puts one
  there at every multiple of its period, taken or not: known to the tick),
  and go for them as players do: a power weapon (the rocket launcher, the
  sniper rifle, the shotgun), an overshield or camouflage from across the
  map in Slayer, a better weapon near; in Slayer a power weapon or powerup
  due within a few seconds of the walk there is gone to and waited for. In
  a game with an objective the attackers go for it alone (with the spawns,
  the bots that stopped at the weapons by their base took Blood Gulch's
  flag half as often), the others for a power weapon or powerup they lack
  near (10 units, a defender 6). One bot of a team a spawn
  (two in a free-for-all), the nearer; the other team's contest it. A spawn
  given up three times and never taken is left be two minutes. With both
  hands full a bot changes to the weapon it keeps the less before the swap
  drops it, and in a fight changes to the one of its two whose range suits
  the distance (a shotgun close, a sniper rifle far, rockets not close up).
  debug.txt's items line has the spawns gone for and taken by kind.
- Grenades and jumps in a fight (port: mpbots_grenade_update). A grenade is
  thrown by the fight's situation, weighed every half second, a few seconds
  apart by skill: at an enemy just gone behind cover or round a corner
  (where it was last seen), at a group, at one in a vehicle or carrying the
  flag or the ball, a plasma grenade stuck on one close up, and now and then
  at middle range. Never where a teammate would be caught, nor close enough
  to catch the bot itself; the bot turns to it first, its aim raised for the
  throw's arc (the unit's grenade velocity, the projectile's gravity), the
  enemy's motion led by its skill's lead, its aim error making it less true.
  Every skill jumps in a fight now (easy a little), more just hurt (a
  dodge). debug.txt's items line has the grenades by why.
- Fighting as a player (port): it strafes from side to side mostly (the
  other way four times in five), the sooner the more skilled, now and then
  a moment still or (heroic and up) crouched; its shields down and the
  enemy's not, it backs off a few seconds to recharge, crouched behind a low
  wall between them when there is one; the enemy's shields down, it pushes
  in. debug.txt's play line has the times it backed off, the seconds behind
  cover and pushing.
- Roles, routes and vantage points (port: mpbots_roles.c, mpbots_routes.c
  and mpbots_vantage.c, steering the bot through mpbots_tactics.h's hooks
  here: its goal, its searches' goal, its look and its fight). Each team's
  bots have roles by gametype and team size: in CTF with four or more every
  third a defender, about its own flag stand (its posts in turn: the stand,
  a spot near it that sees it, the way out), and a sniper; in King of the
  Hill likewise a defender over the hill from a vantage point; a sniper in
  Oddball and Slayer (roamers there); the rest attackers. Bot routes
  (mpbots.routes): Direct, the default, is the bots as before - everyone the
  shortest way, down the middle; Lanes spreads each team's attackers over
  the direct route and the map's two side lanes in turn, Mixed every third
  of them on a side lane: such a bot on foot to a goal a long way off
  searches its way to its lane's next waypoint first, and gives the lane up
  when it finds no way there. Vantage points: a sniper, a bot holding a
  precision weapon (mpbots_weapon_precision, from the weapon's tag: a sniper
  rifle; a pistol, a lighter liking, one near; a rocket launcher), and
  King's defenders hold one a while (a third of a team at once, half with
  sniper rifles), looking from one place it sees to another, and leave it
  when an enemy comes near, when out of ammunition, hurt, when the weapon is
  dropped or swapped, when the flag or the ball comes first, or after a
  while. The lanes and the vantage points are found as each game's bots
  first tick, a bounded step a tick (the map's walkable surfaces as a graph,
  the AI's sight test), and logged.

Skill (mpbots.skill): easy, normal, heroic, legendary - Normal's own numbers
scaled by the level's difficulty table as Halo CE's campaign scales its
actors (mpbots_skill_normal's note): how soon it reacts, how large its aim
error is and how fast that settles, how fast it turns, how tight its shots
must be before it fires, its bursts and pauses, grenades and blows, and its
damage to players and how much players' damage hurts it. On a Halo 2 level
the reactions, the aim and how long a target stays in mind are that level's
own (halo2/h2_bots.c's h2_bots_skill), and no skill deals a player more than
the game's damage or takes less.

Squads (port, team games: mpbots_squads.c): two attackers or roamers to a
squad, on one lane; in CTF an attacker ahead of its partner holds for it
before the enemy base, so the two go in together; in Slayer the second
follows its leader; the enemies a bot sees are called out to its team,
drawing their fire (and Slayer's roamers near); and only the flag carrier's
partner and the two bots nearest it escort it.

The simulation: a bot decides from the game state at the tick and its own
random numbers (seeded per bot and game), so the bots do the same in two
runs of the same input (HALO_TICK_HASH's fixed ticks). Nothing of a bot is in
the game state: multiplayer games are never saved. Bots are in local games
alone, which no other machine sees: no message of the network protocol
changes.

Bots are never players of the statistics: a game with bots in it, or one
they were in since its map loaded, is recorded for Delta Stats with each
bot's line marked "bot", which the site counts for no player, leaderboard or
record, and a game of bots alone is not sent (game_events.c, event_log.c:
game issue #4423); no game list report is sent of it (game_engine.c).

The path searches - the part a bot's tick spends most of its time in - run
on a helper thread of their own (on the cores the system gives it), on the
level's static data only: a search
asked at one tick is taken at a later tick, and the tick never waits for
one (with HALO_FIXED_TICK, for a hash run, they run in the tick instead, so
the bots stay the same from run to run). debug.txt has each minute of play's
bot line: their ticks' time (us/tick), the searches and how many failed;
port: and its moves line: the times a bot stood stuck and what was before
it, the powerups gone for and taken, the bodies restored, the ladders and
their climbs, the teleporters' shortcuts weighed, taken, gone through, failed
and dropped (and the bots sent as the last way or by chance), with its
teleporters line (each teleporter's bots sent and failures); and its tactics
line (mpbots_roles.c): the lanes taken and given up, the vantage points held
and left, the defenders' posts. The map's teleporters are logged once.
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
#include "units/vehicles.h"
#include "units/vehicle_definitions.h"
#include "units/unit_definitions.h"
#include "game/game_globals.h"
#include "physics/physics.h"
#include "items/items.h"
#include "items/item_definitions.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "items/equipment.h"
#include "items/equipment_definitions.h"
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
#include "mpbots_tactics.h"
#include "shadowrun_mode.h"
#include "shadowrun_buy_menu.h"
#include "ai_nav.h"
#ifdef HALO_SERVER
#include "../../../../linux/host/server_matchmaking.h"
#endif

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>

/* (the platform layer's, platform.h: a monotonic clock in microseconds) */
unsigned long long platform_microseconds(void);

#ifdef HALO_HALO2
#include "../../../../linux/game/halo2/h3_ai.h"
#include "../../../../linux/game/halo2/h2_bots.h"
/* (Oddball on a Halo 2 level: how near a fighting bot a loose ball is walked
onto) */
#define MPBOTS_FIGHT_BALL_REACH 4.0f
/* (... and how near it the bot is about to touch it) */
#define MPBOTS_BALL_TAKE_REACH 1.0f
/* (CTF on a Halo 2 level: how far from its nav point the enemy flag lies,
across and below, for the flag to be the goal) */
#define MPBOTS_FLAG_UNDER_NAV_ACROSS 1.5f
#define MPBOTS_FLAG_UNDER_NAV_HEIGHT 2.5f
/* (... where its own dropped flag stays until it resets: how near it a bot
goes to guard it) */
#define MPBOTS_FLAG_GUARD_REACH 15.0f
boolean halo3_mode_active(void);
boolean ai_nav_guide(long start_surface_index, long goal_surface_index, real reach, long now, real_point3d *way_point,
	long *way_surface_index, long *way_hop_index);
real ai_nav_guide_walk(long start_surface_index, long goal_surface_index, long now);
boolean h3_campaign_bot_switch(long index, float *place, long *door);
boolean ai_nav_door_opens_way(long door, long start_surface_index, long goal_surface_index, long now);
/* (Halo 3 mode, a level with added floors: once a search to a goal comes back short of it, the next ones
to that goal go to a way-point this far along the way there, or to a jump on the way, ai_nav_guide; the
searches made so, those reached, and those to a jump) */
#define MPBOTS_GUIDE_REACH 10.0f
static long mpbots_guided_searches, mpbots_guided_reached, mpbots_guided_hops, mpbots_guided_switches;
#else
/* (a build without Halo 2 mode: never a Halo 3 level) */
#define halo3_mode_active() FALSE
#endif

/* the platform layer's */
const char *config_string(char const *name);
long config_integer(char const *name);
int config_boolean(char const *name);
/* (path.c's, declared in path.h only for action_flee.c: PATH_EXTERNAL_FLEE_ROUTINES) */
void path_input_set_target_object(struct path_input *input, long target_object_index);
void platform_log(char const *format, ...);
/* bumped as each map is loaded and unloaded (mpbots_initialize_for_new_map,
mpbots_dispose_from_old_map): what the bots found of a map is found again */
static unsigned long mpbots_map_generation;

/* a monotonic clock in microseconds, for the bots' own timings (debug.txt):
the platform layer's */
unsigned long long mpbots_time_us(void)
{
	return platform_microseconds();
}
/* game_engine.c's (port): the nav points a player is shown */
long game_engine_port_player_goals(long player_index, real_point3d *positions, long maximum);
/* units.c's: where a unit stands to get into a seat (the seat's entrance),
the seat, and the entrance's hint */
boolean unit_get_seat_entrance_point(long unit_index, long target_unit_index, short seat_index,
	real_point3d *entry_position, real_point3d *exit_position, real_point3d *seat_transform);

/* ---------- constants */

#define MPBOTS_PI 3.14159265f
#define MPBOTS_DEGREES (MPBOTS_PI / 180.0f)
/* the most places a bot roams to (player starting locations, item spawns) */
#define MPBOTS_MAXIMUM_ROAM_POINTS 96
/* the path searches asked for at once, whose answers wait for their bots
(a search's state is 80 KB: the engine's 1024 nodes, heap and table); port:
one on the original Xbox, whose searches run in the tick, for its memory */
#ifdef HALO_CONSOLE_MPBOTS
#define MPBOTS_SEARCH_SLOTS 1
#else
#define MPBOTS_SEARCH_SLOTS 3
#endif
/* the bots' size as the path searches know it (a biped's radius) */
#define MPBOTS_PATH_RADIUS 0.25f
/* the most teleporters a map's bots use (Chiron TL34 has 30), and ladders
(port: Boarding Action has 12) */
#define MPBOTS_MAXIMUM_TELEPORTERS 64
/* how near a path's step a bot is when it has reached it (across) */
#define MPBOTS_STEP_REACHED 0.35f
/* how far in from a floor's open edge a path's steps are kept (a Halo 3
level's added floors: the biped's radius and a little) */
#define MPBOTS_EDGE_MARGIN 0.35f
/* how far apart the places are that are looked at along a path's leg for such an edge beside it */
#define MPBOTS_EDGE_SPACING 0.4f
/* how near a step a bot comes before it is reached whatever lies on the way to the next one */
#define MPBOTS_STEP_REACHED_NEAR 0.12f
/* a pathfinding surface's flag: walkable (path.c's) */
#define MPBOTS_PATHFINDING_WALKABLE_BIT 6
/* a collision surface's flag: climbable (collision_bsp.c's) */
#define MPBOTS_COLLISION_SURFACE_CLIMBABLE_BIT 2
/* vehicles: a bot goes for one when its goal is further than this, the
vehicle no further than its type's reach (mpbots_vehicle_worths: a Warthog's
30, a Ghost's 40, a Scorpion's 50) */
#define MPBOTS_VEHICLE_GOAL_DISTANCE 35.0f
/* port: the seconds after it spawns that a bot is fresh from its base: a
vehicle there is gone for further out of its way (mpbots_vehicle_consider) */
#define MPBOTS_VEHICLE_FRESH_SECONDS 10
/* port: how much nearer a bot is to a seat another bot goes for before it
takes the seat over (the other let go of it: mpbots_vehicle_consider) */
#define MPBOTS_VEHICLE_TAKE_OVER 15.0f
/* how near a driven path's step a vehicle is when it has reached it */
#define MPBOTS_DRIVE_STEP_REACHED 2.5f
/* how near its goal a bot riding gets out, when the goal wants it on foot */
#define MPBOTS_VEHICLE_GOAL_EXIT 10.0f
/* port: a biped's knees and chest above its feet (a unit is three metres:
the Master Chief stands 0.7), the heights a stuck bot looks for a wall at;
a wall below the chest is one a jump clears */
#define MPBOTS_KNEE_HEIGHT 0.15f
#define MPBOTS_CHEST_HEIGHT 0.4f
/* port: the items a bot remembers it found no way to, at once (one before:
a weapon set aside put back the powerup set aside before it, gone for again
every second - Sidewinder's overshield and camouflage under the bridge) */
#define MPBOTS_UNREACHABLE_ITEMS 8
/* port: turrets: a bot on foot mans one no further than this, the enemy it
saw no further from the turret than this; and the most turrets kept */
#define MPBOTS_TURRET_REACH 12.0f
#define MPBOTS_TURRET_RANGE 60.0f
#define MPBOTS_MAXIMUM_TURRETS 16
/* port: (a Halo 3 level) the places below a turret where a bot going for it
gave it up, kept for every bot this long (the most kept at once), and how
near one a bot below the seat leaves that turret be; and the seconds a bot
may be further than 5 units from the turret it goes for before it gives it up
(Halo 3's k_vehicle_enter_timeout_seconds: actors.cpp, actor_vehicle_update) */
#define MPBOTS_TURRET_FAILURES 8
#define MPBOTS_TURRET_FAILURE_SECONDS 120
#define MPBOTS_TURRET_FAILURE_REACH 8.0f
#define MPBOTS_TURRET_ENTER_SECONDS 10
/* port: teleporters as shortcuts (mpbots_shortcut_weigh): taken when the way
through (the walk to the entrance, and from the exit to the goal) is no more
than this share of the walk, and this many units shorter at least; a bot
weighs them again no sooner than this after (and not for the same goal);
at most this many bots go for one teleporter at once */
#define MPBOTS_SHORTCUT_SHARE 0.8f
#define MPBOTS_SHORTCUT_GAIN 15.0f
#define MPBOTS_SHORTCUT_WEIGH_SECONDS 5
#define MPBOTS_SHORTCUT_BOTS 2
/* port: a teleporter that failed a bot (it stood on the entrance and was
not sent, or did not come to it in time) left be this long; one that
failed three times and never sent a bot, left be for the map */
#define MPBOTS_SHORTCUT_REST_SECONDS 30

enum
{
	_mpbots_skill_easy = 0,
	_mpbots_skill_normal,
	_mpbots_skill_heroic,
	_mpbots_skill_legendary,
	NUMBER_OF_BOTS_SKILLS,
};

/* where a bot is going */
enum
{
	_mpbots_goal_none = 0,
	_mpbots_goal_objective,
	_mpbots_goal_enemy,
	_mpbots_goal_roam,
	/* a better weapon, or a powerup, to pick up */
	_mpbots_goal_item,
	/* a vehicle's seat to get into (or a vehicle on its side to right) */
	_mpbots_goal_vehicle,
};

/* port: what stands before a stuck bot (mpbots_stuck_obstacle) */
enum
{
	_mpbots_obstacle_none = 0,
	_mpbots_obstacle_low,
	_mpbots_obstacle_tall,
};

/* port: the powerups a bot goes for (a goal _mpbots_goal_item's), and those
it took (debug.txt's moves line) */
enum
{
	_mpbots_powerup_none = 0,
	_mpbots_powerup_health,
	_mpbots_powerup_overshield,
	_mpbots_powerup_camouflage,
	NUMBER_OF_BOTS_POWERUPS,
};

/* port: where on its target a bot aims (mpbots_aim_spot) */
enum
{
	_mpbots_aim_middle = 0,
	_mpbots_aim_head,
	_mpbots_aim_feet,
};

/* port: what an item spawn gives (mpbots_spawns) */
enum
{
	_mpbots_spawn_none = 0,
	_mpbots_spawn_weapon,
	_mpbots_spawn_power,
	_mpbots_spawn_overshield,
	_mpbots_spawn_camouflage,
	_mpbots_spawn_health,
	_mpbots_spawn_grenades,
	NUMBER_OF_BOTS_SPAWNS,
};

/* a vehicle's seat, as a bot takes it */
enum
{
	_mpbots_seat_driver = 0,
	_mpbots_seat_gunner,
	_mpbots_seat_passenger,
	NUMBER_OF_BOTS_SEATS,
};

/* why a bot got out of a vehicle (debug.txt's census) */
enum
{
	_mpbots_exit_none = 0,
	_mpbots_exit_flipped,
	_mpbots_exit_stuck,
	_mpbots_exit_goal,
	_mpbots_exit_driverless,
	/* thrown out, or the vehicle gone */
	_mpbots_exit_other,
	/* port: a turret's: no enemy before it a while, or none its gun turns
	to; and its gunner hurt (being killed on it) */
	_mpbots_exit_no_enemy,
	_mpbots_exit_hurt,
	NUMBER_OF_BOTS_EXITS,
};

/* the vehicle types (vehicles.c's vehicle_type) a bot drives: on the ground */
enum
{
	_mpbots_vehicle_type_human_tank = 0,
	_mpbots_vehicle_type_human_jeep = 1,
	_mpbots_vehicle_type_alien_scout = 4,
	/* port: a gun on a mount, which does not move */
	_mpbots_vehicle_type_turret = 6,
};

/* a path search's state (the helper thread's hand-off) */
enum
{
	_mpbots_search_idle = 0,
	_mpbots_search_waiting,
	_mpbots_search_running,
	_mpbots_search_done,
};

/* port: what a path search is for: the bot's path, the walk from a
teleporter's exit to the bot's goal (measured, not walked: mpbots_shortcut_
weigh), or the bot's path to the teleporter's entrance it takes */
enum
{
	_mpbots_search_for_path = 0,
	_mpbots_search_for_exit,
	_mpbots_search_for_entrance,
	/* port: the bot's path to a hop's entrance (ai_nav.c: a jump, a drop,
	a teleporter or a ladder on the way to a region its search does not
	walk to) */
	_mpbots_search_for_hop,
};

/* port: a bot's teleporter shortcut (mpbots_shortcut_weigh): none, the walk
from its exit being measured, or on the way to its entrance */
enum
{
	_mpbots_shortcut_none = 0,
	_mpbots_shortcut_measuring,
	_mpbots_shortcut_going,
};

/* port: how a bot came to go through a teleporter (debug.txt's census) */
enum
{
	_mpbots_through_shortcut = 0,
	_mpbots_through_last_way,
	_mpbots_through_by_chance,
	NUMBER_OF_BOTS_THROUGH,
};

/* ---------- structures */

struct mpbots_skill_definition
{
	char const *name;
	/* seconds from first seeing an enemy to firing */
	real reaction_seconds;
	/* how far it sees an enemy (world units), and how wide (degrees) */
	real sight_distance;
	real field_of_view_degrees;
	/* the aim error on taking a target (degrees), and the seconds it takes
	to settle to a third */
	real aim_error_degrees;
	real aim_settle_seconds;
	/* the most it turns a tick (degrees) */
	real turn_degrees_per_tick;
	/* fires while the aim is within this many times the target's size */
	real fire_cone;
	/* how much of a moving target's lead it takes (0 none, 1 all) */
	real lead;
	/* the chance a second of throwing a grenade at middle range, and of
	jumping while fighting */
	real grenade_chance;
	real jump_chance;
	/* the ticks of a burst, and of a pause between bursts */
	short burst_ticks;
	short pause_ticks;
	/* port: the body's vitality (0 to 1) below which it goes for a health
	pack, out of a fight and in one (0: never); and how far it goes for an
	overshield or camouflage */
	real heal_below;
	real heal_below_fighting;
	real powerup_reach;
	/* port (Nov 15 2026, Halo CE's difficulty table: mpbots_skill_normal's
	note): the aim's tremble (x), a tap weapon's press interval (x, 1 or
	more), the chance a grenade's situation is taken, the seconds between
	throws, the seconds between blows (a soldier's),
	the chance of the head with a precision weapon and of the feet with a
	splash one, a bot's damage to a player (x) and a player's to a bot (/) */
	real tremble_scale;
	real tap_scale;
	real grenade_situation_chance;
	real grenade_rest_seconds;
	real melee_rest_seconds;
	real head_chance;
	real feet_chance;
	real damage_to_players;
	real vitality;
#ifdef HALO_HALO2
	/* a Halo 2 level's (h2_bots.c's h2_bots_skill; 0 elsewhere): how many
	ticks old the sight of its target it aims by is, and how many ticks out of
	sight make a target a new one, turned to and reacted to again */
	short h2_sight_delay_ticks;
	short h2_memory_ticks;
	/* ... how long it takes to notice a target behind it, on top of its
	reaction, and how many ticks of a target's motion it judges it by */
	real h2_notice_seconds;
	short h2_motion_ticks;
#endif
};

/* port (players found Easy too tough): the skills scale as Halo CE's own difficulty scales its AI. Normal is the bots'
own (as tuned on Oct 17 and 25); Easy, Heroic and Legendary are Normal
scaled by the difficulty table of the level's globals tag (globals\globals'
difficulty block, game_globals.c; the campaign's actors read the same
values: actor_combat.c, actions.c, damage.c), each value as the actors
take it:
- new target delay (actor_combat.c: the time before an actor fires at a
  new target): the reaction time, x
- burst error (the burst's origin off the target): the aim's error on
  taking a target and how far off it still fires, x
- projectile error (each shot's error angle): the aim's tremble, x
- target tracking (+ the fraction of the target's motion a burst follows):
  the turn speed x (1 + it), the aim settling / (1 + it)
- target leading (+ the fraction of the lead taken): the lead, +
- rate of fire: a burst's length x, a tap weapon's presses no faster than
  the weapon and / it below 1
- burst separation: the pause between bursts x
- grenade chance scale and grenade timer scale (actions.c): the grenades'
  chances x, the rest between throws x
- melee delay scale and base (actions.c: scale x the delay + base): the
  rest between blows
- enemy damage, enemy vitality (damage.c: an enemy's damage to the player,
  its body's and shield's size): a bot's damage to a player x, a player's
  damage to a bot / (mpbots_damage_dealt; between bots nothing changes, as
  the multiplayer game's rules are the same for everyone)
What Halo CE does not change with its difficulty - how far and how wide an
actor sees, how it moves, takes cover, jumps, goes for health - is Normal's
at every skill. The stock globals' values (easy/normal/heroic/legendary):
enemy damage 0.3/1/1.4/1.8, enemy vitality 0.6/1/1.2/1.4, rate of fire
0.8/1/1.2/1.5, projectile error 0.75/1/0.8/0.5, burst error 1.25/1/0.8/0.5,
new target delay 1.4/1/0.6/0.3, burst separation 1.2/1/0.8/0.5, target
tracking and leading 0/0/0.2/0.4, melee delay base 1.5/0/0/0 and scale
2/1/0.8/0.5, grenade chance scale 0.2/1/1.5/2, grenade timer scale
1.2/1/0.8/0.5 (a map with no difficulty block takes these).
(port, Oct 25 2026: jumps in a fight at every skill, a few a minute at
easy - none before - and three times as often just hurt, a dodge; the
grenades' chance is now the middle-range throw's alone, the situations'
mpbots_grenade_update's. Aim and reactions as on Oct 17.)
(port: toned down Oct 17 2026, the owner finding them too strong: each
reacts later, its aim further off and slower to settle, leads less, fires
looser, shorter bursts; easy, normal, heroic, legendary were 0.75/0.45/
0.30/0.18 s, 12/7/4/2.2 degrees settling in 1.4/0.9/0.6/0.35 s. Until
Nov 15 easy, heroic and legendary were tables of their own: easy 0.90 s,
14 degrees, sight 20 units; heroic 0.42 s, 6 degrees; legendary 0.28 s,
3.5 degrees, sight 48 units - with every bot's damage the same) */
static char const *const mpbots_skill_names[NUMBER_OF_BOTS_SKILLS] = { "easy", "normal", "heroic", "legendary" };

static struct mpbots_skill_definition const mpbots_skill_normal =
	{ "normal", 0.60f, 30.0f, 110.0f, 9.5f, 1.3f, 11.0f, 2.0f, 0.5f, 0.08f, 0.12f, 7, 12, 0.50f, 0.25f, 25.0f,
	1.0f, 1.0f, 0.55f, 5.0f, 1.0f, 0.35f, 0.5f, 1.0f, 1.0f };

/* Halo CE's difficulty values the bots take (game_globals.h's), and the
stock globals tag's, for a map whose globals has no difficulty block */
enum
{
	_mpbots_difficulty_enemy_damage = 0,
	_mpbots_difficulty_enemy_vitality,
	_mpbots_difficulty_rate_of_fire,
	_mpbots_difficulty_projectile_error,
	_mpbots_difficulty_burst_error,
	_mpbots_difficulty_new_target_delay,
	_mpbots_difficulty_burst_separation,
	_mpbots_difficulty_target_tracking,
	_mpbots_difficulty_target_leading,
	_mpbots_difficulty_melee_delay_base,
	_mpbots_difficulty_melee_delay_scale,
	_mpbots_difficulty_grenade_chance_scale,
	_mpbots_difficulty_grenade_timer_scale,
	NUMBER_OF_BOTS_DIFFICULTY_VALUES
};

static short const mpbots_difficulty_value_types[NUMBER_OF_BOTS_DIFFICULTY_VALUES] =
{
	_game_difficulty_value_enemy_damage, _game_difficulty_value_enemy_vitality, _game_difficulty_value_rate_of_fire,
	_game_difficulty_value_projectile_error, _game_difficulty_value_burst_error, _game_difficulty_value_new_target_delay,
	_game_difficulty_value_burst_separation, _game_difficulty_value_target_tracking, _game_difficulty_value_target_leading,
	_game_difficulty_value_melee_delay_base, _game_difficulty_value_melee_delay_scale,
	_game_difficulty_value_grenade_chance_scale, _game_difficulty_value_grenade_timer_scale,
};

static real const mpbots_difficulty_stock[NUMBER_OF_BOTS_DIFFICULTY_VALUES][NUMBER_OF_BOTS_SKILLS] =
{
	{ 0.3f, 1.0f, 1.4f, 1.8f }, { 0.6f, 1.0f, 1.2f, 1.4f }, { 0.8f, 1.0f, 1.2f, 1.5f }, { 0.75f, 1.0f, 0.8f, 0.5f },
	{ 1.25f, 1.0f, 0.8f, 0.5f }, { 1.4f, 1.0f, 0.6f, 0.3f }, { 1.2f, 1.0f, 0.8f, 0.5f }, { 0.0f, 0.0f, 0.2f, 0.4f },
	{ 0.0f, 0.0f, 0.2f, 0.4f }, { 1.5f, 0.0f, 0.0f, 0.0f }, { 2.0f, 1.0f, 0.8f, 0.5f }, { 0.2f, 1.0f, 1.5f, 2.0f },
	{ 1.2f, 1.0f, 0.8f, 0.5f },
};

/* the skills, built from Normal and the level's table (mpbots_skills_build:
a level's first use) */
static struct mpbots_skill_definition mpbots_skills[NUMBER_OF_BOTS_SKILLS];
static boolean mpbots_skills_built;

/* a difficulty value of Halo CE's table: the level's globals tag's, else the
stock one's */
static real mpbots_difficulty_value(short value, short skill)
{
	struct game_globals *globals = scenario_get_game_globals();
	struct game_globals_difficulty_information *information = globals && globals->difficulty_information.count > 0 ?
		TAG_BLOCK_GET_ELEMENT(&globals->difficulty_information, 0, struct game_globals_difficulty_information) : NULL;

	if (information)
		return information->values[mpbots_difficulty_value_types[value]][PIN(skill, 0, NUMBER_OF_BOTS_SKILLS - 1)];
	return mpbots_difficulty_stock[value][skill];
}

static void mpbots_skills_build(void)
{
	short skill;

	for (skill = 0; skill < NUMBER_OF_BOTS_SKILLS; skill++)
	{
		struct mpbots_skill_definition *definition = &mpbots_skills[skill];
		struct mpbots_skill_definition const *normal = &mpbots_skill_normal;
		real tracking = MAX(mpbots_difficulty_value(_mpbots_difficulty_target_tracking, skill), 0.0f);
		real rate_of_fire = mpbots_difficulty_value(_mpbots_difficulty_rate_of_fire, skill);
		real burst_error = mpbots_difficulty_value(_mpbots_difficulty_burst_error, skill);
		real vitality = mpbots_difficulty_value(_mpbots_difficulty_enemy_vitality, skill);

		*definition = *normal;
		definition->name = mpbots_skill_names[skill];
		definition->reaction_seconds = normal->reaction_seconds * mpbots_difficulty_value(_mpbots_difficulty_new_target_delay, skill);
		definition->aim_error_degrees = normal->aim_error_degrees * burst_error;
		definition->fire_cone = normal->fire_cone * burst_error;
		definition->tremble_scale = mpbots_difficulty_value(_mpbots_difficulty_projectile_error, skill);
		definition->turn_degrees_per_tick = normal->turn_degrees_per_tick * (1.0f + tracking);
		definition->aim_settle_seconds = normal->aim_settle_seconds / (1.0f + tracking);
		definition->lead = PIN(normal->lead + mpbots_difficulty_value(_mpbots_difficulty_target_leading, skill), 0.0f, 1.0f);
		definition->burst_ticks = (short)MAX(1, (long)(normal->burst_ticks * rate_of_fire + 0.5f));
		definition->tap_scale = rate_of_fire > 0.0f && rate_of_fire < 1.0f ? 1.0f / rate_of_fire : 1.0f;
		definition->pause_ticks = (short)(normal->pause_ticks * mpbots_difficulty_value(_mpbots_difficulty_burst_separation, skill) + 0.5f);
		definition->grenade_chance = normal->grenade_chance * mpbots_difficulty_value(_mpbots_difficulty_grenade_chance_scale, skill);
		definition->grenade_situation_chance = MIN(normal->grenade_situation_chance *
			mpbots_difficulty_value(_mpbots_difficulty_grenade_chance_scale, skill), 1.0f);
		definition->grenade_rest_seconds = normal->grenade_rest_seconds * mpbots_difficulty_value(_mpbots_difficulty_grenade_timer_scale, skill);
		definition->melee_rest_seconds = normal->melee_rest_seconds * mpbots_difficulty_value(_mpbots_difficulty_melee_delay_scale, skill) +
			mpbots_difficulty_value(_mpbots_difficulty_melee_delay_base, skill);
		definition->head_chance = burst_error > 0.0f ? MIN(normal->head_chance / burst_error, 1.0f) : 1.0f;
		definition->feet_chance = burst_error > 0.0f ? MIN(normal->feet_chance / burst_error, 1.0f) : 1.0f;
		definition->damage_to_players = mpbots_difficulty_value(_mpbots_difficulty_enemy_damage, skill);
		definition->vitality = vitality > 0.0f ? vitality : 1.0f;
#ifdef HALO_HALO2
		/* (a Halo 2 level: its own reactions, aim and memory - h2_bots.c) */
		{
			struct h2_bots_skill h2;

			if (h2_bots_skill(skill, &h2))
			{
				definition->reaction_seconds = h2.reaction_seconds;
				definition->aim_error_degrees = h2.aim_error_degrees;
				definition->aim_settle_seconds = h2.aim_settle_seconds;
				definition->tremble_scale = h2.tremble_scale;
				definition->turn_degrees_per_tick = h2.turn_degrees_per_tick;
				definition->fire_cone = h2.fire_cone;
				definition->lead = h2.lead;
				definition->head_chance = h2.head_chance;
				/* (no more than the game's own damage: Easy keeps the difficulty
				table's handicap, Heroic and Legendary lose its bonus) */
				definition->damage_to_players = MIN(definition->damage_to_players, 1.0f);
				definition->vitality = MIN(definition->vitality, 1.0f);
				definition->h2_sight_delay_ticks = h2.sight_delay_ticks;
				definition->h2_memory_ticks = h2.memory_ticks;
				definition->h2_notice_seconds = h2.notice_seconds;
				definition->h2_motion_ticks = h2.motion_ticks;
			}
		}
#endif
	}
	mpbots_skills_built = TRUE;
	platform_log("mpbots: skills from the level's difficulty table: %s",
		scenario_get_game_globals() && scenario_get_game_globals()->difficulty_information.count > 0 ? "the globals tag's" : "the stock values");
	for (skill = 0; skill < NUMBER_OF_BOTS_SKILLS; skill++)
	{
		struct mpbots_skill_definition const *definition = &mpbots_skills[skill];

		platform_log("mpbots: skill %s: reaction %.2f s, aim error %.2f deg (tremble x%.2f, settles %.2f s), turn %.1f deg/tick, "
			"fire cone %.2f, lead %.2f, burst %d ticks, pause %d ticks, taps x%.2f, grenades %.3f/s (situations %.2f, rest %.1f s), "
			"blows %.2f s apart, head %.2f feet %.2f, damage to players x%.2f, players' damage to bots /%.2f",
			definition->name, definition->reaction_seconds, definition->aim_error_degrees, definition->tremble_scale,
			definition->aim_settle_seconds, definition->turn_degrees_per_tick, definition->fire_cone, definition->lead,
			(int)definition->burst_ticks, (int)definition->pause_ticks, definition->tap_scale, definition->grenade_chance,
			definition->grenade_situation_chance, definition->grenade_rest_seconds, definition->melee_rest_seconds,
			definition->head_chance, definition->feet_chance, definition->damage_to_players, definition->vitality);
	}
}

static struct mpbots_skill_definition const *mpbots_skill_get(short skill)
{
	if (!mpbots_skills_built)
		mpbots_skills_build();
	return &mpbots_skills[PIN(skill, 0, NUMBER_OF_BOTS_SKILLS - 1)];
}

/* the vehicle tag's fields a bot drives by (vehicle_definitions.h keeps the
tag opaque; the places are those actor_moving.c's fragment pins for the
campaign's drivers) */
struct mpbots_vehicle_definition
{
	byte unit[0x2F4];
	short vehicle_type;
	short pad2f6;
	byte unknown2f8[0x94];
	real ai_pathfinding_radius;
};
typedef char mpbots_vehicle_type_offset_assert[
	offsetof(struct mpbots_vehicle_definition, vehicle_type) == 0x2F4 ? 1 : -1];
typedef char mpbots_vehicle_pathfinding_radius_offset_assert[
	offsetof(struct mpbots_vehicle_definition, ai_pathfinding_radius) == 0x38C ? 1 : -1];

/* a path search, for the helper thread (or the tick) */
struct mpbots_search
{
	volatile long state;
	/* the asking: from where, to where, by whom (the unit, or the vehicle
	it drives: what the search ignores in the way), how wide, and the object
	at the goal the path goes up to (a vehicle to get into), NONE for none */
	long bot_index;
	long unit_index;
	real radius;
	long target_object_index;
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
	bipeds' or the vehicles'), NULL for the level's own */
	struct structure_bsp *structure;
	/* the answer */
	boolean found;
	struct path_state state_memory;
#ifdef HALO_HALO2
	/* (port: to a way-point on the way to a far goal, ai_nav_guide) */
	boolean guided;
#endif
};

struct mpbots_bot
{
	long player_index;
	long unit_index;
	unsigned long random;

	/* where it looks (radians) */
	real yaw;
	real pitch;

	/* its target */
	long target_player_index;
	long target_seen_tick;
	long target_first_seen_tick;
	real_point3d target_last_position;
	long target_last_surface_index;
	real aim_error_yaw;
	real aim_error_pitch;
	long next_look_tick;
	/* the last time it was hurt, and its vitality then */
	real last_vitality;
	long hurt_tick;

	/* where it is going */
	short goal_kind;
	long goal_serial;
	real_point3d goal_point;
	long goal_surface_index;
	long goal_tick;
	/* the goal must be stood on (a flag stand, a flag to return): the last
	bit walked straight */
	boolean goal_exact;
	/* King: the hill's nav point it was last shown, and the ground and
	surface under it (NONE for none yet): where it stays while it is on the
	hill */
	real_point3d hill_nav_point;
	real_point3d hill_point;
	long hill_surface_index;
	short roam_index;
	/* the roaming place is towards an enemy (looked at again sooner) */
	boolean hunting;
	/* the item it fetches (_mpbots_goal_item), and when it last pressed the
	action button for it */
	long item_index;
	long item_press_tick;
	/* when it first pressed it for this item */
	long item_first_press_tick;
	/* port: the item a powerup (_mpbots_powerup_none for a weapon), given up
	on at this tick; when the bot first stood at it, and how far it was from
	it last tick (a powerup gone while it stood there: taken); the powerup it
	went for last (NONE once done with); when it next
	looks for one; its body's vitality last tick (a health pack's: up) */
	short item_powerup;
	long powerup_index;
	long item_deadline_tick;
	long item_arrived_tick;
	real item_last_distance;
	long powerup_check_tick;
	real last_body_vitality;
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
	/* port: a teleporter as a shortcut to a goal it could walk to
	(mpbots_shortcut_weigh): how far along (_mpbots_shortcut_none ...), which
	teleporter, for which goal (its serial, and where it was), the walk it
	was weighed against (as little as it is, for a search that stopped
	short), the way to its entrance as weighed (and whether a search to it
	has said how far it is: taken once it has) and the walk from its exit,
	measured; when it gives up going there, since when it stands on the
	entrance (0 off it); and when it next weighs the teleporters, the goal it
	last weighed them for */
	short shortcut_phase;
	long shortcut_index;
	long shortcut_serial;
	real_point3d shortcut_goal;
	real shortcut_walk;
	boolean shortcut_walk_short;
	real shortcut_entrance;
	boolean shortcut_entrance_known;
	real shortcut_beyond;
	long shortcut_tick;
	long shortcut_deadline_tick;
	long shortcut_on_tick;
	long shortcut_weigh_tick;
	long shortcut_weighed_serial;
	/* its path ends short of the goal (the search found no way there: a
	platform the walkable surfaces do not reach, Wizard's flags'); at its
	end, straight on with jumps until then, and the game's goals left a
	while after */
	boolean path_short;
#ifdef HALO_HALO2
	/* port: its path goes to a way-point on the way to its goal: at the path's end, searched on at once;
	the goal's surface (+ 1, 0 none) a search to the goal itself came back short of */
	boolean path_guided;
	long guide_surface;
	/* a Halo 2 level (h2_bots.h): the tick it walked straight on with no
	path's step under it, and the tick and the way its path last led it */
	long h2_straight_tick;
	long h2_escape_tick;
	long h2_led_tick;
	real h2_led_direction;
	/* ... King: the tick it last held the hill (mpbots_king_stays) */
	long h2_hill_tick;
	/* ... the ticks from its target's first sight to its first shot, drawn
	at that sight (h2_bots_reaction_ticks; 0 none) */
	long h2_reaction_ticks;
	/* ... a jump or drop it took as a shortcut (mpbots_jump_shortcut; the
	hop's index and one, 0 for none), the walk it had to that goal before,
	and the hops whose landing left it no nearer, not taken again a while */
	long h2_hop_tried;
	real h2_hop_tried_walk;
	real_point3d h2_hop_tried_goal;
	long h2_hop_no_gain[4];
	long h2_hop_no_gain_tick[4];
#endif
	long climb_until_tick;
	long climb_start_tick;
	real climb_best_distance;
	long objective_rest_until_tick;
	/* where it was last tick (a teleporter's jump) */
	real_point3d last_position;
	/* an item it found no way to (on a ledge), not fetched again until then */
	long unreachable_item_indices[MPBOTS_UNREACHABLE_ITEMS];
	long unreachable_item_until_ticks[MPBOTS_UNREACHABLE_ITEMS];
	long unreachable_item_next;
	/* whether it moves, checked once a second */
	real_point3d stuck_position;
	long stuck_tick;
	short stuck_count;
	/* the goal it was last stuck going for, when, and how many stucks in a
	row went for it (mpbots_bot_unstick) */
	real_point3d stuck_goal_point;
	long stuck_goal_tick;
	short stuck_goal_count;
	long unstick_until_tick;
	real unstick_direction;
	/* port: since when it gets past, and whether with a jump */
	long unstick_from_tick;
	boolean unstick_jump;

	/* fighting: the side it strafes to and until when; bursts */
	real strafe_sign;
	long strafe_until_tick;
	long burst_until_tick;
	long pause_until_tick;
	long grenade_tick;
	long melee_tick;
	long item_check_tick;

	/* the buttons held last tick (a press is a tick held, then released) */
	unsigned long previous_control_flags;

	/* its path search (a slot of mpbots_globals.searches), NONE for none */
	long search_slot;

	/* the game's object it held last tick (debug.txt's objective count): 0
	none, 1 a flag, 2 a ball */
	short held_objective;
	/* CTF: at the other team's stand last tick */
	boolean at_enemy_stand;

	/* vehicles: the vehicle and seat it goes for (NONE for none: a seat a
	bot goes for is its own), to right it instead (on its side), since when,
	where its seat's entrance is (and where the vehicle was then), when it
	last pressed the action button there and how often; when it next looks
	for one, none until then (just out of one), and one that failed it, not
	again until then */
	long vehicle_index;
	short vehicle_seat_index;
	boolean vehicle_flip;
	long vehicle_tick;
	real_point3d vehicle_entrance;
	real_point3d vehicle_entrance_from;
	long vehicle_press_tick;
	short vehicle_presses;
	long vehicle_check_tick;
	long vehicle_rest_until_tick;
	/* port: when it gives up on the vehicle it goes for (the walk there and
	a while: mpbots_vehicle_approach); since when its unit lives (spawned) */
	long vehicle_deadline_tick;
	long spawn_tick;
	/* port: a Halo 3 turret it goes for: the nearest it has come to the
	seat's entrance, when and where it stood (mpbots_vehicle_approach) */
	real vehicle_near_distance;
	long vehicle_near_tick;
	real_point3d vehicle_near_point;
	/* (and the ticks it has been further than 5 units from it) */
	long vehicle_far_ticks;
	long vehicle_avoid_index;
	long vehicle_avoid_until_tick;
	/* port: the vehicle it goes for is a turret (its gunner's seat, with no
	driver); when it next looks for one */
	boolean vehicle_turret;
	long turret_check_tick;
	/* riding: the vehicle (NONE on foot), its seat, since when, where it was
	last tick (the census's distance); whether it moves while driven
	(checked once a second), backing off until then; since when it has
	had no driver, or lain on its side; why the bot is getting out */
	long ride_vehicle_index;
	short ride_seat;
	long ride_tick;
	real_point3d ride_last_position;
	/* (port, a Halo 3 level: where the vehicle stood at the last of the
	driver's checks of its progress, every 10 s, and when) */
	real_point3d ride_progress_position;
	long ride_progress_tick;
	boolean ride_progress_stuck;
	real_point3d ride_stuck_position;
	long ride_stuck_tick;
	short ride_stuck_count;
	boolean ride_driving;
	boolean ride_reversing;
	real ride_direction;
	long ride_reverse_until_tick;
	real ride_reverse_yaw;
	long ride_driverless_tick;
	long ride_flipped_tick;
	short ride_exit;
	/* port: it rides a turret; since when its gun has not turned to the
	enemy (out of its arc), 0 while it has */
	boolean ride_turret;
	long ride_turret_off_tick;
	/* since when it holds a turret's charging trigger, 0 while it does not */
	long ride_charge_tick;
	/* its kills counted so far (the census's kills riding) */
	long kills_seen;
	/* (debug: HALO_MPBOT_TRACE) its path searches */
	long searches;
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
	/* port: the item spawn it goes for (mpbots_spawn_goal), NONE for none: for
	which goal (its serial), given up then; when it next weighs them; a spawn
	it gave up on, left be until then */
	long plan_spawn;
	long plan_serial;
	long plan_deadline_tick;
	long plan_check_tick;
	long plan_avoid_spawn;
	long plan_avoid_until_tick;
	/* port: when it last changed weapons for the range (mpbots_weapon_for_range) */
	long weapon_switch_tick;
	/* port: fighting as a player: a moment still or crouched in its strafe;
	backing off (to recharge its shields) until then, not again until then;
	crouched behind a low wall meanwhile; pushing in on a weakened enemy */
	boolean strafe_still;
	boolean strafe_crouched;
	long retreat_until_tick;
	long retreat_rest_tick;
	boolean cover_crouch;
	boolean pushing;
	/* port: where on its target it aims (mpbots_aim_spot), until when */
	short aim_spot;
	long aim_spot_tick;
	/* port: a grenade it throws (mpbots_grenade_update): where at, which kind
	(0 frag, 1 plasma), since when it turns to throw it (0 for none), when it
	pressed the throw (0 before), and why (debug.txt); when it next weighs
	one */
	real_point3d grenade_point;
	short grenade_type;
	long grenade_aim_tick;
	long grenade_press_tick;
	short grenade_reason;
	long grenade_check_tick;
	real grenade_yaw;
	real grenade_pitch;
	/* port: a goal it found no way to (the hops' regions: none joins them),
	not gone for again until then: an enemy's place, a roaming place (nor
	any near it) */
	long hunt_rest_until_tick;
	real_point3d avoid_point;
	long avoid_until_tick;
	/* port: how long it has stood still while it walks (ticks), and when it
	next looks at what stands before it; getting past: the way round it
	tried (a side, the time) */
	short slow_ticks;
	long probe_tick;
	long crouch_from_tick;
	long crouch_until_tick;
	long fight_block_tick;
	real_point3d fight_block_position;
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
		/* port: a lift (a Halo 3 level's: a column that carries a biped up), kept
		as a ladder is: stood in at its foot, about its middle, until it is up */
		boolean lift;
		real climb_direction;
		real top_z;
		/* the times bots climbed it, and failed to (a climbable surface no
		biped goes up, Damnation's: left be after three, none up it); port: a
		teleporter's, the times bots went for it as a shortcut and it failed
		them (mpbots_shortcut_fail) */
		long climbs;
		long failures;
		/* port: a teleporter's channel (its source flag's team index), the
		exit's ground and surface (where a search measures the walk on from:
		mpbots_shortcut_weigh), when it is gone for again after a failure, and
		the times it sent a bot, by how the bot came to it (debug.txt) */
		short channel;
		real_point3d exit_ground;
		long exit_surface_index;
		long rest_until_tick;
		long through[NUMBER_OF_BOTS_THROUGH];
	} teleporters[MPBOTS_MAXIMUM_TELEPORTERS];
	struct mpbots_bot bots[MPBOTS_MAXIMUM];
	/* the skill setting, read once a tick (mpbots_update_actions) for every
	bot (a lookup of the environment and the settings, twice a bot a tick
	before) */
	short skill;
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
	/* the steps moved in from a floor's open edge (a Halo 3 level's added floors) */
	long steps_moved_in;
	/* the ticks a step near a bot was not taken as reached: the way on from the bot's place left the floors */
	long steps_held;
	long flag_grabs;
	long ball_grabs;
	/* CTF: the times a bot stood at the other team's flag stand (with the
	flag there or not) */
	long stand_visits;
	long last_report_tick;
	/* vehicles: the bots' getting in, out (by why), the vehicles they righted,
	the distance their vehicles were driven, and the last census */
	long vehicle_entries;
	long vehicle_entries_by_seat[NUMBER_OF_BOTS_SEATS];
	long vehicle_exits[NUMBER_OF_BOTS_EXITS];
	long vehicle_flips;
	real driven_distance;
	/* the kills of bots riding (driving, and in the other seats), and the
	ticks a gunner or passenger bot held the trigger */
	long riding_kills[2];
	long riding_fire_ticks;
	/* the path searches bots driving asked for */
	long driving_searches;
	/* port: the bots' getting in by the vehicle's type (mpbots_vehicle_kind:
	tanks, jeeps, scouts - the Scorpion, the Warthog, the Ghost), the tick
	of the game's first (0 for none yet), and the ticks bots rode, all of
	them together */
	long vehicle_entries_by_kind[3];
	long first_entry_tick;
	long riding_ticks;
	/* port: the seats a bot took over from a teammate further from them,
	and the vehicles given up on the way (too long, or no way in) */
	long vehicle_take_overs;
	long vehicle_giveups;
	long last_census_tick;
	/* port: the game's vehicles logged (its first census) */
	boolean vehicles_listed;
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
	/* port: of those, the times it stood on a vehicle (stepped off) */
	long stuck_vehicle;
	/* the level's climbable surfaces (a ladder: collision_bsp's climbable
	flag, which a biped walks up as it faces it: bipeds.c) */
	long climbable_surfaces;
	/* port: the ladders made of them, and the times a bot climbed one */
	long ladder_count;
	/* port: the lifts among them (a Halo 3 level's) */
	long lift_count;
	long ladder_tries;
	long ladder_climbs;
	/* port: the teleporters as shortcuts (mpbots_shortcut_weigh): the map's
	teleporters (not the ladders), the walks from an exit measured, the
	shortcuts taken, the bots sent through by how they came (a shortcut, the
	last way to a goal the walkable surfaces do not reach, by chance), those
	that failed (mpbots_shortcut_fail), and those dropped on the way (another
	goal, a vehicle, the entrance further than it was weighed) */
	long teleporter_shortcuts;
	long shortcut_measures;
	long shortcut_takes;
	long shortcut_through[NUMBER_OF_BOTS_THROUGH];
	long shortcut_failures;
	long shortcut_drops;
	/* port: the powerups bots went for and took (by kind), and the times a
	bot's body was restored (a health pack, gone for or walked over) */
	long powerups_sought[NUMBER_OF_BOTS_POWERUPS];
	long powerups_taken[NUMBER_OF_BOTS_POWERUPS];
	long bodies_restored;
	/* port: turrets: the bots' getting on one, their kills from one, and the
	ticks they held a turret's trigger */
	long turret_entries;
	long turret_kills;
	long turret_fire_ticks;
	/* the turrets on the map, found with the powerups (mpbots_powerups_find:
	once a second, a walk of the vehicles), in the objects' order */
	long turret_count;
	long turret_indices[MPBOTS_MAXIMUM_TURRETS];
	/* port: (a Halo 3 level) where bots going for a turret gave it up below
	it, and until when each is kept (mpbots_turret_failure_note) */
	struct
	{
		long vehicle_index;
		real_point3d point;
		long until_tick;
	} turret_failures[MPBOTS_TURRET_FAILURES];
	long turret_failure_skips;
	/* port: the bots' play (debug.txt's play line, each minute): the times
	stuck while fighting and while walking with no path; grenades thrown,
	jumps (fighting, and otherwise: getting unstuck, a ledge, a ladder);
	weapons picked up, and of them power weapons (mpbots_weapon_power); the
	bot-ticks alive, holding a power weapon, and holding two weapons */
	struct
	{
		long stuck_fighting;
		long stuck_pathless;
		long grenades_thrown;
		long jumps_fighting;
		long jumps_moving;
		long weapon_pickups;
		long power_pickups;
		long alive_ticks;
		long power_ticks;
		long two_weapon_ticks;
		/* port: goals found to have no way to them (no hop joins their
		region to the bot's), the walk blocked in a fight (the strafe
		turned), a low wall jumped as it came to it */
		long goals_unreachable;
		long fight_blocks;
		long walk_jumps;
		/* port: jumps and drops taken as shortcuts (mpbots_jump_shortcut) */
		long jump_shortcuts;
		/* port: item spawns gone for (by kind), waited at for the next
		item, and taken; weapons switched for the range, and the weapon
		dropped chosen at a swap */
		long spawns_sought[NUMBER_OF_BOTS_SPAWNS];
		long spawns_taken[NUMBER_OF_BOTS_SPAWNS];
		long spawn_waits;
		long range_switches;
		long drop_choices;
		/* port: grenades thrown by why (mpbots_grenade_update), and those held
		back for a teammate near where they would land */
		long grenades_by_reason[8];
		long grenades_held_back;
		/* port: backing off to recharge, seconds crouched behind cover, and
		seconds pushing in on a weakened enemy */
		long retreats;
		long cover_crouch_seconds;
		long push_seconds;
#ifdef HALO_HALO2
		/* a Halo 2 level (h2_bots.h): ticks a bot off its path was kept from
		walking off the level, jumps and drops that ended off it, and paths
		whose smoothed step no biped walks */
		long h2_footing_kept;
		long h2_hops_fell;
		long h2_steps_blocked;
		/* ... King: ticks a bot holding the hill was kept within it */
		long h2_hill_kept;
		/* ... Juggernaut: ticks a shot or a blow was held for a player in its way */
		long h2_shots_held;
		/* ... ticks a fighting bot walked onto a loose ball or flag, and held
		its fire at one (Oddball, CTF) */
		long h2_loose_steps;
		long h2_loose_holds;
#endif
		/* port: seconds of aim at the head, and at the feet */
		long aim_spots[3];
		/* port: the fights in numbers (mpbots_damage_dealt): ticks the bots
		held the trigger, their hits (damage events) on other bots and on
		players, and the damage those dealt (before shields), and the
		players' hits and damage on bots */
		long trigger_ticks;
		long hits_on_bots;
		long hits_on_players;
		real damage_to_bots;
		real damage_to_players;
		long player_hits_on_bots;
		real player_damage_to_bots;
	} play;
} mpbots_globals;

/* port: the powerups lying on the map - health packs, overshields, active
camouflage - found once a second for every bot (a walk of the equipment; a
bot walked every item each second for one before), in the objects' order;
an item is there only while it has spawned (taken, it is gone until the
game spawns it again), so a bot never goes for one that is not there */
#define MPBOTS_MAXIMUM_POWERUPS 32
static struct
{
	unsigned long map_generation;
	long found_tick;
	long count;
	struct
	{
		long object_index;
		short kind;
		real_point3d position;
		/* port: the walkable surface under it (ai_nav.c: whether a bot
		can get there), NONE for none */
		long surface_index;
	} items[MPBOTS_MAXIMUM_POWERUPS];
} mpbots_powerups;

/* port: the map's item spawns (its netgame equipment in this gametype):
where, what (a power weapon, another weapon, an overshield, camouflage, a
health pack, grenades: from its item collection), how often the game puts
an item there (game_engine.c's game_engine_update_item_spawn: at every
multiple of the period, whether the last was taken or not - so the next is
known to the tick, as a player who counts knows it) and the item lying
there now, found once a second with the powerups; and the bots going for
each (mpbots_spawn_goal) */
#define MPBOTS_MAXIMUM_SPAWNS 64
#define MPBOTS_SPAWN_DEFINITIONS 4
static struct
{
	unsigned long map_generation;
	boolean prepared;
	long count;
	struct
	{
		real_point3d position;
		real_point3d ground;
		long surface_index;
		long period_ticks;
		short kind;
		long definitions[MPBOTS_SPAWN_DEFINITIONS];
		long definition_count;
		/* the item lying there (NONE for none), and since when */
		long object_index;
		long present_tick;
		/* the times bots went for it and took it (debug.txt); port: and gave
		it up (no way there, stuck, too long): one given up three times and
		never taken is left be by every bot two minutes */
		long sought;
		long taken;
		long failures;
		long rest_until_tick;
	} spawns[MPBOTS_MAXIMUM_SPAWNS];
} mpbots_spawns;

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
	_mpbots_part_look = 0,
	_mpbots_part_fight,
	_mpbots_part_goal,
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
	/* rays down to the ground and lines of sight: cast, and their time */
	long below_rays;
	long sight_rays;
	/* port: the longest step of the regions and the jumps (ai_nav.c) */
	unsigned long long nav_us_most;
	long nav_steps;
	long nav_steps_over_100;
	long nav_steps_over_200;
	unsigned long long below_us;
	unsigned long long sight_us;
} mpbots_profile = { -1 };

#ifdef HALO_HALO2
/* (HALO_TICK_PROFILE, a build with the Halo 2 and Halo 3 modes) a search's
answer taken (mpbots_search_build), by step: the path with its avoidance,
the same with one object left out, the learning, the path without the
avoidance; each step's time and count */
static struct
{
	unsigned long long us[4];
	long count[4];
} mpbots_profile_answers;

/* a step timed to here from *started, which moves on to now */
static void mpbots_profile_answer_step(int step, unsigned long long *started)
{
	unsigned long long now;

	if (mpbots_profile.enabled <= 0)
		return;
	now = mpbots_time_us();
	mpbots_profile_answers.us[step] += now - *started;
	mpbots_profile_answers.count[step]++;
	*started = now;
}
#define MPBOTS_PROFILE_ANSWER_BEGIN() unsigned long long answer_started = mpbots_profile.enabled > 0 ? mpbots_time_us() : 0
#define MPBOTS_PROFILE_ANSWER_STEP(step) mpbots_profile_answer_step((step), &answer_started)
#else
#define MPBOTS_PROFILE_ANSWER_BEGIN() ((void)0)
#define MPBOTS_PROFILE_ANSWER_STEP(step) ((void)0)
#endif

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

/* the most bots a build lets join (MPBOTS_MAXIMUM unless the build sets
fewer: a handheld whose frame rate holds only so many) */
#ifndef MPBOTS_WANTED_MOST
#define MPBOTS_WANTED_MOST MPBOTS_MAXIMUM
#endif

long mpbots_wanted_count(void)
{
	long count = config_integer("mpbots.count");

	return count < 0 ? 0 : count > MPBOTS_WANTED_MOST ? MPBOTS_WANTED_MOST : count;
}

static boolean mpbots_is_enemy(struct player_datum *player, struct player_datum *other);

/* port: damage one player's unit deals another's (damage.c's
object_cause_damage, a multiplayer game's, on the host: the damage before
the shields take it): a bot's to an enemy player and a player's to an enemy
bot scaled by the skill, and counted for the fights' numbers */
void mpbots_damage_dealt(long owner_player_index, long victim_player_index, real *damage)
{
	boolean owner_bot, victim_bot;

	if (owner_player_index == NONE || victim_player_index == NONE || owner_player_index == victim_player_index)
		return;
	owner_bot = mpbots_player_is_bot(owner_player_index) != 0;
	victim_bot = mpbots_player_is_bot(victim_player_index) != 0;
	/* (a skill's damage to a player and a player's to a bot, enemies', as
	Halo CE's difficulty takes an enemy's damage to the player and its
	vitality: mpbots_skill_normal's note; Normal's 1 and 1) */
	if (owner_bot != victim_bot)
	{
		struct player_datum *owner = player_try_and_get(owner_player_index);
		struct player_datum *victim = player_try_and_get(victim_player_index);

		if (owner && victim && victim->unit_index != NONE && mpbots_is_enemy(owner, victim))
		{
			struct mpbots_skill_definition const *skill = mpbots_skill_get(mpbots_skill());

			if (owner_bot)
				*damage *= skill->damage_to_players;
			else
				*damage /= skill->vitality;
		}
	}
	if (owner_bot && victim_bot)
	{
		mpbots_globals.play.hits_on_bots++;
		mpbots_globals.play.damage_to_bots += *damage;
	}
	else if (owner_bot)
	{
		mpbots_globals.play.hits_on_players++;
		mpbots_globals.play.damage_to_players += *damage;
	}
	else if (victim_bot)
	{
		mpbots_globals.play.player_hits_on_bots++;
		mpbots_globals.play.player_damage_to_bots += *damage;
	}
}

#ifdef HALO_HALO2
/* (Halo 3 mode's host migration, halo2/h3_host_migration.c) the skill the
bots of a game this machine took over played at on its old host, kept until
the next map (NONE: this machine's own setting) */
static short mpbots_skill_kept = NONE;

void mpbots_keep_skill(short skill)
{
	mpbots_skill_kept = skill >= 0 && skill < NUMBER_OF_BOTS_SKILLS ? skill : NONE;
}
#endif

short mpbots_skill(void)
{
	char const *name = config_string("mpbots.skill");
	short skill;

#ifdef HALO_HALO2
	if (mpbots_skill_kept != NONE)
		return mpbots_skill_kept;
#endif

	for (skill = 0; skill < NUMBER_OF_BOTS_SKILLS; skill++)
	{
		if (!strcmp(name, mpbots_skill_names[skill]))
			return skill;
	}
	/* (a number, 0 to 3) */
	if (name[0] >= '0' && name[0] <= '3' && !name[1])
		return (short)(name[0] - '0');
	return _mpbots_skill_normal;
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
#ifdef HALO_HALO2
	/* (a Halo 3 film played back: the machines of its bots, which the film plays:
	port/linux/game/halo2/h3_film.c) */
	{
		boolean h3_film_machine_is_bot(long machine_index);

		if (h3_film_machine_is_bot(machine_index))
			return TRUE;
	}
#endif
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

	if (mpbots_played SERVER_BOTS(|| server_bots_game_has_bots()))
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

static boolean mpbots_peaceful(void)
{
	static int peaceful = -1;

	if (peaceful < 0)
	{
		char const *setting = getenv("HALO_MPBOT_PEACEFUL");

		peaceful = setting && atoi(setting) ? 1 : 0;
	}
	return peaceful != 0;
}

/* whether the bot of this player fights no one (HALO_MPBOT_PEACEFUL) */
static boolean mpbots_peaceful_player(long player_index)
{
	(void)player_index;
	return mpbots_peaceful();
}

/* whether bots take vehicles (mpbots.vehicles; false: never, the bots on
foot; read each time, as the settings change it at any time) */
static boolean mpbots_vehicles_enabled(void)
{
	return config_boolean("mpbots.vehicles") != 0;
}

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

/* -1 to 1 */
static real mpbots_random_signed(struct mpbots_bot *bot)
{
	return mpbots_random_real(bot) * 2.0f - 1.0f;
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
	/* port, a Halo 3 level: (an added surface there, or over the level's: that one - its objects' floors,
	which no ray meets: ai_nav.h) */
	{
		real_point3d added_ground;
		long added = ai_nav_added_surface(&start, hit ? start.z - collision.point.z + 0.05f : 6.0f, &added_ground);

		if (added != NONE)
		{
			hit = TRUE;
			collision.surface_index = added;
			collision.point = added_ground;
		}
	}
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
	/* port, a Halo 3 level with added surfaces: (the surface it stands on is an object's own, or the level's
	whose copy among the added ones is walked: the one under it looked for) */
	if (biped && biped->biped.support_surface_index != NONE && !ai_nav_added_surfaces())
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

static struct mpbots_vehicle_definition *mpbots_vehicle_definition(long vehicle_index)
{
	return (struct mpbots_vehicle_definition *)tag_get(VEHICLE_DEFINITION_TAG, object_get(vehicle_index)->definition_index);
}

/* how wide a vehicle is to the path searches (its definition's AI
pathfinding radius, as the campaign's drivers search: actor_path_input_new) */
static real mpbots_vehicle_path_radius(long vehicle_index)
{
	real radius = mpbots_vehicle_definition(vehicle_index)->ai_pathfinding_radius;

	return radius > 0.1f ? MIN(radius, 2.0f) : 1.0f;
}

/* a vehicle a bot drives: on the ground (a Warthog, a Scorpion, a Ghost;
not a turret, nor one that flies, which the walkable surfaces' paths are
not for) */
static boolean mpbots_vehicle_drivable(long vehicle_index)
{
	short type = mpbots_vehicle_definition(vehicle_index)->vehicle_type;

	return type == _mpbots_vehicle_type_human_tank || type == _mpbots_vehicle_type_human_jeep ||
		type == _mpbots_vehicle_type_alien_scout;
}

/* port: the kind of a vehicle a bot drives (mpbots_vehicle_worths' index):
0 a tank (the Scorpion), 1 a jeep (the Warthog, the rocket Warthog), 2 a
scout (the Ghost) */
static short mpbots_vehicle_kind(long vehicle_index)
{
	short type = mpbots_vehicle_definition(vehicle_index)->vehicle_type;

	return type == _mpbots_vehicle_type_human_tank ? 0 : type == _mpbots_vehicle_type_alien_scout ? 2 : 1;
}

/* port: what an empty vehicle's driver's seat is worth to a bot on foot, by
its kind - as players weigh them, a Scorpion worth a walk back to it, a
Ghost some way, a Warthog only on the way (the campaign's AI weighs none:
its encounters are handed theirs): how far the bot walks to it (reach), and
no further than this share of the way to its goal (but for one close); one
this close is gone for in any direction (fresh from its base, nearer
MPBOTS_VEHICLE_FRESH_SECONDS, ten units further, fifteen at least); else the
vehicle no further from the goal than the bot is and this slack; and how
much nearer it counts than it is (the choice's score). A Warthog's are the
rules bots had before (a reach of 30, 0.6 of the way, 5 of slack) */
static struct
{
	real reach;
	real share;
	real close;
	real slack;
	real bonus;
} const mpbots_vehicle_worths[3] =
{
	{ 50.0f, 1.0f, 20.0f, 20.0f, 12.0f },
	{ 30.0f, 0.6f, 0.0f, 5.0f, 0.0f },
	{ 40.0f, 0.8f, 10.0f, 10.0f, 5.0f },
};

/* port, a Halo 3 level: the vehicles a driver bot got stuck in (Rat's
Nest's garages: the Warthogs and Mongooses drive into the garage's instanced
walls and pillars, which the vehicles' searches go through), left alone by
every bot while they stand there; once moved off (a player drove it out) or
made again, they are tried again. And a driver whose vehicle got no more
than 4 units in 10 s, with no enemy about, is stuck: backing off and turning
moved it enough that the stuck count started again, and Rat's Nest's drivers
sat in its garages 20 to 60 s. HALO_H3_BOT_VEHICLE_FAILED=0: as before, each
bot gives up on it for 20 s */
#define MPBOTS_VEHICLES_FAILED 16
#define MPBOTS_VEHICLE_FAILED_MOVED 4.0f
#define MPBOTS_VEHICLE_PROGRESS 4.0f
#define MPBOTS_VEHICLE_PROGRESS_SECONDS 10
static struct { long vehicle_index; real_point3d position; } mpbots_vehicles_failed[MPBOTS_VEHICLES_FAILED];
static long mpbots_vehicles_failed_count;

static boolean mpbots_vehicle_failed_rule(void)
{
#ifdef HALO_HALO2
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_BOT_VEHICLE_FAILED") && !atoi(getenv("HALO_H3_BOT_VEHICLE_FAILED"));
	return !off && halo3_mode_active();
#else
	return FALSE;
#endif
}

/* whether a vehicle failed a driver where it stands still */
static boolean mpbots_vehicle_failed(long vehicle_index, real_point3d const *position)
{
	long index;

	for (index = 0; index < mpbots_vehicles_failed_count; index++)
	{
		if (mpbots_vehicles_failed[index].vehicle_index == vehicle_index)
			return mpbots_distance2d(&mpbots_vehicles_failed[index].position, position) < MPBOTS_VEHICLE_FAILED_MOVED;
	}
	return FALSE;
}

static void mpbots_vehicle_failed_add(long vehicle_index, real_point3d const *position)
{
	long index;

	for (index = 0; index < mpbots_vehicles_failed_count; index++)
	{
		if (mpbots_vehicles_failed[index].vehicle_index == vehicle_index)
			break;
	}
	if (index == mpbots_vehicles_failed_count)
	{
		if (mpbots_vehicles_failed_count >= MPBOTS_VEHICLES_FAILED)
			return;
		mpbots_vehicles_failed_count++;
	}
	mpbots_vehicles_failed[index].vehicle_index = vehicle_index;
	mpbots_vehicles_failed[index].position = *position;
	platform_log("mpbots: vehicle %s at (%.1f %.1f %.1f) got a driver stuck: left alone by the bots while it stands there",
		tag_get_name(object_get(vehicle_index)->definition_index), position->x, position->y, position->z);
}

/* port, Halo 2/3 mode: a made vehicle's boarding seat (h2_vehicles.c's
warthog_b_d ...: no driver/gunner flag, so it looked like a passenger's
seat) is never one a bot takes as its own - with the boarding rules on a
Halo 3 level the bot is put out of it again (units_boarding_update) and
tried again every few seconds. FALSE on every other level and build */
static boolean mpbots_seat_boarding(long vehicle_index, short seat_index)
{
#ifdef HALO_HALO2
	return unit_seat_boarding_target(vehicle_index, seat_index) != NONE;
#else
	(void)vehicle_index;
	(void)seat_index;
	return FALSE;
#endif
}

/* port: the seat of a turret a bot mans: a vehicle that does not move, its
gun its gunner's - the vehicle type turret, or one with a gunner's seat and
no driver's (a Shade, a Custom Edition map's gun tower) - its first gunner's
seat (a turret's single seat may be its driver's too), else its first
driver's on a turret; NONE for a vehicle that is no turret. Its definition's
alone (a tag's seats: a few flags read) */
static short mpbots_turret_seat(long vehicle_index)
{
	struct unit_definition *definition = unit_definition_get(object_get(vehicle_index)->definition_index);
	boolean turret = mpbots_vehicle_definition(vehicle_index)->vehicle_type == _mpbots_vehicle_type_turret;
	short seat_index, gunner = NONE, driver = NONE;

	for (seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
	{
		if (mpbots_seat_boarding(vehicle_index, seat_index))
			continue;
		if (unit_seat_is_gunner(vehicle_index, seat_index) && gunner == NONE)
			gunner = seat_index;
		if (unit_seat_is_driver(vehicle_index, seat_index) && driver == NONE)
			driver = seat_index;
	}
	if (!turret && (gunner == NONE || driver != NONE))
		return NONE;
	return gunner != NONE ? gunner : driver;
}

/* the unit in a vehicle's seat, NONE for none (unit_can_enter_seat's look
at the vehicle's riders) */
static long mpbots_seat_occupant(long vehicle_index, short seat_index)
{
	long child_index = object_get(vehicle_index)->object.first_child_object_index;

	while (child_index != NONE)
	{
		struct object_datum *child = object_get(child_index);

		if (TEST_FLAG(_object_mask_unit, child->object.type) && unit_get(child_index)->unit.parent_seat_index == seat_index)
			return child_index;
		child_index = child->object.next_object_index;
	}
	return NONE;
}

/* whether anyone rides in the vehicle */
static boolean mpbots_vehicle_has_riders(long vehicle_index)
{
	long child_index = object_get(vehicle_index)->object.first_child_object_index;

	while (child_index != NONE && !TEST_FLAG(_object_mask_unit, object_get(child_index)->object.type))
		child_index = object_get(child_index)->object.next_object_index;
	return child_index != NONE;
}

static short mpbots_seat_kind(long vehicle_index, short seat_index)
{
	if (unit_seat_is_driver(vehicle_index, seat_index))
		return _mpbots_seat_driver;
	if (unit_seat_is_gunner(vehicle_index, seat_index))
		return _mpbots_seat_gunner;
	return _mpbots_seat_passenger;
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

/* the speed of the weapon's projectile (world units a tick; 0 for one
that hits at once or none) */
static real mpbots_projectile_speed_compute(long definition_index)
{
	struct weapon_definition *definition = weapon_definition_get(definition_index);

	if (definition->weapon.triggers.count > 0)
	{
		struct weapon_trigger_definition *trigger =
			TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);

		if (trigger->projectile.index != NONE)
		{
			struct projectile_definition *projectile = projectile_definition_get(trigger->projectile.index);

			return 0.5f * (projectile->projectile.initial_velocity + projectile->projectile.final_velocity);
		}
	}
	return 0.0f;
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

/* how a bot fires the weapon: the ticks between presses of a weapon fired a
press at a time (a latched trigger: the pistols, the sniper rifle, the
rocket launcher; or one that charges while held: the plasma pistol), 0 for
one held down in bursts */
static short mpbots_weapon_tap_ticks_compute(long definition_index)
{
	struct weapon_definition *definition = weapon_definition_get(definition_index);
	struct weapon_trigger_definition *trigger;
	real rate;

	if (definition->weapon.triggers.count <= 0)
		return 0;
	trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);
	if (!TEST_FLAG(trigger->flags, _weapon_trigger_latched_bit) && trigger->charging_time <= 0.0f)
		return 0;
	rate = trigger->initial_rate_of_fire > 0.0f ? trigger->initial_rate_of_fire : 3.0f;
	return (short)PIN((long)((real)TICKS_PER_SECOND / rate + 0.5f), 2, TICKS_PER_SECOND * 2);
}

/* the distance a bot keeps from its enemy with the weapon */
static real mpbots_weapon_range_compute(long definition_index)
{
	char const *name = tag_get_name(definition_index);

	if (!name)
		return 6.0f;
	if (strstr(name, "shotgun") || strstr(name, "flamethrower"))
		return 2.0f;
	if (strstr(name, "sniper"))
		return 18.0f;
	if (strstr(name, "rocket") || strstr(name, "fuel rod") || strstr(name, "plasma_cannon"))
		return 12.0f;
	if (strstr(name, "plasma pistol") || strstr(name, "needler"))
		return 5.0f;
	if (strstr(name, "pistol"))
		return 9.0f;
	return 7.0f;
}

/* port: what kind of a precision weapon it is, from its tag alone (not its
name: a Custom Edition map's own rifles too), mpbots_tactics.h's
_mpbots_precision_...: it zooms, its first trigger fires one projectile a
shot (no spread of pellets), and
- its projectile is a bullet, MPBOTS_PRECISION_SPEED or faster (world units
  a tick: the stock pistol's 10, the sniper rifle's 33; the plasma bolts'
  0.7 to 1.3), aimed true, its least error MPBOTS_PRECISION_ERROR at most (a
  degree: the pistol's 0.2, the sniper rifle's 0.5; the assault rifle's 2):
  a scope of two zoom levels or more, or MPBOTS_PRECISION_SCOPE times and up,
  makes a long one (the sniper rifle: two levels, 2x and 8x), a zoom alone
  a middle one (the pistol: 2x);
- or it is slower than MPBOTS_HEAVY_SPEED (the rocket's 0.37): a heavy one
  (the rocket launcher), which the bots holding it took to the vantage
  points before too.
The plasma pistol, the needler, the plasma and assault rifles and the
flamethrower (none zooms) and the shotgun (fifteen pellets) are none.
(Blood Gulch's, HALO_MPBOT_TRACE: each weapon's numbers in debug.txt.) */
#define MPBOTS_PRECISION_SPEED 6.0f
#define MPBOTS_PRECISION_ERROR 0.0175f
#define MPBOTS_PRECISION_SCOPE 4.0f
#define MPBOTS_HEAVY_SPEED 1.0f
static short mpbots_weapon_precision_compute(long definition_index)
{
	struct weapon_definition *definition = weapon_definition_get(definition_index);
	struct weapon_trigger_definition *trigger;
	struct projectile_definition *projectile;
	real speed;

	if (definition->weapon.triggers.count <= 0)
		return _mpbots_precision_none;
	trigger = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition);
	if (trigger->projectile.index == NONE)
		return _mpbots_precision_none;
	projectile = projectile_definition_get(trigger->projectile.index);
	speed = 0.5f * (projectile->projectile.initial_velocity + projectile->projectile.final_velocity);
	if (mpbots_tracing())
		platform_log("mpbots: trace weapon %s: zoom %d x%.1f-%.1f, %d a shot, projectile %s speed %.2f, error %.3f-%.3f",
			tag_get_name(definition_index), (int)definition->weapon.zoom_level_count,
			definition->weapon.zoom_magnification_minimum, definition->weapon.zoom_magnification_maximum,
			(int)trigger->projectiles_per_shot, tag_get_name(trigger->projectile.index), speed,
			trigger->projectile_error_angle_lower_bound, trigger->projectile_error_angle_upper_bound);
	if (definition->weapon.zoom_level_count < 1 || trigger->projectiles_per_shot > 1)
		return _mpbots_precision_none;
	if (speed >= MPBOTS_PRECISION_SPEED && trigger->projectile_error_angle_lower_bound <= MPBOTS_PRECISION_ERROR)
	{
		return definition->weapon.zoom_level_count >= 2 ||
			definition->weapon.zoom_magnification_maximum >= MPBOTS_PRECISION_SCOPE ? _mpbots_precision_long : _mpbots_precision_mid;
	}
	return speed > 0.0f && speed < MPBOTS_HEAVY_SPEED ? _mpbots_precision_heavy : _mpbots_precision_none;
}

/* what the bots know of a weapon definition (its value, the distance kept
with it, how it fires, its projectile's speed), made once a map: the
functions above read only its tag, its name and its trigger, which a map
never changes, and each answers the same for it every time (a bot asked them
of its weapon every tick: a dozen name searches and a few tag lookups) */
#define MPBOTS_WEAPON_KINDS 32
struct mpbots_weapon_kind
{
	long definition_index;
	short value;
	short tap_ticks;
	real range;
	real projectile_speed;
	/* port: the ticks its trigger charges (a turret's gun that fires only
	charged, Extinction's gun tower's), 0 for none */
	short charge_ticks;
	/* port: what kind of a precision weapon (mpbots_tactics.h) */
	short precision;
	/* port: a power weapon (a rocket launcher, a sniper rifle, a shotgun, a
	fuel rod gun: mpbots_weapon_power) */
	boolean power;
	/* port: its projectile bursts (the rocket launcher, the fuel rod gun,
	a map's plasma cannon: by name, as their values are) */
	boolean splash;
	/* port: the distances it fights best at (mpbots_weapon_for_range) */
	real band_near;
	real band_far;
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
	kind->tap_ticks = mpbots_weapon_tap_ticks_compute(definition_index);
	kind->range = mpbots_weapon_range_compute(definition_index);
	kind->projectile_speed = mpbots_projectile_speed_compute(definition_index);
	kind->precision = mpbots_weapon_precision_compute(definition_index);
	if (kind->precision != _mpbots_precision_none && kind != &mpbots_weapon_kinds.spare)
		platform_log("mpbots: weapon %s: %s", tag_get_name(definition_index), kind->precision == _mpbots_precision_long ?
			"precision, long (a vantage point)" : kind->precision == _mpbots_precision_mid ? "precision, middle range" :
			"heavy (a vantage point)");
	kind->charge_ticks = 0;
	{
		char const *name = tag_get_name(definition_index);

		kind->splash = name && (strstr(name, "rocket") || strstr(name, "fuel rod") || strstr(name, "plasma_cannon"));
		kind->power = name && (strstr(name, "rocket") || strstr(name, "sniper") || strstr(name, "shotgun") ||
			strstr(name, "fuel rod") || strstr(name, "plasma_cannon"));
		/* (the distances it fights best at: a shotgun's and a flamethrower's
		close, a sniper rifle's far, a rocket's not close up; by its
		precision for a map's own) */
		kind->band_near = 0.0f;
		kind->band_far = 14.0f;
		if (name && (strstr(name, "shotgun") || strstr(name, "flamethrower")))
			kind->band_far = 5.0f;
		else if (kind->precision == _mpbots_precision_long)
		{
			kind->band_near = 8.0f;
			kind->band_far = 80.0f;
		}
		else if (kind->precision == _mpbots_precision_heavy || (name && strstr(name, "fuel rod")))
		{
			kind->band_near = 5.0f;
			kind->band_far = 30.0f;
		}
		else if (kind->precision == _mpbots_precision_mid)
		{
			kind->band_near = 3.0f;
			kind->band_far = 30.0f;
		}
		else if (name && (strstr(name, "plasma pistol") || strstr(name, "needler")))
			kind->band_far = 11.0f;
	}
	{
		struct weapon_definition *definition = weapon_definition_get(definition_index);

		if (definition->weapon.triggers.count > 0)
		{
			real charging = TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition)->charging_time;

			kind->charge_ticks = (short)PIN((long)(charging * TICKS_PER_SECOND + 0.5f), 0, TICKS_PER_SECOND * 5);
		}
	}
	return kind;
}

static short mpbots_weapon_value(long definition_index)
{
	return mpbots_weapon_kind(definition_index)->value;
}

static real mpbots_projectile_speed(long weapon_index)
{
	return mpbots_weapon_kind(weapon_get(weapon_index)->definition_index)->projectile_speed;
}

static short mpbots_weapon_tap_ticks(long weapon_index)
{
	return mpbots_weapon_kind(weapon_get(weapon_index)->definition_index)->tap_ticks;
}

static real mpbots_weapon_range(long weapon_index)
{
	return weapon_index != NONE ? mpbots_weapon_kind(weapon_get(weapon_index)->definition_index)->range : 6.0f;
}

/* port: whether a weapon definition is a power weapon (one players go for:
the rocket launcher, the sniper rifle, the shotgun, the fuel rod gun) */
static boolean mpbots_weapon_power(long definition_index)
{
	return mpbots_weapon_kind(definition_index)->power;
}

/* port: how much the bot keeps a weapon it holds (its value, a power
weapon's the more; an empty one nothing) */
static real mpbots_weapon_keep(long weapon_index)
{
	struct weapon_datum *weapon;

	if (weapon_index == NONE)
		return -10.0f;
	weapon = weapon_get(weapon_index);
	if (mpbots_weapon_value(weapon->definition_index) < 0)
		return 100.0f;
	if (mpbots_weapon_empty(weapon_index))
		return -5.0f;
	return (real)mpbots_weapon_value(weapon->definition_index) + (mpbots_weapon_power(weapon->definition_index) ? 3.0f : 0.0f);
}

/* port: (mpbots_tactics.h) */
short mpbots_weapon_precision(long weapon_index)
{
	return weapon_index != NONE ? mpbots_weapon_kind(weapon_get(weapon_index)->definition_index)->precision :
		_mpbots_precision_none;
}

/* port: whether the bot found no way to the item a while ago (left be
thirty seconds), and the item so remembered (the oldest of those kept
forgotten) */
static boolean mpbots_item_unreachable(struct mpbots_bot const *bot, long item_index)
{
	long index;

	for (index = 0; index < MPBOTS_UNREACHABLE_ITEMS; index++)
	{
		if (bot->unreachable_item_indices[index] == item_index && game_time_get() < bot->unreachable_item_until_ticks[index])
			return TRUE;
	}
	return FALSE;
}

static void mpbots_item_set_unreachable(struct mpbots_bot *bot, long item_index)
{
	long slot;

	/* (one remembered already: kept longer) */
	for (slot = 0; slot < MPBOTS_UNREACHABLE_ITEMS; slot++)
	{
		if (bot->unreachable_item_indices[slot] == item_index && game_time_get() < bot->unreachable_item_until_ticks[slot])
		{
			bot->unreachable_item_until_ticks[slot] = game_time_get() + TICKS_PER_SECOND * 30;
			return;
		}
	}
	slot = bot->unreachable_item_next;

	bot->unreachable_item_indices[slot] = item_index;
	bot->unreachable_item_until_ticks[slot] = game_time_get() + TICKS_PER_SECOND * 30;
	bot->unreachable_item_next = (slot + 1) % MPBOTS_UNREACHABLE_ITEMS;
	if (mpbots_tracing())
	{
		struct object_datum *item = object_try_and_get(item_index);

		platform_log("mpbots: trace bot %ld leaves %s be", (long)(bot - mpbots_globals.bots) + 1,
			item ? tag_get_name(item->definition_index) : "?");
	}
}

/* an item on the ground worth fetching near the bot: a weapon better than
the one it holds; NONE for none (port: the powerups are mpbots_powerup_goal's) */
static long mpbots_find_item(struct mpbots_bot *bot, struct unit_datum *unit, real_point3d const *position,
	real maximum_distance)
{
	struct object_iterator iterator;
	long best_index = NONE;
	real best_score = REAL_MAX;
	/* port: (against the weapon it would drop: the worse it holds, or none
	with a hand free; a power weapon the more wanted) */
	real current_value = REAL_MAX;
	long held_count = 0;
	short held_slot;

	for (held_slot = 0; held_slot < MAXIMUM_WEAPONS_PER_UNIT; held_slot++)
	{
		if (unit->unit.weapon_object_indices[held_slot] != NONE)
		{
			held_count++;
			current_value = MIN(current_value, mpbots_weapon_keep(unit->unit.weapon_object_indices[held_slot]));
		}
	}
	if (held_count < 2)
		current_value = MIN(current_value, 4.0f);

	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while (object_iterator_next(&iterator))
	{
		struct item_datum *item = item_get(iterator.index);
		real distance, score;
		short value;
		short slot;
		boolean held = FALSE;

		if (item->object.parent_object_index != NONE ||
			mpbots_item_unreachable(bot, iterator.index) ||
			!TEST_FLAG(item->object.flags, _object_connected_to_map_bit) ||
			TEST_FLAG(item->item.flags, _item_attached_to_unit_bit))
		{
			continue;
		}
		distance = mpbots_distance3d(&item->object.position, position);
		if (distance > maximum_distance)
			continue;
		value = mpbots_weapon_value(item->definition_index) + (mpbots_weapon_power(item->definition_index) ? 3 : 0);
		/* (one it holds already: only its ammunition, which walking over
		takes) */
		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long other = unit->unit.weapon_object_indices[slot];

			if (other != NONE && weapon_get(other)->definition_index == item->definition_index)
				held = TRUE;
		}
		if (held || (real)value <= current_value + 0.5f)
			continue;
		score = distance - ((real)value - current_value) * 3.0f;
		if (score < best_score)
		{
			best_score = score;
			best_index = iterator.index;
		}
	}
	return best_index;
}

/* port: the bots' kind of an equipment item's powerup, _mpbots_powerup_none
for one they do not go for (a grenade, double speed) */
static short mpbots_powerup_kind(long definition_index)
{
	switch (equipment_definition_get(definition_index)->equipment.powerup_type)
	{
	case _equipment_powerup_health: return _mpbots_powerup_health;
	case _equipment_powerup_overshield: return _mpbots_powerup_overshield;
	case _equipment_powerup_active_camouflage: return _mpbots_powerup_camouflage;
	}
	return _mpbots_powerup_none;
}

/* port: the powerups lying on the map found again, and the turrets, once a
second (at a bots' tick's start, from the game state alone: the same in two
runs) */
/* port: the map's item spawns in this gametype (once a map, as the bots'
first tick runs) */
static void mpbots_spawns_prepare(void)
{
	struct scenario *scenario = global_scenario_get();
	long index;

	mpbots_spawns.map_generation = mpbots_map_generation;
	mpbots_spawns.prepared = TRUE;
	mpbots_spawns.count = 0;
	if (!scenario)
		return;
	for (index = 0; index < scenario->netgame_equipment.count && mpbots_spawns.count < MPBOTS_MAXIMUM_SPAWNS; index++)
	{
		struct scenario_netgame_equipment *equipment =
			TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment, index, struct scenario_netgame_equipment);
		struct item_collection_definition *collection;
		long spawn = mpbots_spawns.count, permutation;
		short respawn_time = equipment->spawn_time;
		short kind = _mpbots_spawn_none;

		if (equipment->item_collection.index == NONE ||
			!match_game_type(game_engine_get_variant()->game_engine_index, NUMBEROF(equipment->game_type), equipment->game_type))
		{
			continue;
		}
		collection = (struct item_collection_definition *)tag_get(ITEM_COLLECTION_DEFINITION_TAG, equipment->item_collection.index);
		csmemset(&mpbots_spawns.spawns[spawn], 0, sizeof(mpbots_spawns.spawns[spawn]));
		for (permutation = 0; permutation < collection->permutations.count; permutation++)
		{
			struct item_permutation_definition *item =
				TAG_BLOCK_GET_ELEMENT(&collection->permutations, permutation, struct item_permutation_definition);
			short item_kind = _mpbots_spawn_none;

			if (item->item.index == NONE || item->weight <= 0.0f)
				continue;
			if (item->item.group_tag == WEAPON_DEFINITION_TAG)
			{
				char const *name = tag_get_name(item->item.index);

				if (mpbots_weapon_value(item->item.index) < 0)
					continue;
				/* (a grenade lying is a weapon tag, walked over for grenades) */
				item_kind = name && strstr(name, "grenade") ? _mpbots_spawn_grenades :
					mpbots_weapon_power(item->item.index) ? _mpbots_spawn_power : _mpbots_spawn_weapon;
			}
			else if (item->item.group_tag == EQUIPMENT_DEFINITION_TAG)
			{
				switch (equipment_definition_get(item->item.index)->equipment.powerup_type)
				{
				case _equipment_powerup_overshield: item_kind = _mpbots_spawn_overshield; break;
				case _equipment_powerup_active_camouflage: item_kind = _mpbots_spawn_camouflage; break;
				case _equipment_powerup_health: item_kind = _mpbots_spawn_health; break;
				case _equipment_powerup_grenade: item_kind = _mpbots_spawn_grenades; break;
				default: break;
				}
			}
			if (item_kind == _mpbots_spawn_none)
				continue;
			/* (a collection of several: its best) */
			if (item_kind == _mpbots_spawn_power || item_kind == _mpbots_spawn_overshield ||
				(kind != _mpbots_spawn_power && kind != _mpbots_spawn_overshield && item_kind > kind))
			{
				kind = item_kind;
			}
			if (mpbots_spawns.spawns[spawn].definition_count < MPBOTS_SPAWN_DEFINITIONS)
				mpbots_spawns.spawns[spawn].definitions[mpbots_spawns.spawns[spawn].definition_count++] = item->item.index;
		}
		if (kind == _mpbots_spawn_none)
			continue;
		if (respawn_time == 0)
			respawn_time = collection->spawn_time;
		mpbots_spawns.spawns[spawn].period_ticks = (respawn_time > 0 ? respawn_time : 30) * TICKS_PER_SECOND;
		mpbots_spawns.spawns[spawn].position = equipment->position;
		mpbots_spawns.spawns[spawn].kind = kind;
		mpbots_spawns.spawns[spawn].object_index = NONE;
		mpbots_spawns.spawns[spawn].surface_index = mpbots_surface_below(&equipment->position, &mpbots_spawns.spawns[spawn].ground);
		/* (one lying on something that is not the level - scenery, a
		walkway the level's surfaces do not have, Rat Race's overshield over
		the lower way - is on ground no bot walks to) */
		if (mpbots_spawns.spawns[spawn].surface_index == NONE ||
			equipment->position.z - mpbots_spawns.spawns[spawn].ground.z > 0.6f)
		{
			platform_log("mpbots: spawn of %s at (%.1f %.1f %.1f) on no ground of the level: left out",
				tag_get_name(mpbots_spawns.spawns[spawn].definitions[0]), equipment->position.x, equipment->position.y,
				equipment->position.z);
			continue;
		}
		mpbots_spawns.count++;
		if (getenv("HALO_MPBOT_NAV_LOG"))
		{
			struct collision_result collision;
			real_point3d from = mpbots_spawns.spawns[spawn].ground;
			real_vector3d up = { 0.0f, 0.0f, 2.0f };
			long surface_index = mpbots_spawns.spawns[spawn].surface_index;

			from.z += 0.05f;
			platform_log("mpbots: spawn at (%.2f %.2f %.2f) ground z %.2f surface %ld walkable %d region %ld, room above %.2f",
				equipment->position.x, equipment->position.y, equipment->position.z, mpbots_spawns.spawns[spawn].ground.z,
				surface_index, surface_index < global_structure_bsp_get()->pathfinding_surfaces.count ?
					(int)TEST_FLAG(((byte *)xbox_pointer(global_structure_bsp_get()->pathfinding_surfaces.address))[surface_index], MPBOTS_PATHFINDING_WALKABLE_BIT) : -1,
				ai_nav_region(surface_index),
				collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_back_facing_surfaces_bit), &from, &up, NONE, &collision) ? collision.point.z - from.z : 2.0f);
		}
		platform_log("mpbots: spawn %ld: %s%s at (%.1f %.1f %.1f) every %ld s", spawn + 1,
			tag_get_name(mpbots_spawns.spawns[spawn].definitions[0]), mpbots_spawns.spawns[spawn].definition_count > 1 ? " (and others)" : "",
			equipment->position.x, equipment->position.y, equipment->position.z,
			mpbots_spawns.spawns[spawn].period_ticks / TICKS_PER_SECOND);
	}
}

/* port: the item lying at each spawn found again (once a second, with the
powerups): one of its collection's, on the map (no one's), within a unit */
static void mpbots_spawns_find(void)
{
	struct object_iterator iterator;
	long spawn, now = game_time_get();

	if (!mpbots_spawns.prepared || mpbots_spawns.map_generation != mpbots_map_generation)
		mpbots_spawns_prepare();
	for (spawn = 0; spawn < mpbots_spawns.count; spawn++)
	{
		long object_index = mpbots_spawns.spawns[spawn].object_index;
		struct object_datum *object = object_index != NONE ?
			object_try_and_get_and_verify_type(object_index, _object_mask_weapon | _object_mask_equipment) : NULL;

		if (!object || object->object.parent_object_index != NONE ||
			mpbots_distance3d(&object->object.position, &mpbots_spawns.spawns[spawn].position) > 1.0f)
		{
			mpbots_spawns.spawns[spawn].object_index = NONE;
		}
	}
	object_iterator_new(&iterator, _object_mask_weapon | _object_mask_equipment, 0);
	while (object_iterator_next(&iterator))
	{
		struct item_datum *item = item_get(iterator.index);

		if (item->object.parent_object_index != NONE || TEST_FLAG(item->item.flags, _item_attached_to_unit_bit))
			continue;
		for (spawn = 0; spawn < mpbots_spawns.count; spawn++)
		{
			long definition;

			if (mpbots_spawns.spawns[spawn].object_index != NONE ||
				mpbots_distance3d(&item->object.position, &mpbots_spawns.spawns[spawn].position) > 1.0f)
			{
				continue;
			}
			for (definition = 0; definition < mpbots_spawns.spawns[spawn].definition_count; definition++)
			{
				if (mpbots_spawns.spawns[spawn].definitions[definition] == item->definition_index)
					break;
			}
			if (definition < mpbots_spawns.spawns[spawn].definition_count)
			{
				mpbots_spawns.spawns[spawn].object_index = iterator.index;
				mpbots_spawns.spawns[spawn].present_tick = now;
				break;
			}
		}
	}
}

/* port: the item lying at a spawn now (the one found this second, still
there: no one's, not moved off; NONE for none) */
static long mpbots_spawn_object(long spawn)
{
	long object_index = mpbots_spawns.spawns[spawn].object_index;
	struct object_datum *object;

	if (object_index == NONE)
		return NONE;
	object = object_try_and_get_and_verify_type(object_index, _object_mask_weapon | _object_mask_equipment);
	if (!object || object->object.parent_object_index != NONE ||
		mpbots_distance3d(&object->object.position, &mpbots_spawns.spawns[spawn].position) > 1.0f)
	{
		mpbots_spawns.spawns[spawn].object_index = NONE;
		return NONE;
	}
	return object_index;
}

/* port: the tick a spawn's next item comes (game_engine_update_item_spawn:
the next multiple of its period) */
static long mpbots_spawn_next_tick(long spawn, long now)
{
	long period = mpbots_spawns.spawns[spawn].period_ticks;

	return (now / period + 1) * period;
}

static void mpbots_powerups_find(void)
{
	struct object_iterator iterator;
	long now = game_time_get();

	if (mpbots_powerups.map_generation == mpbots_map_generation && mpbots_powerups.found_tick != NONE &&
		now >= mpbots_powerups.found_tick && now - mpbots_powerups.found_tick < TICKS_PER_SECOND)
	{
		return;
	}
	mpbots_powerups.map_generation = mpbots_map_generation;
	mpbots_powerups.found_tick = now;
	mpbots_powerups.count = 0;
	object_iterator_new(&iterator, _object_mask_equipment, 0);
	while (object_iterator_next(&iterator) && mpbots_powerups.count < MPBOTS_MAXIMUM_POWERUPS)
	{
		struct item_datum *item = item_get(iterator.index);
		short kind;

		if (item->object.parent_object_index != NONE || !TEST_FLAG(item->object.flags, _object_connected_to_map_bit) ||
			TEST_FLAG(item->item.flags, _item_attached_to_unit_bit))
		{
			continue;
		}
		kind = mpbots_powerup_kind(item->definition_index);
		if (kind == _mpbots_powerup_none)
			continue;
		mpbots_powerups.items[mpbots_powerups.count].object_index = iterator.index;
		mpbots_powerups.items[mpbots_powerups.count].kind = kind;
		mpbots_powerups.items[mpbots_powerups.count].position = item->object.position;
		mpbots_powerups.items[mpbots_powerups.count].surface_index = mpbots_surface_below(&item->object.position, NULL);
		mpbots_powerups.count++;
	}
	/* (and the turrets: none on a stock map, whose bots never look again) */
	{
		long previous_count = mpbots_globals.turret_count;

		mpbots_globals.turret_count = 0;
		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while (object_iterator_next(&iterator) && mpbots_globals.turret_count < MPBOTS_MAXIMUM_TURRETS)
		{
			if (mpbots_turret_seat(iterator.index) == NONE)
				continue;
			/* (debug.txt: each turret, as the count changes) */
			if (mpbots_globals.turret_count >= previous_count)
			{
				struct object_datum *turret = object_get(iterator.index);

				platform_log("mpbots: a turret, %s at (%.1f %.1f %.1f), seat %d", tag_get_name(turret->definition_index),
					turret->object.position.x, turret->object.position.y, turret->object.position.z,
					(int)mpbots_turret_seat(iterator.index));
			}
			mpbots_globals.turret_indices[mpbots_globals.turret_count++] = iterator.index;
		}
	}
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
closed there too (mpbots_paths_close_object, ai_nav_close_for_vehicles),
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

#ifdef HALO_HALO2
		/* (port, Halo 3 mode: a Halo 3 level's instanced geometry, its surfaces tested as the level
		was made, is not learnt; and a full list learns nothing more - h3_ai.h) */
		if (halo3_mode_active() && h3_ai_nav_object_tested(object->definition_index))
			continue;
		if (halo3_mode_active() && mpbots_paths.learned_count >= (long)NUMBEROF(mpbots_paths.learned) && h3_ai_nav_learn_full_stops())
			break;
		/* (a Halo 2 level's own pieces - its railings, panes and trims are
		scenery here - are never learnt: one beside a walkway closed the
		walkway, h2_bots.c) */
		if (h2_bots_level_piece(iterator.index))
			continue;
#endif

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

static boolean mpbots_vehicle_near(real_point3d const *position, real margin);

/* port: the way off a closed surface turned, by eighths of a turn, when a
wall or a vehicle stands right before it (less than a unit at the chest);
kept when it is open, or nothing nearer is. Walking it into a wall, a bot
between Sidewinder's blast door and a Warthog stood there a whole game.
Only beside a vehicle (mpbots_search_ask): turned anywhere, Prisoner's bots
stuck twice as often */
static void mpbots_escape_unblocked(long unit_index, real_point3d const *position, real *direction)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit);
	struct collision_result collision;
	real_point3d chest = *position;
	long turn;

	chest.z += 0.4f;
	for (turn = 0; turn < 8; turn++)
	{
		real angle = *direction + (real)((turn + 1) / 2) * (turn & 1 ? 1.0f : -1.0f) * MPBOTS_PI * 0.25f;
		real_vector3d vector = { (real)cos(angle) * 0.8f, (real)sin(angle) * 0.8f, 0.0f };

		if (!collision_test_vector(flags, &chest, &vector, unit_index, &collision))
		{
			*direction = angle;
			return;
		}
	}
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
		if (mpbots_tracing())
		{
			platform_log("mpbots: trace ladder at (%.1f %.1f) z %.1f to %.1f normal (%.2f %.2f): foot %s (%.1f %.1f %.1f), "
				"landing %s (%.1f %.1f %.1f)", pieces[index].middle.x, pieces[index].middle.y, pieces[index].low,
				pieces[index].high, pieces[index].normal.i, pieces[index].normal.j, foot_surface != NONE ? "yes" : "no",
				foot.x, foot.y, foot.z, landing_surface != NONE ? "yes" : "no", landing.x, landing.y, landing.z);
		}
		if (foot_surface == NONE || landing_surface == NONE)
			continue;
		/* (no shortcut: mpbots_shortcut_weigh takes teleporters alone) */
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

#ifdef HALO_HALO2
/* port: a Halo 3 level's lifts, among the teleporters as the ladders are: a
column that carries a biped up (halo2/h2_phantoms.c: Blackout's, the only way
onto its north tower's floors, which the bots never came to). Its foot is the
ground under the column; its landing the highest floor beside the column's top
that nothing stands before (looked for round about it, nearer first). A bot
walks to the foot, keeps to the column's middle while it rises, and steps off
to the landing once over it (mpbots_follow_path's ladder part). */
long h2_phantoms_lift_slots(void);
boolean h2_phantoms_lift_get(long slot, real_point3d *bottom, real_point3d *top);

static void mpbots_prepare_lifts(void)
{
	long slots, slot;

	if (!halo3_mode_active())
		return;
	slots = h2_phantoms_lift_slots();
	for (slot = 0; slot < slots && mpbots_globals.teleporter_count < MPBOTS_MAXIMUM_TELEPORTERS; slot++)
	{
		long teleporter = mpbots_globals.teleporter_count;
		real_point3d bottom, top, foot, landing = { 0.0f, 0.0f, 0.0f }, point;
		long foot_surface, landing_surface = NONE, turn;
		real reach;

		if (!h2_phantoms_lift_get(slot, &bottom, &top) || top.z - bottom.z < 1.5f)
			continue;
		point = bottom;
		point.z += 0.5f;
		foot_surface = mpbots_surface_below(&point, &foot);
		for (reach = 0.6f; reach < 3.1f && foot_surface != NONE; reach += 0.4f)
		{
			for (turn = 0; turn < 16; turn++)
			{
				struct collision_result collision;
				real_point3d from, ground;
				real_vector3d across;
				long surface;

				point.x = top.x + (real)cos((real)turn * 0.3927f) * reach;
				point.y = top.y + (real)sin((real)turn * 0.3927f) * reach;
				point.z = top.z + 0.5f;
				surface = mpbots_surface_below(&point, &ground);
				if (surface == NONE || ground.z > top.z + 0.3f || ground.z < top.z - 2.5f || ground.z < foot.z + 1.5f ||
					(landing_surface != NONE && ground.z < landing.z + 0.3f))
				{
					continue;
				}
				/* (nothing between the column and the place, at a biped's chest over it) */
				from.x = top.x;
				from.y = top.y;
				from.z = ground.z + 0.5f;
				across.i = ground.x - from.x;
				across.j = ground.y - from.y;
				across.k = 0.0f;
				if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_back_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
					FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit), &from, &across, NONE,
					&collision))
				{
					continue;
				}
				landing_surface = surface;
				landing = ground;
			}
		}
		platform_log("mpbots: lift from (%.1f %.1f %.1f) up to (%.1f %.1f %.1f): foot %s (%.1f %.1f %.1f), landing %s (%.1f %.1f %.1f)",
			bottom.x, bottom.y, bottom.z, top.x, top.y, top.z, foot_surface != NONE ? "yes" : "no", foot.x, foot.y, foot.z,
			landing_surface != NONE ? "yes" : "no", landing.x, landing.y, landing.z);
		if (foot_surface == NONE || landing_surface == NONE)
			continue;
		csmemset(&mpbots_globals.teleporters[teleporter], 0, sizeof(mpbots_globals.teleporters[teleporter]));
		mpbots_globals.teleporters[teleporter].exit_surface_index = NONE;
		mpbots_globals.teleporters[teleporter].entrance = foot;
		mpbots_globals.teleporters[teleporter].entrance_surface_index = foot_surface;
		mpbots_globals.teleporters[teleporter].exit = landing;
		mpbots_globals.teleporters[teleporter].ladder = TRUE;
		mpbots_globals.teleporters[teleporter].lift = TRUE;
		mpbots_globals.teleporters[teleporter].top_z = MIN(top.z, landing.z + 0.5f);
		mpbots_globals.teleporter_count++;
		mpbots_globals.ladder_count++;
		mpbots_globals.lift_count++;
	}
}
#endif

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
	/* port: the map's weapons known at once (debug.txt names its precision
	weapons: mpbots_weapon_precision), half the table at most (a vehicle's gun
	is a weapon too) */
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
	a source alone, its target no entrance. Each logged, a shortcut's
	exit's ground with it) */
	mpbots_globals.teleporter_count = 0;
	mpbots_globals.teleporter_shortcuts = 0;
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
		if (mpbots_globals.teleporters[teleporter].exit_surface_index != NONE)
			mpbots_globals.teleporter_shortcuts++;
		platform_log("mpbots: teleporter %ld at (%.1f %.1f %.1f) to (%.1f %.1f %.1f) channel %d, %.0f units%s%s",
			teleporter + 1, source->position.x, source->position.y, source->position.z,
			mpbots_globals.teleporters[teleporter].exit.x, mpbots_globals.teleporters[teleporter].exit.y,
			mpbots_globals.teleporters[teleporter].exit.z, (int)source->team_index,
			(double)mpbots_distance3d(&source->position, &mpbots_globals.teleporters[teleporter].exit),
			exits > 1 ? " (the first of the channel's exits, as the game sends a player)" : "",
			mpbots_globals.teleporters[teleporter].exit_surface_index == NONE ? " (its exit on no ground: no shortcut)" : "");
	}
	for (index = 0; index < scenario->players.count; index += 2)
	{
		struct player_starting_location *location =
			TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);

		mpbots_add_roam_point(&location->position);
	}
	/* (debug: HALO_MPBOT_TRACE, the map's starting locations and netgame
	flags) */
	if (mpbots_tracing())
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
					if (mpbots_tracing())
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
#ifdef HALO_HALO2
			mpbots_prepare_lifts();
#endif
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
			platform_log("mpbots: %ld climbable surfaces of %ld, %ld ladders%s", mpbots_globals.climbable_surfaces,
				(long)bsp->surfaces.count, mpbots_globals.ladder_count, mpbots_globals.lift_count ? " (lifts among them)" : "");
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
#ifdef HALO_HALO2
	mpbots_skill_kept = NONE;
#endif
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
	mpbots_globals.steps_moved_in = 0;
	mpbots_globals.steps_held = 0;
	mpbots_globals.flag_grabs = 0;
	mpbots_globals.ball_grabs = 0;
	mpbots_globals.stand_visits = 0;
	csmemset(mpbots_profile.part_us, 0, sizeof(mpbots_profile.part_us));
	mpbots_profile.below_rays = 0;
	mpbots_profile.sight_rays = 0;
	mpbots_profile.below_us = 0;
	mpbots_profile.sight_us = 0;
	mpbots_profile.nav_us_most = 0;
	mpbots_profile.nav_steps = mpbots_profile.nav_steps_over_100 = mpbots_profile.nav_steps_over_200 = 0;
	/* (the first line a minute into the game) */
	mpbots_globals.last_report_tick = 0;
	mpbots_globals.vehicle_entries = 0;
	csmemset(mpbots_globals.vehicle_entries_by_seat, 0, sizeof(mpbots_globals.vehicle_entries_by_seat));
	csmemset(mpbots_globals.vehicle_exits, 0, sizeof(mpbots_globals.vehicle_exits));
	mpbots_globals.vehicle_flips = 0;
	mpbots_globals.driven_distance = 0.0f;
	mpbots_globals.riding_kills[0] = mpbots_globals.riding_kills[1] = 0;
	mpbots_globals.riding_fire_ticks = 0;
	mpbots_globals.driving_searches = 0;
	csmemset(mpbots_globals.vehicle_entries_by_kind, 0, sizeof(mpbots_globals.vehicle_entries_by_kind));
	mpbots_globals.first_entry_tick = 0;
	mpbots_globals.vehicle_take_overs = 0;
	mpbots_globals.vehicle_giveups = 0;
	mpbots_globals.riding_ticks = 0;
	mpbots_globals.last_census_tick = 0;
	mpbots_globals.vehicles_listed = FALSE;
	mpbots_globals.stuck_events = 0;
	mpbots_globals.stuck_low = 0;
	mpbots_globals.stuck_tall = 0;
	mpbots_globals.stuck_clear = 0;
	mpbots_globals.stuck_giveups = 0;
	mpbots_globals.stuck_vehicle = 0;
	mpbots_vehicles_failed_count = 0;
	mpbots_globals.climbable_surfaces = 0;
	mpbots_globals.ladder_count = 0;
	mpbots_globals.lift_count = 0;
	mpbots_globals.ladder_climbs = 0;
	mpbots_globals.ladder_tries = 0;
	mpbots_globals.teleporter_shortcuts = 0;
	mpbots_globals.shortcut_measures = 0;
	mpbots_globals.shortcut_takes = 0;
	csmemset(mpbots_globals.shortcut_through, 0, sizeof(mpbots_globals.shortcut_through));
	mpbots_globals.shortcut_failures = 0;
	mpbots_globals.shortcut_drops = 0;
	csmemset(mpbots_globals.powerups_sought, 0, sizeof(mpbots_globals.powerups_sought));
	csmemset(mpbots_globals.powerups_taken, 0, sizeof(mpbots_globals.powerups_taken));
	mpbots_globals.bodies_restored = 0;
	mpbots_globals.turret_entries = 0;
	mpbots_globals.turret_kills = 0;
	mpbots_globals.turret_fire_ticks = 0;
	mpbots_globals.turret_count = 0;
	csmemset(mpbots_globals.turret_failures, 0, sizeof(mpbots_globals.turret_failures));
	mpbots_globals.turret_failure_skips = 0;
	csmemset(&mpbots_globals.play, 0, sizeof(mpbots_globals.play));
	/* (the skills from this level's difficulty table) */
	mpbots_skills_built = FALSE;
#ifdef HALO_HALO2
	h2_bots_new_map();
#endif
	mpbots_powerups.count = 0;
	mpbots_powerups.found_tick = NONE;
	mpbots_spawns.prepared = FALSE;
	mpbots_spawns.count = 0;
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		mpbots_globals.bots[index].vehicle_index = NONE;
		mpbots_globals.bots[index].vehicle_avoid_index = NONE;
		mpbots_globals.bots[index].ride_vehicle_index = NONE;
	}
	mpbots_helper.helper_us = 0;
	/* port: (the routes, vantage points and roles: mpbots_tactics.h) */
	mpbots_tactics_initialize_for_new_map();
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
	mpbots_tactics_dispose_from_old_map();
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

	path_input_new(&input, search->radius, FALSE, search->unit_index);
	/* (a vehicle to get into: the path goes up to it, not round it) */
	if (search->target_object_index != NONE)
		path_input_set_target_object(&input, search->target_object_index);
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
	ai_nav_helper_thread();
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
#ifdef HALO_CONSOLE_MPBOTS
	/* port: (the game's allocator there, whose free mpbots_console_release
	gives it back with: calloc is the C library's) */
	mpbots_globals.search_slots = (struct mpbots_search *)malloc(MPBOTS_SEARCH_SLOTS * sizeof(struct mpbots_search));
	if (mpbots_globals.search_slots)
		memset(mpbots_globals.search_slots, 0, MPBOTS_SEARCH_SLOTS * sizeof(struct mpbots_search));
#else
	mpbots_globals.search_slots = (struct mpbots_search *)calloc(MPBOTS_SEARCH_SLOTS, sizeof(struct mpbots_search));
#endif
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

#ifdef HALO_CONSOLE_MPBOTS
/* port: the original Xbox lets its bots go when its hosted game ends
(Warthog's game/xbox_bots.c): their searches' memory is freed, and the next
game with bots asks for it again. The searches run in the tick there, so
none is under way. */
void mpbots_console_release(void)
{
	free(mpbots_globals.search_slots);
	mpbots_globals.search_slots = NULL;
	mpbots_helper.started = FALSE;
}
#endif

/* port: (teleporters as shortcuts, below) */
static boolean mpbots_shortcut_same_goal(struct mpbots_bot *bot, real_point3d const *position);
static void mpbots_shortcut_drop(struct mpbots_bot *bot, char const *why);

/* asks for a path from where the bot's unit is to its goal */
static void mpbots_vehicle_forget(struct mpbots_bot *bot);
static void mpbots_vehicle_avoid(struct mpbots_bot *bot, long vehicle_index, long ticks);
static void mpbots_vehicle_avoid(struct mpbots_bot *bot, long vehicle_index, long ticks);
static void mpbots_turret_give_up(struct mpbots_bot *bot, real_point3d const *position, char const *why, real away, boolean note);

/* port: a goal the bot finds no way to (ai_nav.c: no hop joins its
region to the bot's): given up, and not gone for again a while - an item
left be, the game's goals rested from, an enemy's place, a roaming place
(nor any near it) avoided */
static void mpbots_goal_unreachable(struct mpbots_bot *bot, long now)
{
	mpbots_globals.play.goals_unreachable++;
	if (mpbots_tracing())
		platform_log("mpbots: trace bot %ld finds no way to its goal %d at (%.1f %.1f %.1f) region %ld, from (%.1f %.1f %.1f) region %ld",
			(long)(bot - mpbots_globals.bots) + 1, (int)bot->goal_kind, bot->goal_point.x, bot->goal_point.y, bot->goal_point.z,
			ai_nav_region(bot->goal_surface_index), bot->last_position.x, bot->last_position.y, bot->last_position.z,
			ai_nav_region(mpbots_surface_below(&bot->last_position, NULL)));
	switch (bot->goal_kind)
	{
	case _mpbots_goal_item:
		mpbots_item_set_unreachable(bot, bot->item_index);
		break;
	case _mpbots_goal_objective:
		bot->objective_rest_until_tick = now + TICKS_PER_SECOND * 10;
		break;
	case _mpbots_goal_enemy:
		bot->hunt_rest_until_tick = now + TICKS_PER_SECOND * 4;
		break;
	case _mpbots_goal_vehicle:
		if (bot->vehicle_index != NONE)
			mpbots_vehicle_avoid(bot, bot->vehicle_index, TICKS_PER_SECOND * 30);
		mpbots_vehicle_forget(bot);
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
	if (mpbots_tracing())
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
	/* port: a bot driving searches from where its vehicle is, as wide as
	the vehicle, the vehicle the search's own object */
	long vehicle_index = mpbots_unit_vehicle(unit_index);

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
	start_surface_index = vehicle_index != NONE ? vehicle_find_pathfinding_surface_index(vehicle_index, &start) :
		mpbots_unit_surface(unit_index, &start);
	if (start_surface_index == NONE || bot->goal_surface_index == NONE)
		return;
	/* (on a surface closed to the searches, whose way out may be closed
	too: away from what closed it first, a second) */
	if (vehicle_index == NONE && ai_nav_structure(FALSE) && !ai_nav_walkable(start_surface_index, FALSE) &&
		mpbots_paths_escape_direction(&start, &bot->escape_direction))
	{
		/* port: (a vehicle beside it: the way turned when blocked) */
		if (mpbots_vehicle_near(&start, 1.0f))
			mpbots_escape_unblocked(unit_index, &start, &bot->escape_direction);
		bot->escape_until_tick = game_time_get() + TICKS_PER_SECOND;
		bot->path.valid = FALSE;
		bot->path_tick = game_time_get();
		return;
	}
	/* port: a goal in another region: the way there by the hops, the first
	hop's entrance searched for (none: the goal given up); not while a
	teleporter shortcut is under way (its goal is in the bot's region) */
	if (vehicle_index == NONE && bot->shortcut_phase == _mpbots_shortcut_none && !bot->via_teleporter &&
		!mpbots_hop_choose(bot, start_surface_index, &start))
	{
		return;
	}
	if (vehicle_index != NONE)
		bot->hop_index = NONE;
	bot->search_slot = (long)(search - mpbots_globals.search_slots);
	search->bot_index = (long)(bot - mpbots_globals.bots);
	search->unit_index = vehicle_index != NONE ? vehicle_index : unit_index;
	search->radius = vehicle_index != NONE ? mpbots_vehicle_path_radius(vehicle_index) : MPBOTS_PATH_RADIUS;
	search->target_object_index = bot->goal_kind == _mpbots_goal_vehicle ? bot->vehicle_index : NONE;
	search->start_point = start;
	search->start_surface_index = start_surface_index;
	search->goal_point = bot->goal_point;
	search->goal_surface_index = bot->goal_surface_index;
	search->purpose = _mpbots_search_for_path;
	/* port: a teleporter as a shortcut (mpbots_shortcut_weigh), for this goal
	on foot alone: the walk from its exit to the goal measured (the bot
	walks its path meanwhile), then the bot's path to its entrance */
	if (bot->shortcut_phase != _mpbots_shortcut_none &&
		(vehicle_index != NONE || !mpbots_shortcut_same_goal(bot, &start)))
	{
		mpbots_shortcut_drop(bot, vehicle_index != NONE ? "riding" : "another goal");
	}
	if (bot->shortcut_phase == _mpbots_shortcut_measuring)
	{
		search->purpose = _mpbots_search_for_exit;
		search->start_point = mpbots_globals.teleporters[bot->shortcut_index].exit_ground;
		search->start_surface_index = mpbots_globals.teleporters[bot->shortcut_index].exit_surface_index;
	}
	else if (bot->shortcut_phase == _mpbots_shortcut_going)
	{
		search->purpose = _mpbots_search_for_entrance;
		search->goal_point = mpbots_globals.teleporters[bot->shortcut_index].entrance;
		search->goal_surface_index = mpbots_globals.teleporters[bot->shortcut_index].entrance_surface_index;
	}
	/* port: to the hop's entrance (ai_nav.c) */
	else if (bot->hop_index != NONE && ai_nav_hop_get(bot->hop_index))
	{
		search->purpose = _mpbots_search_for_hop;
		search->goal_point = ai_nav_hop_get(bot->hop_index)->entrance;
		search->goal_surface_index = ai_nav_hop_get(bot->hop_index)->entrance_surface_index;
	}
	/* port: Bot routes Lanes or Mixed (mpbots_routes.c): on foot, to the
	waypoint of the bot's lane on its way */
	else if (vehicle_index == NONE && (bot->goal_kind == _mpbots_goal_objective || bot->goal_kind == _mpbots_goal_roam ||
		bot->goal_kind == _mpbots_goal_enemy))
	{
		mpbots_routes_search_goal(search->bot_index, &start, &search->goal_point, &search->goal_surface_index);
	}
#ifdef HALO_HALO2
	/* port: (Halo 3 mode, a level with added floors) a goal far along the floors: to a way-point on the way */
	search->guided = FALSE;
	if (vehicle_index == NONE && halo3_mode_active() && bot->guide_surface == bot->goal_surface_index + 1 &&
		(search->purpose == _mpbots_search_for_path || search->purpose == _mpbots_search_for_hop))
	{
		real_point3d way_point;
		long way_surface_index, way_hop_index;

		boolean guided = ai_nav_guide(start_surface_index, search->goal_surface_index, MPBOTS_GUIDE_REACH, game_time_get(),
			&way_point, &way_surface_index, &way_hop_index);

		if (mpbots_tracing())
		{
			platform_log("mpbots: trace bot %ld from s%ld (region %ld) to s%ld (%.1f %.1f %.1f) (region %ld, %s): %s (%.1f %.1f %.1f) s%ld hop %ld",
				(long)(bot - mpbots_globals.bots) + 1, start_surface_index, ai_nav_region(start_surface_index), search->goal_surface_index,
				search->goal_point.x, search->goal_point.y, search->goal_point.z, ai_nav_region(search->goal_surface_index),
				ai_nav_reachable(start_surface_index, search->goal_surface_index, game_time_get()) ? "reachable" : "not reachable",
				guided ? "way-point" : "no way-point", guided ? way_point.x : 0.0f,
				guided ? way_point.y : 0.0f, guided ? way_point.z : 0.0f, guided ? way_surface_index : NONE, guided ? way_hop_index : NONE);
		}
		if (guided && (way_hop_index == NONE || search->purpose == _mpbots_search_for_path))
		{
			search->goal_point = way_point;
			search->goal_surface_index = way_surface_index;
			search->guided = TRUE;
			mpbots_guided_searches++;
			/* (a jump on the way - a ledge into a room whose door is shut: to its take-off, and taken there) */
			if (way_hop_index != NONE)
			{
				bot->hop_index = way_hop_index;
				bot->hop_serial = bot->goal_serial;
				bot->hop_take_tick = 0;
				bot->hop_jump_tick = 0;
				search->purpose = _mpbots_search_for_hop;
				mpbots_guided_hops++;
			}
		}
		/* (no way to the goal over the floors as they are, though the regions - made with the switches' doors open -
		have one: a door a switch opens is shut between. Shut in on the switch's side - a switch it reaches whose door
		opened gives the way -, to the switch, which the bot presses there (devices' stand-in, h3_campaign_devices.inc),
		as a player shut in would) */
		else if (!guided && search->purpose == _mpbots_search_for_path &&
			ai_nav_guide_walk(start_surface_index, search->goal_surface_index, game_time_get()) < 0.0f &&
			ai_nav_reachable(start_surface_index, search->goal_surface_index, game_time_get()))
		{
			real_point3d place, ground, best_ground;
			float at[3];
			long index, best_surface = NONE;
			real best_walk = 0.0f;

			long door;

			for (index = 0; h3_campaign_bot_switch(index, at, &door); index++)
			{
				long surface;
				real walk;

				/* (its door opened gives the way to the goal: not another base's switch) */
				if (!ai_nav_door_opens_way(door, start_surface_index, search->goal_surface_index, game_time_get()))
					continue;
				place.x = at[0], place.y = at[1], place.z = at[2] + 0.5f;
				surface = ai_nav_added_surface(&place, 1.5f, &ground);
				walk = surface != NONE ? ai_nav_guide_walk(start_surface_index, surface, game_time_get()) : -1.0f;
				if (walk >= 0.0f && (best_surface == NONE || walk < best_walk))
				{
					best_surface = surface;
					best_ground = ground;
					best_walk = walk;
				}
			}
			if (best_surface != NONE)
			{
				search->goal_point = best_ground;
				search->goal_surface_index = best_surface;
				search->guided = TRUE;
				mpbots_guided_switches++;
				if (mpbots_tracing())
					platform_log("mpbots: trace bot %ld shut in from its goal: to the switch, pressed from (%.1f %.1f %.1f) s%ld, %.1f on",
						(long)(bot - mpbots_globals.bots) + 1, best_ground.x, best_ground.y, best_ground.z, best_surface, best_walk);
			}
		}
	}
#endif
	search->asked_tick = game_time_get();
	search->goal_serial = bot->goal_serial;
	search->structure = ai_nav_structure(search->radius > MPBOTS_PATH_RADIUS);
	search->found = FALSE;
	mpbots_globals.searches++;
	if (vehicle_index != NONE)
		mpbots_globals.driving_searches++;
	bot->searches++;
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

		/* port: (a ladder no bot got up, tried three times: none; and a
		teleporter that failed bots three times as a shortcut and never sent
		one: mpbots_shortcut_fail) */
		if (mpbots_globals.teleporters[index].ladder && mpbots_globals.teleporters[index].failures >= 3 &&
			!mpbots_globals.teleporters[index].climbs)
		{
			continue;
		}
		if (!mpbots_globals.teleporters[index].ladder && mpbots_globals.teleporters[index].failures >= 3 &&
			!mpbots_globals.teleporters[index].through[_mpbots_through_shortcut] &&
			!mpbots_globals.teleporters[index].through[_mpbots_through_last_way] &&
			!mpbots_globals.teleporters[index].through[_mpbots_through_by_chance])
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
		if (mpbots_tracing())
			platform_log("mpbots: trace bot %ld to the ladder at (%.1f %.1f %.1f), for (%.1f %.1f %.1f)", (long)(bot - mpbots_globals.bots) + 1,
				bot->via_point.x, bot->via_point.y, bot->via_point.z, search->goal_point.x, search->goal_point.y, search->goal_point.z);
	}
	return TRUE;
}

/* ---------- port: teleporters as shortcuts

A goal the walkable surfaces reach was walked to the whole way, through no
teleporter however much shorter it was (Blood Gulch's, from beside each
base's flag out to the middle of the canyon, half the way to the other base;
Battle Creek's between the bases). Now a bot on foot weighs the map's
teleporters as a search to its goal answers: the walk (the search's own, the
surfaces' entry points apart; as near as it came and on in a straight line,
for a search that stopped short) against the way through one - the walk to
its entrance (the same search's, when it came to it; else a straight line,
as short as it can be) and from its exit on to the goal (a straight line
first). The one whose way through is least, 80% of the walk at most and 15
units shorter at least, is weighed again with the walk from its exit
measured: a search from the exit's ground to the goal (the bot walks its
path meanwhile; nothing of it is walked). Still as short, the bot takes it
(an entrance weighed by a straight line, once its first search there says
how far it is, and it is still short enough): its searches go to the
entrance, it walks onto it as onto the last way's (mpbots_search_teleporter:
the path's end, then onto the flag), and goes on from where it comes out
with a new search (no teleporter weighed again for that goal). Not for every
bot, nor every goal: on foot alone (a vehicle does not go through: a driver
drives on, and getting out is the vehicle's to weigh); to the game's
objective, a roaming place or an enemy last seen (an item or a vehicle is
near, and comes first; a fight goes on first, its clock stopped; a bot fresh
from its base with a vehicle near weighs them once its ten fresh seconds are
over, its base's vehicles weighed first); never a defender (mpbots_roles.c: it
keeps about its flag, or its hill), nor a bot on a side lane (mpbots_routes.c:
the lanes spread a team out, the teleporter would gather it again); two bots
at most go for one teleporter at once, and a bot weighs them once a goal,
five seconds apart at least. A teleporter that fails a bot - it stood on the
entrance two seconds and was not sent (another player on the exit blocks it:
game_engine.c), or did not come to it in time (the walk there at a slow
pace, and eight seconds), or its search finds no way to the entrance
(Damnation's upper one, from below) - is left be thirty seconds by every
bot, and one that failed three times and never sent a bot, for the map (the
last way too, as a ladder no bot got up). debug.txt has the map's
teleporters, each shortcut taken, each bot sent and each failure, and each
minute's census in the moves line and the teleporters line (each
teleporter's bots sent, by how they came to it: a shortcut, the last way, or
by chance) */

/* whether bots take teleporters as shortcuts (HALO_MPBOT_SHORTCUTS=0: never,
the bots as before, for a comparison) */
static boolean mpbots_shortcuts_enabled(void)
{
	static int enabled = -1;

	if (enabled < 0)
	{
		char const *setting = getenv("HALO_MPBOT_SHORTCUTS");

		enabled = setting && setting[0] && !atoi(setting) ? 0 : 1;
	}
	return enabled != 0;
}

/* the goals a shortcut is taken to: the game's objective (a vantage point
too), a roaming place, an enemy last seen */
static boolean mpbots_shortcut_goal_kind(struct mpbots_bot const *bot)
{
	return bot->goal_kind == _mpbots_goal_objective || bot->goal_kind == _mpbots_goal_roam ||
		bot->goal_kind == _mpbots_goal_enemy;
}

/* whether the way through (to the entrance and from the exit) is short
enough against the walk */
static boolean mpbots_shortcut_pays(real walk, real through)
{
	return through <= walk * MPBOTS_SHORTCUT_SHARE && walk - through >= MPBOTS_SHORTCUT_GAIN;
}

/* whether the bot's goal is still the one its shortcut was taken for: the
same, or one of the kinds a shortcut is taken to that moved a little (an
enemy last seen further on, the ball's carrier, another roaming place
beside it), or moved further and the teleporter still clearly short of the
way there in straight lines (the walk there as short as it can be: the
enemy chased on through it); the shortcut then for it */
static boolean mpbots_shortcut_same_goal(struct mpbots_bot *bot, real_point3d const *position)
{
	real_point3d const *entrance = &mpbots_globals.teleporters[bot->shortcut_index].entrance;
	real_point3d const *exit = &mpbots_globals.teleporters[bot->shortcut_index].exit_ground;

	if (!mpbots_shortcut_goal_kind(bot))
		return FALSE;
	if (bot->goal_serial == bot->shortcut_serial)
		return TRUE;
	if (mpbots_distance3d(&bot->goal_point, &bot->shortcut_goal) > 8.0f &&
		!mpbots_shortcut_pays(mpbots_distance3d(position, &bot->goal_point),
			mpbots_distance3d(position, entrance) + mpbots_distance3d(exit, &bot->goal_point)))
	{
		return FALSE;
	}
	bot->shortcut_serial = bot->goal_serial;
	bot->shortcut_goal = bot->goal_point;
	return TRUE;
}

/* (debug: HALO_MPBOT_SHORTCUT_LOG) a goal's kind */
static char const *mpbots_goal_kind_name(short kind)
{
	return kind == _mpbots_goal_objective ? " (objective)" : kind == _mpbots_goal_roam ? " (roaming)" :
		kind == _mpbots_goal_enemy ? " (an enemy)" : "";
}

/* the times a teleporter sent a bot, however it came to it */
static long mpbots_teleporter_sent(long index)
{
	long kind, sent = 0;

	for (kind = 0; kind < NUMBER_OF_BOTS_THROUGH; kind++)
		sent += mpbots_globals.teleporters[index].through[kind];
	return sent;
}

/* whether a teleporter is one to go for as a shortcut now: a teleporter
(not a ladder) whose exit is on the level's ground, not left be */
static boolean mpbots_shortcut_usable(long index, long now)
{
	return !mpbots_globals.teleporters[index].ladder && mpbots_globals.teleporters[index].exit_surface_index != NONE &&
		now >= mpbots_globals.teleporters[index].rest_until_tick &&
		!(mpbots_globals.teleporters[index].failures >= 3 && !mpbots_teleporter_sent(index));
}

/* the bots going for a teleporter as a shortcut (or weighing it), but one */
static long mpbots_shortcut_claimers(long index, struct mpbots_bot const *except)
{
	long bot_index, count = 0;

	for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
	{
		struct mpbots_bot const *other = &mpbots_globals.bots[bot_index];

		if (other != except && other->player_index != NONE && other->shortcut_phase != _mpbots_shortcut_none &&
			other->shortcut_index == index)
		{
			count++;
		}
	}
	return count;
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

/* the shortcut let go (another goal, riding, another teleporter, its
searches to the entrance unanswered): the bot's path to its goal again, the
teleporters not weighed again for this goal */
static void mpbots_shortcut_drop(struct mpbots_bot *bot, char const *why)
{
	if (bot->shortcut_phase == _mpbots_shortcut_none)
		return;
	if (bot->shortcut_phase == _mpbots_shortcut_going && bot->shortcut_entrance_known)
	{
		mpbots_globals.shortcut_drops++;
		platform_log("mpbots: bot %ld off teleporter %ld (%s) after %.0f s", (long)(bot - mpbots_globals.bots) + 1,
			bot->shortcut_index + 1, why, (double)(game_time_get() - bot->shortcut_tick) / TICKS_PER_SECOND);
	}
	if (bot->shortcut_phase == _mpbots_shortcut_going)
	{
		if (bot->via_teleporter && bot->via_index == bot->shortcut_index)
			bot->via_teleporter = FALSE;
		bot->path.valid = FALSE;
	}
	bot->shortcut_phase = _mpbots_shortcut_none;
	bot->shortcut_weighed_serial = bot->goal_serial;
}

/* the teleporter failed the bot (not sent from its entrance, or not come to
in time): left be a while by every bot (for the map after three failures,
none sent), the bot on to its goal on foot */
static void mpbots_shortcut_fail(struct mpbots_bot *bot, char const *why, long now)
{
	long index = bot->shortcut_index;

	mpbots_globals.teleporters[index].failures++;
	mpbots_globals.teleporters[index].rest_until_tick = now + TICKS_PER_SECOND * MPBOTS_SHORTCUT_REST_SECONDS;
	mpbots_globals.shortcut_failures++;
	platform_log("mpbots: teleporter %ld failed bot %ld (%s) after %.0f s: left be %s", index + 1,
		(long)(bot - mpbots_globals.bots) + 1, why, (double)(now - bot->shortcut_tick) / TICKS_PER_SECOND,
		mpbots_shortcut_usable(index, mpbots_globals.teleporters[index].rest_until_tick) ? "a while" : "for the map");
	if (bot->via_teleporter && bot->via_index == index)
		bot->via_teleporter = FALSE;
	bot->shortcut_phase = _mpbots_shortcut_none;
	bot->shortcut_weighed_serial = bot->goal_serial;
	bot->path.valid = FALSE;
	bot->path_tick = now - TICKS_PER_SECOND;
}

/* whether bots take vehicles and one a bot may drive is near (25 units:
its base's), not destroyed nor closed to players */
static boolean mpbots_shortcut_vehicle_near(real_point3d const *position)
{
	struct object_iterator iterator;

	if (!mpbots_vehicles_enabled())
		return FALSE;
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while (object_iterator_next(&iterator))
	{
		struct unit_datum *vehicle = unit_get(iterator.index);

		if (!TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) &&
			!TEST_FLAG(vehicle->unit.flags, _unit_not_enterable_by_player_bit) && mpbots_vehicle_drivable(iterator.index) &&
			mpbots_distance2d(&vehicle->object.position, position) < 25.0f &&
			!(mpbots_vehicle_failed_rule() && mpbots_vehicle_failed(iterator.index, &vehicle->object.position)))
		{
			return TRUE;
		}
	}
	return FALSE;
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

#ifdef HALO_HALO2
	/* (a Halo 2 level: the walk from where the last shortcut landed it measured
	against the walk it had before - the straight line from a drop's landing
	says nothing of the floors between, and a bot under its goal's floor
	walked back up to the same drop and took it again) */
	if (bot->h2_hop_tried && bot->hop_index == NONE && search->purpose == _mpbots_search_for_path &&
		search->radius <= MPBOTS_PATH_RADIUS && mpbots_distance3d(&search->goal_point, &bot->goal_point) <= 0.5f)
	{
		if (mpbots_distance3d(&search->goal_point, &bot->h2_hop_tried_goal) < 2.0f &&
			h2_bots_shortcut_no_gain(bot->h2_hop_tried_walk,
				mpbots_search_walk(state, search->goal_surface_index, &search->goal_point)))
		{
			long slot, oldest = 0;

			for (slot = 0; slot < (long)NUMBEROF(bot->h2_hop_no_gain); slot++)
			{
				if (bot->h2_hop_no_gain_tick[slot] < bot->h2_hop_no_gain_tick[oldest])
					oldest = slot;
			}
			bot->h2_hop_no_gain[oldest] = bot->h2_hop_tried;
			bot->h2_hop_no_gain_tick[oldest] = now;
		}
		bot->h2_hop_tried = 0;
	}
#endif
	if (bot->jump_weighed_serial == bot->goal_serial || region == NONE || bot->hop_index != NONE ||
		search->purpose != _mpbots_search_for_path || search->radius > MPBOTS_PATH_RADIUS ||
		mpbots_distance3d(&search->goal_point, &bot->goal_point) > 0.5f ||
		(bot->goal_kind != _mpbots_goal_objective && bot->goal_kind != _mpbots_goal_roam && bot->goal_kind != _mpbots_goal_enemy &&
			bot->goal_kind != _mpbots_goal_item))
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
#ifdef HALO_HALO2
		{
			long slot;

			for (slot = 0; slot < (long)NUMBEROF(bot->h2_hop_no_gain); slot++)
			{
				if (bot->h2_hop_no_gain[slot] == hop_index + 1 && bot->h2_hop_no_gain_tick[slot] &&
					h2_bots_shortcut_left(now - bot->h2_hop_no_gain_tick[slot]))
				{
					break;
				}
			}
			if (slot < (long)NUMBEROF(bot->h2_hop_no_gain))
				continue;
		}
#endif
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
#ifdef HALO_HALO2
	bot->h2_hop_tried = best + 1;
	bot->h2_hop_tried_walk = walk;
	bot->h2_hop_tried_goal = search->goal_point;
#endif
	mpbots_globals.play.jump_shortcuts++;
	if (mpbots_tracing())
		platform_log("mpbots: trace bot %ld takes hop %ld (kind %d) as a shortcut: %.0f against the walk %.0f",
			(long)(bot - mpbots_globals.bots) + 1, best, (int)ai_nav_hop_get(best)->kind, (double)best_through, (double)walk);
	/* (its next search to the hop's entrance, at once) */
	bot->path_tick = now - TICKS_PER_SECOND * 4 - 1;
}

/* a search for the bot's path answered: the teleporters weighed against the
walk it found (above), the best one's exit measured next. Its path stands
meanwhile */
static void mpbots_shortcut_weigh(struct mpbots_bot *bot, struct mpbots_search *search, boolean reached)
{
	struct path_state const *state = &search->state_memory;
	long bot_index = (long)(bot - mpbots_globals.bots);
	struct mpbots_tactics_bot const *tactics = &mpbots_tactics_bots[bot_index];
	long now = game_time_get(), index, best = NONE;
	real walk, best_through = REAL_MAX, best_entrance = 0.0f;
	boolean best_known = FALSE;

	if (!mpbots_globals.teleporter_shortcuts || !mpbots_shortcuts_enabled() || bot->shortcut_phase != _mpbots_shortcut_none ||
		search->purpose != _mpbots_search_for_path || search->radius > MPBOTS_PATH_RADIUS || !mpbots_shortcut_goal_kind(bot) ||
		bot->goal_serial == bot->shortcut_weighed_serial || now < bot->shortcut_weigh_tick)
	{
		return;
	}
	/* (the search went to the goal itself, not a lane's waypoint; never a
	defender, nor a bot on a side lane; a bot fresh from its base with a
	vehicle about weighs them once the vehicles are weighed, its base's
	first: mpbots_vehicle_consider, a teleporter beside its flag taken at once
	would leave them all behind - Blood Gulch's) */
	if (mpbots_distance3d(&search->goal_point, &bot->goal_point) > 0.5f || tactics->role == _mpbots_role_defender ||
		(tactics->lane != 0 && !tactics->lane_given_up) ||
		(now - bot->spawn_tick < TICKS_PER_SECOND * MPBOTS_VEHICLE_FRESH_SECONDS && mpbots_shortcut_vehicle_near(&search->start_point)))
	{
		return;
	}
	bot->shortcut_weigh_tick = now + TICKS_PER_SECOND * MPBOTS_SHORTCUT_WEIGH_SECONDS;
	bot->shortcut_weighed_serial = bot->goal_serial;
	/* (the walk: to the goal, else as near as the search came and on in a
	straight line - one stopped short, or out of nodes: Blood Gulch's from
	base to base takes more surfaces than a search holds; a search spent,
	the goal on ground it does not walk to, is the last way's, mpbots_search_
	teleporter) */
	if (reached)
		walk = mpbots_search_walk(state, search->goal_surface_index, &search->goal_point);
	else if ((state->heap_count > 1 || state->node_count >= PATH_NODE_LIST_SIZE) && state->closest_node_index >= 0 &&
		state->closest_node_index < state->node_count)
		walk = state->node_list[state->closest_node_index].path_distance_from_origin + state->closest_distance;
	else
		return;
	if (walk < MPBOTS_SHORTCUT_GAIN * 2.0f)
		return;
	for (index = 0; index < mpbots_globals.teleporter_count; index++)
	{
		real entrance, through;
		boolean known;

		if (!mpbots_shortcut_usable(index, now) || mpbots_shortcut_claimers(index, bot) >= MPBOTS_SHORTCUT_BOTS)
			continue;
		/* (an exit where the bot is: no way on) */
		if (mpbots_distance3d(&mpbots_globals.teleporters[index].exit_ground, &search->start_point) < 8.0f)
			continue;
		entrance = mpbots_search_walk(state, mpbots_globals.teleporters[index].entrance_surface_index,
			&mpbots_globals.teleporters[index].entrance);
		known = entrance >= 0.0f;
		if (!known)
			entrance = mpbots_distance3d(&search->start_point, &mpbots_globals.teleporters[index].entrance);
		through = entrance + mpbots_distance3d(&mpbots_globals.teleporters[index].exit_ground, &search->goal_point);
		/* (debug) HALO_MPBOT_SHORTCUT_LOG=1: each teleporter weighed */
		if (getenv("HALO_MPBOT_SHORTCUT_LOG"))
		{
			platform_log("mpbots: shortcut bot %ld from (%.1f %.1f %.1f) to (%.1f %.1f %.1f)%s: the walk %.0f%s, teleporter %ld "
				"%.0f to it%s and %.0f on: %s", bot_index + 1, search->start_point.x, search->start_point.y,
				search->start_point.z, search->goal_point.x, search->goal_point.y, search->goal_point.z,
				mpbots_goal_kind_name(bot->goal_kind), (double)walk, reached ? "" : " (short)", index + 1, (double)entrance,
				known ? "" : " (straight)", (double)(through - entrance), mpbots_shortcut_pays(walk, through) ? "pays" : "no");
		}
		if (mpbots_shortcut_pays(walk, through) && through < best_through)
		{
			best = index;
			best_through = through;
			best_entrance = entrance;
			best_known = known;
		}
	}
	if (best == NONE)
		return;
	bot->shortcut_phase = _mpbots_shortcut_measuring;
	bot->shortcut_index = best;
	bot->shortcut_serial = bot->goal_serial;
	bot->shortcut_goal = bot->goal_point;
	bot->shortcut_walk = walk;
	bot->shortcut_walk_short = !reached;
	bot->shortcut_entrance = best_entrance;
	bot->shortcut_entrance_known = best_known;
	bot->shortcut_tick = now;
	/* (the measuring search asked next tick; given up if not answered in
	ten seconds) */
	bot->shortcut_deadline_tick = now + TICKS_PER_SECOND * 10;
	bot->path_tick = now - TICKS_PER_SECOND * 4 - 1;
}

/* the shortcut taken: debug.txt's line, and the time it has to come to the
entrance (the walk there at a slow pace, a unit and a half a second, and
eight seconds) */
static void mpbots_shortcut_take(struct mpbots_bot *bot, long now)
{
	bot->shortcut_tick = now;
	bot->shortcut_deadline_tick = now + (long)(TICKS_PER_SECOND * (8.0f + bot->shortcut_entrance / 1.5f));
	mpbots_globals.shortcut_takes++;
	platform_log("mpbots: bot %ld to teleporter %ld for (%.1f %.1f %.1f): %.0f units to it and %.0f from its exit, the walk %.0f%s",
		(long)(bot - mpbots_globals.bots) + 1, bot->shortcut_index + 1, bot->goal_point.x, bot->goal_point.y,
		bot->goal_point.z, (double)bot->shortcut_entrance, (double)bot->shortcut_beyond, (double)bot->shortcut_walk,
		bot->shortcut_walk_short ? " at least" : "");
}

/* the walk from the teleporter's exit to the goal measured: the shortcut
taken when the way through is still short enough */
static void mpbots_shortcut_measured(struct mpbots_bot *bot, struct mpbots_search *search)
{
	struct path_state const *state = &search->state_memory;
	long now = game_time_get();
	real beyond;

	if (bot->shortcut_phase != _mpbots_shortcut_measuring || search->goal_serial != bot->shortcut_serial)
		return;
	mpbots_globals.shortcut_measures++;
	/* (to the goal; a search out of nodes, as near as it came and on in a
	straight line, as the walk it is weighed against was) */
	beyond = state->node_count > 0 ? mpbots_search_walk(state, search->goal_surface_index, &search->goal_point) : -1.0f;
	if (beyond < 0.0f && state->node_count >= PATH_NODE_LIST_SIZE && state->closest_node_index >= 0 &&
		state->closest_node_index < state->node_count)
	{
		beyond = state->node_list[state->closest_node_index].path_distance_from_origin + state->closest_distance;
	}
	/* (debug) HALO_MPBOT_SHORTCUT_LOG=1: the walk from the exit */
	if (getenv("HALO_MPBOT_SHORTCUT_LOG"))
	{
		platform_log("mpbots: shortcut bot %ld from teleporter %ld's exit (%.1f %.1f %.1f) s%ld: %.0f on (nodes %d heap %d closest %.1f)",
			(long)(bot - mpbots_globals.bots) + 1, bot->shortcut_index + 1, search->start_point.x, search->start_point.y,
			search->start_point.z, search->start_surface_index, (double)beyond, (int)state->node_count,
			(int)state->heap_count, (double)state->closest_distance);
	}
	if (beyond < 0.0f || !mpbots_shortcut_pays(bot->shortcut_walk, bot->shortcut_entrance + beyond))
	{
		bot->shortcut_phase = _mpbots_shortcut_none;
		return;
	}
	/* (its searches to the entrance next: the shortcut taken now, or once
	the first says how far the entrance is, when weighed by a straight line) */
	bot->shortcut_phase = _mpbots_shortcut_going;
	bot->shortcut_beyond = beyond;
	bot->shortcut_on_tick = 0;
	bot->path_tick = now - TICKS_PER_SECOND * 4 - 1;
	if (bot->shortcut_entrance_known)
		mpbots_shortcut_take(bot, now);
	else
		bot->shortcut_deadline_tick = now + TICKS_PER_SECOND * 10;
}

/* a search to the teleporter's entrance answered: the walk there, weighed
by a straight line, checked (no longer short enough, the shortcut not taken
after all); TRUE when the path to it (or towards it) stands */
static boolean mpbots_shortcut_entrance_answer(struct mpbots_bot *bot, struct mpbots_search *search, boolean reached)
{
	if (bot->shortcut_phase != _mpbots_shortcut_going || search->goal_serial != bot->shortcut_serial)
		return FALSE;
	/* (the search spent, the entrance not among the surfaces the bot walks
	to: a failure, Damnation's upper one from below; a search that stopped
	short is a way towards it, the next from nearer) */
	if (!reached && search->state_memory.heap_count <= 1 && search->state_memory.node_count < PATH_NODE_LIST_SIZE)
	{
		mpbots_shortcut_fail(bot, "no way to its entrance", game_time_get());
		return FALSE;
	}
	if (!reached)
		return TRUE;
	if (!bot->shortcut_entrance_known)
	{
		real entrance = mpbots_search_walk(&search->state_memory, search->goal_surface_index, &search->goal_point);

		/* (further than the straight line said, and no longer short enough:
		not taken after all) */
		if (!mpbots_shortcut_pays(bot->shortcut_walk, entrance + bot->shortcut_beyond))
		{
			bot->shortcut_phase = _mpbots_shortcut_none;
			return FALSE;
		}
		bot->shortcut_entrance_known = TRUE;
		bot->shortcut_entrance = entrance;
		mpbots_shortcut_take(bot, game_time_get());
	}
	return TRUE;
}

/* the bot moved further than a step at once: sent by a teleporter when it
was at one's entrance and is at its exit (debug.txt's census, by how it came
to it); its shortcut done, or dropped for another teleporter */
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
	if (bot->shortcut_phase == _mpbots_shortcut_going && bot->shortcut_index == index)
		kind = _mpbots_through_shortcut;
	else if (bot->via_teleporter && bot->via_index == index)
		kind = _mpbots_through_last_way;
	else
		kind = _mpbots_through_by_chance;
	mpbots_globals.teleporters[index].through[kind]++;
	mpbots_globals.shortcut_through[kind]++;
	if (kind == _mpbots_through_shortcut)
	{
		platform_log("mpbots: bot %ld through teleporter %ld after %.0f s, to (%.1f %.1f %.1f)", (long)(bot - mpbots_globals.bots) + 1,
			index + 1, (double)(now - bot->shortcut_tick) / TICKS_PER_SECOND, bot->goal_point.x, bot->goal_point.y,
			bot->goal_point.z);
		bot->shortcut_phase = _mpbots_shortcut_none;
		bot->shortcut_weighed_serial = bot->goal_serial;
	}
	else
		mpbots_shortcut_drop(bot, "another teleporter");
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

/* a path's step reached from a place: near it across. port: on a Halo 3 level's added floors, from
further off than a hand's width only when the straight way on to the next step keeps to the floors:
the steps are edges' middles, each one's way to the next inside one surface, but from a step's side
the line to the next ran over the gap beside a ramp's top and off a platform's corner (The Pit's:
the bots ended in the corner under the platform) */
static boolean mpbots_step_reached(real_point3d const *step, real_point3d const *next, real_point3d const *place)
{
	real distance = mpbots_distance2d(step, place);

	if (distance > MPBOTS_STEP_REACHED)
		return FALSE;
	if (next && distance > MPBOTS_STEP_REACHED_NEAR && ai_nav_added_surfaces() && !ai_nav_added_walk_clear(place, next))
	{
		mpbots_globals.steps_held++;
		return FALSE;
	}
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
	struct path_step steps[192];
	short raw_step_count, step, step_count = 0, count = 0;
	boolean steps_finish_path;
	real_point3d endpoint;
	struct path_result result;

	if (!mpbots_path_raw_steps(state, raw_steps, &raw_step_count, &steps_finish_path, &endpoint))
		return FALSE;
	csmemset(&result, 0, sizeof(result));
#ifdef HALO_HALO2
	if (ai_nav_added_surfaces())
	{
		/* (the steps made as they are taken: a path's first four past where the bot stands are all it
		keeps, and each step's places are searches of the added floors - a long way's sixty-four steps
		made whole were most of a search's answer, 0.1 s of a tick on a handheld) */
		short raw_next = 0, margin_end = raw_step_count - (steps_finish_path ? 1 : 0);

		for (step = 0;;)
		{
			/* (the step after this one too: mpbots_step_reached looks one ahead) */
			while (step + 1 >= step_count && raw_next < raw_step_count)
			{
				real_point3d const *from, *to;
				real across;
				long parts, part;

				if (raw_next < margin_end && ai_nav_added_edge_margin(&raw_steps[raw_next].point, MPBOTS_EDGE_MARGIN))
					mpbots_globals.steps_moved_in++;
				from = raw_next ? &raw_steps[raw_next - 1].point : start;
				to = &raw_steps[raw_next].point;
				across = mpbots_distance2d(from, to);
				parts = (long)(across / MPBOTS_EDGE_SPACING);
				for (part = 1; part < parts && step_count < (short)NUMBEROF(steps) - 1; part++)
				{
					real_point3d place, ground, moved;
					real along = (real)part / (real)parts;

					place.x = from->x + (to->x - from->x) * along;
					place.y = from->y + (to->y - from->y) * along;
					place.z = from->z + (to->z - from->z) * along + 0.5f;
					if (ai_nav_added_surface(&place, 1.0f, &ground) == NONE)
						continue;
					moved = ground;
					if (!ai_nav_added_edge_margin(&moved, MPBOTS_EDGE_MARGIN) || mpbots_distance2d(&moved, &ground) < 0.08f)
						continue;
					steps[step_count].surface_index = raw_steps[raw_next].surface_index;
					steps[step_count++].point = moved;
					mpbots_globals.steps_moved_in++;
				}
				if (step_count < (short)NUMBEROF(steps))
					steps[step_count++] = raw_steps[raw_next];
				else
					steps_finish_path = FALSE;
				raw_next++;
			}
			if (step >= step_count || count >= (short)NUMBEROF(result.steps))
				break;
			if (!count && mpbots_step_reached(&steps[step].point, step + 1 < step_count ? &steps[step + 1].point : NULL, start))
			{
				step++;
				continue;
			}
			result.steps[count++] = steps[step++];
		}
	}
	else
#endif
	{
		/* port: (a Halo 3 level's added floors: each step kept in from the floors' open edges first - but
		for the path's own end -, so that a step at a platform's lip beside the bot is not passed over as
		reached: the next one was then walked to in a line from the bot's place, off the platform's side,
		where the floor between is a strip along the lip. And where the straight way from one step to the
		next runs along such an edge - in at a platform's corner, on along its lip -, places on it moved in
		likewise are steps between them) */
		if (ai_nav_added_surfaces())
		{
			for (step = 0; step < raw_step_count - (steps_finish_path ? 1 : 0); step++)
			{
				if (ai_nav_added_edge_margin(&raw_steps[step].point, MPBOTS_EDGE_MARGIN))
					mpbots_globals.steps_moved_in++;
			}
			for (step = 0; step < raw_step_count; step++)
			{
				real_point3d const *from = step ? &raw_steps[step - 1].point : start, *to = &raw_steps[step].point;
				real across = mpbots_distance2d(from, to);
				long parts = (long)(across / MPBOTS_EDGE_SPACING), part;

				for (part = 1; part < parts && step_count < (short)NUMBEROF(steps) - 1; part++)
				{
					real_point3d place, ground, moved;
					real along = (real)part / (real)parts;

					place.x = from->x + (to->x - from->x) * along;
					place.y = from->y + (to->y - from->y) * along;
					place.z = from->z + (to->z - from->z) * along + 0.5f;
					if (ai_nav_added_surface(&place, 1.0f, &ground) == NONE)
						continue;
					moved = ground;
					if (!ai_nav_added_edge_margin(&moved, MPBOTS_EDGE_MARGIN) || mpbots_distance2d(&moved, &ground) < 0.08f)
						continue;
					steps[step_count].surface_index = raw_steps[step].surface_index;
					steps[step_count++].point = moved;
					mpbots_globals.steps_moved_in++;
				}
				if (step_count < (short)NUMBEROF(steps))
					steps[step_count++] = raw_steps[step];
				else
					steps_finish_path = FALSE;
			}
		}
		else
		{
			for (step = 0; step < raw_step_count; step++)
				steps[step_count++] = raw_steps[step];
		}
		for (step = 0; step < step_count && count < (short)NUMBEROF(result.steps); step++)
		{
			if (!count && mpbots_step_reached(&steps[step].point, step + 1 < step_count ? &steps[step + 1].point : NULL, start))
				continue;
			result.steps[count++] = steps[step];
		}
	}
	if (!count)
		return FALSE;
	result.valid = TRUE;
	result.steps_finish_path = steps_finish_path && step >= step_count;
	result.step_count = (char)count;
	result.endpoint.point = endpoint;
	result.endpoint.surface_index = result.steps[count - 1].surface_index;
	*path = result;
	return TRUE;
}

#ifdef HALO_HALO2
/* a Halo 2 level: a path of the search's own steps (each surface's entry
point), each as far on as a biped walks to straight over the ground
(h2_bots_walk_blocked), in place of one whose smoothing made a straight step
of a way that turns between floors; four steps at most, a new search as
they end. TRUE when made */
static boolean mpbots_path_walked(struct path_state *state, long unit_index, real_point3d const *start, struct path_result *path)
{
	struct path_step raw_steps[64];
	short raw_step_count, step = 0, count = 0;
	boolean steps_finish_path;
	real_point3d endpoint;
	real_point3d const *from = start;
	struct path_result result;

	if (!mpbots_path_raw_steps(state, raw_steps, &raw_step_count, &steps_finish_path, &endpoint))
		return FALSE;
	csmemset(&result, 0, sizeof(result));
	while (step < raw_step_count && count < (short)NUMBEROF(result.steps))
	{
		short next = step, ahead;

		for (ahead = step + 1; ahead < raw_step_count && ahead <= step + 12; ahead++)
		{
			if (h2_bots_walk_blocked(unit_index, from, &raw_steps[ahead].point))
				break;
			next = ahead;
		}
		/* (not a first step it stands on already) */
		if (count || next + 1 >= raw_step_count || mpbots_distance2d(&raw_steps[next].point, start) > MPBOTS_STEP_REACHED)
			result.steps[count++] = raw_steps[next];
		from = &raw_steps[next].point;
		step = next + 1;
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
#endif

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
	MPBOTS_PROFILE_ANSWER_BEGIN();

	if (!search->found || state->node_count <= 0)
		return FALSE;
	/* (the search spent: every surface the bot walks to tried, the goal
	not among them) */
	if (!reached && state->heap_count <= 1 && mpbots_search_teleporter(bot, search, path))
		return TRUE;
	if (path_state_build_path(state, path) && path->step_count > 0)
	{
		MPBOTS_PROFILE_ANSWER_STEP(0);
		return TRUE;
	}
	MPBOTS_PROFILE_ANSWER_STEP(0);
	object_index = mpbots_object_at(&search->goal_point);
	if (object_index == NONE)
		object_index = mpbots_object_at(&search->start_point);
	if (object_index != NONE)
	{
		state->input.ignore_target_object_index = object_index;
		csmemset(path, 0, sizeof(*path));
		if (path_state_build_path(state, path) && path->step_count > 0)
		{
			MPBOTS_PROFILE_ANSWER_STEP(1);
			return TRUE;
		}
		MPBOTS_PROFILE_ANSWER_STEP(1);
	}
	/* (something new learnt: a new search, round it; port: not from a
	vehicle's search, whose width, not the scenery, finds no way where a
	biped walks) */
	if (search->radius <= MPBOTS_PATH_RADIUS && mpbots_paths_learn(&search->start_point, &search->goal_point) > 0)
	{
		MPBOTS_PROFILE_ANSWER_STEP(2);
		return FALSE;
	}
	MPBOTS_PROFILE_ANSWER_STEP(2);
#ifdef HALO_HALO2
	/* (port, Halo 3 mode: the search's own steps, unsmoothed - the next surfaces' entry points, a new
	search as they end -, not the smoothing's straight line, which on a Halo 3 level runs through the
	walls between floors of other heights: h3_ai.h) */
	if (halo3_mode_active() && h3_ai_nav_learn_full_stops() && mpbots_path_unsmoothed(state, &search->start_point, path))
	{
		mpbots_globals.search_unavoided++;
		MPBOTS_PROFILE_ANSWER_STEP(3);
		return TRUE;
	}
#endif
	if (!mpbots_build_path_unavoided(state, path))
	{
		MPBOTS_PROFILE_ANSWER_STEP(3);
		return FALSE;
	}
	mpbots_globals.search_unavoided++;
	MPBOTS_PROFILE_ANSWER_STEP(3);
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
	/* port: the walk from a teleporter's exit measured (no path of the
	bot's: mpbots_shortcut_measured) */
	if (alive && search->goal_serial == bot->goal_serial && search->purpose == _mpbots_search_for_exit)
		mpbots_shortcut_measured(bot, search);
	/* port: a path to a teleporter's entrance, the shortcut since dropped:
	none, a new search soon */
	else if (alive && search->goal_serial == bot->goal_serial && search->purpose == _mpbots_search_for_entrance &&
		bot->shortcut_phase != _mpbots_shortcut_going)
	{
		bot->path.valid = FALSE;
		bot->path_tick = game_time_get() - TICKS_PER_SECOND;
	}
	else if (alive && search->goal_serial == bot->goal_serial)
	{
		struct path_state *state = &search->state_memory;
		struct path_result path;
		unsigned long long started = mpbots_time_us();
		boolean reached = state->node_count > 0 &&
			path_node_from_hash_table(state, search->goal_surface_index) != NONE;
		boolean entrance = search->purpose == _mpbots_search_for_entrance;
		boolean to_hop = search->purpose == _mpbots_search_for_hop;

		/* port: (no way to the hop's entrance after all - its surface closed
		to the searches since: the hop failed, the way again next) */
		if (to_hop && !reached && state->heap_count <= 1 && state->node_count < PATH_NODE_LIST_SIZE)
		{
			if (mpbots_tracing())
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

		/* port: (to a teleporter's entrance, the shortcut: the walk there
		checked, or the shortcut dropped and a new search soon) */
		if (entrance && !mpbots_shortcut_entrance_answer(bot, search, reached))
		{
			bot->path.valid = FALSE;
			bot->path_tick = game_time_get() - TICKS_PER_SECOND;
			bot->search_slot = NONE;
			mpbots_search_set_state(search, _mpbots_search_idle);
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
		if (mpbots_search_build(bot, search, reached, &path) ||
			(entrance && mpbots_distance2d(&search->start_point, &search->goal_point) < 1.0f))
		{
			if (mpbots_path_stalls(&path, &search->start_point) &&
				mpbots_path_unsmoothed(&search->state_memory, &search->start_point, &path))
			{
				mpbots_globals.search_unsmoothed++;
			}
#ifdef HALO_HALO2
			/* (a Halo 2 level: a step a biped cannot walk straight - the
			smoothing's line from one floor to another, which the bot walked
			into the wall under its goal's floor and back, over and over:
			the search's own steps instead, mpbots_path_walked) */
			else if (path.valid && search->radius <= MPBOTS_PATH_RADIUS && !bot->via_teleporter)
			{
				real_point3d const *from = &search->start_point;
				short step;

				for (step = 0; step < (short)path.step_count; step++)
				{
					if (h2_bots_walk_blocked(search->unit_index, from, &path.steps[step].point))
						break;
					from = &path.steps[step].point;
				}
				if (step < (short)path.step_count)
				{
					struct path_result walked = path;

					if (mpbots_path_walked(&search->state_memory, search->unit_index, &search->start_point, &walked))
					{
						path = walked;
						mpbots_globals.play.h2_steps_blocked++;
					}
				}
			}
#endif
			/* port: (to a teleporter's entrance, the shortcut: onto it at
			the path's end, as onto the last way's; on it already, onto it) */
			if (entrance && reached)
			{
				bot->via_teleporter = TRUE;
				bot->via_point = search->goal_point;
				bot->via_tick = game_time_get();
				bot->via_index = bot->shortcut_index;
				bot->via_climb_tick = 0;
				bot->via_top_tick = 0;
				bot->via_on_tick = 0;
				bot->via_stepped_off = FALSE;
				bot->via_step_off_until_tick = 0;
			}
			/* port: (a Halo 3 level's added floors: the steps kept in from the floors' open edges - a
			search's steps ran along a platform's lip, and the bot walking them slipped off it; not
			the path's end, which is the goal's own place or a hop's entrance at its edge) */
			if (path.valid && search->radius <= MPBOTS_PATH_RADIUS && ai_nav_added_surfaces())
			{
				long step, last = (long)path.step_count - (path.steps_finish_path ? 1 : 0);

				for (step = 0; step < last; step++)
				{
					if (ai_nav_added_edge_margin(&path.steps[step].point, MPBOTS_EDGE_MARGIN))
						mpbots_globals.steps_moved_in++;
				}
			}
			bot->path = path;
			bot->path.step_index = 0;
			bot->path_failures = 0;
			/* (port: towards a teleporter's entrance it has yet to come to,
			no climbing on to the goal: the next search from nearer) */
			bot->path_short = !reached && !bot->via_teleporter && !entrance && !to_hop;
#ifdef HALO_HALO2
			/* port: (to a way-point: not short of the goal, searched on from the path's end) */
			bot->path_guided = search->guided;
			if (!search->guided && !reached &&
				(search->purpose == _mpbots_search_for_path || search->purpose == _mpbots_search_for_hop))
			{
				bot->guide_surface = bot->goal_surface_index + 1;
			}
			if (search->guided)
			{
				bot->path_short = FALSE;
				mpbots_guided_reached += reached ? 1 : 0;
			}
#endif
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
		/* port: (a lane's waypoint or a vantage point it finds no way to:
		given up, a new search) */
		if (mpbots_tactics_search_answer(search->bot_index, &search->goal_point, reached, state->heap_count <= 1))
			bot->path.valid = FALSE;
		/* port: (a turret it finds no way up to, on a Halo 3 level - Valhalla's on its rock, gone for from the low
		ground south of it: the search's nearest point was under the rock, and bot after bot stood there jumping at
		its face for the 25 s it gives a vehicle: given up at once and left be a while, as a vehicle it gave up on.
		Not a search that ran out of room - far, not shut off) */
		if (bot->goal_kind == _mpbots_goal_vehicle && bot->vehicle_turret && !reached && !bot->via_teleporter &&
			state->heap_count <= 1 && state->node_count < PATH_NODE_LIST_SIZE && halo3_mode_active())
		{
			mpbots_turret_give_up(bot, &search->start_point, "no way up to it",
				mpbots_distance3d(&search->start_point, &search->goal_point), TRUE);
			bot->path.valid = FALSE;
		}
		/* (an item it finds no way to: another, and not this one a while) */
		if (bot->goal_kind == _mpbots_goal_item && !reached && !bot->via_teleporter)
		{
			mpbots_item_set_unreachable(bot, bot->item_index);
			bot->goal_kind = _mpbots_goal_none;
			bot->path.valid = FALSE;
		}
		bot->path_tick = game_time_get();
		/* port: the teleporters weighed against the walk found (a path's
		search alone) */
		if (bot->path.valid)
			mpbots_shortcut_weigh(bot, search, reached);
		/* port: the jumps and drops as shortcuts (no teleporter taken) */
		if (bot->path.valid && reached && bot->shortcut_phase == _mpbots_shortcut_none)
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

/* whether the bot sees the point from its eyes (the AI's sight test) */
static boolean mpbots_line_of_sight(long unit_index, real_point3d const *eye, real_point3d const *point, long target_unit_index)
{
	struct collision_result collision;
	real_vector3d vector;
	unsigned long long started = mpbots_profile.enabled > 0 ? mpbots_time_us() : 0;
	boolean hit;
	long vehicle_index = mpbots_unit_vehicle(unit_index);
	unsigned long flags = _collision_test_for_line_of_sight_flags;

#ifdef HALO_HALO2
	/* (a Halo 2 level's two-sided surfaces stop a shot and the sight with
	it, h2_bots.c) */
	flags = h2_bots_sight_flags(flags);
#endif
	vector.i = point->x - eye->x;
	vector.j = point->y - eye->y;
	vector.k = point->z - eye->z;
	/* port: riding, its own vehicle (a Warthog's gun before its gunner's
	eyes) and the riders in it are no wall: the ray ignores the vehicle, and
	with it everything riding it (object_test_vector) */
	hit = collision_test_vector(flags, eye, &vector,
		vehicle_index != NONE ? vehicle_index : unit_index, &collision);
	if (started)
	{
		mpbots_profile.sight_rays++;
		mpbots_profile.sight_us += mpbots_time_us() - started;
	}
	if (!hit)
		return TRUE;
	/* (the target's vehicle: seen) */
	if (collision.type == _collision_result_object && target_unit_index != NONE &&
		(collision.object_index == target_unit_index ||
			collision.object_index == object_get(target_unit_index)->object.parent_object_index))
	{
		return TRUE;
	}
	return FALSE;
}

static boolean mpbots_is_enemy(struct player_datum *player, struct player_datum *other)
{
	if (player == other || other->unit_index == NONE)
		return FALSE;
	if (game_engine_has_teams() && player->team_index == other->team_index)
		return FALSE;
#ifdef HALO_HALO2
	/* (Juggernaut on a Halo 2 level: only the juggernaut is anyone's enemy,
	and everyone is his; a kill between the others is a betrayal -
	h2_rules.c, the same rule the game's allegiance test asks) */
	{
		extern boolean h2_rules_juggernaut_allies(short team_a, short team_b);

		if (h2_rules_juggernaut_allies(player->team_index, other->team_index))
			return FALSE;
	}
#endif
	return TRUE;
}

/* the enemy the bot sees best now, NONE for none: of the enemies in its
sight's reach and view, the one of the least score (nearest, most ahead, the
one it fights favoured) a line of sight reaches, the first in the players'
order of those of that score. The enemies are scored first and their lines
of sight cast from the least score up, until one reaches its enemy, which is
the answer: cast in the players' order, as before, every enemy scoring less
than the best seen so far had its line cast, and the best was the same one
(the lines of sight change nothing in the game but the collision tests'
marker stamps). A score that is not a number (none is: the players'
positions are) is compared as before, in the players' order */
struct mpbots_target_candidate
{
	long player_index;
	long unit_index;
	real score;
	real_point3d point;
};

/* an enemy's score as a target (its point the bounding sphere's centre);
FALSE for one out of reach or view, or not an enemy */
static boolean mpbots_target_score(struct mpbots_bot *bot, struct player_datum *player, struct player_datum *other,
	long player_index, real_point3d const *eye, struct mpbots_skill_definition const *skill, boolean hurt,
	real sight_scale, struct mpbots_target_candidate *candidate)
{
	struct object_datum *object;
	struct unit_datum *other_unit;
	real distance, reach, bearing;
	real half_view = 0.5f * skill->field_of_view_degrees * MPBOTS_DEGREES;

	if (!mpbots_is_enemy(player, other))
		return FALSE;
	object = object_get(other->unit_index);
	other_unit = unit_get(other->unit_index);
	if (TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		return FALSE;
	candidate->point = object->object.bounding_sphere_center;
	distance = mpbots_distance3d(eye, &candidate->point);
	/* (port: further through a scope at a vantage point: mpbots_tactics.h) */
	reach = skill->sight_distance * sight_scale;
	/* (active camouflage: seen only close) */
	if (TEST_FLAG(other_unit->unit.flags, _unit_active_camouflaged_bit))
		reach *= 0.3f;
	/* (the one it fights: a little further) */
	if (player_index == bot->target_player_index)
		reach *= 1.25f;
	if (distance > reach)
		return FALSE;
	bearing = (real)fabs(mpbots_angle_difference((real)atan2(candidate->point.y - eye->y, candidate->point.x - eye->x),
		bot->yaw));
	/* (out of view: unless close by, it shot the bot, or it is the one
	the bot fights) */
	if (bearing > half_view && distance > 3.0f && !hurt && player_index != bot->target_player_index)
		return FALSE;
	candidate->player_index = player_index;
	candidate->unit_index = other->unit_index;
	candidate->score = distance + bearing * 4.0f - (player_index == bot->target_player_index ? 6.0f : 0.0f);
	/* port: (the enemy a teammate called out just now: the squad fights
	the same one, mpbots_squads.c) */
	if (mpbots_squads_focus((long)(bot - mpbots_globals.bots), player_index))
		candidate->score -= 3.0f;
	return TRUE;
}

static long mpbots_find_target(struct mpbots_bot *bot, struct player_datum *player, struct unit_datum *unit,
	real_point3d const *eye)
{
	struct mpbots_skill_definition const *skill = mpbots_skill_get(mpbots_globals.skill);
	struct data_iterator iterator;
	struct player_datum *other;
	boolean hurt = game_time_get() - bot->hurt_tick < TICKS_PER_SECOND * 2;
	real sight_scale = mpbots_tactics_sight_scale((long)(bot - mpbots_globals.bots));
	struct mpbots_target_candidate candidates[MPBOTS_MAXIMUM + MAXIMUM_LOCAL_PLAYERS];
	long candidate_count = 0, index;
	boolean ordered = TRUE;

	(void)unit;
	data_iterator_new(&iterator, player_data);
	while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL && ordered)
	{
		if (candidate_count >= (long)NUMBEROF(candidates))
			ordered = FALSE;
		else if (mpbots_target_score(bot, player, other, iterator.datum_index, eye, skill, hurt, sight_scale, &candidates[candidate_count]))
		{
			real score = candidates[candidate_count].score;

			if (score != score)
				ordered = FALSE;
			else if (score < REAL_MAX)
				candidate_count++;
		}
	}
	if (!ordered)
	{
		/* (more enemies than kept, or a score not a number: the players'
		order, each scoring less than the best so far) */
		struct mpbots_target_candidate candidate;
		long best_index = NONE;
		real best_score = REAL_MAX;

		data_iterator_new(&iterator, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (!mpbots_target_score(bot, player, other, iterator.datum_index, eye, skill, hurt, sight_scale, &candidate) ||
				candidate.score >= best_score ||
				!mpbots_line_of_sight(player->unit_index, eye, &candidate.point, candidate.unit_index))
			{
				continue;
			}
			best_score = candidate.score;
			best_index = candidate.player_index;
		}
		return best_index;
	}
	while (candidate_count > 0)
	{
		long least = 0;

		/* (the least score, the first of it in the players' order) */
		for (index = 1; index < candidate_count; index++)
		{
			if (candidates[index].score < candidates[least].score)
				least = index;
		}
		if (mpbots_line_of_sight(player->unit_index, eye, &candidates[least].point, candidates[least].unit_index))
			return candidates[least].player_index;
		/* (out, the others kept in their order) */
		candidate_count--;
		for (index = least; index < candidate_count; index++)
			candidates[index] = candidates[index + 1];
	}
	return NONE;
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
	bot->item_powerup = _mpbots_powerup_none;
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
/* Halo 2's Assault (a CTF variant: h2_assault.c) is the running game: its
bomb is a flag among the weapons, but it goes to the other team's plate, not
home, and its goals are the game type's own (assault_bot_goals) */
static boolean mpbots_assault_game(void)
{
#ifdef HALO_HALO2
	extern boolean assault_active(void);

	return assault_active();
#else
	return FALSE;
#endif
}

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

/* port: whether the bot goes along with its team's carrier of the enemy
flag (its unit): its squad partner, or one of the two bots of its team on
foot nearest it (mpbots_squads.c; all of them without squads) */
static boolean mpbots_ctf_escorts(struct mpbots_bot *bot, long carrier_unit_index, real_point3d const *position)
{
	struct object_datum *carrier = object_get(carrier_unit_index);
	struct player_datum *player = player_get(bot->player_index);
	real distance = mpbots_distance3d(&carrier->object.position, position);
	long index, nearer = 0;

	if (!game_engine_has_teams() || !mpbots_squads_escorts_limited() ||
		mpbots_squads_partner_of((long)(bot - mpbots_globals.bots), unit_get(carrier_unit_index)->unit.player_index))
	{
		return TRUE;
	}
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		struct mpbots_bot const *other = &mpbots_globals.bots[index];
		struct player_datum *other_player;
		struct object_datum *object;

		if (other == bot || other->player_index == NONE)
			continue;
		other_player = player_try_and_get(other->player_index);
		if (!other_player || other_player->unit_index == NONE || other_player->unit_index == carrier_unit_index ||
			other_player->team_index != player->team_index)
		{
			continue;
		}
		object = object_get(other_player->unit_index);
		if (object->object.parent_object_index == NONE && !TEST_FLAG(object->object.damage_flags, _object_dead_bit) &&
			mpbots_distance3d(&carrier->object.position, &object->object.position) < distance)
		{
			nearer++;
		}
	}
	return nearer < 2;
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

	if (game_engine_get_variant()->game_engine_index != game_engine_ctf || mpbots_assault_game() ||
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
#ifdef HALO_HALO2
		/* (a Halo 2 level's stock CTF: the team's touch does not send its
		dropped flag home, its reset time does; bots stood on it from across
		the map. Guarded by those near, not stood on) */
		if (h2_bots_ctf_flag_stays())
		{
			if (mpbots_distance3d(&flag->object.position, position) > MPBOTS_FLAG_GUARD_REACH)
				continue;
			surface_index = mpbots_surface_below(&flag->object.position, &ground);
			if (surface_index == NONE)
				continue;
			mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
			return TRUE;
		}
#endif
		surface_index = mpbots_surface_below(&flag->object.position, &ground);
		if (surface_index == NONE)
			continue;
		mpbots_set_goal(bot, _mpbots_goal_objective, &flag->object.position, surface_index);
		bot->goal_exact = TRUE;
		return TRUE;
	}
	/* port: the enemy flag carried by a teammate: its squad partner and the
	two bots nearest it go along; the others to their own stand, where the
	capture is made (mpbots_squads.c) */
	if (chase_index == NONE && escort_index != NONE && !mpbots_ctf_escorts(bot, escort_index, position))
	{
		surface_index = mpbots_surface_below(&stand, &ground);
		if (surface_index == NONE)
			return FALSE;
		mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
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

#ifdef HALO_HALO2
/* (a Halo 2 level) whether a ball or flag the bot takes by touch lies loose
within `across` of `point` and `height` above or below it, *where (if
given) where: Oddball's ball; CTF's enemy flag, or its own lying away
from home (its touch sends it back) */
static boolean mpbots_takes_flag_at(struct mpbots_bot const *bot, real_point3d const *point, real across, real height,
	real_point3d *where)
{
	long engine = game_engine_get_variant()->game_engine_index;
	struct player_datum *player = player_get(bot->player_index);
	real_point3d flag, stand;
	short team_index;

	if ((engine != game_engine_oddball && engine != game_engine_ctf) || mpbots_assault_game() ||
		!h2_bots_loose_flag(point, across, height, &team_index, &flag))
	{
		return FALSE;
	}
	if (engine == game_engine_ctf && team_index == player->team_index &&
		(h2_bots_ctf_flag_stays() || !mpbots_ctf_stand(team_index, &stand) || mpbots_distance3d(&flag, &stand) < 1.5f))
	{
		return FALSE;
	}
	if (where)
		*where = flag;
	return TRUE;
}
#endif

/* port: vehicles' seats and the bots going for them */

/* the bot (other than `except`) going for the vehicle's seat (NONE: to right
it), NULL for none */
static struct mpbots_bot *mpbots_seat_claimer(long vehicle_index, short seat_index, struct mpbots_bot const *except)
{
	long index;

	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		struct mpbots_bot *other = &mpbots_globals.bots[index];

		if (other != except && other->player_index != NONE && other->unit_index != NONE &&
			other->vehicle_index == vehicle_index && other->vehicle_seat_index == seat_index)
		{
			return other;
		}
	}
	return NULL;
}

/* a teammate of the player drives the vehicle, or a teammate bot goes for
its driver's seat (*bot_driver: a bot, which waits for those getting in) */
static boolean mpbots_vehicle_friendly_driver(long vehicle_index, struct player_datum *player, boolean *bot_driver)
{
	struct unit_datum *vehicle = unit_get(vehicle_index);
	long player_index = NONE;

	*bot_driver = FALSE;
	if (!game_engine_has_teams())
		return FALSE;
	if (vehicle->unit.driver_object_index != NONE)
		player_index = unit_get(vehicle->unit.driver_object_index)->unit.player_index;
	else
	{
		short seat_index;
		struct unit_definition *definition = unit_definition_get(vehicle->definition_index);

		for (seat_index = 0; seat_index < definition->unit.seats.count && player_index == NONE; seat_index++)
		{
			struct mpbots_bot *claimer;

			if (mpbots_seat_kind(vehicle_index, seat_index) == _mpbots_seat_driver &&
				(claimer = mpbots_seat_claimer(vehicle_index, seat_index, NULL)) != NULL)
			{
				player_index = claimer->player_index;
			}
		}
	}
	if (player_index == NONE || !player_try_and_get(player_index) || player_get(player_index) == player ||
		player_get(player_index)->team_index != player->team_index)
	{
		return FALSE;
	}
	*bot_driver = mpbots_player_is_bot(player_index);
	return TRUE;
}

/* port: a vehicle the bot went for let go (its seat free for another bot) */
static void mpbots_vehicle_forget(struct mpbots_bot *bot)
{
	bot->vehicle_index = NONE;
	bot->vehicle_seat_index = NONE;
	bot->vehicle_flip = FALSE;
	bot->vehicle_turret = FALSE;
	bot->vehicle_presses = 0;
	if (bot->goal_kind == _mpbots_goal_vehicle)
		bot->goal_kind = _mpbots_goal_none;
}

/* port: a vehicle the bot gave up on, not gone for again a while */
static void mpbots_vehicle_avoid(struct mpbots_bot *bot, long vehicle_index, long ticks)
{
	bot->vehicle_avoid_index = vehicle_index;
	bot->vehicle_avoid_until_tick = game_time_get() + ticks;
}

/* port: (a Halo 3 level) a place below a turret where a bot going for it gave
it up, kept a while for every bot: Valhalla's machine gun turret on its rock,
gone for from the low ground south of it, where the way the searches know up
the rock's side is one a Spartan does not climb. Each bot gave it up there by
itself, and the next bot went the same way and jumped at the same rock: five
bots in under seven minutes of a game with 15, each a turn of up to 13 s. The place again
(within 2 units): kept longer; else a free slot, or the one kept least long */
static void mpbots_turret_failure_note(long vehicle_index, real_point3d const *point)
{
	long now = game_time_get();
	long index, slot = 0;

	for (index = 0; index < MPBOTS_TURRET_FAILURES; index++)
	{
		if (mpbots_globals.turret_failures[index].until_tick > now &&
			mpbots_globals.turret_failures[index].vehicle_index == vehicle_index &&
			mpbots_distance2d(&mpbots_globals.turret_failures[index].point, point) < 2.0f)
		{
			slot = index;
			break;
		}
		if (mpbots_globals.turret_failures[index].until_tick < mpbots_globals.turret_failures[slot].until_tick)
			slot = index;
	}
	mpbots_globals.turret_failures[slot].vehicle_index = vehicle_index;
	mpbots_globals.turret_failures[slot].point = *point;
	mpbots_globals.turret_failures[slot].until_tick = now + TICKS_PER_SECOND * MPBOTS_TURRET_FAILURE_SECONDS;
}

/* port: whether a bot at the point is within `reach` of a place below the
turret where one gave it up (on the same ground: within 2 units of its
height; a bot up on the rock is not) */
static boolean mpbots_turret_failure_near(long vehicle_index, real_point3d const *point, real reach)
{
	long now = game_time_get();
	long index;

	for (index = 0; index < MPBOTS_TURRET_FAILURES; index++)
	{
		if (mpbots_globals.turret_failures[index].until_tick > now &&
			mpbots_globals.turret_failures[index].vehicle_index == vehicle_index &&
			mpbots_distance2d(&mpbots_globals.turret_failures[index].point, point) < reach &&
			fabs(mpbots_globals.turret_failures[index].point.z - point->z) < 2.0f)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* port: (a Halo 3 level) a turret given up on the way: left be by this bot a
while, as any vehicle it gave up on, and (`note`: given up below it) the place
noted for the others */
static void mpbots_turret_give_up(struct mpbots_bot *bot, real_point3d const *position, char const *why, real away, boolean note)
{
	struct object_datum *turret = object_try_and_get(bot->vehicle_index);

	mpbots_globals.vehicle_giveups++;
	platform_log("mpbots: bot %ld gave up on %s (%s), %.1f away", (long)(bot - mpbots_globals.bots) + 1,
		turret ? tag_get_name(turret->definition_index) : "a turret", why, away);
	if (note)
		mpbots_turret_failure_note(bot->vehicle_index, position);
	mpbots_vehicle_avoid(bot, bot->vehicle_index, TICKS_PER_SECOND * 30);
	mpbots_vehicle_forget(bot);
}

/* port: going for a vehicle: the goal its seat's entrance (worked out again
once the vehicle has moved), or the vehicle itself to right it; FALSE when
the vehicle is gone, dead or righted (the bot goes for it no more) */
static boolean mpbots_vehicle_goal(struct mpbots_bot *bot, long unit_index)
{
	struct object_datum *vehicle = object_try_and_get_and_verify_type(bot->vehicle_index, _object_mask_vehicle);
	real_point3d point, ground, seat, hint;
	long surface_index;
	boolean driver_is_bot;

	if (!vehicle || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
	{
		mpbots_vehicle_forget(bot);
		return FALSE;
	}
	if (bot->vehicle_flip && vehicle->object.up.k > 0.5f)
	{
		/* (righted: a seat of it looked for at once) */
		mpbots_globals.vehicle_flips++;
		mpbots_vehicle_forget(bot);
		bot->vehicle_check_tick = 0;
		return FALSE;
	}
	/* (its seat taken meanwhile, by a player say, or a Warthog's driver gone
	from beside the seat it went for: another looked for at once) */
	if (!bot->vehicle_flip && (mpbots_seat_occupant(bot->vehicle_index, bot->vehicle_seat_index) != NONE ||
		(mpbots_seat_kind(bot->vehicle_index, bot->vehicle_seat_index) != _mpbots_seat_driver && !bot->vehicle_turret &&
			!mpbots_vehicle_friendly_driver(bot->vehicle_index, player_get(bot->player_index), &driver_is_bot))))
	{
		mpbots_vehicle_forget(bot);
		bot->vehicle_check_tick = 0;
		return FALSE;
	}
	if (bot->goal_kind == _mpbots_goal_vehicle && mpbots_distance3d(&vehicle->object.position, &bot->vehicle_entrance_from) < 0.5f)
		return TRUE;
	if (bot->vehicle_flip)
		bot->vehicle_entrance = vehicle->object.position;
	else if (!unit_get_seat_entrance_point(unit_index, bot->vehicle_index, bot->vehicle_seat_index, &bot->vehicle_entrance,
		&seat, &hint))
	{
		mpbots_vehicle_forget(bot);
		return FALSE;
	}
	bot->vehicle_entrance_from = vehicle->object.position;
	point = bot->vehicle_entrance;
	surface_index = mpbots_surface_below(&point, &ground);
	if (surface_index == NONE)
	{
		mpbots_vehicle_avoid(bot, bot->vehicle_index, TICKS_PER_SECOND * 20);
		mpbots_vehicle_forget(bot);
		return FALSE;
	}
	mpbots_set_goal(bot, _mpbots_goal_vehicle, &ground, surface_index);
	return TRUE;
}

/* port: a powerup to go for - a health pack when the bot's body is hurt
(below its skill's mark: lower in a fight, where only the less hurt of the
skilled leave it for one near; never for an easy bot in a fight), the most
hurt going furthest; an overshield or camouflage near (nearer in a fight,
and in a game with an objective) - the best of those lying on the map
(mpbots_powerups), on ground below it, that no other bot nearer to it goes
for, nor one it found no way to. The one it goes for kept while it lies
there, the bot still wants it (a body not whole for a health pack) and its
time is not up (the walk there and a little); one it stood at two seconds
and did not get (its body whole by then, a pack another took first) left
be a while, as one it finds no way to (mpbots_search_take). TRUE while it
goes for one */
static boolean mpbots_powerup_goal(struct mpbots_bot *bot, struct unit_datum *unit, real_point3d const *position, boolean fighting)
{
	struct mpbots_skill_definition const *skill = mpbots_skill_get(mpbots_globals.skill);
	long now = game_time_get();
	real body = unit->object.body_vitality;
	real heal_below, best_score = REAL_MAX;
	boolean objective_game, holding;
	long index, best = NONE;
	real_point3d ground;
	long surface_index;

	/* (the goal changed under it - a path's end short of it, three times
	stuck, a teleporter's way that went nowhere - the powerup left be a
	while, as one it found no way to: it was gone for every second before) */
	if (bot->powerup_index != NONE &&
		(bot->goal_kind != _mpbots_goal_item || bot->item_index != bot->powerup_index || bot->item_powerup == _mpbots_powerup_none))
	{
		struct object_datum *item = object_try_and_get_and_verify_type(bot->powerup_index, _object_mask_equipment);

		if (item && item->object.parent_object_index == NONE && mpbots_distance3d(&item->object.position, position) > 1.5f)
			mpbots_item_set_unreachable(bot, bot->powerup_index);
		bot->powerup_index = NONE;
	}
	if (bot->goal_kind == _mpbots_goal_item && bot->item_powerup != _mpbots_powerup_none)
	{
		struct item_datum *item = (struct item_datum *)object_try_and_get_and_verify_type(bot->item_index, _object_mask_equipment);
		real distance;

		if (!item || item->object.parent_object_index != NONE)
		{
			/* (gone as the bot stood at it: taken) */
			if (bot->item_last_distance < 1.5f)
				mpbots_globals.powerups_taken[bot->item_powerup]++;
			if (mpbots_tracing())
				platform_log("mpbots: trace bot %ld powerup %d gone, %.1f away, body %.2f", (long)(bot - mpbots_globals.bots) + 1,
					(int)bot->item_powerup, bot->item_last_distance, body);
			bot->goal_kind = _mpbots_goal_none;
			bot->item_powerup = _mpbots_powerup_none;
			return FALSE;
		}
		distance = mpbots_distance3d(&item->object.position, position);
		bot->item_last_distance = distance;
		if (getenv("HALO_MPBOT_POWERUP_LOG") && distance < 2.5f && !(now % 5))
			platform_log("mpbots: powerup bot %ld kind %d at (%.2f %.2f %.2f) item (%.2f %.2f %.2f) %.2f away, goal %d path %d %d/%d",
				(long)(bot - mpbots_globals.bots) + 1, (int)bot->item_powerup, position->x, position->y, position->z,
				item->object.position.x, item->object.position.y, item->object.position.z, distance, (int)bot->goal_kind,
				(int)bot->path.valid, (int)bot->path.step_index, (int)bot->path.step_count);
		if (distance < 0.8f && !bot->item_arrived_tick)
			bot->item_arrived_tick = now;
		if (now < bot->item_deadline_tick && (!bot->item_arrived_tick || now - bot->item_arrived_tick < TICKS_PER_SECOND * 2) &&
			(bot->item_powerup != _mpbots_powerup_health || body < 1.0f))
		{
			return TRUE;
		}
		/* (a health pack's body whole as it stood at it: taken, the pack
		gone the tick after) */
		if (bot->item_powerup == _mpbots_powerup_health && body >= 1.0f && distance < 1.5f)
		{
			mpbots_globals.powerups_taken[_mpbots_powerup_health]++;
			bot->goal_kind = _mpbots_goal_none;
			bot->item_powerup = _mpbots_powerup_none;
			return FALSE;
		}
		if (mpbots_tracing())
			platform_log("mpbots: trace bot %ld powerup %d given up, %.1f away, body %.2f, %s", (long)(bot - mpbots_globals.bots) + 1,
				(int)bot->item_powerup, distance, body, now >= bot->item_deadline_tick ? "late" :
				bot->item_arrived_tick ? "stood at it" : "whole");
		mpbots_item_set_unreachable(bot, bot->item_index);
		bot->goal_kind = _mpbots_goal_none;
		bot->item_powerup = _mpbots_powerup_none;
		return FALSE;
	}
	if (now < bot->powerup_check_tick || mpbots_powerups.count <= 0)
		return FALSE;
	bot->powerup_check_tick = now + TICKS_PER_SECOND;
	heal_below = fighting ? skill->heal_below_fighting : skill->heal_below;
	objective_game = game_engine_get_variant()->game_engine_index != game_engine_slayer;
	/* port: (holding a vantage point, an overshield or camouflage only
	beside it: mpbots_tactics.h) */
	holding = mpbots_tactics_holding((long)(bot - mpbots_globals.bots));
	for (index = 0; index < mpbots_powerups.count; index++)
	{
		long object_index = mpbots_powerups.items[index].object_index;
		short kind = mpbots_powerups.items[index].kind;
		real distance = mpbots_distance3d(&mpbots_powerups.items[index].position, position);
		real reach, score;
		long other_index;

		if (mpbots_item_unreachable(bot, object_index))
			continue;
		/* port: (where the bot cannot get: Wizard's middle, Damnation's
		ledges, before their jumps were known) */
		if (!ai_nav_reachable(mpbots_surface_below(position, NULL), mpbots_powerups.items[index].surface_index, now))
			continue;
		/* (taken since the list was made) */
		if (!object_try_and_get_and_verify_type(object_index, _object_mask_equipment) ||
			object_get(object_index)->object.parent_object_index != NONE)
		{
			continue;
		}
		if (kind == _mpbots_powerup_health)
		{
			if (body >= heal_below)
				continue;
			/* (the more hurt, the further: 15 units in a fight, 45 out of
			one, scored nearer by how hurt it is) */
			reach = fighting ? 15.0f : 45.0f;
			score = distance - (heal_below - body) * 40.0f;
		}
		else
		{
			/* port: (an overshield or camouflage at a spawn: the spawns' to
			go for, mpbots_spawn_goal) */
			if (mpbots_spawns.count > 0)
				continue;
			reach = fighting ? 10.0f : objective_game ? MIN(skill->powerup_reach, 12.0f) : skill->powerup_reach;
			if (holding)
				reach = MIN(reach, 6.0f);
			score = distance - 6.0f;
		}
		if (distance > reach || score >= best_score)
			continue;
		/* (another bot going for it from nearer: its) */
		for (other_index = 0; other_index < MPBOTS_MAXIMUM; other_index++)
		{
			struct mpbots_bot const *other = &mpbots_globals.bots[other_index];

			if (other != bot && other->player_index != NONE && other->goal_kind == _mpbots_goal_item &&
				other->item_index == object_index && other->item_last_distance < distance)
			{
				break;
			}
		}
		if (other_index < MPBOTS_MAXIMUM)
			continue;
		best_score = score;
		best = index;
	}
	if (best == NONE)
		return FALSE;
	surface_index = mpbots_surface_below(&mpbots_powerups.items[best].position, &ground);
	if (surface_index == NONE)
		return FALSE;
	mpbots_set_goal(bot, _mpbots_goal_item, &ground, surface_index);
	bot->item_index = mpbots_powerups.items[best].object_index;
	bot->item_powerup = mpbots_powerups.items[best].kind;
	bot->powerup_index = bot->item_index;
	bot->item_last_distance = mpbots_distance3d(&mpbots_powerups.items[best].position, position);
	bot->item_arrived_tick = 0;
	mpbots_globals.powerups_sought[bot->item_powerup]++;
	if (mpbots_tracing())
		platform_log("mpbots: trace bot %ld goes for powerup %d at (%.1f %.1f %.1f), %.1f away, body %.2f%s",
			(long)(bot - mpbots_globals.bots) + 1, (int)bot->item_powerup, mpbots_powerups.items[best].position.x,
			mpbots_powerups.items[best].position.y, mpbots_powerups.items[best].position.z, bot->item_last_distance, body,
			fighting ? ", fighting" : "");
	/* (the walk there - two units a second, the way half as long again -
	and ten seconds more) */
	bot->item_deadline_tick = now + TICKS_PER_SECOND * 10 + (long)(bot->item_last_distance * 0.75f * TICKS_PER_SECOND);
	return TRUE;
}

/* port: what an item spawn's item is worth to the bot now (0: nothing): a
weapon it does not hold, by how much better it is than the one it would
drop (or none, a free hand); one it holds, its ammunition when low; an
overshield or camouflage it has not on; a health pack hurt; grenades when
it has none */
static real mpbots_spawn_worth(struct mpbots_bot *bot, struct unit_datum *unit, long spawn)
{
	short kind = mpbots_spawns.spawns[spawn].kind;
	long object_index = mpbots_spawn_object(spawn);
	long definition = object_index != NONE ? object_get(object_index)->definition_index : mpbots_spawns.spawns[spawn].definitions[0];
	short slot;

	(void)bot;
	switch (kind)
	{
	case _mpbots_spawn_overshield:
		return unit->object.shield_vitality > 1.05f ? 0.0f : 10.0f;
	case _mpbots_spawn_camouflage:
		return TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit) ? 0.0f : 7.0f;
	case _mpbots_spawn_health:
		return unit->object.body_vitality < 0.6f ? 6.0f * (1.0f - unit->object.body_vitality) : 0.0f;
	case _mpbots_spawn_grenades:
		return unit->unit.grenade_counts[0] + unit->unit.grenade_counts[1] <= 0 ? 2.0f : 0.0f;
	case _mpbots_spawn_weapon:
	case _mpbots_spawn_power:
	{
		real worst = REAL_MAX, value;
		long held = 0;

		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long weapon_index = unit->unit.weapon_object_indices[slot];

			if (weapon_index == NONE)
				continue;
			held++;
			if (weapon_get(weapon_index)->definition_index == definition)
				return mpbots_weapon_loaded(weapon_index) < 0.5f && kind == _mpbots_spawn_power ? 2.0f : 0.0f;
			worst = MIN(worst, mpbots_weapon_keep(weapon_index));
		}
		value = (real)mpbots_weapon_value(definition) + (kind == _mpbots_spawn_power ? 3.0f : 0.0f);
		/* (a free hand: the weapon over none) */
		if (held < 2)
			worst = MIN(worst, 4.0f);
		return MAX(0.0f, value - worst);
	}
	}
	return 0.0f;
}

/* port: the item spawns as players play them: a power weapon (rockets, the
sniper rifle, the shotgun), an overshield or camouflage gone for across the
map, a better weapon near, the spawn's next item timed - gone to when it
comes (game_engine_update_item_spawn's period: known to the tick) and
waited at (Slayer alone) - one bot of a team to a spawn (the nearer; two in
a game without teams), contested by the other team's as players do. Weighed
once a second, not while the bot carries the flag or the ball; in a game
with an objective not by the attackers, and by the others only near (10
units; a defender 6), in Slayer from across the map; the
walk there straight, a quarter longer, at a run. TRUE when the bot goes for
one (its goal set: the item, or the spawn's ground to wait at) */
#define MPBOTS_SPAWN_RUN 2.2f
static boolean mpbots_spawn_goal(struct mpbots_bot *bot, struct unit_datum *unit, real_point3d const *position, boolean fighting)
{
	long now = game_time_get(), spawn, best = NONE;
	long bot_index = (long)(bot - mpbots_globals.bots);
	struct player_datum *player = player_get(bot->player_index);
	boolean teams = game_engine_has_teams();
	boolean objective_game = game_engine_get_variant()->game_engine_index != game_engine_slayer;
	real best_score = 0.0f, reach;
	long start_surface_index;

	if (bot->held_objective || !mpbots_spawns.count)
	{
		bot->plan_spawn = NONE;
		return FALSE;
	}
	/* (the spawn it goes for: the item come, gone for; not yet, its ground,
	waited at; taken, by it or another, done) */
	if (bot->plan_spawn != NONE)
	{
		long spawn_index = bot->plan_spawn;
		long object_index = mpbots_spawn_object(spawn_index);

		/* (its goal given up meanwhile - no way there, stuck, an item it
		finds no way to - or another goal: the plan dropped; given up, the
		spawn left be a while) */
		if (bot->goal_serial != bot->plan_serial || now > bot->plan_deadline_tick || bot->goal_kind == _mpbots_goal_none ||
			(object_index != NONE && mpbots_item_unreachable(bot, object_index)))
		{
			if (now > bot->plan_deadline_tick || bot->goal_kind == _mpbots_goal_none ||
				(object_index != NONE && mpbots_item_unreachable(bot, object_index)))
			{
				bot->plan_avoid_spawn = spawn_index;
				bot->plan_avoid_until_tick = now + TICKS_PER_SECOND * 30;
				if (++mpbots_spawns.spawns[spawn_index].failures >= 3 && !mpbots_spawns.spawns[spawn_index].taken)
				{
					mpbots_spawns.spawns[spawn_index].failures = 0;
					mpbots_spawns.spawns[spawn_index].rest_until_tick = now + TICKS_PER_SECOND * 120;
				}
			}
			bot->plan_spawn = NONE;
		}
		else if (object_index != NONE && bot->goal_kind == _mpbots_goal_item && bot->item_index == object_index &&
			bot->item_first_press_tick >= bot->goal_tick && now - bot->item_first_press_tick > TICKS_PER_SECOND * 3)
		{
			/* (pressed for three seconds at it and not got: left be, as the
			bots' look about for a weapon leaves one) */
			mpbots_item_set_unreachable(bot, object_index);
			bot->plan_avoid_spawn = spawn_index;
			bot->plan_avoid_until_tick = now + TICKS_PER_SECOND * 30;
			bot->plan_spawn = NONE;
			bot->goal_kind = _mpbots_goal_none;
			return FALSE;
		}
		else if (object_index != NONE)
		{
			if (bot->goal_kind != _mpbots_goal_item || bot->item_index != object_index)
			{
				mpbots_set_goal(bot, _mpbots_goal_item, &mpbots_spawns.spawns[spawn_index].ground, mpbots_spawns.spawns[spawn_index].surface_index);
				bot->item_index = object_index;
				bot->plan_serial = bot->goal_serial;
			}
			return TRUE;
		}
		else if (bot->goal_kind == _mpbots_goal_item && mpbots_distance3d(&mpbots_spawns.spawns[spawn_index].ground, position) < 1.5f)
		{
			/* (gone as the bot stood at it: taken) */
			mpbots_spawns.spawns[spawn_index].taken++;
			mpbots_globals.play.spawns_taken[mpbots_spawns.spawns[spawn_index].kind]++;
			if (mpbots_spawns.spawns[spawn_index].kind == _mpbots_spawn_overshield)
				mpbots_globals.powerups_taken[_mpbots_powerup_overshield]++;
			else if (mpbots_spawns.spawns[spawn_index].kind == _mpbots_spawn_camouflage)
				mpbots_globals.powerups_taken[_mpbots_powerup_camouflage]++;
			bot->plan_spawn = NONE;
			bot->goal_kind = _mpbots_goal_none;
			return FALSE;
		}
		else if (bot->goal_kind == _mpbots_goal_item)
		{
			/* (taken by another before it came: done) */
			bot->plan_spawn = NONE;
			bot->goal_kind = _mpbots_goal_none;
			return FALSE;
		}
		else
		{
			/* (waiting: at the spawn's ground until the next comes) */
			if (bot->goal_kind != _mpbots_goal_roam)
				bot->plan_spawn = NONE;
			else
				return TRUE;
		}
	}
	if (now < bot->plan_check_tick)
		return FALSE;
	bot->plan_check_tick = now + TICKS_PER_SECOND + (bot_index % 5);
	/* (an attacker in a game with an objective goes for it: with one, the
	bots that stopped for the weapons by their base took Blood Gulch's flag
	half as often) */
	if (objective_game && mpbots_tactics_bots[bot_index].role == _mpbots_role_attacker)
		return FALSE;
	/* (a game with an objective: one near alone, a power weapon or a
	powerup it lacks, not waited for) */
	reach = objective_game ? (mpbots_tactics_bots[bot_index].role == _mpbots_role_defender ? 6.0f : 10.0f) : 70.0f;
	if (fighting)
		reach = MIN(reach, 10.0f);
	start_surface_index = mpbots_surface_below(position, NULL);
	for (spawn = 0; spawn < mpbots_spawns.count; spawn++)
	{
		real worth, distance, eta, wait = 0.0f, score, spawn_reach = reach;
		boolean present = mpbots_spawn_object(spawn) != NONE;
		short kind = mpbots_spawns.spawns[spawn].kind;
		long other_index;

		if ((spawn == bot->plan_avoid_spawn && now < bot->plan_avoid_until_tick) || now < mpbots_spawns.spawns[spawn].rest_until_tick)
			continue;
		/* (by a goal given up a while ago) */
		if (now < bot->avoid_until_tick && mpbots_distance3d(&mpbots_spawns.spawns[spawn].ground, &bot->avoid_point) < 3.0f)
			continue;
		/* (a better weapon of no power, a health pack, grenades: near; in a
		game with an objective none - the bots' old look about for a better
		weapon has them - and a power weapon only when it holds none) */
		if (kind == _mpbots_spawn_weapon || kind == _mpbots_spawn_health || kind == _mpbots_spawn_grenades)
		{
			if (objective_game)
				continue;
			spawn_reach = MIN(spawn_reach, 15.0f);
		}
		distance = mpbots_distance3d(&mpbots_spawns.spawns[spawn].ground, position);
		if (distance > spawn_reach)
			continue;
		worth = mpbots_spawn_worth(bot, unit, spawn);
		if (worth <= (objective_game ? 3.0f : 0.5f))
			continue;
		if (present && mpbots_item_unreachable(bot, mpbots_spawns.spawns[spawn].object_index))
			continue;
		eta = distance * 1.25f / MPBOTS_SPAWN_RUN;
		if (!present)
		{
			/* (timed: power weapons and powerups alone, coming before the bot
			would have waited more than a few seconds there) */
			wait = (real)(mpbots_spawn_next_tick(spawn, now) - now) / TICKS_PER_SECOND - eta;
			if ((kind != _mpbots_spawn_power && kind != _mpbots_spawn_overshield && kind != _mpbots_spawn_camouflage) || wait > 6.0f ||
				fighting || objective_game)
			{
				continue;
			}
			wait = MAX(wait, 0.0f);
		}
		score = worth * 4.0f - eta - wait * 0.7f;
		if (score <= best_score)
			continue;
		if (!ai_nav_reachable(start_surface_index, mpbots_spawns.spawns[spawn].surface_index, now))
			continue;
		/* (one of a team a spawn, the nearer; two in a free-for-all) */
		{
			long others = 0;

			for (other_index = 0; other_index < MPBOTS_MAXIMUM; other_index++)
			{
				struct mpbots_bot const *other = &mpbots_globals.bots[other_index];
				struct player_datum *other_player;

				if (other == bot || other->player_index == NONE || other->plan_spawn != spawn || other->unit_index == NONE)
					continue;
				other_player = player_try_and_get(other->player_index);
				if (!other_player || (teams && other_player->team_index != player->team_index))
					continue;
				if (teams && mpbots_distance3d(&object_get(other->unit_index)->object.position, &mpbots_spawns.spawns[spawn].ground) < distance)
					break;
				others++;
			}
			if (other_index < MPBOTS_MAXIMUM || others >= (teams ? 1 : 2))
				continue;
		}
		best_score = score;
		best = spawn;
	}
	if (best == NONE)
		return FALSE;
	if (mpbots_spawn_object(best) != NONE)
	{
		mpbots_set_goal(bot, _mpbots_goal_item, &mpbots_spawns.spawns[best].ground, mpbots_spawns.spawns[best].surface_index);
		bot->item_index = mpbots_spawns.spawns[best].object_index;
	}
	else
	{
		mpbots_set_goal(bot, _mpbots_goal_roam, &mpbots_spawns.spawns[best].ground, mpbots_spawns.spawns[best].surface_index);
		mpbots_globals.play.spawn_waits++;
	}
	bot->plan_spawn = best;
	bot->plan_serial = bot->goal_serial;
	bot->plan_deadline_tick = now + TICKS_PER_SECOND * 12 +
		(long)(mpbots_distance3d(&mpbots_spawns.spawns[best].ground, position) * 1.25f / MPBOTS_SPAWN_RUN * TICKS_PER_SECOND) +
		(mpbots_spawns.spawns[best].object_index == NONE ? mpbots_spawn_next_tick(best, now) - now : 0);
	mpbots_spawns.spawns[best].sought++;
	mpbots_globals.play.spawns_sought[mpbots_spawns.spawns[best].kind]++;
	if (mpbots_spawns.spawns[best].kind == _mpbots_spawn_overshield)
		mpbots_globals.powerups_sought[_mpbots_powerup_overshield]++;
	else if (mpbots_spawns.spawns[best].kind == _mpbots_spawn_camouflage)
		mpbots_globals.powerups_sought[_mpbots_powerup_camouflage]++;
	if (mpbots_tracing())
		platform_log("mpbots: trace bot %ld goes for spawn %ld (%s)%s, %.1f away, score %.1f", bot_index + 1, best + 1,
			tag_get_name(mpbots_spawns.spawns[best].definitions[0]), mpbots_spawns.spawns[best].object_index == NONE ? ", to wait" : "",
			(double)mpbots_distance3d(&mpbots_spawns.spawns[best].ground, position), (double)best_score);
	return TRUE;
}

/* where the bot goes: the game's nav points for it, the enemy last seen, or
about the map (port: or a vehicle it goes for, or a powerup) */
/* King on a Halo 2 level: a bot on the hill (the game shows it the hill's nav
point only while it is off it) stays there, on the ground under the nav point
it was last shown, and fights from it; it left for the map's weapons or after
an enemy within a second or two of stepping on, and nobody held a hill. TRUE
when set */
static boolean mpbots_king_stays(struct mpbots_bot *bot, long player_index)
{
#ifdef HALO_HALO2
	extern boolean h2_rules_level(void);
	extern boolean territories_active(void);
	real_point3d goals[4];
	long now_tick = game_time_get();

	if (game_engine_get_variant()->game_engine_index != game_engine_king || !h2_rules_level() || territories_active())
		return FALSE;
	if (game_engine_port_player_goals(player_index, goals, NUMBEROF(goals)) > 0)
	{
		/* (off the hill: where it is, kept; the ground under it looked for
		when the nav point has moved) */
		if (bot->hill_surface_index == NONE || mpbots_distance3d(&bot->hill_nav_point, &goals[0]) > 0.05f)
		{
			bot->hill_nav_point = goals[0];
			bot->hill_surface_index = mpbots_surface_below(&goals[0], &bot->hill_point);
		}
		return FALSE;
	}
	if (bot->hill_surface_index == NONE)
		return FALSE;
	mpbots_set_goal(bot, _mpbots_goal_objective, &bot->hill_point, bot->hill_surface_index);
	bot->goal_exact = TRUE;
	bot->h2_hill_tick = now_tick;
	return TRUE;
#else
	(void)bot;
	(void)player_index;
	return FALSE;
#endif
}

static void mpbots_choose_goal(struct mpbots_bot *bot, long player_index, real_point3d const *position, boolean fighting)
{
	real_point3d goals[8];
	long goal_count;
	long now = game_time_get();

	bot->goal_exact = FALSE;
	/* port: off its vantage point when it is time, whatever it goes for
	(mpbots_tactics.h) */
	mpbots_tactics_check((long)(bot - mpbots_globals.bots), player_index);
	if (bot->vehicle_index != NONE && mpbots_vehicle_goal(bot, player_get(player_index)->unit_index))
		return;
	/* port: a health pack when hurt, an overshield or camouflage near: before
	the game's goals, but for the flag or the ball it carries */
	/* (King on a Halo 2 level: the hill it holds first - an overshield near
	took it off the hill; FALSE at once in any other game) */
	if (mpbots_king_stays(bot, player_index))
		return;
	if (!bot->held_objective && mpbots_powerup_goal(bot, unit_get(player_get(player_index)->unit_index), position, fighting))
		return;
	/* port: the map's item spawns: a power weapon, an overshield, camouflage
	(across the map in Slayer), a better weapon near; their next items timed */
	if (mpbots_spawn_goal(bot, unit_get(player_get(player_index)->unit_index), position, fighting))
	{
		return;
	}
	/* (a while from the game's goals, which it found no way to) */
	if (now < bot->objective_rest_until_tick)
		goal_count = 0;
	else
	{
		real_point3d post;
		long post_surface_index;

		if (mpbots_ctf_goal(bot, player_get(player_index), position))
		{
			/* port: (off its vantage point: the flag first) */
			mpbots_tactics_objective((long)(bot - mpbots_globals.bots));
			return;
		}
		/* port: a roamer: a teammate's call near, or the squad's leader
		away (mpbots_squads.c): there, as to an enemy last seen */
		if (!bot->held_objective && now >= bot->hunt_rest_until_tick &&
			(mpbots_squads_help_goal((long)(bot - mpbots_globals.bots), position, &post, &post_surface_index) ||
			mpbots_squads_follow_goal((long)(bot - mpbots_globals.bots), position, &post, &post_surface_index)))
		{
			mpbots_set_goal(bot, _mpbots_goal_enemy, &post, post_surface_index);
			return;
		}
		/* port: a vantage point to hold, a defender's post (mpbots_tactics.h:
		the bot's role, its weapon); the ball carried, off it */
		if (bot->held_objective)
			mpbots_tactics_objective((long)(bot - mpbots_globals.bots));
		else if (mpbots_tactics_goal((long)(bot - mpbots_globals.bots), player_index, position, &post, &post_surface_index))
		{
			mpbots_set_goal(bot, _mpbots_goal_objective, &post, post_surface_index);
			return;
		}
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
		/* port: CTF, the enemy flag at home: held for its squad partner
		coming up behind (mpbots_squads.c) */
		if (mpbots_squads_pace_goal((long)(bot - mpbots_globals.bots), position, &goals[nearest], &ground, &surface_index))
		{
			mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
			return;
		}
#ifdef HALO_HALO2
		/* (CTF on a Halo 2 level: the enemy flag lying loose under the nav
		point is the goal itself, stood on, and its ground the floor under
		the flag: the first floor under the nav point, which floats over the
		flag, can be a ledge over it - Beaver Creek's stands lie under a
		walkway's slab a unit up, and bots stood on the slab over the flag
		for minutes) */
		if (game_engine_get_variant()->game_engine_index == game_engine_ctf && !bot->held_objective &&
			mpbots_takes_flag_at(bot, &goals[nearest], MPBOTS_FLAG_UNDER_NAV_ACROSS, MPBOTS_FLAG_UNDER_NAV_HEIGHT, &ground))
		{
			real_point3d flag = ground;

			surface_index = mpbots_surface_below(&flag, &ground);
			if (surface_index != NONE)
			{
				mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
				bot->goal_exact = TRUE;
				return;
			}
		}
#endif
		/* (a nav point floats above its place) */
		surface_index = mpbots_surface_below(&goals[nearest], &ground);
		if (surface_index != NONE)
		{
			mpbots_set_goal(bot, _mpbots_goal_objective, &ground, surface_index);
			/* (a hill is to be stood in, not beside: Chiron TL34's is a
			metre across, and a bot a metre from its middle held nothing) */
			bot->goal_exact = game_engine_get_variant()->game_engine_index == game_engine_king ||
				(bot->held_objective && mpbots_assault_game());
#ifdef HALO_HALO2
			/* (a Halo 2 level's ball lying loose is taken by touch, closer
			than a bot stops short of its goal: on Lockout bots stood 0.9
			units from one for ten seconds. Walked onto, as a hill is) */
			{
				short ball_team_index;

				if (game_engine_get_variant()->game_engine_index == game_engine_oddball && !bot->held_objective &&
					h2_bots_loose_flag(&goals[nearest], 1.5f, 1.5f, &ball_team_index, NULL))
				{
					bot->goal_exact = TRUE;
				}
			}
#endif
			return;
		}
	}
	if (!fighting && bot->target_player_index != NONE && bot->target_last_surface_index != NONE &&
		now - bot->target_seen_tick < TICKS_PER_SECOND * 8 && now >= bot->hunt_rest_until_tick)
	{
		mpbots_set_goal(bot, _mpbots_goal_enemy, &bot->target_last_position, bot->target_last_surface_index);
		return;
	}
	/* a better weapon or a powerup near (looked for once a second; given up
	after a while) */
	if (bot->goal_kind == _mpbots_goal_item)
	{
		struct item_datum *item = (struct item_datum *)object_try_and_get_and_verify_type(bot->item_index,
			_object_mask_weapon | _object_mask_equipment);

		if (item && item->object.parent_object_index == NONE && now - bot->goal_tick < TICKS_PER_SECOND * 15 &&
			(bot->item_first_press_tick < bot->goal_tick || now - bot->item_first_press_tick < TICKS_PER_SECOND * 3))
		{
			return;
		}
		/* (one it did not get, standing on it or not: left be a while, Rat
		Race's team's bots stood on one a whole game) */
		if (item && item->object.parent_object_index == NONE)
		{
			mpbots_item_set_unreachable(bot, bot->item_index);
		}
		bot->goal_kind = _mpbots_goal_none;
		bot->item_check_tick = now + TICKS_PER_SECOND * 2;
	}
	if (now >= bot->item_check_tick)
	{
		long item_index = mpbots_find_item(bot, unit_get(player_get(player_index)->unit_index), position, fighting ? 8.0f : 20.0f);

		bot->item_check_tick = now + TICKS_PER_SECOND;
		if (item_index != NONE)
		{
			real_point3d ground;
			long surface_index = mpbots_surface_below(&object_get(item_index)->object.position, &ground);

			if (surface_index != NONE)
			{
				mpbots_set_goal(bot, _mpbots_goal_item, &ground, surface_index);
				bot->item_index = item_index;
				return;
			}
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
	if (mpbots_tracing())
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

#ifdef HALO_HALO2
	/* (a Halo 2 level: a jump or drop that ended far under its landing - off
	the level - is worth four that went well, and with none to its name is
	not gone for again: one beside Lockout's flag dropped three carriers in
	a match, having gone well once) */
	if (hop && !taken && h2_bots_hop_fell(&ground, &hop->exit))
	{
		struct ai_nav_hop *fell = ai_nav_hop_get(hop_index);

		fell->successes = fell->successes >= 4 ? fell->successes - 4 : 0;
		if (!fell->successes && fell->failures < 2)
			fell->failures = 2;
		mpbots_globals.play.h2_hops_fell++;
	}
#endif
	ai_nav_hop_result(hop_index, taken, now);
	if (mpbots_tracing() && hop)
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
	/* port: at its lane's waypoint (mpbots_routes.c): a new path, on to the
	goal (the search asked for the waypoint dropped) */
	if (mpbots_routes_waypoint_reached((long)(bot - mpbots_globals.bots), position))
	{
		bot->goal_serial++;
		bot->path.valid = FALSE;
		bot->path_tick = now - TICKS_PER_SECOND;
	}
	if (now < bot->escape_until_tick)
	{
		*direction = bot->escape_direction;
#ifdef HALO_HALO2
		bot->h2_escape_tick = now;
#endif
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
#ifdef HALO_HALO2
			bot->h2_straight_tick = now;
#endif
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
			/* port: (a lift: kept to the column's middle, over its foot, while it carries the bot up) */
			if (mpbots_globals.teleporters[ladder].lift)
			{
				*direction = (real)atan2(mpbots_globals.teleporters[ladder].entrance.y - position->y,
					mpbots_globals.teleporters[ladder].entrance.x - position->x);
				return TRUE;
			}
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
			if (mpbots_tracing())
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

			if (!mpbots_step_reached(&step->point, bot->path.step_index + 1 < bot->path.step_count ? &step[1].point : NULL, position))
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
#ifdef HALO_HALO2
			/* port: (at a way-point: the next search now) */
			if (bot->path_guided && !bot->via_teleporter)
			{
				bot->path_guided = FALSE;
				bot->path_tick = now - TICKS_PER_SECOND;
				mpbots_search_ask(bot, unit_index);
				return FALSE;
			}
#endif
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
#ifdef HALO_HALO2
				bot->h2_straight_tick = now;
#endif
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
#ifdef HALO_HALO2
	bot->h2_straight_tick = now;
#endif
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
	bot->target_player_index = NONE;
	bot->target_last_surface_index = NONE;
	bot->goal_surface_index = NONE;
	bot->hill_surface_index = NONE;
	bot->goal_serial = serial + 1;
	bot->random = 0x2545F491UL * (unsigned long)(bot_index + 1) ^ (unsigned long)network_game_get_random_seed();
	/* port: (debug) HALO_MPBOT_SEED=<n>: the bots' numbers otherwise, for runs
	of the same input that differ (their statistics' spread) */
	if (getenv("HALO_MPBOT_SEED"))
		bot->random ^= (unsigned long)atol(getenv("HALO_MPBOT_SEED")) * 0x9E3779B9UL;
	bot->strafe_sign = 1.0f;
	bot->vehicle_index = NONE;
	bot->vehicle_seat_index = NONE;
	bot->vehicle_avoid_index = NONE;
	bot->ride_vehicle_index = NONE;
	bot->powerup_index = NONE;
	bot->hop_index = NONE;
	bot->hop_via = NONE;
	bot->plan_spawn = NONE;
	bot->plan_avoid_spawn = NONE;
	mpbots_tactics_bot_reset(bot_index, player_index);
}

/* a bot's tick: what it knows of itself, and the controls it builds */
struct mpbots_tick
{
	struct mpbots_skill_definition const *skill;
	struct player_datum *player;
	struct unit_datum *unit;
	struct object_datum *object;
	long now;
	/* the unit's eyes (its head marker), found when first needed: the look
	(every third tick) and the fight (mpbots_tick_eye) */
	boolean eye_found;
	real_point3d eye;
	real_point3d position;
	long weapon_index;
	/* the controls: buttons, where it walks, how hard */
	unsigned long flags;
	boolean moving;
	real move_direction;
	real throttle_scale;
	/* it has a target in sight, this far away */
	boolean fighting;
	real target_distance;
	struct player_action *action;
};

/* the unit's eyes: its head marker, as unit_get_head_position finds it
(the marker's matrix from the object's node matrices, which nothing in the
bot's tick changes, so it is the same found now or at the tick's start) */
static real_point3d const *mpbots_tick_eye(struct mpbots_tick *tick)
{
	if (!tick->eye_found)
	{
		unit_get_head_position(tick->player->unit_index, &tick->eye);
		tick->eye_found = TRUE;
	}
	return &tick->eye;
}

/* looking for enemies (every third tick, the bots in turn; (debug)
HALO_MPBOT_PEACEFUL=1: never, for the moving alone), and forgetting the one
gone a while */
static void mpbots_bot_look(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	if (tick->now >= bot->next_look_tick && !mpbots_peaceful_player(bot->player_index))
	{
		long target = mpbots_find_target(bot, tick->player, tick->unit, mpbots_tick_eye(tick));

		bot->next_look_tick = tick->now + 3;
		if (target != NONE)
		{
			struct player_datum *target_player = player_get(target);
			struct object_datum *target_object = object_get(target_player->unit_index);
			real_point3d ground;
			long surface_index;

			/* (a new target: the aim's error as it first turns to it) */
			long forgotten_ticks = TICKS_PER_SECOND * 2;

#ifdef HALO_HALO2
			/* (a Halo 2 level: sooner out of mind, h2_bots.c) */
			if (tick->skill->h2_memory_ticks > 0)
				forgotten_ticks = tick->skill->h2_memory_ticks;
#endif
			if (target != bot->target_player_index || tick->now - bot->target_seen_tick > forgotten_ticks)
			{
				real error = tick->skill->aim_error_degrees * MPBOTS_DEGREES;

				bot->target_first_seen_tick = tick->now;
#ifdef HALO_HALO2
				/* (a Halo 2 level: a reaction of its own each time, longer for a
				target outside its view, h2_bots.c) */
				bot->h2_reaction_ticks = 0;
				if (tick->skill->h2_memory_ticks > 0)
				{
					real_point3d const *eye = mpbots_tick_eye(tick);
					real bearing = mpbots_angle_difference((real)atan2(target_object->object.position.y - eye->y,
						target_object->object.position.x - eye->x), bot->yaw);

					bot->h2_reaction_ticks = h2_bots_reaction_ticks(tick->skill->reaction_seconds, tick->skill->h2_notice_seconds,
						bearing, mpbots_random_real(bot));
				}
				/* (the one it was fighting, back in sight: half the reaction) */
				if (tick->skill->h2_memory_ticks > 0 && target == bot->target_player_index)
					bot->target_first_seen_tick -= (long)(tick->skill->reaction_seconds * TICKS_PER_SECOND) / 2;
#endif
				bot->aim_error_yaw = mpbots_random_signed(bot) * error;
				bot->aim_error_pitch = mpbots_random_signed(bot) * error * 0.6f;
			}
			bot->target_player_index = target;
			bot->target_seen_tick = tick->now;
			bot->target_last_position = target_object->object.position;
			surface_index = mpbots_unit_surface(target_player->unit_index, &ground);
			if (surface_index != NONE)
				bot->target_last_surface_index = surface_index;
		}
	}
	if (bot->target_player_index != NONE)
	{
		struct player_datum *target_player = player_try_and_get(bot->target_player_index);

		if (!target_player || target_player->unit_index == NONE ||
			tick->now - bot->target_seen_tick > TICKS_PER_SECOND * 10)
		{
			bot->target_player_index = NONE;
		}
	}
}

/* port: whether a low wall stands between the bot and its enemy a step on
(the way to it): a ray at its knees meets the level within a unit and a
half, one at its eyes does not (crouched, it is hidden; standing, it sees
over) */
static boolean mpbots_low_cover(struct mpbots_tick *tick, real to_target)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit);
	real_vector3d vector = { (real)cos(to_target) * 1.5f, (real)sin(to_target) * 1.5f, 0.0f };
	struct collision_result collision;
	real_point3d knee = tick->position, eye = tick->position;

	knee.z += 0.2f;
	eye.z += 0.62f;
	return collision_test_vector(flags, &knee, &vector, tick->player->unit_index, &collision) &&
		!collision_test_vector(flags, &eye, &vector, tick->player->unit_index, &collision);
}

/* port: where on its target a bot aims, by its weapon, as a player does:
with a precision weapon (the pistol, the sniper rifle) at the head once the
target's shields are down; with a splash weapon (the rocket launcher, the
fuel rod gun: a heavy projectile, mpbots_weapon_precision) at the ground at
its feet, which a miss still hurts; else the middle as before. Chosen once a
second, and only now and then at the lower skills (easy a seventh of the
time at the head and a quarter at the feet, legendary three times in four
and five in six): the bots were found too strong on Oct 17, and a head shot
is a kill */
static void mpbots_aim_spot(struct mpbots_bot *bot, struct mpbots_tick *tick, long target_unit_index, real_point3d *aim_point)
{
	struct object_datum *target = object_get(target_unit_index);
	short precision;

	if (tick->weapon_index == NONE)
		return;
	if (tick->now >= bot->aim_spot_tick)
	{
		bot->aim_spot_tick = tick->now + TICKS_PER_SECOND;
		bot->aim_spot = _mpbots_aim_middle;
		precision = mpbots_weapon_precision(tick->weapon_index);
		if ((precision == _mpbots_precision_mid || precision == _mpbots_precision_long) && target->object.shield_vitality <= 0.05f &&
			mpbots_random_real(bot) < tick->skill->head_chance)
		{
			bot->aim_spot = _mpbots_aim_head;
		}
		else if ((precision == _mpbots_precision_heavy || mpbots_weapon_kind(weapon_get(tick->weapon_index)->definition_index)->splash) &&
			target->object.parent_object_index == NONE &&
			tick->target_distance > 5.0f && mpbots_random_real(bot) < tick->skill->feet_chance)
		{
			/* (its feet seen: a ray, once a second) */
			real_point3d feet = target->object.position;

			feet.z += 0.1f;
			if (mpbots_line_of_sight(tick->player->unit_index, &tick->eye, &feet, target_unit_index))
				bot->aim_spot = _mpbots_aim_feet;
		}
		if (bot->aim_spot != _mpbots_aim_middle)
			mpbots_globals.play.aim_spots[bot->aim_spot]++;
	}
	if (bot->aim_spot == _mpbots_aim_head)
	{
		/* (the head's shields down and still so: else the middle again) */
		if (target->object.shield_vitality > 0.05f)
			bot->aim_spot = _mpbots_aim_middle;
		else
			unit_get_head_position(target_unit_index, aim_point);
	}
	else if (bot->aim_spot == _mpbots_aim_feet)
	{
		if (target->object.parent_object_index != NONE)
			bot->aim_spot = _mpbots_aim_middle;
		else
		{
			*aim_point = target->object.position;
			aim_point->z += 0.05f;
		}
	}
}

/* the ticks from a target's first sight to a bot's first shot: its skill's
reaction (a Halo 2 level: its own, drawn at that sight) */
static long mpbots_reaction_ticks(struct mpbots_bot const *bot, struct mpbots_skill_definition const *skill)
{
#ifdef HALO_HALO2
	if (skill->h2_memory_ticks > 0 && bot->h2_reaction_ticks > 0)
		return bot->h2_reaction_ticks;
#endif
	return (long)(skill->reaction_seconds * TICKS_PER_SECOND);
}

/* fighting the target seen in the last half second: aim (turning at its
speed, leading, an error that settles), fire, a grenade, a blow, strafing */
static void mpbots_bot_fight(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	struct mpbots_skill_definition const *skill = tick->skill;
	struct player_datum *target_player = player_get(bot->target_player_index);
	struct object_datum *target_object = object_get(target_player->unit_index);
	real_point3d aim_point = target_object->object.bounding_sphere_center;
	long reaction_ticks = mpbots_reaction_ticks(bot, skill);
	long now = tick->now;
	real desired_yaw, desired_pitch, dx, dy, dz, horizontal, turn, yaw_off, pitch_off, cone;
	real settle = (real)exp(-1.0f / (skill->aim_settle_seconds * TICKS_PER_SECOND) * 1.1f);

	tick->fighting = TRUE;
	mpbots_tick_eye(tick);
	tick->target_distance = mpbots_distance3d(&tick->eye, &aim_point);
	/* port: where on the target it aims (mpbots_aim_spot): the head, the feet,
	the middle */
	mpbots_aim_spot(bot, tick, target_player->unit_index, &aim_point);
	/* (leading a moving target by the projectile's flight) */
	if (tick->weapon_index != NONE && skill->lead > 0.0f)
	{
		real speed = mpbots_projectile_speed(tick->weapon_index);

		if (speed > 0.01f)
		{
			real ticks = MIN(tick->target_distance / speed, 30.0f);

			aim_point.x += target_object->object.translational_velocity.i * ticks * skill->lead;
			aim_point.y += target_object->object.translational_velocity.j * ticks * skill->lead;
			aim_point.z += target_object->object.translational_velocity.k * ticks * skill->lead;
		}
	}
#ifdef HALO_HALO2
	/* a Halo 2 level: it aims by the target as it saw it a moment ago - where
	it was then and how it moved - and, the target out of sight, at where that
	motion left it, not at the target behind the wall (h2_bots.c) */
	if (skill->h2_sight_delay_ticks > 0)
	{
		real_vector3d place, motion;
		real lead_ticks = 0.0f;

		if (tick->weapon_index != NONE && skill->lead > 0.0f && mpbots_projectile_speed(tick->weapon_index) > 0.01f)
			lead_ticks = MIN(tick->target_distance / mpbots_projectile_speed(tick->weapon_index), 30.0f) * skill->lead;
		if (h2_bots_target_seen((long)(bot - mpbots_globals.bots), target_player->unit_index, now, now - bot->target_seen_tick <= 3,
				skill->h2_sight_delay_ticks, skill->h2_motion_ticks, &place, &motion))
		{
			aim_point.x += place.i + motion.i * lead_ticks;
			aim_point.y += place.j + motion.j * lead_ticks;
			aim_point.z += place.k + motion.k * lead_ticks;
		}
	}
#endif
	dx = aim_point.x - tick->eye.x;
	dy = aim_point.y - tick->eye.y;
	dz = aim_point.z - tick->eye.z;
	horizontal = (real)sqrt(dx * dx + dy * dy);
	/* the aim error settles while the target stays in sight, with a tremble */
	bot->aim_error_yaw = bot->aim_error_yaw * settle +
		mpbots_random_signed(bot) * skill->aim_error_degrees * skill->tremble_scale * 0.04f * MPBOTS_DEGREES;
	bot->aim_error_pitch = bot->aim_error_pitch * settle +
		mpbots_random_signed(bot) * skill->aim_error_degrees * skill->tremble_scale * 0.03f * MPBOTS_DEGREES;
	desired_yaw = (real)atan2(dy, dx) + bot->aim_error_yaw;
	desired_pitch = (real)atan2(dz, horizontal) + bot->aim_error_pitch;
	turn = skill->turn_degrees_per_tick * MPBOTS_DEGREES;
	yaw_off = mpbots_angle_difference(desired_yaw, bot->yaw);
	pitch_off = desired_pitch - bot->pitch;
	bot->yaw += PIN(yaw_off, -turn, turn);
	bot->pitch += PIN(pitch_off, -turn, turn);

	/* fire: once it has reacted, while its aim is on the target (its size
	at that distance) */
	yaw_off = (real)fabs(mpbots_angle_difference((real)atan2(dy, dx), bot->yaw));
	pitch_off = (real)fabs((real)atan2(dz, horizontal) - bot->pitch);
	cone = (real)atan(0.35f / MAX(tick->target_distance, 0.5f)) * skill->fire_cone + 0.01f;
	if (now - bot->target_first_seen_tick >= reaction_ticks && now - bot->target_seen_tick <= 3 &&
		yaw_off < cone && pitch_off < cone * 1.5f && tick->weapon_index != NONE)
	{
		short tap_ticks = mpbots_weapon_tap_ticks(tick->weapon_index);

		if (tap_ticks > 0)
		{
			/* (a press a shot, released between: as fast as the weapon fires,
			a little slower for the less skilled) */
			if (now >= bot->burst_until_tick)
			{
				tick->flags |= FLAG(_unit_control_weapon_primary_trigger_bit);
				bot->burst_until_tick = now + (long)(tap_ticks * skill->tap_scale + 0.5f) +
					(long)(mpbots_random(bot) % (1 + skill->pause_ticks / 3));
			}
		}
		else if (now < bot->burst_until_tick)
			tick->flags |= FLAG(_unit_control_weapon_primary_trigger_bit);
		else if (now >= bot->pause_until_tick)
		{
			/* (bursts, with pauses between) */
			bot->burst_until_tick = now + skill->burst_ticks + (long)(mpbots_random(bot) % 4);
			bot->pause_until_tick = bot->burst_until_tick + skill->pause_ticks + (long)(mpbots_random(bot) % 4);
			tick->flags |= FLAG(_unit_control_weapon_primary_trigger_bit);
		}
	}
#ifdef HALO_HALO2
	/* (a Halo 2 level's flag or ball in hand: no trigger, which lets it go;
	a carrier that saw an enemy dropped it within a second or two. The blow
	close up is all it fights with, as a player's who keeps it) */
	{
		extern boolean h2_rules_level(void);

		if (bot->held_objective && h2_rules_level())
			tick->flags &= ~FLAG(_unit_control_weapon_primary_trigger_bit);
	}
	/* (Juggernaut on a Halo 2 level: no shot with a player who is not the
	juggernaut in the line of fire, along where it faces - h2_bots.c) */
	if (TEST_FLAG(tick->flags, _unit_control_weapon_primary_trigger_bit) && h2_bots_juggernaut_allies_game())
	{
		real_point3d facing_point = tick->eye;

		facing_point.x += (real)(cos(bot->yaw) * cos(bot->pitch)) * tick->target_distance;
		facing_point.y += (real)(sin(bot->yaw) * cos(bot->pitch)) * tick->target_distance;
		facing_point.z += (real)sin(bot->pitch) * tick->target_distance;
		if (h2_bots_juggernaut_hold_fire(tick->player->unit_index, target_player->unit_index, &tick->eye, &facing_point,
				mpbots_weapon_precision(tick->weapon_index) == _mpbots_precision_heavy))
		{
			tick->flags &= ~FLAG(_unit_control_weapon_primary_trigger_bit);
			mpbots_globals.play.h2_shots_held++;
		}
	}
#endif
	/* a blow close up */
if (tick->target_distance < 1.1f && now >= bot->melee_tick)
	{
		tick->flags |= FLAG(_unit_control_use_equipment_bit);
		bot->melee_tick = now + (long)(TICKS_PER_SECOND * skill->melee_rest_seconds + 0.5f);
	}
#ifdef HALO_HALO2
	/* (Juggernaut on a Halo 2 level: no blow with a player who is not the
	juggernaut within its reach in front - a blow lands on whoever is nearest,
	and in the crowd about the juggernaut that was one of the others; every
	kill of an ally by a living bot was a blow, h2_bots.c) */
	if (TEST_FLAG(tick->flags, _unit_control_use_equipment_bit) &&
		h2_bots_juggernaut_hold_blow(tick->player->unit_index, target_player->unit_index, &tick->eye, bot->yaw))
	{
		tick->flags &= ~FLAG(_unit_control_use_equipment_bit);
		mpbots_globals.play.h2_shots_held++;
	}
#endif
	/* (port: grenades are mpbots_grenade_update's, by the fight's situation) */
	/* strafing, to a side for a while; nearer or further to keep its
	weapon's distance; a jump now and then. Port: as a player strafes - from
	side to side mostly (the other way four times in five), the sooner the
	more skilled, now and then a moment still or (heroic and up) crouched;
	shields down and the enemy's not, back off a few seconds (to recharge,
	out of its sight), crouched behind a low wall between when there is one;
	the enemy's shields down, pushed in on */
	if (now >= bot->strafe_until_tick)
	{
		/* (Normal's at every skill: Halo CE's difficulty does not change how
		an actor moves - mpbots_skill_normal's note; until Nov 15 easy to
		legendary turned after 15/12/9/7 ticks and more 21/18/15/13, heroic
		and up crouched an eighth of the time) */
		long const shortest = 12, spread = 18;
		real roll = mpbots_random_real(bot);

		bot->strafe_sign = roll < 0.8f ? -bot->strafe_sign : bot->strafe_sign;
		if (bot->strafe_sign == 0.0f)
			bot->strafe_sign = 1.0f;
		bot->strafe_until_tick = now + shortest + (long)(mpbots_random(bot) % spread);
		bot->strafe_still = mpbots_random_real(bot) < 0.08f;
		bot->strafe_crouched = FALSE;
	}
	{
		struct object_datum *self = tick->object;
		real target_shield = target_object->object.shield_vitality;

		/* (shields down, the enemy's up: backing off; not again soon) */
		if (now >= bot->retreat_until_tick && now >= bot->retreat_rest_tick && self->object.shield_vitality < 0.25f &&
			now - bot->hurt_tick < TICKS_PER_SECOND && target_shield > 0.5f && !bot->held_objective)
		{
			bot->retreat_until_tick = now + TICKS_PER_SECOND * 2 + (long)(mpbots_random(bot) % TICKS_PER_SECOND);
			bot->retreat_rest_tick = bot->retreat_until_tick + TICKS_PER_SECOND * 6;
			mpbots_globals.play.retreats++;
		}
		bot->pushing = target_shield < 0.15f && self->object.shield_vitality > 0.3f;
		if (bot->pushing && (now % TICKS_PER_SECOND) == 0)
			mpbots_globals.play.push_seconds++;
	}
	{
		real to_target = (real)atan2(dy, dx);
		real range = mpbots_weapon_range(tick->weapon_index);
		real forward = tick->target_distance > range * 1.3f ? 0.8f : tick->target_distance < range * 0.6f ? -0.5f : 0.0f;
		real side = bot->strafe_still ? 0.0f : bot->strafe_sign;

		/* port: (backing off, aslant; pushing, straight in) */
		if (now < bot->retreat_until_tick)
		{
			forward = -1.0f;
			side *= 0.6f;
			/* (a low wall between it and the enemy, a step on: crouched
			behind it, still) */
			if (!(now % 10))
				bot->cover_crouch = mpbots_low_cover(tick, to_target);
			if (bot->cover_crouch)
			{
				forward = 0.0f;
				side = 0.0f;
				tick->flags |= FLAG(_unit_control_crouch_modifier_bit);
				if (!(now % TICKS_PER_SECOND))
					mpbots_globals.play.cover_crouch_seconds++;
			}
		}
		else
		{
			bot->cover_crouch = FALSE;
			if (bot->pushing)
			{
				forward = 1.0f;
				side *= 0.5f;
			}
			else if (bot->strafe_crouched && tick->target_distance > 4.0f)
				tick->flags |= FLAG(_unit_control_crouch_modifier_bit);
		}

		tick->move_direction = (real)atan2((real)sin(to_target) * forward + (real)sin(to_target + MPBOTS_PI * 0.5f) * side,
			(real)cos(to_target) * forward + (real)cos(to_target + MPBOTS_PI * 0.5f) * side);
		tick->moving = TRUE;
		tick->throttle_scale = 1.0f;
#ifdef HALO_HALO2
		/* (Oddball on a Halo 2 level: a loose ball a few steps away on its
		floor is walked onto in the fight, as a player takes it; bots
		strafed beside one for seconds while they fought over it. CTF: the
		enemy flag, or its own lying away from home, the same. The triggers
		let go at it: mpbots_bot_update) */
		{
			real_point3d ball;

			if (!bot->held_objective && mpbots_takes_flag_at(bot, &tick->position, MPBOTS_FIGHT_BALL_REACH, 1.2f, &ball) &&
				!h2_bots_walk_blocked(tick->player->unit_index, &tick->position, &ball))
			{
				tick->move_direction = (real)atan2(ball.y - tick->position.y, ball.x - tick->position.x);
				mpbots_globals.play.h2_loose_steps++;
			}
		}
#endif
	}
	if (mpbots_random_real(bot) < skill->jump_chance * (now - bot->hurt_tick < 10 ? 3.0f : 1.0f) / TICKS_PER_SECOND)
		tick->flags |= FLAG(_unit_control_jump_bit);
}

/* ---------- port: grenades

A grenade thrown as a player throws one, by the fight's situation (weighed
every half second, a few seconds apart by skill): at an enemy just gone
behind cover or round a corner, where it was last seen; at a group of them;
at one in a vehicle or carrying the flag or the ball; a plasma grenade stuck
on one close up; and now and then at middle range, as before. Never where a
teammate would be caught (within four units of where it lands, or near the
throw), nor close enough to catch itself. The bot turns to it first, its aim
raised for the throw's arc (the unit's grenade velocity against the
projectile's gravity, the target's motion led by the skill's lead), held
through the wind-up to the release; its skill's aim error makes it less
true. */

enum
{
	_mpbots_grenade_reason_cover = 0,
	_mpbots_grenade_reason_group,
	_mpbots_grenade_reason_vehicle,
	_mpbots_grenade_reason_carrier,
	_mpbots_grenade_reason_stick,
	_mpbots_grenade_reason_range,
	NUMBER_OF_BOTS_GRENADE_REASONS,
};

/* the aim for a grenade from a point to another: its pitch for the lower of
the two arcs that reach it (the highest throw, 45 degrees, for one out of
reach) */
static real mpbots_grenade_pitch(long unit_index, short grenade_type, real_point3d const *from, real_point3d const *to)
{
	struct game_globals *globals = scenario_get_game_globals();
	struct unit_datum *unit = unit_get(unit_index);
	real speed, gravity = global_gravity, distance, rise, root;

	speed = unit_definition_get(unit->definition_index)->unit.grenade_velocity / TICKS_PER_SECOND;
	if (globals && grenade_type >= 0 && grenade_type < globals->grenades.count)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, grenade_type, struct game_globals_grenade);

		if (grenade->projectile.index != NONE)
			gravity *= projectile_definition_get(grenade->projectile.index)->projectile.air_gravity_scale;
	}
	distance = mpbots_distance2d(from, to);
	rise = to->z - from->z;
	if (speed <= 0.0f || gravity <= 0.0f || distance < 0.1f)
		return (real)atan2(rise, MAX(distance, 0.1f));
	root = speed * speed * speed * speed - gravity * (gravity * distance * distance + 2.0f * rise * speed * speed);
	if (root < 0.0f)
		return MPBOTS_PI * 0.25f;
	return (real)atan((speed * speed - (real)sqrt(root)) / (gravity * distance));
}

/* whether a teammate would be caught: within four units of where it lands,
or within two of the throw's first four units */
static boolean mpbots_grenade_friendly(struct player_datum *player, real_point3d const *eye, real_point3d const *point)
{
	struct data_iterator iterator;
	struct player_datum *other;
	boolean juggernaut_allies = FALSE;

#ifdef HALO_HALO2
	/* (Juggernaut on a Halo 2 level: everyone but the juggernaut is on the
	thrower's side, h2_bots.c) */
	juggernaut_allies = h2_bots_juggernaut_allies_game();
#endif
	if (!game_engine_has_teams() && !juggernaut_allies)
		return FALSE;
	data_iterator_new(&iterator, player_data);
	while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *object;
		real_vector3d to, along;
		real length, t;

		if (other == player || other->unit_index == NONE)
			continue;
		if (juggernaut_allies ? mpbots_is_enemy(player, other) : other->team_index != player->team_index)
			continue;
		object = object_get(other->unit_index);
		if (mpbots_distance3d(&object->object.position, point) < 4.0f)
			return TRUE;
		to.i = point->x - eye->x;
		to.j = point->y - eye->y;
		to.k = 0.0f;
		length = (real)sqrt(to.i * to.i + to.j * to.j);
		if (length < 0.1f)
			continue;
		along.i = object->object.position.x - eye->x;
		along.j = object->object.position.y - eye->y;
		t = (along.i * to.i + along.j * to.j) / length;
		if (t > 0.0f && t < 4.0f && (real)fabs(along.i * to.j - along.j * to.i) / length < 2.0f)
			return TRUE;
	}
	return FALSE;
}

/* the enemies within this distance of a point, but one */
static long mpbots_enemies_near(struct player_datum *player, long except_player_index, real_point3d const *point, real distance)
{
	struct data_iterator iterator;
	struct player_datum *other;
	long count = 0;

	data_iterator_new(&iterator, player_data);
	while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index == except_player_index || !mpbots_is_enemy(player, other) || other->unit_index == NONE)
			continue;
		if (mpbots_distance3d(&object_get(other->unit_index)->object.position, point) < distance)
			count++;
	}
	return count;
}

/* a grenade weighed (every half second) and, decided, thrown: turned to,
the throw pressed once aimed, the aim held to the release */
static void mpbots_grenade_update(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	long now = tick->now;
	struct unit_datum *unit = tick->unit;
	boolean frags = unit->unit.grenade_counts[0] > 0, plasmas = unit->unit.grenade_counts[1] > 0;

	/* (throwing: turned to it, pressed once aimed, held to the release) */
	if (bot->grenade_aim_tick)
	{
		real turn = tick->skill->turn_degrees_per_tick * MPBOTS_DEGREES;
		real yaw_off = mpbots_angle_difference(bot->grenade_yaw, bot->yaw), pitch_off = bot->grenade_pitch - bot->pitch;

		bot->yaw += PIN(yaw_off, -turn, turn);
		bot->pitch += PIN(pitch_off, -turn, turn);
		tick->action->desired_grenade_index = bot->grenade_type;
		/* (no firing meanwhile: the aim is the throw's) */
		tick->flags &= ~FLAG(_unit_control_weapon_primary_trigger_bit);
		if (!bot->grenade_press_tick && fabs(yaw_off) < 5.0f * MPBOTS_DEGREES && fabs(pitch_off) < 5.0f * MPBOTS_DEGREES &&
			now - bot->grenade_aim_tick >= 3)
		{
			tick->flags |= FLAG(_unit_control_throw_grenade_bit);
			bot->grenade_press_tick = now;
			mpbots_globals.play.grenades_by_reason[bot->grenade_reason]++;
			if (mpbots_tracing())
				platform_log("mpbots: trace bot %ld throws a grenade (%d, why %d) at tick %ld from (%.2f %.2f %.2f) to (%.2f %.2f %.2f) "
					"pitch %.0f", (long)(bot - mpbots_globals.bots) + 1, (int)bot->grenade_type, (int)bot->grenade_reason, now,
					tick->position.x, tick->position.y, tick->position.z, bot->grenade_point.x, bot->grenade_point.y,
					bot->grenade_point.z, bot->grenade_pitch / MPBOTS_DEGREES);
		}
		if ((bot->grenade_press_tick && now - bot->grenade_press_tick > 14) || now - bot->grenade_aim_tick > TICKS_PER_SECOND * 3 / 2)
			bot->grenade_aim_tick = 0;
		return;
	}
	if (now < bot->grenade_check_tick || now < bot->grenade_tick || (!frags && !plasmas) || bot->held_objective ||
		bot->target_player_index == NONE)
	{
		return;
	}
	bot->grenade_check_tick = now + TICKS_PER_SECOND / 2;
	{
		struct player_datum *target = player_try_and_get(bot->target_player_index);
		struct object_datum *target_object;
		boolean visible = now - bot->target_seen_tick <= 3;
		real_point3d point, const *eye;
		real distance;
		short reason = NONE, type;
		long target_weapon;

		if (!target || target->unit_index == NONE || now - bot->target_seen_tick > TICKS_PER_SECOND * 5 / 2 ||
			now - bot->target_first_seen_tick < mpbots_reaction_ticks(bot, tick->skill))
		{
			return;
		}
		target_object = object_get(target->unit_index);
		point = visible ? target_object->object.position : bot->target_last_position;
		eye = mpbots_tick_eye(tick);
		distance = mpbots_distance3d(eye, &point);
		target_weapon = mpbots_current_weapon(unit_get(target->unit_index));
		if (!visible && distance > 5.0f && distance < 18.0f)
			reason = _mpbots_grenade_reason_cover;
		else if (!visible)
			return;
		else if (target_object->object.parent_object_index != NONE && distance > 4.0f && distance < 22.0f)
			reason = _mpbots_grenade_reason_vehicle;
		else if (target_weapon != NONE && (weapon_is_flag(target_weapon) ||
			mpbots_weapon_value(weapon_get(target_weapon)->definition_index) < 0) && distance > 5.0f && distance < 20.0f)
		{
			reason = _mpbots_grenade_reason_carrier;
		}
		else if (distance > 6.0f && distance < 22.0f &&
			mpbots_enemies_near(tick->player, bot->target_player_index, &point, 3.5f) >= 1)
		{
			reason = _mpbots_grenade_reason_group;
		}
		else if (plasmas && distance > 3.0f && distance < 8.0f)
			reason = _mpbots_grenade_reason_stick;
		else if (distance > 7.0f && distance < 20.0f && mpbots_random_real(bot) < tick->skill->grenade_chance * 1.5f)
			reason = _mpbots_grenade_reason_range;
		if (reason == NONE)
			return;
		if (reason != _mpbots_grenade_reason_range && mpbots_random_real(bot) >= tick->skill->grenade_situation_chance)
			return;
		/* (a plasma for a stick and at a vehicle, else a frag first) */
		type = (reason == _mpbots_grenade_reason_stick || reason == _mpbots_grenade_reason_vehicle) ?
			(plasmas ? 1 : 0) : (frags ? 0 : 1);
		if (mpbots_grenade_friendly(tick->player, eye, &point))
		{
			mpbots_globals.play.grenades_held_back++;
			return;
		}
		/* (the target's motion led, by the skill's lead, over the flight) */
		if (visible)
		{
			real flight = MIN(distance / 0.6f, 45.0f) * tick->skill->lead;

#ifdef HALO_HALO2
			/* (a Halo 2 level's grenade goes off a set time after the
			throw, wherever it lands: led by that time - h2_bots.c) */
			{
				struct game_globals *globals = scenario_get_game_globals();

				if (globals && type >= 0 && type < globals->grenades.count)
				{
					flight = h2_bots_grenade_lead(
						TAG_BLOCK_GET_ELEMENT(&globals->grenades, type, struct game_globals_grenade)->projectile.index, flight,
						tick->skill->lead);
				}
			}
#endif
			point.x += target_object->object.translational_velocity.i * flight;
			point.y += target_object->object.translational_velocity.j * flight;
		}
		point.z += 0.2f;
		bot->grenade_point = point;
		bot->grenade_type = type;
		bot->grenade_reason = reason;
		bot->grenade_aim_tick = now;
		bot->grenade_press_tick = 0;
		bot->grenade_yaw = (real)atan2(point.y - eye->y, point.x - eye->x) +
			mpbots_random_signed(bot) * tick->skill->aim_error_degrees * 0.4f * MPBOTS_DEGREES;
		bot->grenade_pitch = mpbots_grenade_pitch(tick->player->unit_index, type, eye, &point) +
			mpbots_random_signed(bot) * tick->skill->aim_error_degrees * 0.3f * MPBOTS_DEGREES;
		bot->grenade_tick = now + (long)(TICKS_PER_SECOND * tick->skill->grenade_rest_seconds + 0.5f);
	}
}

/* port: a vehicle (not ridden) within `margin` of its bounding sphere */
static boolean mpbots_vehicle_near(real_point3d const *position, real margin)
{
	struct object_iterator iterator;
	struct object_datum *vehicle;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((vehicle = object_iterator_next(&iterator)) != NULL)
	{
		if (vehicle->object.parent_object_index == NONE &&
			mpbots_distance2d(&vehicle->object.bounding_sphere_center, position) < vehicle->object.bounding_sphere_radius + margin &&
			fabs(vehicle->object.bounding_sphere_center.z - position->z) < vehicle->object.bounding_sphere_radius + margin)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* walking to the goal, looking where it goes; there, a look about (and the
last bit straight onto a spot or an item); a reload when no one is about */
static void mpbots_bot_walk(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	real direction;

	if (mpbots_follow_path(bot, tick->player->unit_index, &tick->position, &direction))
	{
		real turn = 12.0f * MPBOTS_DEGREES;
		real off = mpbots_angle_difference(direction, bot->yaw);

		tick->move_direction = direction;
		tick->moving = TRUE;
#ifdef HALO_HALO2
		bot->h2_led_tick = tick->now;
		bot->h2_led_direction = direction;
#endif
		bot->yaw += PIN(off, -turn, turn);
		bot->pitch += PIN(-bot->pitch, -0.05f, 0.05f);
		/* (port: not onto a vehicle before it: a bot jumping its way to a
		Warthog it found no path to stood on its hood) */
		if (bot->climb_until_tick && tick->now < bot->climb_until_tick && (bot->climb_until_tick - tick->now) % 20 == 0 &&
			!mpbots_vehicle_near(&tick->position, 1.0f))
		{
			tick->flags |= FLAG(_unit_control_jump_bit);
		}
		if (bot->ladder_jump)
		{
			tick->flags |= FLAG(_unit_control_jump_bit);
			bot->ladder_jump = FALSE;
		}
	}
	else
	{
		bot->yaw += 2.0f * MPBOTS_DEGREES;
		/* (port: not at a spawn it waits at for its next item) */
		if ((bot->goal_kind == _mpbots_goal_roam && bot->plan_spawn == NONE) || bot->goal_kind == _mpbots_goal_enemy)
			bot->goal_kind = _mpbots_goal_none;
		/* (on to a spot that must be stood on) */
		if (bot->goal_kind == _mpbots_goal_objective && bot->goal_exact &&
			mpbots_distance2d(&bot->goal_point, &tick->position) > 0.15f)
		{
			tick->move_direction = (real)atan2(bot->goal_point.y - tick->position.y, bot->goal_point.x - tick->position.x);
			tick->moving = TRUE;
			tick->throttle_scale = 0.5f;
		}
		/* (at an item: on to it) */
		if (bot->goal_kind == _mpbots_goal_item)
		{
			struct object_datum *item = object_try_and_get_and_verify_type(bot->item_index, _object_mask_item);

			if (item && mpbots_distance2d(&item->object.position, &tick->position) > 0.3f)
			{
				tick->move_direction = (real)atan2(item->object.position.y - tick->position.y,
					item->object.position.x - tick->position.x);
				tick->moving = TRUE;
				tick->throttle_scale = 0.6f;
			}
		}
	}
	if (tick->weapon_index != NONE && mpbots_weapon_loaded(tick->weapon_index) < 0.4f &&
		tick->now - bot->target_seen_tick > TICKS_PER_SECOND * 2)
	{
		tick->flags |= FLAG(_unit_control_weapon_reload_bit);
	}
	/* port: standing at a vantage point or a defender's post: looking from
	one place it watches to another (mpbots_tactics.h) */
	if (!tick->moving)
		mpbots_tactics_look((long)(bot - mpbots_globals.bots), &tick->position, tick->now, &bot->yaw, &bot->pitch);
}

/* the bots in each other's way (a team's bots leaving their base by the same
door, Longest's, jammed in it a whole game, each going round the others):
the one with the higher index steps back from the other, while the other
moves, so that the first goes through */
static void mpbots_bot_yield(struct mpbots_bot *bot, long bot_index, struct mpbots_tick *tick)
{
	long index;

	if (!tick->moving || tick->fighting || tick->object->object.parent_object_index != NONE)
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

/* port: how well a weapon suits a fight at this distance: its value (a
power weapon's the more), less the further the distance is out of the band
it fights best in (a shotgun's within 5, a sniper rifle's from 8, a
rocket's from 5: close up it hurts its holder); an empty one none */
static real mpbots_weapon_for_range(long weapon_index, real distance)
{
	struct mpbots_weapon_kind const *kind;
	real fit = 1.0f;

	if (weapon_index == NONE || mpbots_weapon_empty(weapon_index))
		return -10.0f;
	kind = mpbots_weapon_kind(weapon_get(weapon_index)->definition_index);
	if (kind->value < 0)
		return -10.0f;
	if (distance < kind->band_near)
		fit -= MIN((kind->band_near - distance) / 3.0f, 2.0f);
	else if (distance > kind->band_far)
		fit -= MIN((distance - kind->band_far) / 6.0f, 2.0f);
	return (real)kind->value * 0.1f + (kind->power ? 0.3f : 0.0f) + fit;
}

/* weapons: the other one when this one is empty; at the weapon it fetches,
the action button (X) held, as a player holds it to swap a weapon (the swap:
players_update_before_game's player_handle_weapon_swap), let go now and
then, so that a second swap can follow a first. Port: in a fight, the one
of its two that suits the distance (a shotgun close, a sniper rifle far, the
rocket launcher not close up), a second and a half at least between changes;
at a weapon to pick up with both hands full, the one it keeps the less in
hand first, so that the swap drops it (a player drops the assault rifle, not
the rocket launcher) */
static void mpbots_bot_weapons(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	short current_slot = tick->unit->unit.current_weapon_index;
	boolean switching = FALSE;

	if (tick->weapon_index != NONE && mpbots_weapon_empty(tick->weapon_index))
	{
		short slot;

		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long other = tick->unit->unit.weapon_object_indices[slot];

			if (slot != current_slot && other != NONE && !mpbots_weapon_empty(other))
			{
				tick->action->desired_weapon_index = slot;
				switching = TRUE;
				break;
			}
		}
	}
	/* port: (the weapon for the range; not the game's flag or ball, which
	it does not put away) */
	else if (tick->fighting && tick->weapon_index != NONE && tick->now - bot->weapon_switch_tick > TICKS_PER_SECOND * 3 / 2 &&
		mpbots_weapon_value(weapon_get(tick->weapon_index)->definition_index) >= 0 && tick->now >= bot->burst_until_tick)
	{
		real here = mpbots_weapon_for_range(tick->weapon_index, tick->target_distance);
		short slot, best_slot = NONE;
		real best = here + 0.3f;

		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long other = tick->unit->unit.weapon_object_indices[slot];
			real suit;

			if (slot == current_slot || other == NONE)
				continue;
			suit = mpbots_weapon_for_range(other, tick->target_distance);
			if (suit > best)
			{
				best = suit;
				best_slot = slot;
			}
		}
		if (getenv("HALO_MPBOT_WEAPON_LOG") && !(tick->now % 15))
			platform_log("mpbots: weapon bot %ld dist %.1f current %s %.2f other %s best %d", (long)(bot - mpbots_globals.bots) + 1,
				tick->target_distance, tag_get_name(weapon_get(tick->weapon_index)->definition_index), here,
				tick->unit->unit.weapon_object_indices[!current_slot] != NONE ?
					tag_get_name(object_get(tick->unit->unit.weapon_object_indices[!current_slot])->definition_index) : "none",
				(int)best_slot);
		if (best_slot != NONE)
		{
			tick->action->desired_weapon_index = best_slot;
			bot->weapon_switch_tick = tick->now;
			mpbots_globals.play.range_switches++;
			switching = TRUE;
		}
	}
	if (bot->goal_kind == _mpbots_goal_item && !switching)
	{
		struct object_datum *item = object_try_and_get_and_verify_type(bot->item_index, _object_mask_weapon);

		if (item && item->object.parent_object_index == NONE &&
			mpbots_distance2d(&item->object.position, &tick->position) < 0.8f &&
			fabs(item->object.position.z - tick->position.z) < 1.2f)
		{
			short slot, held = 0, drop_slot = NONE;
			real drop_keep = REAL_MAX;

			/* port: (both hands full: the one kept the less in hand first) */
			for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
			{
				long weapon_index = tick->unit->unit.weapon_object_indices[slot];

				if (weapon_index == NONE)
					continue;
				held++;
				if (mpbots_weapon_keep(weapon_index) < drop_keep)
				{
					drop_keep = mpbots_weapon_keep(weapon_index);
					drop_slot = slot;
				}
			}
			if (held >= 2 && drop_slot != NONE && drop_slot != current_slot)
			{
				tick->action->desired_weapon_index = drop_slot;
				if (bot->item_press_tick != -1)
					mpbots_globals.play.drop_choices++;
				bot->item_press_tick = -1;
				return;
			}
			if (bot->item_press_tick == -1)
				bot->item_press_tick = 0;
			if (tick->now - bot->item_press_tick > TICKS_PER_SECOND)
				bot->item_press_tick = tick->now;
			if (bot->item_first_press_tick < bot->goal_tick)
				bot->item_first_press_tick = tick->now;
			if (tick->now - bot->item_press_tick < TICKS_PER_SECOND / 2)
				tick->flags |= FLAG(_unit_control_swap_weapons_bit);
		}
	}
}

/* port: what stands before a stuck bot, the way it walks (debug.txt's
moves line): a ray at its knees and one at its chest, half a unit on, against
the level, scenery, machines and vehicles (not the other bots); a low wall
when the first meets one and the second none. A vehicle is never a low wall:
jumped at, a bot ended up on a Warthog's hood or in its bed, walking on the
spot (most of Sidewinder's stuck moments, Dec 2026) - it is walked round */
#define MPBOTS_OBSTACLE_FLAGS (FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | \
	FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_vehicles_bit))

static boolean mpbots_collision_vehicle(struct collision_result const *collision)
{
	return collision->type == _collision_result_object &&
		object_try_and_get_and_verify_type(collision->object_index, _object_mask_vehicle) != NULL;
}

static short mpbots_stuck_obstacle(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	real_vector3d vector = { (real)cos(tick->move_direction) * 0.6f, (real)sin(tick->move_direction) * 0.6f, 0.0f };
	struct collision_result collision;
	real_point3d knee = tick->position, chest = tick->position;
	boolean low, high;

	(void)bot;
	knee.z += MPBOTS_KNEE_HEIGHT;
	chest.z += MPBOTS_CHEST_HEIGHT;
	low = collision_test_vector(MPBOTS_OBSTACLE_FLAGS, &knee, &vector, tick->player->unit_index, &collision);
	if (low && mpbots_collision_vehicle(&collision))
		return _mpbots_obstacle_tall;
	high = collision_test_vector(MPBOTS_OBSTACLE_FLAGS, &chest, &vector, tick->player->unit_index, &collision);
	return high ? _mpbots_obstacle_tall : low ? _mpbots_obstacle_low : _mpbots_obstacle_none;
}

/* port: whether the way a bot would step aside to is open: a ray at its
chest a unit to that side (the level, scenery, machines, vehicles) */
static boolean mpbots_side_open(struct mpbots_tick *tick, real direction)
{
	real_vector3d vector = { (real)cos(direction) * 1.0f, (real)sin(direction) * 1.0f, 0.0f };
	struct collision_result collision;
	real_point3d chest = tick->position;

	chest.z += MPBOTS_CHEST_HEIGHT;
	return !collision_test_vector(MPBOTS_OBSTACLE_FLAGS, &chest, &vector, tick->player->unit_index, &collision);
}

/* port: a vehicle the bot stands on (a Warthog's hood or bed, or its seat,
got out of where it stuck: the vehicle's middle below its feet) or is wedged
under (its middle less than a unit off): the way off it, from the middle out
or (on it) to its nearest seat's entrance */
static boolean mpbots_vehicle_under(struct mpbots_tick *tick, boolean toward_middle, real *direction, boolean *beneath)
{
	struct object_iterator iterator;
	struct object_datum *vehicle;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((vehicle = object_iterator_next(&iterator)) != NULL)
	{
		real dx = tick->position.x - vehicle->object.position.x, dy = tick->position.y - vehicle->object.position.y;

		real squared = dx * dx + dy * dy;

		if (vehicle->object.parent_object_index == NONE &&
			tick->position.z < vehicle->object.position.z + vehicle->object.bounding_sphere_radius &&
			((squared < vehicle->object.bounding_sphere_radius * vehicle->object.bounding_sphere_radius * 0.64f &&
				tick->position.z > vehicle->object.position.z - 0.1f) ||
			(squared < 0.8f && tick->position.z > vehicle->object.position.z - 1.0f)))
		{
			struct unit_definition *definition = unit_definition_get(vehicle->definition_index);
			real nearest = REAL_MAX;
			short seat_index;

			*direction = squared > 0.0001f ? (real)atan2(dy, dx) : tick->move_direction + MPBOTS_PI;
			*beneath = tick->position.z < vehicle->object.position.z - 0.1f;
			/* (on it, every other time: to the nearest seat's entrance, the
			way a player gets out - a Warthog's frame round its seats held a
			bot walking straight out from the middle) */
			for (seat_index = 0; !*beneath && !toward_middle && seat_index < definition->unit.seats.count; seat_index++)
			{
				real_point3d entrance, seat_point;
				real distance;

				if (unit_get_seat_entrance_point(tick->player->unit_index, iterator.index, seat_index, &entrance, &seat_point, NULL) &&
					(distance = mpbots_distance2d(&entrance, &tick->position)) < nearest && distance > 0.2f)
				{
					nearest = distance;
					*direction = (real)atan2(entrance.y - tick->position.y, entrance.x - tick->position.x);
				}
			}
			return TRUE;
		}
	}
	return FALSE;
}

/* port: a vehicle in a stuck bot's way (the ray at its chest or knees
meets one, or the biped last bumped one beside it): the way round it, along
its side - the side nearer the way the bot goes, or (`other`) the far one */
static boolean mpbots_vehicle_around(struct mpbots_tick *tick, boolean other, real *direction)
{
	real_vector3d vector = { (real)cos(tick->move_direction) * 0.6f, (real)sin(tick->move_direction) * 0.6f, 0.0f };
	struct collision_result collision;
	real_point3d knee = tick->position, chest = tick->position;
	struct biped_datum *biped = biped_try_and_get(tick->player->unit_index);
	struct object_datum *vehicle = NULL;
	real away, left, right;

	knee.z += MPBOTS_KNEE_HEIGHT;
	chest.z += MPBOTS_CHEST_HEIGHT;
	if ((collision_test_vector(MPBOTS_OBSTACLE_FLAGS, &chest, &vector, tick->player->unit_index, &collision) ||
		collision_test_vector(MPBOTS_OBSTACLE_FLAGS, &knee, &vector, tick->player->unit_index, &collision)) &&
		mpbots_collision_vehicle(&collision))
	{
		vehicle = object_get(collision.object_index);
	}
	else if (biped && biped->biped.bump_object_index != NONE)
	{
		vehicle = object_try_and_get_and_verify_type(biped->biped.bump_object_index, _object_mask_vehicle);
		if (vehicle && mpbots_distance2d(&vehicle->object.position, &tick->position) > vehicle->object.bounding_sphere_radius + 0.5f)
			vehicle = NULL;
	}
	if (!vehicle || vehicle->object.parent_object_index != NONE)
		return FALSE;
	away = (real)atan2(tick->position.y - vehicle->object.position.y, tick->position.x - vehicle->object.position.x);
	left = away + MPBOTS_PI * 0.5f;
	right = away - MPBOTS_PI * 0.5f;
	if (fabs(mpbots_angle_difference(right, tick->move_direction)) < fabs(mpbots_angle_difference(left, tick->move_direction)))
	{
		real swap = left;

		left = right;
		right = swap;
	}
	*direction = other ? right : left;
	if (!mpbots_side_open(tick, *direction))
		*direction = other ? left : right;
	/* (a little off its side too, round its corners) */
	*direction = mpbots_angle_difference(*direction + mpbots_angle_difference(away, *direction) * 0.25f, 0.0f);
	return TRUE;
}

/* port: the goal given up after three times stuck: not gone for again a
while (as one it finds no way to), another roaming place */
static void mpbots_goal_give_up(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	long now = tick->now;

	mpbots_globals.stuck_giveups++;
	switch (bot->goal_kind)
	{
	case _mpbots_goal_item:
		mpbots_item_set_unreachable(bot, bot->item_index);
		break;
	case _mpbots_goal_objective:
		bot->objective_rest_until_tick = now + TICKS_PER_SECOND * 5;
		break;
	case _mpbots_goal_enemy:
		bot->hunt_rest_until_tick = now + TICKS_PER_SECOND * 3;
		break;
	case _mpbots_goal_vehicle:
		/* port: (the vehicle let be a while, as one given up on the way:
		kept, its seat was its goal again the next tick, a Warthog parked
		against a wall walked into until the 25 s ran out) */
		if (bot->vehicle_index != NONE)
			mpbots_vehicle_avoid(bot, bot->vehicle_index, TICKS_PER_SECOND * 30);
		mpbots_vehicle_forget(bot);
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
once (five ticks barely moving, a look ahead), before it is stuck. In a
fight the walk is the strafe's: blocked half a second, the strafe turns
the other way (it was stuck there, its goal and path dropped, before) */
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

	if (tick->fighting)
	{
		if (now - bot->fight_block_tick >= TICKS_PER_SECOND / 2)
		{
			if (tick->moving && !airborne && mpbots_distance2d(&tick->position, &bot->fight_block_position) < 0.25f)
			{
				mpbots_globals.play.fight_blocks++;
				bot->strafe_sign = -bot->strafe_sign;
				bot->strafe_until_tick = now + TICKS_PER_SECOND / 2 + (long)(mpbots_random(bot) % (TICKS_PER_SECOND / 2));
			}
			bot->fight_block_tick = now;
			bot->fight_block_position = tick->position;
		}
		/* (the walk's clock from the fight's end) */
		bot->stuck_position = tick->position;
		bot->stuck_tick = now;
		bot->stuck_count = 0;
		bot->slow_ticks = 0;
		bot->unstick_until_tick = 0;
		return;
	}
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
			real off_direction;
			boolean beneath = FALSE;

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
				platform_log("mpbots: stuck bot %ld: hop %ld (kind %d)%s, step (%.1f %.1f %.1f), path tick %ld ago, shortcut %d",
					(long)(bot - mpbots_globals.bots) + 1, bot->hop_index,
					bot->hop_index != NONE ? (int)ai_nav_hop_get(bot->hop_index)->kind : -1, bot->via_teleporter ? " via" : "",
					bot->path.steps[(long)bot->path.step_index].point.x, bot->path.steps[(long)bot->path.step_index].point.y,
					bot->path.steps[(long)bot->path.step_index].point.z, now - bot->path_tick, (int)bot->shortcut_phase);
			bot->path.valid = FALSE;
			bot->unstick_jump = FALSE;
#ifdef HALO_HALO2
			/* (a Halo 2 level: a machine or scenery walked into is learnt to be
			in the way then, not only when no path is built round it - its
			machines carry no obstacle flag, and Zanzibar's shut house gate held
			the bots walking into it a hundred times a game: h2_bots.c) */
			{
				long into = tick->object->object.parent_object_index == NONE ?
					h2_bots_walked_into(tick->player->unit_index, &tick->position, tick->move_direction) : NONE;

				/* (past the list of those learnt - Zanzibar's crates and drums
				filled it as every game started - closed all the same) */
				if (into != NONE && !mpbots_paths_learned(into) && !mpbots_object_holds(object_get(into), &bot->goal_point))
				{
					if (mpbots_paths.learned_count < (long)NUMBEROF(mpbots_paths.learned))
						mpbots_paths_close_object(into, "walked into");
					else
						ai_nav_close_object(into, "walked into");
				}
			}
#endif
			/* (stuck again and again going for the same goal: a second free
			between starts stuck_count over each time, so the third-stuck
			give-up never came. The fourth stuck within 20 s of the one before
			going for the same goal gives it up all the same) */
			if (bot->stuck_goal_count > 0 && now - bot->stuck_goal_tick <= TICKS_PER_SECOND * 20 &&
				mpbots_distance3d(&bot->stuck_goal_point, &bot->goal_point) < 1.5f)
			{
				bot->stuck_goal_count++;
			}
			else
				bot->stuck_goal_count = 1;
			bot->stuck_goal_point = bot->goal_point;
			bot->stuck_goal_tick = now;
			if (bot->stuck_goal_count >= 4 && bot->stuck_count < 3)
			{
				if (getenv("HALO_MPBOT_STUCK_LOG"))
					platform_log("mpbots: stuck bot %ld: goal %d (%.1f %.1f %.1f) given up after %d stucks going for it",
						(long)(bot - mpbots_globals.bots) + 1, (int)bot->goal_kind, bot->goal_point.x, bot->goal_point.y,
						bot->goal_point.z, (int)bot->stuck_goal_count);
				bot->stuck_goal_count = 0;
				bot->stuck_count = 3;
			}
			if (mpbots_vehicle_under(tick, (boolean)!(bot->stuck_count & 1), &off_direction, &beneath))
			{
				/* port: (on a vehicle: off it, jumping, before anything else -
				walked on, a hood held a bot a minute; wedged under one, out
				crouching) */
				mpbots_globals.stuck_vehicle++;
				bot->unstick_direction = off_direction;
				bot->unstick_until_tick = now + TICKS_PER_SECOND;
				bot->unstick_jump = !beneath;
				if (beneath)
				{
					bot->crouch_from_tick = now;
					bot->crouch_until_tick = now + TICKS_PER_SECOND;
				}
				if (bot->stuck_count >= 3)
					bot->stuck_count = 2;
			}
			else if (bot->stuck_count >= 3)
				mpbots_goal_give_up(bot, tick);
			else if (mpbots_vehicle_around(tick, bot->stuck_count > 1, &off_direction))
			{
				/* port: (a vehicle in the way - the searches walk through
				parked ones: along its side a second, no jump) */
				bot->unstick_direction = off_direction;
				bot->unstick_until_tick = now + TICKS_PER_SECOND;
				bot->unstick_jump = FALSE;
			}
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

/* ---------- vehicles (port)

The bots' own: the campaign's AI gets in, drives and guns through its actors
(action_vehicle.c, actor_moving.c), which a bot - a player, with no actor -
has not; a bot gets in and drives with a player's controls, as its seats and
ways are weighed there. */

/* port: a teammate bot going for a seat the bot is much nearer to
(MPBOTS_VEHICLE_TAKE_OVER), which it takes over: a Scorpion a bot set off for
from 45 units away goes to the bot that spawns beside it. Teammates alone (a
free-for-all's bots keep what they go for); the other bot, on foot as any
going for a seat is, lets it go (mpbots_vehicle_consider) and looks again in a
while; it can never take it back, being further from it */
static boolean mpbots_seat_take_over(struct mpbots_bot const *bot, struct mpbots_bot const *other, long vehicle_index,
	real distance)
{
	struct object_datum *unit = object_try_and_get(other->unit_index);

	return unit && game_engine_has_teams() &&
		player_get(other->player_index)->team_index == player_get(bot->player_index)->team_index &&
		mpbots_distance2d(&unit->object.position, &object_get(vehicle_index)->object.position) >
			distance + MPBOTS_VEHICLE_TAKE_OVER;
}

/* port: a seat whose entrance a wall stands against - the level, scenery
or a machine between the vehicle's middle and a biped's width past the
entrance (a Warthog left against a wall or a rock): bots walked into its
side to no end, one after another */
static boolean mpbots_seat_entrance_walled(long unit_index, long vehicle_index, short seat_index)
{
	struct object_datum *vehicle = object_get(vehicle_index);
	real_point3d entrance, seat_point, start = vehicle->object.bounding_sphere_center;
	real_vector3d vector;
	struct collision_result collision;
	real length;

	if (!unit_get_seat_entrance_point(unit_index, vehicle_index, seat_index, &entrance, &seat_point, NULL))
		return FALSE;
	start.z = entrance.z + MPBOTS_CHEST_HEIGHT;
	vector.i = entrance.x - start.x;
	vector.j = entrance.y - start.y;
	vector.k = 0.0f;
	length = (real)sqrt(vector.i * vector.i + vector.j * vector.j);
	if (length < 0.01f)
		return FALSE;
	vector.i *= (length + 0.4f) / length;
	vector.j *= (length + 0.4f) / length;
	return collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
		&start, &vector, vehicle_index, &collision);
}

/* on foot: a vehicle to go for, looked for once a second (port: at once as
it spawns) while the bot's goal is a long way off
(MPBOTS_VEHICLE_GOAL_DISTANCE) and no fight is close, nor does it carry the
flag or the ball: an empty Warthog, Ghost or Scorpion standing still on its
way, its driver's seat, as its kind is worth (mpbots_vehicle_worths: a
Scorpion 50 units off, or 20 in any direction, 30 fresh from its base; a
Warthog 30 off, most of the way to the goal and not further from it than
the bot is); a Warthog a teammate drives (a bot, which waits; a player,
stopped), its gunner's seat, else a passenger's; or an empty vehicle on its
side close by, to right. A seat it can enter as a player does
(unit_can_enter_seat: no enemy in the vehicle; an animation for the seat),
none another bot goes for (port: but a teammate's much further from it,
mpbots_seat_take_over); the nearest, a Scorpion's before a Ghost's before a
Warthog's driver's seat by their worth, a gunner's seat before a
passenger's, as the campaign's AI weighs them
(action_vehicle_evaluate_seat). The walk there given up on after 25 s, or
longer for one far (mpbots_vehicle_approach) */
static void mpbots_vehicle_consider(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	struct object_iterator iterator;
	long now = tick->now;
	long unit_index = tick->player->unit_index;
	real goal_distance, best_score = REAL_MAX, best_distance = 0.0f;
	long best_index = NONE;
	short best_seat = NONE;
	struct mpbots_bot *best_claimer = NULL;
	boolean fresh;

	if (bot->vehicle_index != NONE || now < bot->vehicle_check_tick || now < bot->vehicle_rest_until_tick)
		return;
	bot->vehicle_check_tick = now + TICKS_PER_SECOND;
	/* (the setting looked at once a second: a configuration lookup) */
	if (!mpbots_vehicles_enabled())
		return;
	if (bot->goal_kind == _mpbots_goal_none || bot->goal_kind == _mpbots_goal_item || bot->held_objective ||
		(tick->fighting && tick->target_distance < 15.0f))
	{
		return;
	}
	goal_distance = mpbots_distance2d(&bot->goal_point, &tick->position);
	if (goal_distance < MPBOTS_VEHICLE_GOAL_DISTANCE)
		return;
	fresh = now - bot->spawn_tick < TICKS_PER_SECOND * MPBOTS_VEHICLE_FRESH_SECONDS;
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while (object_iterator_next(&iterator))
	{
		struct unit_datum *vehicle = unit_get(iterator.index);
		struct unit_definition *definition;
		real distance, speed, close, reach;
		short seat_index, kind;
		boolean friendly_driver, bot_driver;

		if (TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ||
			TEST_FLAG(vehicle->unit.flags, _unit_not_enterable_by_player_bit) ||
			(iterator.index == bot->vehicle_avoid_index && now < bot->vehicle_avoid_until_tick) ||
			!mpbots_vehicle_drivable(iterator.index) ||
			(mpbots_vehicle_failed_rule() && mpbots_vehicle_failed(iterator.index, &vehicle->object.position)))
		{
			continue;
		}
		kind = mpbots_vehicle_kind(iterator.index);
		close = fresh ? MAX(mpbots_vehicle_worths[kind].close + 10.0f, 15.0f) : mpbots_vehicle_worths[kind].close;
		reach = MIN(mpbots_vehicle_worths[kind].reach, MAX(close, goal_distance * mpbots_vehicle_worths[kind].share));
		distance = mpbots_distance2d(&vehicle->object.position, &tick->position);
		if (distance > reach || (distance > close &&
			mpbots_distance2d(&vehicle->object.position, &bot->goal_point) > goal_distance + mpbots_vehicle_worths[kind].slack))
		{
			continue;
		}
		/* (on its side, no one in it: righted first, as a player does) */
		if (vehicle->object.up.k < 0.5f)
		{
			if (!mpbots_vehicle_has_riders(iterator.index) && distance < 15.0f && distance + 10.0f < best_score &&
				!mpbots_seat_claimer(iterator.index, NONE, bot))
			{
				best_score = distance + 10.0f;
				best_index = iterator.index;
				best_seat = NONE;
				best_claimer = NULL;
				best_distance = distance;
			}
			continue;
		}
		speed = magnitude3d(&vehicle->object.translational_velocity);
		friendly_driver = mpbots_vehicle_friendly_driver(iterator.index, tick->player, &bot_driver);
		definition = unit_definition_get(vehicle->definition_index);
		for (seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
		{
			short seat_kind = mpbots_seat_kind(iterator.index, seat_index);
			real score = distance;
			struct mpbots_bot *claimer;

			if (mpbots_seat_boarding(iterator.index, seat_index))
				continue;
			if (seat_kind == _mpbots_seat_driver)
			{
				if (vehicle->unit.driver_object_index != NONE || speed > 0.03f)
					continue;
				score -= mpbots_vehicle_worths[kind].bonus;
			}
			else
			{
				if (!friendly_driver || (!bot_driver && speed > 0.03f) ||
					mpbots_vehicle_definition(iterator.index)->vehicle_type != _mpbots_vehicle_type_human_jeep)
				{
					continue;
				}
				score += seat_kind == _mpbots_seat_gunner ? -3.5f : 3.0f;
			}
			if (score >= best_score || mpbots_seat_occupant(iterator.index, seat_index) != NONE)
				continue;
			claimer = mpbots_seat_claimer(iterator.index, seat_index, bot);
			if ((claimer && !mpbots_seat_take_over(bot, claimer, iterator.index, distance)) ||
				!unit_has_animation_to_enter_seat(unit_index, iterator.index, seat_index) ||
				!unit_can_enter_seat(unit_index, iterator.index, seat_index, NULL) ||
				mpbots_seat_entrance_walled(unit_index, iterator.index, seat_index))
			{
				continue;
			}
			best_score = score;
			best_index = iterator.index;
			best_seat = seat_index;
			best_claimer = claimer;
			best_distance = distance;
		}
	}
	if (best_index == NONE)
		return;
	if (best_claimer)
	{
		if (best_claimer->goal_kind == _mpbots_goal_vehicle)
		{
			best_claimer->goal_serial++;
			best_claimer->path.valid = FALSE;
		}
		mpbots_vehicle_forget(best_claimer);
		best_claimer->vehicle_check_tick = now + TICKS_PER_SECOND * 3;
		mpbots_globals.vehicle_take_overs++;
	}
	bot->vehicle_index = best_index;
	bot->vehicle_seat_index = best_seat;
	bot->vehicle_flip = best_seat == NONE;
	bot->vehicle_tick = now;
	/* (the walk there: some 2 units a second, and a while; 25 s at least) */
	bot->vehicle_deadline_tick = now + TICKS_PER_SECOND * (long)MAX(25.0f, best_distance / 1.6f + 8.0f);
	bot->vehicle_near_tick = 0;
	bot->vehicle_far_ticks = 0;
	bot->vehicle_presses = 0;
	bot->vehicle_press_tick = 0;
	mpbots_vehicle_goal(bot, unit_index);
}

/* port: on foot, a turret to man (mpbots_turret_seat), looked for once a
second while an enemy it saw in the last five seconds is about, nor does it
carry the flag or the ball, go for a powerup or a vehicle: the nearest
turret (of the map's: mpbots_powerups_find) no further than MPBOTS_TURRET_REACH,
the enemy no further from it than MPBOTS_TURRET_RANGE, upright, alive and
enterable, its seat empty, no other bot's, and one it can enter as a player
does (unit_can_enter_seat: no enemy on it; an animation for the seat); not
one it got off a while ago. Then it goes for the seat as for any vehicle's
(mpbots_vehicle_approach) */
static void mpbots_turret_consider(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	long now = tick->now;
	long unit_index = tick->player->unit_index;
	long index, best_index = NONE;
	short best_seat = NONE;
	real best_distance = MPBOTS_TURRET_REACH;

	if (mpbots_globals.turret_count <= 0 || bot->vehicle_index != NONE || now < bot->turret_check_tick ||
		now < bot->vehicle_rest_until_tick || bot->held_objective || bot->target_player_index == NONE ||
		now - bot->target_seen_tick > TICKS_PER_SECOND * 5 ||
		(bot->goal_kind == _mpbots_goal_item && bot->item_powerup != _mpbots_powerup_none))
	{
		return;
	}
	bot->turret_check_tick = now + TICKS_PER_SECOND;
	if (!mpbots_vehicles_enabled())
		return;
	for (index = 0; index < mpbots_globals.turret_count; index++)
	{
		long vehicle_index = mpbots_globals.turret_indices[index];
		struct unit_datum *vehicle = (struct unit_datum *)object_try_and_get_and_verify_type(vehicle_index, _object_mask_vehicle);
		real distance;
		short seat_index;

		if (!vehicle || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ||
			TEST_FLAG(vehicle->unit.flags, _unit_not_enterable_by_player_bit) || vehicle->object.up.k < 0.5f ||
			(vehicle_index == bot->vehicle_avoid_index && now < bot->vehicle_avoid_until_tick))
		{
			continue;
		}
		distance = mpbots_distance3d(&vehicle->object.position, &tick->position);
		if (distance >= best_distance ||
			mpbots_distance3d(&vehicle->object.position, &bot->target_last_position) > MPBOTS_TURRET_RANGE)
		{
			continue;
		}
		/* port: (a Halo 3 level: not from where another bot gave it up below it a while ago - the way it
		knows from there is one it does not climb; from another side, as any) */
		if (halo3_mode_active() && mpbots_turret_failure_near(vehicle_index, &tick->position, MPBOTS_TURRET_FAILURE_REACH))
		{
			mpbots_globals.turret_failure_skips++;
			continue;
		}
		seat_index = mpbots_turret_seat(vehicle_index);
		if (seat_index == NONE || mpbots_seat_occupant(vehicle_index, seat_index) != NONE ||
			mpbots_seat_claimer(vehicle_index, seat_index, bot) ||
			!unit_has_animation_to_enter_seat(unit_index, vehicle_index, seat_index) ||
			!unit_can_enter_seat(unit_index, vehicle_index, seat_index, NULL))
		{
			continue;
		}
		best_distance = distance;
		best_index = vehicle_index;
		best_seat = seat_index;
	}
	if (best_index == NONE)
		return;
	bot->vehicle_index = best_index;
	bot->vehicle_seat_index = best_seat;
	bot->vehicle_flip = FALSE;
	bot->vehicle_turret = TRUE;
	bot->vehicle_tick = now;
	bot->vehicle_deadline_tick = now + TICKS_PER_SECOND * 25;
	bot->vehicle_near_tick = 0;
	bot->vehicle_far_ticks = 0;
	bot->vehicle_presses = 0;
	bot->vehicle_press_tick = 0;
	mpbots_vehicle_goal(bot, unit_index);
}

/* port: the level between a bot's chest and a point (the structure alone:
vehicles and other objects are walked round) */
static boolean mpbots_wall_between(struct mpbots_tick *tick, real_point3d const *point)
{
	struct collision_result collision;
	real_point3d chest = tick->position;
	real_vector3d vector;

	chest.z += MPBOTS_CHEST_HEIGHT;
	vector.i = point->x - chest.x;
	vector.j = point->y - chest.y;
	vector.k = point->z + MPBOTS_CHEST_HEIGHT - chest.z;
	return collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&chest, &vector, tick->player->unit_index, &collision);
}

/* port: the seat a bot goes for within unit_enter_seat's reach of it now
(below: a metre from the seat's entrance or the seat, a little less) */
static boolean mpbots_seat_in_reach(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	real_point3d entrance, seat_point;

	if (bot->vehicle_flip || !unit_get_seat_entrance_point(tick->player->unit_index, bot->vehicle_index,
		bot->vehicle_seat_index, &entrance, &seat_point, NULL))
	{
		return FALSE;
	}
	return MIN(mpbots_distance3d(&entrance, &tick->object->object.bounding_sphere_center),
		mpbots_distance3d(&seat_point, &tick->object->object.bounding_sphere_center)) < 0.9f;
}

/* on foot, near the vehicle it goes for: the last bit straight to the
seat's entrance (the path brings it near), round the vehicle when its middle
is in the way (action_vehicle_find_destination's way: to beside it), then
still, and in (below); a vehicle on its side, gone up to and righted with
the action button, as a player rights one (a press, not held). Given up on
after a while on the way, or trying to no end */
static void mpbots_vehicle_approach(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	struct object_datum *vehicle;
	real_point3d const *target = &bot->vehicle_entrance;
	real_point3d const *position = &tick->position;
	real distance, reach;
	long now = tick->now;

	if (bot->vehicle_index == NONE || bot->goal_kind != _mpbots_goal_vehicle)
		return;
	vehicle = object_try_and_get_and_verify_type(bot->vehicle_index, _object_mask_vehicle);
	if (!vehicle)
	{
		mpbots_vehicle_forget(bot);
		return;
	}
	/* port: (a Halo 3 turret: given up as Halo 3's AI gives up a seat it goes for - actors.cpp,
	actor_vehicle_update, its "entering" state: a timer that runs while the actor is further than 5 units
	from the vehicle (distance squared 25), and at k_vehicle_enter_timeout_seconds, 10 s, the vehicle let
	go -, and at once where another bot gave it up below it, the way up from there one it does not
	climb. Not the 25 s of any vehicle, bot after bot. Halo 1 games as before) */
	if (bot->vehicle_turret && halo3_mode_active())
	{
		if (mpbots_distance3d(&vehicle->object.position, position) > 5.0f)
			bot->vehicle_far_ticks++;
		if (bot->vehicle_far_ticks > TICKS_PER_SECOND * MPBOTS_TURRET_ENTER_SECONDS)
		{
			mpbots_turret_give_up(bot, position, "not near it in 10 s", mpbots_distance3d(target, position),
				(boolean)(target->z - position->z > 1.5f));
			return;
		}
		if (target->z - position->z > 1.5f && mpbots_turret_failure_near(bot->vehicle_index, position, 1.5f))
		{
			mpbots_turret_give_up(bot, position, "where another gave it up", mpbots_distance3d(target, position), TRUE);
			return;
		}
	}
	if (now > bot->vehicle_deadline_tick || bot->vehicle_presses > 10)
	{
		/* (port: debug.txt's; every bot leaving it be a while too was
		tried, Oct 2026: on Sidewinder, whose Scorpions stick where some
		bots get in and others do not, the bots rode them less) */
		mpbots_globals.vehicle_giveups++;
		platform_log("mpbots: bot %ld gave up on %s (%s), %.1f away", (long)(bot - mpbots_globals.bots) + 1,
			tag_get_name(vehicle->definition_index), bot->vehicle_presses > 10 ? "no way in" : "too long on the way",
			mpbots_distance2d(&bot->vehicle_entrance, &tick->position));
		mpbots_vehicle_avoid(bot, bot->vehicle_index, TICKS_PER_SECOND * 30);
		mpbots_vehicle_forget(bot);
		return;
	}
	/* port: (a Halo 3 turret above it that it has come no nearer to in 4 s, nor walked 2 units from
	where it stood - Valhalla's on its rock, the bot below the rock's face jumping at it, the search's
	nearest point to the seat there: given up and left be a while, not its whole 25 s, nor the next bot
	the same. A bot walking round to a ramp keeps on. Halo 1 games as before) */
	if (bot->vehicle_turret && halo3_mode_active())
	{
		real away = mpbots_distance3d(target, position);

		if (!bot->vehicle_near_tick || away < bot->vehicle_near_distance - 0.5f ||
			mpbots_distance2d(&bot->vehicle_near_point, position) > 2.0f)
		{
			bot->vehicle_near_distance = away;
			bot->vehicle_near_tick = now;
			bot->vehicle_near_point = *position;
		}
		else if (now - bot->vehicle_near_tick > TICKS_PER_SECOND * 4 && target->z - position->z > 1.5f)
		{
			mpbots_turret_give_up(bot, position, "stuck below it", away, TRUE);
			return;
		}
	}
	distance = mpbots_distance2d(target, position);
	/* (port: a turret's entrance may lie against its mount, never quite
	reached: nearer than a seat's reach, unit_find_nearby_seat's metre) */
	reach = bot->vehicle_flip ? vehicle->object.bounding_sphere_radius * 0.8f : bot->vehicle_turret ? 0.85f : 0.45f;
	if (distance > 4.0f || fabs(target->z - position->z) > 2.5f)
		return;
	/* port: (the seat already in reach, as a player sees the prompt - the
	entrance on a Warthog's far side, pushed against its body, is never
	walked to: the bot climbed onto the hood) */
	if (distance > reach && mpbots_seat_in_reach(bot, tick))
		reach = distance;
	/* port: (a wall between it and the entrance - a Warthog parked against
	its base's side: the path round, not straight at the wall) */
	if (distance > reach && mpbots_wall_between(tick, target))
		return;
	if (distance > reach)
	{
		real_point3d aim = *target;
		real to_target_i = target->x - position->x, to_target_j = target->y - position->y;
		real to_vehicle_i = vehicle->object.position.x - position->x, to_vehicle_j = vehicle->object.position.y - position->y;
		real length_squared = to_target_i * to_target_i + to_target_j * to_target_j;
		real t = (to_target_i * to_vehicle_i + to_target_j * to_vehicle_j) / MAX(length_squared, 0.0001f);
		/* (how wide the vehicle is this way: its middle to the entrance) */
		real radius = mpbots_distance2d(&vehicle->object.position, target);

		if (!bot->vehicle_flip && distance > 1.2f && t > 0.0f && t < 1.2f &&
			fabs(to_target_i * to_vehicle_j - to_target_j * to_vehicle_i) / (real)sqrt(MAX(length_squared, 0.0001f)) < radius * 0.9f)
		{
			real side_i = -to_target_j, side_j = to_target_i;
			real side_length = (real)sqrt(side_i * side_i + side_j * side_j);

			if (side_i * to_vehicle_i + side_j * to_vehicle_j > 0.0f)
			{
				side_i = -side_i;
				side_j = -side_j;
			}
			aim.x = vehicle->object.position.x + side_i / MAX(side_length, 0.0001f) * radius * 1.1f;
			aim.y = vehicle->object.position.y + side_j / MAX(side_length, 0.0001f) * radius * 1.1f;
		}
		tick->move_direction = (real)atan2(aim.y - position->y, aim.x - position->x);
		/* port: (the vehicle's body still before it, at a corner say -
		Sidewinder's Warthogs at their spawns, gone for from the front:
		along its side, the way nearer the entrance, until the way is clear) */
		if (!bot->vehicle_flip)
		{
			real_point3d chest = *position;
			real_vector3d ahead;
			struct collision_result collision;

			chest.z += MPBOTS_CHEST_HEIGHT;
			ahead.i = (real)cos(tick->move_direction) * MIN(distance, 1.0f);
			ahead.j = (real)sin(tick->move_direction) * MIN(distance, 1.0f);
			ahead.k = 0.0f;
			if (collision_test_vector(MPBOTS_OBSTACLE_FLAGS, &chest, &ahead, tick->player->unit_index, &collision) &&
				collision.type == _collision_result_object && collision.object_index == bot->vehicle_index)
			{
				real away = (real)atan2(position->y - vehicle->object.position.y, position->x - vehicle->object.position.x);
				real left = away + MPBOTS_PI * 0.55f, right = away - MPBOTS_PI * 0.55f;

				tick->move_direction = fabs(mpbots_angle_difference(left, tick->move_direction)) <
					fabs(mpbots_angle_difference(right, tick->move_direction)) ? left : right;
			}
		}
		tick->moving = TRUE;
		tick->throttle_scale = distance < 1.5f ? 0.45f : 1.0f;
		bot->yaw += PIN(mpbots_angle_difference(tick->move_direction, bot->yaw), -12.0f * MPBOTS_DEGREES, 12.0f * MPBOTS_DEGREES);
		return;
	}
	tick->moving = FALSE;
	bot->yaw += PIN(mpbots_angle_difference((real)atan2(vehicle->object.position.y - position->y,
		vehicle->object.position.x - position->x), bot->yaw), -12.0f * MPBOTS_DEGREES, 12.0f * MPBOTS_DEGREES);
	/* (still, and the vehicle not turning: player_examine_nearby_vehicle's
	rule) */
	if (magnitude_squared3d(&tick->object->object.translational_velocity) >= 0.01f ||
		magnitude_squared3d(&vehicle->object.angular_velocity) >= 0.01f || now - bot->vehicle_press_tick <= 10)
	{
		return;
	}
	bot->vehicle_press_tick = now;
	bot->vehicle_presses++;
	if (bot->vehicle_flip)
	{
		tick->flags |= FLAG(_unit_control_action_bit);
		return;
	}
	/* its own seat: the action button takes the seat nearest the player
	(unit_find_nearby_seat), and a Warthog's three are close together - a bot
	going for the driver's seat got the passenger's, and sat waiting for a
	driver - so the bot gets into the seat it chose, as the campaign's AI
	does (action_vehicle_perform: unit_enter_seat), where a player could:
	within a metre of the seat's entrance or the seat (unit_find_nearby_seat's
	reach), the vehicle upright and enterable, a seat that wants a driver
	only with one, and none in it nor an enemy in the vehicle
	(unit_can_enter_seat, in unit_enter_seat) */
	{
		long unit_index = tick->player->unit_index;
		struct unit_datum *vehicle_unit = unit_get(bot->vehicle_index);
		struct unit_definition *definition = unit_definition_get(vehicle_unit->definition_index);
		struct unit_seat *seat;
		real_point3d entrance, seat_point;

		if (bot->vehicle_seat_index < 0 || bot->vehicle_seat_index >= definition->unit.seats.count)
			return;
		seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, bot->vehicle_seat_index, struct unit_seat);
		if (vehicle->object.up.k < 0.5f || TEST_FLAG(vehicle_unit->unit.flags, _unit_not_enterable_by_player_bit) ||
			(TEST_FLAG(seat->flags, 9) && vehicle_unit->unit.driver_object_index == NONE) ||
			!unit_get_seat_entrance_point(unit_index, bot->vehicle_index, bot->vehicle_seat_index, &entrance, &seat_point, NULL) ||
			MIN(mpbots_distance3d(&entrance, &tick->object->object.bounding_sphere_center),
				mpbots_distance3d(&seat_point, &tick->object->object.bounding_sphere_center)) >= 1.0f)
		{
			return;
		}
#ifdef HALO_HALO2
		/* (a Halo 3 film records it: halo2/h3_film.c) */
		{
			void h3_film_bot_enters_seat(long unit_index, long vehicle_index, long seat_index);

			h3_film_bot_enters_seat(unit_index, bot->vehicle_index, bot->vehicle_seat_index);
		}
#endif
		unit_enter_seat(unit_index, bot->vehicle_index, bot->vehicle_seat_index);
	}
}

/* a teammate bot on its way to a seat of the vehicle, near (the driver
waits for it, a while) */
static boolean mpbots_vehicle_boarding(struct mpbots_bot *bot, long vehicle_index)
{
	struct object_datum *vehicle = object_get(vehicle_index);
	long index;

	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		struct mpbots_bot *other = &mpbots_globals.bots[index];
		struct object_datum *unit;

		if (other == bot || other->player_index == NONE || other->unit_index == NONE ||
			other->vehicle_index != vehicle_index || other->vehicle_flip ||
			game_time_get() - other->vehicle_tick > TICKS_PER_SECOND * 12)
		{
			continue;
		}
		unit = object_try_and_get(other->unit_index);
		if (unit && mpbots_distance2d(&unit->object.position, &vehicle->object.position) < 25.0f)
			return TRUE;
	}
	return FALSE;
}

/* driving: the direction to its goal along its path (the searches as on
foot, from where the vehicle is, as wide as it is: mpbots_search_ask), a step
passed once the vehicle is near it; FALSE with nowhere to go (there) */
static boolean mpbots_drive_path(struct mpbots_bot *bot, struct mpbots_tick *tick, real *direction)
{
	long now = tick->now;
	real_point3d const *position = &tick->position;

	if (bot->goal_kind == _mpbots_goal_none)
		return FALSE;
	if ((!bot->path.valid || now - bot->path_tick > TICKS_PER_SECOND * 4) && now - bot->path_tick > TICKS_PER_SECOND / 3)
		mpbots_search_ask(bot, tick->player->unit_index);
	if (bot->path.valid)
	{
		while (bot->path.step_index < bot->path.step_count &&
			mpbots_distance2d(&bot->path.steps[(long)bot->path.step_index].point, position) < MPBOTS_DRIVE_STEP_REACHED)
		{
			bot->path.step_index++;
		}
		if (bot->path.step_index < bot->path.step_count)
		{
			struct path_step *step = &bot->path.steps[(long)bot->path.step_index];

			*direction = (real)atan2(step->point.y - position->y, step->point.x - position->x);
			return TRUE;
		}
		bot->path.valid = FALSE;
		/* (the whole way driven: there; a roaming place, another) */
		if (bot->path.steps_finish_path && !bot->path_short && !bot->via_teleporter)
		{
			if (bot->goal_kind != _mpbots_goal_objective)
				bot->goal_kind = _mpbots_goal_none;
			return FALSE;
		}
		mpbots_search_ask(bot, tick->player->unit_index);
	}
	/* (no path yet, or none found: straight there) */
	if (mpbots_distance2d(&bot->goal_point, position) < MPBOTS_DRIVE_STEP_REACHED * 1.5f)
	{
		if (bot->goal_kind != _mpbots_goal_objective)
			bot->goal_kind = _mpbots_goal_none;
		return FALSE;
	}
	*direction = (real)atan2(bot->goal_point.y - position->y, bot->goal_point.x - position->x);
	return TRUE;
}

/* the driver's seat: steering as a player steers, by where it looks (the
vehicle turns to its driver's facing: vehicles.c), the throttle on (eased in
a sharp turn); along its path to its goal, or with an enemy in sight: a
driver that is also the gunner (a Ghost's, a Scorpion's) fights as on foot,
the vehicle on at an enemy far off (a Ghost strafes one near, a Scorpion
stands), a Warthog's driver goes round the enemy for its gunner, or with no
gunner at a lone one (to run it down). Stuck (not moving for a second while
it drives), it backs off a moment every other second, then goes on; it
waits as it gets in, and while a teammate bot comes to a seat */
static void mpbots_bot_drive(struct mpbots_bot *bot, struct mpbots_tick *tick, long vehicle_index, boolean gunner)
{
	struct unit_datum *vehicle = unit_get(vehicle_index);
	long now = tick->now;
	real direction = bot->yaw;
	boolean fighting = bot->target_player_index != NONE && now - bot->target_seen_tick <= TICKS_PER_SECOND / 2;

	if (now - bot->ride_stuck_tick >= TICKS_PER_SECOND)
	{
		real moved = mpbots_distance2d(&vehicle->object.position, &bot->ride_stuck_position);

		if (bot->ride_driving && moved < 0.6f)
		{
			/* (what it drives into: scenery or a machine - Sidewinder's
			blast door, which the walkable surfaces go through - is learnt to
			be in the way, its surfaces closed to every bot's searches, as a
			bot on foot learns it: mpbots_paths_learn) */
			struct collision_result collision;
			unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
				FLAG(_collision_test_objects_machines_bit);
			/* (port: past its front: a Scorpion's is 2.2 units from its
			middle, whose 2.5 found nothing before it) */
			real length = MAX(2.5f, vehicle->object.bounding_sphere_radius + 0.6f);
			real scale = bot->ride_reversing ? -length : length;
			real_vector3d vector = { vehicle->object.forward.i * scale, vehicle->object.forward.j * scale,
				vehicle->object.forward.k * scale };
			boolean hit = collision_test_vector(flags, &vehicle->object.bounding_sphere_center, &vector, vehicle_index, &collision);

			/* (port: and low, at its wheels or treads: a ledge below its
			middle) */
			if (!hit)
			{
				real_point3d low = vehicle->object.position;

				low.z += 0.25f;
				hit = collision_test_vector(flags, &low, &vector, vehicle_index, &collision);
			}

			if (hit && collision.type == _collision_result_object &&
				object_definition_get(object_get(collision.object_index)->definition_index)->object.collision_model.index != NONE &&
				!mpbots_paths_learned(collision.object_index) && !mpbots_object_marks_place(object_get(collision.object_index)))
			{
				mpbots_paths_close_object(collision.object_index, "in a vehicle's way");
			}
			/* (the level before it, a second time: the way closed to vehicles) */
			else if (hit && collision.type == _collision_result_structure && !bot->ride_reversing && bot->ride_stuck_count >= 1)
			{
				real_point3d before = collision.point;

				before.x += vehicle->object.forward.i * 0.5f;
				before.y += vehicle->object.forward.j * 0.5f;
				ai_nav_close_for_vehicles(&before, &vehicle->object.position, &bot->goal_point,
					vehicle->object.bounding_sphere_radius);
			}
			/* (stuck a second time: the scenery and machines about it learnt
			too, as a bot on foot learns them when its path finds no way) */
			if (bot->ride_stuck_count >= 1)
				mpbots_paths_learn(&vehicle->object.position, &bot->goal_point);
			if (mpbots_tracing())
			{
				platform_log("mpbots: trace bot %ld stuck %d driving at (%.1f %.1f %.1f) heading %.0f yaw %.0f: %s %s %s",
					(long)(bot - mpbots_globals.bots) + 1, (int)bot->ride_stuck_count + 1, vehicle->object.position.x,
					vehicle->object.position.y, vehicle->object.position.z,
					atan2(vehicle->object.forward.j, vehicle->object.forward.i) / MPBOTS_DEGREES, bot->yaw / MPBOTS_DEGREES,
					bot->ride_reversing ? "behind" : "ahead", !hit ? "clear" : collision.type == _collision_result_structure ? "the level" : "",
					hit && collision.type == _collision_result_object ? tag_get_name(object_get(collision.object_index)->definition_index) : "");
			}
			bot->ride_stuck_count++;
			if (!(bot->ride_stuck_count % 2))
			{
				/* (backing off, the wheels turned the other way: the nose
				comes round to where it was going, a three-point turn; the
				driver steers by its facing, vehicles.c) */
				real heading = (real)atan2(vehicle->object.forward.j, vehicle->object.forward.i);
				real off = mpbots_angle_difference(bot->ride_direction, heading);

				bot->ride_reverse_until_tick = now + TICKS_PER_SECOND * 3 / 2;
				bot->ride_reverse_yaw = heading - PIN(off, -MPBOTS_PI / 3.0f, MPBOTS_PI / 3.0f);
				bot->path.valid = FALSE;
			}
		}
		else if (moved > 2.0f)
			bot->ride_stuck_count = 0;
		bot->ride_stuck_position = vehicle->object.position;
		bot->ride_stuck_tick = now;
	}
	bot->ride_driving = FALSE;
	bot->ride_reversing = FALSE;
	if (now - bot->ride_tick < TICKS_PER_SECOND || mpbots_vehicle_boarding(bot, vehicle_index))
	{
		if (fighting && gunner)
		{
			mpbots_bot_fight(bot, tick);
			tick->moving = FALSE;
		}
		return;
	}
	if (now < bot->ride_reverse_until_tick)
	{
		bot->yaw += PIN(mpbots_angle_difference(bot->ride_reverse_yaw, bot->yaw), -15.0f * MPBOTS_DEGREES, 15.0f * MPBOTS_DEGREES);
		tick->moving = TRUE;
		tick->move_direction = bot->yaw + MPBOTS_PI;
		bot->ride_driving = TRUE;
		bot->ride_reversing = TRUE;
		return;
	}
	/* (the game's objective first, as on foot: a Ghost goes on to it as it
	fights, strafing; a Scorpion and a Warthog's driver drive on to it, the
	Scorpion firing at what comes before its gun, below) */
	if (fighting && gunner && bot->goal_kind == _mpbots_goal_objective)
	{
		short type = mpbots_vehicle_definition(vehicle_index)->vehicle_type;

		if (mpbots_drive_path(bot, tick, &direction))
		{
			if (type == _mpbots_vehicle_type_alien_scout)
			{
				mpbots_bot_fight(bot, tick);
				tick->moving = TRUE;
				tick->move_direction = direction;
				tick->throttle_scale = 1.0f;
				bot->ride_driving = TRUE;
				return;
			}
			fighting = FALSE;
		}
	}
	else if (fighting && bot->goal_kind == _mpbots_goal_objective)
		fighting = FALSE;
	if (fighting)
	{
		struct object_datum *target = object_get(player_get(bot->target_player_index)->unit_index);
		real to_target = (real)atan2(target->object.position.y - tick->position.y, target->object.position.x - tick->position.x);
		real distance = mpbots_distance2d(&target->object.position, &tick->position);

		if (gunner)
		{
			mpbots_bot_fight(bot, tick);
			if (mpbots_vehicle_definition(vehicle_index)->vehicle_type == _mpbots_vehicle_type_human_tank)
			{
				tick->moving = distance > 20.0f;
				tick->move_direction = bot->yaw;
			}
			else if (distance > 12.0f)
			{
				tick->moving = TRUE;
				tick->move_direction = bot->yaw;
			}
			bot->ride_driving = tick->moving;
			return;
		}
		if (now >= bot->strafe_until_tick)
		{
			bot->strafe_sign = mpbots_random_real(bot) < 0.5f ? -1.0f : 1.0f;
			bot->strafe_until_tick = now + TICKS_PER_SECOND * 3 + (long)(mpbots_random(bot) % (TICKS_PER_SECOND * 3));
		}
		direction = vehicle->unit.gunner_object_index != NONE && distance < 18.0f ?
			to_target + bot->strafe_sign * MPBOTS_PI * (distance < 10.0f ? 0.6f : 0.4f) : to_target;
	}
	else if (!mpbots_drive_path(bot, tick, &direction))
	{
		tick->moving = FALSE;
		return;
	}
	{
		real heading = (real)atan2(vehicle->object.forward.j, vehicle->object.forward.i);

		bot->ride_direction = direction;
		bot->yaw += PIN(mpbots_angle_difference(direction, bot->yaw), -15.0f * MPBOTS_DEGREES, 15.0f * MPBOTS_DEGREES);
		bot->pitch += PIN(-bot->pitch, -0.05f, 0.05f);
		tick->moving = TRUE;
		tick->move_direction = bot->yaw;
		tick->throttle_scale = fabs(mpbots_angle_difference(direction, heading)) > MPBOTS_PI * 0.5f ? 0.6f : 1.0f;
		bot->ride_driving = TRUE;
	}
	/* (the gun the driver's, an enemy in sight before it as it drives on:
	fired) */
	if (gunner && bot->target_player_index != NONE && now - bot->target_seen_tick <= TICKS_PER_SECOND / 2 &&
		now - bot->target_first_seen_tick >= mpbots_reaction_ticks(bot, tick->skill))
	{
		struct object_datum *target = object_get(player_get(bot->target_player_index)->unit_index);

		if (fabs(mpbots_angle_difference((real)atan2(target->object.position.y - tick->position.y,
			target->object.position.x - tick->position.x), bot->yaw)) < 8.0f * MPBOTS_DEGREES)
		{
			tick->flags |= FLAG(_unit_control_weapon_primary_trigger_bit);
		}
	}
}

/* whether the goal wants the bot on foot: the game's own (a flag to take or
bring home, a hill, the ball), but a race's checkpoints, driven through */
static boolean mpbots_goal_on_foot(struct mpbots_bot *bot)
{
	return bot->goal_kind == _mpbots_goal_objective && game_engine_get_variant()->game_engine_index != game_engine_race;
}

/* port: on a turret: fighting from it the enemy it sees (the turret turns
to where its gunner looks: unit aiming), looking about round the way it
faces otherwise (towards the enemy last seen); off (the reason returned,
_mpbots_exit_none to stay) when no enemy has been before it for six seconds
(since it got on, at the least), when the gun has not turned to
the one it fights for two (out of its arc: the turret's aim more than 25
degrees off it), or when it is being killed on it (hurt in the last second,
its shields down and its body below its skill's mark for a health pack in a
fight, a little above) */
static short mpbots_bot_turret(struct mpbots_bot *bot, struct mpbots_tick *tick, long vehicle_index)
{
	struct unit_datum *vehicle = unit_get(vehicle_index);
	long now = tick->now;

	if (bot->target_player_index != NONE && now - bot->target_seen_tick <= TICKS_PER_SECOND / 2)
	{
		struct object_datum *target = object_get(player_get(bot->target_player_index)->unit_index);
		real_vector3d to_target;
		real length, aim;

		mpbots_bot_fight(bot, tick);
		tick->moving = FALSE;
		/* (a gun whose trigger charges, fired as it says: held until charged,
		then let go - a press a shot fired nothing from Extinction's gun
		tower) */
		if (tick->weapon_index != NONE && mpbots_weapon_kind(weapon_get(tick->weapon_index)->definition_index)->charge_ticks > 0)
		{
			short charge_ticks = mpbots_weapon_kind(weapon_get(tick->weapon_index)->definition_index)->charge_ticks;

			if (!bot->ride_charge_tick && TEST_FLAG(tick->flags, _unit_control_weapon_primary_trigger_bit))
				bot->ride_charge_tick = now;
			if (bot->ride_charge_tick && now - bot->ride_charge_tick <= charge_ticks + 3)
				tick->flags |= FLAG(_unit_control_weapon_primary_trigger_bit);
			else
			{
				tick->flags &= ~FLAG(_unit_control_weapon_primary_trigger_bit);
				bot->ride_charge_tick = 0;
			}
		}
		if (TEST_FLAG(tick->flags, _unit_control_weapon_primary_trigger_bit))
			mpbots_globals.turret_fire_ticks++;
		vector_from_points3d(&vehicle->object.bounding_sphere_center, &target->object.bounding_sphere_center, &to_target);
		length = magnitude3d(&to_target);
		aim = length > 0.01f ? dot_product3d(&to_target, &vehicle->unit.aiming_vector) / length : 1.0f;
		if (aim < (real)cos(25.0f * MPBOTS_DEGREES))
		{
			if (!bot->ride_turret_off_tick)
				bot->ride_turret_off_tick = now;
			else if (now - bot->ride_turret_off_tick > TICKS_PER_SECOND * 2)
				return _mpbots_exit_no_enemy;
		}
		else
			bot->ride_turret_off_tick = 0;
	}
	else
	{
		/* (towards where the enemy was last seen, else about) */
		real heading = (real)atan2(vehicle->object.forward.j, vehicle->object.forward.i);
		real look = bot->target_player_index != NONE ?
			(real)atan2(bot->target_last_position.y - tick->position.y, bot->target_last_position.x - tick->position.x) :
			heading + (real)sin((real)(now + (long)(bot - mpbots_globals.bots) * 37) / 40.0f) * 1.0f;

		bot->yaw += PIN(mpbots_angle_difference(look, bot->yaw), -6.0f * MPBOTS_DEGREES, 6.0f * MPBOTS_DEGREES);
		bot->pitch += PIN(-bot->pitch, -0.05f, 0.05f);
		bot->ride_turret_off_tick = 0;
	}
	if (now - MAX(bot->ride_tick, bot->target_seen_tick) > TICKS_PER_SECOND * 6)
		return _mpbots_exit_no_enemy;
	if (now - bot->hurt_tick < TICKS_PER_SECOND && tick->object->object.shield_vitality <= 0.05f &&
		tick->object->object.body_vitality < tick->skill->heal_below_fighting + 0.1f)
	{
		return _mpbots_exit_hurt;
	}
	return _mpbots_exit_none;
}

/* riding: just in, its seat counted; then out (the action button pressed,
as a player gets out: bipeds.c) when the vehicle lies on its side, sticks
fast, is left without a driver a while (but by a gunner still fighting), or
near a goal that wants it on foot; else the driver drives (mpbots_bot_drive),
and a gunner (with the vehicle's gun) or a passenger (with its own) fights
what it sees, looking about otherwise */
static void mpbots_bot_ride(struct mpbots_bot *bot, struct mpbots_tick *tick, long vehicle_index)
{
	struct unit_datum *vehicle = unit_get(vehicle_index);
	long unit_index = tick->player->unit_index;
	long now = tick->now;
	boolean driver = vehicle->unit.driver_object_index == unit_index;
	boolean gunner = vehicle->unit.gunner_object_index == unit_index;
	short exit = _mpbots_exit_none;

	if (bot->ride_vehicle_index != vehicle_index)
	{
		bot->ride_vehicle_index = vehicle_index;
		bot->ride_seat = mpbots_seat_kind(vehicle_index, tick->unit->unit.parent_seat_index);
		bot->ride_tick = now;
		bot->ride_last_position = vehicle->object.position;
		bot->ride_progress_position = vehicle->object.position;
		bot->ride_progress_tick = now;
		bot->ride_progress_stuck = FALSE;
		bot->ride_stuck_position = vehicle->object.position;
		bot->ride_stuck_tick = now;
		bot->ride_stuck_count = 0;
		bot->ride_driving = FALSE;
		bot->ride_reverse_until_tick = 0;
		bot->ride_driverless_tick = 0;
		bot->ride_flipped_tick = 0;
		bot->ride_exit = _mpbots_exit_none;
		bot->ride_turret = mpbots_turret_seat(vehicle_index) == tick->unit->unit.parent_seat_index;
		bot->ride_turret_off_tick = 0;
		bot->ride_charge_tick = 0;
		if (bot->ride_turret)
			mpbots_globals.turret_entries++;
		/* (debug: HALO_MPBOT_TRACE, a turret's gun) */
		if (bot->ride_turret && mpbots_tracing() && mpbots_current_weapon(vehicle) != NONE)
		{
			long gun_index = mpbots_current_weapon(vehicle);
			struct weapon_definition *gun = weapon_definition_get(weapon_get(gun_index)->definition_index);
			struct weapon_trigger_definition *trigger = gun->weapon.triggers.count > 0 ?
				TAG_BLOCK_GET_ELEMENT(&gun->weapon.triggers, 0, struct weapon_trigger_definition) : NULL;

			platform_log("mpbots: trace turret gun %s: magazines %d triggers %d flags %lx rate %.2f charging %.2f gunner %s",
				tag_get_name(weapon_get(gun_index)->definition_index), (int)gun->weapon.magazines.count,
				(int)gun->weapon.triggers.count, trigger ? trigger->flags : 0, trigger ? trigger->initial_rate_of_fire : 0.0f,
				trigger ? trigger->charging_time : 0.0f, vehicle->unit.gunner_object_index == unit_index ? "it" : "not it");
		}
		platform_log("mpbots: bot %ld in %s seat %d (%s%s), went for seat %d%s, at tick %ld", (long)(bot - mpbots_globals.bots) + 1,
			tag_get_name(vehicle->definition_index), (int)tick->unit->unit.parent_seat_index,
			bot->ride_seat == _mpbots_seat_driver ? "driver" : bot->ride_seat == _mpbots_seat_gunner ? "gunner" : "passenger",
			bot->ride_turret ? ", a turret" : "",
			bot->vehicle_index == vehicle_index ? (int)bot->vehicle_seat_index : NONE,
			vehicle->unit.driver_object_index != NONE && vehicle->unit.driver_object_index != unit_index ?
				(mpbots_player_is_bot(unit_get(vehicle->unit.driver_object_index)->unit.player_index) ? ", a bot driving" :
					", a player driving") : "", now);
		if (mpbots_vehicle_drivable(vehicle_index))
			mpbots_globals.vehicle_entries_by_kind[mpbots_vehicle_kind(vehicle_index)]++;
		if (!mpbots_globals.first_entry_tick)
			mpbots_globals.first_entry_tick = MAX(now, 1);
		mpbots_vehicle_forget(bot);
		bot->goal_kind = _mpbots_goal_none;
		bot->goal_serial++;
		bot->path.valid = FALSE;
		mpbots_globals.vehicle_entries++;
		mpbots_globals.vehicle_entries_by_seat[bot->ride_seat]++;
	}
	if (driver)
	{
		real moved = mpbots_distance2d(&vehicle->object.position, &bot->ride_last_position);

		if (moved < 3.0f)
			mpbots_globals.driven_distance += moved;
	}
	bot->ride_last_position = vehicle->object.position;
	/* (no items while riding) */
	bot->item_check_tick = now + TICKS_PER_SECOND;
	if (tick->unit->unit.animation.state == _unit_state_entering_seat)
		return;
	if (gunner)
	{
		long weapon_index = mpbots_current_weapon(vehicle);

		if (weapon_index != NONE)
			tick->weapon_index = weapon_index;
	}

	if (TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
		exit = _mpbots_exit_other;
	if (vehicle->object.up.k < 0.3f)
	{
		if (!bot->ride_flipped_tick)
			bot->ride_flipped_tick = now;
		else if (now - bot->ride_flipped_tick > TICKS_PER_SECOND)
			exit = _mpbots_exit_flipped;
	}
	else
		bot->ride_flipped_tick = 0;
	if (!driver && !bot->ride_turret && vehicle->unit.driver_object_index == NONE)
	{
		if (!bot->ride_driverless_tick)
			bot->ride_driverless_tick = now;
		else if (now - bot->ride_driverless_tick > TICKS_PER_SECOND * 3 && now - bot->target_seen_tick > TICKS_PER_SECOND * 2)
			exit = _mpbots_exit_driverless;
	}
	else
		bot->ride_driverless_tick = 0;
	/* (the goal looked at again every fourth tick, the bots in turn) */
	if (!((now + (long)(bot - mpbots_globals.bots)) % 4) || bot->goal_kind == _mpbots_goal_none)
		mpbots_choose_goal(bot, bot->player_index, &tick->position, FALSE);
	mpbots_search_take(bot, TRUE);
	/* (stuck fast; or stuck twice near a goal that wants it on foot: a
	base's doors, which no vehicle goes through) */
	if (driver && (bot->ride_stuck_count >= 5 || (bot->ride_stuck_count >= 2 && mpbots_goal_on_foot(bot) &&
		mpbots_distance2d(&bot->goal_point, &tick->position) < 2.5f * MPBOTS_VEHICLE_GOAL_EXIT)))
	{
		exit = _mpbots_exit_stuck;
	}
	/* (port, a Halo 3 level: a driver whose vehicle got nowhere in a while, mpbots_vehicle_failed_rule) */
	if (driver && mpbots_vehicle_failed_rule() && now - bot->ride_progress_tick >= TICKS_PER_SECOND * MPBOTS_VEHICLE_PROGRESS_SECONDS)
	{
		if (now - bot->target_seen_tick > TICKS_PER_SECOND * 2 &&
			mpbots_distance2d(&vehicle->object.position, &bot->ride_progress_position) < MPBOTS_VEHICLE_PROGRESS)
		{
			bot->ride_progress_stuck = TRUE;
		}
		bot->ride_progress_position = vehicle->object.position;
		bot->ride_progress_tick = now;
	}
	/* (and out it gets, the button pressed until it is) */
	if (driver && exit == _mpbots_exit_none && bot->ride_progress_stuck)
		exit = _mpbots_exit_stuck;
	if (exit == _mpbots_exit_none && mpbots_goal_on_foot(bot) && !bot->ride_turret &&
		mpbots_distance2d(&bot->goal_point, &tick->position) < MPBOTS_VEHICLE_GOAL_EXIT)
	{
		exit = _mpbots_exit_goal;
	}
	/* port: a turret's gunner: fighting from it, and off as it says */
	if (exit == _mpbots_exit_none && bot->ride_turret)
		exit = mpbots_bot_turret(bot, tick, vehicle_index);
	if (exit != _mpbots_exit_none)
	{
		if (bot->ride_exit == _mpbots_exit_none)
			bot->ride_exit = exit;
		if (now - bot->vehicle_press_tick > TICKS_PER_SECOND / 2 && !unit_is_busy(unit_index))
		{
			tick->flags |= FLAG(_unit_control_action_bit);
			bot->vehicle_press_tick = now;
		}
		return;
	}
	bot->ride_exit = _mpbots_exit_none;
	if (bot->ride_turret)
		;
	else if (driver)
		mpbots_bot_drive(bot, tick, vehicle_index, gunner);
	else if (bot->target_player_index != NONE && now - bot->target_seen_tick <= TICKS_PER_SECOND / 2)
	{
		mpbots_bot_fight(bot, tick);
		tick->moving = FALSE;
		if (TEST_FLAG(tick->flags, _unit_control_weapon_primary_trigger_bit))
			mpbots_globals.riding_fire_ticks++;
	}
	else
	{
		/* (looking about, round the way the vehicle goes) */
		real heading = (real)atan2(vehicle->object.forward.j, vehicle->object.forward.i);
		real look = heading + (real)sin((real)(now + (long)(bot - mpbots_globals.bots) * 37) / 45.0f) * 1.3f;

		bot->yaw += PIN(mpbots_angle_difference(look, bot->yaw), -6.0f * MPBOTS_DEGREES, 6.0f * MPBOTS_DEGREES);
		bot->pitch += PIN(-bot->pitch, -0.05f, 0.05f);
	}
	/* (in a seat, no grenade, blow or jump) */
	tick->flags &= ~(FLAG(_unit_control_throw_grenade_bit) | FLAG(_unit_control_use_equipment_bit) |
		FLAG(_unit_control_jump_bit));
}

/* on foot again after riding: why it got out counted; no vehicle a while
(longer at its goal), and the one that failed it (on its side, stuck) not
again for longer; a new goal and path from where it stands */
static void mpbots_vehicle_got_out(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	short exit = bot->ride_exit != _mpbots_exit_none ? bot->ride_exit : _mpbots_exit_other;

	mpbots_globals.vehicle_exits[exit]++;
	{
		struct object_datum *vehicle = object_try_and_get(bot->ride_vehicle_index);

		platform_log("mpbots: bot %ld out of %s (%s) after %.1f s%s", (long)(bot - mpbots_globals.bots) + 1,
			vehicle ? tag_get_name(vehicle->definition_index) : "?",
			exit == _mpbots_exit_flipped ? "on its side" : exit == _mpbots_exit_stuck ? "stuck" : exit == _mpbots_exit_goal ?
				"at its goal" : exit == _mpbots_exit_driverless ? "no driver" : exit == _mpbots_exit_no_enemy ? "no enemy before it" :
				exit == _mpbots_exit_hurt ? "hurt" : "other",
			(double)(tick->now - bot->ride_tick) / TICKS_PER_SECOND,
			!vehicle ? ", the vehicle gone" : TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? ", the vehicle destroyed" :
				vehicle->object.up.k < 0.3f ? ", thrown out (the vehicle over)" : "");
	}
	bot->vehicle_rest_until_tick = tick->now + TICKS_PER_SECOND * (exit == _mpbots_exit_goal ? 20 : 6);
	if (exit == _mpbots_exit_flipped || exit == _mpbots_exit_stuck)
		mpbots_vehicle_avoid(bot, bot->ride_vehicle_index, TICKS_PER_SECOND * 20);
	/* (port, a Halo 3 level: stuck - every bot leaves the vehicle alone where it stands) */
	if (exit == _mpbots_exit_stuck && mpbots_vehicle_failed_rule())
	{
		struct object_datum *vehicle = object_try_and_get(bot->ride_vehicle_index);

		if (vehicle && !TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
			mpbots_vehicle_failed_add(bot->ride_vehicle_index, &vehicle->object.position);
	}
	/* port: (a turret got off: not again a while, and none at once) */
	if (bot->ride_turret)
	{
		mpbots_vehicle_avoid(bot, bot->ride_vehicle_index, TICKS_PER_SECOND * 15);
		bot->ride_turret = FALSE;
	}
	bot->ride_vehicle_index = NONE;
	bot->ride_exit = _mpbots_exit_none;
	bot->goal_kind = _mpbots_goal_none;
	bot->goal_serial++;
	bot->path.valid = FALSE;
	bot->path_tick = tick->now - TICKS_PER_SECOND;
	bot->last_position = tick->position;
	bot->stuck_position = tick->position;
	bot->stuck_tick = tick->now;
	bot->stuck_count = 0;
}

/* port: debug.txt's line of the game's vehicles, at its first census: how
many of each (by tag; the gametype's vehicle set decides which the map
places: game_engine.c), and with HALO_MPBOT_TRACE where each stands */
static void mpbots_vehicle_list(void)
{
	struct object_iterator iterator;
	long definitions[8], counts[8], kinds = 0, total = 0, index;
	char line[400];
	int length = 0;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while (object_iterator_next(&iterator))
	{
		struct object_datum *vehicle = object_get(iterator.index);

		total++;
		for (index = 0; index < kinds && definitions[index] != vehicle->definition_index; index++)
			;
		if (index == kinds && kinds < (long)NUMBEROF(definitions))
		{
			definitions[kinds] = vehicle->definition_index;
			counts[kinds++] = 0;
		}
		if (index < kinds)
			counts[index]++;
		if (mpbots_tracing())
			platform_log("mpbots: trace vehicle %s at (%.1f %.1f %.1f), bounding radius %.2f, pathfinding radius %.2f",
				tag_get_name(vehicle->definition_index), vehicle->object.position.x, vehicle->object.position.y,
				vehicle->object.position.z, vehicle->object.bounding_sphere_radius,
				mpbots_vehicle_definition(iterator.index)->ai_pathfinding_radius);
	}
	line[0] = 0;
	for (index = 0; index < kinds && length < (int)sizeof(line) - 80; index++)
		length += snprintf(line + length, sizeof(line) - (size_t)length, "%s%s %ld", index ? ", " : " (",
			tag_get_name(definitions[index]), counts[index]);
	platform_log("mpbots: the game's vehicles: %ld%s%s", total, line, kinds ? ")" : "");
}

/* debug.txt's census of the bots' vehicles, every ten seconds: the bots
riding and in which seats, those going for one, the vehicles and those with
riders, the distance the bots drove them, the bots' getting in (by seat) and
out (by why), those killed riding and the vehicles righted */
static void mpbots_vehicle_census(void)
{
	long now = game_time_get();
	long riding[NUMBER_OF_BOTS_SEATS] = { 0, 0, 0 };
	long alive = 0, going = 0, vehicles = 0, occupied = 0, exits = 0, index;
	struct object_iterator iterator;

	if (mpbots_globals.last_census_tick && now - mpbots_globals.last_census_tick < TICKS_PER_SECOND * 10)
		return;
	if (!mpbots_globals.vehicles_listed)
		mpbots_vehicle_list();
	mpbots_globals.vehicles_listed = TRUE;
	mpbots_globals.last_census_tick = now;
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		struct mpbots_bot *bot = &mpbots_globals.bots[index];
		struct player_datum *player = bot->player_index != NONE ? player_try_and_get(bot->player_index) : NULL;

		if (!player || player->unit_index == NONE)
			continue;
		alive++;
		if (mpbots_unit_vehicle(player->unit_index) != NONE && bot->ride_vehicle_index != NONE)
			riding[bot->ride_seat]++;
		else if (bot->vehicle_index != NONE)
			going++;
	}
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while (object_iterator_next(&iterator))
	{
		vehicles++;
		if (mpbots_vehicle_has_riders(iterator.index))
			occupied++;
	}
	for (index = 0; index < NUMBER_OF_BOTS_EXITS; index++)
		exits += mpbots_globals.vehicle_exits[index];
	if (mpbots_tracing())
	{
		char line[200];
		int length = 0;

		for (index = 0; index < MPBOTS_MAXIMUM && length < (int)sizeof(line) - 16; index++)
		{
			if (mpbots_globals.bots[index].player_index != NONE)
				length += snprintf(line + length, sizeof(line) - (size_t)length, " %ld:%ld", index + 1, mpbots_globals.bots[index].searches);
		}
		line[length] = 0;
		platform_log("mpbots: trace searches by bot%s", line);
	}
	platform_log("mpbots: vehicles at tick %ld: %ld of %ld bots riding (%ld driving, %ld gunning, %ld passengers), %ld going to one; "
		"vehicles %ld, %ld with riders; driven %.0f units; in %ld (driver %ld, gunner %ld, passenger %ld), out %ld (flipped %ld, "
		"stuck %ld, at the goal %ld, no driver %ld, other %ld, no enemy %ld, hurt %ld), righted %ld; kills riding %ld (driving %ld), "
		"%.1f s of gunners' and passengers' fire; %ld path searches driving; turrets %ld, manned %ld times, %.1f s of their fire, %ld kills from one, %ld times left be where one gave up; "
		"in by kind: tank %ld, jeep %ld, scout %ld; first in at tick %ld; %.0f s riding; %ld seats taken over, %ld given up on the way%s", now,
		riding[_mpbots_seat_driver] + riding[_mpbots_seat_gunner] + riding[_mpbots_seat_passenger], alive,
		riding[_mpbots_seat_driver], riding[_mpbots_seat_gunner], riding[_mpbots_seat_passenger], going, vehicles, occupied,
		(double)mpbots_globals.driven_distance, mpbots_globals.vehicle_entries,
		mpbots_globals.vehicle_entries_by_seat[_mpbots_seat_driver], mpbots_globals.vehicle_entries_by_seat[_mpbots_seat_gunner],
		mpbots_globals.vehicle_entries_by_seat[_mpbots_seat_passenger], exits, mpbots_globals.vehicle_exits[_mpbots_exit_flipped],
		mpbots_globals.vehicle_exits[_mpbots_exit_stuck], mpbots_globals.vehicle_exits[_mpbots_exit_goal],
		mpbots_globals.vehicle_exits[_mpbots_exit_driverless], mpbots_globals.vehicle_exits[_mpbots_exit_other],
		mpbots_globals.vehicle_exits[_mpbots_exit_no_enemy], mpbots_globals.vehicle_exits[_mpbots_exit_hurt],
		mpbots_globals.vehicle_flips, mpbots_globals.riding_kills[0] + mpbots_globals.riding_kills[1], mpbots_globals.riding_kills[0],
		(double)mpbots_globals.riding_fire_ticks / TICKS_PER_SECOND, mpbots_globals.driving_searches,
		mpbots_globals.turret_count, mpbots_globals.turret_entries, (double)mpbots_globals.turret_fire_ticks / TICKS_PER_SECOND,
		mpbots_globals.turret_kills, mpbots_globals.turret_failure_skips, mpbots_globals.vehicle_entries_by_kind[0], mpbots_globals.vehicle_entries_by_kind[1],
		mpbots_globals.vehicle_entries_by_kind[2], mpbots_globals.first_entry_tick, (double)mpbots_globals.riding_ticks / TICKS_PER_SECOND,
		mpbots_globals.vehicle_take_overs, mpbots_globals.vehicle_giveups, mpbots_vehicles_enabled() ? "" : " (bots take no vehicles: mpbots.vehicles false)");
}

/* (debug) HALO_MPBOT_TRACE=<seconds>: each bot's state that often */
/* port: the debug trace's switch (HALO_MPBOT_TRACE), read once rather than at each
place that logs, many of them each tick (mpbots_tactics.h) */
boolean mpbots_tracing(void)
{
	static long tracing = -1;

	if (tracing < 0)
		tracing = getenv("HALO_MPBOT_TRACE") ? 1 : 0;
	return tracing ? TRUE : FALSE;
}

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
		"target %ld seen %ld ago%s stuck %d yaw %.0f thr %.2f/%.2f flags %lx search %ld fail %ld",
		now, bot_index + 1, tick->position.x, tick->position.y, tick->position.z, (int)bot->goal_kind,
		bot->goal_point.x, bot->goal_point.y, bot->goal_point.z, bot->goal_surface_index,
		bot->path.valid ? "yes" : "no", (int)bot->path.step_index, (int)bot->path.step_count,
		bot->path.steps_finish_path ? " (all)" : "",
		bot->target_player_index == NONE ? -1L : (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(bot->target_player_index),
		now - bot->target_seen_tick, tick->fighting ? " fighting" : "", (int)bot->stuck_count,
		bot->yaw / MPBOTS_DEGREES, tick->action->throttle.i, tick->action->throttle.j, tick->action->control_flags,
		bot->search_slot, bot->path_failures);
	/* port: the vehicle it rides, or goes for */
	if (bot->ride_vehicle_index != NONE && object_try_and_get(bot->ride_vehicle_index))
	{
		platform_log("mpbots: trace riding %s seat %d for %ld ticks, stuck %d up %.2f exit %d",
			tag_get_name(object_get(bot->ride_vehicle_index)->definition_index), (int)bot->ride_seat, now - bot->ride_tick,
			(int)bot->ride_stuck_count, object_get(bot->ride_vehicle_index)->object.up.k, (int)bot->ride_exit);
	}
	else if (bot->vehicle_index != NONE && object_try_and_get(bot->vehicle_index))
	{
		platform_log("mpbots: trace going for %s seat %d%s, entrance (%.1f %.1f %.1f) %.1f away, %d presses",
			tag_get_name(object_get(bot->vehicle_index)->definition_index), (int)bot->vehicle_seat_index,
			bot->vehicle_flip ? " (to right it)" : "", bot->vehicle_entrance.x, bot->vehicle_entrance.y,
			bot->vehicle_entrance.z, mpbots_distance2d(&bot->vehicle_entrance, &tick->position), (int)bot->vehicle_presses);
	}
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
	if (bot->goal_kind == _mpbots_goal_item && object_try_and_get(bot->item_index))
	{
		struct object_datum *item = object_get(bot->item_index);

		platform_log("mpbots: trace item %s at (%.2f %.2f %.2f)", tag_get_name(item->definition_index),
			item->object.position.x, item->object.position.y, item->object.position.z);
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
		platform_log("mpbots: trace weapon %s slot %d loaded %d total %d fired %ld ago, aim off %.1f/%.1f deg dist %.1f",
			tag_get_name(weapon->definition_index), (int)tick->unit->unit.current_weapon_index,
			(int)weapon->weapon.magazines[0].rounds_loaded, (int)weapon->weapon.magazines[0].rounds_total,
			now - weapon->weapon.game_time_last_fired, bot->aim_error_yaw / MPBOTS_DEGREES,
			bot->aim_error_pitch / MPBOTS_DEGREES, tick->target_distance);
	}
}

/* port: (teleporters as shortcuts) each tick on foot: a shortcut given up
on in time (the measure never answered, the entrance not come to), and the
teleporter failed when the bot stands on its entrance and is not sent; a
fight stops the clock */
static void mpbots_shortcut_update(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	real_point3d const *entrance;

	if (bot->shortcut_phase == _mpbots_shortcut_none)
		return;
	if (tick->fighting)
		bot->shortcut_deadline_tick++;
	if (bot->shortcut_phase == _mpbots_shortcut_measuring)
	{
		if (tick->now > bot->shortcut_deadline_tick)
			bot->shortcut_phase = _mpbots_shortcut_none;
		return;
	}
	entrance = &mpbots_globals.teleporters[bot->shortcut_index].entrance;
	if (mpbots_distance2d(entrance, &tick->position) < 0.6f && fabs(entrance->z - tick->position.z) < 1.5f)
	{
		if (!bot->shortcut_on_tick)
			bot->shortcut_on_tick = tick->now;
		else if (tick->now - bot->shortcut_on_tick > TICKS_PER_SECOND * 2)
		{
			mpbots_shortcut_fail(bot, "stood on it, not sent", tick->now);
			return;
		}
	}
	else
		bot->shortcut_on_tick = 0;
	/* (not taken yet, its searches to the entrance yet to say how far it
	is: let go, no failure of the teleporter's) */
	if (tick->now > bot->shortcut_deadline_tick && !bot->shortcut_entrance_known)
		mpbots_shortcut_drop(bot, "no answer");
	else if (tick->now > bot->shortcut_deadline_tick)
		mpbots_shortcut_fail(bot, "not come to in time", tick->now);
}

/* port: the bot's play this tick counted (debug.txt's play line): the
grenade and the jump pressed, the weapons it holds - one it did not hold
last tick picked up (not as it spawns: what it spawns with) - and whether
one is a power weapon, and two held */
static void mpbots_play_count(struct mpbots_bot *bot, struct mpbots_tick *tick)
{
	short slot, held = 0;
	boolean power = FALSE;

	if (TEST_FLAG(tick->flags, _unit_control_throw_grenade_bit))
		mpbots_globals.play.grenades_thrown++;
	if (TEST_FLAG(tick->flags, _unit_control_jump_bit))
	{
		if (tick->fighting)
			mpbots_globals.play.jumps_fighting++;
		else
			mpbots_globals.play.jumps_moving++;
	}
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
	real vitality;
	unsigned long long started = mpbots_profile.enabled > 0 ? mpbots_time_us() : 0;
	long vehicle_index;

	csmemset(&tick, 0, sizeof(tick));
	tick.skill = mpbots_skill_get(mpbots_globals.skill);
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
		/* (dead: it forgets its fight, its path and its search; the game
		respawns it) */
		mpbots_search_take(bot, FALSE);
		bot->unit_index = NONE;
		bot->target_player_index = NONE;
		bot->path.valid = FALSE;
		bot->goal_kind = _mpbots_goal_none;
		bot->previous_control_flags = 0;
		/* port: (and the vehicle it went for, or rode; its vantage point
		and its lane's waypoints) */
		mpbots_vehicle_forget(bot);
		bot->ride_vehicle_index = NONE;
		mpbots_tactics_bot_dead(bot_index);
		/* port: (and its teleporter shortcut, its hop) */
		bot->shortcut_phase = _mpbots_shortcut_none;
		bot->hop_index = NONE;
		bot->hop_via = NONE;
		bot->crouch_until_tick = 0;
		return;
	}
	tick.unit = unit_get(tick.player->unit_index);
	tick.object = object_get(tick.player->unit_index);
	/* port: (Shadowrun mode) it shops, as players do (shadowrun_buy_menu.c) */
	if (shadowrun_mode_active())
		shadowrun_buy_menu_bot_update(bot->player_index);
	if (bot->unit_index != tick.player->unit_index)
	{
		/* (spawned: it looks the way its unit faces) */
		bot->unit_index = tick.player->unit_index;
		bot->yaw = (real)atan2(tick.object->object.forward.j, tick.object->object.forward.i);
		bot->pitch = 0.0f;
		bot->last_vitality = tick.object->object.body_vitality + tick.object->object.shield_vitality;
		bot->stuck_position = tick.object->object.position;
		bot->stuck_tick = tick.now;
		bot->stuck_count = 0;
		bot->goal_kind = _mpbots_goal_none;
		bot->next_look_tick = tick.now + (bot_index % 3);
		bot->climb_until_tick = 0;
		bot->path_short = FALSE;
		bot->via_teleporter = FALSE;
		bot->shortcut_phase = _mpbots_shortcut_none;
		bot->escape_until_tick = 0;
		bot->last_position = tick.object->object.position;
		mpbots_vehicle_forget(bot);
		bot->ride_vehicle_index = NONE;
		/* port: (its base's vehicles looked at as it spawns) */
		bot->spawn_tick = tick.now;
		/* port: (the biped's jump, for the hops: ai_nav.c) */
		if (biped_try_and_get(tick.player->unit_index))
			ai_nav_set_biped(tick.object->definition_index);
		bot->hop_index = NONE;
		bot->hop_via = NONE;
		bot->slow_ticks = 0;
		bot->plan_spawn = NONE;
		bot->vehicle_check_tick = 0;
		bot->last_body_vitality = tick.object->object.body_vitality;
		bot->item_powerup = _mpbots_powerup_none;
		bot->powerup_index = NONE;
	}
	/* port: riding, it is where its vehicle is (a rider's own position is
	its seat's) */
	vehicle_index = mpbots_unit_vehicle(tick.player->unit_index);
	tick.position = vehicle_index != NONE ? object_get(vehicle_index)->object.position : tick.object->object.position;
	if (vehicle_index == NONE && bot->ride_vehicle_index != NONE)
		mpbots_vehicle_got_out(bot, &tick);
	/* (the time riding, and kills riding: the census's) */
	if (vehicle_index != NONE && bot->ride_vehicle_index == vehicle_index)
		mpbots_globals.riding_ticks++;
	if (vehicle_index != NONE && bot->ride_vehicle_index == vehicle_index && tick.player->statistics.kills[0] > bot->kills_seen)
	{
		mpbots_globals.riding_kills[bot->ride_seat != _mpbots_seat_driver] += tick.player->statistics.kills[0] - bot->kills_seen;
		if (bot->ride_turret)
			mpbots_globals.turret_kills += tick.player->statistics.kills[0] - bot->kills_seen;
	}
	bot->kills_seen = tick.player->statistics.kills[0];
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

	/* hurt: it turns to look for who did it */
	vitality = tick.object->object.body_vitality + tick.object->object.shield_vitality;
	if (vitality < bot->last_vitality - 0.01f)
		bot->hurt_tick = tick.now;
	bot->last_vitality = vitality;
	/* port: its body restored (a body heals no other way: a health pack) */
	if (tick.object->object.body_vitality > bot->last_body_vitality + 0.2f)
		mpbots_globals.bodies_restored++;
	bot->last_body_vitality = tick.object->object.body_vitality;

	mpbots_profile_part(_mpbots_part_rest, &started);
	mpbots_bot_look(bot, &tick);
	mpbots_profile_part(_mpbots_part_look, &started);
	/* port: the enemy it sees called out to its team, or, hurt with none
	seen, where it is (mpbots_squads.c) */
	if (bot->target_player_index != NONE && tick.now - bot->target_seen_tick <= 1)
		mpbots_squads_callout(bot_index, bot->target_player_index, &bot->target_last_position, bot->target_last_surface_index);
	else if (tick.now - bot->hurt_tick <= 1 && vehicle_index == NONE)
	{
		real_point3d ground;
		long surface_index = mpbots_surface_below(&tick.position, &ground);

		if (surface_index != NONE)
			mpbots_squads_callout(bot_index, NONE, &ground, surface_index);
	}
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
	/* port: riding a vehicle: driving, gunning or riding along, and out
	(the lines profile's walk) */
	if (vehicle_index != NONE)
	{
		/* port: (a teleporter shortcut is on foot alone) */
		mpbots_shortcut_drop(bot, "riding");
		mpbots_bot_ride(bot, &tick, vehicle_index);
	}
	else
	{
		if (bot->target_player_index != NONE && tick.now - bot->target_seen_tick <= TICKS_PER_SECOND / 2)
			mpbots_bot_fight(bot, &tick);
		mpbots_profile_part(_mpbots_part_fight, &started);

		/* the goal, and the path to it (while fighting, only the game's
		objective, a weapon close by or a vehicle it goes for: towards it,
		still facing the enemy); port: a vehicle on the way to a goal far
		off */
		if (!tick.fighting || bot->goal_kind == _mpbots_goal_objective || bot->goal_kind == _mpbots_goal_item ||
			bot->goal_kind == _mpbots_goal_vehicle)
		{
			mpbots_choose_goal(bot, bot->player_index, &tick.position, tick.fighting);
		}
		/* port: hurt in a fight: a health pack near, backed towards as it
		fights */
		else if (!bot->held_objective)
			mpbots_powerup_goal(bot, tick.unit, &tick.position, TRUE);
		mpbots_vehicle_consider(bot, &tick);
		mpbots_turret_consider(bot, &tick);
		mpbots_profile_part(_mpbots_part_goal, &started);
		mpbots_search_take(bot, TRUE);
		/* port: (its teleporter shortcut: in time, or failed) */
		mpbots_shortcut_update(bot, &tick);
		mpbots_profile_part(_mpbots_part_take, &started);
		if (!tick.fighting)
		{
			mpbots_bot_walk(bot, &tick);
			mpbots_bot_yield(bot, bot_index, &tick);
		}
		else if (bot->goal_kind == _mpbots_goal_objective || bot->goal_kind == _mpbots_goal_item ||
			bot->goal_kind == _mpbots_goal_vehicle)
		{
			real direction;
			struct object_datum *item;

			if (mpbots_follow_path(bot, tick.player->unit_index, &tick.position, &direction))
			{
				tick.move_direction = direction;
#ifdef HALO_HALO2
				bot->h2_led_tick = tick.now;
				bot->h2_led_direction = direction;
#endif
			}
			/* port: (at a powerup: on to it, still fighting) */
			else if (bot->goal_kind == _mpbots_goal_item &&
				(item = object_try_and_get_and_verify_type(bot->item_index, _object_mask_item)) != NULL &&
				mpbots_distance2d(&item->object.position, &tick.position) > 0.3f)
			{
				tick.move_direction = (real)atan2(item->object.position.y - tick.position.y,
					item->object.position.x - tick.position.x);
				tick.moving = TRUE;
			}
		}
		/* port: fighting at its vantage point: there still, or off it with
		the enemy near (mpbots_tactics.h) */
		if (tick.fighting)
		{
			mpbots_tactics_fight(bot_index, &tick.position, tick.target_distance, &tick.moving, &tick.move_direction,
				&tick.throttle_scale);
		}
		mpbots_vehicle_approach(bot, &tick);
		mpbots_profile_part(_mpbots_part_walk, &started);
		mpbots_bot_weapons(bot, &tick);
		mpbots_bot_unstick(bot, &tick);
	}
	mpbots_profile_part(_mpbots_part_walk, &started);

#ifdef HALO_HALO2
	/* King on a Halo 2 level: holding the hill, its strafe kept within the
	hill's outline, and no jump, which lifts it out of the hill's height */
	if (vehicle_index == NONE && bot->h2_hill_tick == tick.now)
	{
		short keep = tick.moving && (bot->h2_led_tick != tick.now || tick.move_direction != bot->h2_led_direction) ?
			h2_bots_hill_keep(tick.player->unit_index, &tick.move_direction) : 0;

		tick.flags &= ~FLAG(_unit_control_jump_bit);
		if (keep)
		{
			mpbots_globals.play.h2_hill_kept++;
			bot->strafe_sign = -bot->strafe_sign;
			bot->strafe_until_tick = tick.now + TICKS_PER_SECOND / 2;
			if (keep == 2)
				tick.moving = FALSE;
		}
	}
	/* a Halo 2 level, on foot, off its path (a strafe, a step back, getting
	unstuck, straight on where a path ended short): not off the level - the
	way turned to one with ground under it, or stood; a strafe goes the
	other way next, a walk straight on is given up (h2_bots.c) */
	if (tick.moving && vehicle_index == NONE && tick.object->object.parent_object_index == NONE &&
		(bot->h2_led_tick != tick.now || bot->h2_straight_tick == tick.now || bot->h2_escape_tick == tick.now ||
			tick.move_direction != bot->h2_led_direction))
	{
		boolean straight = bot->h2_straight_tick == tick.now && bot->h2_led_tick == tick.now &&
			tick.move_direction == bot->h2_led_direction;
		short footing = h2_bots_footing(tick.player->unit_index, &tick.position, &tick.move_direction);

		if (footing)
		{
			mpbots_globals.play.h2_footing_kept++;
			tick.flags &= ~FLAG(_unit_control_jump_bit);
			if (tick.fighting)
			{
				bot->strafe_sign = -bot->strafe_sign;
				bot->strafe_until_tick = tick.now + TICKS_PER_SECOND / 2;
			}
			/* (straight on to its goal: stood, and the walk given up) */
			if (footing == 2 || straight)
				tick.moving = FALSE;
			if (straight && bot->climb_until_tick)
				bot->climb_until_tick = tick.now;
		}
	}
	/* (and no jump, on its path or off it, that carries it off the level:
	one in a fight or over a low wall cleared the railing; a hop's own jump
	is pressed after this) */
	if (tick.moving && vehicle_index == NONE && TEST_FLAG(tick.flags, _unit_control_jump_bit) &&
		!h2_bots_jump_lands(tick.player->unit_index, &tick.position, tick.move_direction))
	{
		tick.flags &= ~FLAG(_unit_control_jump_bit);
		mpbots_globals.play.h2_footing_kept++;
	}
	/* (a drop being taken: off its edge slowly when it is a tall one, and
	no further than its landing - h2_bots.c) */
	if (tick.moving && vehicle_index == NONE && bot->hop_index != NONE && bot->hop_take_tick)
	{
		struct ai_nav_hop const *hop = ai_nav_hop_get(bot->hop_index);

		if (hop && hop->kind == _ai_nav_hop_drop && !hop->needs_jump)
			tick.throttle_scale *= h2_bots_drop_pace(&tick.position, &hop->edge, &hop->exit);
	}
#endif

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

	/* port: grenades, by the fight's situation (on foot) */
	if (vehicle_index == NONE)
		mpbots_grenade_update(bot, &tick);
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
			if (mpbots_tracing())
				platform_log("mpbots: trace bot %ld through hop %ld (kind %d) at (%.1f %.1f %.1f) region %ld, its exit's %ld",
					bot_index + 1, bot->hop_via, (int)hop->kind, tick.position.x, tick.position.y, tick.position.z,
					ai_nav_region(surface_index), ai_nav_region(hop->exit_surface_index));
		}
		bot->hop_via = NONE;
	}
	/* a press is one tick held and the next released (the jump, the grenade,
	the blow, the reload, the action button: port, into and out of a
	vehicle), as a player's buttons are; the trigger and the
	swap button may be held */
	{
		unsigned long pressed = FLAG(_unit_control_jump_bit) | FLAG(_unit_control_throw_grenade_bit) |
			FLAG(_unit_control_use_equipment_bit) | FLAG(_unit_control_weapon_reload_bit) |
			FLAG(_unit_control_action_bit);

		tick.flags &= ~(bot->previous_control_flags & pressed);
		bot->previous_control_flags = tick.flags;
	}
	/* (the flag, the ball or the bomb in hand is asked for again, as a
	player's controls ask for the weapon held: an action asking for no weapon
	is the weapon switch that lets Halo 2's bomb go, and a bot dropped it the
	tick it took it) */
	if (bot->held_objective && tick.unit && tick.unit->unit.current_weapon_index != NONE)
		action->desired_weapon_index = tick.unit->unit.current_weapon_index;
#ifdef HALO_HALO2
	/* (a Halo 2 level's ball and flags are taken by touch, and their tags
	must be readied: the game gives no such weapon to a player holding a
	trigger, and a bot fighting at the enemy flag's stand was refused it
	again and again. At one it takes, the triggers let go) */
	{
		unsigned long triggers = FLAG(_unit_control_weapon_primary_trigger_bit) | FLAG(_unit_control_weapon_secondary_trigger_bit);

		if ((tick.flags & triggers) && vehicle_index == NONE && !bot->held_objective &&
			mpbots_takes_flag_at(bot, &tick.position, MPBOTS_BALL_TAKE_REACH, 1.2f, NULL))
		{
			tick.flags &= ~triggers;
			mpbots_globals.play.h2_loose_holds++;
		}
	}
#endif
	action->control_flags = tick.flags;
	action->primary_trigger = TEST_FLAG(tick.flags, _unit_control_weapon_primary_trigger_bit) ? 1.0f : 0.0f;
	if (TEST_FLAG(tick.flags, _unit_control_weapon_primary_trigger_bit))
		mpbots_globals.play.trigger_ticks++;
	mpbots_play_count(bot, &tick);
	mpbots_bot_trace(bot, bot_index, &tick);
	mpbots_profile_part(_mpbots_part_rest, &started);
}

static void mpbots_report(void)
{
	long now = game_time_get();
	long count = 0, index;
	long fired = 0, hit = 0;
	char line[600];
	int length = 0;

#ifdef HALO_HALO2
	/* (with the tick's profile on, HALO_TICK_PROFILE, twenty seconds apart: a slow machine's test run is over
	before the game's first minute) */
	if (mpbots_profile_enabled() && mpbots_globals.last_report_tick != NONE &&
		now - mpbots_globals.last_report_tick < TICKS_PER_SECOND * 20)
	{
		return;
	}
	if (!mpbots_profile_enabled())
#endif
	if (mpbots_globals.last_report_tick != NONE && now - mpbots_globals.last_report_tick < TICKS_PER_SECOND * 60)
		return;
	mpbots_globals.last_report_tick = now;
#ifdef HALO_HALO2
	if (mpbots_guided_searches || mpbots_guided_switches)
		platform_log("mpbots: tick %ld: %ld searches to a way-point on the way to a far goal, %ld of them reached, %ld to a jump on "
			"the way; %ld to a switch that opens a shut way", now, mpbots_guided_searches, mpbots_guided_reached, mpbots_guided_hops,
			mpbots_guided_switches);
#endif
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
	{
		struct mpbots_bot *bot = &mpbots_globals.bots[index];
		struct player_datum *player = bot->player_index != NONE ? player_try_and_get(bot->player_index) : NULL;

		if (!player)
			continue;
		count++;
		fired += player->statistics.shots_fired;
		hit += player->statistics.shots_hit;
		if (length < (int)sizeof(line) - 40)
			length += snprintf(line + length, sizeof(line) - (size_t)length, " %ld:%d/%d", index + 1,
				(int)player->statistics.kills[0], (int)player->statistics.deaths);
	}
	line[length] = 0;
	if (!count || !mpbots_globals.ticks)
		return;
	platform_log("mpbots: tick %ld, %ld bots (%s): %.0f us/tick (%.1f a bot), searches %ld (%ld failed, %ld short, %ld full, %ld unavoided, %ld unsmoothed, tick %.0f us, "
		"helper %.0f us), shots %ld hit %ld, flag taken %ld (enemy stand reached %ld), ball taken %ld, kills/deaths%s", now, count,
		mpbots_skill_names[mpbots_skill()],
		(double)mpbots_globals.tick_us / (double)mpbots_globals.ticks,
		mpbots_globals.bot_ticks ? (double)mpbots_globals.tick_us / (double)mpbots_globals.bot_ticks : 0.0,
		mpbots_globals.searches, mpbots_globals.search_failures, mpbots_globals.search_partials, mpbots_globals.search_overflows,
		mpbots_globals.search_unavoided, mpbots_globals.search_unsmoothed,
		(double)mpbots_globals.search_us / (double)mpbots_globals.ticks,
		(double)mpbots_helper.helper_us / (double)mpbots_globals.ticks, fired, hit, mpbots_globals.flag_grabs,
		mpbots_globals.stand_visits, mpbots_globals.ball_grabs, line);
	if (mpbots_globals.steps_moved_in)
		platform_log("mpbots: paths at tick %ld: %ld steps moved in from a floor's open edge, %ld ticks a near step held for the way on",
			now, mpbots_globals.steps_moved_in, mpbots_globals.steps_held);
	platform_log("mpbots: moves at tick %ld: stuck %ld (a low wall %ld, a tall one %ld, nothing %ld; on a vehicle %ld), goals given up %ld; "
		"powerups gone for/taken: health %ld/%ld, overshield %ld/%ld, camouflage %ld/%ld; bodies restored %ld; "
		"ladders %ld, gone to %ld, climbed %ld; teleporters %ld (shortcuts: weighed %ld, taken %ld, through %ld, "
		"failed %ld, dropped %ld; through as the last way %ld, by chance %ld)",
		now, mpbots_globals.stuck_events, mpbots_globals.stuck_low, mpbots_globals.stuck_tall, mpbots_globals.stuck_clear,
		mpbots_globals.stuck_vehicle, mpbots_globals.stuck_giveups, mpbots_globals.powerups_sought[_mpbots_powerup_health],
		mpbots_globals.powerups_taken[_mpbots_powerup_health], mpbots_globals.powerups_sought[_mpbots_powerup_overshield],
		mpbots_globals.powerups_taken[_mpbots_powerup_overshield], mpbots_globals.powerups_sought[_mpbots_powerup_camouflage],
		mpbots_globals.powerups_taken[_mpbots_powerup_camouflage], mpbots_globals.bodies_restored, mpbots_globals.ladder_count,
		mpbots_globals.ladder_tries, mpbots_globals.ladder_climbs, mpbots_globals.teleporter_count - mpbots_globals.ladder_count,
		mpbots_globals.shortcut_measures, mpbots_globals.shortcut_takes, mpbots_globals.shortcut_through[_mpbots_through_shortcut],
		mpbots_globals.shortcut_failures, mpbots_globals.shortcut_drops, mpbots_globals.shortcut_through[_mpbots_through_last_way],
		mpbots_globals.shortcut_through[_mpbots_through_by_chance]);
	/* port: (each teleporter's bots sent, by how they came to it, and its
	failures as a shortcut: the map's teleporters' census; a line more for
	every ten or so - Chiron TL34's thirty) */
	if (mpbots_globals.teleporter_count > mpbots_globals.ladder_count)
	{
		length = 0;
		for (index = 0; index < mpbots_globals.teleporter_count; index++)
		{
			if (!mpbots_globals.teleporters[index].ladder)
			{
				length += snprintf(line + length, sizeof(line) - (size_t)length,
					"%s %ld sent %ld (shortcut %ld, last way %ld, chance %ld) failed %ld", length ? ";" : "", index + 1,
					mpbots_teleporter_sent(index), mpbots_globals.teleporters[index].through[_mpbots_through_shortcut],
					mpbots_globals.teleporters[index].through[_mpbots_through_last_way],
					mpbots_globals.teleporters[index].through[_mpbots_through_by_chance], mpbots_globals.teleporters[index].failures);
			}
			if (length > 0 && (length > (int)sizeof(line) - 100 || index + 1 >= mpbots_globals.teleporter_count))
			{
				line[MIN(length, (int)sizeof(line) - 1)] = 0;
				platform_log("mpbots: teleporters at tick %ld:%s", now, line);
				length = 0;
			}
		}
	}
	platform_log("mpbots: play at tick %ld: stuck fighting %ld, walking with no path %ld; grenades %ld; jumps fighting %ld, "
		"moving %ld; weapons picked up %ld (power %ld); power weapon held %.1f%%, two weapons %.1f%% of the time; "
		"goals with no way %ld, strafes blocked %ld, low walls jumped %ld, jump shortcuts %ld; backed off to recharge %ld, "
		"crouched behind cover %ld s, pushed in on a weakened enemy %ld s; aimed at the head %ld s, at the feet %ld s",
		now, mpbots_globals.play.stuck_fighting, mpbots_globals.play.stuck_pathless, mpbots_globals.play.grenades_thrown,
		mpbots_globals.play.jumps_fighting, mpbots_globals.play.jumps_moving, mpbots_globals.play.weapon_pickups, mpbots_globals.play.power_pickups,
		mpbots_globals.play.alive_ticks ? 100.0 * mpbots_globals.play.power_ticks / mpbots_globals.play.alive_ticks : 0.0,
		mpbots_globals.play.alive_ticks ? 100.0 * mpbots_globals.play.two_weapon_ticks / mpbots_globals.play.alive_ticks : 0.0,
		mpbots_globals.play.goals_unreachable, mpbots_globals.play.fight_blocks, mpbots_globals.play.walk_jumps,
		mpbots_globals.play.jump_shortcuts, mpbots_globals.play.retreats, mpbots_globals.play.cover_crouch_seconds,
		mpbots_globals.play.push_seconds, mpbots_globals.play.aim_spots[_mpbots_aim_head], mpbots_globals.play.aim_spots[_mpbots_aim_feet]);
#ifdef HALO_HALO2
	if (mpbots_globals.play.h2_footing_kept || mpbots_globals.play.h2_hops_fell || mpbots_globals.play.h2_steps_blocked)
	{
		platform_log("mpbots: footing at tick %ld: kept from walking off the level %ld ticks; jumps and drops that ended "
			"off the level %ld; paths with a step no biped walks %ld", now, mpbots_globals.play.h2_footing_kept,
			mpbots_globals.play.h2_hops_fell, mpbots_globals.play.h2_steps_blocked);
	}
	if (mpbots_globals.play.h2_hill_kept)
		platform_log("mpbots: hill at tick %ld: kept within the hill %ld ticks", now, mpbots_globals.play.h2_hill_kept);
	if (mpbots_globals.play.h2_shots_held)
		platform_log("mpbots: allies at tick %ld: shots and blows held for an ally %ld ticks", now, mpbots_globals.play.h2_shots_held);
	if (mpbots_globals.play.h2_loose_steps)
		platform_log("mpbots: loose ball or flag at tick %ld: walked onto in a fight %ld ticks, fire held at one %ld ticks", now,
			mpbots_globals.play.h2_loose_steps, mpbots_globals.play.h2_loose_holds);
#endif
	platform_log("mpbots: fights at tick %ld (%s): trigger held %ld ticks; hits on bots %ld (damage %.1f), on players %ld "
		"(damage %.1f); players' hits on bots %ld (damage %.1f)", now, mpbots_skill_names[mpbots_skill()],
		mpbots_globals.play.trigger_ticks, mpbots_globals.play.hits_on_bots, (double)mpbots_globals.play.damage_to_bots,
		mpbots_globals.play.hits_on_players, (double)mpbots_globals.play.damage_to_players,
		mpbots_globals.play.player_hits_on_bots, (double)mpbots_globals.play.player_damage_to_bots);
	platform_log("mpbots: items at tick %ld: spawns %ld; gone for/taken: power weapons %ld/%ld, weapons %ld/%ld, overshield %ld/%ld, "
		"camouflage %ld/%ld, health %ld/%ld, grenades %ld/%ld; waited for the next %ld; weapons changed for the range %ld, "
		"the one to drop chosen %ld; grenades: behind cover %ld, a group %ld, a vehicle %ld, a carrier %ld, a stick %ld, "
		"middle range %ld, held back for a teammate %ld", now, mpbots_spawns.count,
		mpbots_globals.play.spawns_sought[_mpbots_spawn_power], mpbots_globals.play.spawns_taken[_mpbots_spawn_power],
		mpbots_globals.play.spawns_sought[_mpbots_spawn_weapon], mpbots_globals.play.spawns_taken[_mpbots_spawn_weapon],
		mpbots_globals.play.spawns_sought[_mpbots_spawn_overshield], mpbots_globals.play.spawns_taken[_mpbots_spawn_overshield],
		mpbots_globals.play.spawns_sought[_mpbots_spawn_camouflage], mpbots_globals.play.spawns_taken[_mpbots_spawn_camouflage],
		mpbots_globals.play.spawns_sought[_mpbots_spawn_health], mpbots_globals.play.spawns_taken[_mpbots_spawn_health],
		mpbots_globals.play.spawns_sought[_mpbots_spawn_grenades], mpbots_globals.play.spawns_taken[_mpbots_spawn_grenades],
		mpbots_globals.play.spawn_waits, mpbots_globals.play.range_switches, mpbots_globals.play.drop_choices,
		mpbots_globals.play.grenades_by_reason[_mpbots_grenade_reason_cover], mpbots_globals.play.grenades_by_reason[_mpbots_grenade_reason_group],
		mpbots_globals.play.grenades_by_reason[_mpbots_grenade_reason_vehicle], mpbots_globals.play.grenades_by_reason[_mpbots_grenade_reason_carrier],
		mpbots_globals.play.grenades_by_reason[_mpbots_grenade_reason_stick], mpbots_globals.play.grenades_by_reason[_mpbots_grenade_reason_range],
		mpbots_globals.play.grenades_held_back);
	ai_nav_report(now);
	/* port: (the lanes, vantage points and posts: mpbots_tactics.h) */
	mpbots_tactics_report(now);
	if (mpbots_profile.enabled > 0)
	{
		double ticks = (double)mpbots_globals.ticks;

		platform_log("mpbots: tick %ld split (us/tick): look %.1f fight %.1f goal %.1f take %.1f walk %.1f rest %.1f scan %.1f | "
			"rays a tick: down %.2f (%.1f us) sight %.2f (%.1f us)", now,
			mpbots_profile.part_us[_mpbots_part_look] / ticks, mpbots_profile.part_us[_mpbots_part_fight] / ticks,
			mpbots_profile.part_us[_mpbots_part_goal] / ticks, mpbots_profile.part_us[_mpbots_part_take] / ticks,
			mpbots_profile.part_us[_mpbots_part_walk] / ticks, mpbots_profile.part_us[_mpbots_part_rest] / ticks,
			mpbots_profile.part_us[_mpbots_part_scan] / ticks, mpbots_profile.below_rays / ticks,
			mpbots_profile.below_us / ticks, mpbots_profile.sight_rays / ticks, mpbots_profile.sight_us / ticks);
#ifdef HALO_HALO2
		platform_log("mpbots: tick %ld answers (count, ms each): the path with its avoidance %ld, %.1f; with one object left out "
			"%ld, %.1f; the learning %ld, %.1f; the path without the avoidance %ld, %.1f", now,
			mpbots_profile_answers.count[0], mpbots_profile_answers.count[0] ? mpbots_profile_answers.us[0] / 1000.0 / mpbots_profile_answers.count[0] : 0.0,
			mpbots_profile_answers.count[1], mpbots_profile_answers.count[1] ? mpbots_profile_answers.us[1] / 1000.0 / mpbots_profile_answers.count[1] : 0.0,
			mpbots_profile_answers.count[2], mpbots_profile_answers.count[2] ? mpbots_profile_answers.us[2] / 1000.0 / mpbots_profile_answers.count[2] : 0.0,
			mpbots_profile_answers.count[3], mpbots_profile_answers.count[3] ? mpbots_profile_answers.us[3] / 1000.0 / mpbots_profile_answers.count[3] : 0.0);
#endif
	}
}

/* where bots play: the games mpbots_lobby.c adds them to, a local (split
screen) game and a game this machine hosts for others (system link; a
dedicated server's with mpbots.dedicated on, or a matchmaking server's: the
bots of a match the site started short, which the lobby adds without
mpbots.dedicated, stood still all game when only that setting let them
play). A client's game has none, so it skips the walk over its players
every tick */
static boolean mpbots_play_here(void)
{
#ifdef HALO_SERVER
	if (!config_boolean("mpbots.dedicated") && !server_matchmaking_active())
		return FALSE;
#endif
	return network_game_is_splitscreen_local() || game_connection() == _game_connection_network_server;
}

void mpbots_update_actions(struct player_action *actions)
{
	struct data_iterator iterator;
	struct player_datum *player;
	unsigned long long started;
	long count = 0;

	if (!game_engine_running() || !mpbots_play_here())
		return;
#ifdef HALO_HALO2
	/* (a Halo 3 film played back plays its bots' actions itself: halo2/h3_film.c) */
	{
		boolean h3_film_playing(void);

		if (h3_film_playing())
			return;
	}
#endif
	started = mpbots_time_us();
	mpbots_profile_enabled();
	mpbots_globals.skill = mpbots_skill();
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
			mpbots_powerups_find();
			/* port: (once a second too: the found tick is the powerups') */
			if (mpbots_powerups.found_tick == game_time_get())
				mpbots_spawns_find();
			/* port: the map's lanes and vantage points (a bounded step a
			tick), the roles (mpbots_tactics.h) */
			mpbots_tactics_update();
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
			/* (a hosted game's clients drive their copy of the bot by this
			action, as they drive a player's by their input) */
			update_server_set_ticked_action(iterator.datum_index, &actions[absolute_index]);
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
		mpbots_vehicle_census();
	}
}

#endif
