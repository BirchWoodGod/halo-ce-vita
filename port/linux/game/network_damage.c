/*
NETWORK_DAMAGE.C

The distributed netcode's damage (port/linux/NETCODE.md, stage 5, and what
being hit looks and feels like on the clients).

- The host deals all damage. Every tick it sends its clients the damage it
  dealt to units: whom, with what, from where, how much, and to what
  effect. A client replays what that damage does beside the harm (the
  host's shields and health come with the units' states): a player's
  screen flash and shake, the unit's flinch, pain sound, knockback and
  stun, the scope it was knocked out of, and whom the HUD shows it was hit
  by. A killing blow it replays whole, so that the body falls as the shot
  had it and the kill is announced with the host's killer (an actor's, no
  player's, counted by no one there).
- A client deals no damage itself. What its own players' shots, grenades,
  melee and vehicles hit it reports to the host, which deals it once it has
  checked it: the report is of that machine's player, the damage one that
  player's weapons (now or lately), a grenade the host saw them throw
  (each throw's explosion once) or the vehicle they drove deal, of the
  shape the game gives it (at a point, a melee blow from the
  striker, a collision from the vehicle), the target about where the host
  had it when the shooter saw it (the host keeps a second of where
  players' units and vehicles were, and looks back as far as the report
  was made: the host's tick the client had last heard of then; one older
  than that second is refused, as a burst of reports held back is), a
  melee blow from where the host had the player and the target within
  their reach, a collision from where the host had their vehicle, the
  impact at the target, and no more reports than the weapon that deals
  them fires (an explosion's hits are one, each object hit once). What the
  shooter saw hit, hits. The host's own copies of a client's projectiles
  deal nothing (the client's report does), unless that client has left
  the game.
- The damage to a unit goes to the machines of the players it concerns
  (the unit's, its riders', the damage's owner's) and those sent the
  unit's player this tick, which see it; a killing blow to all.
- Scenery and devices that can be destroyed (lights, panels) are the
  map's, at the same index on every machine. A client reports its hits on
  them like any other, and every client deals the host's damage to its own
  copy, which breaks and plays its effects as the host's did.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "networking/network_game_globals.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "effects/effect_definitions.h"
#include "physics/collision_model_definitions.h"
#include "physics/collision_models.h"
#include "physics/collision_bsp.h"
#include "objects/damage_resistances.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "scenario/scenario.h"
#include "units/units.h"
#include "physics/collisions.h"
#include "physics/collision_usage.h"
#include "host_evidence.h"
#include "network_distributed.h"
#include "network_rules.h"
#include "line_of_sight.h"
#include "mcc_grenades.h"
#include "mcc_damage.h"
#include "network_damage_checks.h"
#if defined(HALO_STUBBS_LIMITS) && defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
#include "stubbs_mode.h"
#endif

#include <math.h>

/* damage.c's */
void damage_replay_player_effect(long player_index, struct damage_data *damage, real total_damage);
void damage_replay_aftermath(long object_index, struct damage_data *damage, unsigned long being_damaged_flags,
	real shield_damage, real body_damage, real body_damage_multiplier, short body_part);
void damage_replay_static(long object_index, struct damage_data *damage, short node_index, short region_index,
	short material_index);
void damage_replay_kill(long object_index, struct damage_data *damage, short node_index, short region_index,
	short material_index);
/* network_distributed.c's */
void distributed_set_death(short dead_player_index, byte killing_player_index, boolean friendly_fire,
	boolean killed_by_vehicle, boolean killed_by_biped);
boolean distributed_get_death(short dead_player_index, byte *killing_player_index, boolean *friendly_fire,
	boolean *killed_by_vehicle, boolean *killed_by_biped);
/* cache_files.c's */
boolean tag_index_is_group(long tag_index, long group_tag);
/* (the host) whether a machine's players report a static target's own
damage (network_server_message_handler.c) */
boolean network_game_server_machine_reports_static_damage(long machine_index);
/* game_engine.c's */
long game_engine_network_player_score(long player_index);
/* physics.c's (world units a tick, each tick) */
extern real global_gravity;
/* port_config.c's */
int config_boolean(char const *name);
char const *config_string(char const *name); /* port (Halo 2 mode, dual wielding: the left-hand weapon, at the file's end - one line, so that the mode-off build's line numbers stay) */ HALO2(static void h2_damage_note_left_weapon(short player_index, long unit_index); static real h2_damage_dual_rate(short player_index, long damage_index, real rate);) HALO2(struct distributed_damage_event; enum { _damage_event_static_state_bit = 7 }; static boolean h3_static_state_take(struct distributed_damage_event const *event);) /* port (a Halo 3 level: scenery and machines broken before a machine loaded, at the file's end) */ HALO2(struct distributed_hit_report; static struct { boolean active; long object_index; real_vector3d normal; } h3_refire; static int h3_hitreg_report(short player_index, struct distributed_hit_report const *report, boolean area, boolean grenade, struct distributed_hit_report *refired, char const **reason); static boolean h3_hitreg_host_deals(struct damage_data const *damage, long object_index); static void h3_hitreg_new_game(void); static short h3_effect_damage_depth; boolean halo3_mode_active(void);) /* port (a Halo 3 game: hits registered the way Halo 3's are, at the file's end) */

enum
{
	MAXIMUM_DAMAGE_EVENTS_PER_TICK = 256,
	MAXIMUM_HIT_REPORTS_PER_TICK = 256,
	MAXIMUM_ENTRIES_PER_MESSAGE = 64,
	/* the weapons a player has carried lately, whose damage the host takes
	from them (a grenade lands, a rocket arrives, after its thrower has
	died or dropped the launcher) */
	MAXIMUM_RECENT_WEAPONS = 8,
	RECENT_WEAPON_TICKS = 10 * TICKS_PER_SECOND,
	/* the grenades a player has thrown lately, as the host's own game threw
	them, whose damage the host takes from them: each goes off once, within
	RECENT_WEAPON_TICKS of its throw. Each player has their own (all of
	MAXIMUM_TRACKED_PLAYERS); one that hits nothing is kept the whole time,
	so this is more than a player throws in it, infinite grenades and all
	(a throw takes most of a second); past it the oldest gives way */
	MAXIMUM_GRENADE_THROWS = 32,
	/* (a player's hits: a bucket of seconds of fire, three, filling at a
	second a second, a hit taking what one of its weapon's projectiles
	takes to fire, at twice the weapon's fastest rate: a shotgun's
	pellets, a spray; an explosion's hits are one, however many it hits.
	The burst and the margin are a dedicated server's to set,
	network_damage_checks.h) */
	/* the hits a second of what no trigger's rate says: melee, a
	grenade, a vehicle, a weapon's own detonation */
	MELEE_HITS_PER_SECOND = 4,
	GRENADE_HITS_PER_SECOND = 4,
	VEHICLE_HITS_PER_SECOND = 15,
	EFFECT_HITS_PER_SECOND = 4,
	/* the explosions' hits of a tick told apart, a player's (an explosion
	and an object each) */
	MAXIMUM_EXPLOSIONS_PER_TICK = 64,
	/* what weapons and grenades deal, remembered (a power of two) */
	DAMAGE_RATE_CACHE_SIZE = 1024,
	/* the damage events kept for killing blows */
	RESERVED_KILL_EVENTS = 64,
	/* how long after a push a client gives a vehicle it drives the host's
	word of it may still come, and the pushes kept for that long (two a
	tick for each local driver) */
	PREDICTED_PUSH_TICKS = 2 * TICKS_PER_SECOND,
	MAXIMUM_PREDICTED_PUSHES = 2 * MAXIMUM_LOCAL_PLAYERS * PREDICTED_PUSH_TICKS,
	/* tags within tags followed looking for a damage effect */
	MAXIMUM_TAG_DEPTH = 4,
	/* the ticks of where players' units and vehicles were, a power of two
	(about a second) */
	TARGET_HISTORY_TICKS = 32,
	/* ... looked back over beyond the host's tick a report was made at (the
	frame drawn a tick behind, the report's own tick) */
	TARGET_HISTORY_SLACK_TICKS = 3,
	/* ... and how old a report may be (a slow link's round trip, a report
	sent again): older, it is refused, as a burst after the network was lost
	is; one older than the history is looked back over as far as it goes */
	REPORT_MAXIMUM_AGE_TICKS = 3 * TICKS_PER_SECOND,
	/* the players whose machines a unit's damage goes to, told (the unit's,
	its riders', its owner's): with more, it goes to every machine */
	MAXIMUM_EVENT_PLAYERS = 8,
	/* where each player's unit was, every so many ticks, and how many of
	those are kept (a power of two: about thirteen seconds; what they fire
	outlives the history: a rocket's flight, a grenade its thrower) */
	PLAYER_TRAIL_INTERVAL_TICKS = 3,
	/* ... looked over from no earlier than the report's machine's round
	trip and this before now (a report made longer ago, sent again after a
	loss, has its shooter where they were then; one that says it was made
	long ago does not look further back than that) */
	PLAYER_TRAIL_REPORT_SLACK_TICKS = TICKS_PER_SECOND,
	PLAYER_TRAIL_POINTS = 128,
	PLAYER_TRAIL_TICKS = PLAYER_TRAIL_INTERVAL_TICKS * PLAYER_TRAIL_POINTS,
	/* where a player could see and fire from, each tick of the history and
	each point of the trail: their camera, their head, the gun of the
	vehicle seat they drive or gun (network.hit_line_of_sight) */
	MAXIMUM_SIGHT_POINTS = 3,
	/* ... the ticks of them a shot is tried from: as many around the tick
	the shooter is rewound to (line_of_sight_rewind_window: the report's
	stamp and the client's round trip, and its jitter), and before them for
	the projectile's flight */
	SHOT_SAMPLES_REWOUND = 12,
	SHOT_SAMPLES_IN_FLIGHT = 4,
	/* ... the ticks more than its flight to the target looked back over
	(the projectile's first tick, the share of its range rounded) */
	SHOT_FLIGHT_SLACK_TICKS = 2,
	/* ... and the longest flight looked back over for one that does not
	home in (a slow one fired from where the shooter was more than a second
	before it hit is checked from the later ticks only) */
	SHOT_STRAIGHT_FLIGHT_MAXIMUM_TICKS = TICKS_PER_SECOND,
	MAXIMUM_SHOT_STARTS = (SHOT_SAMPLES_REWOUND + SHOT_SAMPLES_IN_FLIGHT) * MAXIMUM_SIGHT_POINTS,
	/* ... and the collision tests a report's line takes at most (one
	refused takes them all: a few hundred) */
	LINE_OF_SIGHT_BUDGET = 1024,
	/* (hit_shot_check) the shots the host saw each player fire, kept (a
	trigger's pull each, however many projectiles: a few seconds of the
	fastest fire), the hits each projectile pays for (one passing through
	two, a needle's impact and its detonation), and how long a hit that
	came before its shot waits for it (the report and the shot's input in
	one packet: the report is handled first) */
	MAXIMUM_SEEN_SHOTS = 64,
	SHOT_HITS_PER_PROJECTILE = 2,
	SHOT_WAIT_TICKS = 10,
	MAXIMUM_PENDING_REPORTS = 64,
	/* (hit_explosion_check) each player's projectiles the host had of late
	(the oldest's place given to a new one), and the points of each one's
	path kept (a tick apart, its first besides) */
	MAXIMUM_TRACKED_PROJECTILES = 16,
	MAXIMUM_IMPACT_OBJECTS = 8,
	PROJECTILE_TRACK_POINTS = 16,
};

/* the players the host's tables keep (damage_host, below), by their datums'
absolute indices: every player a game holds, or a console's own hosting
limit (HALO_CONSOLE_HOST_PLAYERS: the original Xbox hosts 16 and joins
games of 32, and its tables for 32 were about 600 KB of its 64 MB). A
console host gives its players no slot past it (network_game_manager.c),
and a player past it would have none of the host's checks: their reports
are refused, as a player's the host doesn't have */
#if defined(HALO_CONSOLE_HOST_PLAYERS) && HALO_CONSOLE_HOST_PLAYERS < HALO_PORT_MAXIMUM_NETWORK_PLAYERS
#define DAMAGE_HOST_PLAYERS HALO_CONSOLE_HOST_PLAYERS
#else
#define DAMAGE_HOST_PLAYERS MAXIMUM_TRACKED_PLAYERS
#endif

enum
{
	_damage_event_player_effect,
	_damage_event_aftermath,
	_damage_event_kill,
	/* damage to destructible scenery or a device, to every machine */
	_damage_event_static,
};

/* the objects every machine has from the map, at the same index, which
damage can break (static_target) */
#define STATIC_TARGET_TYPES (_object_mask_scenery | _object_mask_device)

/* what a player's damage is, by how the game deals it (the shape of their
report of it) */
enum
{
	/* a projectile's impact, or its detonation on what it sticks to: at the
	point it hits (the origin the epicenter) */
	_damage_source_impact_bit = 0,
	/* an effect's (an explosion's): to what is within its reach, from the
	point it goes off (the origin the epicenter), area damage */
	_damage_source_area_bit,
	/* a weapon's melee blow: from the striker's head (the origin) and body
	(the epicenter), area damage (unit_cause_player_melee_damage) */
	_damage_source_melee_bit,
	/* the vehicle they drive running into a unit: at the unit (the origin),
	from the vehicle (the epicenter), area damage (physics.c) */
	_damage_source_collision_bit,
};

/* struct distributed_damage_event kill flags */
enum
{
	_damage_event_friendly_fire_bit = 0,
	_damage_event_killed_by_vehicle_bit,
	/* a telefrag (players_update_after_game): its message to the player */
	_damage_event_telefragged_bit,
	/* by a biped that is no player's, an actor (OpenCE's 1.1.1 has it; a
	build before ignores it) */
	_damage_event_killed_by_biped_bit,
	/* on an aftermath only: the push of a vehicle by its own looping effect
	(a boost), which its driver's machine gives it itself. Bit 4, as
	OpenCE's builds have it; an older build reads kill flags only on kills */
	_damage_event_vehicle_push_bit = 4,
};

/* what damage.c and projectiles.c have their tags' flags and choices as */
enum
{
	/* struct damage_effect_definition flags */
	_damage_effect_dont_scale_damage_by_distance_bit = 0,
};
enum
{
	/* struct damage_definition flags */
	_damage_detonates_explosives_bit = 5,
	_damage_only_hurts_shields_bit,
	_damage_skips_shields_bit = 9,
};
enum
{
	/* struct damage_resistance flags */
	_damage_resistance_takes_shield_damage_for_children_bit = 0,
	_damage_resistance_takes_body_damage_for_children_bit,
	_damage_resistance_parent_never_takes_body_damage_for_us_bit = 4,
	_damage_resistance_only_hurt_by_explosives_bit,
};
enum
{
	/* struct _projectile_definition detonation_timer_starts */
	_projectile_detonation_timer_starts_immediately = 0,
};

/* world units: how far the host may have the target from where the
shooter saw it (with how far it moves in half a second), and the impact
from the target */
#define REPORT_TARGET_TOLERANCE 3.0f
#define REPORT_TARGET_LEAD_TICKS 15.0f
#define REPORT_IMPACT_TOLERANCE 2.0f
/* ... and from where the host had a player's unit or vehicle then (with how
far it moves in a few ticks: a client's copy runs a little ahead of the
host's word on it), and further for a vehicle's (its size, and as far as a
client's own vehicle is from the host's before it is put right,
network_objects.c) */
#define REPORT_HISTORY_TOLERANCE 2.0f
#define REPORT_HISTORY_LEAD_TICKS 3.0f
#define REPORT_VEHICLE_TOLERANCE 4.0f
/* ... a unit a vehicle runs into from the vehicle: their sizes, and the push
it gives the unit (twice its speed, physics.c) and a tick of it */
#define REPORT_COLLISION_LEAD_TICKS 3.0f
/* ... and what a player fires from where the host had them (a client's
player is where it says within a tolerance of the host's, a weapon's muzzle
is off the unit; a vehicle's the vehicle's size more) */
#define REPORT_RANGE_TOLERANCE 6.0f
/* how far apart the origin and the epicenter of what hits at a point are
(one point, as the client had it) */
#define REPORT_POINT_TOLERANCE 0.01f
/* how far from the origin anything in a report is (world units), and the
largest damage scale a client's hit has: a melee blow's, airborne
(unit_update_melee), anything else's all of it */
#define REPORT_WORLD_BOUND 32768.0f
#define REPORT_MAXIMUM_MELEE_SCALE 1.5f
/* (hit_aim_cone) how far off the line of the shooter's aim a shot's impact
may be at any distance (their sight points are the host's, not the
client's), world units */
#define REPORT_AIM_TOLERANCE 1.5f
/* (hit_region_check) how far off the impact a head the client says it hit
may be found (a hit on its edge), world units */
#define REPORT_REGION_TOLERANCE 0.05f
#define REPORT_REGION_PILL_RADIUS 0.25f
/* (hit_explosion_check) how far an explosion's epicenter may be from the
path the host had of the projectile (the client's own is fired from where
it had the player), world units; and how far past where the host's went
off, or is now, the client's may have gone (its target further on), at
most */
#define REPORT_PROJECTILE_PATH_TOLERANCE 3.0f
#define REPORT_PROJECTILE_PATH_EXTENSION 20.0f
/* ... and how far one goes in a tick, at most, for one that went off before
the host saw it in flight */
#define REPORT_PROJECTILE_TICK_MAXIMUM 4.0f
/* the parts of a unit a blow lands on (model_animations.c's
NUMBER_OF_DAMAGE_PARTS): the aftermath's ping animation is chosen by one */
#define DAMAGE_PART_COUNT 11

/* the damage flags a client's hit has: what its own object_cause_damage is
given (neither the host's instant kills nor its passengers' passthrough) */
#define REPORT_DAMAGE_FLAGS (FLAG(_damage_area_of_effect_bit) | FLAG(_damage_create_localized_effect_bit) | \
	FLAG(_damage_from_weapon_bit) | FLAG(_damage_damaged_one_object_bit))

/* the host's struct damage_data, as the other machines have it */
struct distributed_damage
{
	long definition_index;
	unsigned long flags;
	byte owner_player_index;
	byte pad;
	short owner_team_index;
	long owner_object_index;
	real_point3d origin;
	real_point3d epicenter;
	real_vector3d direction;
	real scale;
	real multiplier;
	real material_effect_scale;
	short material_type;
	short pad1;
};

typedef char distributed_damage_size_assert[sizeof(struct distributed_damage) == 0x44 ? 1 : -1];
typedef char distributed_damage_scale_offset_assert[offsetof(struct distributed_damage, scale) == 0x34 ? 1 : -1];

struct distributed_damage_event
{
	byte kind;
	/* the player effect's player; the killing blow's killer */
	byte player_index;
	byte kill_flags;
	byte pad;
	long object_index;
	struct distributed_damage damage;
	unsigned long being_damaged_flags;
	real shield_damage;
	real body_damage;
	real body_damage_multiplier;
	real total_damage;
	short body_part;
	short node_index;
	short region_index;
	short material_index;
	/* the killing blow's killer's score after it (as the host's game type
	has it: its message shows it before the game type's state comes) */
	long killer_score;
};

typedef char distributed_damage_event_size_assert[sizeof(struct distributed_damage_event) == 0x6C ? 1 : -1];
typedef char distributed_damage_event_damage_offset_assert[
	offsetof(struct distributed_damage_event, damage) == 8 ? 1 : -1];
/* (the damage's definition goes as its tag's key in Halo 2 and Halo 3 modes: halo2/h2_tag_map.c) */
typedef char distributed_damage_event_definition_offset_assert[offsetof(struct distributed_damage_event, damage) +
	offsetof(struct distributed_damage, definition_index) == H2_TAG_MAP_DAMAGE_EVENT_DEFINITION ? 1 : -1];

struct distributed_hit_report
{
	long object_index;
	struct distributed_damage damage;
	/* where the shooter had the target */
	real_point3d target_position;
	real_vector3d object_normal;
	short node_index;
	short region_index;
	short material_index;
	boolean has_normal;
	byte pad;
	/* the host's latest tick the client had heard of when it made the report
	(the host looks back as far as that) */
	long host_time;
};

typedef char distributed_hit_report_size_assert[sizeof(struct distributed_hit_report) == 0x6C ? 1 : -1];
typedef char distributed_hit_report_host_time_offset_assert[
	offsetof(struct distributed_hit_report, host_time) == 0x68 ? 1 : -1];
typedef char distributed_hit_report_definition_offset_assert[offsetof(struct distributed_hit_report, damage) +
	offsetof(struct distributed_damage, definition_index) == H2_TAG_MAP_HIT_REPORT_DEFINITION ? 1 : -1];

struct distributed_damage_event_message
{
	struct distributed_message_header header;
	struct distributed_damage_event events[MAXIMUM_ENTRIES_PER_MESSAGE];
};

struct distributed_hit_report_message
{
	struct distributed_message_header header;
	struct distributed_hit_report reports[MAXIMUM_ENTRIES_PER_MESSAGE];
};

/* how far from its firer what a source deals goes off (world units), in
how many ticks from when it is fired, and for how many of them what it
fires is carried at its firer's own speed (a grenade thrown on the run); a
distance below 0 where the tags do not bound it */
struct damage_reach
{
	real distance;
	real ticks;
	real carried_ticks;
	/* how what it deals at a point gets there, for the line from the firer
	(network.hit_line_of_sight): how far it falls for its speed (its gravity
	over its slowest speed squared, per world unit), the radius it turns in
	homing in at its fastest (0 for none), the material types it goes
	through (a bit each, overpenetrate in its material responses), and
	whether it comes from anywhere but its firer (a grenade's, what an
	effect fires, a detonation on what it stuck to: no line from them) */
	real fall;
	real turn_radius;
	unsigned long passable_materials[2];
	boolean indirect;
	/* ... and how its firer's projectile flies (its speeds, as
	projectiles.c changes them: how long it takes to the target; an initial
	speed of 0 for none known, or more than one projectile's that differ) */
	struct line_of_sight_flight flight;
	boolean flight_mixed;
};

/* the vehicle damage in the globals' falling damage block, as vehicles.c
has it */
struct distributed_falling_damage
{
	byte unused0[0x2c];
	struct tag_reference maximum_distance_damage;
	struct tag_reference vehicle_hit_environment_damage_effect;
	struct tag_reference vehicle_killed_unit_damage_effect;
	struct tag_reference vehicle_collision_damage;
	struct tag_reference flaming_death_damage;
};

/* ---------- globals */

/* the host: the damage dealt this tick */
static struct distributed_damage_event damage_events[MAXIMUM_DAMAGE_EVENTS_PER_TICK];
static short damage_event_count;
/* ... dealing a client's report */
static boolean damage_dealing_report;
/* ... why the last report was refused (distributed_report_valid), and its
line of sight: not looked at (NONE), blocked and refused (0), blocked and
taken (1), clear or undecided (2), at the distance; for the combat log */
static char const *damage_report_refusal;
static short damage_report_sight;
static real damage_report_sight_distance;
/* ... each player's weapons of late, and hits left (in the host's tables,
damage_host, below) */
struct damage_player
{
	long definition_indices[MAXIMUM_RECENT_WEAPONS];
	long times[MAXIMUM_RECENT_WEAPONS];
	/* (the grenades thrown, not yet gone off: NONE for none) */
	long throw_times[MAXIMUM_GRENADE_THROWS];
	short throw_types[MAXIMUM_GRENADE_THROWS];
	long driven_time;
	/* (the blow of the player's unit with no weapon: units.c's
	unit_unarmed_melee_damage) */
	long unarmed_melee_damage_index;
	long unarmed_time;
	real hit_seconds;
	long hit_seconds_time;
	/* (hit_shot_check) the shots the host saw them fire: when (NONE for
	none), and the hits each has left to pay for */
	long shot_times[MAXIMUM_SEEN_SHOTS];
	short shot_hits[MAXIMUM_SEEN_SHOTS];
	short shot_next;
	/* the last hit at a point taken: its tick, damage, impact and the
	object it hit's outermost parent (the same impact's damage to more than
	one object, a vehicle and its riders, a report each, is paid for once
	that tick: its rate and its shot), and the objects it hit (each once: a
	second report on one is refused; past as many as kept, each pays) */
	long impact_time;
	long impact_definition_index;
	real_point3d impact_point;
	long impact_parent_index;
	long impact_objects[MAXIMUM_IMPACT_OBJECTS];
	short impact_object_count;
};
/* ... the explosions whose hits came this tick, each paid for once, and
the objects each hit (each once), each player's (in the host's tables too) */
struct damage_player_explosions
{
	long time;
	short count;
	struct
	{
		long definition_index;
		real_point3d epicenter;
		long object_index;
	} explosions[MAXIMUM_EXPLOSIONS_PER_TICK];
};
/* where a player could see and fire from (MAXIMUM_SIGHT_POINTS) */
struct damage_sight
{
	short count;
	real_point3d points[MAXIMUM_SIGHT_POINTS];
	/* ... and where they aimed (their unit's aim, hit_aim_cone) */
	real_vector3d aim;
};
/* ... where each player's unit and vehicle were at each of the last ticks
(and whether they drove it), and where they could see from */
struct damage_history_tick
{
	long time;
	struct
	{
		long object_index;
		real_point3d position;
		real speed;
		boolean driving;
	} objects[DAMAGE_HOST_PLAYERS][2];
	struct damage_sight sight[DAMAGE_HOST_PLAYERS];
};
/* ... and where each player's living unit was every few ticks, longer (NONE
for no time: none), how fast it or its vehicle went, and the size of the
vehicle it rode */
struct damage_trail_point
{
	long time;
	real_point3d position;
	real speed;
	real radius;
	struct damage_sight sight;
};
/* ... (hit_explosion_check) a projectile of a player's: its object (NONE
for none), the ticks the host first and last had it, how far it went in
its last tick, and its path (its first point, and the last few a tick
apart, the oldest at next once count is full) */
struct damage_projectile_track
{
	long object_index;
	long first_time;
	long last_time;
	real speed;
	short count;
	short next;
	real_point3d first;
	real_point3d points[PROJECTILE_TRACK_POINTS];
};
/* ... what each weapon or grenade deals, as the tags have it (their walk
is long): the hits a second of a damage effect from it, how it deals it
(the _damage_source flags), and how far from its firer */
struct damage_rate_cache_entry
{
	long source_index;
	long damage_index;
	real rate;
	byte kinds;
	struct damage_reach reach;
};
/* ... the three above, and each player's weapons and explosions, the
host's alone: allocated while this machine hosts
(network_damage_host_tables_allocate, from network_game_server_create), so
that a machine that only joins (most consoles, most of the time) doesn't
carry them; NULL otherwise (about 400 KB). Only the checks of the clients'
hit reports read them, which a host without them doesn't make (it deals
none of the reports: network_damage_handle_reports) */
static struct damage_host_tables
{
	struct damage_history_tick history[TARGET_HISTORY_TICKS];
	struct damage_trail_point trails[DAMAGE_HOST_PLAYERS][PLAYER_TRAIL_POINTS];
	struct damage_rate_cache_entry rate_cache[DAMAGE_RATE_CACHE_SIZE];
	struct damage_player players[DAMAGE_HOST_PLAYERS];
	struct damage_player_explosions explosions[DAMAGE_HOST_PLAYERS];
	struct damage_projectile_track projectiles[DAMAGE_HOST_PLAYERS][MAXIMUM_TRACKED_PROJECTILES];
} *damage_host;
static boolean damage_host_missing_logged;
#define damage_history (damage_host->history)
#define damage_trails (damage_host->trails)
#define damage_rate_cache (damage_host->rate_cache)
#define damage_players (damage_host->players)
#define damage_explosions (damage_host->explosions)
#define damage_projectiles (damage_host->projectiles)
/* ... the players each damage event of this tick goes to the machines of
(NONE for every machine), and the machine of its owner */
static struct
{
	short player_count;
	short player_indices[MAXIMUM_EVENT_PLAYERS];
	long owner_machine_index;
} damage_event_destinations[MAXIMUM_DAMAGE_EVENTS_PER_TICK];
/* for the automated tests' reports (network_test.c) */
static long damage_rejected_reports;
/* hit reports refused as malformed (a stamp no tick of the game has), among
the rejected */
static long damage_malformed_reports;
/* ... of which for want of a line of sight (network.hit_line_of_sight) */
static long damage_line_of_sight_reports;
static boolean damage_report_refused_line_of_sight;
/* ... or one refused with no mark against its player (Halo 3 mode: a bubble
shield of the host's between) */
static boolean damage_report_refused_quietly;
/* ... whether the host refuses a hit with none, this tick's reports (off,
the default: it deals it and logs it, network.hit_line_of_sight) */
static boolean damage_line_of_sight_enforced = FALSE;
/* ... and whether it logs every hit's line (the automated tests') */
static boolean damage_line_of_sight_log_every = FALSE;
/* hits dealt that had no line of sight, logged (the check not enforced) */
static long damage_line_of_sight_logged;
/* How often the host logs how many client hits it accepted, refused and
logged only (when it refused or logged some). Tells "my shots don't
register" apart from "I missed". The lines for each hit with no line of
sight are as many as LINE_OF_SIGHT_LOG_LINES_PER_WINDOW in each of these
windows; the rest are counted in the summary. */
#define REPORT_LOG_TICKS (30 * TICKS_PER_SECOND)
static struct line_of_sight_log_limit damage_line_of_sight_log_limit = { -1, 0, 0 };
static long damage_dealt_reports;
static long damage_sent_reports;
/* the host's stricter checks (network_damage_checks.h: a dedicated
server's settings), all off unless set */
static struct network_damage_checks damage_checks = { 0, 0, NETWORK_DAMAGE_RATE_PERCENT_DEFAULT,
	NETWORK_DAMAGE_BURST_MILLISECONDS_DEFAULT, 0, 0, 0 };
