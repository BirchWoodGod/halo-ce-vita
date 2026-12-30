/*
CE_SESSION.C

Our client in a game on a Halo Custom Edition 1.0.10 server (ce_session.h).

The join (port/linux/src/ce_join.c) runs over a UDP socket of its own,
pumped each frame (ce_session_update). Its game settings become our
network game (ce_session_game): the map (a Custom Edition map, name@ce,
the same file the server plays: its checksum answers the server's
challenge), the game type and its options, and the roster, each player at
its slot. When the server begins the game, the map is loaded and the game
starts as a network client's does (network_game_create_game_objects), with
the game's connection a network client's, so this machine places no
players, items or AI of its own: the host's stream brings them. The
game's own network client is not used (ce_session_active keeps its frame
from taking the connection back, and our own netcode's sends off).

What the server says in the game is read (port/linux/src/ce_reader.c):
this step shows chat lines and the message of the day.

Our player's input goes to the server each game tick (ce_session_tick:
port/linux/src/ce_input.c's client updates, one at most a tick), and each
update sent is kept with our biped's state as it began
(port/linux/src/ce_correction.c). The server's word on where our player is
(35, 36 in a vehicle) puts the biped there and runs the updates since
again (ce_replay.c), as the retail client does: at most one replay a frame
(the newest word), never more than CE_REPLAY_TICKS ticks, and never from
inside a game tick, so a replay sends nothing. What we send is our
player's wishes only: a correction never changes them.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../include/halo_port_features.h"

#include "cseries.h"
#include "ce_session.h"

#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)

#include "chat.h"
#include "script_rcon.h"
#include "ce_game.h"
#include "ce_objects.h"
#include "ce_replay.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/local_players.h"
#include "game/players.h"
#include "interface/terminal.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "saved games/player_profile.h"
#include "saved games/saved_game_files.h"
#include "networking/network_client_manager.h"
#include "networking/network_game_manager.h"
#include "game/player_queues_new.h"
#include "../src/ce_correction.h"
#include "../src/ce_input.h"
#include "../src/ce_join.h"
#include "../src/ce_map_checksum.h"
#include "../src/ce_reader.h"
#include "../src/ce_settings.h"
#include "../src/port_config.h"
#include "../src/posix.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* the install's number is kept by host path in the save root, not under
the game's Xbox paths (port/linux/include/stdio.h sends fopen through
xbox_files.c, which puts every path under the data root) */
#ifdef fopen
#undef fopen
#endif

/* (elsewhere in the port) */
unsigned long system_milliseconds(void);
void game_connection_set(short connection);
const char *platform_save_root(void);
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
void platform_log(char const *format, ...);
void network_player_detach_unit(long player_index);

/* an IPv4 address as the port's sockets take one (port/linux/src/posix.h:
Winsock's layout, which posix_net.c turns into the host's): the family,
then the port and the address in network order. Laid out here, so this
file needs no system socket header (the Windows and server builds have
other ones) */
struct ce_address
{
	unsigned short family;
	unsigned char port[2];
	unsigned char address[4];
	unsigned char zero[8];
};

enum
{
	/* (the sockets' numbers for IPv4 and datagrams: the same on every
	host the port builds for) */
	CE_ADDRESS_FAMILY = 2,
	CE_SOCKET_DATAGRAM = 2,
	/* a Custom Edition server's port, when none is given */
	CE_DEFAULT_PORT = 2302,
	CE_PACKET = 2048,
	/* the chat line shown: its characters, at most */
	CE_LINE = 300,
	/* a client update's payload, at most (about 18 bytes) */
	CE_INPUT_PAYLOAD = 64,
	/* one replay's ticks, at most (3 seconds: a longer one is a link
	that is gone, and the server's word too old to run from) */
	CE_REPLAY_TICKS = 90,
};

static struct
{
	boolean active;
	int socket;
	struct ce_address server;
	struct ce_join join;
	struct ce_join_identity identity;
	/* the game as ours, and whether it is up */
	struct network_game game;
	/* the game made from the settings (the map loads with it), and up; the
	settings as clean as our game has them (its roster: who is in) */
	struct ce_settings_clean clean;
	boolean game_made;
	boolean game_up;
	boolean loaded_told;
	/* what the server sent since the last summary in the log */
	unsigned int summary_time;
	int payloads, deltas, by_type[64];
	boolean leaving;
	/* our input, the records of what went (with our biped's state; about
	67 KB: static, never on the stack), the state the next update starts
	from, and a correction to run this frame */
	struct ce_input input;
	struct ce_correction correction;
	struct ce_replay_state next_state;
	boolean have_next_state;
	long state_unit_index;
	long last_input_tick;
	boolean replay_due;
	/* counts, for the log: updates sent, replays run, their ticks, and
	corrections not run (by why) */
	long updates_sent, updates_firing, replays_run, replay_ticks, replays_refused[CE_REPLAY_NONE + 1], vehicle_corrections;
	/* where the server first had our player, and the farthest it has had
	it from there since (it moves us from our input alone); and the server's
	word on our weapons' rounds, the first few */
	float first_position[3];
	boolean have_first_position;
	float farthest;
	int weapon_words;
} session;

