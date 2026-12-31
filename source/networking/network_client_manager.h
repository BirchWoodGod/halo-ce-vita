/*
NETWORK_CLIENT_MANAGER.H

header included in hcex build.
*/

#ifndef __NETWORK_CLIENT_MANAGER_H
#define __NETWORK_CLIENT_MANAGER_H
#pragma once

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct network_advertised_game;
struct network_connection;
struct network_game;
struct network_game_client;
struct network_join_parameters;
struct network_machine;
struct network_player;
struct transport_address;
struct message_server_game_advertise;
struct message_server_machine_accepted;
struct message_server_game_update;

/* ---------- prototypes/NETWORK_CLIENT_MANAGER.C */

void network_game_client_dispose(
	struct network_game_client *client);
void network_game_client_keep_alive(
	struct network_game_client *client);
short network_game_client_get_state(
	struct network_game_client *client,
	short *state_data);
boolean network_game_client_join_first_available_game(
	void);
boolean network_game_client_split_teams(void);
boolean network_game_client_set_team(
	char team_index);
/* whether the advertised game's host has this machine's network version
(else the player is told, and it is not to be joined) */
/* port: whether the advertised game is under way, not in its lobby */
boolean network_game_client_advertised_game_in_progress(
	struct network_game_client *client,
	struct network_advertised_game const *game);
/* port: whether the advertised game is of this copy's title (titles.h): the
System Link lists show those alone */
boolean network_game_client_advertised_game_own_title(
	struct network_game_client *client,
	struct network_advertised_game const *game);
boolean network_game_client_advertised_game_compatible(
	struct network_game_client *client,
	struct network_advertised_game const *game,
	boolean tell);
/* port: why network_game_client_advertised_game_compatible last refused a
game, one short line ("" before any refusal): what a console's Online Games
screen shows the player */
char const *network_game_client_refusal(void);
#ifdef HALO_GAME_BROWSER
/* the advertisement of the game an invite's host advertises (the game
list's probe, port/common/server/host/probe.c) */
struct network_invite_advertisement
{
	/* (NETWORK_GAME_NAME_LENGTH's 16) */
	wchar_t game_name[16];
	char map_name[0x80];
	short engine_type;
	short player_count;
	short maximum_player_count;
	boolean open;
	boolean has_teams;
	unsigned short network_version;
	boolean compatible;
	/* the machines in it, the score to win, and whether it is under way
	(not in its lobby) */
	short machine_count;
	short score_limit;
	boolean in_progress;
	/* its map's version (a Halo PC map's header checksum, which the host
	advertises: cache_files_map_version; 0 for the Xbox's maps) */
	unsigned long map_version;
};

/* the host of the game last joined, by its identifier (its XNADDR's abEnet,
as an invite's first 12 hex digits name it), into text (13 bytes): what
network_game_client_join_invite_host joins it again by */
void network_game_client_joined_host_identifier(
	char *text,
	long size);
/* the address (IPv4, first byte highest; 0 for none) and port the game
last joined was joined at: an invite's tunnel's address for an internet
play host's, the host's own for one joined by its address
(browser_client_report's key of a game joined without an invite) */
void network_game_client_joined_host_address(
	unsigned long *address,
	unsigned short *port);
/* 1: the game the invite's host advertises through the tunnel, written to
advertisement; 0: not advertised yet; -1: not an invite */
long network_game_client_invite_host_advertisement(
	char const *invite,
	struct network_invite_advertisement *advertisement);
/* the roster preview of the game under way the invite's host advertises,
from the host (an OpenCE host of 46, or one of ours, that says it answers
previews): asked for while this is called each frame, written to roster;
FALSE while none is known (opence_wire.h) */
struct opence_wire_preview_roster;
boolean network_game_client_invite_host_preview(
	char const *invite,
	struct opence_wire_preview_roster *roster);
/* ... of the first game heard (the network test's) */
boolean network_game_client_first_game_preview(
	struct opence_wire_preview_roster *roster);
/* a game of the game list (network.browser_url) picked: joins its invite,
TRUE; FALSE for any other game (network_client_manager.c) */
boolean network_game_client_browser_join(
	struct network_game_client *client,
	void const *game);
#endif
#ifdef HALO_GAME_BROWSER
/* port: Direct IP (port/linux/game/direct_join.c): the game of the host at
address (first byte highest), joined as the system link list joins it once
its advertisement is heard, else, with direct, the host at that address and
port without it; TRUE once the join is under way */
boolean network_game_client_join_address(
	unsigned long address,
	word port,
	boolean direct);
/* ... whether that host's advertisement was heard */
boolean network_game_client_address_advertised(
	unsigned long address);
/* ... the system link search also sent there (address 0: nowhere) */
void network_game_client_search_address(
	unsigned long address,
	word port);
/* ... where the advertisement about to be taken came from */
void network_game_client_note_advertisement_source(
	struct transport_address const *source_address);
