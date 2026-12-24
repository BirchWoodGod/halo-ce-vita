/*
COMBAT_LOG.H

A dedicated server's combat log and its suspicion flags (server/docs/
combat.md), the parts that need no game to decide: what each player fired,
hit and killed, and how, kept for a few seconds; a line for each kill and
each player's minute; and the rules that flag a kill or a burst of fire no
weapon could make. The server's adapter (server_combat.c) tells it what the
game did, as the host's own game had it; this unit writes JSON lines to the
sink it is given and says which rules fired. It only watches: nothing here
changes the game. Nothing here has a dependency but the C library.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef COMBAT_LOG_H
#define COMBAT_LOG_H

/* ---------- constants */

enum
{
	/* the player slots kept (halo_port_limits.h's most players, on any build) */
	COMBAT_LOG_SLOTS = 128,
	/* the game's ticks a second */
	COMBAT_LOG_TICKS_PER_SECOND = 30,
	/* text sizes, with their ends */
	COMBAT_LOG_NAME_SIZE = 16,
	COMBAT_LOG_ID_SIZE = 40,
	COMBAT_LOG_ADDRESS_SIZE = 48,
	COMBAT_LOG_TAG_SIZE = 96,
	COMBAT_LOG_EVIDENCE_SIZE = 384,
	/* a line, at most */
	COMBAT_LOG_LINE_SIZE = 2048,
};

/* how a hit or a kill was dealt (the game's damage categories, put
together) */
enum combat_log_kind
{
	_combat_log_kind_other,
	_combat_log_kind_bullet,
	_combat_log_kind_projectile,
	_combat_log_kind_melee,
	_combat_log_kind_grenade,
	_combat_log_kind_explosion,
	_combat_log_kind_vehicle,
	_combat_log_kind_fall,
	NUMBER_OF_COMBAT_LOG_KINDS
};

/* what a player's machine is */
enum combat_log_client
{
	/* not known yet (a machine still in Delta's window) */
	_combat_log_client_unknown,
	/* a Chupathingy game, speaking Delta with the server */
	_combat_log_client_delta,
	/* an OpenCE game (or a Chupathingy one without Delta): the game's own
	protocol alone */
	_combat_log_client_legacy,
	/* a Halo Custom Edition 1.0.10 client (server_ce.c) */
	_combat_log_client_custom_edition,
	/* one of a server module's bots: never flagged */
	_combat_log_client_bot,
	NUMBER_OF_COMBAT_LOG_CLIENTS
};

/* the suspicion rules */
enum combat_log_rule
{
	/* a weapon fired, or its hits came, faster than its triggers allow */
	_combat_log_rule_fire_rate,
	/* one hit did more than the damage can */
	_combat_log_rule_damage,
	/* a kill by a shot with no shot of the killer's seen */
	_combat_log_rule_no_shots,
	/* a kill from farther than the weapon's projectiles go */
	_combat_log_rule_distance,
	/* kills, again and again, faster than the weapon could deal their hits */
	_combat_log_rule_fast_kills,
	/* the aim snapped onto the target just before a headshot kill */
	_combat_log_rule_aim_snap,
	/* a machine's reported hits, nearly all headshots */
	_combat_log_rule_headshot_share,
	/* a machine's hit reports, many refused within REFUSED_WINDOW_SECONDS */
	_combat_log_rule_refused_share,
	/* a reported hit with no line of sight, from far off */
	_combat_log_rule_no_sight,
	/* more kills in a minute than a player makes */
	_combat_log_rule_kills_per_minute,
	NUMBER_OF_COMBAT_LOG_RULES
};

/* what is done to a flagged player, a rule each */
enum combat_log_action
{
	_combat_log_action_none,
	_combat_log_action_kick,
	_combat_log_action_ban,
	NUMBER_OF_COMBAT_LOG_ACTIONS
};

/* ---------- structures */