/* ... the last report refused only for want of its shot (it may wait) */
static boolean damage_report_waits_for_shot;
/* ... the hits whose region (and material) or melee blow the host put
right, and the lines that said so */
static long damage_corrected_regions;
static long damage_corrected_melee;
static struct line_of_sight_log_limit damage_correction_log_limit = { -1, 0, 0 };
/* ... and the reports that wait for their shot (hit_shot_check): from
which machine, since when, and whether only judged (the test module's,
HALO_COMBAT_FORGE) */
static struct
{
	long machine_index;
	long queued_time;
	boolean judge;
	struct distributed_hit_report report;
} damage_pending[MAXIMUM_PENDING_REPORTS];
static short damage_pending_count;
#ifdef HALO_COMBAT_FORGE
/* (the test module's: what the reports' checks and the projectiles' notes
cost, processor time, logged with the summary) */
#include <time.h>
#define FORGE_MICROSECONDS() ((double)clock() * (1000000.0 / (double)CLOCKS_PER_SEC))
static double damage_forge_check_microseconds;
static long damage_forge_checks;
static double damage_forge_projectile_microseconds;
static long damage_forge_projectile_ticks;
#endif
static long damage_replayed_events;

/* a client: its players' hits this tick */
static struct distributed_hit_report damage_reports[MAXIMUM_HIT_REPORTS_PER_TICK];
static short damage_report_count;
/* ... replaying the host's killing blow (its player effect came before),
and its killer and their score after it (NONE: none) */
static boolean damage_replaying_kill;
static long damage_replaying_killer;
static long damage_replaying_killer_score;

/* ---------- common */

word network_damage_entry_size(
	byte type)
{
	return type == _distributed_message_damage_events ?
		sizeof(struct distributed_damage_event) : sizeof(struct distributed_hit_report);
}

static void distributed_damage_from_data(
	struct damage_data const *damage,
	struct distributed_damage *result)
{
	csmemset(result, 0, sizeof(*result));
	result->definition_index = damage->definition_index;
	result->flags = damage->flags;
	result->owner_player_index = distributed_player_to_byte(damage->owner_player_index);
	result->owner_team_index = damage->owner_team_index;
	result->owner_object_index = damage->owner_object_index;
	result->origin = damage->origin;
	result->epicenter = damage->epicenter;
	result->direction = damage->direction;
	result->scale = damage->scale;
	result->multiplier = damage->multiplier;
	result->material_effect_scale = damage->material_effect_scale;
	result->material_type = damage->material_type;
}

/* how many material types a damage message's may be one of: Halo's own,
or, in Stubbs mode, the game's (HALO_STUBBS_LIMITS: Stubbs's two more) */
static short network_damage_material_types(
	void)
{
#if defined(HALO_STUBBS_LIMITS) && defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
	if (stubbs_mode_active())
		return NUMBER_OF_MATERIAL_TYPES;
#endif
	return NUMBER_OF_HALO_MATERIAL_TYPES;
}

/* the damage as this machine has it, FALSE if it cannot be */
static boolean distributed_damage_to_data(
	struct distributed_damage const *damage,
	struct damage_data *result)
{
	if (!tag_index_is_group(damage->definition_index, DAMAGE_EFFECT_DEFINITION_TAG))
		return FALSE;
	damage_data_new(result, damage->definition_index);
	/* (the flags the game has) */
	result->flags = damage->flags & (FLAG(NUMBER_OF_DAMAGE_DATA_FLAGS) - 1);
	result->owner_player_index = distributed_player_from_byte(damage->owner_player_index);
	result->owner_team_index = damage->owner_team_index;
	result->owner_object_index = distributed_object_index_valid(damage->owner_object_index) &&
		object_try_and_get(damage->owner_object_index) ? damage->owner_object_index : NONE;
	result->origin = damage->origin;
	result->epicenter = damage->epicenter;
	result->direction = damage->direction;
	result->scale = damage->scale;
	result->multiplier = damage->multiplier;
	result->material_effect_scale = damage->material_effect_scale;
	/* (a material the game has, else none, damage_data_new's: it indexes
	the materials' modifiers; Halo's own unless Stubbs mode, so a Halo game
	takes what it took before) */
	if (damage->material_type >= 0 && damage->material_type < network_damage_material_types())
		result->material_type = damage->material_type;
	scenario_location_from_point(&result->location, &result->epicenter);
	return TRUE;
}

/* whether the object is scenery or a device that damage can destroy, or,
from network version 34 (network_rules_of_version), one that is a shield
alone (Rat Race's energy shields, the tripmines of Bigass): every machine of
a game takes the same ones */
static boolean static_target(
	long object_index)
{
	struct object_datum *object = (struct object_datum *)object_try_and_get_and_verify_type(object_index,
		STATIC_TARGET_TYPES);

	if (!object)
		return FALSE;
	if (object_get_maximum_body_vitality(object_index, TRUE) > 0.0f)
		return TRUE;
	return network_rules_of_version(NETWORK_RULES_STATIC_SHIELDS_VERSION) &&
		object->object.maximum_shield_vitality > 0.0f;
}

/* (a client) whether it runs the object's shields itself, their stun and
recharge: a static target's, from network version 34, as the host sends no
shield of one (else a broken one stays broken on the client's screen) */
boolean network_damage_client_runs_shields(
	long object_index)
{
	return network_rules_of_version(NETWORK_RULES_STATIC_SHIELDS_VERSION) && static_target(object_index);
}

/* (a client) the nearest static target to the point, within its bounding
sphere and the reach: the copy of one a host's event names by the host's
own index, made during play (a tripmine), which each machine makes at an
index of its own. NONE for none; the first found of two as near. */
static long static_target_nearest(
	real_point3d const *point,
	real reach)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long nearest = NONE;
	real nearest_distance = 0.0f;

	object_iterator_new(&iterator, STATIC_TARGET_TYPES, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real_point3d origin;
		real distance;

		if (!static_target(iterator.index))
			continue;
		object_get_origin(iterator.index, &origin);
		distance = (origin.x - point->x) * (origin.x - point->x) + (origin.y - point->y) * (origin.y - point->y) +
			(origin.z - point->z) * (origin.z - point->z);
		if (network_rules_static_within(distance, object->object.bounding_sphere_radius, reach) &&
			(nearest == NONE || distance < nearest_distance))
		{
			nearest = iterator.index;
			nearest_distance = distance;
		}
	}
	return nearest;
}

/* ---------- object_cause_damage (damage.c) */

/* whether the damage is a weapon's own at the unit that fires it (weapons.c:
no one's, from the weapon, at a point, the unit's centre) */
static boolean distributed_damage_is_recoil(
	struct damage_data const *damage,
	long unit_index)
{
	struct object_datum *unit = unit_index != NONE ?
		(struct object_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit) : NULL;

	return unit && damage->owner_player_index == NONE && damage->owner_object_index == NONE &&
		TEST_FLAG(damage->flags, _damage_from_weapon_bit) && !TEST_FLAG(damage->flags, _damage_area_of_effect_bit) &&
		damage->origin.x == damage->epicenter.x && damage->origin.y == damage->epicenter.y &&
		damage->origin.z == damage->epicenter.z && damage->epicenter.x == unit->object.bounding_sphere_center.x &&
		damage->epicenter.y == unit->object.bounding_sphere_center.y &&
		damage->epicenter.z == unit->object.bounding_sphere_center.z;
}

/* what the damage would show where this machine does not deal it, as
object_cause_damage has it (damage.c): the material it strikes, or the
shield's where the shield takes it, and how much is left of that, at the
first of the object and what it rides that takes it (a projectile responds
to it, projectiles.c; a client has the host's shields and health). */
static void distributed_damage_material(
	struct damage_data *damage,
	long object_index,
	short material_index)
{
	struct damage_effect_definition *definition = damage_effect_definition_get(damage->definition_index);
	long objects[16];
	short count = 0;
	short index;
	boolean parent_takes_body_damage = TRUE;
	real most = ((1.0f - damage->scale) * definition->damage.damage_minimum +
		definition->damage.damage_upper_bound * damage->scale) * damage->multiplier;

	/* (the object, and but for area damage what it rides, the outermost
	first) */
	while (object_index != NONE && count < NUMBEROF(objects))
	{
		objects[count++] = object_index;
		if (TEST_FLAG(damage->flags, _damage_area_of_effect_bit) || TEST_FLAG(damage->flags, _damage_kill_instantly_bit))
			break;
		object_index = object_get(object_index)->object.parent_object_index;
	}
	if (!count)
		return;
	{
		long collision_model_index = object_definition_get(object_get(objects[0])->definition_index)->
			object.collision_model.index;

		if (collision_model_index != NONE)
		{
			parent_takes_body_damage = !TEST_FLAG(collision_model_definition_get(collision_model_index)->resistance.flags,
				_damage_resistance_parent_never_takes_body_damage_for_us_bit);
		}
	}
	for (index = count - 1; index >= 0; index--)
	{
		struct object_datum *object = object_get(objects[index]);
		long collision_model_index = object_definition_get(object->definition_index)->object.collision_model.index;
		struct collision_model *collision_model;
		struct damage_resistance_material *material = NULL;
		boolean shield;
		boolean body;

		if (collision_model_index == NONE)
			continue;
		collision_model = collision_model_definition_get(collision_model_index);
		if (index == 0 && material_index >= 0 && material_index < collision_model->resistance.materials.count)
		{
			material = TAG_BLOCK_GET_ELEMENT(&collision_model->resistance.materials, material_index,
				struct damage_resistance_material);
		}
		else if (collision_model->resistance.indirect_damage_material_index >= 0 &&
			collision_model->resistance.indirect_damage_material_index < collision_model->resistance.materials.count)
		{
			material = TAG_BLOCK_GET_ELEMENT(&collision_model->resistance.materials,
				collision_model->resistance.indirect_damage_material_index, struct damage_resistance_material);
		}
		/* (none: damage.c's default material, all zero) */
		damage->material_type = material ? material->material_type : 0;
		shield = !TEST_FLAG(damage->flags, _damage_bypasses_shields_bit) &&
			!TEST_FLAG(definition->damage.flags, _damage_skips_shields_bit) &&
			object->object.maximum_shield_vitality > 0.0f && object->object.shield_vitality > 0.0f &&
			(!material || material->shield_leak_fraction < 1.0f) &&
			(index == 0 || TEST_FLAG(collision_model->resistance.flags,
				_damage_resistance_takes_shield_damage_for_children_bit));
		body = (index == 0 || (parent_takes_body_damage && TEST_FLAG(collision_model->resistance.flags,
			_damage_resistance_takes_body_damage_for_children_bit))) &&
			!TEST_FLAG(definition->damage.flags, _damage_only_hurts_shields_bit);
		if (most > 0.0f && (shield || (body &&
			(!TEST_FLAG(collision_model->resistance.flags, _damage_resistance_only_hurt_by_explosives_bit) ||
				TEST_FLAG(definition->damage.flags, _damage_detonates_explosives_bit)))))
		{
			if (shield)
			{
				damage->material_type = collision_model->resistance.shield_material_type;
				damage->material_effect_scale = object->object.shield_vitality;
			}
			else
			{
				damage->material_effect_scale = PIN(object->object.body_vitality, 0.0f, 1.0f);
			}
			return;
		}
		/* (the body of what it rides takes it, not the object's) */
		if (body)
			return;
	}
}

#ifdef HALO_COMBAT_FORGE
static void distributed_judge_hit(struct damage_data const *damage, long object_index, short node_index,
	short region_index, short material_index, real_vector3d const *object_normal);
#endif

/* A vehicle's own looping effect may push it every tick (Extinction's
Spectre boosts so): away from a point on it, and turning it. Such pushes
steady the vehicle only where they follow how it stands now: dealt from the
host's copy and replayed a round trip later, they turn it further each way
until it tips over. So a client gives a vehicle its player drives its own
effect's push itself, as the host's own player's gets it, and leaves out the
host's word of the same push, which the host marks
(_damage_event_vehicle_push_bit). A client predicts only once its host has
marked one, so the unmarked pushes of a host without this are never given
twice. What harm the effect does stays the host's. */
static struct damage_data const *vehicle_effect_damage;
static boolean host_marks_vehicle_pushes;
static short next_predicted_push;
static struct predicted_push
{
	long vehicle_index;
	long driver_index;
	long definition_index;
	long time;
} damage_predicted_pushes[MAXIMUM_PREDICTED_PUSHES];

/* whether a looping effect attached to the object, of its own, with that
damage, is a vehicle's push: a vehicle no player owns, with physics that
takes acceleration, and damage that accelerates */
static boolean distributed_vehicle_effect(
	long object_index,
	long owner_object_index,
	long definition_index)
{
	struct object_datum *vehicle;
	struct object_definition *definition;

	if (object_index == NONE || object_index != owner_object_index || definition_index == NONE)
		return FALSE;
	vehicle = (struct object_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_vehicle);
	if (!vehicle || vehicle->object.owner_player_index != NONE)
		return FALSE;
	definition = object_definition_get(vehicle->definition_index);
	return definition->object.physics.index != NONE && definition->object.acceleration_scale > _real_epsilon &&
		damage_effect_definition_get(definition_index)->damage.instantaneous_acceleration > _real_epsilon;
}

/* (effects.c) an effect's damage part dealt, from a looping effect
attached to that object (NONE: from none) */
void network_damage_from_effect(
	struct damage_data *damage,
	long attached_object_index)
{
	struct damage_data const *previous = vehicle_effect_damage;

	vehicle_effect_damage = distributed_vehicle_effect(attached_object_index, damage->owner_object_index,
		damage->definition_index) ? damage : NULL;
	HALO2(h3_effect_damage_depth++;) area_of_effect_cause_damage(damage, NONE); HALO2(h3_effect_damage_depth--;) /* port (a Halo 3 game: an effect's damage, an explosion, is the host's own: h3_hitreg_host_deals, at the file's end) */
	vehicle_effect_damage = previous;
}

/* whether the damage is such a push of the object (not one an explosion
it set off deals) */
static boolean distributed_vehicle_push(
	struct damage_data const *damage,
	long object_index)
{
	return damage == vehicle_effect_damage && damage->owner_object_index == object_index &&
		damage->owner_player_index == NONE && !TEST_FLAG(unit_get(object_index)->unit.flags, _unit_impervious_bit);
}

/* the unit of this machine's player driving the vehicle the damage of its
own is to (NONE: none) */
static long distributed_push_driver(
	struct damage_data const *damage,
	long object_index)
{
	struct unit_datum *vehicle;
	struct unit_datum *driver;

	if (damage->owner_player_index != NONE || damage->owner_object_index != object_index)
		return NONE;
	vehicle = (struct unit_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_vehicle);
	if (!vehicle || vehicle->unit.driver_object_index == NONE)
		return NONE;
	driver = (struct unit_datum *)object_try_and_get_and_verify_type(vehicle->unit.driver_object_index,
		_object_mask_unit);
	if (!driver || driver->unit.player_index == NONE || !distributed_player_is_local(driver->unit.player_index))
		return NONE;
	return vehicle->unit.driver_object_index;
}

/* (a client) the push given here, at once */
static void distributed_push_predict(
	struct damage_data const *damage,
	long object_index)
{
	struct predicted_push *push;
	struct damage_data own;
	long driver_index;

	if (!host_marks_vehicle_pushes || !distributed_vehicle_push(damage, object_index))
		return;
	driver_index = distributed_push_driver(damage, object_index);
	if (driver_index == NONE)
		return;
	push = &damage_predicted_pushes[next_predicted_push];
	next_predicted_push = (short)((next_predicted_push + 1) % MAXIMUM_PREDICTED_PUSHES);
	push->vehicle_index = object_index;
	push->driver_index = driver_index;
	push->definition_index = damage->definition_index;
	push->time = game_time_get();
	own = *damage;
	damage_replay_aftermath(object_index, &own, 0, 0.0f, 0.0f, 1.0f, NONE);
}

/* (a client) whether the host's marked push is one given here already: one
taken for each, the oldest first (other damage of the same tag while the
driver boosts is replayed as any other) */
static boolean distributed_push_was_predicted(
	struct damage_data const *damage,
	long object_index)
{
	long driver_index = distributed_push_driver(damage, object_index);
	long now = game_time_get();
	short index;

	host_marks_vehicle_pushes = TRUE;
	if (driver_index == NONE)
		return FALSE;
	for (index = 0; index < MAXIMUM_PREDICTED_PUSHES; index++)
	{
		struct predicted_push *push =
			&damage_predicted_pushes[(next_predicted_push + index) % MAXIMUM_PREDICTED_PUSHES];

		if (push->vehicle_index == object_index && push->driver_index == driver_index &&
			push->definition_index == damage->definition_index && now - push->time <= PREDICTED_PUSH_TICKS)
		{
			push->vehicle_index = NONE;
			return TRUE;
		}
	}
	return FALSE;
}

