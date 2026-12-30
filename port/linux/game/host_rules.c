/*
HOST_RULES.C

The host's rules for its players' extras (docs/delta/peer.md, Host rules). The
game plays as the Xbox did by default; an extra that changes what a player
sees of the others (names above heads, a follow camera on them while
waiting to respawn) is the host's to allow, so that one rule holds for
everyone in the game:

- **A host** says its rules over Delta Peer (HOST_RULES) to each client
  that agreed to host_rules, when they change and every few seconds. A
  player's host reads config.toml (network.allow_player_names,
  network.allow_follow_camera); a dedicated
  server its settings (host_rules_set_*).
- **A client** plays by its host's rules as last heard (its own players'
  shots too: network.air_turn_aim, units.c). A host that says
  nothing (OpenCE's, an older Chupathingy, a console without Delta) gets
  the Xbox's rules: no extras.
- **A game played alone** (split screen, a campaign) is its own host's.

HOST_RULES also carries the host's team change rule (team_change.c), so a
client knows before asking whether its host takes team changes, whether
late joiners wait for the next game (late_join.c), and whether the host's
joins are locked (sv_lock).

Two rules are the host's alone, so nothing of them is sent and every
client, an OpenCE player's too, plays them as it is: the item respawn
(network.item_respawn: only the host places weapons and powerups,
game_engine.c) and the host spectating (network.host_spectates: the host's
own players never spawn, and watch through the follow camera). Both are off
by default.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "../src/delta_wire.h"
#ifdef HALO_GAME_BROWSER
#include "../src/delta_peer.h"
#define HOST_RULES_DELTA
#endif
#include "team_change.h"

#include "host_rules.h"

/* the platform layer's (port/linux/src/port_config.c) */
int config_boolean(char const *name);
long config_integer(char const *name);
unsigned long config_changes(void);
/* (network_server_manager.c's: the host's game record) */
struct network_game *network_game_server_get_game(struct network_game_server *server);
#ifdef HOST_RULES_DELTA
/* (delta_peer_game.c's: MOD_STATE told again, the lock in it) */
void delta_peer_game_moderation_roles_changed(void);
#endif

enum
{
	/* the longest item respawn (network.item_respawn), in seconds */
	HOST_RULES_ITEM_RESPAWN_MOST = 600,
	/* a lock outlives its game this long, then joins open again: hosting
	ended, or nobody else is in (a map's change or a moment between games
	is shorter) */
	HOST_RULES_LOCK_EMPTY_MILLISECONDS = 10 * 1000,
};

static struct
{
	/* a dedicated server's rules (else config.toml's) */
	boolean player_names_set;
	boolean player_names;
	boolean follow_camera_set;
	boolean follow_camera;
	boolean late_join_hold_set;
	boolean late_join_hold;
	boolean air_turn_aim_set;
	boolean air_turn_aim;
	/* (the host's, any host's) */
	boolean joins_locked;
	/* when nobody it keeps out could matter began (0: not now) */
	unsigned long lock_empty_since;
} host_rules;

void host_rules_set_player_names(boolean allowed)
{
	host_rules.player_names_set = TRUE;
	host_rules.player_names = allowed ? TRUE : FALSE;
}

void host_rules_set_follow_camera(boolean allowed)
{
	host_rules.follow_camera_set = TRUE;
	host_rules.follow_camera = allowed ? TRUE : FALSE;
}

void host_rules_set_late_join_hold(boolean wait)
{
	host_rules.late_join_hold_set = TRUE;
	host_rules.late_join_hold = wait ? TRUE : FALSE;
}

void host_rules_set_air_turn_aim(boolean fixed)
{
	host_rules.air_turn_aim_set = TRUE;
	host_rules.air_turn_aim = fixed ? TRUE : FALSE;
}

void host_rules_set_joins_locked(boolean locked)
{
	host_rules.joins_locked = locked ? TRUE : FALSE;
	host_rules.lock_empty_since = 0;
}

boolean host_rules_lock_has_players(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;

	/* (hosting ended: nobody to keep anyone from) */
	if (!game)
		return FALSE;
#ifdef HALO_SERVER
	/* (a dedicated server: anyone in, Custom Edition players too) */
	return game->player_count > 0;
#else
	/* (a player's host: someone of another machine) */
	return game->machine_count > 1;
#endif
}

