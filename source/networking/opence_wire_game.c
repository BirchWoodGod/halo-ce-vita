/*
OPENCE_WIRE_GAME.C

The OpenCE compatibility wire's side that reads the game (opence_wire.h):
whether this machine's hosts read feature bits, and whether an optional rule
is on for the round being played.
*/

#include "cseries.h"
#include "bungie_net/common/message_header.h"
#include "bungie_net/network/transport.h"
#include "errors.h"
#include "editor/editor_stubs.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "networking/network_client_manager.h"
#include "networking/network_connection.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_game_protocol.h"
#include "networking/network_messages.h"
#include "networking/network_server_manager.h"
#include "networking/network_server_manager_internal.h"

#include "../../port/linux/include/halo_port_limits.h"

#include "opence_wire.h"
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "../../port/linux/game/network_rules.h"
#include "../../port/linux/game/network_distributed.h"

#include <string.h>

/* (the round bit in the rules table is the network game's) */
typedef char opence_wire_round_bit_assert[
	_network_game_cooperative_enemy_vehicle_entry_bit == 4 ? 1 : -1];

/* ---------- the host's */

/* (network_server_manager.c's _network_game_server_state_pregame, which
it checks is this) */
#define OPENCE_WIRE_SERVER_STATE_PREGAME 0