/* ---------- helpers */

/* a dotted IPv4 address into address (network order): TRUE, or FALSE */
static boolean ipv4_parse(char const *text, unsigned char address[4])
{
	unsigned char bytes[4];
	int index;

	for (index = 0; index < 4; index++)
	{
		unsigned long value = 0;
		int digits = 0;

		while (*text >= '0' && *text <= '9' && digits < 4)
		{
			value = value * 10 + (unsigned long)(*text++ - '0');
			digits++;
		}
		if (!digits || value > 255 || (index < 3 ? *text != '.' : *text != 0))
			return FALSE;
		bytes[index] = (unsigned char)value;
		text++;
	}
	csmemcpy(address, bytes, sizeof(bytes));
	return TRUE;
}

static unsigned int now_milliseconds(void)
{
	return (unsigned int)system_milliseconds();
}

/* text shown: printable ASCII, anything else as '?' */
static void printable(char *text)
{
	for (; *text; text++)
	{
		if ((unsigned char)*text < 0x20 || (unsigned char)*text >= 0x7f)
			*text = '?';
	}
}

/* the console's answer, also in the log (an init.txt run has no one to
read the screen) */
static void reply(char const *text)
{
	terminal_printf(NULL, "%s", text);
	platform_log("ce session: %s", text);
}

static void say(char const *text)
{
	char line[CE_LINE];

	snprintf(line, sizeof(line), "%s", text);
	printable(line);
	chat_note(line);
	platform_log("ce session: %s", line);
}

/* the install's CD key field number: made once, kept in the save root
(a random number, never a key) */
/* a key as kept: 32 hex digits, not all zero (a failed draw) */
static boolean identity_key_valid(char const *key)
{
	boolean nonzero = FALSE;
	int index;

	for (index = 0; index < 32; index++)
	{
		char character = key[index];

		if (!((character >= '0' && character <= '9') || (character >= 'a' && character <= 'f') ||
			(character >= 'A' && character <= 'F')))
		{
			return FALSE;
		}
		if (character != '0')
			nonzero = TRUE;
	}
	return nonzero && !key[32];
}

static boolean identity_key(char key[33])
{
	char path[1024];
	unsigned char random[16];
	FILE *file;
	boolean drawn = FALSE;
	int index;

	snprintf(path, sizeof(path), "%s/ce_client_identity.txt", platform_save_root());
	file = fopen(path, "r");
	if (file)
	{
		boolean read = fscanf(file, "%32s", key) == 1 && identity_key_valid(key);

		fclose(file);
		if (read)
			return TRUE;
	}
	/* (a new one, kept only if the draw gave something: all zero is a
	failed draw, never written) */
	csmemset(random, 0, sizeof(random));
	posix_random_bytes(random, sizeof(random));
	for (index = 0; index < (int)sizeof(random); index++)
	{
		if (random[index])
			drawn = TRUE;
	}
	if (!drawn)
		return FALSE;
	ce_join_new_key(random, key);
	file = fopen(path, "w");
	if (file)
	{
		fprintf(file, "%s\n", key);
		fclose(file);
	}
	return TRUE;
}

/* our name in the server's game: the profile player one last used (as
direct_join.c picks it), printable ASCII; HALO_CE_NAME for a test run */
static void our_name(char *out, int size)
{
	struct player_profile profile;
	long profile_index = player_ui_get_player1_last_used_profile_index();
	char const *test_name = getenv("HALO_CE_NAME");
	int index;

	snprintf(out, (size_t)size, "%s", "Player");
	if (test_name && test_name[0])
	{
		snprintf(out, (size_t)size, "%s", test_name);
		printable(out);
		return;
	}
	if (profile_index == NONE || !TEST_FLAG(profile_index, _saved_game_file_index_valid_bit) ||
		!player_profile_get(profile_index, &profile))
	{
		return;
	}
	for (index = 0; index < size - 1 && index < (int)NUMBEROF(profile.player_name) && profile.player_name[index]; index++)
		out[index] = (char)(profile.player_name[index] < 0x80 ? profile.player_name[index] : '?');
	if (index)
		out[index] = 0;
	printable(out);
}

/* ---------- the join's callbacks */

static void send_packet(void *context, const unsigned char *packet, int length)
{
	(void)context;
	if (session.socket >= 0)
	{
		posix_socket_sendto(session.socket, packet, length, 0, &session.server, (int)sizeof(session.server));
	}
}

