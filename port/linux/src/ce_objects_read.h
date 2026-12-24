/*
CE_OBJECTS_READ.H

A Custom Edition 1.0.10 server's object and player deltas, read into plain
numbers in the ranges our game takes (ce_objects_read.c), for the game's
side (port/linux/game/ce_objects.c), which makes, moves and deletes the
objects. Pure: no game state, so it is tested and fuzzed on its own
(port/linux/tests/ce_objects_read_test.c, ce_objects_read_fuzz.c).

What a server sends is anyone's. Here:
  - an object's number is 1 to 511 (0 is none), a player's 0 to 31;
  - a place is finite and within the world (5000 units on each axis), a
    velocity finite, a direction a unit vector (else not had);
  - a team is under 16 (0xffff: none), a color 0 to 1 (else white);
  - grenades 0 to 7 of each kind, body vitality 0 to 1, shield 0 to 3;
  - a weapon index 0 to 3 and a grenade index 0 or 1, anything else none
    (so a bad one can't stay in a player's action);
  - a magazine's rounds 0 to 65535 (the game clamps them to its weapon).
A new object that breaks a rule is refused whole; an update's or an
action's field that breaks one is left out (not had), the rest taken.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_OBJECTS_READ_H
#define CE_OBJECTS_READ_H

#include "ce_deltas.h"

enum
{
	/* the server's object numbers: 9 bits, 0 none */
	CE_OBJECTS_NUMBERS = 512,
	/* its player numbers: 5 bits */
	CE_OBJECTS_PLAYERS = 32,
	CE_OBJECTS_TEAMS = 16,

	/* the delta types read here */
	CE_OBJECTS_DELETION = 0,
	CE_OBJECTS_PROJECTILE_UPDATE = 1,
	CE_OBJECTS_EQUIPMENT_UPDATE = 2,
	CE_OBJECTS_WEAPON_UPDATE = 3,
	CE_OBJECTS_BIPED_UPDATE = 4,
	CE_OBJECTS_VEHICLE_UPDATE = 5,
	CE_OBJECTS_VEHICLE_NEW = 28,
	CE_OBJECTS_BIPED_NEW = 29,
	CE_OBJECTS_PROJECTILE_NEW = 30,
	CE_OBJECTS_EQUIPMENT_NEW = 31,
	CE_OBJECTS_WEAPON_NEW = 32,
	CE_OBJECTS_PLAYER_CREATE = 7,
	CE_OBJECTS_PLAYER_SPAWN = 8,
	CE_OBJECTS_REMOTE_POSITION = 39,
	CE_OBJECTS_REMOTE_VEHICLE = 40,
	/* a roster's slots */
	CE_OBJECTS_SLOTS = 16,
	/* a unit's weapons, and a vehicle's seats, at most */
	CE_OBJECTS_WEAPONS = 4,
	CE_OBJECTS_SEATS = 64,
	CE_OBJECTS_REMOTE_ACTION = 37,
	CE_OBJECTS_SUPER_REMOTE_ACTION = 38,
	CE_OBJECTS_REMOTE_TOTAL_BIPED = 41,
	CE_OBJECTS_REMOTE_TOTAL_VEHICLE = 42,
	CE_OBJECTS_NETGAME_EQUIPMENT_NEW = 47,
};

/* the world's bound on each axis (the wire's own range) */
#define CE_OBJECTS_WORLD 5000.0f

/* a new object (28 to 32, 47) */
struct ce_object_new
{
	int type;
	/* its tag (checked against the map's tags by the game) */
	unsigned int definition;
	/* 1 to 511 */
	int number;
	/* 0 to 15, or -1: none */
	int owner_team;
	/* 0 to 31, or -1: none */
	int owner_player;
	/* (a held weapon has none: have_position 0) */
	int have_position;
	float position[3];
	/* unit vectors, or not had */
	int have_forward, have_up;
	float forward[3], up[3];
	int have_velocity, have_angular_velocity;
	float velocity[3], angular_velocity[3];
	/* a biped's: its four change colors (0 to 1 each) */
	int have_colors;
	float colors[12];
	/* a biped's: grenades by kind (0 to 7), vitality (body 0 to 1, shield 0
	to 3) */
	int have_grenades, have_body, have_shield;
	int grenades[2];
	float body, shield;
	/* a weapon's: each magazine's rounds, and its age (0 to 1) */
	int have_total[2], have_loaded[2], have_age;
	int total[2], loaded[2];
	float age;
	/* a netgame item's: its place on the map (an index of the scenario's
	netgame equipment, 0 to 65535: the game checks it against the map) */
	int netgame_item;
};

/* an object's update (1 to 5); positions sent as an offset are added to
last (the object's place now) */
struct ce_object_update
{
	int type;
	int number;
	int have_position, have_velocity, have_angular_velocity, have_forward, have_up;
	float position[3], velocity[3], angular_velocity[3], forward[3], up[3];
	/* a vehicle's */
	int have_at_rest, at_rest;
	/* a weapon's */
	int have_total[2], have_age;
	int total[2];
	float age;
	/* a biped's */
	int have_grenades, have_body, have_shield;
	int grenades[2];
	float body, shield;
};