static struct
{
	int hosts_rules;
	int override;
	int value;
	/* the join request being handled, and each machine's features */
	unsigned joining;
	unsigned machines[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
} opence_wire_host;

void opence_wire_host_configure(int hosts_rules, int override, int value)
{
	opence_wire_host.hosts_rules = hosts_rules != 0;
	opence_wire_host.override = override != 0;
	opence_wire_host.value = value != 0;
}

int opence_wire_host_overrides(void)
{
	return opence_wire_host.override;
}

int opence_wire_host_override_value(void)
{
	return opence_wire_host.value;
}

int opence_wire_host_round_rule(struct game_variant const *variant)
{
	if (!opence_wire_host.hosts_rules)
		return 0;
	if (opence_wire_host.override)
		return opence_wire_host.value;
	return variant && TEST_FLAG(variant->universal_variant.flags, _game_variant_enemy_vehicle_entry_bit);
}

unsigned opence_wire_host_needs_now(struct network_game_server *server)
{
	struct network_game *game;

	if (!server || !opence_wire_host.hosts_rules)
		return 0;
	game = network_game_server_get_game(server);
	/* (a co-op game plays no rule: its round never sets the bit) */
	if (network_game_server_get_state(server, NULL) == OPENCE_WIRE_SERVER_STATE_PREGAME &&
		!network_game_server_game_is_loading(server))
	{
		return opence_wire_host_round_rule(&game->variant) ?
			opence_wire_rule_join_bit(_opence_wire_rule_enemy_vehicle_entry) : 0;
	}
	return opence_wire_round_needs(game->cooperative_flags);
}

int opence_wire_host_reads_features(void)
{
	return 1;
}

int opence_wire_host_takes_features(void)
{
	return opence_wire_host_reads_features();
}

unsigned opence_wire_host_advertised_version(unsigned announce)
{
	return opence_wire_host_needs_now(global_network_game_server_get()) != 0 &&
		announce >= OPENCE_WIRE_FEATURES_OLDEST_HOST &&
		announce <= OPENCE_WIRE_FEATURES_VERSION ? OPENCE_WIRE_FEATURES_VERSION : announce;
}

void opence_wire_host_join_features(int word)
{
	unsigned value = (unsigned)word & 0xFFFF;

	opence_wire_host.joining = 0;
	if (word < 0)
		return;
	opence_wire_join_word_read(value, opence_wire_host_takes_features(), &opence_wire_host.joining);
	/* (a word of 45 with feature bits: what it offered, and what of it this
	host plays, the rest masked off) */
	if ((value & ~HALO_PORT_JOIN_MASK) == OPENCE_WIRE_FEATURES_VERSION && (value & HALO_PORT_JOIN_MASK))
	{
		network_event("a join request offers OpenCE's join features 0x%04X; this host plays 0x%04X of them",
			value & HALO_PORT_JOIN_MASK, opence_wire_host.joining);
	}
}

int opence_wire_host_admission_refused(long machine_index, int local)
{
	unsigned features = opence_wire_host.joining;

	opence_wire_host.joining = 0;
	if (opence_wire_admission_refused(opence_wire_host_needs_now(global_network_game_server_get()), features, local))
		return 1;
	if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		opence_wire_host.machines[machine_index] = features;
	return 0;
}

int opence_wire_host_machine_utf8_chat(long machine_index)
{
	return (opence_wire_host_machine_features(machine_index) & HALO_PORT_JOIN_UTF8) != 0;
}

/* (OpenCE 46 and our own clients: those that joined with the lobby bit) */
int opence_wire_host_machine_reads_shield_look(long machine_index)
{
	return (opence_wire_host_machine_features(machine_index) & HALO_PORT_JOIN_LOBBY) != 0;
}

unsigned opence_wire_host_machine_features(long machine_index)
{
	return machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES ?
		opence_wire_host.machines[machine_index] : 0;
}

/* ---------- every machine's */

int opence_wire_rule_in_play(int rule)
{
	short connection = game_connection();
	struct network_game *game;

	if (rule < 0 || rule >= NUMBER_OF_OPENCE_WIRE_RULES)
		return 0;
	if (!game_engine_running() || game_in_editor())
		return 0;
	/* (a local game: its own gametype's flag) */
	if (connection == _game_connection_local)
		return TEST_FLAG(game_engine_get_variant()->universal_variant.flags, _game_variant_enemy_vehicle_entry_bit) != 0;
	if (connection != _game_connection_network_client && connection != _game_connection_network_server)
		return 0;
	game = network_game_get_game();
	return game && (game->cooperative_flags & opence_wire_rule_round_mask(rule)) != 0;
}

void opence_wire_note_round(void)
{
	static unsigned said = 0;
	struct network_game *game = network_game_get_game();
	unsigned needs = game ? opence_wire_round_needs(game->cooperative_flags) : 0;

	if (needs == said)
		return;
	said = needs;
	network_event("OpenCE's enemy vehicle entry is %s for this round (the host's cooperative_flags 0x%02X)",
		needs & opence_wire_rule_join_bit(_opence_wire_rule_enemy_vehicle_entry) ? "on" : "off",
		game ? (unsigned)game->cooperative_flags : 0u);
}

/* ---------- lobby status (OpenCE's network version 46)

Between a network game's rounds, an OpenCE host of 46 tells each client that
offered the lobby bit every machine's round trip and its co-op extra enemies
once a second (111), and times the client's answer (112). Ours do the same
for OpenCE's clients, and ours answer an OpenCE host's. Delta's lobby state
(READY) has no counterpart in it, and none of it in ours: a client of OpenCE
counts as ready, as before. Written from OpenCE's wire format (chester's,
OpenCE PR #909). */

/* (port_config.c's) */
char const *config_string(char const *name);
long config_integer(char const *name);
unsigned long system_milliseconds(void);
/* (network_distributed.c's) */
int network_distributed_lobby_send(long machine_index, byte type, void const *body, int body_size);

static struct
{
	/* the host's: the sample last sent, when, and the machines it waits for */
	int active;
	unsigned long sent_at;
	short pings[OPENCE_WIRE_LOBBY_MACHINES];
	unsigned char waiting[OPENCE_WIRE_LOBBY_MACHINES];
	/* (the log's: each machine's first answer this lobby) */
	unsigned char answered[OPENCE_WIRE_LOBBY_MACHINES];
	/* a client's: whether its join offered the lobby bit, and the host's
	status last taken, when (system_milliseconds) */
	int offered;
	int heard;
	unsigned long heard_at;
	struct opence_wire_lobby_status status;
} opence_wire_lobby;

/* (the host) whether its game is in the lobby: not loading, not under way */
static int opence_wire_host_in_lobby(void)
{
	struct network_game_server *server = global_network_game_server_get();

	return server && network_game_server_get_state(server, NULL) == OPENCE_WIRE_SERVER_STATE_PREGAME &&
		!network_game_server_game_is_loading(server);
}

int opence_wire_host_lobby_status(void)
{
	return opence_wire_host_reads_features() && opence_wire_host_in_lobby();
}

/* the host's co-op extra enemies as OpenCE's status says them
(network.coop_enemies_mode: per player, a percent; a multiplier; none) */
static void opence_wire_host_enemies(unsigned char *percent, unsigned char *multiplier)
{
	char const *mode = config_string("network.coop_enemies_mode");
	long value;

	*percent = 0;
	*multiplier = 0;
	if (!mode)
		return;
	if (!strcmp(mode, "per_player"))
	{
		value = config_integer("network.coop_enemies");
		*percent = (unsigned char)(value < 25 ? 25 : value > 200 ? 200 : value);
	}
	else if (!strcmp(mode, "multiplier"))
	{
		value = config_integer("network.coop_enemies_multiplier");
		*multiplier = (unsigned char)(value < 2 ? 2 : value > 32 ? 32 : value);
	}
}

void opence_wire_lobby_host_frame(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game;
	struct opence_wire_lobby_status status;
	unsigned char entry[OPENCE_WIRE_LOBBY_STATUS_SIZE];
	unsigned char seen[OPENCE_WIRE_LOBBY_MACHINES];
	unsigned long now = system_milliseconds();
	short local = network_game_client_get_local_machine_index();
	long index;

	if (!opence_wire_host_lobby_status())
	{
		opence_wire_lobby.active = 0;
		memset(opence_wire_lobby.answered, 0, sizeof(opence_wire_lobby.answered));
		return;
	}
	if (opence_wire_lobby.active && now - opence_wire_lobby.sent_at < OPENCE_WIRE_LOBBY_INTERVAL)
		return;
	game = network_game_server_get_game(server);
	memset(&status, 0, sizeof(status));
	for (index = 0; index < OPENCE_WIRE_LOBBY_MACHINES; index++)
	{
		/* (a machine that didn't answer the last sample: not known) */
		status.pings[index] = opence_wire_lobby.active && !opence_wire_lobby.waiting[index] ?
			opence_wire_lobby.pings[index] : -1;
	}
	if (local >= 0 && local < OPENCE_WIRE_LOBBY_MACHINES)
		status.pings[local] = 0;
	status.sent_at = now;
	if (game && game->variant.game_engine_index == game_engine_none)
		opence_wire_host_enemies(&status.percent, &status.multiplier);
	opence_wire_lobby_status_write(entry, &status);
	csmemcpy(opence_wire_lobby.pings, status.pings, sizeof(status.pings));
	memset(opence_wire_lobby.waiting, 0, sizeof(opence_wire_lobby.waiting));
	memset(seen, 0, sizeof(seen));
	opence_wire_lobby.active = 1;
	opence_wire_lobby.sent_at = now;
	for (index = 0; game && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		short machine = game->players[index].machine_index;

		if (!network_player_is_valid(&game->players[index]) || machine < 0 || machine >= OPENCE_WIRE_LOBBY_MACHINES ||
			machine == local || seen[machine] || !(opence_wire_host_machine_features(machine) & HALO_PORT_JOIN_LOBBY))
		{
			continue;
		}
		seen[machine] = 1;
		opence_wire_lobby.waiting[machine] =
			network_distributed_lobby_send(machine, NETWORK_RULES_LOBBY_STATUS_KIND, entry, (int)sizeof(entry)) > 0;
	}
}

void opence_wire_client_joined(unsigned word)
{
	if (word & HALO_PORT_JOIN_LOBBY)
		network_event("OpenCE lobby status: offered in the join (0x%04X)", word & 0xFFFF);
	opence_wire_lobby.offered = (word & HALO_PORT_JOIN_LOBBY) != 0;
	opence_wire_lobby.heard = 0;
}

void opence_wire_lobby_message(long machine_index, int type, void const *entry, int size)
{
	unsigned long now = system_milliseconds();

	if (machine_index != NONE)
	{
		unsigned long sent_at;

		/* (the host: a machine's answer to the sample it waits for, within
		the second) */
		if (type != NETWORK_RULES_LOBBY_REPLY_KIND || machine_index < 0 || machine_index >= OPENCE_WIRE_LOBBY_MACHINES ||
			!opence_wire_host_lobby_status() || !opence_wire_lobby.active || !opence_wire_lobby.waiting[machine_index] ||
			!opence_wire_lobby_reply_read((unsigned char const *)entry, size, &sent_at) ||
			sent_at != opence_wire_lobby.sent_at || now - opence_wire_lobby.sent_at >= OPENCE_WIRE_LOBBY_INTERVAL)
		{
			return;
		}
		opence_wire_lobby.waiting[machine_index] = 0;
		opence_wire_lobby.pings[machine_index] = opence_wire_lobby_ping_clamp((long)(now - sent_at));
		if (!opence_wire_lobby.answered[machine_index])
		{
			opence_wire_lobby.answered[machine_index] = 1;
			network_event("OpenCE lobby status: machine #%ld answers (%d ms)", machine_index,
				(int)opence_wire_lobby.pings[machine_index]);
		}
		return;
	}
	/* (a client that offered the lobby bit: the host's status, answered; at
	most two a second) */
	if (type == NETWORK_RULES_LOBBY_STATUS_KIND && opence_wire_lobby.offered && !global_network_game_server_get() &&
		!(opence_wire_lobby.heard && now - opence_wire_lobby.heard_at < OPENCE_WIRE_LOBBY_INTERVAL / 2))
	{
		struct opence_wire_lobby_status status;
		unsigned char reply[OPENCE_WIRE_LOBBY_REPLY_SIZE];

		if (!opence_wire_lobby_status_read((unsigned char const *)entry, size, &status))
			return;
		if (!opence_wire_lobby.heard)
		{
			network_event("OpenCE lobby status: the host's heard and answered (co-op extra enemies: %d%% a player, "
				"x%d)", (int)status.percent, (int)status.multiplier);
		}
		opence_wire_lobby.status = status;
		opence_wire_lobby.heard = 1;
		opence_wire_lobby.heard_at = now;
		opence_wire_lobby_reply_write(reply, status.sent_at);
		network_distributed_lobby_send(NONE, NETWORK_RULES_LOBBY_REPLY_KIND, reply, (int)sizeof(reply));
	}
}

short opence_wire_lobby_ping(long machine_index)
{
	if (machine_index < 0 || machine_index >= OPENCE_WIRE_LOBBY_MACHINES)
		return -1;
	if (global_network_game_server_get())
	{
		return opence_wire_lobby.active && !opence_wire_lobby.waiting[machine_index] ?
			opence_wire_lobby.pings[machine_index] : -1;
	}
	if (!opence_wire_lobby.heard || system_milliseconds() - opence_wire_lobby.heard_at >= OPENCE_WIRE_LOBBY_STALE)
		return -1;
	return opence_wire_lobby.status.pings[machine_index];
}

int opence_wire_lobby_enemies(int *percent, int *multiplier)
{
	*percent = 0;
	*multiplier = 0;
	if (global_network_game_server_get() || !opence_wire_lobby.heard ||
		system_milliseconds() - opence_wire_lobby.heard_at >= OPENCE_WIRE_LOBBY_STALE)
	{
		return 0;
	}
	*percent = opence_wire_lobby.status.percent;
	*multiplier = opence_wire_lobby.status.multiplier;
	return 1;
}

/* ---------- the roster preview (OpenCE's network version 46)

A client of OpenCE's 46 asks the host of a game under way, one it heard
advertised with 0x08 and 0x10, for a page of its players (126), and shows
them before it joins; the host answers with a page of the same size (127).
Our hosts answer as theirs do, and say 0x10 while their game is under way
(a host of ours sends lobby status in the lobby, the flag's other meaning
there); our clients ask a host that says it, for the lobby's preview of a
game under way. Our own players' rosters come with the game list, over Delta:
this is the edge where OpenCE's meet ours. Written from OpenCE's wire
format (chester's, OpenCE PR #909). */

/* (network_distributed.c's) a machine's round trip as the host measures it,
in milliseconds; NONE before it is known */
long distributed_machine_ping_milliseconds(long machine_index);

int opence_wire_host_answers_previews(void)
{
	struct network_game_server *server = global_network_game_server_get();

	return server && opence_wire_host_reads_features() && network_game_server_playing(server);
}

/* (the host) a source address answered in the last
OPENCE_WIRE_PREVIEW_PAGE_DELAY: never again within it, and no more than the
table's sources at once */
static int opence_wire_preview_allowed(unsigned long address)
{
	static struct
	{
		unsigned long address;
		unsigned long time;
	} answered[64];
	unsigned long now = system_milliseconds();
	int index, slot = -1;

	for (index = 0; index < (int)NUMBEROF(answered); index++)
	{
		if (answered[index].address && now - answered[index].time < OPENCE_WIRE_PREVIEW_PAGE_DELAY)
		{
			if (answered[index].address == address)
				return 0;
		}
		else if (slot < 0)
			slot = index;
	}
	if (slot < 0)
		return 0;
	answered[slot].address = address;
	answered[slot].time = now;
	return 1;
}

/* (the host) the page's players: Red's, then Blue's (without teams, all
as Red's), each in the network game's order */
static void opence_wire_preview_players(struct opence_wire_preview *reply, struct network_game *game)
{
	int teams = game->variant.game_engine_index != game_engine_none && game->variant.universal_variant.teams;
	short local = network_game_client_get_local_machine_index();
	int team, index, i;

	reply->host = OPENCE_WIRE_PREVIEW_ROWS;
	for (team = 0; team <= (teams ? 1 : 0); team++)
	{
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && index < OPENCE_WIRE_PREVIEW_PLAYERS; index++)
		{
			struct network_player *player = &game->players[index];
			short machine = player->machine_index;
			int row = (int)reply->total - (int)reply->first;
			struct opence_wire_preview_row *entry;

			if (!network_player_is_valid(player) || (teams && (player->team_index != 0) != team))
				continue;
			reply->total++;
			if (teams && !team)
				reply->red++;
			if (row < 0 || row >= OPENCE_WIRE_PREVIEW_ROWS)
				continue;
			entry = &reply->rows[row];
			for (i = 0; i < OPENCE_WIRE_PREVIEW_NAME - 1 && player->name[i]; i++)
				entry->name[i] = (unsigned short)(player->name[i] < L' ' ? L'?' : player->name[i]);
			entry->blue = (unsigned char)team;
			if (machine == local)
				entry->ping = 0;
			else
			{
				long ping = distributed_machine_ping_milliseconds(machine);

				entry->ping = (short)(ping < 0 ? -1 : ping > 0x7FFF ? 0x7FFF : ping);
			}
			if (machine == local && !player->controller_index)
				reply->host = (unsigned char)row;
		}
	}
}