/* a Custom Edition map's checksum, from its file (maps_ce\<name>.map, or
maps\<name>@ce.map) */
static int map_checksum(void *context, const char *map, unsigned int *checksum)
{
	static char const *const folders[] = { "d:\\maps_ce\\%s.map", "d:\\maps\\%s@ce.map" };
	char xbox_path[256], host_path[1024];
	int index;

	(void)context;
	for (index = 0; index < (int)NUMBEROF(folders); index++)
	{
		snprintf(xbox_path, sizeof(xbox_path), folders[index], map);
		platform_translate_path(xbox_path, host_path, sizeof(host_path));
		if (ce_map_checksum_file(host_path, checksum) != CE_MAP_CHECKSUM_NONE)
			return 1;
	}
	return 0;
}

static void wide_from(wchar_t *out, int size, char const *text)
{
	int index;

	for (index = 0; index < size - 1 && text[index]; index++)
		out[index] = (wchar_t)(unsigned char)text[index];
	out[index] = 0;
}

/* the server's settings as our network game: the map, the game type (Halo
PC's engine variant starts as ours: its first bytes are ours), the
universal settings (server_ce.c's settings_from, read back) and the roster */
static void game_from_settings(struct ce_game_settings const *settings, struct ce_settings_clean const *clean,
	int our_machine)
{
	struct network_game *game = &session.game;
	struct universal_variant *universal;
	unsigned int flags = settings->universal[4];
	int index;

	/* (every number our tables are indexed by comes from clean: the map
	is the challenge's, the game type one Custom Edition has, the roster in
	range, ce_settings.c; the game type's own fields are made safe as the
	game starts, game_engine_variant_cleanup) */
	csmemset(game, 0, sizeof(*game));
	wide_from(game->name, NUMBEROF(game->name), clean->name);
	snprintf(game->map.name, sizeof(game->map.name), "%s@ce", clean->map);
	game->map.version = settings->map_version;
	game->variant.game_engine_index = clean->engine;
	csmemcpy(&game->variant.game_engine_variant, settings->engine_variant,
		MIN(sizeof(game->variant.game_engine_variant), sizeof(settings->engine_variant)));
	wide_from(game->variant.human_readable_game_description, NUMBEROF(game->variant.human_readable_game_description),
		clean->variant_name);
	universal = &game->variant.universal_variant;
	universal->teams = settings->universal[0] ? TRUE : FALSE;
	if (flags & 1u << 0)
		SET_FLAG(universal->flags, _game_variant_draw_object_in_motion_sensor_bit, TRUE);
	if (flags & 1u << 1)
		SET_FLAG(universal->flags, _game_variant_allow_friendly_navpoints_bit, TRUE);
	if (flags & 1u << 2)
		SET_FLAG(universal->flags, _game_variant_infinite_grenades_bit, TRUE);
	if (flags & 1u << 3)
		SET_FLAG(universal->flags, _game_variant_no_shields_bit, TRUE);
	if (flags & 1u << 4)
		SET_FLAG(universal->flags, _game_variant_always_invisible_bit, TRUE);
	if (flags & 1u << 5)
		SET_FLAG(universal->flags, _game_variant_generic_starting_equipment_bit, TRUE);
	universal->goal_radar = (long)settings->universal[5];
	universal->odd_man_out = settings->universal[6] ? TRUE : FALSE;
	universal->respawn_time_growth = (long)settings->universal[10];
	universal->respawn_time = (long)settings->universal[11];
	universal->suicide_penalty = (long)settings->universal[12];
	universal->lives = (long)settings->universal[13];
	csmemcpy(&universal->health, &settings->universal[14], sizeof(universal->health));
	universal->score_to_win = (long)settings->universal[15];
	universal->weapon_set = ce_weapon_set_from_ce(settings->universal[16]);
	game_variant_options_default(&game->variant, &game->variant_options);
	if (flags & 1u << 6)
		game->variant_options.radar_players = _radar_players_friends;
	if (universal->teams)
	{
		game->variant_options.friendly_fire_penalty = (short)clean->friendly_fire_penalty;
		game->variant_options.auto_team_balance = settings->universal[22] ? TRUE : FALSE;
	}
	game->variant_options.time_limit = (short)clean->time_limit;
	game->maximum_players = (byte)clean->maximum_players;
	game->difficulty = (short)clean->difficulty;
	game->random_seed = settings->random_seed;
	game->number_of_games_played = settings->games_played;
	/* (every slot empty first: a zeroed one would read as a player on
	machine 0, network_player_is_valid) */
	for (index = 0; index < (int)NUMBEROF(game->players); index++)
	{
		game->players[index].machine_index = NONE;
		game->players[index].controller_index = NONE;
	}
	/* (each machine of the roster, ours among them) */
	for (index = 0; index < CE_SETTINGS_PLAYERS && index < clean->player_count; index++)
	{
		struct ce_settings_player const *slot = &clean->players[index];
		struct network_player *player = &game->players[index];

		if (!slot->present)
			continue;
		wide_from(player->name, NUMBEROF(player->name), slot->name);
		player->primary_color_index = (short)slot->color;
		/* (a Custom Edition icon means nothing here: none, as our own
		client's network players have) */
		player->icon_index = NONE;
		player->machine_index = (char)slot->machine;
		player->controller_index = 0;
		player->team_index = (char)slot->team;
		player->player_list_index = (char)index;
		game->player_count = (short)(index + 1);
	}
	for (index = 0; index < CE_SETTINGS_MACHINES && index < (int)NUMBEROF(game->machines); index++)
	{
		game->machines[index].machine_index = (char)index;
		wide_from(game->machines[index].name, NUMBEROF(game->machines[index].name), index == our_machine ? "us" : "");
	}
	game->machine_count = (short)MIN(CE_SETTINGS_MACHINES, (int)NUMBEROF(game->machines));
}