/* a player's action, as the remote player deltas keep it (a partial one's
fields not sent stay as they were) */
struct ce_remote_action
{
	/* the unit's control flags (the 15 bits; those the wire doesn't carry
	clear) */
	unsigned int control_flags;
	/* radians: yaw 0 to 2 pi, pitch -pi/2 to pi/2 */
	float yaw, pitch;
	/* -1 to 1 */
	float forward, left;
	int primary_trigger;
	/* 0 to 3, or -1: none */
	int weapon;
	/* 0 or 1, or -1: none */
	int grenade;
};

/* a new object: 1 and out filled, or 0 (refused) */
int ce_object_new_read(const struct ce_delta *delta, struct ce_object_new *out);
/* an update: 1 and out filled (with what was sent and in range), or 0 (not
an update, or no object number) */
int ce_object_update_read(const struct ce_delta *delta, const float last[3], struct ce_object_update *out);
/* a deletion's object number (1 to 511), or 0 */
int ce_object_deletion_read(const struct ce_delta *delta);
/* a remote player's action (37, 38, 41, 42) onto action: its player's
number (0 to 31), or -1 (not one, or no player) */
int ce_remote_action_read(const struct ce_delta *delta, struct ce_remote_action *action);
/* a fresh action: nothing pressed, no choices */
void ce_remote_action_reset(struct ce_remote_action *action);

/* a player's actions as the retail 1.0.10 client takes them (37, 38, 41,
42 alike): a whole update ("stateless") is the player's baseline, with the
baseline id (one bit) it carries; a partial one ("incremental") is that
baseline with the fields it sends, the rest the baseline's (never the last
update's), and is thrown away when it names another baseline id or an
update not 1 to 31 ahead of the last taken. The first update only sets
where the numbers start (retail queues no action from it) */
struct ce_remote_player
{
	struct ce_remote_action baseline;
	/* the baseline's id (-1: none yet), the last update taken (-1: none) */
	int baseline_id;
	int last_update;
	/* the newest action taken */
	struct ce_remote_action action;
};

void ce_remote_player_reset(struct ce_remote_player *player);

/* a player made (7): its number on the wire for a roster slot */
struct ce_player_create
{
	/* 0 to 15 */
	int slot;
	/* 0 to 31 */
	int number;
	/* 0 to 15, or -1: none */
	int team;
	/* the server's handle for the player (a HUD message names players by
	it), or 0: none */
	unsigned int handle;
};

/* a player's spawn (8): its biped, its seat and its weapons */
struct ce_player_spawn_read
{
	/* 0 to 31 */
	int number;
	/* the biped: 1 to 511 */
	int biped;
	/* the vehicle it spawns in (1 to 511) and its seat (0 to 63), or 0
	and -1: none */
	int vehicle;
	int seat;
	/* each weapon slot's weapon (1 to 511), or 0: none */
	int weapons[CE_OBJECTS_WEAPONS];
	/* the weapon held: 0 to 3, or -1: the unit's own choice */
	int weapon;
};

/* a remote player's place (39 to 42): its unit's position, or its
vehicle's motion */
struct ce_remote_place
{
	/* 0 to 31 */
	int number;
	/* the vehicle (1 to 511), or 0: on foot */
	int vehicle;
	/* within the world */
	float position[3];
	/* a vehicle's: finite velocities, unit directions, each or not had */
	int have_velocity, have_angular_velocity, have_forward, have_up;
	float velocity[3], angular_velocity[3], forward[3], up[3];
};

/* a player made: 1 and out filled, or 0 (a slot or number out of range) */
int ce_player_create_read(const struct ce_delta *delta, struct ce_player_create *out);
/* a spawn: 1 and out filled, or 0 (no player, or no biped) */
int ce_player_spawn_read(const struct ce_delta *delta, struct ce_player_spawn_read *out);
/* a remote place's vehicle (40, 42): its number (1 to 511), or 0 (on foot,
or none) */
int ce_remote_place_vehicle(const struct ce_delta *delta);
/* a remote place: last is where the unit (or the vehicle,
ce_remote_place_vehicle) is now, for a position sent as an offset. 1 and
out filled, or 0 (not one, no player, no vehicle where one is named, or
no place within the world) */
int ce_remote_place_read(const struct ce_delta *delta, const float last[3], struct ce_remote_place *out);
/* a remote player's action update taken into players (indexed by the
player's number, CE_OBJECTS_PLAYERS of them): its number (0 to 31), the
action in players[number].action; or -1 (not one, no player, or thrown
away as the retail client throws it away) */
int ce_remote_action_take(struct ce_remote_player *players, const struct ce_delta *delta);

#endif
