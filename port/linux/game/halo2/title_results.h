/*
TITLE_RESULTS.H

A Halo 2 or Halo 3 game's full results, as its host sends them to Delta
when the game ends (POST /v1/title_results, docs/delta/title-results.md):
everything the original game sent to its stats services - the game, its
variant and teams, each player's statistics, medals, weapons and who they
killed, and the game's kills and objective holders with where they were.
The services keep all of it, even what no page reads yet.

title_results.c writes the document from the plain records below, with no
game in it, so the host tests build it alone (tools/test_title_results.py).
title_results_game.c fills them from the game: Halo 1's events (game_events.c)
call it at each blow, shot and death, and the game's own records (Halo 2's
h2_medals.c, Halo 3's h3_medals.c) give the medals. Halo 1 sends none.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef TITLE_RESULTS_H
#define TITLE_RESULTS_H

#include <stddef.h>
#include <stdint.h>

/* the document's version (docs/delta/registry.json "title_results") */
#define TITLE_RESULTS_VERSION 1

enum
{
#if defined(HALO_VITA)
	/* (the Vita: the players a game of its holds at once, 16, and their
	machines; 32 slots made the record of a game it hosts 175 KB larger. A
	game whose players left and others came after the 16th has the later
	ones' rows left out, as past the 32nd on a PC) */
	TITLE_RESULTS_PLAYERS = 16,
	TITLE_RESULTS_TEAMS = 16,
	TITLE_RESULTS_MACHINES = 17,
#else
	TITLE_RESULTS_PLAYERS = 32,
	TITLE_RESULTS_TEAMS = 16,
	TITLE_RESULTS_MACHINES = 32,
#endif
	TITLE_RESULTS_WEAPONS = 24,
	TITLE_RESULTS_STATISTICS = 64,
	TITLE_RESULTS_MEDALS = 64,
	TITLE_RESULTS_EVENTS = 4000,
	/* sampled positions kept: past it, every other one of each
	player's goes and the interval doubles */
	TITLE_RESULTS_POSITIONS = 16000,
	TITLE_RESULTS_KEY = 64,
	TITLE_RESULTS_NAME = 48,
	TITLE_RESULTS_TEXT = 96,
	/* a network's domain (networks.h's NETWORKS_DOMAIN_SIZE) */
	TITLE_RESULTS_HOME = 254,
};

enum
{
	TITLE_RESULTS_EVENT_KILL = 1,
	TITLE_RESULTS_EVENT_HOLDER,
	TITLE_RESULTS_EVENT_FLAG_SCORE,
};

/* an objective an event is of (Halo 2's order: flag, bomb, ball, hill) */
enum
{
	TITLE_RESULTS_OBJECTIVE_NONE = 0,
	TITLE_RESULTS_OBJECTIVE_FLAG,
	TITLE_RESULTS_OBJECTIVE_BOMB,
	TITLE_RESULTS_OBJECTIVE_BALL,
	TITLE_RESULTS_OBJECTIVE_HILL,
	/* (Halo 3's: its VIP and its juggernaut) */
	TITLE_RESULTS_OBJECTIVE_VIP,
	TITLE_RESULTS_OBJECTIVE_JUGGERNAUT,
};

/* a kill event's marks */
enum
{
	TITLE_RESULTS_KILL_HEADSHOT = 1 << 0,
	TITLE_RESULTS_KILL_BETRAYAL = 1 << 1,
	TITLE_RESULTS_KILL_SUICIDE = 1 << 2,
	TITLE_RESULTS_KILL_KILLER_POSITION = 1 << 3,
	TITLE_RESULTS_KILL_VICTIM_POSITION = 1 << 4,
};

/* a weapon's (the damage's tag folder, as Halo 1's events name it): the
original's damage categories' seven counts, and Halo 3's damage reporting
type of its tags (-1: none) */
struct title_results_weapon
{
	char key[TITLE_RESULTS_KEY];
	uint32_t kills, deaths, betrayals, suicides, headshots, shots_fired, shots_hit;
	int damage_type;
};

/* a counted thing by its key ("kills", "multiple_kill_2") */
struct title_results_count
{
	char key[TITLE_RESULTS_KEY];
	long value;
};