/* ---------- our input and the server's corrections */

/* a new game's (or connection's): nothing sent, nothing kept */
static void input_begin(void)
{
	ce_input_reset(&session.input);
	ce_correction_reset(&session.correction);
	session.have_next_state = FALSE;
	session.state_unit_index = NONE;
	session.last_input_tick = NONE;
	session.replay_due = FALSE;
}

/* our player's unit (NONE: none) */
static long our_unit(void)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	return player ? player->unit_index : NONE;
}

/* our player's unit now: when it isn't the one the records were kept for
(a spawn, a death), they are forgotten at once, before any correction can
run one of them on another biped */
static long unit_follow(void)
{
	long unit_index = our_unit();

	if (unit_index != session.state_unit_index)
	{
		ce_correction_reset(&session.correction);
		session.state_unit_index = unit_index;
		session.have_first_position = FALSE;
		session.replay_due = FALSE;
		session.have_next_state = unit_index != NONE && ce_replay_snapshot(unit_index, &session.next_state);
	}
	return unit_index;
}

/* the update for the ticks since the last, if there is one to send: sent
reliably, then kept with the state its ticks began from */
static void input_send(long unit_index)
{
	unsigned char payload[CE_INPUT_PAYLOAD];
	int length = ce_input_payload(&session.input, payload, (int)sizeof(payload));
	int update_id = session.input.next_id, ticks = (int)session.input.pending.ticks;

	if (length <= 0 || !ce_join_send(&session.join, payload, length, 1, now_milliseconds()))
		return;
	ce_input_sent(&session.input);
	ce_correction_sent(&session.correction, update_id, ticks, &session.input.action,
		session.have_next_state ? &session.next_state : NULL,
		session.have_next_state ? (int)sizeof(session.next_state) : 0);
	session.updates_sent++;
	if (session.input.action.control_flags & FLAG(_unit_control_weapon_primary_trigger_bit))
		session.updates_firing++;
	/* (the next update starts from here) */
	session.have_next_state = unit_index != NONE && ce_replay_snapshot(unit_index, &session.next_state);
}

/* the server's word on where our player is, the newest of the frame: run
from it (a vehicle's: its motion taken) */
static void correction_run(void)
{
	long unit_index = unit_follow();
	real_point3d position;
	int result, ticks;

	session.replay_due = FALSE;
	if (unit_index == NONE)
		return;
	if (session.correction.in_vehicle)
	{
		/* (retail runs the vehicle's ticks again too; for now its motion is
		taken as the server's, glided to) */
		if (ce_objects_correct_vehicle(unit_index, &session.correction.vehicle))
			session.vehicle_corrections++;
		return;
	}
	position.x = session.correction.position[0];
	position.y = session.correction.position[1];
	position.z = session.correction.position[2];
	result = ce_replay_run(unit_index, &session.correction, &position, CE_REPLAY_TICKS, &ticks);
	if (result == CE_REPLAY_RAN)
	{
		session.replays_run++;
		session.replay_ticks += ticks;
	}
	else
		session.replays_refused[result]++;
}

/* ---------- players who join or leave the game in progress */

/* the last slot with a player, plus one (as game_from_settings counts) */
static void roster_count(void)
{
	int index;

	session.game.player_count = 0;
	for (index = 0; index < CE_SETTINGS_PLAYERS; index++)
	{
		if (network_player_is_valid(&session.game.players[index]))
			session.game.player_count = (short)(index + 1);
	}
}

/* a player who joined the game in progress, at the server's slot: in our
game as a network client adds one (network_game_client_add_player_to_game),
so the server's word on that player (a spawn, actions) has someone to go to.
TRUE when added (else the next roster tries again) */
static boolean roster_joined(int slot, struct ce_settings_player const *joined)
{
	struct network_player *player = &session.game.players[slot];
	long player_index;

	if (network_player_is_valid(player))
		return FALSE;
	csmemset(player, 0, sizeof(*player));
	wide_from(player->name, NUMBEROF(player->name), joined->name);
	player->primary_color_index = (short)joined->color;
	player->icon_index = NONE;
	player->machine_index = (char)joined->machine;
	player->controller_index = 0;
	player->team_index = (char)joined->team;
	player->player_list_index = (char)slot;
	if (!network_game_spawn_player(player))
	{
		network_game_invalidate_player(player);
		platform_log("ce session: a player who joined couldn't be added (slot %d)", slot);
		return FALSE;
	}
	/* (the datum is the slot: network_game_spawn_player) */
	player->player_list_index = (char)slot;
	player_index = unstrip_player_index(slot);
	if (player_index == NONE)
		return FALSE;
	game_engine_player_added(player_index);
	update_client_add_player(player_index);
	platform_log("ce session: a player joined (slot %d, team %d)", slot, joined->team);
	return TRUE;
}