/* whether this machine deals the damage: a client none (it reports its own
players' hits instead), the host all but its clients' players' (but for
their reports); authorized: a client carrying out the host's word. Where it
does not, what the damage would show is filled in (the damage is
object_cause_damage's own). */
boolean network_damage_deals(
	struct damage_data const *damage,
	long object_index,
	short node_index,
	short region_index,
	short material_index,
	real_vector3d const *object_normal,
	boolean authorized)
{
	if (game_connection() == _game_connection_network_client)
	{
		struct unit_datum *unit;

		if (authorized)
			return TRUE;
		/* a weapon's own shake of this machine's own player firing it: its
		screen effect at once (the host does not send it,
		network_damage_player_effect), and nothing else of it */
		unit = (struct unit_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_unit);
		if (unit && unit->unit.player_index != NONE && distributed_player_is_local(unit->unit.player_index) &&
			distributed_living_unit(player_try_and_get(unit->unit.player_index)) == object_index &&
			distributed_damage_is_recoil(damage, object_index))
		{
			struct damage_data effect = *damage;

			damage_replay_player_effect(unit->unit.player_index, &effect, 0.0f);
		}
		/* its own vehicle's boost, given here at once */
		distributed_push_predict(damage, object_index);
		/* a hit of this machine's own player's, on the host's object (but
not a static target's own, a tripmine's going off, which from network
version 34 the host deals itself, whoever placed it) */
		if (distributed_player_is_local(damage->owner_player_index) &&
			!(network_rules_of_version(NETWORK_RULES_STATIC_SHIELDS_VERSION) &&
				damage->owner_object_index != NONE && static_target(damage->owner_object_index)) &&
			(network_objects_client_has(object_index) || static_target(object_index)) &&
			damage_report_count < MAXIMUM_HIT_REPORTS_PER_TICK)
		{
			struct distributed_hit_report *report = &damage_reports[damage_report_count++];

			csmemset(report, 0, sizeof(*report));
			report->object_index = object_index;
			distributed_damage_from_data(damage, &report->damage);
			/* (in the world: a rider's own position is its seat's) */
			object_get_origin(object_index, &report->target_position);
			report->node_index = node_index;
			report->region_index = region_index;
			report->material_index = material_index;
			report->host_time = distributed_latest_host_time();
			if (object_normal)
			{
				report->object_normal = *object_normal;
				report->has_normal = TRUE;
			}
		}
		distributed_damage_material((struct damage_data *)damage, object_index, material_index);
		return FALSE;
	}
	/* (a client's player's, whose machine reports it; but one whose machine
	has left deals it here: their grenades and rockets still in flight) */
	if (game_connection() == _game_connection_network_server && !damage_dealing_report &&
		damage->owner_player_index != NONE && !distributed_player_is_local(damage->owner_player_index))
	{
		struct player_datum *owner = player_try_and_get(damage->owner_player_index);

		long owner_machine = distributed_player_machine((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(damage->owner_player_index));

		/* (from network version 34, a static target's own damage, a
		tripmine's going off, dealt here whoever placed it, unless the
		placer's machine still reports it: an older build's) */
		/* (port: nor a virtual machine's player, a dedicated server's Custom
		Edition client's: no report comes from it, the host deals its hits as
		its own players', network_server_manager.c) */
		boolean network_game_server_port_machine_is_virtual(long machine_index);
#ifdef HALO_HALO2
		/* (a Halo 3 film played back: a machine that joined the game it
		recorded reported its hits, which the film deals: halo2/h3_film.c) */
		boolean h3_film_machine_is_client(long machine_index);

		if (owner && !owner->quit_out_of_game && !h3_hitreg_host_deals(damage, object_index) && /* (a Halo 3 game: not what the host's own copy of the player's projectile deals, which no report brings, and which a film's playback deals as the recording host did) */
			(h3_film_machine_is_client(owner->network_player_data.machine_index) ||
				(owner_machine != NONE &&
					!network_game_server_port_machine_is_virtual(owner->network_player_data.machine_index))) &&
#else

		if (owner && !owner->quit_out_of_game && owner_machine != NONE &&
			!network_game_server_port_machine_is_virtual(owner->network_player_data.machine_index) &&
#endif
			!(network_rules_of_version(NETWORK_RULES_STATIC_SHIELDS_VERSION) &&
				damage->owner_object_index != NONE && static_target(damage->owner_object_index) &&
				!network_game_server_machine_reports_static_damage(owner_machine)))
		{
			distributed_damage_material((struct damage_data *)damage, object_index, material_index);
			return FALSE;
		}
	}
#ifdef HALO_COMBAT_FORGE
	/* (the test module's: a bot's hit judged as its report would be) */
	if (game_connection() == _game_connection_network_server && !damage_dealing_report && !authorized)
		distributed_judge_hit(damage, object_index, node_index, region_index, material_index, object_normal);
#endif
	return TRUE;
}

/* (the host) the object killed now, the kill credited to a player who may
be another machine's: a kill the host makes for them (Bomb's goal blast,
game_engine_bomb.c), which no report of theirs brings */
void network_damage_host_kill_for_player(
	long object_index,
	long player_index)
{
	void damage_kill_object_for_player(long object_index, long player_index);

	damage_dealing_report = TRUE;
	damage_kill_object_for_player(object_index, player_index);
	damage_dealing_report = FALSE;
}

/* (the host) a damage dealt now for a player who may be another machine's,
as their own report would deal it: the network test's kill on a level whose
globals have no falling damage */
void network_damage_host_deal_for_player(
	struct damage_data *damage,
	long object_index)
{
	damage_dealing_report = TRUE;
	object_cause_damage(damage, object_index, NONE, NONE, NONE, NULL);
	damage_dealing_report = FALSE;
}

#ifdef HALO_HALO2
/* (the host) a client's reported hit dealt again, as its report dealt it:
a Halo 3 film played back (halo2/h3_film.c) */
void network_damage_host_deal_report(
	struct damage_data *damage,
	long object_index,
	short node_index,
	short region_index,
	short material_index,
	real_vector3d const *normal)
{
	damage_dealing_report = TRUE;
	object_cause_damage(damage, object_index, node_index, region_index, material_index, normal);
	damage_dealing_report = FALSE;
}

/* (the host) an explosion dealt now, whoever's it is: a Halo 3 level's
equipment's (a trip mine, a power drainer: halo2/h3_equipment.c), which the
host sets off and no machine's report brings */
void network_damage_host_area(
	struct damage_data *damage,
	long ignore_object_index)
{
	boolean dealing = damage_dealing_report;

	damage_dealing_report = TRUE;
	area_of_effect_cause_damage(damage, ignore_object_index);
	damage_dealing_report = dealing;
}
#endif

/* whether a client replaying the host's killing blow leaves out its
players' screen effects (which came as their own) */
/* (the host) whether the damage being dealt is a client's report of its own
hit (network_damage_handle_reports), for the dedicated server's combat log */
boolean network_damage_dealing_report(
	void)
{
	return damage_dealing_report;
}

#ifdef HALO_SERVER
/* the dedicated server's combat log (port/common/server/host/server_combat.c): each
client hit report, taken or refused (and why), and its line of sight */
void server_combat_report(long machine_index, short player_index, long damage_definition_index, long target_object_index,
	int accepted, char const *refusal, short sight, float sight_distance);
#endif

boolean network_damage_replaying_kill(
	void)
{
	return damage_replaying_kill;
}

/* (game_engine.c) a client replaying the host's killing blow: its
killer's score after it, as the host's game type had it */
boolean network_damage_killer_score(
	long player_index,
	long *score)
{
	if (!damage_replaying_kill || damage_replaying_killer == NONE || player_index != damage_replaying_killer)
		return FALSE;
	*score = damage_replaying_killer_score;
	return TRUE;
}

/* the host: a player's screen shaken and flashed by damage */
void network_damage_player_effect(
	long player_index,
	struct damage_data const *damage,
	real total_damage)
{
	struct distributed_damage_event *event;

	/* (a weapon's own shake of the player firing it their machine shows
	itself, network_damage_deals) */
	if (game_connection() != _game_connection_network_server ||
		damage_event_count >= MAXIMUM_DAMAGE_EVENTS_PER_TICK - RESERVED_KILL_EVENTS ||
		distributed_player_is_local(player_index) ||
		distributed_damage_is_recoil(damage, distributed_living_unit(player_try_and_get(player_index))))
	{
		return;
	}
	event = &damage_events[damage_event_count++];
	csmemset(event, 0, sizeof(*event));
	event->kind = _damage_event_player_effect;
	event->player_index = distributed_player_to_byte(player_index);
	event->object_index = NONE;
	distributed_damage_from_data(damage, &event->damage);
	event->total_damage = total_damage;
}

/* the host: an object damaged, and what that did (object_damage_aftermath
done, so that a kill's killer is known) */
/* a damage event of this tick for the object, or NULL once the tick's are
spent (the last RESERVED_KILL_EVENTS are kept for killing blows) */
static struct distributed_damage_event *damage_event_new(
	byte kind,
	long object_index,
	struct damage_data const *damage,
	short node_index,
	short region_index,
	short material_index,
	boolean kill)
{
	struct distributed_damage_event *event;

	if (damage_event_count >= MAXIMUM_DAMAGE_EVENTS_PER_TICK - (kill ? 0 : RESERVED_KILL_EVENTS))
		return NULL;
	event = &damage_events[damage_event_count++];
	csmemset(event, 0, sizeof(*event));
	event->kind = kind;
	event->player_index = NO_PLAYER;
	event->object_index = object_index;
	distributed_damage_from_data(damage, &event->damage);
	event->node_index = node_index;
	event->region_index = region_index;
	event->material_index = material_index;
	return event;
}

void network_damage_aftermath(
	long object_index,
	struct damage_data const *damage,
	unsigned long being_damaged_flags,
	real shield_damage,
	real body_damage,
	real body_damage_multiplier,
	short body_part,
	short node_index,
	short region_index,
	short material_index,
	long victim_player_index)
{
	struct distributed_damage_event *event;
	struct unit_datum *unit;
	boolean kill;
	boolean push;

	if (game_connection() != _game_connection_network_server)
		return;
	if (static_target(object_index))
	{
		damage_event_new(_damage_event_static, object_index, damage, node_index, region_index, material_index, FALSE);
		return;
	}
	/* (units only: items and the like the objects' states place) */
	unit = (struct unit_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_unit);
	if (!unit)
		return;
	/* (the last events kept for killing blows: of a player's unit, whose
	player the blow's aftermath has already taken from it, unit_died; or of
	a biped no player's that was alive, an actor's: a body gibbed, or a
	vehicle, whose riders the blow would kill again where it is replayed,
	goes as other damage does) */
	kill = TEST_FLAG(being_damaged_flags, _object_being_damaged_body_depleted_bit) &&
		(victim_player_index != NONE ||
			(TEST_FLAG(_object_mask_biped, unit->object.type) &&
				!TEST_FLAG(being_damaged_flags, _object_being_damaged_body_destroyed_bit)));
	/* (a vehicle's push by its own effect: its driver may go as fast as it
	takes it, network_objects_note_own_push, and its driver's machine gives
	it itself) */
	push = !kill && distributed_vehicle_push(damage, object_index);
	if (push)
		network_objects_note_own_push(object_index);
	event = damage_event_new(_damage_event_aftermath, object_index, damage, node_index, region_index, material_index,
		kill);
	if (!event)
		return;
	SET_FLAG(event->kill_flags, _damage_event_vehicle_push_bit, push);
	event->being_damaged_flags = being_damaged_flags;
	event->shield_damage = shield_damage;
	event->body_damage = body_damage;
	event->body_damage_multiplier = body_damage_multiplier;
	event->body_part = body_part;
	/* a killing blow, a player's with who the host says dealt it */
	if (kill)
	{
		boolean friendly_fire = FALSE;
		boolean killed_by_vehicle = FALSE;
		boolean killed_by_biped = FALSE;

		event->kind = _damage_event_kill;
		/* (no killer when the game noted none: a death it did not score, or
		no player's) */
		if (victim_player_index == NONE ||
			!distributed_get_death((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(victim_player_index),
				&event->player_index, &friendly_fire, &killed_by_vehicle, &killed_by_biped))
		{
			event->player_index = NO_PLAYER;
			friendly_fire = FALSE;
			killed_by_vehicle = FALSE;
			killed_by_biped = FALSE;
		}
		SET_FLAG(event->kill_flags, _damage_event_friendly_fire_bit, friendly_fire);
		SET_FLAG(event->kill_flags, _damage_event_killed_by_vehicle_bit, killed_by_vehicle);
		SET_FLAG(event->kill_flags, _damage_event_killed_by_biped_bit, killed_by_biped);
		SET_FLAG(event->kill_flags, _damage_event_telefragged_bit,
			victim_player_index != NONE && player_get(victim_player_index)->telefrag_timeout >= 90);
		if (event->player_index != NO_PLAYER)
		{
			long killer = distributed_player_from_byte(event->player_index);

			if (killer != NONE)
				event->killer_score = game_engine_network_player_score(killer);
		}
	}
}

/* ---------- the host */

/* the reach, the farther of it and the other (unbounded if either is) */
static void distributed_reach_combine(
	struct damage_reach *reach,
	struct damage_reach const *other)
{
	/* (and what it deals at a point, the most a path bends of either) */
	reach->fall = MAX(reach->fall, other->fall);
	if (other->turn_radius > 0.0f && (reach->turn_radius <= 0.0f || other->turn_radius < reach->turn_radius))
		reach->turn_radius = other->turn_radius;
	reach->passable_materials[0] |= other->passable_materials[0];
	reach->passable_materials[1] |= other->passable_materials[1];
	reach->indirect = reach->indirect || other->indirect;
	/* (two projectiles that fly differently: none known) */
	if (other->flight_mixed)
		reach->flight_mixed = TRUE;
	else if (other->flight.initial_speed > 0.0f)
	{
		if (!(reach->flight.initial_speed > 0.0f) && !reach->flight_mixed)
			reach->flight = other->flight;
		else if (csmemcmp(&reach->flight, &other->flight, sizeof(reach->flight)) != 0)
			reach->flight_mixed = TRUE;
	}
	if (reach->flight_mixed)
		csmemset(&reach->flight, 0, sizeof(reach->flight));
	if (!(reach->distance >= 0.0f) || !(other->distance >= 0.0f))
	{
		reach->distance = -1.0f;
		return;
	}
	reach->distance = MAX(reach->distance, other->distance);
	reach->ticks = MAX(reach->ticks, other->ticks);
	reach->carried_ticks = MAX(reach->carried_ticks, other->carried_ticks);
}

/* how far a projectile flies before it goes off or is gone, and how long
it takes (projectiles.c): its range (its path no longer), and no longer than
it takes at its slowest or its timer, when that starts at once; else as far
as it goes at its fastest for as long as its timer runs (and falls, and is
carried at its firer's speed). Unbounded where it has neither, where its
timer starts once it bounces or rests, and where it sticks to what it hits,
which carries it. */
static void distributed_projectile_flight(
	struct projectile_definition const *projectile,
	struct damage_reach *flight)
{
	real fastest = MAX(projectile->projectile.initial_velocity, projectile->projectile.final_velocity);
	real slowest = MIN(projectile->projectile.initial_velocity, projectile->projectile.final_velocity);
	real timer_ticks = projectile->projectile.detonation_timer_starts == _projectile_detonation_timer_starts_immediately ?
		projectile->projectile.timer_upper_bound * TICKS_PER_SECOND : 0.0f;
	short response_index;

	flight->distance = -1.0f;
	flight->ticks = (real)PLAYER_TRAIL_TICKS;
	flight->carried_ticks = 0.0f;
	csmemset(&flight->flight, 0, sizeof(flight->flight));
	flight->flight_mixed = FALSE;
	/* (its speeds, and its slowing in the air as projectiles.c works it out:
	projectile_calculate_deceleration, its timer to start it the damage
	range's lower bound over its initial speed a tick) */
	if (slowest > 0.0f && fastest < (real)REPORT_WORLD_BOUND)
	{
		real lower = projectile->projectile.air_damage_range_lower_bound;
		real span = projectile->projectile.air_damage_range_upper_bound - lower;
		real initial = projectile->projectile.initial_velocity;
		real final = projectile->projectile.final_velocity;

		flight->flight.initial_speed = initial;
		flight->flight.final_speed = final;
		if (initial > final && span > 0.0f)
			flight->flight.deceleration = (initial * initial - final * final) / (2.0f * span);
		if (lower > 0.0f && initial / lower < (real)PLAYER_TRAIL_TICKS)
			flight->flight.deceleration_delay_ticks = (real)ceil(initial / lower);
		if (!(flight->flight.deceleration >= 0.0f && flight->flight.deceleration < (real)REPORT_WORLD_BOUND))
			flight->flight.deceleration = 0.0f;
		if (!(flight->flight.deceleration_delay_ticks >= 0.0f))
			flight->flight.deceleration_delay_ticks = 0.0f;
		/* (its longest: its range at its slowest, twice over (a lob, a
		path that homes in), or its timer when that starts at once) */
		flight->flight.maximum_ticks = (real)PLAYER_TRAIL_TICKS;
		if (projectile->projectile.maximum_range > 0.0f &&
			2.0f * projectile->projectile.maximum_range / slowest < flight->flight.maximum_ticks)
		{
			flight->flight.maximum_ticks = 2.0f * projectile->projectile.maximum_range / slowest;
		}
		if (timer_ticks > 0.0f && timer_ticks < flight->flight.maximum_ticks)
			flight->flight.maximum_ticks = timer_ticks;
	}
	for (response_index = 0; response_index < projectile->projectile.material_responses.count; response_index++)
	{
		struct projectile_material_response_definition *response = TAG_BLOCK_GET_ELEMENT(
			&projectile->projectile.material_responses, response_index,
			struct projectile_material_response_definition);

		if (response->default_response == _projectile_material_response_attach ||
			response->potential_response == _projectile_material_response_attach)
		{
			return;
		}
	}
	/* (so written that a tag's number not a number is no bound) */
	if (projectile->projectile.maximum_range > 0.0f)
	{
		flight->distance = projectile->projectile.maximum_range;
		/* (twice as long: a lob's arc) */
		if (slowest > 0.0f && 2.0f * projectile->projectile.maximum_range / slowest < flight->ticks)
			flight->ticks = 2.0f * projectile->projectile.maximum_range / slowest;
		if (timer_ticks > 0.0f && timer_ticks < flight->ticks)
			flight->ticks = timer_ticks;
	}
	else if (timer_ticks > 0.0f && fastest >= 0.0f)
	{
		real gravity = global_gravity * MAX(0.0f, MAX(projectile->projectile.air_gravity_scale,
			projectile->projectile.water_gravity_scale));

		flight->distance = fastest * timer_ticks + 0.5f * gravity * timer_ticks * timer_ticks;
		flight->ticks = MIN(timer_ticks, (real)PLAYER_TRAIL_TICKS);
		flight->carried_ticks = timer_ticks;
		if (!(flight->distance >= 0.0f))
			flight->distance = -1.0f;
	}
}

/* how a projectile that deals damage at a point gets there from its firer
(struct damage_reach): its fall, how it homes in, the materials it goes
through; and none of that but that it does not come from its firer's gun
(indirect: fired by an effect, a detonation on what it stuck to) */
static void distributed_projectile_path(
	struct projectile_definition const *projectile,
	boolean indirect,
	struct damage_reach *path)
{
	real fastest = MAX(projectile->projectile.initial_velocity, projectile->projectile.final_velocity);
	real slowest = MIN(projectile->projectile.initial_velocity, projectile->projectile.final_velocity);
	real gravity = global_gravity * MAX(0.0f, projectile->projectile.air_gravity_scale);
	real turn = projectile->projectile.guided_angular_velocity / TICKS_PER_SECOND;
	short response_index;

	if (indirect)
	{
		path->indirect = TRUE;
		return;
	}
	/* (so written that a tag's number not a number bends it all it can) */
	if (!(gravity <= 0.0f))
		path->fall = MAX(path->fall, slowest > 0.001f ? gravity / (slowest * slowest) : 1000.0f);
	if (!(turn <= 0.0f))
	{
		real radius = fastest > 0.0f && turn > 0.0f ? fastest / turn : 0.001f;

		if (!(radius > 0.001f))
			radius = 0.001f;
		if (path->turn_radius <= 0.0f || radius < path->turn_radius)
			path->turn_radius = radius;
	}
	for (response_index = 0; response_index < projectile->projectile.material_responses.count && response_index < 64;
		response_index++)
	{
		struct projectile_material_response_definition *response = TAG_BLOCK_GET_ELEMENT(
			&projectile->projectile.material_responses, response_index,
			struct projectile_material_response_definition);

		if (response->default_response == _projectile_material_response_overpenetrate ||
			response->potential_response == _projectile_material_response_overpenetrate)
		{
			path->passable_materials[response_index / 32] |= 1ul << (response_index % 32);
		}
	}
}

/* how a projectile's impacts and detonations deal the damage (the
_damage_source flags, none for not at all), and how far from its firer
(combined into reach) */
static byte distributed_projectile_deals(long projectile_index, long damage_index, short depth,
	struct damage_reach *reach);

/* ... and an effect's: its own damage as an area's (effects.c), where it
goes off, its projectiles' as theirs, from there */
static byte distributed_effect_deals(
	long effect_index,
	long damage_index,
	short depth,
	struct damage_reach *reach)
{
	struct effect_definition *effect;
	short event_index;
	byte kinds = 0;

	if (depth > MAXIMUM_TAG_DEPTH || !tag_index_is_group(effect_index, EFFECT_DEFINITION_TAG))
		return 0;
	effect = (struct effect_definition *)tag_get(EFFECT_DEFINITION_TAG, effect_index);
	for (event_index = 0; event_index < effect->events.count; event_index++)
	{
		struct effect_event_definition *event = TAG_BLOCK_GET_ELEMENT(
			&effect->events, event_index, struct effect_event_definition);
		short part_index;

		for (part_index = 0; part_index < event->parts.count; part_index++)
		{
			struct effect_part_definition *part = TAG_BLOCK_GET_ELEMENT(
				&event->parts, part_index, struct effect_part_definition);

			if (part->reference.index == NONE)
				continue;
			if (part->reference.index == damage_index)
				SET_FLAG(kinds, _damage_source_area_bit, TRUE);
			else if (part->reference.group_tag == PROJECTILE_DEFINITION_TAG)
				kinds |= distributed_projectile_deals(part->reference.index, damage_index, depth + 1, reach);
			else if (part->reference.group_tag == EFFECT_DEFINITION_TAG)
				kinds |= distributed_effect_deals(part->reference.index, damage_index, depth + 1, reach);
		}
	}
	return kinds;
}

static byte distributed_projectile_deals(
	long projectile_index,
	long damage_index,
	short depth,
	struct damage_reach *reach)
{
	struct projectile_definition *projectile;
	struct damage_reach from_here = {0};
	short response_index;
	byte kinds = 0;

	if (depth > MAXIMUM_TAG_DEPTH || !tag_index_is_group(projectile_index, PROJECTILE_DEFINITION_TAG))
		return 0;
	projectile = projectile_definition_get(projectile_index);
	/* (its impact, and its detonation on what it sticks to, at a point,
	projectiles.c; its effect is the one it detonates with: a grenade's, a
	rocket's explosion) */
	if (projectile->projectile.impact_damage.index == damage_index ||
		projectile->projectile.attached_detonation_damage.index == damage_index)
	{
		SET_FLAG(kinds, _damage_source_impact_bit, TRUE);
		distributed_projectile_path(projectile, depth > 0 ||
			projectile->projectile.impact_damage.index != damage_index, &from_here);
	}
	kinds |= distributed_effect_deals(projectile->projectile.effect.index, damage_index, depth + 1, &from_here);
	kinds |= distributed_effect_deals(projectile->projectile.super_detonation.index, damage_index, depth + 1,
		&from_here);
	kinds |= distributed_effect_deals(projectile->projectile.detonation_started.index, damage_index, depth + 1,
		&from_here);
	for (response_index = 0; response_index < projectile->projectile.material_responses.count; response_index++)
	{
		struct projectile_material_response_definition *response = TAG_BLOCK_GET_ELEMENT(
			&projectile->projectile.material_responses, response_index,
			struct projectile_material_response_definition);

		kinds |= distributed_effect_deals(response->default_effect.index, damage_index, depth + 1, &from_here);
		kinds |= distributed_effect_deals(response->potential_effect.index, damage_index, depth + 1, &from_here);
		kinds |= distributed_effect_deals(response->detonation_effect.index, damage_index, depth + 1, &from_here);
	}
	/* (from its firer: its flight, then what it deals from where it goes
	off) */
	if (kinds)
	{
		struct damage_reach flight;

		distributed_projectile_flight(projectile, &flight);
		/* (how long it takes is its own flight's, not what it sets off) */
		from_here.flight = flight.flight;
		from_here.flight_mixed = FALSE;
		if (!(flight.distance >= 0.0f) || !(from_here.distance >= 0.0f))
		{
			from_here.distance = -1.0f;
		}
		else
		{
			from_here.distance += flight.distance;
			from_here.ticks += flight.ticks;
			from_here.carried_ticks += flight.carried_ticks;
		}
		distributed_reach_combine(reach, &from_here);
	}
	return kinds;
}

/* how many hits a second the weapon deals of the damage, 0 for none; how it
deals it (the _damage_source flags); and how far from its firer its
projectiles do (combined into reach; a weapon's own detonation goes off
where the weapon is, unbounded) */
static real distributed_weapon_deals(
	long weapon_definition_index,
	long damage_index,
	byte *kinds,
	struct damage_reach *reach)
{
	struct weapon_definition *weapon;
	short trigger_index;
	byte effect_kinds;
	real rate = 0.0f;

	*kinds = 0;
	if (!tag_index_is_group(weapon_definition_index, WEAPON_DEFINITION_TAG))
		return 0.0f;
	weapon = weapon_definition_get(weapon_definition_index);
	if (weapon->weapon.melee_attack_damage.index == damage_index)
	{
		rate = MELEE_HITS_PER_SECOND;
		SET_FLAG(*kinds, _damage_source_melee_bit, TRUE);
	}
	{
		struct damage_reach weapon_reach = {0};

		effect_kinds = distributed_effect_deals(weapon->weapon.detonation_effect.index, damage_index, 0, &weapon_reach) |
			distributed_effect_deals(weapon->weapon.overheated_effect.index, damage_index, 0, &weapon_reach);
	}
	if (effect_kinds)
	{
		rate = MAX(rate, EFFECT_HITS_PER_SECOND);
		*kinds |= effect_kinds;
		reach->distance = -1.0f;
	}
	for (trigger_index = 0; trigger_index < weapon->weapon.triggers.count; trigger_index++)
	{
		struct weapon_trigger_definition *trigger = TAG_BLOCK_GET_ELEMENT(
			&weapon->weapon.triggers, trigger_index, struct weapon_trigger_definition);
		byte projectile_kinds = distributed_projectile_deals(trigger->projectile.index, damage_index, 0, reach);

		if (projectile_kinds)
		{
			real rate_of_fire = MAX(trigger->initial_rate_of_fire, trigger->final_rate_of_fire);

			/* (none is no limit, weapon_trigger_can_fire_again: a shot a tick,
			or a press, the plasma pistol's, as fast as a player taps) */
			if (rate_of_fire <= 0.0001f)
			{
				rate_of_fire = TEST_FLAG(trigger->flags, _weapon_trigger_latched_bit) ?
					TICKS_PER_SECOND / 2.0f : (real)TICKS_PER_SECOND;
			}
			rate = MAX(rate, MAX(rate_of_fire, 1.0f) * MAX(trigger->projectiles_per_shot, 1));
			*kinds |= projectile_kinds;
		}
	}
	return rate;
}

/* the source's (a weapon's, a grenade's projectile's) hits a second of the
damage, how it deals it (the _damage_source flags), and how far from its
firer, from its tags */
static real distributed_source_deals_uncached(
	long source_index,
	long damage_index,
	boolean grenade,
	byte *kinds,
	struct damage_reach *reach)
{
	csmemset(reach, 0, sizeof(*reach));
	if (grenade)
	{
		*kinds = distributed_projectile_deals(source_index, damage_index, 0, reach);
		/* (a grenade is thrown, and bounces: what it hits at a point has no
		line from its thrower) */
		if (TEST_FLAG(*kinds, _damage_source_impact_bit))
			reach->indirect = TRUE;
		return *kinds ? (real)GRENADE_HITS_PER_SECOND : 0.0f;
	}
	return distributed_weapon_deals(source_index, damage_index, kinds, reach);
}

/* ... walking its tags once a game */
static real distributed_source_deals(
	long source_index,
	long damage_index,
	boolean grenade,
	byte *kinds,
	struct damage_reach *reach)
{
	unsigned long hash = ((unsigned long)source_index * 2654435761u) ^ ((unsigned long)damage_index * 40503u);
	short probe;

	if (!damage_host)
		return distributed_source_deals_uncached(source_index, damage_index, grenade, kinds, reach);
	for (probe = 0; probe < 16; probe++)
	{
		struct damage_rate_cache_entry *entry =
			&damage_rate_cache[(hash + probe) & (DAMAGE_RATE_CACHE_SIZE - 1)];

		if (entry->source_index == source_index && entry->damage_index == damage_index)
		{
			*kinds = entry->kinds;
			*reach = entry->reach;
			return entry->rate;
		}
		if (entry->source_index == NONE)
		{
			entry->source_index = source_index;
			entry->damage_index = damage_index;
			entry->rate = distributed_source_deals_uncached(source_index, damage_index, grenade, &entry->kinds,
				&entry->reach);
			*kinds = entry->kinds;
			*reach = entry->reach;
			return entry->rate;
		}
	}
	return distributed_source_deals_uncached(source_index, damage_index, grenade, kinds, reach);
}

/* the oldest grenade of the type the host saw the player throw within
RECENT_WEAPON_TICKS that has not gone off yet (network_damage_note_grenade),
NONE for none */
static short distributed_grenade_throw(
	short player_index,
	short grenade_type)
{
	short index;
	short oldest = NONE;

	for (index = 0; index < MAXIMUM_GRENADE_THROWS; index++)
	{
		long time = damage_players[player_index].throw_times[index];

		if (time != NONE && damage_players[player_index].throw_types[index] == grenade_type &&
			game_time_get() - time <= RECENT_WEAPON_TICKS &&
			(oldest == NONE || time < damage_players[player_index].throw_times[oldest]))
		{
			oldest = index;
		}
	}
	return oldest;
}

/* whether an explosion of the type of grenade is among the player's this
tick (distributed_report_paid), of any damage the grenade deals (one
explosion deals more than one, each reported: a frag grenade's explosion
and its shock wave): at the epicenter, or (NULL) anywhere */
static boolean distributed_explosion_this_tick(
	short player_index,
	short grenade_type,
	real_point3d const *epicenter)
{
	struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->grenades,
		grenade_type, struct game_globals_grenade);
	short index;

	if (damage_explosions[player_index].time != game_time_get() || grenade->projectile.index == NONE)
		return FALSE;
	for (index = 0; index < damage_explosions[player_index].count; index++)
	{
		byte kinds;
		struct damage_reach reach;

		if (distributed_source_deals(grenade->projectile.index,
				damage_explosions[player_index].explosions[index].definition_index, TRUE, &kinds, &reach) > 0.0f &&
			(!epicenter || (damage_explosions[player_index].explosions[index].epicenter.x == epicenter->x &&
				damage_explosions[player_index].explosions[index].epicenter.y == epicenter->y &&
				damage_explosions[player_index].explosions[index].epicenter.z == epicenter->z)))
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* how many hits a second the player could deal of the damage: their
weapons, lately, a grenade the host saw them throw that has not gone off
(or one going off this tick, hitting more than one object, dealing more
than one damage), the vehicle they drove lately; 0 when none of them deals
it; how they deal it (the _damage_source flags); how far from them what
they fire deals it; and the type of grenade when nothing but a grenade of
theirs deals it, else NONE */
#if defined(HALO_MCC) && HALO_MCC
#include "mcc_network_damage.inc"
#else
/* (no MCC maps in this build: HALO_MCC) */
#define mcc_network_extra_grenade_damage(player, damage_index, kinds, reach, grenade_type, grenade_rate) ((void)0)
#define mcc_network_note_extra_grenade(unit_index, type) ((void)0)
#endif

static real distributed_player_deals(
	short player_index,
	long damage_index,
	byte *kinds,
	struct damage_reach *reach,
	short *grenade_type)
{
	struct game_globals *globals = scenario_get_game_globals();
	short index;
	real rate = 0.0f;
	real grenade_rate = 0.0f;

	*kinds = 0;
	*grenade_type = NONE;
	csmemset(reach, 0, sizeof(*reach));
	for (index = 0; index < MAXIMUM_RECENT_WEAPONS; index++)
	{
		if (damage_players[player_index].definition_indices[index] != NONE &&
			game_time_get() - damage_players[player_index].times[index] <= RECENT_WEAPON_TICKS)
		{
			byte weapon_kinds;
			struct damage_reach weapon_reach;
			real weapon_rate = distributed_source_deals(damage_players[player_index].definition_indices[index],
				damage_index, FALSE, &weapon_kinds, &weapon_reach);

			if (weapon_rate > 0.0f)
				distributed_reach_combine(reach, &weapon_reach);
			rate = MAX(rate, weapon_rate);
			*kinds |= weapon_kinds;
		}
	} HALO2(rate = h2_damage_dual_rate(player_index, damage_index, rate);)
	/* (a blow with no weapon: the unit's own, units.c) */
	if (damage_players[player_index].unarmed_melee_damage_index == damage_index && damage_index != NONE &&
		game_time_get() - damage_players[player_index].unarmed_time <= RECENT_WEAPON_TICKS)
	{
		rate = MAX(rate, MELEE_HITS_PER_SECOND);
		SET_FLAG(*kinds, _damage_source_melee_bit, TRUE);
	}
	/* (a vehicle's collision is its driver's, physics.c; the damage it deals
	a unit it kills is no one's) */
	if (game_time_get() - damage_players[player_index].driven_time <= RECENT_WEAPON_TICKS &&
		globals->falling_damage.count > 0)
	{
		struct distributed_falling_damage *falling_damage = TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0,
			struct distributed_falling_damage);

		if (falling_damage->vehicle_collision_damage.index == damage_index)
		{
			rate = MAX(rate, VEHICLE_HITS_PER_SECOND);
			SET_FLAG(*kinds, _damage_source_collision_bit, TRUE);
		}
	}
	/* (a grenade's damage only from one thrown: holding grenades deals
	nothing) */
	for (index = 0; index < globals->grenades.count && index < NUMBER_OF_UNIT_GRENADE_TYPES; index++)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, index,
			struct game_globals_grenade);
		boolean thrown = distributed_grenade_throw(player_index, index) != NONE;

		if ((thrown || distributed_explosion_this_tick(player_index, index, NULL)) &&
			grenade->projectile.index != NONE)
		{
			byte this_kinds;
			struct damage_reach this_reach;
			real this_rate = distributed_source_deals(grenade->projectile.index, damage_index, TRUE, &this_kinds,
				&this_reach);

			if (this_rate > 0.0f)
			{
				distributed_reach_combine(reach, &this_reach);
				/* (one with a throw left before one only going off now) */
				if (*grenade_type == NONE || thrown)
					*grenade_type = index;
			}
			grenade_rate = MAX(grenade_rate, this_rate);
			*kinds |= this_kinds;
		}
	}
	mcc_network_extra_grenade_damage(player_index, damage_index, kinds, reach, grenade_type, &grenade_rate);
	if (rate > 0.0f)
		*grenade_type = NONE;
	rate = MAX(rate, grenade_rate);
	return rate * (real)damage_checks.rate_percent / 100.0f;
}

/* the distance between the points, squared */
static real distributed_distance_squared(
	real_point3d const *a,
	real_point3d const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return dx * dx + dy * dy + dz * dz;
}

/* whether the point is finite and within the distance of the other */
static boolean distributed_point_near(
	real_point3d const *point,
	real_point3d const *other,
	real distance)
{
	return distributed_point_valid(point, REPORT_WORLD_BOUND) &&
		distributed_distance_squared(point, other) <= distance * distance;
}

/* where the player's living unit could see and fire from: its camera (a
seat's when it rides), its head, and the gun of the vehicle seat it drives
or guns (the vehicle's weapon); a point not near the unit is left out */
static void distributed_note_sight(
	long unit_index,
	struct damage_sight *sight)
{
	struct unit_datum *unit;
	real_point3d origin;
	real_point3d point;

	sight->count = 0;
	if (unit_index == NONE || !(unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index,
		_object_mask_unit)))
	{
		return;
	}
	sight->aim = unit->unit.aiming_vector;
	object_get_origin(unit_index, &origin);
	unit_get_camera_position(unit_index, &point);
	if (distributed_point_near(&point, &origin, REPORT_VEHICLE_TOLERANCE + REPORT_HISTORY_TOLERANCE))
		sight->points[sight->count++] = point;
	unit_get_head_position(unit_index, &point);
	if (distributed_point_near(&point, &origin, REPORT_HISTORY_TOLERANCE) &&
		(sight->count == 0 || distributed_distance_squared(&point, &sight->points[0]) > 0.01f * 0.01f))
	{
		sight->points[sight->count++] = point;
	}
	if (unit->object.parent_object_index != NONE)
	{
		struct unit_datum *vehicle = (struct unit_datum *)object_try_and_get_and_verify_type(
			unit->object.parent_object_index, _object_mask_unit);

		if (vehicle && (vehicle->unit.driver_object_index == unit_index ||
			vehicle->unit.gunner_object_index == unit_index))
		{
			long weapon_index = NONE;
			short weapon_slot;

			if (vehicle->unit.current_weapon_index >= 0 && vehicle->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT)
				weapon_index = vehicle->unit.weapon_object_indices[vehicle->unit.current_weapon_index];
			for (weapon_slot = 0; weapon_slot < MAXIMUM_WEAPONS_PER_UNIT && weapon_index == NONE; weapon_slot++)
				weapon_index = vehicle->unit.weapon_object_indices[weapon_slot];
			if (weapon_index != NONE && object_try_and_get(weapon_index))
			{
				object_get_origin(weapon_index, &point);
				if (distributed_point_near(&point, &origin,
					object_get(unit->object.parent_object_index)->object.bounding_sphere_radius + REPORT_VEHICLE_TOLERANCE))
				{
					sight->points[sight->count++] = point;
				}
			}
		}
	}
}