/* the settings (server/docs/combat.md): each rule's threshold, 0 off */
struct combat_log_settings
{
	/* the log written at all */
	int enabled;
	/* the rules looked at at all (their lines written) */
	int flags;
	/* shots or hits in a second above this percent of what the weapon fires */
	int fire_rate_percent;
	/* one hit above this percent of the most its damage can do */
	int damage_percent;
	/* kills by a shot with no shot seen (1 on) */
	int no_shots;
	/* a kill from beyond this percent of the projectile's range */
	int distance_percent;
	/* a kill under this percent of the time the weapon needs for its hits,
	fast_kill_count times within fast_kill_minutes */
	int fast_kill_percent;
	int fast_kill_count;
	int fast_kill_minutes;
	/* the aim turned this many degrees in a tick within the kill's last
	ticks, onto the target, for a headshot kill */
	int aim_snap_degrees;
	/* a machine's reported hits that are headshots, past this percent, over
	at least headshot_share_hits of them in a minute */
	int headshot_share_percent;
	int headshot_share_hits;
	/* a machine's hit reports refused, past this percent of them in the
	window (at least 10 reports) */
	int refused_share_percent;
	/* a reported hit with no line of sight from farther than this (world
	units) */
	int no_sight_distance;
	/* kills in the last minute past this */
	int kills_per_minute;
	/* each rule's action (combat_log_action) and a ban's minutes (0: for
	ever) */
	int actions[NUMBER_OF_COMBAT_LOG_RULES];
	int ban_minutes;
};

/* who a player is: what the server has of their machine */
struct combat_log_player
{
	char name[COMBAT_LOG_NAME_SIZE];
	int machine;
	int team;
	int client;
	/* the hardware id their machine told, "" for none */
	char hardware_id[COMBAT_LOG_ID_SIZE];
	/* their address (the private log's alone), without its port; "" none */
	char address[COMBAT_LOG_ADDRESS_SIZE];
	/* who they are this server's run: one id from their join on, through
	every game, until their machine leaves ("" none) */
	char id[COMBAT_LOG_ID_SIZE];
};

/* a player's totals in a game, as its scoreboard has them */
struct combat_log_score
{
	int kills;
	int deaths;
	int assists;
	int betrayals;
	int suicides;
};

/* a weapon a trigger fired, as its tags have it */
struct combat_log_weapon
{
	/* its tag, by index and name */
	long id;
	char name[COMBAT_LOG_TAG_SIZE];
	/* the trigger pulls a second at the most (its fastest trigger's), and
	the projectiles each makes at the most */
	float rate;
	int projectiles;
	/* how far its projectiles go, world units; less than 0 for no bound
	(a guided one, one that never stops) */
	float range;
};

/* a hit: damage to a player's unit */
struct combat_log_hit
{
	/* the players by slot (the attacker less than 0 for none: the world, an
	AI, a vehicle no one drove) */
	int attacker;
	int victim;
	/* the damage's tag, by index and name */
	long damage_id;
	char damage_name[COMBAT_LOG_TAG_SIZE];
	int kind;
	int area;
	int headshot;
	/* what the victim lost of their shield and body, in damage points
	(damage.c's: a Cyborg has 75 of each), and the most the damage could
	take from them in one hit (less than 0: not known) */
	float amount;
	float most;
	/* from the attacker's unit to the victim's, world units (less than 0:
	not known) */
	float distance;
	/* the blow that kills */
	int killing;
	/* a client's report of its own hit (Delta), not the server's own shot */
	int reported;
	/* another of one impact's hits: one projectile's on a vehicle's riders,
	a hit each (counted as one hit, against the projectiles fired) */
	int same_impact;
};

/* a kill as the adapter saw it */
struct combat_log_kill
{
	int killer;
	int victim;
	int friendly;
	/* the angle between the killer's aim and the line to the victim, in
	degrees (less than 0: not known) */
	float aim_error;
};