/* a player who left: no longer the machine's, and out of the game at once
(quit, with no unit: its slot is free for the next player there,
network_game_spawn_player, even one given the same machine number in the
same update); the unit stays the server's until it deletes it */
static void roster_left(int slot)
{
	struct network_player *player = &session.game.players[slot];
	long player_index;

	if (!network_player_is_valid(player))
		return;
	player_index = unstrip_player_index(slot);
	ce_objects_player_left(slot);
	if (player_index != NONE)
	{
		struct player_datum *datum = player_get(player_index);

		if (datum->unit_index != NONE)
			network_player_detach_unit(player_index);
		datum->quit_out_of_game_time = game_time_get();
		datum->quit_out_of_game = TRUE;
		machine_remove_player(player_index);
	}
	network_game_invalidate_player(player);
	platform_log("ce session: a player left (slot %d)", slot);
}

/* the roster as the server has it now (a settings update, a player made):
those who joined since are added, those who left go. Our own slot stays as
the game began (the server moving us is not followed) */
static void roster_follow(void)
{
	struct ce_settings_clean clean;
	struct ce_roster_change changes[CE_ROSTER_CHANGES];
	int count, index;

	if (!session.game_up || ce_settings_clean(&session.join.settings, session.join.map, &clean) != CE_SETTINGS_OK)
		return;
	count = ce_settings_roster_changes(&session.clean, &clean, changes);
	for (index = 0; index < count; index++)
	{
		int slot = changes[index].slot;
		struct ce_settings_player const *was = &session.clean.players[slot], *now = &clean.players[slot];

		if ((was->present && was->machine == session.join.machine) || (now->present && now->machine == session.join.machine))
		{
			platform_log("ce session: the server moved our slot (%d): not followed", slot);
			continue;
		}
		if (changes[index].change == CE_ROSTER_LEFT)
		{
			roster_left(slot);
			csmemset(&session.clean.players[slot], 0, sizeof(session.clean.players[slot]));
		}
		/* (a join is had only once added: one that failed is tried again on
		the next roster) */
		else if (roster_joined(slot, now))
			session.clean.players[slot] = *now;
	}
	roster_count();
}

/* the game begins: the map loaded and the game started, as a client's */
static void begin_game(void)
{
	struct ce_settings_clean clean;
	long index;
	int refused = ce_settings_clean(&session.join.settings, session.join.map, &clean);

	if (refused != CE_SETTINGS_OK)
	{
		platform_log("Custom Edition server: the game's settings refused (%d)", refused);
		say(refused == CE_SETTINGS_ENGINE ? "Can't join: this server's game type isn't supported." :
			"Can't join: the server changed maps.");
		ce_session_leave();
		return;
	}
	game_from_settings(&session.join.settings, &clean, session.join.machine);
	session.clean = clean;
	/* (the game's own code asks for it while the map loads) */
	session.game_made = TRUE;
	game_connection_set(_game_connection_network_client);
	if (!network_game_create_game_objects(&session.game))
	{
		session.game_made = FALSE;
		say("Custom Edition server: this map can't be loaded here");
		ce_session_leave();
		return;
	}
	ce_objects_begin(NONE);
	ce_game_begin();
	input_begin();
	for (index = 0; index < CE_GAME_PLAYERS; index++)
	{
		struct network_player *player = &session.game.players[index];

		if (network_player_is_valid(player) && player->machine_index == session.join.machine)
		{
			local_player_set_player_index(0, unstrip_player_index(player->player_list_index));
			ce_objects_begin((int)index);
		}
	}
	session.game_up = TRUE;
	/* (the menus closed, as a network client's game starts:
	network_game_client_game_has_started) */
	ui_widgets_close_all();
	platform_log("ce session: the game begins on %s (our machine %d)", session.game.map.name, session.join.machine);
	game_time_start();
	game_initial_pulse();
}

static void end_game(void)
{
	/* (a local game's connection first, as the game's own client leaves
	(network_game_client_end_frame): the menus' map loads as one, else its
	game runs as a network client's with none, and the next tick halts) */
	game_connection_set(_game_connection_local);
	if (session.game_up)
	{
		session.game_up = FALSE;
		ce_objects_end();
		network_game_end_and_load_ui(&session.game);
	}
	session.game_made = FALSE;
}