/* where each player's unit and vehicle are this tick (and whether they
drive it), noted; and every few ticks where their unit is */
static void distributed_note_targets(
	void)
{
	struct damage_history_tick *tick = &damage_history[game_time_get() & (TARGET_HISTORY_TICKS - 1)];
	short player_index;

	tick->time = game_time_get();
	for (player_index = 0; player_index < DAMAGE_HOST_PLAYERS; player_index++)
	{
		long unit_index = distributed_living_unit(distributed_player(player_index));
		short slot;

		tick->objects[player_index][0].object_index = unit_index;
		tick->objects[player_index][1].object_index = unit_index != NONE ?
			object_get(unit_index)->object.parent_object_index : NONE;
		tick->objects[player_index][0].driving = FALSE;
		tick->objects[player_index][1].driving = FALSE;
		distributed_note_sight(unit_index, &tick->sight[player_index]);
		for (slot = 0; slot < 2; slot++)
		{
			long object_index = tick->objects[player_index][slot].object_index;
			real_vector3d velocity;

			if (object_index == NONE)
				continue;
			object_get_origin(object_index, &tick->objects[player_index][slot].position);
			/* (a rider's own velocity is not kept: what it rides has it) */
			object_get_velocities(object_index, &velocity, NULL);
			tick->objects[player_index][slot].speed = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j +
				velocity.k * velocity.k);
		}
		if (tick->objects[player_index][1].object_index != NONE)
		{
			struct unit_datum *vehicle = (struct unit_datum *)object_try_and_get_and_verify_type(
				tick->objects[player_index][1].object_index, _object_mask_vehicle);

			tick->objects[player_index][1].driving = vehicle && vehicle->unit.driver_object_index == unit_index;
		}
		if (game_time_get() % PLAYER_TRAIL_INTERVAL_TICKS == 0)
		{
			struct damage_trail_point *point =
				&damage_trails[player_index][(game_time_get() / PLAYER_TRAIL_INTERVAL_TICKS) & (PLAYER_TRAIL_POINTS - 1)];

			point->time = unit_index != NONE ? game_time_get() : NONE;
			if (unit_index != NONE)
			{
				point->position = tick->objects[player_index][0].position;
				point->speed = tick->objects[player_index][0].speed;
				point->radius = 0.0f;
				point->sight = tick->sight[player_index];
				if (tick->objects[player_index][1].object_index != NONE)
				{
					point->speed = MAX(point->speed, tick->objects[player_index][1].speed);
					point->radius = object_get(tick->objects[player_index][1].object_index)->object.bounding_sphere_radius;
				}
			}
		}
	}
}

/* whether the host had the history's object within the tolerance of the
position (with how far it moves in a few ticks) */
static boolean distributed_history_near(
	real_point3d const *history_position,
	real speed,
	real_point3d const *position,
	real tolerance)
{
	real reach = tolerance + REPORT_HISTORY_LEAD_TICKS * speed;

	return distributed_distance_squared(position, history_position) <= reach * reach;
}

/* whether the host had the object (a player's unit or vehicle) within
reach of the position at a tick in the last ticks; NONE when it has no such
object now (not a player's: where it is now is what counts). Each tick is
looked through only where the tick after had it (a player's unit, or their
vehicle), unless it is not there. */
static short distributed_target_seen(
	long object_index,
	real_point3d const *position,
	long ticks)
{
	boolean latest = FALSE;
	short column_player_index = NONE;
	short column_slot = 0;
	long back;

	for (back = 0; back <= ticks && back < TARGET_HISTORY_TICKS; back++)
	{
		long time = game_time_get() - back;
		struct damage_history_tick const *tick = &damage_history[time & (TARGET_HISTORY_TICKS - 1)];

		if (tick->time != time)
			break;
		if (column_player_index == NONE ||
			tick->objects[column_player_index][column_slot].object_index != object_index)
		{
			short player_index;

			column_player_index = NONE;
			for (player_index = 0; player_index < DAMAGE_HOST_PLAYERS && column_player_index == NONE;
				player_index++)
			{
				short slot;

				for (slot = 0; slot < 2; slot++)
				{
					if (tick->objects[player_index][slot].object_index == object_index)
					{
						column_player_index = player_index;
						column_slot = slot;
						break;
					}
				}
			}
			if (column_player_index == NONE)
				continue;
		}
		if (back == 0)
			latest = TRUE;
		if (distributed_history_near(&tick->objects[column_player_index][column_slot].position,
			tick->objects[column_player_index][column_slot].speed, position, REPORT_HISTORY_TOLERANCE))
		{
			return TRUE;
		}
	}
	/* (one that was a player's, a body, a vehicle left: where it is now) */
	return latest ? FALSE : NONE;
}

/* whether the host had the player's unit within reach of the position at a
tick in the last ticks */
static boolean distributed_player_was_near(
	short player_index,
	real_point3d const *position,
	long ticks)
{
	long back;

	for (back = 0; back <= ticks && back < TARGET_HISTORY_TICKS; back++)
	{
		long time = game_time_get() - back;
		struct damage_history_tick const *tick = &damage_history[time & (TARGET_HISTORY_TICKS - 1)];

		if (tick->time != time)
			break;
		if (tick->objects[player_index][0].object_index != NONE &&
			distributed_history_near(&tick->objects[player_index][0].position, tick->objects[player_index][0].speed,
				position, REPORT_HISTORY_TOLERANCE))
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* whether the host had the player driving a vehicle at a tick in the last
ticks within reach of the epicenter (its size and REPORT_VEHICLE_TOLERANCE
more), and the target (where the report has it) within the vehicle's reach
of the epicenter: their sizes and the push the vehicle gives it
(physics.c) */
static boolean distributed_player_drove_into(
	short player_index,
	real_point3d const *epicenter,
	real_point3d const *target_position,
	real target_radius,
	long ticks)
{
	long back;

	for (back = 0; back <= ticks && back < TARGET_HISTORY_TICKS; back++)
	{
		long time = game_time_get() - back;
		struct damage_history_tick const *tick = &damage_history[time & (TARGET_HISTORY_TICKS - 1)];
		struct object_datum *vehicle;
		real reach;

		if (tick->time != time)
			break;
		if (tick->objects[player_index][1].object_index == NONE || !tick->objects[player_index][1].driving ||
			!(vehicle = object_try_and_get(tick->objects[player_index][1].object_index)))
		{
			continue;
		}
		reach = target_radius + vehicle->object.bounding_sphere_radius + REPORT_IMPACT_TOLERANCE +
			REPORT_COLLISION_LEAD_TICKS * tick->objects[player_index][1].speed;
		if (distributed_history_near(&tick->objects[player_index][1].position, tick->objects[player_index][1].speed,
				epicenter, REPORT_HISTORY_TOLERANCE + vehicle->object.bounding_sphere_radius + REPORT_VEHICLE_TOLERANCE) &&
			distributed_distance_squared(epicenter, target_position) <= reach * reach)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* whether the host had the player (their living unit, or the vehicle it
rode) within reach of the point since what they fired could have been:
the reach's ticks before the host's tick the report was made at, and a
little more (the whole trail for more); with how far they go in the ticks
between two of the trail's and a few more (the report may come before the
host has the player where they fired from) */
static boolean distributed_player_could_fire(
	long machine_index,
	short player_index,
	real_point3d const *point,
	struct damage_reach const *reach,
	long host_time)
{
	real ticks = reach->ticks;
	long earliest;
	long latest_made = game_time_get() - (long)distributed_machine_round_trip_ticks(machine_index) -
		PLAYER_TRAIL_REPORT_SLACK_TICKS;
	short index;

	if (host_time < latest_made)
		host_time = latest_made;
	if (!(ticks <= (real)PLAYER_TRAIL_TICKS))
		ticks = (real)PLAYER_TRAIL_TICKS;
	earliest = host_time - (long)ticks - TARGET_HISTORY_SLACK_TICKS - PLAYER_TRAIL_INTERVAL_TICKS;
	for (index = 0; index < PLAYER_TRAIL_POINTS; index++)
	{
		struct damage_trail_point const *trail_point = &damage_trails[player_index][index];
		real distance;

		if (trail_point->time == NONE || trail_point->time < earliest || trail_point->time > game_time_get())
			continue;
		distance = reach->distance + REPORT_RANGE_TOLERANCE + trail_point->radius + trail_point->speed *
			(reach->carried_ticks + PLAYER_TRAIL_INTERVAL_TICKS + TARGET_HISTORY_SLACK_TICKS);
		if (distributed_distance_squared(&trail_point->position, point) <= distance * distance)
			return TRUE;
	}
	return FALSE;
}

/* the weapons each player carries, and whether they drive, noted */
static void distributed_note_weapons(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	/* (kept in the host's tables, for the checks of the reports, which a
	host without them doesn't make) */
	if (!damage_host)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		long unit_index = distributed_living_unit(player);
		long units[2];
		short unit_number;

		if (player_index >= DAMAGE_HOST_PLAYERS || unit_index == NONE)
			continue;
		damage_players[player_index].unarmed_melee_damage_index = unit_unarmed_melee_damage(unit_index);
		damage_players[player_index].unarmed_time = game_time_get(); HALO2(h2_damage_note_left_weapon(player_index, unit_index);)
		units[0] = unit_index;
		units[1] = object_get(unit_index)->object.parent_object_index;
		/* (a vehicle's collisions are its driver's, physics.c) */
		{
			struct unit_datum *vehicle = units[1] != NONE ?
				(struct unit_datum *)object_try_and_get_and_verify_type(units[1], _object_mask_vehicle) : NULL;

			if (vehicle && vehicle->unit.driver_object_index == unit_index)
				damage_players[player_index].driven_time = game_time_get();
		}
		for (unit_number = 0; unit_number < 2; unit_number++)
		{
			struct unit_datum *unit = units[unit_number] != NONE ?
				(struct unit_datum *)object_try_and_get_and_verify_type(units[unit_number], _object_mask_unit) : NULL;
			short weapon_slot;

			if (!unit)
				continue;
			/* (a vehicle's weapons its driver's and gunner's, not its
			passengers') */
			if (unit_number == 1 && unit->unit.driver_object_index != unit_index &&
				unit->unit.gunner_object_index != unit_index)
			{
				continue;
			}
			for (weapon_slot = 0; weapon_slot < MAXIMUM_WEAPONS_PER_UNIT; weapon_slot++)
			{
				long weapon_index = unit->unit.weapon_object_indices[weapon_slot];
				long definition_index;
				short index;
				short oldest = 0;

				if (weapon_index == NONE || !object_try_and_get(weapon_index))
					continue;
				definition_index = object_get(weapon_index)->definition_index;
				for (index = 0; index < MAXIMUM_RECENT_WEAPONS; index++)
				{
					if (damage_players[player_index].definition_indices[index] == definition_index)
						break;
					if (damage_players[player_index].times[index] < damage_players[player_index].times[oldest])
						oldest = index;
				}
				if (index == MAXIMUM_RECENT_WEAPONS)
				{
					index = oldest;
					damage_players[player_index].definition_indices[index] = definition_index;
				}
				damage_players[player_index].times[index] = game_time_get();
			}
		}
	}
}

/* whether the node, region and material are the object's (or NONE) */
static boolean distributed_damage_indices_valid(
	long object_index,
	short node_index,
	short region_index,
	short material_index)
{
	struct object_datum *object = object_get(object_index);
	long collision_model_index = object_definition_get(object->definition_index)->object.collision_model.index;
	struct collision_model *collision_model = collision_model_index != NONE ?
		collision_model_definition_get(collision_model_index) : NULL;

	if (node_index != NONE && (node_index < 0 || !object_has_node(object_index, node_index)))
		return FALSE;
	if (region_index != NONE && (region_index < 0 || region_index >= MAXIMUM_REGIONS_PER_OBJECT ||
		!collision_model || region_index >= collision_model->resistance.regions.count))
	{
		return FALSE;
	}
	if (material_index != NONE && (material_index < 0 || !collision_model ||
		material_index >= collision_model->resistance.materials.count))
	{
		return FALSE;
	}
	return TRUE;
}

/* whether the damage's numbers are all finite and in the world */
static boolean distributed_damage_numbers_valid(
	struct distributed_damage const *damage)
{
	return distributed_point_valid(&damage->origin, REPORT_WORLD_BOUND) &&
		distributed_point_valid(&damage->epicenter, REPORT_WORLD_BOUND) &&
		distributed_point_valid((real_point3d const *)&damage->direction, 2.0f) &&
		distributed_real_valid(damage->scale) && distributed_real_valid(damage->multiplier) &&
		distributed_real_valid(damage->material_effect_scale);
}

/* whether the object is the player's: their living unit (unit_index), the
vehicle it rides, or a unit of theirs (a grenade outlives its thrower) */
static boolean distributed_object_is_players(
	short player_index,
	long unit_index,
	long object_index)
{
	if (object_index == NONE)
		return FALSE;
	if (object_index == unit_index ||
		(unit_index != NONE && object_index == object_get(unit_index)->object.parent_object_index))
	{
		return TRUE;
	}
	/* (their unit of a life before, its body: a grenade, a rocket, outlives
	its thrower, player_died) */
	{
		struct player_datum *player = distributed_player(player_index);

		return player && player->dead_unit_index != NONE && object_index == player->dead_unit_index;
	}
}

/* whether the player has hits left for the report, which it takes (at the
weapon's rate). An explosion's hits of a tick are one: a report of the same
explosion as another of that player's that tick (its damage and epicenter)
is free, when the damage has a reach (a cutoff radius), but no object is hit
twice by one. */
static boolean distributed_report_paid(
	short player_index,
	struct distributed_hit_report const *report,
	real rate,
	boolean explosion,
	boolean reach)
{
	real *hit_seconds = &damage_players[player_index].hit_seconds;
	long elapsed = game_time_get() - damage_players[player_index].hit_seconds_time;
	boolean paid = FALSE;
	short index;

	if (damage_explosions[player_index].time != game_time_get())
	{
		damage_explosions[player_index].time = game_time_get();
		damage_explosions[player_index].count = 0;
	}
	if (explosion)
	{
		for (index = 0; index < damage_explosions[player_index].count; index++)
		{
			if (damage_explosions[player_index].explosions[index].definition_index ==
					report->damage.definition_index &&
				damage_explosions[player_index].explosions[index].epicenter.x == report->damage.epicenter.x &&
				damage_explosions[player_index].explosions[index].epicenter.y == report->damage.epicenter.y &&
				damage_explosions[player_index].explosions[index].epicenter.z == report->damage.epicenter.z)
			{
				if (damage_explosions[player_index].explosions[index].object_index == report->object_index)
					return FALSE;
				paid = reach;
			}
		}
		/* (free only when noted: each object once) */
		if (damage_explosions[player_index].count >= MAXIMUM_EXPLOSIONS_PER_TICK)
			paid = FALSE;
	}
	if (!paid)
	{
		*hit_seconds = MIN((real)damage_checks.burst_milliseconds / 1000.0f,
			*hit_seconds + (real)elapsed / TICKS_PER_SECOND);
		damage_players[player_index].hit_seconds_time = game_time_get();
		if (*hit_seconds < 1.0f / rate)
			return FALSE;
		*hit_seconds -= 1.0f / rate;
	}
	if (explosion && damage_explosions[player_index].count < MAXIMUM_EXPLOSIONS_PER_TICK)
	{
		short count = damage_explosions[player_index].count++;

		damage_explosions[player_index].explosions[count].definition_index = report->damage.definition_index;
		damage_explosions[player_index].explosions[count].epicenter = report->damage.epicenter;
		damage_explosions[player_index].explosions[count].object_index = report->object_index;
	}
	return TRUE;
}

/* ---------- the line of sight (network.hit_line_of_sight) */

/* what the line of sight's collision test tests (line_of_sight.h) */
struct distributed_sight_context
{
	unsigned long flags;
	long ignore_object_index;
	/* (NULL: nothing passable) */
	unsigned long const *passable_materials;
};

/* the collision tests: a shot's against what a projectile hits that every
machine has the same (the map's structure and scenery; never a unit or a
vehicle, which each machine has where it last heard; nor a machine, a door
or a lift, nor glass that breaks, which may differ), its surfaces that
cannot be seen or that are two-sided (fences, grates) gone through; an
explosion's as damage.c tests its spread (area_of_effect_cause_damage_to_
object), glass that breaks aside: the structure alone. damage.c's flags
name vehicles, scenery and machines but not _collision_test_objects_bit,
so the game's explosions pass every object; a host that looked for
scenery here found rocks and the like in the way of explosions the game
had dealt (game issue #2727) */
#define SHOT_SIGHT_COLLISION_FLAGS (FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_ignore_two_sided_surfaces_bit) | FLAG(_collision_test_ignore_invisible_surfaces_bit) | \
	FLAG(_collision_test_ignore_breakable_surfaces_bit) | FLAG(_collision_test_structure_bit) | \
	FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit))
#define EXPLOSION_SIGHT_COLLISION_FLAGS (FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_ignore_breakable_surfaces_bit) | FLAG(_collision_test_structure_bit))

static void distributed_sight_test(
	void *context,
	struct line_of_sight_point const *from,
	struct line_of_sight_point const *to,
	struct line_of_sight_hit *hit)
{
	struct distributed_sight_context const *sight = (struct distributed_sight_context const *)context;
	struct collision_result collision;
	real_point3d start;
	real_point3d end;

	start.x = from->x, start.y = from->y, start.z = from->z;
	end.x = to->x, end.y = to->y, end.z = to->z;
	hit->hit = collision_test_line(sight->flags, &start, &end, sight->ignore_object_index, &collision) ? 1 : 0;
	hit->t = collision.t;
	hit->passable = 0;
	if (hit->hit && sight->passable_materials && collision.material_type >= 0 && collision.material_type < 64)
	{
		hit->passable = (int)((sight->passable_materials[collision.material_type / 32] >>
			(collision.material_type % 32)) & 1);
	}
}

/* how far apart two of the line's points are (for the log) */
static real distributed_sight_distance(
	struct line_of_sight_point const *a,
	struct line_of_sight_point const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return (real)sqrt(dx * dx + dy * dy + dz * dz);
}

/* where the player could see and fire from at the tick: the history's, or
the trail's nearest point at or before it; now, before this tick's history
is noted (a report handled before network_damage_host_tick), where the host
has the player (live, filled in); NULL for none */
static struct damage_sight const *distributed_sight_at(
	short player_index,
	long time,
	struct damage_sight *live)
{
	struct damage_history_tick const *tick = &damage_history[time & (TARGET_HISTORY_TICKS - 1)];
	struct damage_trail_point const *point;
	long trail_time;

	if (time > game_time_get())
		return NULL;
	if (tick->time == time)
		return tick->sight[player_index].count > 0 ? &tick->sight[player_index] : NULL;
	if (time == game_time_get())
	{
		distributed_note_sight(distributed_living_unit(distributed_player(player_index)), live);
		return live->count > 0 ? live : NULL;
	}
	trail_time = time - time % PLAYER_TRAIL_INTERVAL_TICKS;
	point = &damage_trails[player_index][(trail_time / PLAYER_TRAIL_INTERVAL_TICKS) & (PLAYER_TRAIL_POINTS - 1)];
	if (point->time != trail_time || point->time == NONE)
		return NULL;
	return point->sight.count > 0 ? &point->sight : NULL;
}

/* the shooter's points at the tick, added to the starts (a point no
closer than a hundredth of one already there is left out) */
static short distributed_add_shot_starts(
	short player_index,
	long time,
	struct line_of_sight_point starts[MAXIMUM_SHOT_STARTS],
	short count)
{
	struct damage_sight live;
	struct damage_sight const *sight = distributed_sight_at(player_index, time, &live);
	short index;

	if (!sight)
		return count;
	for (index = 0; index < sight->count && count < MAXIMUM_SHOT_STARTS; index++)
	{
		struct line_of_sight_point point;
		short other;

		point.x = sight->points[index].x;
		point.y = sight->points[index].y;
		point.z = sight->points[index].z;
		for (other = 0; other < count; other++)
		{
			real dx = point.x - starts[other].x;
			real dy = point.y - starts[other].y;
			real dz = point.z - starts[other].z;

			if (dx * dx + dy * dy + dz * dz < 0.01f * 0.01f)
				break;
		}
		if (other == count)
			starts[count++] = point;
	}
	return count;
}