/* what the unit tells its adapter: a rule that fired (its line already
written), with its evidence */
struct combat_log_suspect
{
	int rule;
	int slot;
	int action;
	char evidence[COMBAT_LOG_EVIDENCE_SIZE];
};

/* where the lines go: one line (no newline) of length characters */
typedef void (*combat_log_sink)(void *context, char const *line, int length);
/* ... and the suspects */
typedef void (*combat_log_suspect_sink)(void *context, struct combat_log_suspect const *suspect);

/* ---------- prototypes */

/* the settings at their defaults: the log on, every rule's flag on with its
default threshold, every action none */
void combat_log_default_settings(struct combat_log_settings *settings);
void combat_log_configure(struct combat_log_settings const *settings);
struct combat_log_settings const *combat_log_settings_get(void);

/* where lines and suspects go (NULL: nowhere) */
void combat_log_set_sinks(combat_log_sink sink, combat_log_suspect_sink suspects, void *context);

/* the wall clock (seconds since 1970, UTC) and the game's tick, before the
calls of a frame */
void combat_log_set_time(long long now, long tick);

/* a game began on a map (its game type's name): everything forgotten, a
"game" line written */
void combat_log_game(char const *map, char const *game_type);
/* ... and ended: every player's minute written as it stands */
void combat_log_game_end(void);

/* a player in the game, as they are now (each frame, or when they change);
a new life (a new unit) starts their hits taken afresh */
void combat_log_player_seen(int slot, struct combat_log_player const *player, int new_life);
/* a slot no player has now */
void combat_log_player_gone(int slot);
/* a player's machine joined (its first player seen: a "join" line), their
name changed ("rename"), and they left ("leave", with their hit reports'
summary); slot is where the player is in this game (combat_log_player_seen
first), or less than 0 for one in no game now */
void combat_log_join(int slot, struct combat_log_player const *player);
void combat_log_rename(int slot, struct combat_log_player const *player, char const *old_name);
void combat_log_leave(int slot, struct combat_log_player const *player);
/* what the server refused of a machine this game, by kind (an "evidence"
line), at the game's end or as it leaves; why says which ("game_end",
"leave") */
void combat_log_evidence(int slot, int machine, char const *why, int kinds, char const *const *names,
	unsigned long const *counts);
/* a player's totals as they stand: the scoreboard line at the game's end */
void combat_log_score(int slot, struct combat_log_score const *score);
/* a client's hit report: whose (slot), from which machine, its damage's
tag, its target (a player's slot, less than 0 for none), taken or refused
(and why: the check's name), and its line of sight (less than 0 not looked
at, 0 blocked and refused, 1 blocked and taken, 2 clear) at a distance */
void combat_log_report(int slot, int machine, char const *damage_name, int target, int accepted, char const *refusal,
	int sight, float sight_distance);
/* where a living player aims: a direction (need not be whole) */
void combat_log_aim(int slot, float i, float j, float k);

/* a trigger fired the weapon (one pull; projectiles made) */
void combat_log_shot(int slot, struct combat_log_weapon const *weapon, int projectiles);
/* a hit */
void combat_log_hit(struct combat_log_hit const *hit);
/* a player killed (their killing blow came as a hit just before, if it
did); the "kill" line */
void combat_log_kill(struct combat_log_kill const *kill);
/* a machine's checks the server refused this game (host_evidence.h's
kind's name), as many more as since last told */
void combat_log_refused(int machine, char const *kind, unsigned long count);

/* each frame: each player's minute written once it is up */
void combat_log_update(void);

/* names, for the lines and the settings */
char const *combat_log_kind_name(int kind);
char const *combat_log_client_name(int client);
char const *combat_log_rule_name(int rule);
char const *combat_log_action_name(int action);

/* text as a JSON string, quotes and all, in out (size, with its end);
its length, or -1 if it does not fit */
int combat_log_json_string(char const *text, char *out, int size);

#endif