static void on_event(void *context, int event, const struct ce_join *join)
{
	(void)context;
	switch (event)
	{
	case CE_JOIN_EVENT_MAP:
		platform_log("ce session: the server plays %s", join->map);
		break;
	case CE_JOIN_EVENT_SETTINGS:
		platform_log("ce session: settings: \"%s\", %s, %s, %d players", join->settings.name, join->settings.map,
			join->settings.variant_name, join->settings.player_count);
		{
			/* (the roster's slots as sent: slot, machine and list index) */
			char line[256];
			int length = snprintf(line, sizeof(line), "ce session: roster:"), index;

			for (index = 0; index < CE_GAME_PLAYERS && length > 0 && length < (int)sizeof(line) - 24; index++)
			{
				struct ce_network_player const *slot = &join->settings.players[index];

				if (slot->name[0] || (slot->machine >= 0 && slot->machine < 16))
				{
					length += snprintf(line + length, sizeof(line) - (size_t)length, " %d:m%d/l%d%s", index, slot->machine,
						slot->list_index, slot->name[0] ? "" : "(no name)");
				}
			}
			platform_log("%s", line);
		}
		/* (in the game: who joined or left since) */
		roster_follow();
		break;
	case CE_JOIN_EVENT_BEGIN:
		platform_log("ce session: the server begins the game: loading the map");
		begin_game();
		break;
	case CE_JOIN_EVENT_GAME_OVER:
		say("Custom Edition server: the game is over");
		break;
	case CE_JOIN_EVENT_WAITING:
		/* (the next game: this one's map goes, the reconnect brings the next) */
		end_game();
		break;
	case CE_JOIN_EVENT_ENDED:
	{
		platform_log("Custom Edition server: left (reason %d, refusal %d)", join->ended_reason, join->refusal);
		if (!session.leaving)
			say("Left the Custom Edition server.");
		end_game();
		session.active = FALSE;
		if (session.socket >= 0)
			posix_socket_close(session.socket);
		session.socket = -1;
		break;
	}
	}
}

/* ---------- what the server says */

static char const *roster_name(int player)
{
	struct ce_game_settings const *settings = &session.join.settings;

	if (player >= 0 && player < settings->player_count && player < CE_GAME_PLAYERS)
		return settings->players[player].name;
	return NULL;
}

static void text_of(const struct ce_delta *delta, int field, char *out, int size)
{
	int count, index;
	const unsigned int *characters = ce_delta_value(delta, field, &count);

	out[0] = 0;
	if (!characters)
		return;
	for (index = 0; index < count && index < size - 1; index++)
		out[index] = (char)(characters[index] < 0x80 ? characters[index] : '?');
	out[index] = 0;
	printable(out);
}

static void on_delta(void *context, const struct ce_delta *delta)
{
	char text[CE_LINE], line[CE_LINE + 32];
	const unsigned int *value;
	int count;

	(void)context;
	session.deltas++;
	if (delta->type >= 0 && delta->type < 64)
		session.by_type[delta->type]++;
	switch (delta->type)
	{
	case 15:
	{
		/* (a chat line: its kind, the player (0xff: the server) and the line) */
		char const *name;

		value = ce_delta_value(delta, 1, &count);
		text_of(delta, 2, text, sizeof(text));
		name = value && count == 1 ? roster_name((int)*value) : NULL;
		snprintf(line, sizeof(line), "%s: %s", name && name[0] ? name : "Server", text);
		say(line);
		break;
	}
	case 56:
		/* (an rcon response: the server's scripts' line for our Chimera
		scripts, then the console: script_rcon.c) */
		text_of(delta, 0, text, sizeof(text));
		script_rcon_line(text);
		break;
	case 35:
	case 36:
	{
		/* (where the server has our player, and the update of ours it is at;
		run once the frame's payloads are read) */
		int taken;

		if (!session.game_up)
			break;
		/* (records of another unit (a spawn just now) are forgotten first) */
		unit_follow();
		if (ce_correction_update(&session.correction, delta, &taken) == CE_CORRECTION_REPLAY)
			session.replay_due = TRUE;
		if (taken >= 0)
		{
			float distance = 0.f;
			int axis;

			ce_input_taken(&session.input, taken);
			if (!session.have_first_position)
			{
				csmemcpy(session.first_position, session.correction.position, sizeof(session.first_position));
				session.have_first_position = TRUE;
			}
			for (axis = 0; axis < 3; axis++)
			{
				float part = session.correction.position[axis] - session.first_position[axis];

				distance += part * part;
			}
			distance = (float)sqrt(distance);
			if (distance > session.farthest)
				session.farthest = distance;
		}
		break;
	}
	case 3:
	{
		/* (the server's word on a weapon of ours: its rounds, in the log a
		few times, so a test run shows the server saw us fire) */
		long weapon_index = (value = ce_delta_value(delta, 0, &count)) && count == 1 ?
			ce_objects_object((int)*value) : NONE;
		long unit_index = our_unit();

		if (weapon_index != NONE && unit_index != NONE && session.weapon_words < 12 &&
			object_get(weapon_index)->object.parent_object_index == unit_index &&
			(value = ce_delta_value(delta, 6, &count)) && count == 1)
		{
			session.weapon_words++;
			platform_log("ce session: the server has our weapon at %u rounds", *value);
		}
		if (session.game_up)
			ce_objects_delta(delta);
		break;
	}
	case 54:
		/* (a server with no message of the day sends an empty one) */
		text_of(delta, 0, text, sizeof(text));
		if (text[0])
			say(text);
		break;
	case 7:
		/* (a player made: its slot is ours to have, from the roster the
		server sent before it) */
		roster_follow();
		if (session.game_up)
			ce_objects_delta(delta);
		break;
	default:
		/* (the game itself: ce_game.c; the objects and players:
		ce_objects.c) */
		if (session.game_up && !ce_game_delta(delta))
			ce_objects_delta(delta);
		break;
	}
}