/* how fast the player (or what they ride) went at the tick, world units a
tick: the history's, or the trail's nearest point at or before it; 0 for
none kept */
static real distributed_shooter_speed_at(
	short player_index,
	long time)
{
	struct damage_history_tick const *tick = &damage_history[time & (TARGET_HISTORY_TICKS - 1)];
	struct damage_trail_point const *point;
	long trail_time;

	if (tick->time == time)
		return MAX(tick->objects[player_index][0].speed, tick->objects[player_index][1].speed);
	trail_time = time - time % PLAYER_TRAIL_INTERVAL_TICKS;
	point = &damage_trails[player_index][(trail_time / PLAYER_TRAIL_INTERVAL_TICKS) & (PLAYER_TRAIL_POINTS - 1)];
	return point->time == trail_time && point->time != NONE ? point->speed : 0.0f;
}

/* the points a shot is tried from: where the host had the player could see
and fire from, rewound to where the client fired (the report's stamp and
that machine's round trip: line_of_sight_rewind_window), the tick it is
rewound to first, then the ticks of its jitter outward from it, spread
evenly when there are more ticks than samples; then before them for the
projectile's flight to the impact: where its tags say how fast it flies,
the ticks a shot from where the player was then lands within those of the
round trip (line_of_sight_flight_lands); else its longest
flight in the share of its range the target is from there (all of it when
its range has no bound), and a few ticks more */
static short distributed_shot_starts(
	short player_index,
	long host_time,
	struct damage_reach const *fired_reach,
	real_point3d const *target_center,
	real_point3d const *impact,
	struct line_of_sight_point starts[MAXIMUM_SHOT_STARTS],
	struct line_of_sight_rewind *window)
{
	long now = game_time_get();
	long oldest = now - (PLAYER_TRAIL_TICKS - PLAYER_TRAIL_INTERVAL_TICKS);
	long machine_index = distributed_player_machine(player_index);
	real round_trip;
	real jitter;
	real flight_ticks = 0.0f;
	short count = 0;
	long reach;
	long step;
	long offset;

	window->first = window->core_first = window->center = 0;
	window->last = -1;
	distributed_machine_round_trip(machine_index, &round_trip, &jitter);
	line_of_sight_rewind_window(host_time, now, round_trip, jitter, 0.0f, oldest, window);
	if (window->last < window->first)
		return 0;
	/* (the rewound tick, then outward: center, -1, +1, -2, +2 ...) */
	reach = MAX(window->center - window->core_first, window->last - window->center);
	step = (2 * reach + 1 + SHOT_SAMPLES_REWOUND - 1) / SHOT_SAMPLES_REWOUND;
	if (step < 1)
		step = 1;
	for (offset = 0; offset <= reach; offset += step)
	{
		if (window->center - offset >= window->core_first)
			count = distributed_add_shot_starts(player_index, window->center - offset, starts, count);
		if (offset > 0 && window->center + offset <= window->last)
			count = distributed_add_shot_starts(player_index, window->center + offset, starts, count);
	}
	/* (none: the host had the shooter dead or gone by then, a trade the
	client fired before it heard of its death: from the last ticks before
	them the host had them alive, within the history) */
	if (count == 0)
	{
		long time;
		long earliest = MAX(oldest, window->core_first - TARGET_HISTORY_TICKS);

		for (time = window->core_first - 1; time >= earliest && count == 0; time--)
			count = distributed_add_shot_starts(player_index, time, starts, count);
		if (count > 0)
		{
			long alive = time + 1;

			for (time = alive - 1; time >= alive - 2 * LINE_OF_SIGHT_REWIND_SLACK_TICKS && time >= earliest; time--)
				count = distributed_add_shot_starts(player_index, time, starts, count);
			window->center = alive;
			window->core_first = MAX(earliest, alive - 2 * LINE_OF_SIGHT_REWIND_SLACK_TICKS);
			window->last = alive;
		}
	}
	/* (the flight before them) */
	window->first = window->core_first;
	if (count == 0)
		return count;
	if (fired_reach->flight.initial_speed > 0.0f)
	{
		/* (one whose tags say how fast it flies: the ticks before them that
		a shot from where the shooter was then lands within them, the most
		recent first, spread evenly over them; none of the ticks it would
		have landed after the report, nor long before. One that homes in
		takes its straight line's fewest ticks and up to its longest
		flight: its path may go around) */
		long lands[PLAYER_TRAIL_TICKS];
		short land_count = 0;
		long limit = (long)MIN(fired_reach->flight.maximum_ticks, (real)PLAYER_TRAIL_TICKS) +
			LINE_OF_SIGHT_FLIGHT_SLACK_TICKS;
		long time;
		short samples = SHOT_SAMPLES_IN_FLIGHT;
		short sample;

		for (time = window->core_first - 1; time >= oldest && window->core_first - time <= limit &&
			land_count < PLAYER_TRAIL_TICKS; time--)
		{
			struct damage_sight live;
			struct damage_sight const *sight = distributed_sight_at(player_index, time, &live);
			real fewest;
			real most;

			if (!sight)
				continue;
			line_of_sight_flight_ticks(&fired_reach->flight,
				(real)sqrt(distributed_distance_squared(&sight->points[0], impact)),
				distributed_shooter_speed_at(player_index, time), fired_reach->flight.maximum_ticks, &fewest, &most);
			if (fired_reach->turn_radius > 0.0f)
				most = fired_reach->flight.maximum_ticks;
			if (line_of_sight_flight_lands(time, fewest, most, window))
				lands[land_count++] = time;
		}
		if (land_count == 0)
			return count;
		window->first = lands[land_count - 1];
		if (land_count < samples)
			samples = land_count;
		for (sample = 0; sample < samples; sample++)
		{
			long index = samples > 1 ? (long)(land_count - 1) * sample / (samples - 1) : 0;

			count = distributed_add_shot_starts(player_index, lands[index], starts, count);
		}
		return count;
	}
	if (!(fired_reach->ticks > 0.0f))
		return count;
	/* (else for its longest flight in the share of its range the target is
	from there (all of it when its range has no bound), half that for a
	straight one (its range's ticks are a lob's), and for one that does not
	home in a second at most; and a few ticks more) */
	flight_ticks = fired_reach->ticks < (real)PLAYER_TRAIL_TICKS ? fired_reach->ticks : (real)PLAYER_TRAIL_TICKS;
	if (fired_reach->distance > 0.0f)
	{
		real dx = target_center->x - starts[0].x;
		real dy = target_center->y - starts[0].y;
		real dz = target_center->z - starts[0].z;
		real distance = (real)sqrt(dx * dx + dy * dy + dz * dz);

		flight_ticks = flight_ticks * MIN(distance / fired_reach->distance, 1.0f);
		if (!(fired_reach->fall > 0.0f) && !(fired_reach->turn_radius > 0.0f))
			flight_ticks *= 0.5f;
		if (!(fired_reach->turn_radius > 0.0f))
			flight_ticks = MIN(flight_ticks, (real)SHOT_STRAIGHT_FLIGHT_MAXIMUM_TICKS);
		flight_ticks += (real)SHOT_FLIGHT_SLACK_TICKS;
	}
	window->first = MAX(oldest, window->core_first - (long)ceil(flight_ticks));
	if (window->first < window->core_first)
	{
		long first = window->first;
		long last = window->core_first - 1;
		short samples = SHOT_SAMPLES_IN_FLIGHT;
		short sample;

		if (last - first + 1 < samples)
			samples = (short)(last - first + 1);
		for (sample = 0; sample < samples; sample++)
		{
			long time = samples > 1 ? last - (last - first) * sample / (samples - 1) : last;

			count = distributed_add_shot_starts(player_index, time, starts, count);
		}
	}
	return count;
}

/* whether the report's hit had a line of sight to its target where the
shooter saw it (the target's bounding sphere there): a shot's from where the
host had the shooter (their camera, head, or the gun of their seat) to the
target, along any path its projectile can bend in, through what it goes
through; an explosion's from its epicenter (whoever threw it, wherever
from: a grenade around a corner hits what it sees). What does not come from
the shooter's gun (a grenade's hit, what an explosion fires, a detonation
on what it stuck to) has no line to look for, nor a hit on the map's
scenery or devices. 1 for clear (or nothing to look for), 0 for
blocked, -1 for undecided (line_of_sight_shot's); and the distance the line
was looked for over: from where the host had the shooter at the tick it is
rewound to (or the explosion's epicenter) to the target, -1 for none; and
for a shot, the ticks the shooter was looked for at (window; last < first
for none) */
static int distributed_report_in_sight(
	short player_index,
	struct distributed_hit_report const *report,
	struct object_datum const *target,
	struct damage_effect_definition const *definition,
	struct damage_reach const *fired_reach,
	boolean explosion,
	real *distance,
	struct line_of_sight_rewind *window)
{
	struct distributed_sight_context context;
	struct line_of_sight_query query;
	struct line_of_sight_target sight_target;
	real_point3d origin;
	int clear;

	*distance = -1.0f;
	window->first = window->core_first = window->center = 0;
	window->last = -1;
	/* (nor the map's scenery and devices: a light set in a wall has its
	center in it) */
	if ((!explosion && fired_reach->indirect) || TEST_FLAG(STATIC_TARGET_TYPES, target->object.type))
		return 1;
	if (global_current_collision_user_depth >= MAXIMUM_COLLISION_USER_STACK_DEPTH)
		return 1;
	/* (the target's sphere where the shooter saw it: its center as far
	from its origin as the host has it now) */
	object_get_origin(report->object_index, &origin);
	sight_target.center.x = report->target_position.x + target->object.bounding_sphere_center.x - origin.x;
	sight_target.center.y = report->target_position.y + target->object.bounding_sphere_center.y - origin.y;
	sight_target.center.z = report->target_position.z + target->object.bounding_sphere_center.z - origin.z;
	sight_target.radius = target->object.bounding_sphere_radius;
	sight_target.impact.x = report->damage.origin.x;
	sight_target.impact.y = report->damage.origin.y;
	sight_target.impact.z = report->damage.origin.z;
	sight_target.has_impact = !explosion;
	context.ignore_object_index = object_get_ultimate_parent(report->object_index);
	query.test = distributed_sight_test;
	query.context = &context;
	query.budget = LINE_OF_SIGHT_BUDGET;
	global_current_collision_users[global_current_collision_user_depth++] =
		explosion ? _collision_user_area_damage : _collision_user_projectiles;
	if (explosion)
	{
		struct line_of_sight_point epicenter;

		context.flags = EXPLOSION_SIGHT_COLLISION_FLAGS;
		context.passable_materials = NULL;
		epicenter.x = report->damage.epicenter.x;
		epicenter.y = report->damage.epicenter.y;
		epicenter.z = report->damage.epicenter.z;
		clear = line_of_sight_explosion(&query, &epicenter, definition->damage.area_of_effect_core_radius,
			&sight_target);
		*distance = distributed_sight_distance(&epicenter, &sight_target.center);
	}
	else
	{
		struct line_of_sight_point starts[MAXIMUM_SHOT_STARTS];
		struct line_of_sight_bend bend;
		real_point3d center;
		short start_count;

		center.x = sight_target.center.x, center.y = sight_target.center.y, center.z = sight_target.center.z;
		start_count = distributed_shot_starts(player_index, report->host_time, fired_reach, &center,
			&report->damage.origin, starts, window);

		context.flags = SHOT_SIGHT_COLLISION_FLAGS;
		context.passable_materials = fired_reach->passable_materials;
		bend.turn_radius = fired_reach->turn_radius;
		bend.gravity = fired_reach->fall;
		bend.slowest_speed = 1.0f;
		clear = line_of_sight_shot(&query, starts, start_count, &sight_target,
			bend.turn_radius > 0.0f || bend.gravity > 0.0f ? &bend : NULL);
		if (start_count > 0)
			*distance = distributed_sight_distance(&starts[0], &sight_target.center);
	}
	--global_current_collision_user_depth;
	return clear;
}

/* the player slot a target is, for the log (-1: no player's) */
static long distributed_target_player_slot(
	struct object_datum const *target)
{
	struct unit_datum const *unit;

	if (!TEST_FLAG(_object_mask_unit, target->object.type))
		return -1;
	unit = (struct unit_datum const *)target;
	return unit->unit.player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) : -1;
}

/* ---------- the host's stricter checks (network_damage_checks.h) */

void network_damage_checks_default(
	struct network_damage_checks *checks)
{
	csmemset(checks, 0, sizeof(*checks));
	checks->rate_percent = NETWORK_DAMAGE_RATE_PERCENT_DEFAULT;
	checks->burst_milliseconds = NETWORK_DAMAGE_BURST_MILLISECONDS_DEFAULT;
}

void network_damage_set_checks(
	struct network_damage_checks const *checks)
{
	damage_checks.region = checks->region != 0;
	damage_checks.shots = checks->shots != 0;
	damage_checks.rate_percent = PIN(checks->rate_percent, NETWORK_DAMAGE_RATE_PERCENT_MINIMUM,
		NETWORK_DAMAGE_RATE_PERCENT_MAXIMUM);
	damage_checks.burst_milliseconds = PIN(checks->burst_milliseconds, NETWORK_DAMAGE_BURST_MILLISECONDS_MINIMUM,
		NETWORK_DAMAGE_BURST_MILLISECONDS_DEFAULT);
	damage_checks.aim_degrees = PIN(checks->aim_degrees, 0, NETWORK_DAMAGE_AIM_DEGREES_MAXIMUM);
	damage_checks.explosions = checks->explosions != 0;
	damage_checks.melee = checks->melee != 0;
}

struct network_damage_checks const *network_damage_get_checks(
	void)
{
	return &damage_checks;
}

/* the player (absolute index, NONE for none) whose the object is: a
unit's, else a vehicle's gunner's, else its driver's */
static short distributed_player_of_object(
	long object_index)
{
	struct unit_datum *unit = object_index != NONE ?
		(struct unit_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_unit) : NULL;
	long player_index = NONE;

	if (!unit)
		return NONE;
	player_index = unit->unit.player_index;
	if (player_index == NONE && unit->unit.gunner_object_index != NONE)
	{
		struct unit_datum *gunner = (struct unit_datum *)object_try_and_get_and_verify_type(
			unit->unit.gunner_object_index, _object_mask_unit);

		player_index = gunner ? gunner->unit.player_index : NONE;
	}
	if (player_index == NONE && unit->unit.driver_object_index != NONE)
	{
		struct unit_datum *driver = (struct unit_datum *)object_try_and_get_and_verify_type(
			unit->unit.driver_object_index, _object_mask_unit);

		player_index = driver ? driver->unit.player_index : NONE;
	}
	if (player_index == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) >= DAMAGE_HOST_PLAYERS)
		return NONE;
	return (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
}

/* (game_events.c) a trigger of the owner's made count projectiles: the
host notes the shot for its player, in a free place, else the oldest's */
void network_damage_note_shots(
	long owner_object_index,
	short count)
{
	struct damage_player *player;
	short player_index;

	if (game_connection() != _game_connection_network_server || !damage_host || count <= 0)
		return;
	player_index = distributed_player_of_object(owner_object_index);
	if (player_index == NONE)
		return;
	player = &damage_players[player_index];
	player->shot_times[player->shot_next] = game_time_get();
	player->shot_hits[player->shot_next] = (short)MIN(count * SHOT_HITS_PER_PROJECTILE, 30000);
	player->shot_next = (short)((player->shot_next + 1) % MAXIMUM_SEEN_SHOTS);
}

/* the earliest host tick what the player hit with could have been fired
at: the report's stamp, or that machine's round trip and a little more
before now if earlier (a report sent again), less the flight's ticks and a
few more (at most the trail's) */
static long distributed_fired_earliest(
	long machine_index,
	long host_time,
	struct damage_reach const *reach)
{
	real ticks = reach->ticks;
	long latest_made = game_time_get() - (long)distributed_machine_round_trip_ticks(machine_index) -
		PLAYER_TRAIL_REPORT_SLACK_TICKS;

	if (host_time > latest_made)
		host_time = latest_made;
	if (!(ticks >= 0.0f && ticks <= (real)PLAYER_TRAIL_TICKS))
		ticks = (real)PLAYER_TRAIL_TICKS;
	return MAX(host_time - (long)ticks - TARGET_HISTORY_SLACK_TICKS - SHOT_FLIGHT_SLACK_TICKS,
		game_time_get() - PLAYER_TRAIL_TICKS);
}

/* the object already hit by the impact a hit's report shares with the
player's last this tick (one projectile hits an object once: the same
report sent twice is refused) */
static boolean distributed_impact_object_hit(
	short player_index,
	long object_index)
{
	struct damage_player const *impact = &damage_players[player_index];
	short index;

	for (index = 0; index < impact->impact_object_count; index++)
	{
		if (impact->impact_objects[index] == object_index)
			return TRUE;
	}
	return FALSE;
}

/* (hit_shot_check) the oldest shot the host saw the player fire since the
earliest tick with a hit left to pay for, NONE for none */
static short distributed_shot_seen(
	short player_index,
	long earliest)
{
	struct damage_player const *player = &damage_players[player_index];
	short index;
	short oldest = NONE;

	for (index = 0; index < MAXIMUM_SEEN_SHOTS; index++)
	{
		if (player->shot_times[index] != NONE && player->shot_times[index] >= earliest &&
			player->shot_hits[index] > 0 &&
			(oldest == NONE || player->shot_times[index] < player->shot_times[oldest]))
		{
			oldest = index;
		}
	}
	return oldest;
}

/* (hit_aim_cone) whether the impact was within the cone of where the host
had the shooter aiming, from a point they could fire from, at a tick since
it could have been fired (the line of their aim, the cone's width at the
impact's distance, REPORT_AIM_TOLERANCE at the least, and how far what
they fire falls over it) */
static boolean distributed_shot_aimed(
	long machine_index,
	short player_index,
	struct distributed_hit_report const *report,
	struct damage_reach const *reach)
{
	real spread = (real)tan((real)damage_checks.aim_degrees * 3.14159265f / 180.0f);
	long earliest = distributed_fired_earliest(machine_index, report->host_time, reach);
	long time;

	for (time = game_time_get(); time >= earliest; time--)
	{
		struct damage_sight live;
		struct damage_sight const *sight = distributed_sight_at(player_index, time, &live);
		short index;

		if (!sight)
			continue;
		for (index = 0; index < sight->count; index++)
		{
			real dx = report->damage.origin.x - sight->points[index].x;
			real dy = report->damage.origin.y - sight->points[index].y;
			real dz = report->damage.origin.z - sight->points[index].z;
			real along = dx * sight->aim.i + dy * sight->aim.j + dz * sight->aim.k;
			real off_squared = dx * dx + dy * dy + dz * dz - along * along;
			real allowed;

			if (along < -REPORT_AIM_TOLERANCE)
				continue;
			allowed = MAX(REPORT_AIM_TOLERANCE, MAX(along, 0.0f) * spread) + reach->fall * along * along;
			if (off_squared <= allowed * allowed)
				return TRUE;
		}
	}
	return FALSE;
}

/* (hit_explosion_check) each player's projectiles this tick, noted: where
each is, in its track (a new one in a free place, else the one the host
last had longest ago) */
static void distributed_note_projectiles(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long now = game_time_get();

	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		short player_index = distributed_player_of_object(object->object.owner_object_index);
		struct damage_projectile_track *track = NULL;
		real_point3d position;
		short index;

		if (player_index == NONE && object->object.owner_player_index != NONE &&
			DATUM_INDEX_TO_ABSOLUTE_INDEX(object->object.owner_player_index) < DAMAGE_HOST_PLAYERS)
		{
			player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(object->object.owner_player_index);
		}
		if (player_index == NONE)
			continue;
		for (index = 0; index < MAXIMUM_TRACKED_PROJECTILES; index++)
		{
			if (damage_projectiles[player_index][index].object_index == iterator.index)
			{
				track = &damage_projectiles[player_index][index];
				break;
			}
		}
		object_get_origin(iterator.index, &position);
		if (!track)
		{
			track = &damage_projectiles[player_index][0];
			for (index = 0; index < MAXIMUM_TRACKED_PROJECTILES; index++)
			{
				struct damage_projectile_track *other = &damage_projectiles[player_index][index];

				if (other->object_index == NONE)
				{
					track = other;
					break;
				}
				if (other->last_time < track->last_time)
					track = other;
			}
			track->object_index = iterator.index;
			track->first_time = now;
			track->count = 0;
			track->next = 0;
			track->speed = 0.0f;
			track->first = position;
		}
		else if (track->count > 0)
		{
			real_point3d const *last = &track->points[(track->next + PROJECTILE_TRACK_POINTS - 1) %
				PROJECTILE_TRACK_POINTS];

			track->speed = (real)sqrt(distributed_distance_squared(last, &position));
		}
		track->last_time = now;
		track->points[track->next] = position;
		track->next = (short)((track->next + 1) % PROJECTILE_TRACK_POINTS);
		if (track->count < PROJECTILE_TRACK_POINTS)
			track->count++;
	}
}

/* the distance from the point to the segment from a to b, carried on past b
by extension (world units), squared */
static real distributed_segment_distance_squared(
	real_point3d const *point,
	real_point3d const *a,
	real_point3d const *b,
	real extension)
{
	real_vector3d segment = { b->x - a->x, b->y - a->y, b->z - a->z };
	real length_squared = segment.i * segment.i + segment.j * segment.j + segment.k * segment.k;
	real t = 0.0f;
	real_point3d nearest;

	if (length_squared > 0.0001f)
	{
		real length = (real)sqrt(length_squared);

		t = ((point->x - a->x) * segment.i + (point->y - a->y) * segment.j + (point->z - a->z) * segment.k) /
			length_squared;
		t = PIN(t, 0.0f, 1.0f + extension / length);
	}
	nearest.x = a->x + segment.i * t;
	nearest.y = a->y + segment.j * t;
	nearest.z = a->z + segment.k * t;
	return distributed_distance_squared(point, &nearest);
}

/* (hit_explosion_check) whether the epicenter was on the path of a
projectile the host had of the player's since it could have gone off: its
first point, the points kept, and where it is now (if still about), the
last stretch carried on as far as it goes in a few ticks and the
machine's round trip; or, for one that went off within a couple of ticks
of its flight from where the host had the player could fire from (fired
and gone off within one of the host's ticks, never seen), near there */
static boolean distributed_explosion_tracked(
	long machine_index,
	short player_index,
	struct distributed_hit_report const *report,
	struct damage_reach const *reach)
{
	long round_trip = (long)distributed_machine_round_trip_ticks(machine_index);
	long earliest = MIN(report->host_time, game_time_get() - round_trip - PLAYER_TRAIL_REPORT_SLACK_TICKS) -
		TARGET_HISTORY_SLACK_TICKS;
	real tolerance_squared = REPORT_PROJECTILE_PATH_TOLERANCE * REPORT_PROJECTILE_PATH_TOLERANCE;
	short index;

	for (index = 0; index < MAXIMUM_TRACKED_PROJECTILES; index++)
	{
		struct damage_projectile_track const *track = &damage_projectiles[player_index][index];
		real_point3d previous;
		real_point3d now_position;
		real extension;
		short point;
		boolean live;

		if (track->object_index == NONE || track->count == 0 || track->last_time < earliest)
			continue;
		extension = MIN(track->speed * (real)(3 + round_trip), REPORT_PROJECTILE_PATH_EXTENSION);
		live = object_try_and_get_and_verify_type(track->object_index, _object_mask_projectile) != NULL;
		if (live)
			object_get_origin(track->object_index, &now_position);
		previous = track->first;
		for (point = 0; point < track->count; point++)
		{
			real_point3d const *next = &track->points[(track->next - track->count + point +
				PROJECTILE_TRACK_POINTS) % PROJECTILE_TRACK_POINTS];
			boolean last = point == track->count - 1 && !live;

			if (distributed_segment_distance_squared(&report->damage.epicenter, &previous, next,
					last ? extension : 0.0f) <= tolerance_squared)
			{
				return TRUE;
			}
			previous = *next;
		}
		if (live && distributed_segment_distance_squared(&report->damage.epicenter, &previous, &now_position,
			extension) <= tolerance_squared)
		{
			return TRUE;
		}
	}
	{
		real speed = MAX(reach->flight.initial_speed, reach->flight.final_speed);
		real near = REPORT_PROJECTILE_PATH_TOLERANCE + 2.0f * PIN(speed, 0.0f, REPORT_PROJECTILE_TICK_MAXIMUM);
		long time;

		for (time = game_time_get(); time >= earliest; time--)
		{
			struct damage_sight live_sight;
			struct damage_sight const *sight = distributed_sight_at(player_index, time, &live_sight);

			for (index = 0; sight && index < sight->count; index++)
			{
				if (distributed_distance_squared(&report->damage.epicenter, &sight->points[index]) <= near * near)
					return TRUE;
			}
		}
	}
	return FALSE;
}

/* whether the material of the target's is one a hit there does more on:
a head (damage.c's _damage_material_head_bit), or more than a body's */
static boolean distributed_material_favored(
	long object_index,
	short material_index)
{
	struct object_definition const *definition = object_definition_get(object_get(object_index)->definition_index);
	struct collision_model const *model;
	struct damage_resistance_material const *material;

	if (material_index == NONE || definition->object.collision_model.index == NONE)
		return FALSE;
	model = collision_model_definition_get(definition->object.collision_model.index);
	if (material_index < 0 || material_index >= model->resistance.materials.count)
		return FALSE;
	material = TAG_BLOCK_GET_ELEMENT(&model->resistance.materials, material_index,
		struct damage_resistance_material);
	return (material->flags & 1) != 0 || material->body_damage_multiplier > 1.0f;
}

