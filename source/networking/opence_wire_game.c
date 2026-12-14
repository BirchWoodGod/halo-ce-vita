/*
OPENCE_WIRE_GAME.C

The OpenCE compatibility wire's side that reads the game (opence_wire.h):
whether this machine's hosts read feature bits, and whether an optional rule
is on for the round being played.
*/

#include "cseries.h"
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