/* (each frame) a lock ends when hosting does, or once nobody is in for a
while: a lock is for the players in the game, and never outlives them */
static void host_rules_lock_update(void)
{
	unsigned long now;

	if (!host_rules.joins_locked)
		return;
	if (host_rules_lock_has_players())
	{
		host_rules.lock_empty_since = 0;
		return;
	}
	now = system_milliseconds();
	if (!now)
		now = 1;
	if (!host_rules.lock_empty_since)
	{
		host_rules.lock_empty_since = now;
		return;
	}
	if (now - host_rules.lock_empty_since < HOST_RULES_LOCK_EMPTY_MILLISECONDS)
		return;
	host_rules_set_joins_locked(FALSE);
	error(_error_silent, "host rules: joins unlocked (nobody left in the game)");
#ifdef HOST_RULES_DELTA
	delta_peer_game_moderation_roles_changed();
#endif
}

boolean host_rules_joins_locked(void)
{
	return host_rules.joins_locked;
}

int host_rules_joins_locked_now(void)
{
	return host_rules.joins_locked ? 1 : 0;
}

boolean host_rules_delta_only(void)
{
#if defined(HALO_SERVER) && defined(HALO_GAME_BROWSER)
	/* (a dedicated server's delta_only: server_delta_only.c drops the
	Legacy machines; this only says so) */
	extern boolean server_delta_only(void);

	return server_delta_only();
#else
	/* (a player's host takes everyone) */
	return FALSE;
#endif
}

int host_rules_delta_only_now(void)
{
	return host_rules_delta_only() ? 1 : 0;
}

boolean host_rules_host_late_join_hold(void)
{
	if (host_rules.late_join_hold_set)
		return host_rules.late_join_hold;
	return config_boolean("network.late_join_hold") ? TRUE : FALSE;
}

boolean host_rules_host_air_turn_aim(void)
{
	if (host_rules.air_turn_aim_set)
		return host_rules.air_turn_aim;
	return config_boolean("network.air_turn_aim") ? TRUE : FALSE;
}

boolean host_rules_host_follow_camera(void)
{
	if (host_rules.follow_camera_set)
		return host_rules.follow_camera;
	return config_boolean("network.allow_follow_camera") ? TRUE : FALSE;
}

boolean host_rules_host_player_names(void)
{
	if (host_rules.player_names_set)
		return host_rules.player_names;
	return config_boolean("network.allow_player_names") ? TRUE : FALSE;
}

long host_rules_item_respawn_ticks(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static long seconds = 0;

	/* (read again only when the settings change: it is asked each tick) */
	if (read_at != config_changes())
	{
		long was = seconds;

		read_at = config_changes();
		seconds = PIN(config_integer("network.item_respawn"), 0, HOST_RULES_ITEM_RESPAWN_MOST);
		if (seconds != was)
		{
			if (seconds)
				error(_error_silent, "host rules: weapons and powerups respawn every %ld s", seconds);
			else
				error(_error_silent, "host rules: weapons and powerups respawn as the map sets");
		}
	}
	return seconds * TICKS_PER_SECOND;
}

boolean host_rules_host_spectates(long player_index)
{
#ifdef HALO_SERVER
	/* (a dedicated server has no players of its own) */
	(void)player_index;
	return FALSE;
#else
	static unsigned long read_at = (unsigned long)-1;
	static boolean spectates = FALSE;
	/* the player each local player was last logged watching as, NONE if not */
	static long told[MAXIMUM_LOCAL_PLAYERS] = { NONE, NONE, NONE, NONE };
	struct player_datum *player;

	HALO2({ int h3_film_host_watches(long player_index); int film = h3_film_host_watches(player_index); /* (a Halo 3 film played back: its host's player watches as when it was recorded, whatever game plays it back - halo2/h3_film.c) */ if (film >= 0) return film ? TRUE : FALSE; }) if (read_at != config_changes())
	{
		read_at = config_changes();
		spectates = config_boolean("network.host_spectates") ? TRUE : FALSE;
	}
	/* (a network game this machine hosts: not split screen, nor a client) */
	if (!spectates || player_index == NONE || !game_engine_running() || !global_network_game_server_get() ||
		network_game_is_splitscreen_local())
	{
		return FALSE;
	}
	player = player_try_and_get(player_index);
	if (!player || player->local_player_index < 0 || player->local_player_index >= MAXIMUM_LOCAL_PLAYERS)
		return FALSE;
	if (told[player->local_player_index] != player_index)
	{
		told[player->local_player_index] = player_index;
		error(_error_silent, "host rules: the host's player %d spectates", player->local_player_index + 1);
	}
	return TRUE;
#endif
}

/* whether this machine is a client of another's game (FALSE: it hosts, or
plays alone) */
static boolean host_rules_joined(void)
{
	return global_network_game_server_get() == NULL && global_network_game_client_get() != NULL;
}