/* (hit_region_check) a ray along the shot's direction through the point
(where the report has the impact on the target, put on the host's target as
it is now, and offset) against the target alone: the material it hits
first, NONE when it misses; with its node and region */
static short distributed_region_ray(
	struct collision_model_instance const *instance,
	real_point3d const *impact,
	real_vector3d const *direction,
	real length,
	struct collision_model_test_vector_result *result)
{
	real_point3d start;
	real_vector3d vector;

	start.x = impact->x - direction->i * length;
	start.y = impact->y - direction->j * length;
	start.z = impact->z - direction->k * length;
	vector.i = direction->i * 2.0f * length;
	vector.j = direction->j * 2.0f * length;
	vector.k = direction->k * 2.0f * length;
	if (!collision_model_test_vector(instance, FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_ignore_invisible_surfaces_bit), &start, &vector, result))
	{
		return NONE;
	}
	return result->bsp_result.material_index;
}

/* (hit_region_check) the client's word on where the hit landed, taken
unless it is a material a hit does more on (a head) that the host does not
find there, on its copy of the target as it is now (the impact put on it
where the report has it on the target): along the surface's normal into
the impact (the report's, the plane the hit landed on) and along the
shot's direction through it; each through the impact and four more
REPORT_REGION_TOLERANCE off it (a hit on the edge of the head); and a pill
along the first when no ray touches the target (a fat projectile's hit).
Not found, the hit lands where the host's first ray did (a body shot; with
no material when it missed). TRUE when put right. */
static boolean distributed_hit_region(
	struct distributed_hit_report const *report,
	long object_index,
	short *node_index,
	short *region_index,
	short *material_index)
{
	struct object_datum *object = object_get(object_index);
	struct collision_model_instance instance;
	struct collision_model_test_vector_result result;
	struct collision_model_test_vector_result first;
	real_vector3d directions[2];
	real_point3d origin;
	real_point3d impact;
	real length = object->object.bounding_sphere_radius + 1.0f;
	short host_material = NONE;
	short direction_count = 0;
	short direction_index;
	boolean touched = FALSE;

	if (!distributed_material_favored(object_index, *material_index))
		return FALSE;
	object_get_origin(object_index, &origin);
	impact.x = report->damage.origin.x - report->target_position.x + origin.x;
	impact.y = report->damage.origin.y - report->target_position.y + origin.y;
	impact.z = report->damage.origin.z - report->target_position.z + origin.z;
	if (report->has_normal)
	{
		directions[direction_count].i = -report->object_normal.i;
		directions[direction_count].j = -report->object_normal.j;
		directions[direction_count].k = -report->object_normal.k;
		if (normalize3d(&directions[direction_count]) > 0.0f)
			direction_count++;
	}
	directions[direction_count] = report->damage.direction;
	if (normalize3d(&directions[direction_count]) > 0.0f)
		direction_count++;
	if (direction_count == 0 || !collision_model_instance_new(&instance, object_index))
	{
		*material_index = NONE;
		return TRUE;
	}
	for (direction_index = 0; direction_index < direction_count; direction_index++)
	{
		real_vector3d const *direction = &directions[direction_index];
		real_vector3d across;
		real_vector3d other;
		short ray;

		/* (two directions square to it) */
		across.i = -direction->j;
		across.j = direction->i;
		across.k = 0.0f;
		if (normalize3d(&across) <= 0.0f)
		{
			across.i = 1.0f;
			across.j = 0.0f;
		}
		other.i = direction->j * across.k - direction->k * across.j;
		other.j = direction->k * across.i - direction->i * across.k;
		other.k = direction->i * across.j - direction->j * across.i;
		for (ray = 0; ray < 5; ray++)
		{
			real_point3d point = impact;
			short material;

			if (ray > 0)
			{
				real_vector3d const *offset = ray < 3 ? &across : &other;
				real sign = ray & 1 ? -REPORT_REGION_TOLERANCE : REPORT_REGION_TOLERANCE;

				point.x += offset->i * sign;
				point.y += offset->j * sign;
				point.z += offset->k * sign;
			}
			material = distributed_region_ray(&instance, &point, direction, length, &result);
			if (material == *material_index || distributed_material_favored(object_index, material))
				return FALSE;
			if (material != NONE && !touched)
			{
				touched = TRUE;
				host_material = material;
				first = result;
			}
		}
	}
	if (!touched)
	{
		struct collision_model_test_pill_result pill;
		real_point3d start;
		real_vector3d vector;

		start.x = impact.x - directions[0].i * length;
		start.y = impact.y - directions[0].j * length;
		start.z = impact.z - directions[0].k * length;
		vector.i = directions[0].i * 2.0f * length;
		vector.j = directions[0].j * 2.0f * length;
		vector.k = directions[0].k * 2.0f * length;
		if (collision_model_test_pill(&instance, &start, &vector, REPORT_REGION_PILL_RADIUS, &pill) &&
			pill.bsp_result.material_index == *material_index)
		{
			return FALSE;
		}
	}
	else
	{
		*node_index = first.node_index;
		*region_index = first.region_index;
	}
	*material_index = host_material;
	return TRUE;
}

/* whether the point is within reach of the target's sphere where the report
has the target: its center as far from where the report has it as the
host's center is from its origin now (a level object's origin can be far
from where it stands: Halo 3's placed scenery and machines, game issue
#4391; the line of sight check measures from the same center) */
static boolean distributed_point_near_target_center(
	struct distributed_hit_report const *report,
	struct object_datum const *target,
	real_point3d const *point,
	real reach)
{
	real_point3d origin, center;

	object_get_origin(report->object_index, &origin);
	center.x = report->target_position.x + target->object.bounding_sphere_center.x - origin.x;
	center.y = report->target_position.y + target->object.bounding_sphere_center.y - origin.y;
	center.z = report->target_position.z + target->object.bounding_sphere_center.z - origin.z;
	return distributed_distance_squared(point, &center) <= reach * reach;
}

/* whether the host takes the report, which it makes the damage as the
host deals it (the cheaper checks first, and the report paid for before the
history is looked through: a flood of reports costs its sender no more than
the hits it pays for). The report is of the shape the game gives the damage
(_damage_source flags): what hits at a point there (its origin the
epicenter), a melee blow from the striker (its origin their head, its
epicenter their body, both where the host had them, and the target within
their reach), a vehicle's collision from the vehicle its driver drove (its
epicenter the vehicle, where the host had it, the target at it); its origin
at the target in each, and what hits at a point within its reach of where
the host had the player since it was fired; and area damage or not as the
game deals it, an explosion's direction and scale from the epicenter to the
target. */
/* (a report refused, and why: the server's combat log, server_combat.h) */
#define REPORT_REFUSED(reason) do { damage_report_refusal = (reason); return FALSE; } while (0)

static boolean distributed_report_valid(
	long machine_index,
	struct distributed_hit_report const *report,
	struct damage_data *damage,
	short *node_index,
	short *region_index,
	short *material_index)
{
	short player_index = report->damage.owner_player_index;
	long now = game_time_get();
	struct player_datum *player;
	struct object_datum *target;
	struct damage_effect_definition *definition;
	long ticks;
	long unit_index;
	byte kinds;
	boolean melee = FALSE;
	boolean collision = FALSE;
	boolean area;
	real rate;
	real reach;
	struct damage_reach fired_reach;
	short seen;
	short grenade_type;
	short throw_index = NONE;
	short shot_index = NONE;
	boolean impact_kept;
	boolean same_impact; HALO2(boolean h3_refired = FALSE; struct distributed_hit_report h3_refired_report;)

	/* that machine's player */
	if (player_index == NO_PLAYER || player_index >= DAMAGE_HOST_PLAYERS ||
		!(player = distributed_player(player_index)) || !distributed_machine_has_player(machine_index, player_index))
	{
		REPORT_REFUSED("player");
	}
	/* one of the host's objects (the index whole: identifier 0 is any
	object at the index) */
	if (!distributed_object_index_valid(report->object_index))
		REPORT_REFUSED("target");
	target = (struct object_datum *)object_try_and_get_and_verify_type(report->object_index,
		_object_mask_biped | _object_mask_vehicle | _object_mask_weapon | _object_mask_equipment);
	if (!target && static_target(report->object_index))
		target = object_get(report->object_index);
	if (!target || !tag_index_is_group(report->damage.definition_index, DAMAGE_EFFECT_DEFINITION_TAG))
		REPORT_REFUSED("target");
	/* numbers the game can take */
	if (!distributed_damage_numbers_valid(&report->damage) ||
		!distributed_point_valid(&report->target_position, REPORT_WORLD_BOUND) ||
		(report->has_normal && !distributed_point_valid((real_point3d const *)&report->object_normal, 2.0f)) ||
		!distributed_damage_indices_valid(report->object_index, report->node_index, report->region_index,
			report->material_index))
	{
		REPORT_REFUSED("numbers");
	}
	/* made at a tick of the host's not later than now nor long before (one
	held back is refused, as a burst after the network was lost is), and
	looked back over from then: however long it took to come (sent again,
	reliably), where the shooter saw the target */
	if (!network_rules_report_stamp_taken(now, report->host_time, REPORT_MAXIMUM_AGE_TICKS))
	{
		/* (one stamped from before the game began: counted, and said in the
		log once) */
		if (report->host_time < 0 && report->host_time != NONE)
		{
			static boolean logged;

			damage_malformed_reports++;
			if (!logged)
			{
				error(_error_log, "a client's hit report stamped before the game began; refused (counted)");
				logged = TRUE;
			}
		}
		REPORT_REFUSED("stamp");
	}
	ticks = MIN(now - report->host_time + TARGET_HISTORY_SLACK_TICKS, TARGET_HISTORY_TICKS - 1);
	/* damage that player could deal, and how they deal it */
	rate = distributed_player_deals(player_index, report->damage.definition_index, &kinds, &fired_reach,
		&grenade_type);
	if (rate <= 0.0f)
		REPORT_REFUSED("weapon");
	/* ... of its shape: at a point, else a melee blow, else a collision; and
	area damage as the game deals it (the report's only when the damage is
	dealt both ways) */
	if ((TEST_FLAG(kinds, _damage_source_impact_bit) || TEST_FLAG(kinds, _damage_source_area_bit)) &&
		distributed_distance_squared(&report->damage.origin, &report->damage.epicenter) <=
			REPORT_POINT_TOLERANCE * REPORT_POINT_TOLERANCE)
	{
		if (!TEST_FLAG(kinds, _damage_source_impact_bit))
			area = TRUE;
		else if (!TEST_FLAG(kinds, _damage_source_area_bit))
			area = FALSE;
		else
			area = TEST_FLAG(report->damage.flags, _damage_area_of_effect_bit);
	}
	else if (TEST_FLAG(kinds, _damage_source_melee_bit))
	{
		melee = TRUE;
		area = TRUE;
	}
	else if (TEST_FLAG(kinds, _damage_source_collision_bit))
	{
		collision = TRUE;
		area = TRUE;
	}
	else
	{
		REPORT_REFUSED("shape");
	}
	/* ... and area damage of a weapon or a grenade that MCC's flag 15
	spares a player's unit from, in campaign and co-op (mcc_damage.c; the
	engine's area damage loop skips it, which a report skips too): dropped
	quietly, as the host would deal none */
	if (area && !melee && !collision &&
		mcc_damage_spares_player(&damage_effect_definition_get(report->damage.definition_index)->damage,
			report->object_index))
	{
		damage_report_refused_quietly = TRUE;
		REPORT_REFUSED("spared");
	}
	/* ... no harder than it can be (all of it, but an airborne melee
	blow's) */
	if (!(report->damage.scale >= 0.0f && report->damage.scale <= (melee ? REPORT_MAXIMUM_MELEE_SCALE : 1.0f)))
		REPORT_REFUSED("scale");
	/* the origin at the target (an explosion's within its reach), from the
	target's origin or its sphere's center */
	definition = damage_effect_definition_get(report->damage.definition_index);
	reach = target->object.bounding_sphere_radius + REPORT_IMPACT_TOLERANCE;
	if (area)
		reach += definition->cutoff_radius;
	if (!(distributed_distance_squared(&report->damage.origin, &report->target_position) <= reach * reach) &&
		!distributed_point_near_target_center(report, target, &report->damage.origin, reach))
	{
		REPORT_REFUSED("origin");
	} HALO2(if (!melee && !collision && (area || grenade_type != NONE) && halo3_mode_active()) { damage_report_refused_quietly = TRUE; REPORT_REFUSED("host_simulated"); }) /* port (a Halo 3 game: an explosion, a grenade's hit, is the host's own projectile's, refused before it spends a throw: at the file's end) */
	/* what only a grenade of theirs deals, from one the host saw them throw
	that has not gone off: its explosion once (the explosion's other objects
	that tick come free, distributed_report_paid, and its other damage takes
	no throw of its own), what it hits at a point while it is about */
	if (grenade_type != NONE &&
		!distributed_explosion_this_tick(player_index, grenade_type, &report->damage.epicenter))
	{
		throw_index = distributed_grenade_throw(player_index, grenade_type);
		if (throw_index == NONE)
			REPORT_REFUSED("grenade");
	}
	/* (hit_shot_check) a shot's hit paid for by a shot the host saw them
	fire since it could have been (none yet: it may wait for it,
	network_damage_handle_reports) */
	impact_kept = !area && !melee && !collision && damage_players[player_index].impact_time == now &&
		damage_players[player_index].impact_definition_index == report->damage.definition_index &&
		damage_players[player_index].impact_point.x == report->damage.origin.x &&
		damage_players[player_index].impact_point.y == report->damage.origin.y &&
		damage_players[player_index].impact_point.z == report->damage.origin.z &&
		damage_players[player_index].impact_parent_index == object_get_ultimate_parent(report->object_index);
	if (impact_kept && distributed_impact_object_hit(player_index, report->object_index))
		REPORT_REFUSED("rate");
	/* (past as many objects as kept, each pays) */
	same_impact = impact_kept && damage_players[player_index].impact_object_count < MAXIMUM_IMPACT_OBJECTS;
	if (damage_checks.shots && !area && !melee && !collision && grenade_type == NONE && !same_impact)
	{
		shot_index = distributed_shot_seen(player_index,
			distributed_fired_earliest(machine_index, report->host_time, &fired_reach));
		if (shot_index == NONE)
		{
			damage_report_waits_for_shot = TRUE;
			REPORT_REFUSED("shot");
		}
	}
	/* (hit_explosion_check) an explosion on the path of a projectile the
	host had of theirs */
	if (damage_checks.explosions && area && !melee && !collision &&
		!distributed_explosion_tracked(machine_index, player_index, report, &fired_reach))
	{
		REPORT_REFUSED("explosion");
	}
	/* no more than the weapon fires (the same impact's other objects
	free) */
	if (!same_impact && !distributed_report_paid(player_index, report, rate, area && !melee && !collision,
		definition->cutoff_radius > 0.0f))
	{
		REPORT_REFUSED("rate");
	}
	/* (the grenade gone off: its throw spent) */
	if (throw_index != NONE && area && !melee && !collision)
		damage_players[player_index].throw_times[throw_index] = NONE; HALO2(if (!melee && !collision) { char const *h3_reason = NULL; int h3_verdict = h3_hitreg_report(player_index, report, area, grenade_type != NONE, &h3_refired_report, &h3_reason); /* port: a Halo 3 game: the host's own shot at the client's impact, or the host's own projectile (at the file's end) */ if (h3_verdict < 0) { damage_report_refused_quietly = TRUE; REPORT_REFUSED(h3_reason); } if (h3_verdict > 0) { report = &h3_refired_report; h3_refired = TRUE; *node_index = report->node_index; *region_index = report->region_index; *material_index = report->material_index; } })
	/* a melee blow from where the host had the player (its origin their
	head, its epicenter their body); a collision from the vehicle they
	drove */
	if (melee && (!distributed_player_was_near(player_index, &report->damage.epicenter, ticks) ||
		!distributed_player_was_near(player_index, &report->damage.origin, ticks)))
	{
		REPORT_REFUSED("melee");
	}
	if (collision && !distributed_player_drove_into(player_index, &report->damage.epicenter, &report->target_position,
		target->object.bounding_sphere_radius, ticks))
	{
		REPORT_REFUSED("collision");
	}
	/* what hits at a point (a shot, an explosion) within its reach of where
	the host had the player since it was fired, where the tags bound that
	(no line of sight: a wall between is not looked for) */
	if (HALO2(!h3_refired &&) !melee && !collision && fired_reach.distance >= 0.0f &&
		!distributed_player_could_fire(machine_index, player_index, &report->damage.origin, &fired_reach,
			report->host_time))
	{
		REPORT_REFUSED("reach");
	}
	/* the target about where the host had it when the shooter saw it: a
	player's unit or vehicle as far back as the report was made, else (what
	no player has) about where it is */
	seen = HALO2(h3_refired ? (short)TRUE :) distributed_target_seen(report->object_index, &report->target_position, ticks);
	if (seen == FALSE)
		REPORT_REFUSED("target_position");
	HALO2(if (!melee && !collision) { boolean h3_equipment_net_refuses_hit(long, boolean, real_point3d const *, real_point3d const *); boolean halo3_mode_active(void); /* port: (a Halo 3 level) one of the host's bubble shields between: the block is the host's, and no mark against the player whose own copy was a moment behind (halo2/h3_equipment.c) */ if (halo3_mode_active() && h3_equipment_net_refuses_hit(player->unit_index, area, area ? &report->damage.epicenter : &report->damage.origin, &target->object.bounding_sphere_center)) { damage_report_refused_quietly = TRUE; REPORT_REFUSED("bubble_shield"); } })
	if (seen == NONE)
	{
		real_point3d origin;
		real_vector3d velocity;
		real tolerance;

		object_get_origin(report->object_index, &origin);
		/* (a rider's own velocity is not kept: what it rides has it) */
		object_get_velocities(report->object_index, &velocity, NULL);
		tolerance = REPORT_TARGET_TOLERANCE + REPORT_TARGET_LEAD_TICKS *
			(real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k);
		if (!(distributed_distance_squared(&report->target_position, &origin) <= tolerance * tolerance))
			REPORT_REFUSED("target_position");
	}
	/* (hit_aim_cone) a shot's impact within the cone of where the host had
	them aiming since it was fired: one that flies straight, from them */
	if (HALO2(!h3_refired &&) damage_checks.aim_degrees > 0 && !area && !melee && !collision && grenade_type == NONE &&
		!fired_reach.indirect && !(fired_reach.turn_radius > 0.0f) &&
		!distributed_shot_aimed(machine_index, player_index, report, &fired_reach))
	{
		REPORT_REFUSED("aim");
	}
	/* a line of sight to the target where the shooter saw it: a shot's
	from the shooter, an explosion's from its epicenter (not a melee blow's
	or a collision's, which are at hand). Blocked, the hit is logged in one
	line (slots and the distance only), and dealt unless the check is
	enforced (network.hit_line_of_sight, off by default: it misjudges some
	clear shots) */
	if (HALO2(!h3_refired &&) !melee && !collision)
	{
		real sight_distance;
		struct line_of_sight_rewind window;
		int clear = distributed_report_in_sight(player_index, report, target, definition, &fired_reach, area,
			&sight_distance, &window);
		enum line_of_sight_verdict verdict = line_of_sight_verdict(clear, damage_line_of_sight_enforced);

		damage_report_sight = verdict == _line_of_sight_refuse ? 0 : verdict == _line_of_sight_take_and_log ? 1 : 2;
		damage_report_sight_distance = sight_distance;

		/* (the automated tests', debug.network_test: every hit's line, with
		the ticks the shooter was rewound to) */
		if (damage_line_of_sight_log_every)
		{
			error(_error_silent, "damage: line of sight: shooter %d target %ld %s %.1f %s stamp %ld now %ld rewound %ld (%ld to %ld)",
				(int)player_index, distributed_target_player_slot(target), area ? "explosion" : "shot",
				(double)sight_distance, clear > 0 ? "clear" : (clear == 0 ? "blocked" : "undecided"),
				report->host_time, now, window.center, window.first, window.last);
		}

		if (verdict != _line_of_sight_take &&
			line_of_sight_log_allowed(&damage_line_of_sight_log_limit, now, REPORT_LOG_TICKS))
		{
			error(_error_silent, "damage: no line of sight: shooter %d target %ld %s %.1f %s",
				(int)player_index, distributed_target_player_slot(target), area ? "explosion" : "shot",
				(double)sight_distance, verdict == _line_of_sight_refuse ? "refused" : "logged");
		}
		if (verdict == _line_of_sight_refuse)
		{
			damage_report_refused_line_of_sight = TRUE;
			REPORT_REFUSED("line_of_sight");
		}
		if (verdict == _line_of_sight_take_and_log)
			damage_line_of_sight_logged++;
	}
	/* the damage as the host deals it: what a client's hit can be, from the
	player's own */
	if (!distributed_damage_to_data(&report->damage, damage))
		REPORT_REFUSED("numbers");
	damage->flags &= REPORT_DAMAGE_FLAGS;
	SET_FLAG(damage->flags, _damage_area_of_effect_bit, area);
	/* ... an explosion's direction and scale as the game gives them
	(damage.c's area_of_effect_cause_damage_to_object): from the epicenter
	to the target's centre where the shooter saw it, and the less of the
	report's and its fall off over that, unless it does not fall off; any
	other's direction one long */
	if (area && !melee && !collision)
	{
		real_point3d origin;
		real distance;

		object_get_origin(report->object_index, &origin);
		damage->direction.i = report->target_position.x + target->object.bounding_sphere_center.x - origin.x -
			damage->epicenter.x;
		damage->direction.j = report->target_position.y + target->object.bounding_sphere_center.y - origin.y -
			damage->epicenter.y;
		damage->direction.k = report->target_position.z + target->object.bounding_sphere_center.z - origin.z -
			damage->epicenter.z;
		distance = normalize3d(&damage->direction);
		if (!TEST_FLAG(definition->flags, _damage_effect_dont_scale_damage_by_distance_bit))
		{
			real radius_delta = definition->cutoff_radius - definition->falloff_radius;
			real scale = radius_delta > 0.0f ?
				PIN(1.0f - (distance - definition->falloff_radius) / radius_delta, 0.0f, 1.0f) : 1.0f;

			damage->scale = MIN(damage->scale, scale);
		}
	}
	else
	{
		normalize3d(&damage->direction);
	}
	damage->multiplier = 1.0f;
	damage->owner_player_index = DATUM_INDEX_NEW(player_index, player->identifier);
	damage->owner_team_index = (short)player->team_index;
	/* (the players' traits' multipliers go by the object) */
	unit_index = distributed_living_unit(player);
	if (!distributed_object_is_players(player_index, unit_index, damage->owner_object_index))
		damage->owner_object_index = unit_index;
	/* (hit_melee_check) a melee blow from where the host has the striker
	(their body: unit_unsuspecting's from behind goes by it), not the
	client's word */
	if (damage_checks.melee && melee)
	{
		struct object_datum *striker = unit_index != NONE ? object_try_and_get(unit_index) : NULL;

		if (!striker)
			REPORT_REFUSED("melee");
		if (distributed_distance_squared(&damage->epicenter, &striker->object.bounding_sphere_center) > 0.0001f)
		{
			damage->epicenter = striker->object.bounding_sphere_center;
			damage_corrected_melee++;
			if (line_of_sight_log_allowed(&damage_correction_log_limit, now, REPORT_LOG_TICKS))
				error(_error_silent, "damage: melee blow put right: striker %d target %ld",
					(int)player_index, distributed_target_player_slot(target));
		}
	}
	/* (hit_region_check) a headshot the host finds too, for a hit at a
	point (not an explosion's) */
	if (HALO2(!h3_refired &&) damage_checks.region && !area && !melee && !collision &&
		distributed_hit_region(report, report->object_index, node_index, region_index, material_index))
	{
		damage_corrected_regions++;
		if (line_of_sight_log_allowed(&damage_correction_log_limit, now, REPORT_LOG_TICKS))
			error(_error_silent, "damage: hit's region put right: shooter %d target %ld material %d to %d (%s)",
				(int)player_index, distributed_target_player_slot(target), (int)report->material_index,
				(int)*material_index, tag_get_name(report->damage.definition_index));
	}
	/* (its shot's hit spent; the impact noted) */
	if (shot_index != NONE)
		damage_players[player_index].shot_hits[shot_index]--;
	if (!area && !melee && !collision)
	{
		struct damage_player *impact = &damage_players[player_index];

		if (!impact_kept)
		{
			impact->impact_time = now;
			impact->impact_definition_index = report->damage.definition_index;
			impact->impact_point = report->damage.origin;
			impact->impact_parent_index = object_get_ultimate_parent(report->object_index);
			impact->impact_object_count = 0;
		}
		if (impact->impact_object_count < MAXIMUM_IMPACT_OBJECTS)
			impact->impact_objects[impact->impact_object_count++] = report->object_index;
	}
	return TRUE;
}