void opence_wire_preview_answer(struct network_game_server *server, struct transport_address const *source,
	void const *message, int size)
{
	struct opence_wire_preview request, reply;
	unsigned char packet[OPENCE_WIRE_PREVIEW_SIZE];
	struct transport_address to;
	struct network_game *game;
	word header = 0;

	if (!server || !opence_wire_host_answers_previews() || !network_game_should_accept_remote_connections() ||
		!network_game_server_accepts_late_joins(server) || size != OPENCE_WIRE_PREVIEW_SIZE || !source ||
		source->address_length != IPV4_ADDRESS_LENGTH || !source->address.long_words[0] ||
		source->port != NETWORK_GAME_CLIENT_PORT)
	{
		return;
	}
	opence_wire_preview_read((unsigned char const *)message, &request);
	/* (the nonce this host advertises its game with: a request of a game it
	never advertised is no one's) */
	if (!opence_wire_preview_request_valid(&request) || !transport_is_nonce(request.nonce, sizeof(request.nonce)) ||
		!opence_wire_preview_allowed(source->address.long_words[0]))
	{
		return;
	}
	game = network_game_server_get_game(server);
	if (!game)
		return;
	memset(&reply, 0, sizeof(reply));
	reply.type = OPENCE_WIRE_PREVIEW_REPLY;
	reply.version = request.version;
	reply.first = request.first;
	csmemcpy(reply.nonce, request.nonce, sizeof(reply.nonce));
	csmemcpy(reply.challenge, request.challenge, sizeof(reply.challenge));
	reply.minutes = game->variant_options.time_limit < 0 ? 0 : game->variant_options.time_limit;
	if (game->variant.game_engine_index == game_engine_none)
	{
		reply.difficulty = (unsigned char)(game->difficulty < 0 ? 0 : game->difficulty > 3 ? 3 : game->difficulty);
		reply.friendly_fire = (unsigned char)(game->variant_options.friendly_fire < 0 ? 0 :
			game->variant_options.friendly_fire > 3 ? 3 : game->variant_options.friendly_fire);
		opence_wire_host_enemies(&reply.percent, &reply.multiplier);
	}
	opence_wire_preview_players(&reply, game);
	build_message_header(&header, OPENCE_WIRE_PREVIEW_SIZE, _message_type_packet, 0);
	csmemcpy(packet, &header, sizeof(header));
	opence_wire_preview_write(packet, &reply);
	to = *source;
	network_connection_write(network_game_server_get_connection(server), packet, OPENCE_WIRE_PREVIEW_SIZE, &to, FALSE);
}