/* the game's mode, which the reader gives on its own (a whole delta 22) */
static void on_postgame_mode(void *context, unsigned int mode)
{
	(void)context;
	session.deltas++;
	session.by_type[22]++;
	if (session.game_up)
		ce_game_mode(mode);
}

static void on_payload(void *context, const unsigned char *payload, int length, int reliable)
{
	struct ce_reader_visitor visitor;

	(void)context;
	(void)reliable;
	csmemset(&visitor, 0, sizeof(visitor));
	visitor.delta = on_delta;
	visitor.postgame_mode = on_postgame_mode;
	visitor.compact = session.join.compact;
	ce_read_server_payload(payload, length, &visitor, NULL);
	session.payloads++;
}

/* ---------- public code */

boolean ce_session_active(void)
{
	return session.active;
}

struct network_game *ce_session_game(void)
{
	return session.active && session.game_made ? &session.game : NULL;
}

void ce_session_console(char const *arguments)
{
	char host[256];
	char const *colon;
	unsigned long port = CE_DEFAULT_PORT;
	unsigned char address[4];
	unsigned int now = now_milliseconds();

	if (!config_boolean("network.ce_servers"))
	{
		reply("ce_connect: Custom Edition servers are off (network.ce_servers)");
		return;
	}
	if (session.active)
	{
		reply("ce_connect: already joined (ce_disconnect first)");
		return;
	}
	while (*arguments == ' ' || *arguments == '\t')
		arguments++;
	snprintf(host, sizeof(host), "%s", arguments);
	host[strcspn(host, " \t")] = 0;
	colon = strrchr(host, ':');
	if (colon)
	{
		port = strtoul(colon + 1, NULL, 10);
		host[colon - host] = 0;
	}
	if (!host[0] || !ipv4_parse(host, address) || !port || port > 65535)
	{
		reply("ce_connect <address>[:port]: an IPv4 address");
		return;
	}
	csmemset(&session, 0, sizeof(session));
	session.socket = posix_socket(CE_ADDRESS_FAMILY, CE_SOCKET_DATAGRAM, 0);
	if (session.socket < 0)
	{
		reply("ce_connect: no socket");
		return;
	}
	posix_socket_set_nonblocking(session.socket, 1);
	session.server.family = CE_ADDRESS_FAMILY;
	csmemcpy(session.server.address, address, sizeof(session.server.address));
	{
		/* (network order: big-endian) */
		unsigned char order[2] = { (unsigned char)(port >> 8), (unsigned char)port };

		csmemcpy(session.server.port, order, sizeof(order));
	}
	our_name(session.identity.name, sizeof(session.identity.name));
	if (!identity_key(session.identity.key))
	{
		reply("ce_connect: couldn't make this install's number");
		posix_socket_close(session.socket);
		session.socket = -1;
		return;
	}
	session.active = TRUE;
	if (!ce_join_start(&session.join, &session.identity, send_packet, map_checksum, on_event, on_payload, NULL,
		(unsigned int)time(NULL) ^ now, now))
	{
		session.active = FALSE;
		posix_socket_close(session.socket);
		session.socket = -1;
		reply("ce_connect: couldn't start");
		return;
	}
	reply("ce_connect: joining the Custom Edition server");
}

boolean ce_session_command(char const *line)
{
	char const *trimmed = line;

	while (*trimmed == ' ' || *trimmed == '\t' || *trimmed == '(')
		trimmed++;
	if (!strncmp(trimmed, "ce_connect", 10) && (trimmed[10] == ' ' || trimmed[10] == '\t' || !trimmed[10]))
	{
		char arguments[300];
		size_t length;

		snprintf(arguments, sizeof(arguments), "%s", trimmed + 10);
		for (length = strlen(arguments); length > 0 &&
			(arguments[length - 1] == ')' || arguments[length - 1] == ' ' || arguments[length - 1] == '\t'); length--)
		{
			arguments[length - 1] = 0;
		}
		terminal_echo_command("ce_connect ...");
		ce_session_console(arguments);
		return TRUE;
	}
	if (!strncmp(trimmed, "ce_disconnect", 13) &&
		(trimmed[13] == ' ' || trimmed[13] == '\t' || trimmed[13] == ')' || !trimmed[13]))
	{
		terminal_echo_command("ce_disconnect");
		ce_session_leave();
		return TRUE;
	}
	return FALSE;
}