/* a report checked, and dealt if taken (judged only: checked and logged,
not dealt, the test module's HALO_COMBAT_FORGE); TRUE when refused only for
want of its shot, which it may wait for (not on its last chance) */
static boolean distributed_handle_report(
	long machine_index,
	struct distributed_hit_report const *report,
	boolean judge,
	boolean last_chance)
{
	struct damage_data damage;
	short node_index = report->node_index;
	short region_index = report->region_index;
	short material_index = report->material_index;
	boolean valid;
#ifdef HALO_COMBAT_FORGE
	double started = FORGE_MICROSECONDS();
#endif

	damage_report_refused_line_of_sight = FALSE;
	damage_report_refused_quietly = FALSE;
	damage_report_refusal = NULL;
	damage_report_sight = NONE;
	damage_report_sight_distance = -1.0f;
	damage_report_waits_for_shot = FALSE; HALO2(h3_refire.active = FALSE;)
	valid = distributed_report_valid(machine_index, report, &damage, &node_index, &region_index, &material_index);
#ifdef HALO_COMBAT_FORGE
	damage_forge_check_microseconds += FORGE_MICROSECONDS() - started;
	damage_forge_checks++;
#endif
	if (!valid)
	{
		if (damage_report_waits_for_shot && !last_chance)
			return TRUE; HALO2(if (getenv("HALO_NET_HIT_REPORT_LOG")) platform_log("hit report %ld: refused (%s): %s", (long)game_time_get(), damage_report_refusal ? damage_report_refusal : "other", tag_get_name(report->damage.definition_index));) /* port (a test's line per report: tools/h2_loopback_match.py) */
		/* (a hit no shot paid for: whose, and their last shot's age) */
		if (damage_report_waits_for_shot &&
			line_of_sight_log_allowed(&damage_correction_log_limit, game_time_get(), REPORT_LOG_TICKS))
		{
			short player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(report->damage.owner_player_index);
			long last = NONE;
			short index;

			for (index = 0; player_index < DAMAGE_HOST_PLAYERS && index < MAXIMUM_SEEN_SHOTS; index++)
				last = MAX(last, damage_players[player_index].shot_times[index]);
			error(_error_silent, "damage: hit with no shot: shooter %d damage %s stamp %ld now %ld last shot %ld",
				(int)player_index, tag_get_name(report->damage.definition_index), report->host_time, game_time_get(),
				last);
		}
		if (!judge)
		{
			damage_rejected_reports++;
			if (damage_report_refused_line_of_sight)
				damage_line_of_sight_reports++;
			/* (counted for the server's moderators: host_evidence.h) */
			if (!damage_report_refused_quietly)
			{
				host_evidence_note(machine_index,
					damage_report_refused_line_of_sight ? _host_evidence_line_of_sight : _host_evidence_hit_report);
			}
		}
#ifdef HALO_SERVER
		server_combat_report(machine_index, report->damage.owner_player_index, report->damage.definition_index,
			report->object_index, FALSE, damage_report_refusal ? damage_report_refusal : "other",
			damage_report_sight, damage_report_sight_distance);
#endif
		return FALSE;
	}
	HALO2(if (getenv("HALO_NET_HIT_REPORT_LOG")) platform_log("hit report %ld: dealt: %s", (long)game_time_get(), tag_get_name(report->damage.definition_index));)
	/* (a hit taken with no line of sight, counted too: host_evidence.h) */
	if (damage_report_sight == 1 && !judge)
		host_evidence_note(machine_index, _host_evidence_line_of_sight_taken);
#ifdef HALO_SERVER
	server_combat_report(machine_index, report->damage.owner_player_index, report->damage.definition_index,
		report->object_index, TRUE, NULL, damage_report_sight, damage_report_sight_distance);
#endif
	if (judge)
		return FALSE;
	damage_dealt_reports++;
#ifdef HALO_HALO2
	/* (a Halo 3 film records the damage a client's report deals: halo2/h3_film.c) */
	{
		void h3_film_report_damage(struct damage_data const *damage, long object_index, short node_index,
			short region_index, short material_index, real_vector3d const *normal);

		h3_film_report_damage(&damage, h3_refire.active ? h3_refire.object_index : report->object_index, node_index,
			region_index, material_index, h3_refire.active ? &h3_refire.normal : report->has_normal ? &report->object_normal : NULL); /* (a re-fired hit: the object and normal the host's line met, as dealt below) */
	}
#endif
	damage_dealing_report = TRUE;
	object_cause_damage(&damage, HALO2(h3_refire.active ? h3_refire.object_index :) report->object_index, node_index, region_index, material_index,
		HALO2(h3_refire.active ? &h3_refire.normal :) report->has_normal ? &report->object_normal : NULL);
	damage_dealing_report = FALSE;
	return FALSE;
}

/* ... one refused for want of its shot kept to be tried again
(hit_shot_check): FALSE when there is no room */
static boolean distributed_report_wait(
	long machine_index,
	struct distributed_hit_report const *report,
	boolean judge)
{
	if (damage_pending_count >= MAXIMUM_PENDING_REPORTS)
		return FALSE;
	damage_pending[damage_pending_count].machine_index = machine_index;
	damage_pending[damage_pending_count].queued_time = game_time_get();
	damage_pending[damage_pending_count].judge = judge;
	damage_pending[damage_pending_count].report = *report;
	damage_pending_count++;
	return TRUE;
}

/* ... and those tried again each tick (the host's shots of the tick
noted): dealt once their shot has come, refused once they have waited
SHOT_WAIT_TICKS */
static void distributed_retry_waiting_reports(
	void)
{
	short index = 0;

	while (index < damage_pending_count)
	{
		boolean last_chance = game_time_get() - damage_pending[index].queued_time >= SHOT_WAIT_TICKS ||
			!damage_checks.shots || !damage_host;

		if (damage_host && distributed_handle_report(damage_pending[index].machine_index,
			&damage_pending[index].report, damage_pending[index].judge, last_chance))
		{
			index++;
			continue;
		}
		if (!damage_host)
			damage_rejected_reports++;
		damage_pending[index] = damage_pending[--damage_pending_count];
	}
}

void network_damage_handle_reports(
	long machine_index,
	void const *entries,
	short count)
{
	struct distributed_hit_report const *reports = (struct distributed_hit_report const *)entries;
	short index;

	/* (network.hit_line_of_sight: on refuses hits with no line of sight;
	off, the default, only logs them) */
	damage_line_of_sight_enforced = config_boolean("network.hit_line_of_sight") != 0; HALO2(if (!damage_line_of_sight_enforced) { boolean halo2_mode_active(void); boolean halo3_mode_active(void); damage_line_of_sight_enforced = halo2_mode_active() && !halo3_mode_active() && config_boolean("network.hit_line_of_sight_halo2") != 0; }) /* port (Halo 2 mode: network.hit_line_of_sight_halo2 refuses them in a Halo 2 game alone, #4042; one line, so that the mode-off build's line numbers stay) */
	{
		char const *network_test = config_string("debug.network_test");

		damage_line_of_sight_log_every = network_test && network_test[0] != '\0';
	}
	/* (no tables, which hosting allocates: none of the reports can be
	checked, so none is dealt) */
	if (!damage_host)
	{
		damage_rejected_reports += count;
		return;
	}
	for (index = 0; index < count; index++)
	{
		struct distributed_hit_report const *report = &reports[index];
		struct distributed_hit_report matched;

		/* (from network version 34, a report on an index that names none of
		this machine's units, weapons, equipment or static targets: the
		client's own copy of a static target made during play, a tripmine,
		is this machine's nearest to where the client had it, within its
		bounding sphere and 1.0 more) */
		if (network_rules_of_version(NETWORK_RULES_STATIC_SHIELDS_VERSION) &&
			distributed_object_index_valid(report->object_index) &&
			DATUM_INDEX_TO_ABSOLUTE_INDEX(report->object_index) < MAXIMUM_OBJECTS_PER_MAP &&
			distributed_point_valid(&report->target_position, REPORT_WORLD_BOUND) &&
			!object_try_and_get_and_verify_type(report->object_index,
				_object_mask_biped | _object_mask_vehicle | _object_mask_weapon | _object_mask_equipment) &&
			!static_target(report->object_index))
		{
			long nearest = static_target_nearest(&report->target_position, NETWORK_RULES_STATIC_REPORT_REACH);

			if (nearest != NONE)
			{
				matched = *report;
				matched.object_index = nearest;
				report = &matched;
			}
		}
		/* (one that came before its shot waits for it: hit_shot_check) */
		if (distributed_handle_report(machine_index, report, FALSE, FALSE) &&
			!distributed_report_wait(machine_index, report, FALSE))
		{
			distributed_handle_report(machine_index, report, FALSE, TRUE);
		}
	}
}

#ifdef HALO_COMBAT_FORGE
/* (a test build's alone, tools/tests/combat_forge, HALO_COMBAT_FORGE_ALL)
the host's own hit of a bot's, judged as that machine's report of it would
be (the client's own, network_damage_deals): checked and logged in the
combat log, not dealt (the host deals it as its own) */
long combat_forge_cheater_machine(void);
int combat_forge_machine_is_cheater(long machine_index);

static void distributed_judge_hit(
	struct damage_data const *damage,
	long object_index,
	short node_index,
	short region_index,
	short material_index,
	real_vector3d const *object_normal)
{
	struct distributed_hit_report report;
	struct player_datum *player;
	long machine_index;
	short player_index;

	if (combat_forge_cheater_machine() != -2 || !damage_host || damage->owner_player_index == NONE ||
		!object_try_and_get_and_verify_type(object_index,
			_object_mask_biped | _object_mask_vehicle | _object_mask_weapon | _object_mask_equipment))
	{
		return;
	}
	player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(damage->owner_player_index);
	/* (a bot's machine is the server's own, virtual: the player's) */
	if (player_index >= DAMAGE_HOST_PLAYERS || !(player = player_try_and_get(damage->owner_player_index)) ||
		!combat_forge_machine_is_cheater(machine_index = player->network_player_data.machine_index))
	{
		return;
	}
	csmemset(&report, 0, sizeof(report));
	report.object_index = object_index;
	distributed_damage_from_data(damage, &report.damage);
	object_get_origin(object_index, &report.target_position);
	report.node_index = node_index;
	report.region_index = region_index;
	report.material_index = material_index;
	report.host_time = game_time_get();
	if (object_normal)
	{
		report.object_normal = *object_normal;
		report.has_normal = TRUE;
	}
	if (distributed_handle_report(machine_index, &report, TRUE, FALSE) &&
		!distributed_report_wait(machine_index, &report, TRUE))
	{
		distributed_handle_report(machine_index, &report, TRUE, TRUE);
	}
}
#endif

/* where each damage event of this tick goes: a player effect to its
player's machine; damage to a unit to the machines of the players it
concerns (the unit's and its riders', as the history has them this tick)
and of those sent them this tick (who see them), and its owner's; a killing
blow to all (NONE) */
static void distributed_note_event_destinations(
	void)
{
	struct damage_history_tick const *tick =
		damage_host ? &damage_history[game_time_get() & (TARGET_HISTORY_TICKS - 1)] : NULL;
	short index;

	for (index = 0; index < damage_event_count; index++)
	{
		struct distributed_damage_event const *event = &damage_events[index];
		struct unit_datum *unit;
		short *count = &damage_event_destinations[index].player_count;
		short *player_indices = damage_event_destinations[index].player_indices;
		short player_index;

		damage_event_destinations[index].owner_machine_index = NONE;
		*count = 0;
		if (event->kind == _damage_event_player_effect)
		{
			player_indices[(*count)++] = event->player_index;
			continue;
		}
		if (event->kind != _damage_event_aftermath)
		{
			*count = NONE;
			continue;
		}
		if (event->damage.owner_player_index != NO_PLAYER)
		{
			damage_event_destinations[index].owner_machine_index =
				distributed_player_machine(event->damage.owner_player_index);
		}
		/* (a player's body, living or dead) */
		unit = (struct unit_datum *)object_try_and_get_and_verify_type(event->object_index, _object_mask_unit);
		if (unit)
		{
			long unit_player_index = unit->unit.player_index;

			/* (a body's player is no longer its unit's, but has it as their
			dead one, player_died) */
			if (unit_player_index == NONE)
			{
				struct data_iterator iterator;
				struct player_datum *player;

				data_iterator_new(&iterator, player_data);
				while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
				{
					if (player->dead_unit_index == event->object_index)
					{
						unit_player_index = iterator.datum_index;
						break;
					}
				}
			}
			if (unit_player_index != NONE)
				player_indices[(*count)++] = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_player_index);
		}
		/* (no tables: every machine) */
		if (!tick)
		{
			*count = NONE;
			continue;
		}
		if (tick->time != game_time_get())
			continue;
		for (player_index = 0; player_index < DAMAGE_HOST_PLAYERS; player_index++)
		{
			if ((tick->objects[player_index][0].object_index == event->object_index ||
				tick->objects[player_index][1].object_index == event->object_index) &&
				(!*count || player_indices[0] != player_index))
			{
				if (*count >= MAXIMUM_EVENT_PLAYERS)
				{
					*count = NONE;
					break;
				}
				player_indices[(*count)++] = player_index;
			}
		}
	}
}

/* whether the damage event goes to the machine */
static boolean distributed_event_goes_to(
	short event_index,
	long machine_index)
{
	short count = damage_event_destinations[event_index].player_count;
	short index;

	if (count == NONE || damage_event_destinations[event_index].owner_machine_index == machine_index)
		return TRUE;
	for (index = 0; index < count; index++)
	{
		short player_index = damage_event_destinations[event_index].player_indices[index];

		if (distributed_player_machine(player_index) == machine_index ||
			(damage_events[event_index].kind == _damage_event_aftermath &&
				distributed_machine_sees_player(machine_index, player_index)))
		{
			return TRUE;
		}
	}
	return FALSE;
}

static void distributed_log_reports(
	void)
{
	static long logged_dealt;
	static long logged_rejected;
	static long logged_line_of_sight;
	static long logged_line_of_sight_only;
	static long logged_regions;
	static long logged_melee;

	/* (the hits put right, hit_region_check and hit_melee_check) */
	if (game_time_get() % REPORT_LOG_TICKS == 0 &&
		(damage_corrected_regions != logged_regions || damage_corrected_melee != logged_melee))
	{
		error(_error_silent, "damage: clients' hits put right in the last %d seconds: %ld regions, %ld melee blows",
			REPORT_LOG_TICKS / TICKS_PER_SECOND, damage_corrected_regions - logged_regions,
			damage_corrected_melee - logged_melee);
		logged_regions = damage_corrected_regions;
		logged_melee = damage_corrected_melee;
	}
#ifdef HALO_COMBAT_FORGE
	if (game_time_get() % REPORT_LOG_TICKS == 0 && (damage_forge_checks || damage_forge_projectile_ticks))
	{
		error(_error_silent, "combat forge: timing: %ld reports checked, %.2f microseconds each; projectiles noted "
			"%.2f microseconds a tick over %ld ticks", damage_forge_checks,
			damage_forge_checks ? damage_forge_check_microseconds / (double)damage_forge_checks : 0.0,
			damage_forge_projectile_ticks ? damage_forge_projectile_microseconds / (double)damage_forge_projectile_ticks :
				0.0, damage_forge_projectile_ticks);
		damage_forge_check_microseconds = 0.0;
		damage_forge_checks = 0;
		damage_forge_projectile_microseconds = 0.0;
		damage_forge_projectile_ticks = 0;
	}
#endif
	if (!line_of_sight_summary_due(game_time_get(), REPORT_LOG_TICKS, damage_rejected_reports - logged_rejected,
		damage_line_of_sight_logged - logged_line_of_sight_only))
	{
		return;
	}
	error(_error_silent, "damage: clients' hits in the last %d seconds: %ld dealt, %ld refused (%ld with no line of sight), "
		"%ld with no line of sight logged only, %ld lines held back",
		REPORT_LOG_TICKS / TICKS_PER_SECOND, damage_dealt_reports - logged_dealt,
		damage_rejected_reports - logged_rejected, damage_line_of_sight_reports - logged_line_of_sight,
		damage_line_of_sight_logged - logged_line_of_sight_only, damage_line_of_sight_log_limit.held);
	logged_dealt = damage_dealt_reports;
	logged_rejected = damage_rejected_reports;
	logged_line_of_sight = damage_line_of_sight_reports;
	logged_line_of_sight_only = damage_line_of_sight_logged;
	damage_line_of_sight_log_limit.held = 0;
}

/* the tick's killing blows once more, reliably, to every client: sent with
the rest they may be lost, and a body killed without its blow falls without
the death the host's had (a client replays one blow of a unit only) */
static void distributed_send_kills_reliably(
	void)
{
	struct distributed_damage_event_message message;
	short limit = MIN(MAXIMUM_ENTRIES_PER_MESSAGE, RELIABLE_ENTRIES(struct distributed_damage_event));
	short count = 0;
	short index;

	for (index = 0; index < damage_event_count; index++)
	{
		if (damage_events[index].kind != _damage_event_kill)
			continue;
		message.events[count++] = damage_events[index];
		if (count == limit)
		{
			distributed_send(&message, _distributed_message_damage_events, count,
				(word)(sizeof(message.header) + count * sizeof(struct distributed_damage_event)),
				_distributed_to_clients_reliably);
			count = 0;
		}
	}
	if (count)
	{
		distributed_send(&message, _distributed_message_damage_events, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_damage_event)),
			_distributed_to_clients_reliably);
	}
}

#ifdef HALO_COMBAT_FORGE
/* (a test build's alone, the combat log's test module tools/tests/
combat_forge: never a release's) a hit report as a cheating client sends
one, made on the host and checked and dealt as one from that machine: the
damage on the object, at the host's object as it is now, on a material of
its (a head's, for a headshot) */
void network_damage_forge_report(
	long machine_index,
	struct damage_data const *damage,
	long object_index,
	short material_index)
{
	struct distributed_hit_report report;

	csmemset(&report, 0, sizeof(report));
	report.object_index = object_index;
	distributed_damage_from_data(damage, &report.damage);
	object_get_origin(object_index, &report.target_position);
	report.node_index = 0;
	report.region_index = 0;
	report.material_index = material_index;
	report.host_time = game_time_get();
	network_damage_handle_reports(machine_index, &report, 1);
}
#endif

void network_damage_host_tick(
	void)
{
	struct distributed_damage_event_message message;
	short limit = MIN(MAXIMUM_ENTRIES_PER_MESSAGE, RELIABLE_ENTRIES(struct distributed_damage_event));
	long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count = damage_event_count ?
		distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES) : 0;
	short machine_number;

	distributed_log_reports();
	distributed_note_weapons();
	if (damage_host)
	{
		distributed_note_targets();
		if (damage_checks.explosions)
		{
#ifdef HALO_COMBAT_FORGE
			double started = FORGE_MICROSECONDS();

			distributed_note_projectiles();
			damage_forge_projectile_microseconds += FORGE_MICROSECONDS() - started;
			damage_forge_projectile_ticks++;
#else
			distributed_note_projectiles();
#endif
		}
	}
	/* (after this tick's shots and projectiles: hit_shot_check's waiting
	reports) */
	if (damage_pending_count)
		distributed_retry_waiting_reports();
	distributed_note_event_destinations();
	for (machine_number = 0; machine_number < machine_count; machine_number++)
	{
		long machine_index = machine_indices[machine_number];
		short index;
		short count = 0;

		for (index = 0; index < damage_event_count; index++)
		{
			if (!distributed_event_goes_to(index, machine_index))
				continue;
			message.events[count++] = damage_events[index];
			if (count == limit)
			{
				distributed_send_to_machine(machine_index, &message, _distributed_message_damage_events, count,
					(word)(sizeof(message.header) + count * sizeof(struct distributed_damage_event)));
				count = 0;
			}
		}
		if (count)
		{
			distributed_send_to_machine(machine_index, &message, _distributed_message_damage_events, count,
				(word)(sizeof(message.header) + count * sizeof(struct distributed_damage_event)));
		}
	}
	distributed_send_kills_reliably();
	damage_event_count = 0;
}

/* ---------- a client */

void network_damage_handle_events(
	void const *entries,
	short count)
{
	struct distributed_damage_event const *events = (struct distributed_damage_event const *)entries;
	short index;

	for (index = 0; index < count; index++)
	{
		struct distributed_damage_event const *event = &events[index];
		struct damage_data damage;
		HALO2(if (h3_static_state_take(event)) continue;) /* port (a Halo 3 level: a static target's state as the host has it, no damage to replay) */
		if (!distributed_damage_numbers_valid(&event->damage) || !distributed_damage_to_data(&event->damage, &damage) ||
			!distributed_real_valid(event->shield_damage) || !distributed_real_valid(event->body_damage) ||
			!distributed_real_valid(event->body_damage_multiplier) || !distributed_real_valid(event->total_damage))
		{
			continue;
		}
		damage_replayed_events++;
		switch (event->kind)
		{
		case _damage_event_player_effect:
		{
			long player_index = distributed_player_from_byte(event->player_index);

			if (distributed_player_is_local(player_index))
				damage_replay_player_effect(player_index, &damage, event->total_damage);
			break;
		}
		case _damage_event_aftermath:
			/* (a part a unit has, or none: build_damage_animation_index's) */
			if (network_objects_client_has(event->object_index) &&
				object_try_and_get_and_verify_type(event->object_index, _object_mask_unit) &&
				(event->body_part == NONE || (event->body_part >= 0 && event->body_part < DAMAGE_PART_COUNT)) &&
				(!TEST_FLAG(event->kill_flags, _damage_event_vehicle_push_bit) ||
					!distributed_push_was_predicted(&damage, event->object_index)))
			{
				/* (what harm it did the units' states bring: no death from here) */
				damage_replay_aftermath(event->object_index, &damage,
					event->being_damaged_flags &
						~(FLAG(_object_being_damaged_body_depleted_bit) | FLAG(_object_being_damaged_killed_instantly_bit)),
					event->shield_damage, event->body_damage, event->body_damage_multiplier, event->body_part);
			}
			break;
		case _damage_event_kill:
			/* (a biped's: a vehicle's riders the blow would kill too) */
			if (network_objects_client_has(event->object_index) &&
				object_try_and_get_and_verify_type(event->object_index, _object_mask_biped) &&
				!TEST_FLAG(object_get(event->object_index)->object.damage_flags, _object_dead_bit) &&
				distributed_damage_indices_valid(event->object_index, event->node_index, event->region_index,
					event->material_index))
			{
				struct unit_datum *unit = unit_get(event->object_index);
				/* (the blow's aftermath takes the unit's player from it) */
				long victim_player_index = unit->unit.player_index;

				if (unit->unit.player_index != NONE)
				{
					distributed_set_death((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index),
						event->player_index, TEST_FLAG(event->kill_flags, _damage_event_friendly_fire_bit),
						TEST_FLAG(event->kill_flags, _damage_event_killed_by_vehicle_bit),
						TEST_FLAG(event->kill_flags, _damage_event_killed_by_biped_bit));
				}
				/* (no player's, an actor's: nothing of it counted here, the
				host's statistics come as they are) */
				else
				{
					SET_FLAG(damage.flags, _damage_no_statistics_bit, TRUE);
				}
				damage_replaying_kill = TRUE;
				damage_replaying_killer = event->player_index != NO_PLAYER ?
					distributed_player_from_byte(event->player_index) : NONE;
				damage_replaying_killer_score = event->killer_score;
				damage_replay_kill(event->object_index, &damage, event->node_index, event->region_index,
					event->material_index);
				damage_replaying_kill = FALSE;
				damage_replaying_killer = NONE;
				if (victim_player_index != NONE && TEST_FLAG(event->kill_flags, _damage_event_telefragged_bit))
					players_show_telefragged(victim_player_index);
			}
			break;
		case _damage_event_static:
		{
			long object_index = event->object_index;

			/* (from network version 34, an index that names no object here,
			the host's own copy of one made during play: the nearest static
			target to where the damage is from, within reach; an index that
			names another object is not taken for one) */
			if (distributed_object_index_valid(object_index) && !static_target(object_index) &&
				network_rules_of_version(NETWORK_RULES_STATIC_SHIELDS_VERSION) &&
				DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index) < MAXIMUM_OBJECTS_PER_MAP &&
				!object_try_and_get_and_verify_type(object_index, -1))
			{
				boolean area = TEST_FLAG(damage.flags, _damage_area_of_effect_bit);

				object_index = static_target_nearest(&damage.origin, network_rules_static_event_reach(area,
					area ? damage_effect_definition_get(damage.definition_index)->cutoff_radius : 0.0f));
			}
			if (distributed_object_index_valid(object_index) && static_target(object_index) &&
				distributed_damage_indices_valid(object_index, event->node_index, event->region_index,
					event->material_index))
			{
				damage_replay_static(object_index, &damage, event->node_index, event->region_index,
					event->material_index);
			}
			break;
		}
		}
	}
}

void network_damage_client_tick(
	void)
{
	struct distributed_hit_report_message message;
	short limit = MIN(MAXIMUM_ENTRIES_PER_MESSAGE, RELIABLE_ENTRIES(struct distributed_hit_report));
	short index;
	short count = 0;

	damage_sent_reports += damage_report_count;
	for (index = 0; index < damage_report_count; index++)
	{
		message.reports[count++] = damage_reports[index];
		if (count == limit)
		{
			distributed_send(&message, _distributed_message_hit_reports, count,
				(word)(sizeof(message.header) + count * sizeof(struct distributed_hit_report)),
				_distributed_to_host_reliably);
			count = 0;
		}
	}
	if (count)
	{
		distributed_send(&message, _distributed_message_hit_reports, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_hit_report)),
			_distributed_to_host_reliably);
	}
	damage_report_count = 0;
}

void network_damage_statistics(
	long *sent_reports,
	long *dealt_reports,
	long *rejected_reports,
	long *replayed_events)
{
	*sent_reports = damage_sent_reports;
	*dealt_reports = damage_dealt_reports;
	*rejected_reports = damage_rejected_reports;
	*replayed_events = damage_replayed_events;
}

/* the reports refused for want of a line of sight (network.hit_line_of_sight),
of the rejected; with the check not enforced, the ones it would have
refused, which were dealt and logged */
long network_damage_line_of_sight_refusals(
	void)
{
	return damage_line_of_sight_reports + damage_line_of_sight_logged;
}

/* the host: a grenade a player's unit threw (units.c), as the host's own
game threw it, which that player's machine reports the damage of
(distributed_report_valid) */
void network_damage_note_grenade(
	long unit_index,
	short grenade_type)
{
	struct unit_datum *unit = unit_get(unit_index);
	long player_index;
	short index;
	short slot = 0;

	if (mcc_grenades_active() && grenade_type >= 2)
	{
		mcc_network_note_extra_grenade(unit_index, grenade_type);
		return;
	}
	if (game_connection() != _game_connection_network_server || !damage_host || unit->unit.player_index == NONE ||
		grenade_type < 0 || grenade_type >= NUMBER_OF_UNIT_GRENADE_TYPES)
	{
		return;
	}
	player_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	if (player_index >= DAMAGE_HOST_PLAYERS)
		return;
	/* (in a free place, else the oldest's) */
	for (index = 0; index < MAXIMUM_GRENADE_THROWS; index++)
	{
		if (damage_players[player_index].throw_times[index] == NONE)
		{
			slot = index;
			break;
		}
		if (damage_players[player_index].throw_times[index] < damage_players[player_index].throw_times[slot])
			slot = index;
	}
	damage_players[player_index].throw_times[slot] = game_time_get();
	damage_players[player_index].throw_types[slot] = grenade_type;
}