/* (a client) the preview being kept: its target, the pages heard, the
request in flight and its challenge */
static struct
{
	struct opence_wire_preview_target target;
	struct opence_wire_preview_roster roster;
	unsigned char challenge[8];
	short first;
	unsigned long sent;
	unsigned long received;
	unsigned long updated[OPENCE_WIRE_PREVIEW_PLAYERS / OPENCE_WIRE_PREVIEW_ROWS];
	int requested;
	int pending;
	int ready;
	int logged;
} opence_wire_preview;

void opence_wire_preview_reset(void)
{
	memset(&opence_wire_preview, 0, sizeof(opence_wire_preview));
	opence_wire_preview.roster.host = NONE;
}

static void opence_wire_preview_request(struct network_game_client *client, short first, unsigned long now)
{
	struct opence_wire_preview request;
	unsigned char packet[OPENCE_WIRE_PREVIEW_SIZE];
	struct transport_address address;
	word header = 0;

	memset(&address, 0, sizeof(address));
	address.address.long_words[0] = opence_wire_preview.target.address;
	address.address_length = IPV4_ADDRESS_LENGTH;
	address.port = NETWORK_GAME_SERVER_PORT;
	memset(&request, 0, sizeof(request));
	request.version = OPENCE_WIRE_LOBBY_VERSION;
	request.type = OPENCE_WIRE_PREVIEW_REQUEST;
	request.first = (unsigned char)first;
	csmemcpy(request.nonce, opence_wire_preview.target.nonce, sizeof(request.nonce));
	transport_get_nonce(request.challenge, sizeof(request.challenge));
	csmemcpy(opence_wire_preview.challenge, request.challenge, sizeof(opence_wire_preview.challenge));
	build_message_header(&header, OPENCE_WIRE_PREVIEW_SIZE, _message_type_packet, 0);
	csmemcpy(packet, &header, sizeof(header));
	opence_wire_preview_write(packet, &request);
	opence_wire_preview.first = first;
	opence_wire_preview.sent = now;
	opence_wire_preview.requested = 1;
	opence_wire_preview.pending = network_connection_write(network_game_client_get_connection(client), packet,
		OPENCE_WIRE_PREVIEW_SIZE, &address, FALSE) != FALSE;
}