void ce_session_update(void)
{
	unsigned char packet[CE_PACKET];
	unsigned int now;
	int received;

	if (!session.active)
		return;
	now = now_milliseconds();
	while (session.active && session.socket >= 0)
	{
		struct ce_address from;
		int from_length = (int)sizeof(from);

		received = posix_socket_recvfrom(session.socket, packet, (int)sizeof(packet), 0, &from, &from_length);
		if (received <= 0)
			break;
		/* (only the server's) */
		if (csmemcmp(from.address, session.server.address, sizeof(from.address)) ||
			csmemcmp(from.port, session.server.port, sizeof(from.port)))
			continue;
		ce_join_packet(&session.join, packet, received, now);
	}
	if (!session.active)
		return;
	/* (one replay a frame, outside the game's ticks) */
	if (session.replay_due && session.game_up)
		correction_run();
	ce_join_tick(&session.join, now);
	if (session.game_up)
		ce_objects_update();
	/* (the map up: the server told, once) */
	if (session.game_up && session.join.state == CE_JOIN_LOADING)
	{
		ce_join_loaded(&session.join, now);
		platform_log("ce session: our map is loaded (the server told)");
	}
	/* (every 10 s: what the server sent, by delta type) */
	if (now - session.summary_time >= 10000)
	{
		char line[400];
		int length, type;

		length = snprintf(line, sizeof(line), "ce session: state %d, game %s; %d payloads, %d deltas:",
			session.join.state, session.game_up ? "up" : "not up", session.payloads, session.deltas);
		for (type = 0; type < 64 && length > 0 && length < (int)sizeof(line) - 12; type++)
		{
			if (session.by_type[type])
				length += snprintf(line + length, sizeof(line) - (size_t)length, " %d:%d", type, session.by_type[type]);
		}
		if (session.summary_time)
		{
			char objects[256], game[160];

			ce_objects_summary(objects, (int)sizeof(objects));
			ce_game_summary(game, (int)sizeof(game));
			platform_log("%s; %s; %s; input %ld sent (%ld firing), %d untaken; corrections %d taken, %d not used, %ld run (%ld ticks), "
				"%ld vehicle, not run %ld/%ld/%ld; the server moved us %.1f at most", line, objects, game,
				session.updates_sent, session.updates_firing, ce_input_untaken(&session.input), session.correction.replays,
				session.correction.ignored, session.replays_run, session.replay_ticks, session.vehicle_corrections,
				session.replays_refused[CE_REPLAY_NOT_ON_FOOT], session.replays_refused[CE_REPLAY_NO_STATE],
				session.replays_refused[CE_REPLAY_TOO_LONG], session.farthest);
		}
		session.summary_time = now ? now : 1;
		session.payloads = session.deltas = 0;
		csmemset(session.by_type, 0, sizeof(session.by_type));
	}
}

void ce_session_tick(void)
{
	struct player_action action;
	struct ce_input_action input_action;
	unsigned short control_flags[DISTRIBUTED_INPUT_HISTORY];
	long tick, unit_index;

	if (!session.active || !session.game_up || session.join.state != CE_JOIN_PLAYING)
		return;
	unit_index = unit_follow();
	/* (this tick's action: the newest counts) */
	if (update_client_distributed_input(0, &tick, &action, control_flags) && tick != session.last_input_tick)
	{
		session.last_input_tick = tick;
		ce_replay_action_from(&action, &input_action);
		ce_input_tick(&session.input, &input_action);
	}
	input_send(unit_index);
}

boolean ce_session_rcon(char const *password, char const *command)
{
	unsigned char payload[128];
	int length;

	if (!session.active || !session.game_up)
		return FALSE;
	length = ce_input_rcon_payload(password, command, payload, (int)sizeof(payload));
	return length > 0 && ce_join_send(&session.join, payload, length, 1, now_milliseconds());
}

void ce_session_leave(void)
{
	if (!session.active)
		return;
	session.leaving = TRUE;
	ce_join_leave(&session.join);
}

#else

boolean ce_session_active(void)
{
	return FALSE;
}

struct network_game *ce_session_game(void)
{
	return NULL;
}

void ce_session_console(char const *arguments)
{
	(void)arguments;
}

boolean ce_session_command(char const *line)
{
	(void)line;
	return FALSE;
}

void ce_session_update(void)
{
}

void ce_session_tick(void)
{
}

boolean ce_session_rcon(char const *password, char const *command)
{
	(void)password;
	(void)command;
	return FALSE;
}

void ce_session_leave(void)
{
}

#endif