/* the host's tables (damage_host), emptied */
static void damage_host_tables_reset(
	void)
{
	short player_index;
	short index;

	if (!damage_host)
		return;
	csmemset(damage_players, 0, sizeof(damage_players));
	for (player_index = 0; player_index < DAMAGE_HOST_PLAYERS; player_index++)
	{
		for (index = 0; index < MAXIMUM_RECENT_WEAPONS; index++)
			damage_players[player_index].definition_indices[index] = NONE;
		damage_players[player_index].unarmed_melee_damage_index = NONE;
		for (index = 0; index < MAXIMUM_GRENADE_THROWS; index++)
			damage_players[player_index].throw_times[index] = NONE;
		damage_players[player_index].driven_time = -RECENT_WEAPON_TICKS - 1;
		damage_players[player_index].hit_seconds = (real)damage_checks.burst_milliseconds / 1000.0f;
		for (index = 0; index < MAXIMUM_SEEN_SHOTS; index++)
			damage_players[player_index].shot_times[index] = NONE;
		damage_players[player_index].impact_time = NONE;
		damage_players[player_index].impact_object_count = 0;
		for (index = 0; index < MAXIMUM_TRACKED_PROJECTILES; index++)
			damage_projectiles[player_index][index].object_index = NONE;
		damage_explosions[player_index].time = NONE;
		damage_explosions[player_index].count = 0;
	}
	for (index = 0; index < TARGET_HISTORY_TICKS; index++)
		damage_history[index].time = NONE;
	for (player_index = 0; player_index < DAMAGE_HOST_PLAYERS; player_index++)
	{
		for (index = 0; index < PLAYER_TRAIL_POINTS; index++)
			damage_trails[player_index][index].time = NONE;
	}
	for (index = 0; index < DAMAGE_RATE_CACHE_SIZE; index++)
		damage_rate_cache[index].source_index = NONE;
}

/* (network_distributed.h) */
boolean network_damage_host_tables_allocate(
	void)
{
	if (damage_host)
		return TRUE;
	damage_host = (struct damage_host_tables *)system_malloc(sizeof(*damage_host));
#ifdef HALO_XBOX_CONSOLE
	/* (in debug.txt with the heap's large allocations, which system_malloc
	isn't: port/xbox/src/xbox_memory.c) */
	{
		void xbox_memory_heap_allocation(char const *file, long line, unsigned long size, void const *address);

		xbox_memory_heap_allocation("network_damage.c (the host's tables)", DAMAGE_HOST_PLAYERS,
			sizeof(*damage_host), damage_host);
	}
#endif
	if (!damage_host)
	{
		if (!damage_host_missing_logged)
		{
			damage_host_missing_logged = TRUE;
			error(_error_silent, "network damage: no memory for the host's tables (%lu KB)",
				(unsigned long)(sizeof(struct damage_host_tables) / 1024));
		}
		return FALSE;
	}
	damage_host_tables_reset();
	return TRUE;
}

void network_damage_host_tables_free(
	void)
{
	if (damage_host)
		system_free(damage_host);
	damage_host = NULL;
	damage_pending_count = 0;
	damage_host_missing_logged = FALSE;
}

void network_damage_new_game(
	void)
{
	damage_event_count = 0;
	damage_report_count = 0;
	damage_dealing_report = FALSE;
	damage_replaying_kill = FALSE;
	damage_pending_count = 0;
	vehicle_effect_damage = NULL;
	host_marks_vehicle_pushes = FALSE;
	next_predicted_push = 0;
	csmemset(damage_predicted_pushes, NONE, sizeof(damage_predicted_pushes));
	damage_host_tables_reset(); HALO2(h3_hitreg_new_game();)
}

#ifdef HALO_BIG_ENDIAN
/* (network_distributed.h) this module's entries in the wire's order */
static void distributed_damage_wire(
	struct distributed_damage *damage)
{
	WIRE_SWAP_FIELDS(damage, struct distributed_damage, definition_index, flags, sizeof(long));
	WIRE_SWAP_FIELD(damage, struct distributed_damage, owner_team_index, sizeof(short));
	WIRE_SWAP_FIELD(damage, struct distributed_damage, owner_object_index, sizeof(long));
	/* (the origin, epicenter and direction, then the scales) */
	WIRE_SWAP_FIELDS(damage, struct distributed_damage, origin, material_effect_scale, sizeof(real));
	WIRE_SWAP_FIELD(damage, struct distributed_damage, material_type, sizeof(short));
}

boolean network_damage_wire_entries(
	byte type,
	byte *entries,
	short count,
	long size)
{
	short index;

	switch (type)
	{
	case _distributed_message_damage_events:
	{
		struct distributed_damage_event *events = (struct distributed_damage_event *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*events) <= size; index++)
		{
			WIRE_SWAP_FIELD(&events[index], struct distributed_damage_event, object_index, sizeof(long));
			distributed_damage_wire(&events[index].damage);
			WIRE_SWAP_FIELD(&events[index], struct distributed_damage_event, being_damaged_flags, sizeof(long));
			WIRE_SWAP_FIELDS(&events[index], struct distributed_damage_event, shield_damage, total_damage,
				sizeof(real));
			WIRE_SWAP_FIELDS(&events[index], struct distributed_damage_event, body_part, material_index,
				sizeof(short));
			WIRE_SWAP_FIELD(&events[index], struct distributed_damage_event, killer_score, sizeof(long));
		}
		return TRUE;
	}
	case _distributed_message_hit_reports:
	{
		struct distributed_hit_report *reports = (struct distributed_hit_report *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*reports) <= size; index++)
		{
			WIRE_SWAP_FIELD(&reports[index], struct distributed_hit_report, object_index, sizeof(long));
			distributed_damage_wire(&reports[index].damage);
			WIRE_SWAP_FIELDS(&reports[index], struct distributed_hit_report, target_position, object_normal,
				sizeof(real));
			WIRE_SWAP_FIELDS(&reports[index], struct distributed_hit_report, node_index, material_index,
				sizeof(short));
			WIRE_SWAP_FIELD(&reports[index], struct distributed_hit_report, host_time, sizeof(long));
		}
		return TRUE;
	}
	}
	return FALSE;
}
#endif

#ifdef HALO_NETWORK_WIRE_SAMPLES
/* (network_distributed.h) this module's sample entries */
static void distributed_damage_sample(
	struct distributed_damage *damage)
{
	WIRE_SAMPLE(damage->definition_index);
	WIRE_SAMPLE(damage->flags);
	WIRE_SAMPLE(damage->owner_player_index);
	WIRE_SAMPLE(damage->owner_team_index);
	WIRE_SAMPLE(damage->owner_object_index);
	WIRE_SAMPLES(damage->origin.n);
	WIRE_SAMPLES(damage->epicenter.n);
	WIRE_SAMPLES(damage->direction.n);
	WIRE_SAMPLE(damage->scale);
	WIRE_SAMPLE(damage->multiplier);
	WIRE_SAMPLE(damage->material_effect_scale);
	WIRE_SAMPLE(damage->material_type);
}

word network_damage_wire_sample(
	byte type,
	byte *entries)
{
	short index;

	switch (type)
	{
	case _distributed_message_damage_events:
	{
		struct distributed_damage_event *events = (struct distributed_damage_event *)entries;

		for (index = 0; index < 2; index++)
		{
			struct distributed_damage_event *event = &events[index];

			WIRE_SAMPLE(event->kind);
			WIRE_SAMPLE(event->player_index);
			WIRE_SAMPLE(event->kill_flags);
			WIRE_SAMPLE(event->object_index);
			distributed_damage_sample(&event->damage);
			WIRE_SAMPLE(event->being_damaged_flags);
			WIRE_SAMPLE(event->shield_damage);
			WIRE_SAMPLE(event->body_damage);
			WIRE_SAMPLE(event->body_damage_multiplier);
			WIRE_SAMPLE(event->total_damage);
			WIRE_SAMPLE(event->body_part);
			WIRE_SAMPLE(event->node_index);
			WIRE_SAMPLE(event->region_index);
			WIRE_SAMPLE(event->material_index);
			WIRE_SAMPLE(event->killer_score);
		}
		return (word)(2 * sizeof(*events));
	}
	case _distributed_message_hit_reports:
	{
		struct distributed_hit_report *reports = (struct distributed_hit_report *)entries;

		for (index = 0; index < 2; index++)
		{
			struct distributed_hit_report *report = &reports[index];

			WIRE_SAMPLE(report->object_index);
			distributed_damage_sample(&report->damage);
			WIRE_SAMPLES(report->target_position.n);
			WIRE_SAMPLES(report->object_normal.n);
			WIRE_SAMPLE(report->node_index);
			WIRE_SAMPLE(report->region_index);
			WIRE_SAMPLE(report->material_index);
			WIRE_SAMPLE(report->has_normal);
			WIRE_SAMPLE(report->host_time);
		}
		return (word)(2 * sizeof(*reports));
	}
	}
	return 0;
}
#endif

#ifdef HALO_HALO2
/* ---------- Halo 2 mode: a dual wielder's left-hand weapon (port/linux/game/halo2/h2_dual_wield.c)

Last in the file, so that a build without the mode compiles it line for
line as before. The left weapon is in none of its unit's weapon slots, so
the host's notes of what each player carries (distributed_note_weapons)
never had it: a joiner's hits with a left weapon unlike its right one were
refused ("weapon"), and a pair of the same weapon was paid for at one
gun's rate. The host notes the left weapon with the others, and while a
player holds one that deals the damage, both hands' rates count. */

long dual_wield_left_weapon(long unit_index);

static void h2_damage_note_left_weapon(
	short player_index,
	long unit_index)
{
	long left = dual_wield_left_weapon(unit_index);
	long definition_index;
	short index;
	short oldest = 0;

	if (left == NONE || !object_try_and_get(left))
		return;
	definition_index = object_get(left)->definition_index;
	for (index = 0; index < MAXIMUM_RECENT_WEAPONS; index++)
	{
		if (damage_players[player_index].definition_indices[index] == definition_index)
			break;
		if (damage_players[player_index].times[index] < damage_players[player_index].times[oldest])
			oldest = index;
	}
	if (index == MAXIMUM_RECENT_WEAPONS)
	{
		index = oldest;
		damage_players[player_index].definition_indices[index] = definition_index;
	}
	damage_players[player_index].times[index] = game_time_get();
}

/* the hits a second of the damage the player's two hands deal together,
when the left one holds a weapon that deals it; else rate, as it was */
static real h2_damage_dual_rate(
	short player_index,
	long damage_index,
	real rate)
{
	long unit_index = distributed_living_unit(distributed_player(player_index));
	struct unit_datum *unit = unit_index != NONE ?
		(struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit) : NULL;
	long left = unit ? dual_wield_left_weapon(unit_index) : NONE;
	long right;
	real left_rate, right_rate = 0.0f;
	byte kinds;
	struct damage_reach reach;

	if (left == NONE || !object_try_and_get(left))
		return rate;
	left_rate = distributed_source_deals(object_get(left)->definition_index, damage_index, FALSE, &kinds, &reach);
	if (!(left_rate > 0.0f))
		return rate;
	right = unit->unit.current_weapon_index >= 0 && unit->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT ?
		unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
	if (right != NONE && object_try_and_get(right))
		right_rate = distributed_source_deals(object_get(right)->definition_index, damage_index, FALSE, &kinds, &reach);
	return MAX(rate, left_rate + MAX(right_rate, 0.0f));
}

/* ---------- Halo 3 levels: scenery and machines broken before a machine loaded

A static target's damage goes to the other machines as an event when it is
dealt (_damage_event_static), and each replays it on its own copy. A machine
that loads the level later was sent none of the events before it, so its
copies were whole for the rest of the game where the host's were hurt or
dead. When a machine reports that it has loaded, the host sends it, reliably,
what each of its static targets that is not as the map made it has now: its
damage flags and its body and shield vitality, in a static event marked as a
state (_damage_event_static_state_bit of its kill flags), with no damage (its
definition none, which a build that does not know the mark drops) and the
object's place. The machine sets its copy to that, with no effect played and
nothing dealt.

Only on a Halo 3 level, on both sides (h3_level_direct_loaded). */
boolean h3_level_direct_loaded(void);

/* the damage flags that last on a static target */
#define H3_STATIC_STATE_FLAGS ((word)(FLAG(NUMBER_OF_OBJECT_DAMAGE_FLAGS) - 1))

/* (the host) to the machine, every static target's state that is not a new
one's */
void h3_static_state_send_all(
	long machine_index)
{
	struct distributed_damage_event_message message;
	short limit = MIN(MAXIMUM_ENTRIES_PER_MESSAGE, RELIABLE_ENTRIES(struct distributed_damage_event));
	short count = 0;
	struct object_iterator iterator;
	struct object_datum *object;

	if (game_connection() != _game_connection_network_server || !h3_level_direct_loaded())
		return;
	object_iterator_new(&iterator, STATIC_TARGET_TYPES, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct distributed_damage_event *event;

		if (!static_target(iterator.index))
			continue;
		if (!(object->object.damage_flags & H3_STATIC_STATE_FLAGS) && object->object.body_vitality == 1.0f &&
			!(object->object.maximum_shield_vitality > 0.0f && object->object.shield_vitality != 1.0f))
		{
			continue;
		}
		event = &message.events[count++];
		csmemset(event, 0, sizeof(*event));
		event->kind = _damage_event_static;
		event->player_index = NO_PLAYER;
		event->kill_flags = FLAG(_damage_event_static_state_bit);
		event->object_index = iterator.index;
		event->damage.definition_index = NONE;
		event->damage.owner_player_index = NO_PLAYER;
		event->damage.owner_team_index = NONE;
		event->damage.owner_object_index = NONE;
		object_get_origin(iterator.index, &event->damage.origin);
		event->being_damaged_flags = object->object.damage_flags & H3_STATIC_STATE_FLAGS;
		event->body_damage = object->object.body_vitality;
		event->shield_damage = object->object.shield_vitality;
		event->body_part = NONE;
		event->node_index = NONE;
		event->region_index = NONE;
		event->material_index = NONE;
		if (count == limit)
		{
			distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_damage_events, count,
				(word)(sizeof(message.header) + count * sizeof(struct distributed_damage_event)));
			count = 0;
		}
	}
	if (count)
	{
		distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_damage_events, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_damage_event)));
	}
}

/* (a client) whether the event is a static target's state, and so not
damage to replay; on a Halo 3 level its copy of the target takes it (the one
of the host's index, or, where that names no object here, the nearest to
the host's place, as a static event's is found) */
static boolean h3_static_state_take(
	struct distributed_damage_event const *event)
{
	long object_index = event->object_index;
	struct object_datum *object;

	if (event->kind != _damage_event_static || !TEST_FLAG(event->kill_flags, _damage_event_static_state_bit))
		return FALSE;
	if (!h3_level_direct_loaded() || !distributed_real_valid(event->body_damage) ||
		!distributed_real_valid(event->shield_damage) || !distributed_real_valid(event->damage.origin.x) ||
		!distributed_real_valid(event->damage.origin.y) || !distributed_real_valid(event->damage.origin.z))
	{
		return TRUE;
	}
	if (distributed_object_index_valid(object_index) && !static_target(object_index) &&
		network_rules_of_version(NETWORK_RULES_STATIC_SHIELDS_VERSION) &&
		DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index) < MAXIMUM_OBJECTS_PER_MAP &&
		!object_try_and_get_and_verify_type(object_index, -1))
	{
		object_index = static_target_nearest(&event->damage.origin, network_rules_static_event_reach(FALSE, 0.0f));
	}
	if (!distributed_object_index_valid(object_index) || !static_target(object_index))
		return TRUE;
	object = object_get(object_index);
	object->object.damage_flags = (word)((object->object.damage_flags & ~H3_STATIC_STATE_FLAGS) |
		((word)event->being_damaged_flags & H3_STATIC_STATE_FLAGS));
	object->object.body_vitality = event->body_damage;
	object->object.shield_vitality = event->shield_damage;
	return TRUE;
}

/* ---------- Halo 3 games: hits registered the way Halo 3's are (halo3/h3_hitreg.c)

Halo 3 (Aaron Summers' Halo 3 decomp, summers-aaron, commit f0728e3) has
the host fire every shot itself, and keeps no history:

- a client's shot that travels instantaneously and hit an object in its
  first update comes with the point it hit, in the object's node's space
  (weapons.cpp:5366-5392). The host puts the point on its copy of the
  object as it is now (simulation_game_weapons.cpp:1436) and fires at it
  from where it has the shooter (:1456, :1489, weapons.cpp:5236-5259):
  what its shot meets first is hit.
- anything else (a shot that went further than its first update, a
  rocket, a grenade, a plasma bolt) is the host's own projectile, fired
  from where the host has the shooter.

Here, a client's report of a hit at a point is that impact. On a Halo 3
game the host takes it as Halo 3's does: when the damage is a shot that
travels instantaneously and the point is within its first update's reach
of the shooter, the host moves the point with the target (the report's
target position to where the host has the target now) and fires a line
from the shooter's camera through it; what the line meets first takes the
damage at the host's own point, node and material (a head is the host's
headshot). The line meeting the level, or nothing, is a miss. A report of
anything else is refused, quietly (no evidence): the host's own copy of the
projectile deals it (h3_hitreg_host_deals); an explosion's or a grenade's
before it spends the throw the host saw. Melee and a vehicle's collision
keep their own checks.

Two more ways this differs from Halo 3's: the host's line
starts at the shooter's camera, where Halo 3's projectile leaves the barrel
(weapons.cpp:5245); and a shot the client had miss is not fired by the host
at all (Halo 3's host fires it either way, simulation_game_weapons.cpp:1456,
:1489), so the host's own first-update hit of it is held back and deals
nothing.

Kept from before: the report's player, target, numbers and stamp, the
weapon's rate and the shot the host saw fired. Not looked at: where the
host had the target before (the history), the aim cone (a server's
hit_aim_cone too: the host's line is aimed at the point), the line of sight
(the host's line is the shot), the region check. */

boolean halo3_mode_active(void);
real h3_hitreg_instant_reach(long damage_definition_index);
boolean h3_hitreg_noted_impact(struct damage_data const *damage, real *flown);
boolean h3_equipment_projectile_line(real_point3d const *from, real_point3d const *to, boolean hit,
	struct collision_result *collision);

/* how much further than the shot's first update the host may have the
point from its shooter: the client's own player is within #4686's 2.5 world
units of the host's, and the muzzle is off the camera. Both sides use it: a
report is re-fired within it (h3_hitreg_report), and the host's own copy of
the shot is held back within it (h3_hitreg_host_deals), so that one hit is
dealt once */
#define H3_HITREG_REACH_SLACK 3.0f
/* the host's line goes this far past the point, which is on a surface */
#define H3_HITREG_PAST 0.25f
/* the oldest report a re-fired hit is taken from: 1 s, the target history's
length (32 ticks), in place of the 3 s every report has. The point is moved
by the target's movement since the report, and a client this far behind
would move it by movement the host saw long ago; honest play at 150 ms
arrives within 14 ticks */
#define H3_HITREG_MAXIMUM_AGE_TICKS TARGET_HISTORY_TICKS

/* (the last re-fired hit: one shot that the client had pass through two
objects is two reports of the same stamp, each naming its own object, and
the host's line meets the first twice. Two shots taken in one tick, a burst
or automatic fire, are not that: the second names the same object, or
another stamp) */
static struct
{
	short player_index;
	long time;
	long definition_index;
	long host_time;
	long report_object_index;
	long parent_index;
} h3_refire_last = { NONE, NONE, NONE, NONE, NONE, NONE };

void h3_hitreg_forget(void);

/* (a new game) */
static void h3_hitreg_new_game(
	void)
{
	h3_refire_last.player_index = NONE;
	h3_refire_last.time = NONE;
	h3_hitreg_forget();
}

/* -1 refused (reason), 0 not a Halo 3 game's (the usual checks), 1 the
host's shot hit: refired is the report as the host's line met it */
static int h3_hitreg_report(
	short player_index,
	struct distributed_hit_report const *report,
	boolean area,
	boolean grenade,
	struct distributed_hit_report *refired,
	char const **reason)
{
	struct player_datum *player;
	struct collision_result collision;
	real_point3d now_origin, predicted, camera, end;
	real_vector3d direction;
	real reach, length;
	long unit_index;
	long hit_parent;
	boolean hit;

	if (!halo3_mode_active())
		return 0;
	/* (an explosion, a grenade's: the host's own) */
	*reason = "host_simulated";
	if (area || grenade)
		return -1;
	reach = h3_hitreg_instant_reach(report->damage.definition_index);
	if (reach < 0.0f)
		return -1;
	player = distributed_player(player_index);
	unit_index = player ? distributed_living_unit(player) : NONE;
	if (unit_index == NONE || !object_try_and_get(report->object_index))
	{
		*reason = "shooter";
		return -1;
	}
	object_get_origin(report->object_index, &now_origin);
	predicted.x = report->damage.origin.x + now_origin.x - report->target_position.x;
	predicted.y = report->damage.origin.y + now_origin.y - report->target_position.y;
	predicted.z = report->damage.origin.z + now_origin.z - report->target_position.z;
	unit_get_camera_position(unit_index, &camera);
	vector_from_points3d(&camera, &predicted, &direction);
	length = normalize3d(&direction);
	/* (further than its first update: the host's own shot flies there) */
	if (length > reach + H3_HITREG_REACH_SLACK)
		return -1;
	/* (a re-fire from a report older than 1 s: refused, the lag cap) */
	if (game_time_get() - report->host_time > H3_HITREG_MAXIMUM_AGE_TICKS)
	{
		*reason = "late";
		return -1;
	}
	point_from_line3d(&predicted, &direction, H3_HITREG_PAST, &end);
	if (global_current_collision_user_depth >= MAXIMUM_COLLISION_USER_STACK_DEPTH)
	{
		*reason = "missed";
		return -1;
	}
	global_current_collision_users[global_current_collision_user_depth++] = _collision_user_projectiles;
	hit = collision_test_line(_collision_test_for_projectiles_flags, &camera, &end, object_get_ultimate_parent(unit_index),
		&collision);
	--global_current_collision_user_depth;
	/* (a bubble shield between: what the shot meets, h3_equipment.c) */
	hit = h3_equipment_projectile_line(&camera, &end, hit, &collision) || hit;
	*reason = "missed";
	if (!hit || collision.type != _collision_result_object || collision.object_index == NONE ||
		!(object_try_and_get_and_verify_type(collision.object_index,
			_object_mask_biped | _object_mask_vehicle | _object_mask_weapon | _object_mask_equipment) ||
			static_target(collision.object_index)))
	{
		return -1;
	}
	hit_parent = object_get_ultimate_parent(collision.object_index);
	if (h3_refire_last.player_index == player_index && h3_refire_last.time == game_time_get() &&
		h3_refire_last.definition_index == report->damage.definition_index &&
		h3_refire_last.host_time == report->host_time && h3_refire_last.report_object_index != report->object_index &&
		h3_refire_last.parent_index == hit_parent)
	{
		*reason = "rate";
		return -1;
	}
	h3_refire_last.player_index = player_index;
	h3_refire_last.time = game_time_get();
	h3_refire_last.definition_index = report->damage.definition_index;
	h3_refire_last.host_time = report->host_time;
	h3_refire_last.report_object_index = report->object_index;
	h3_refire_last.parent_index = hit_parent;
	*refired = *report;
	refired->object_index = collision.object_index;
	refired->damage.origin = collision.point;
	refired->damage.epicenter = collision.point;
	refired->damage.direction = direction;
	object_get_origin(collision.object_index, &refired->target_position);
	refired->node_index = collision.node_index;
	refired->region_index = collision.region_index;
	refired->material_index = collision.material_index;
	refired->object_normal = collision.plane.n;
	refired->has_normal = TRUE;
	h3_refire.active = TRUE;
	h3_refire.object_index = collision.object_index;
	h3_refire.normal = collision.plane.n;
	return 1;
}

/* (the host, a client's player's damage that no report brings) whether
the host deals it on a Halo 3 game: an effect's (an explosion's: a
grenade's, a rocket's, a bolt's, network_damage_from_effect), decided by
the effect and not by what the host's tables have of the player (a throw a
report spent, an explosion only a report notes); and its own copy of the
player's projectile hitting at a point, unless the projectile travels
instantaneously and the point is within the reach a report of it is
re-fired from (h3_hitreg_report: the client's report is that hit). Not a
melee blow or a collision, which come as reports.

The two sides measure the same length: from the shooter's camera, as the
host has it, to the point (the report's moved with its target, the host's
own impact). They differ only where the point differs, by how far the
client's copy of the target was off the host's, and where the shooter moved
between the two (the report comes about a trip after the host's own shot):
at the reach's edge a hit can then be dealt twice, or not at all, by that
much. A shot the client had miss that the host's copy hit within the reach
deals nothing: no report comes, and the host's is held back (Halo 3 fires
the host's shot either way, simulation_game_weapons.cpp:1456, :1489; this
favors the target). */
static boolean h3_hitreg_host_deals(
	struct damage_data const *damage,
	long object_index)
{
	static int logs = -1;
	struct player_datum *owner;
	short player_index;
	real flown;
	boolean deals;

	(void)object_index;
	if (!halo3_mode_active() || damage->owner_player_index == NONE)
		return FALSE;
	player_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(damage->owner_player_index);
	if (player_index >= DAMAGE_HOST_PLAYERS)
		return FALSE;
	if (h3_effect_damage_depth > 0)
		deals = TRUE;
	else if (h3_hitreg_noted_impact(damage, &flown))
	{
		real reach = h3_hitreg_instant_reach(damage->definition_index);
		long unit_index;

		(void)flown;
		owner = distributed_player(player_index);
		unit_index = owner ? distributed_living_unit(owner) : NONE;
		deals = TRUE;
		/* (no living shooter: its report is refused, "shooter") */
		if (reach >= 0.0f && unit_index != NONE)
		{
			real_point3d camera;

			unit_get_camera_position(unit_index, &camera);
			deals = !(distance3d(&camera, &damage->origin) <= reach + H3_HITREG_REACH_SLACK);
		}
	}
	else
		deals = FALSE;
	if (logs < 0)
		logs = getenv("HALO_NET_HIT_REPORT_LOG") != NULL;
	if (deals && logs)
		platform_log("hit report %ld: host dealt: %s", (long)game_time_get(), tag_get_name(damage->definition_index));
	return deals;
}
#endif
