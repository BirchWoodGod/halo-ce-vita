/*
NETWORK_GAME_MANAGER.H

header included in hcex build.
*/

#ifndef __NETWORK_GAME_MANAGER_H
#define __NETWORK_GAME_MANAGER_H
#pragma once

/* ---------- headers */

#include "game/game_engine.h"
#include "game/players.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct network_game;
struct network_machine;
struct network_player;

struct network_machine
{
	wchar_t name[32];
	char machine_index;
	byte __padding41[3];
};

struct network_game_map
{
	long version;
	char name[0x80];
};

struct network_game_local_data
{
	boolean game_objects_loaded;
	byte __padding431[3];
};

/* port: network_game's cooperative_flags */
enum
{
	/* the players pass through each other (Server Setup's PLAYER COLLISIONS:
	OFF, co-op's): network_coop_player_collisions */
	_network_game_cooperative_no_player_collisions_bit = 0,
	/* the players' hits do their AI allies no harm (OpenCE's network version
	33, its Server Setup's ALLY FRIENDLY FIRE: OFF): a host's rule alone, so
	a client takes the bit and does nothing with it; this build's hosts set
	it from network.coop_ally_friendly_fire (false) and honor it
	(game_engine_friendly_damage) */
	_network_game_cooperative_no_ally_damage_bit = 1,
	/* (bits 2 and 3 are OpenCE's: a dedicated host in co-op, 41, and its
	vehicle riding, 43, which this build neither sets nor plays) */
	/* enemy vehicle entry is on for this round (OpenCE's 45): a player may
	take an empty seat of a vehicle an opponent rides in. The host's round
	decision; a client plays by it, never by its own gametype
	(source/networking/opence_wire.h, OPENCE_WIRE_RULES). No host of ours
	sets it yet */
	_network_game_cooperative_enemy_vehicle_entry_bit = 4,
};

struct network_game
{
	wchar_t name[16];
	struct network_game_map map;
	struct game_variant variant;
	/* port: co-op's switches (_network_game_cooperative_*_bit), in a byte the
	Xbox's game left as padding, which builds before them send as 0 */
	byte cooperative_flags;
	char minimum_players;
	/* port: 128 does not fit a signed char */
	byte maximum_players;
	byte maximum_teams;
	short difficulty;
	short machine_count;
	/* port: the native builds' session limits, 128 machines and players
	(port/linux/include/halo_port_limits.h) */
	struct network_machine machines[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short player_count;
	struct network_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	short __unknown426;
	unsigned long random_seed;
	long number_of_games_played;
	/* port: the gametype's PC options (game_engine.h) */
	struct game_variant_options variant_options;
	struct network_game_local_data local_data;
};

/* ---------- prototypes/EXAMPLE.C */

void network_game_invalidate_player(
	struct network_player *player);
void network_game_end_and_load_ui(
	struct network_game *game);
void network_game_assign_players_to_team(
	struct network_game *game,
	char const *prefix);
boolean network_player_is_valid(
	struct network_player *player);
boolean network_game_add_machine(
	struct network_game *game,
	struct network_machine *machine);
boolean network_game_update_machine(
	struct network_game *game,
	struct network_machine *machine);
void xbox_set_machine_name(
	char const *machine_name);
void network_game_generate_local_machine_name(
	wchar_t *machine_name);
boolean network_game_spawn_player(
	struct network_player *player);
boolean network_game_player_is_valid(
	struct network_player *player,
	struct network_game *game);
void network_game_reset_for_next_round(
	struct network_game *game,
	boolean unload_game_objects);
boolean network_game_add_player(
	struct network_game *game,
	struct network_player *player);
boolean network_game_has_free_player_slot(
	struct network_game *game);
void network_game_invalidate_machine(
	struct network_game *game,
	word machine_index);
void network_game_invalidate(
	struct network_game *game);
boolean network_game_update_player(
	struct network_game *game,
	struct network_player *player);
boolean network_game_remove_player(
	struct network_game *game,
	struct network_player *player);
boolean network_game_remove_machine(
	struct network_game *game,
	struct network_machine *machine);
boolean network_game_create_game_objects(
	struct network_game *game);

/* ---------- globals */

/* ---------- public code */

#ifdef HALO_BIG_ENDIAN
/* port: a big-endian console: the game settings record goes in pieces of
its raw bytes (message_server_game_settings_update), little-endian as the
PCs and the original Xbox lay it out. Between this machine's byte order and
the wire's; to_host: from the wire's (the variant's game type, which its
rules' layout depends on, read after or before it is turned) */
void network_game_byte_swap(struct network_game *game, boolean to_host);
void game_variant_byte_swap(struct game_variant *variant, boolean to_host);
#endif

#endif // __NETWORK_GAME_MANAGER_H