/* (a client) the next page to ask for: a page not heard yet, else the one
heard longest ago once it is a second old; NONE for none now */
static short opence_wire_preview_next_page(unsigned long now)
{
	short total = opence_wire_preview.roster.total, row, next = NONE;
	unsigned long oldest = 0;

	if (!opence_wire_preview.ready || !total)
		return 0;
	for (row = 0; row < total; row += OPENCE_WIRE_PREVIEW_ROWS)
	{
		int index = row / OPENCE_WIRE_PREVIEW_ROWS;
		unsigned long age = now - opence_wire_preview.updated[index];

		if (age >= OPENCE_WIRE_PREVIEW_TIMEOUT)
			opence_wire_preview.roster.loaded[index] = 0;
		if (!opence_wire_preview.roster.loaded[index])
			age = OPENCE_WIRE_PREVIEW_TIMEOUT;
		if (age >= OPENCE_WIRE_PREVIEW_REFRESH && age > oldest)
		{
			next = row;
			oldest = age;
		}
	}
	return next;
}

int opence_wire_preview_update(struct network_game_client *client, struct opence_wire_preview_target const *target,
	struct opence_wire_preview_roster *roster)
{
	unsigned long now = system_milliseconds();
	short first;

	if (!client || !target || !target->address || target->maximum < 1 ||
		target->maximum > OPENCE_WIRE_PREVIEW_PLAYERS || !network_game_client_get_connection(client))
	{
		if (opence_wire_preview.requested)
			opence_wire_preview_reset();
		return 0;
	}
	if (memcmp(target, &opence_wire_preview.target, sizeof(*target)))
	{
		opence_wire_preview_reset();
		opence_wire_preview.target = *target;
	}
	first = opence_wire_preview_next_page(now);
	if (first != NONE && (!opence_wire_preview.requested || now - opence_wire_preview.sent >=
		(unsigned long)(first == opence_wire_preview.first ? OPENCE_WIRE_PREVIEW_REFRESH : OPENCE_WIRE_PREVIEW_PAGE_DELAY)))
	{
		opence_wire_preview_request(client, first, now);
	}
	if (!opence_wire_preview.ready || now - opence_wire_preview.received >= OPENCE_WIRE_PREVIEW_TIMEOUT)
		return 0;
	if (roster)
		*roster = opence_wire_preview.roster;
	return 1;
}