#endif
boolean network_game_client_initiate_join_game(
	struct network_game_client *client,
	struct network_advertised_game *game,
	struct network_join_parameters *join_parameters,
	struct transport_address *address);
boolean network_game_client_set_machine(
	struct network_game_client *client,
	struct network_machine *machine);
struct network_machine *network_game_client_get_machine(
	struct network_game_client *client);
short network_game_client_get_machine_index(
	struct network_game_client *client);
/* port: the joined game's host's network version (0xFFFF: not known) */
unsigned int network_game_client_host_network_version(
	void);
/* port: ... where it was not known, the version it showed it is at least */
void network_game_client_note_host_network_version(
	unsigned int version);
boolean network_game_client_advertised_game_is_valid(
	struct network_advertised_game *advertised_game);
struct network_advertised_game *network_game_client_get_available_games(
	struct network_game_client *client);
short network_game_client_get_error(
	struct network_game_client *client);
short network_game_client_get_seconds_to_game_start(
	struct network_game_client *client);
boolean network_game_client_write(
	struct network_connection *connection,
	word *message,
	word message_size,
	struct transport_address *address,
	boolean reliable);
boolean network_game_client_idle(
	struct network_game_client *client);
boolean network_game_client_add_player(
	struct network_game_client *client,
	short local_player_index);
/* port: a player of this machine's that no profile of its own names (the
dedicated server's Custom Edition players: port/common/server/host/server_ce.c), asked
for as network_game_client_add_player asks */
boolean network_game_client_add_named_player(
	struct network_game_client *client,
	short local_player_index,
	wchar_t const *name,
	short primary_color_index);
boolean network_game_client_address_matches_server(
	struct network_game_client *client,
	struct transport_address *address);
void network_game_client_new_advertised_game(
	struct network_game_client *client,
	struct message_server_game_advertise *message_packet);
void network_game_client_ponged(
	struct network_game_client *client,
	struct transport_address *source_address,
	long timestamp);
void network_game_client_accepted_into_game(
	struct network_game_client *client,
	struct transport_address *source_address,
	struct message_server_machine_accepted *message_packet);
void network_game_client_rejected_by_game(
	struct network_game_client *client,
	struct transport_address *source_address,
	word rejection_code);
boolean network_game_client_game_settings_updated(
	struct network_game_client *client,
	struct network_game *message_packet);
void network_game_client_countdown_timer_update(
	struct network_game_client *client,
	short seconds_to_game_start);
boolean network_game_client_game_has_started(
	struct network_game_client *client);
void network_game_client_game_shutdown(
	struct network_game_client *client);
boolean network_game_client_handle_game_update(
	struct network_game_client *client,
	struct message_server_game_update *game_update);
boolean network_game_client_add_player_to_game(
	struct network_game_client *client,
	struct network_player *player);
boolean network_game_client_remove_player(
	struct network_game_client *client,
	struct network_player *player,
	long reason);
boolean network_game_client_update_local_player_data(
	struct network_game_client *client,
	struct network_player *player);
boolean network_game_client_request_remove_player(
	struct network_game_client *client,
	struct network_player *player);
boolean network_game_client_request_start_time_change(
	struct network_game_client *client,
	short request_type);
void network_game_client_switch_to_postgame(
	struct network_game_client *client);
boolean network_game_client_switch_to_pregame(
	struct network_game_client *client);
void network_game_client_reset(
	struct network_game_client *client,
	boolean teardown_connection);
struct network_game_client *network_game_client_create(
	void);
struct network_connection *network_game_client_get_connection(
	struct network_game_client *client);
void network_game_client_get_remote_server_address(
	struct network_game_client *client,
	struct transport_address *address);
struct network_game *network_game_client_get_game(
	struct network_game_client *client);
boolean network_game_client_server_has_started_game(
	struct network_game_client *client);
long network_game_client_get_next_update_number(
	struct network_game_client *client);
long unstrip_player_index(
	long player_index);
/* port: whether a host's map name (ending within size bytes) is one the
game takes: any map file name Halo PC takes, no path out of the maps folder */
boolean network_game_client_map_name_is_valid(
	char const *map_name,
	long size);
/* port: while this machine plays in a host's game, milliseconds since the
host was last heard; NONE otherwise (the ping meter, latency_meter.c) */
long network_game_client_silent_milliseconds(
	void);
/* port: whether the game just left was a Delta match's, closed by its server
after the game (taken once): its end, said by no error (main.c) */
boolean network_game_client_match_end_take(
	void);

/* ---------- globals */

extern boolean allow_out_of_sync;
/* the host's game time when it told this client to start a game in progress,
16 bits of it (network_client_message_handler.c sets it) */
extern long network_game_client_late_join_time;
extern boolean network_game_client_dont_use_directly_in_use;
extern struct network_game_client network_game_client_dont_use_directly;

/* ---------- public code */

#endif // __NETWORK_CLIENT_MANAGER_H
