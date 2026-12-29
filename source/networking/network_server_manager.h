/*
NETWORK_SERVER_MANAGER.H

header included in hcex build.
*/

#ifndef __NETWORK_SERVER_MANAGER_H
#define __NETWORK_SERVER_MANAGER_H
#pragma once

/* ---------- headers */

#include "cseries.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes/NETWORK_SERVER_MANAGER.C */

/* port: whether the host's game is being played (not its lobby) */
boolean network_game_server_playing(
	struct network_game_server *server);

struct network_game_server;
struct game_variant;

struct network_game_server *network_game_server_create(
	void);
/* port: the port the server made last listens on: the game's own, or for a
split-screen game whose port another copy of the game holds, another */
word network_game_server_local_port(
	void);
void network_game_server_dispose(
	struct network_game_server *server);
boolean network_game_server_idle(
	struct network_game_server *server);
void network_game_server_open_game(
	struct network_game_server *server);
void network_game_server_switch_to_postgame(
	struct network_game_server *server);
boolean network_game_server_graceful_shutdown(
	struct network_game_server *server);
boolean network_game_server_reset_to_pregame(
	struct network_game_server *server);
void network_game_server_pause_countdown(
	struct network_game_server *server,
	boolean pause_countdown);
/* port: drop the joins a finished game left waiting, so the next one
starts with none (network_test.c's host) */
void network_game_server_port_clear_queued_players(
	struct network_game_server *server);
void network_game_generate_join_game_token(
	byte *join_token);
void network_game_server_kick_machine(
	long machine_index,
	boolean kept_out);
/* port: the dedicated server's kick and ban (port/common/server/host/server_commands.c):
the client machine at the index refused with the rejection code and
dropped, not kept out after (a ban is bans.txt's, which every join is
checked against); FALSE if it is none that joined */
/* port: the rejection code of the last machine
network_game_server_accept_client_machine_into_game refused */
short network_game_server_last_refusal_code(
	void);
boolean network_game_server_drop_machine(
	long machine_index,
	short rejection_code);
/* the host's ban command (console.c, hs.c) */
enum
{
	NETWORK_GAME_SERVER_NAME_TEXT_SIZE = 16,
};
/* port: the PC menus' server settings: the game's name (empty: the
machine's) and the most players (0: every player the build holds), for
every game the server sets up */
void network_game_server_port_set_settings(
	wchar_t const *name,
	long maximum_players);
/* port: a co-op level was won (main.c). Ends the round for everyone as in
multiplayer; the next round is on next_map (NULL repeats the level). */
void network_game_server_port_cooperative_won(
	char const *next_map);
/* port: the co-op host's RESTART LEVEL: as a won level's round end, the
next round on the same level; nothing unless the game is on */
void network_game_server_port_cooperative_restart(
	void);
/* port: co-op server settings: the difficulty, sent to clients, and the
most players a co-op game starts with (Server Setup sets its own) */
void network_game_server_port_set_cooperative(
	struct network_game_server *server,
	short difficulty);
/* port: a campaign level chosen for co-op: the level, its difficulty and
co-op's gametype, together; or nothing yet, while the host is asked about
a move to or from an MCC map (its yes applies all of it). FALSE when the
level was refused. */
boolean network_game_server_port_change_cooperative_level(
	struct network_game_server *server,
	char const *map_name,
	short difficulty);
/* port: co-op's friendly fire between its players (a _friendly_fire_ mode:
Server Setup's FRIENDLY FIRE), kept for the levels after */
void network_game_server_port_set_cooperative_friendly_fire(
	short friendly_fire);
/* port: whether co-op's players collide with each other (Server Setup's
PLAYER COLLISIONS), kept for the levels after */
void network_game_server_port_set_cooperative_player_collisions(
	boolean player_collisions);
/* port: whether co-op's players' hits harm their AI allies (OpenCE's
version 33, Server Setup's ALLY FRIENDLY FIRE; network.coop_ally_friendly_fire),
kept for the levels after */
void network_game_server_port_set_cooperative_ally_damage(
	boolean ally_damage);
boolean network_game_server_ban_player(
	char const *text);
/* port: the host's kick command: as the ban command, but nothing kept (no
bans.txt line, the address not kept out): the player may join again at once */
boolean network_game_server_kick_player(
	char const *text);
/* port: the host's kick and ban from its Moderation screen
(port/linux/game/moderation_screen.c): another machine joined to the game,
never the host's own; the kick lets it join again at once, the ban is
bans.txt's line (minutes 0: for ever) as the commands' are; the reason may
be NULL or empty. FALSE if the machine is not one to drop */
boolean network_game_server_host_kick_machine(
	long machine_index,
	char const *reason);
boolean network_game_server_host_ban_machine(
	long machine_index,
	long minutes,
	char const *reason);
short network_game_server_matching_player_names(
	char const *text,
	char (*names)[NETWORK_GAME_SERVER_NAME_TEXT_SIZE],
	short maximum_count);
unsigned long network_game_server_machine_address(
	long machine_index);
char const *network_game_server_machine_hardware_id(
	long machine_index);
void network_game_server_update_ticks(
	struct network_game_server *server,
	short tick_count);
/* port: a dedicated server's Custom Edition client as a machine of the game
of its own, with no connection (network_server_manager.c, "virtual
machines"; port/common/server/host/server_ce.c): added (its index, NONE if none), its
player added, removed, and whether a machine is one */
long network_game_server_port_add_virtual_machine(
	wchar_t const *name,
	unsigned long address);
boolean network_game_server_port_add_virtual_player(
	long machine_index,
	wchar_t const *name,
	short primary_color_index);
void network_game_server_port_remove_virtual_machine(
	long machine_index);
boolean network_game_server_port_alone(
	void);
boolean network_game_server_port_machine_is_virtual(
	long machine_index);
/* port: the machines in the game (the test host's lobby: network_test.c) */
long network_game_server_machine_count(struct network_game_server *server);
/* port: how many machines in the game hosted here lack a Delta capability
(0 when no game is hosted here) */
long network_game_server_machines_lacking(short capability);
/* port: a dedicated server's playlist was read (MCC maps' games at the MCC number) */
void network_game_server_mcc_playlist_changed(void);
boolean network_game_server_change_map_name(
	struct network_game_server *server,
	char const *map_name);
void network_game_server_change_game_variant(
	struct network_game_server *server,
	struct game_variant *variant);

/* ---------- globals */

/* ---------- public code */

#endif // __NETWORK_SERVER_MANAGER_H