struct title_results_player
{
	int used;
	char name[TITLE_RESULTS_NAME]; /* UTF-8 */
	int team; /* -1 none */
	int bot;
	int quit;
	int machine; /* -1 unknown */
	/* (Halo 3's) the domain of the network that vouches for the player: the
	one whose root key signed the issuer certificate of the card the host
	checked ("": no card; not written) */
	char home[TITLE_RESULTS_HOME];
	int color; /* the armor's (0-17), -1 none */
	int place; /* 0 first */
	long score;
	long kills, deaths, assists, betrayals, suicides;
	/* seconds since the game's start: joined, and left (-1: still in) */
	long joined, left;
	int statistic_count;
	struct title_results_count statistics[TITLE_RESULTS_STATISTICS];
	int medal_count;
	struct title_results_count medals[TITLE_RESULTS_MEDALS];
	/* (Halo 3's) the medals by the original's slots (none: not written) */
	int medal_slot_count;
	struct title_results_count medal_slots[TITLE_RESULTS_MEDALS];
	int weapon_count;
	struct title_results_weapon weapons[TITLE_RESULTS_WEAPONS];
	/* versus[j]: kills of the player at index j (the document's slots);
	their deaths to j are j's versus[this] */
	uint16_t versus[TITLE_RESULTS_PLAYERS];
};

struct title_results_team
{
	int used;
	int team;
	int place;
	long score;
	long kills, deaths, assists, betrayals, suicides;
};

struct title_results_machine
{
	int used;
	int index;
	int host;
	int initial_host;
	int connected;
	int bot;
};

struct title_results_event
{
	int kind;
	float seconds;
	int player, other; /* the document's slots, -1 none */
	float position[3], other_position[3];
	int marks;
	int objective;
	int weapon; /* a kill's: an index into title_results_game.weapon_keys, -1 none */
};

/* where a living player stood, sampled for heatmaps */
struct title_results_position
{
	float seconds;
	int player; /* the document's slot */
	float position[3];
};

/* a variant's setting (its name, its value) */
struct title_results_setting
{
	char key[TITLE_RESULTS_KEY];
	long value;
};

struct title_results_game
{
	char const *title; /* "halo2", "halo3" */
	char id[40];
	char invite[72];
	char map[TITLE_RESULTS_TEXT];
	char scenario[256];
	char gametype[TITLE_RESULTS_TEXT];
	char playlist[TITLE_RESULTS_TEXT];
	char server_name[TITLE_RESULTS_TEXT];
	char build[TITLE_RESULTS_TEXT];
	char platform[TITLE_RESULTS_TEXT];
	char end_reason[16];
	int engine;
	int teams;
	int bots;
	long started, ended; /* unix */
	int setting_count;
	struct title_results_setting settings[48];
	int team_count;
	struct title_results_team team_rows[TITLE_RESULTS_TEAMS];
	int machine_count;
	struct title_results_machine machines[TITLE_RESULTS_MACHINES];
	int player_count;
	struct title_results_player players[TITLE_RESULTS_PLAYERS];
	/* the events' weapons by key (a kill's weapon is an index here) */
	int weapon_key_count;
	char weapon_keys[128][TITLE_RESULTS_KEY];
	int event_count;
	long events_dropped;
	struct title_results_event events[TITLE_RESULTS_EVENTS];
	/* each living player's position every positions_seconds (the
	interval at the end: it doubles each time the room fills); none: no
	"positions" member */
	int positions_seconds;
	int position_count;
	long positions_dropped;
	struct title_results_position positions[TITLE_RESULTS_POSITIONS];
};

/* (title_results.c) the document as JSON, malloc'd and terminated, its
length in *length; NULL out of memory */
char *title_results_json(struct title_results_game const *game, size_t *length);
/* a copy's own result of the game (title-results.md, "Each copy's own
result"): the scoreboard as this copy saw it, its own players (local, of
local_count slots of game's players) marked, for the services' agreement
check against the host's document. No statistics, events or machines.
Malloc'd and terminated as title_results_json's */
char *title_results_own_json(struct title_results_game const *game, int const *local, int local_count, size_t *length);
/* the document let go, with the allocator title_results.c was built with
(the game's, in the game; the C library's, in the host test) */
void title_results_free(char *json);
/* helpers for the collector: a count added to a list (a key seen again adds
to it), a weapon found or made by key (NULL: the list full), an event's
weapon key's index (-1: full) */
void title_results_count_add(struct title_results_count *counts, int *count, int room, char const *key, long value);
struct title_results_weapon *title_results_weapon_of(struct title_results_player *player, char const *key);
int title_results_weapon_key(struct title_results_game *game, char const *key);
/* an event added (dropped and counted past TITLE_RESULTS_EVENTS) */
struct title_results_event *title_results_event_add(struct title_results_game *game);
/* a sampled position added; with the room full, every other one of each
player's is dropped first (counted) and positions_seconds doubles */
void title_results_position_add(struct title_results_game *game, float seconds, int player, float const *position);

/* ---------- title_results_game.c: the game's side (a host's, Ark titles) */

/* game_events.c's hooks: a blow (killing: the last), a trigger's shots, a
death; and each frame */
void title_results_damage(long object_index, long definition_index, long owner_player_index, long owner_object_index,
	int headshot, int killing);
void title_results_shots(long owner_object_index, long weapon_definition_index, short count);
void title_results_player_killed(long killing_player_index, long dead_player_index, int friendly_fire);
void title_results_update(void);

#endif