#ifdef HOST_RULES_DELTA
/* the host's rules as its client heard them (FALSE: none heard) */
static boolean host_rules_heard(struct delta_wire_host_rules *rules)
{
	return delta_peer_game_host_rules(rules) != 0;
}
#endif

boolean host_rules_player_names(void)
{
#ifdef HOST_RULES_DELTA
	struct delta_wire_host_rules rules;
#endif

	if (!host_rules_joined())
		return host_rules_host_player_names();
#ifdef HOST_RULES_DELTA
	if (host_rules_heard(&rules))
		return (rules.flags & DELTA_WIRE_HOST_PLAYER_NAMES) != 0;
#endif
	return FALSE;
}

boolean host_rules_follow_camera(void)
{
#ifdef HOST_RULES_DELTA
	struct delta_wire_host_rules rules;
#endif

	if (!host_rules_joined())
		return host_rules_host_follow_camera();
#ifdef HOST_RULES_DELTA
	if (host_rules_heard(&rules))
		return (rules.flags & DELTA_WIRE_HOST_FOLLOW_CAMERA) != 0;
#endif
	return FALSE;
}

boolean host_rules_late_join_hold(void)
{
#ifdef HOST_RULES_DELTA
	struct delta_wire_host_rules rules;
#endif

	if (!host_rules_joined())
		return host_rules_host_late_join_hold();
#ifdef HOST_RULES_DELTA
	if (host_rules_heard(&rules))
		return (rules.flags & DELTA_WIRE_HOST_LATE_JOIN_HOLD) != 0;
#endif
	return FALSE;
}

boolean host_rules_air_turn_aim(void)
{
#ifdef HOST_RULES_DELTA
	struct delta_wire_host_rules rules;
#endif

	if (!host_rules_joined())
		return host_rules_host_air_turn_aim();
#ifdef HOST_RULES_DELTA
	if (host_rules_heard(&rules))
		return (rules.flags & DELTA_WIRE_HOST_AIR_TURN_AIM) != 0;
#endif
	return FALSE;
}

boolean host_rules_team_change(int *policy)
{
#ifdef HOST_RULES_DELTA
	struct delta_wire_host_rules rules;

	if (host_rules_joined() && host_rules_heard(&rules))
	{
		*policy = rules.team_change == DELTA_WIRE_HOST_TEAM_CHANGE_ALLOW ? _team_change_allow :
			rules.team_change == DELTA_WIRE_HOST_TEAM_CHANGE_BALANCED ? _team_change_balanced : _team_change_off;
		return TRUE;
	}
#endif
	*policy = _team_change_off;
	return FALSE;
}

void host_rules_update(void)
{
	host_rules_lock_update();
	{
#ifdef HOST_RULES_DELTA
	struct delta_wire_host_rules rules;
	int policy = team_change_host_policy();
	int margin = team_change_host_margin();

	csmemset(&rules, 0, sizeof(rules));
	if (host_rules_host_player_names())
		rules.flags |= DELTA_WIRE_HOST_PLAYER_NAMES;
	if (host_rules_host_follow_camera())
		rules.flags |= DELTA_WIRE_HOST_FOLLOW_CAMERA;
	if (host_rules_host_late_join_hold())
		rules.flags |= DELTA_WIRE_HOST_LATE_JOIN_HOLD;
	if (host_rules.joins_locked)
		rules.flags |= DELTA_WIRE_HOST_JOINS_LOCKED;
	if (host_rules_host_air_turn_aim())
		rules.flags |= DELTA_WIRE_HOST_AIR_TURN_AIM;
	if (host_rules_delta_only())
		rules.flags |= DELTA_WIRE_HOST_DELTA_ONLY;
	rules.team_change = (unsigned char)(policy == _team_change_allow ? DELTA_WIRE_HOST_TEAM_CHANGE_ALLOW :
		policy == _team_change_balanced ? DELTA_WIRE_HOST_TEAM_CHANGE_BALANCED : DELTA_WIRE_HOST_TEAM_CHANGE_OFF);
	rules.team_change_margin = (unsigned char)(margin < 0 ? 0 : margin > DELTA_WIRE_HOST_TEAM_CHANGE_MAXIMUM_MARGIN ?
		DELTA_WIRE_HOST_TEAM_CHANGE_MAXIMUM_MARGIN : margin);
	/* (sent only while this machine hosts: delta_peer_game.c's host frame;
	a client's Delta Peer logs what its host says) */
	delta_peer_game_set_host_rules(&rules);
#endif
	}
}
