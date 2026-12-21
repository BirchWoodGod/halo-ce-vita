/*
OPENCE_WIRE_GAME.C

The OpenCE compatibility wire's side that reads the game (opence_wire.h):
whether this machine's hosts read feature bits, and whether an optional rule
is on for the round being played.
*/

#include "cseries.h"
#include "errors.h"
#include "editor/editor_stubs.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_messages.h"
#include "networking/network_server_manager.h"
#include "networking/network_server_manager_internal.h"

#include "../../port/linux/include/halo_port_limits.h"

#include "opence_wire.h"
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "../../port/linux/game/network_rules.h"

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
		error(_error_log, "the host %s each player's own shield look (drawn as stock, as this build has no other)",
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
	if (network_coop_active() || game_connection() != _game_connection_network_client)
		return TRUE;
	return opence_wire_shield_look.allowed;
}