void opence_wire_preview_receive(struct transport_address const *source, void const *message, int size)
{
	struct opence_wire_preview reply;
	struct opence_wire_preview_roster *roster = &opence_wire_preview.roster;
	unsigned long now = system_milliseconds();
	int count, row;

	if (size != OPENCE_WIRE_PREVIEW_SIZE || !source || !opence_wire_preview.pending ||
		now - opence_wire_preview.sent >= OPENCE_WIRE_PREVIEW_TIMEOUT || source->address_length != IPV4_ADDRESS_LENGTH ||
		source->address.long_words[0] != opence_wire_preview.target.address || source->port != NETWORK_GAME_SERVER_PORT)
	{
		return;
	}
	opence_wire_preview_read((unsigned char const *)message, &reply);
	if (reply.first != opence_wire_preview.first ||
		memcmp(reply.nonce, opence_wire_preview.target.nonce, sizeof(reply.nonce)) ||
		memcmp(reply.challenge, opence_wire_preview.challenge, sizeof(reply.challenge)) ||
		!opence_wire_preview_reply_valid(&reply, opence_wire_preview.target.teams, opence_wire_preview.target.maximum))
	{
		return;
	}
	opence_wire_preview.pending = 0;
	count = opence_wire_preview_rows(&reply);
	/* (the last page went while it was asked for) */
	if (reply.first && !count)
	{
		opence_wire_preview.ready = 0;
		return;
	}
	if (!opence_wire_preview.ready || roster->total != reply.total || roster->red != reply.red)
	{
		memset(roster, 0, sizeof(*roster));
		roster->host = NONE;
		memset(opence_wire_preview.updated, 0, sizeof(opence_wire_preview.updated));
	}
	roster->loaded[reply.first / OPENCE_WIRE_PREVIEW_ROWS] = 1;
	opence_wire_preview.updated[reply.first / OPENCE_WIRE_PREVIEW_ROWS] = now;
	roster->total = reply.total;
	roster->red = reply.red;
	if (reply.host < OPENCE_WIRE_PREVIEW_ROWS)
		roster->host = (short)(reply.first + reply.host);
	else if (roster->host >= reply.first && roster->host < reply.first + count)
		roster->host = NONE;
	roster->minutes = reply.minutes;
	roster->difficulty = reply.difficulty;
	roster->friendly_fire = reply.friendly_fire;
	roster->percent = reply.percent;
	roster->multiplier = reply.multiplier;
	for (row = 0; row < OPENCE_WIRE_PREVIEW_ROWS; row++)
	{
		if (row < count)
			roster->rows[reply.first + row] = reply.rows[row];
	}
	if (!opence_wire_preview.logged)
	{
		opence_wire_preview.logged = 1;
		network_event("OpenCE roster preview: the host's first page heard (%d players, %d on Red)", (int)reply.total,
			(int)reply.red);
	}
	opence_wire_preview.ready = 1;
	opence_wire_preview.received = now;
}

/* ---------- the shield look permission (message 113) */

static struct
{
	int allowed;
	int heard;
} opence_wire_shield_look;

void opence_wire_shield_look_heard(int allowed)
{
	allowed = allowed != 0;
	if (!opence_wire_shield_look.heard || opence_wire_shield_look.allowed != allowed)
	{
		error(_error_log, "the host %s each player's own shield look (display.shield_look)",
			allowed ? "allows" : "does not allow");
	}
	opence_wire_shield_look.allowed = allowed;
	opence_wire_shield_look.heard = TRUE;
}

void opence_wire_shield_look_new_game(void)
{
	opence_wire_shield_look.allowed = FALSE;
	opence_wire_shield_look.heard = FALSE;
}

int opence_wire_shield_look_allowed(void)
{
	if (network_coop_active())
		return TRUE;
	/* (a host plays by its own permission, as it tells its clients) */
	if (game_connection() == _game_connection_network_server)
		return network_distributed_host_allows_shield_look();
	if (game_connection() != _game_connection_network_client)
		return TRUE;
	return opence_wire_shield_look.allowed;
}

/* ---------- the kill feed policy (message 114) */

static struct
{
	int allowed;
	int heard;
} opence_wire_kill_feed = { TRUE, FALSE };

void opence_wire_kill_feed_heard(int allowed)
{
	allowed = allowed != 0;
	if (!opence_wire_kill_feed.heard || opence_wire_kill_feed.allowed != allowed)
	{
		error(_error_log, "the host %s the kill feed (display.kill_feed)",
			allowed ? "leaves each player" : "turns off for everyone");
	}
	opence_wire_kill_feed.allowed = allowed;
	opence_wire_kill_feed.heard = TRUE;
}

void opence_wire_kill_feed_new_game(void)
{
	opence_wire_kill_feed.allowed = TRUE;
	opence_wire_kill_feed.heard = FALSE;
}

int opence_wire_kill_feed_allowed(void)
{
	/* (a host plays by its own policy, as it tells its clients) */
	if (game_connection() == _game_connection_network_server)
		return network_distributed_host_allows_kill_feed();
	if (game_connection() != _game_connection_network_client)
		return TRUE;
	/* (a host that never says, an older one, leaves each player their own) */
	return opence_wire_kill_feed.allowed;
}
