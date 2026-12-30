/*
SERVER_MATCHMAKING.C

A dedicated server in matchmaking mode (server_matchmaking.h; docs/delta/
control.md, Matchmaking; docs/delta/peer.md, Match tickets).

- **Idle.** The server hosts its playlist's first game as usual, but on no
  list and with the countdown held, so nobody plays there. Its status tells
  the site it is free, which playlists it plays, and (Halo 2, Halo 3) its
  set of files and its build stamp (h2_net_stamp.c): the site gives it only
  that set's playlists, and only players of that stamp.
- **Reserved.** The site's poll answer names a match: the server checks it
  can play the map and game type (else it refuses it, and the site tries
  another server), plays them next (dedicated_server_play), and makes a
  fresh invite, which only the match's players are given.
- **Waiting.** A machine that joins must show a good ticket for this match
  (Delta Peer's MATCH_TICKET, checked by server_link_check_ticket) within
  TICKET_WAIT, or it is dropped: at once when it would push out a reserved
  player (the game is full and more players wait for a ticket than the
  reserved places still open), within FULL_TICKET_WAIT while the game is
  full and reserved places are open (a match player may be waiting for
  that room), and within REFUSED_TICKET_WAIT when it was dropped before in
  this match for no ticket or no proof (one list for both). A profile's
  ticket counts only from a machine verified as that account (Delta Peer's
  bound proof) within IDENTITY_WAIT (REFUSED_IDENTITY_WAIT for a machine
  on that list), a guest's from anyone holding it; a machine
  waiting for its proof is dropped once another takes its slot. Its
  players go on the ticket's team. Once
  every reserved machine is in, or after START_WAIT with at least the
  match's minimum, the countdown runs; fewer than that, and the match ends
  unplayed, so its players go back to the queue.
- **Bots.** A match the site started short of its playlist's least (no
  one else searched in time) names the bots to add ("bots"). Once it
  starts, the multiplayer bots (mpbots_lobby.c) fill it: at most
  MATCH_BOTS_PER_PLAYER for each of its people in the game, never more than
  the site said, and never into a reserved player's place. A player who
  leaves takes their bots with them; all gone, the game ends as an empty
  one does. The status says the server can add them ("bots": true; not
  with HALO_DEDICATED_MATCHMAKING_BOTS=false, nor in a build without the
  bots), and the site starts a short match only on such a server.
- **Playing, done.** A player who leaves is marked as having quit; one who
  comes back shows a ticket again (the site makes a fresh one while the
  match is on), and a machine without one is dropped within
  PLAYING_TICKET_WAIT. Each player is counted for the slot their machine
  was admitted to, so their numbers never land on another account. As the
  game ends the server keeps the result (each player's account, team,
  score, kills, deaths, quit; a reserved player who never came is a no-show
  only when the server waited the whole START_WAIT for them, and never
  when their reserved place stayed open while the game was full, not
  crowded, for KEPT_OUT in all: they may have found no room) in its status
  until the site takes it
  (match_done); back in the lobby, everyone is dropped and the invite
  changes. The site cancels a match that has not started (match_cancel).

The site is told within a second or two of each change (the status is sent
again at once). No address of anyone is told or logged: machines are known
here by their index, players by the account their ticket names. A machine
dropped for no ticket or no proof (showing none, not verified as its
ticket's account, or verified as another) is remembered until the match
ends, on one list (in
memory, as hashes of the moderator key its game proved and of its address;
never its hardware ID, which a client says of itself), so that it gets no
second full wait; none of it is logged or told. A ticket is always looked
at first: a good one lets its machine in however it was known before.
*/

#ifdef HALO_GAME_BROWSER

#include "halo_port_features.h"
#include "cseries.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_game_protocol.h"
#include "networking/network_server_manager.h"
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/server_admin.h"
#include "../../../linux/host/server_matchmaking.h"
#include "../../../linux/host/server_moderation.h"

/* (cseries_windows.c's: the game's clock, in milliseconds) */
unsigned long system_milliseconds(void);

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef HALO_SERVER

#include "../../../linux/host/server_link.h"
#include "../../../linux/host/server_votes.h"
#include "../../../linux/game/content_sha256.h"
#include "halo_map_families.h"
#ifdef HALO_HALO2
#include "halo2_mode.h"
#include "../../../linux/src/halo2_files.h"
/* (port/linux/game/halo2/h2_match_loadout.c) the match's starting weapons
on a Halo 2 or Halo 3 level ("br"; "" the game type's own) */
void h2_match_loadout_set(char const *name);
#endif
#if HALO_MPBOTS
#include "mpbots.h"
#endif

/* (posix_files.c's) a game path ("d:\\maps\\x.map") as this computer's */
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
/* (cache_files.c's) the Xbox maps' folder, as a game path */
char const *cache_files_map_directory(void);
/* (port/linux/src/log_address.c) the log's addresses masked */
void log_address_set_masked(int on);
/* (port/linux/game/chat.c) the welcome each Chupathingy player is sent once */
void chat_host_set_welcome(char const *text);

/* (network_server_manager_internal.h's) */
word network_game_server_get_state(struct network_game_server *server, short *state_data);
struct network_game *network_game_server_get_game(struct network_game_server *server);
boolean network_game_server_lobby_is_open(struct network_game_server *server);
boolean network_game_server_game_is_loading(struct network_game_server *server);
/* (internet play's, port/linux/src/p2p.c) */
int p2p_hosting_invite(char *text, int size);
void p2p_new_invite(void);
/* (Delta Peer's, port/linux/src/delta_peer_game.c) */
void delta_peer_game_set_match_host(int on);
int delta_peer_game_machine_match_ticket(int machine_index, unsigned char *ticket, unsigned int *serial);
int delta_peer_game_machine_verified_account(int machine_index, unsigned char *account);
/* (port/linux/game/chat.h) */
int chat_host_notice(int machine_index, char const *text);
void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	/* a machine with no ticket this long after it joined is dropped (while
	the match waits for its players; while it is played, a machine that
	joins has PLAYING_TICKET_WAIT: Delta Peer says hello only once the game
	took the machine, so the ticket comes a moment after it) */
	TICKET_WAIT_MILLISECONDS = CONTROL_LINK_MATCH_TICKET_WAIT,
	PLAYING_TICKET_WAIT_MILLISECONDS = CONTROL_LINK_MATCH_PLAYING_WAIT,
	/* a profile's good ticket waits this long for its machine to be
	verified as that account (well past Delta Peer's proof gap,
	DELTA_PEER_IDENTITY_PROOF_GAP, 10 s: a proof lost on the way is sent
	again in time) */
	IDENTITY_WAIT_MILLISECONDS = CONTROL_LINK_MATCH_IDENTITY_WAIT,
	/* a machine dropped before in this match for no ticket or no proof,
	back again: this long for its ticket, not the whole wait */
	REFUSED_TICKET_WAIT_MILLISECONDS = CONTROL_LINK_MATCH_REFUSED_WAIT,
	/* a machine without a ticket while the game is full and reserved places
	are still open (a match player may be shut out by it): this long, enough
	for Delta Peer's hello and the ticket */
	FULL_TICKET_WAIT_MILLISECONDS = CONTROL_LINK_MATCH_FULL_WAIT,
	/* a profile's ticket from a machine dropped before in this match for
	no ticket or no proof: this long for the proof (just past one proof
	gap), not IDENTITY_WAIT */
	REFUSED_IDENTITY_WAIT_MILLISECONDS = CONTROL_LINK_MATCH_REFUSED_IDENTITY_WAIT,
	/* machines dropped for no ticket or no proof, remembered in a match (each
	by up to MACHINE_MARKS marks) */
	MAXIMUM_REFUSED = 128,
	MACHINE_MARKS = 2,
	/* the match starts with whoever is in (at least its minimum) this long
	after its invite was made, else it ends unplayed */
	START_WAIT_MILLISECONDS = 45000,
	/* a reservation whose lobby isn't up this long after it was taken is
	refused */
	HOST_WAIT_MILLISECONDS = 30000,
	/* a result the site never takes is let go after this long */
	DONE_WAIT_MILLISECONDS = 300000,
	/* a drop that could not be done yet (the machine still joining) tried
	again this much later */
	DROP_RETRY_MILLISECONDS = 1000,
	MAXIMUM_MACHINES = HALO_PORT_MAXIMUM_NETWORK_MACHINES,
	MAXIMUM_SLOTS = SERVER_LINK_MATCH_PLAYERS,
	/* a match started short: the most bots for each of its people */
	MATCH_BOTS_PER_PLAYER = 3,
	PLAYLISTS_SIZE = 256,
	RESULT_SIZE = 8192,
};

enum
{
	_state_idle = 0,
	_state_reserved,
	_state_waiting,
	_state_playing,
	_state_done,
};

static char const *const state_names[] = { "idle", "reserved", "waiting", "playing", "done" };

#define MATCHMAKING_NOTICE "This game is for matchmaking."

/* (network_server_manager.c's server states, as dedicated.c has them) */
enum
{
	SERVER_STATE_PREGAME = 0,
	SERVER_STATE_INGAME = 1,
	SERVER_STATE_POSTGAME = 2,
};

/* ---------- globals */

static struct
{
	boolean initialized;
	boolean active;
	/* the server adds bots to a match started short (the site's "bots") */
	boolean bots;
	char playlists[PLAYLISTS_SIZE];
	int state;
	unsigned long state_time;
	/* the match taken (state past idle) */
	struct server_link_match match;
	char invite[128];
	/* the last match refused, and why; the last one finished, waiting for
	the site to take its result */
	char refused_id[SERVER_LINK_MATCH_ID_SIZE];
	char refused_reason[96];
	char done_id[SERVER_LINK_MATCH_ID_SIZE];
	char result[RESULT_SIZE];
	boolean changed;
	boolean started;
	unsigned long start_time;
	/* the playlist's veto (the site's "veto"): running, done (the pick
	stands, or none was offered), and the next picks used */
	boolean veto_running;
	boolean veto_done;
	int picks_used;
	/* the match started (or ended unplayed) only after waiting the whole
	START_WAIT: those who never came are no-shows */
	boolean waited;
	/* how long each reserved place stayed open while the game was full (not
	crowded): one held out long enough is never a no-show
	(control_link_match_note_room) */
	struct control_link_match_room room;
	/* each machine index of the game */
	struct
	{
		boolean present;
		unsigned long seen_time;
		boolean admitted;
		unsigned int serial;
		int slot;
		int team;
		int players;
		unsigned char account[16];
		boolean told;
		unsigned long drop_time;
		boolean refused;
		/* a profile's good ticket, waiting for the machine to be verified
		as its account (slot, team, players and account kept above) */
		boolean pending;
		unsigned long pending_time;
	} machines[MAXIMUM_MACHINES];
	/* the marks (machine_marks) of machines refused in this match */
	unsigned long long refused[MAXIMUM_REFUSED];
	long refused_count;
	/* each player datum's slot (1 + the slot; 0 none), kept as its machine
	was admitted: datum is the datum index it was kept for */
	struct
	{
		long datum;
		int slot;
	} player_slots[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	/* each reserved slot: whether its machine came, and whether it left the
	game while it was played */
	struct
	{
		boolean arrived;
		boolean quit;
	} slots[MAXIMUM_SLOTS];
} matchmaking;

enum
{
	/* a map's file read this much a frame while it is hashed (only while the
	server is idle: a match's frames are never held up) */
	DONATE_HASH_STEP = 4 * 1024 * 1024,
	DONATE_DIGEST_SIZE = 2 * CONTENT_SHA256_SIZE + 1,
	DONATE_PATH_SIZE = 1024,
};

/* a donated server (HALO_DEDICATED_DONATE; docs/delta/control.md, Donated
servers): the network it is donated to, its donor's handle and invite; the
network's word (its state, the line its players are shown); the maps the
network asked about and their digests, hashed a little each frame while the
server is idle */
static struct
{
	boolean active;
	char network[128];
	char handle[32];
	char invite[SERVER_LINK_DONATE_INVITE_SIZE];
	char state[SERVER_LINK_DONATE_STATE_SIZE];
	char line[SERVER_LINK_DONATE_LINE_SIZE];
	int map_count;
	struct
	{
		char name[SERVER_LINK_DONATE_MAP_SIZE];
		/* "" until hashed; "missing" when the server has no such file */
		char digest[DONATE_DIGEST_SIZE];
	} maps[SERVER_LINK_DONATE_WANTED];
	/* the map being hashed (its index; -1 none) and its file */
	int hashing;
	FILE *file;
	struct content_sha256 context;
	char problems[SERVER_LINK_DONATE_PROBLEMS * SERVER_LINK_DONATE_PROBLEM_SIZE];
} donate;

/* ---------- private code */

static void initialize(
	void)
{
	char const *playlists = getenv("HALO_DEDICATED_MATCHMAKING");

	matchmaking.initialized = TRUE;
	if (!playlists || !playlists[0] || !getenv("HALO_DEDICATED") || !getenv("HALO_DEDICATED")[0])
		return;
	snprintf(matchmaking.playlists, sizeof(matchmaking.playlists), "%s", playlists);
	matchmaking.active = TRUE;
#if HALO_MPBOTS
	{
		char const *bots = getenv("HALO_DEDICATED_MATCHMAKING_BOTS");

		matchmaking.bots = !bots || !(!strcmp(bots, "false") || !strcmp(bots, "0") || !strcmp(bots, "no"));
	}
#endif
	matchmaking.state = _state_idle;
	matchmaking.changed = TRUE;
	platform_log("matchmaking: this server plays the site's matches (%s); it is on no list", playlists);
	/* (donated: server_platform.c checked the settings before anything
	started; the welcome is the network's line alone) */
	{
		char const *network = getenv("HALO_DEDICATED_DONATE");

		if (network && network[0])
		{
			char why[256];

			if (!server_link_donate_check(network, getenv("HALO_DEDICATED_DONATE_HANDLE"),
				getenv("HALO_DEDICATED_DONATE_INVITE"), donate.invite, why, (int)sizeof(why)))
			{
				platform_log("matchmaking: not donated: %s", why);
				return;
			}
			donate.active = TRUE;
			donate.hashing = -1;
			log_address_set_masked(1);
			snprintf(donate.network, sizeof(donate.network), "%s", network);
			snprintf(donate.handle, sizeof(donate.handle), "%s", getenv("HALO_DEDICATED_DONATE_HANDLE"));
			snprintf(donate.state, sizeof(donate.state), "pending");
			chat_host_set_welcome("");
			platform_log("matchmaking: donated to %s's matchmaking; it takes matches once the network's staff "
				"approve it", donate.network);
		}
	}
}

/* ---------- donated servers */

static void hex(unsigned char const *bytes, long count, char *text);
static void put(char *text, long size, long *length, char const *format, ...);

/* a map's file as this computer has it (the name as the site writes it:
"bloodgulch", "dangercanyon@ce", Halo 2's or Halo 3's "lockout"): 1, else 0 */
static int donate_map_path(
	char const *name,
	char *path,
	unsigned long size)
{
	char game_path[DONATE_PATH_SIZE];
	char file[64];
	short family;

	if (!server_link_donate_map_valid(name))
		return 0;
#ifdef HALO_HALO2
	if (halo2_mode_active())
	{
		char folder[DONATE_PATH_SIZE];
		int found = halo2_mode_game() == 3 ? halo3_files_folder(folder, sizeof(folder)) :
			halo2_files_folder(folder, sizeof(folder));
		size_t length = strlen(folder);

		if (!found || strchr(name, '@'))
			return 0;
		while (length && (folder[length - 1] == '/' || folder[length - 1] == '\\'))
			folder[--length] = 0;
		snprintf(path, size, "%s/%s.map", folder, name);
		return 1;
	}
#endif
	family = map_family_parse(name, file, sizeof(file));
	if (family == _map_family_xbox)
	{
		snprintf(game_path, sizeof(game_path), "%s%s.map", cache_files_map_directory(), file);
		platform_translate_path(game_path, path, size);
		return 1;
	}
#ifdef HALO_CUSTOM_EDITION
	if (map_family_find(family, file, game_path, sizeof(game_path)))
	{
		platform_translate_path(game_path, path, size);
		return 1;
	}
#endif
	return 0;
}

/* the network's word: its state, its line (the welcome), the maps it asks
about (those it asked before keep their digests) */
static void donate_take(
	struct server_link_donate const *word)
{
	int index, kept;

	if (strcmp(donate.state, word->state))
	{
		platform_log("matchmaking: the network says this donated server is %s", word->state);
		if (!strcmp(word->state, "wrong_network") || !strcmp(word->state, "invite") || !strcmp(word->state, "off"))
		{
			platform_log("matchmaking: %s", !strcmp(word->state, "wrong_network") ? "the site is not the network "
				"named by --donate" : !strcmp(word->state, "invite") ? "the invite is not one of the network's, or "
				"another server used it" : "the network takes no donated servers now");
		}
	}
	snprintf(donate.state, sizeof(donate.state), "%s", word->state);
	{
		char problems[sizeof(donate.problems)] = "";
		size_t length = 0;

		for (index = 0; index < word->problem_count; index++)
		{
			length += (size_t)snprintf(problems + length, sizeof(problems) - length, "%s%s", index ? ", " : "",
				word->problems[index]);
			if (length >= sizeof(problems))
				break;
		}
		if (strcmp(problems, donate.problems))
		{
			snprintf(donate.problems, sizeof(donate.problems), "%s", problems);
			if (problems[0])
				platform_log("matchmaking: the network's checks found: %s", problems);
		}
	}
	/* (the line: the network's, approved by its staff; "" takes it away) */
	if (strcmp(donate.line, word->line))
	{
		snprintf(donate.line, sizeof(donate.line), "%s", word->line);
		chat_host_set_welcome(donate.line);
		platform_log(donate.line[0] ? "matchmaking: players are told who donated this server" :
			"matchmaking: no donor line for now");
	}
	/* (the maps asked about: a new list keeps what was hashed of it) */
	{
		static char names[SERVER_LINK_DONATE_WANTED][SERVER_LINK_DONATE_MAP_SIZE];
		static char digests[SERVER_LINK_DONATE_WANTED][DONATE_DIGEST_SIZE];
		boolean same = word->wanted_count == donate.map_count;

		for (index = 0; same && index < word->wanted_count; index++)
			same = !strcmp(word->wanted[index], donate.maps[index].name);
		if (same)
			return;
		for (index = 0; index < word->wanted_count; index++)
		{
			snprintf(names[index], sizeof(names[index]), "%s", word->wanted[index]);
			digests[index][0] = 0;
			for (kept = 0; kept < donate.map_count; kept++)
			{
				if (!strcmp(donate.maps[kept].name, names[index]) && kept != donate.hashing)
					snprintf(digests[index], sizeof(digests[index]), "%s", donate.maps[kept].digest);
			}
		}
		if (donate.file)
			fclose(donate.file);
		donate.file = NULL;
		donate.hashing = -1;
		for (index = 0; index < word->wanted_count; index++)
		{
			snprintf(donate.maps[index].name, sizeof(donate.maps[index].name), "%s", names[index]);
			snprintf(donate.maps[index].digest, sizeof(donate.maps[index].digest), "%s", digests[index]);
		}
		donate.map_count = word->wanted_count;
		matchmaking.changed = TRUE;
	}
}

/* (each frame, while idle) a little more of the maps' files hashed */
/* (the host's own fopen: donate_map_path's paths are the host's already,
and the port's fopen would translate them again as Xbox paths) */
#ifdef fopen
#undef fopen
#endif

static void donate_hash_step(
	void)
{
	static unsigned char buffer[64 * 1024];
	size_t total = 0;

	if (donate.hashing < 0)
	{
		int index;

		for (index = 0; index < donate.map_count && donate.maps[index].digest[0]; index++)
			;
		if (index >= donate.map_count)
			return;
		{
			char path[DONATE_PATH_SIZE];
			int named = donate_map_path(donate.maps[index].name, path, sizeof(path));

			donate.file = named ? fopen(path, "rb") : NULL;
			/* (the donor's own log says where it looked) */
			if (!donate.file)
				platform_log("matchmaking: the network asked about %s, which this server doesn't have%s%s",
					donate.maps[index].name, named ? ": no file at " : " (not a map it can play)", named ? path : "");
		}
		if (!donate.file)
		{
			snprintf(donate.maps[index].digest, sizeof(donate.maps[index].digest), "missing");
			matchmaking.changed = TRUE;
			return;
		}
		donate.hashing = index;
		content_sha256_begin(&donate.context);
	}
	while (total < DONATE_HASH_STEP)
	{
		size_t got = fread(buffer, 1, sizeof(buffer), donate.file);

		if (got)
			content_sha256_add(&donate.context, buffer, got);
		total += got;
		if (got < sizeof(buffer))
		{
			unsigned char digest[CONTENT_SHA256_SIZE];
			int failed = ferror(donate.file) != 0;

			fclose(donate.file);
			donate.file = NULL;
			content_sha256_end(&donate.context, digest);
			if (failed)
				snprintf(donate.maps[donate.hashing].digest, DONATE_DIGEST_SIZE, "missing");
			else
				hex(digest, CONTENT_SHA256_SIZE, donate.maps[donate.hashing].digest);
			donate.hashing = -1;
			matchmaking.changed = TRUE;
			return;
		}
	}
}

/* the "donate" member of the status: the network, the handle, the invite,
the maps' digests as far as they are hashed; and, until the network approves
the server, its game's invite, for the network's reachability check */
const char *updater_version(void);

static void donate_status_json(
	char *text,
	long size,
	long *length)
{
	int index;
	boolean hashing = FALSE;
	char build[32];
	const char *version = updater_version();

	/* (the build, as the network's build check reads it: its version, kept
	only as plain characters) */
	for (index = 0; version && version[index] && index < (int)sizeof(build) - 1; index++)
	{
		char character = version[index];

		build[index] = character > ' ' && character < 127 && character != '"' && character != '\\' ? character : '?';
	}
	build[index] = 0;
	put(text, size, length, ", \"donate\": {\"network\": \"%s\", \"handle\": \"%s\", \"invite\": \"%s\", "
		"\"build\": \"%s\", \"maps\": {", donate.network, donate.handle, donate.invite, build);
	for (index = 0; index < donate.map_count; index++)
	{
		if (!donate.maps[index].digest[0])
		{
			hashing = TRUE;
			continue;
		}
		put(text, size, length, "%s\"%s\": \"%s\"", *length && text[*length - 1] == '{' ? "" : ", ",
			donate.maps[index].name, donate.maps[index].digest);
	}
	put(text, size, length, "}, \"hashing\": %s", hashing ? "true" : "false");
	if (strcmp(donate.state, "approved") && strcmp(donate.state, "suspended") && matchmaking.state == _state_idle)
	{
		char invite[128];

		if (p2p_hosting_invite(invite, (int)sizeof(invite)))
		{
			char const *at;

			put(text, size, length, ", \"game\": \"");
			for (at = invite; *at; at++)
			{
				if ((*at >= '0' && *at <= '9') || (*at >= 'a' && *at <= 'f'))
					put(text, size, length, "%c", *at);
			}
			put(text, size, length, "\"");
		}
	}
	put(text, size, length, "}");
}

static void set_state(
	int state)
{
	if (matchmaking.state != state)
		error(_error_silent, "matchmaking: %s -> %s", state_names[matchmaking.state], state_names[state]);
	matchmaking.state = state;
	matchmaking.state_time = system_milliseconds();
	matchmaking.changed = TRUE;
}

/* whether a playlist is one the server plays (its list, comma separated) */
static boolean plays(
	char const *playlist)
{
	char const *at = matchmaking.playlists;
	size_t length = strlen(playlist);

	while (*at)
	{
		size_t word = strcspn(at, ", ");

		if (word == length && !strncmp(at, playlist, length))
			return TRUE;
		at += word;
		at += strspn(at, ", ");
	}
	return FALSE;
}

static void hex(
	unsigned char const *bytes,
	long count,
	char *text)
{
	static char const digits[] = "0123456789abcdef";
	long index;

	for (index = 0; index < count; index++)
	{
		text[2 * index] = digits[bytes[index] >> 4];
		text[2 * index + 1] = digits[bytes[index] & 15];
	}
	text[2 * count] = 0;
}

static void forget_machines(
	void)
{
	csmemset(matchmaking.machines, 0, sizeof(matchmaking.machines));
	csmemset(matchmaking.slots, 0, sizeof(matchmaking.slots));
	csmemset(matchmaking.refused, 0, sizeof(matchmaking.refused));
	matchmaking.refused_count = 0;
	csmemset(matchmaking.player_slots, 0, sizeof(matchmaking.player_slots));
	matchmaking.waited = FALSE;
	csmemset(&matchmaking.room, 0, sizeof(matchmaking.room));
}

static unsigned long long mark_of(
	char kind,
	void const *bytes,
	long size)
{
	unsigned char const *at = (unsigned char const *)bytes;
	unsigned long long hash = 1469598103934665603ULL ^ (unsigned char)kind;
	long index;

	for (index = 0; index < size; index++)
		hash = (hash ^ at[index]) * 1099511628211ULL;
	return hash ? hash : 1;
}

/* what a machine is known by (0 for each it hasn't): a hash of the
moderator key its game proved (a Delta client's, the same each time it
joins, and not another's to claim) and of its address (which a tunneled
join may change). Never its hardware ID: a client says that of itself, so
anyone could claim another's, and cloned systems share one */
static void machine_marks(
	long machine_index,
	unsigned long long *marks)
{
	unsigned char key[32];
	unsigned long address = network_game_server_machine_address(machine_index);

	marks[0] = server_moderation_machine_key(machine_index, key) ? mark_of('k', key, sizeof(key)) : 0;
	marks[1] = address ? mark_of('a', &address, sizeof(address)) : 0;
}

/* whether a machine was refused before in this match */
static boolean refused_before(
	long machine_index)
{
	unsigned long long marks[MACHINE_MARKS];
	long index, mark;

	machine_marks(machine_index, marks);
	for (index = 0; index < matchmaking.refused_count; index++)
	{
		for (mark = 0; mark < MACHINE_MARKS; mark++)
		{
			if (marks[mark] && matchmaking.refused[index] == marks[mark])
				return TRUE;
		}
	}
	return FALSE;
}

/* every machine in the game dropped (the match over or cancelled), and a
fresh invite, so the last one lets no one in */
static void clear_game(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long index;

	if (game)
	{
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
		{
			struct network_player *player = &game->players[index];

			if (network_player_is_valid(player))
				(void)network_game_server_drop_machine(player->machine_index, _rejection_code_game_is_closed);
		}
	}
	forget_machines();
	p2p_new_invite();
	matchmaking.invite[0] = 0;
	matchmaking.started = FALSE;
	matchmaking.veto_running = FALSE;
	matchmaking.veto_done = FALSE;
	matchmaking.picks_used = 0;
	server_votes_veto_stop();
	server_link_use_match(NULL);
	dedicated_server_hold_countdown(TRUE);
}

static void go_idle(
	void)
{
	clear_game();
	csmemset(&matchmaking.match, 0, sizeof(matchmaking.match));
#ifdef HALO_HALO2
	/* (the idle game plays the game type's own weapons) */
	h2_match_loadout_set("");
#endif
	set_state(_state_idle);
}

static void refuse(
	struct server_link_match const *match,
	char const *reason)
{
	snprintf(matchmaking.refused_id, sizeof(matchmaking.refused_id), "%s", match->id);
	snprintf(matchmaking.refused_reason, sizeof(matchmaking.refused_reason), "%s", reason);
	matchmaking.changed = TRUE;
	error(_error_silent, "matchmaking: refused a match (%s on %s): %s", match->game_type, match->map, reason);
}

/* a reservation the site gave */
/* the site's reservation again for the match taken, with players who
searched later (control_link_match_grows) */
static void grow_match(
	struct server_link_match const *match)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	int index, kept = 0, players = 0;
	boolean same_setup;

	if (match->player_count <= matchmaking.match.player_count)
		return;
	same_setup = !strcmp(match->playlist, matchmaking.match.playlist) && !strcmp(match->map, matchmaking.match.map) &&
		!strcmp(match->game_type, matchmaking.match.game_type) && !strcmp(match->loadout, matchmaking.match.loadout) &&
		match->teams == matchmaking.match.teams;
	for (index = 0; index < matchmaking.match.player_count && index < match->player_count; index++)
	{
		if (!memcmp(&match->players[index], &matchmaking.match.players[index], sizeof(match->players[index])))
			kept++;
	}
	for (index = 0; index < match->player_count; index++)
		players += match->players[index].players;
	if (!control_link_match_grows(matchmaking.state == _state_waiting || matchmaking.state == _state_playing,
		same_setup, kept, matchmaking.match.player_count, match->player_count, players,
		game ? (int)game->maximum_players : 0))
	{
		error(_error_silent, "matchmaking: the site's match again with %d machines, not taken", match->player_count);
		return;
	}
	error(_error_silent, "matchmaking: the match grew from %d to %d machines (later searchers)",
		matchmaking.match.player_count, match->player_count);
	matchmaking.match.player_count = match->player_count;
	memcpy(matchmaking.match.players, match->players, sizeof(matchmaking.match.players));
	matchmaking.match.bots = match->bots;
	matchmaking.changed = TRUE;
}

static void take_match(
	struct server_link_match const *match)
{
	char reason[160];
	unsigned long now = (unsigned long)time(NULL);

	/* (the match taken, again: more players, who searched later, fill its
	open places, and the bots make room: server_matchmaking_bots counts
	the reserved places. Else nothing new: the site sends it with each
	answer until the status shows it) */
	if (!strcmp(match->id, matchmaking.match.id))
	{
		grow_match(match);
		return;
	}
	if (!strcmp(match->id, matchmaking.refused_id) ||
		!strcmp(match->id, matchmaking.done_id))
	{
		return;
	}
	if (matchmaking.state != _state_idle)
	{
		refuse(match, "busy");
		return;
	}
	if (match->expires && match->expires <= now)
	{
		refuse(match, "expired");
		return;
	}
	if (!plays(match->playlist))
	{
		refuse(match, "not one of this server's playlists");
		return;
	}
	/* (a donated server plays only once its network approved it) */
	if (donate.active && strcmp(donate.state, "approved"))
	{
		refuse(match, "a donated server not approved yet");
		return;
	}
	if (!dedicated_server_can_play(match->map, match->game_type, reason, sizeof(reason)))
	{
		refuse(match, reason);
		return;
	}
	matchmaking.match = *match;
	server_link_use_match(match->id);
	forget_machines();
	dedicated_server_hold_countdown(TRUE);
#ifdef HALO_HALO2
	/* (the site's starting weapons for the match: the battle rifle start, or
	the game type's own; a Halo 1 game has none of it) */
	h2_match_loadout_set(match->loadout);
#endif
	dedicated_server_play(match->map, match->game_type);
	p2p_new_invite();
	matchmaking.invite[0] = 0;
	matchmaking.started = FALSE;
	matchmaking.veto_running = FALSE;
	matchmaking.veto_done = match->vetoes < 1 || match->pick_count < 1;
	matchmaking.picks_used = 0;
	set_state(_state_reserved);
	error(_error_silent, "matchmaking: took a match: %s on %s%s%s, %ld machines, at least %d players, %d bots",
		match->game_type, match->map, match->loadout[0] ? ", loadout " : "", match->loadout, (long)match->player_count,
		match->minimum_players, matchmaking.bots ? match->bots : 0);
}

/* the playlist's veto, once the match's players are in (Halo 3's: the pick
shown, then vetoed or played; server_votes.c): TRUE while it holds the
countdown. A passed veto plays the next pick the server can play; with
none left, the pick stands */
static boolean veto_holds(
	void)
{
	int result;

	if (matchmaking.veto_done)
		return FALSE;
	if (!matchmaking.veto_running)
	{
		matchmaking.veto_running = server_votes_veto_start(matchmaking.match.map, matchmaking.match.game_type,
			matchmaking.match.vetoes, matchmaking.match.veto_seconds, matchmaking.match.veto_percent);
		if (!matchmaking.veto_running)
			matchmaking.veto_done = TRUE;
		return matchmaking.veto_running;
	}
	result = server_votes_veto_result();
	if (result == SERVER_VOTES_VETO_PASSED)
	{
		char reason[160];

		while (matchmaking.picks_used < matchmaking.match.pick_count)
		{
			int pick = matchmaking.picks_used++;
			char const *map = matchmaking.match.pick_maps[pick];
			char const *game_type = matchmaking.match.pick_game_types[pick];

			if (!dedicated_server_can_play(map, game_type, reason, sizeof(reason)))
			{
				error(_error_silent, "matchmaking: the veto's next pick %s on %s can't be played here: %s", game_type,
					map, reason);
				continue;
			}
			error(_error_silent, "matchmaking: vetoed; next: %s on %s", game_type, map);
			snprintf(matchmaking.match.map, sizeof(matchmaking.match.map), "%s", map);
			snprintf(matchmaking.match.game_type, sizeof(matchmaking.match.game_type), "%s", game_type);
			dedicated_server_play(map, game_type);
			server_votes_veto_next(map, game_type);
			matchmaking.changed = TRUE;
			return TRUE;
		}
		error(_error_silent, "matchmaking: vetoed, but no next pick can be played here; the pick stands");
		result = SERVER_VOTES_VETO_STANDS;
	}
	if (result == SERVER_VOTES_VETO_RUNNING)
		return TRUE;
	server_votes_veto_stop();
	matchmaking.veto_running = FALSE;
	matchmaking.veto_done = TRUE;
	return FALSE;
}

/* a machine dropped, told why once (FALSE: not yet, it is still joining);
remember: no ticket or no proof (it showed no ticket, or a profile's
ticket it was never verified for, or verified as another account), so it
gets no second full wait in this match, on one list (any other reason, a
ticket that failed its check, a slot taken, leaves it nothing to answer
for) */
static boolean drop_machine(
	long machine_index,
	char const *why,
	boolean remember)
{
	unsigned long now = system_milliseconds();

	if (matchmaking.machines[machine_index].drop_time &&
		now - matchmaking.machines[machine_index].drop_time < DROP_RETRY_MILLISECONDS)
	{
		return FALSE;
	}
	matchmaking.machines[machine_index].drop_time = now;
	if (remember && !matchmaking.machines[machine_index].refused)
	{
		unsigned long long marks[MACHINE_MARKS];
		long mark;

		matchmaking.machines[machine_index].refused = TRUE;
		machine_marks(machine_index, marks);
		for (mark = 0; mark < MACHINE_MARKS; mark++)
		{
			if (marks[mark] && matchmaking.refused_count < MAXIMUM_REFUSED)
				matchmaking.refused[matchmaking.refused_count++] = marks[mark];
		}
	}
	if (!matchmaking.machines[machine_index].told)
	{
		matchmaking.machines[machine_index].told = TRUE;
		(void)chat_host_notice((int)machine_index, MATCHMAKING_NOTICE);
		error(_error_silent, "matchmaking: dropping machine #%ld: %s", machine_index, why);
	}
	return network_game_server_drop_machine(machine_index, _rejection_code_game_is_closed);
}

static boolean drop(
	long machine_index,
	char const *why)
{
	return drop_machine(machine_index, why, FALSE);
}

/* how many of the game's players each machine has, into counts */
static void machine_players(
	struct network_game *game,
	short *counts)
{
	long index;

	csmemset(counts, 0, sizeof(short) * MAXIMUM_MACHINES);
	if (!game)
		return;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *player = &game->players[index];

		if (network_player_is_valid(player) && player->machine_index >= 0 && player->machine_index < MAXIMUM_MACHINES)
			counts[player->machine_index]++;
	}
}

/* the machine is one of the server's own bots (mpbots_lobby.c's: a
virtual machine that needs no ticket) */
static boolean machine_is_bot(
	long machine)
{
#if HALO_MPBOTS
	return mpbots_machine_is_bot(machine) ? TRUE : FALSE;
#else
	(void)machine;
	return FALSE;
#endif
}

/* a machine let in to its ticket's slot (FALSE: the slot is another
machine's) */
static boolean admit_machine(
	long machine,
	unsigned char const *account,
	int slot,
	int team,
	int players)
{
	long other;

	/* (a slot is one machine's at a time: the same account may come back
	into it once its machine has left) */
	for (other = 0; other < MAXIMUM_MACHINES; other++)
	{
		if (other != machine && matchmaking.machines[other].admitted && matchmaking.machines[other].slot == slot)
			return FALSE;
	}
	matchmaking.machines[machine].admitted = TRUE;
	matchmaking.machines[machine].pending = FALSE;
	matchmaking.machines[machine].slot = slot;
	matchmaking.machines[machine].team = team;
	matchmaking.machines[machine].players = players;
	csmemcpy(matchmaking.machines[machine].account, account, 16);
	matchmaking.slots[slot].arrived = TRUE;
	matchmaking.slots[slot].quit = FALSE;
	matchmaking.changed = TRUE;
	error(_error_silent, "matchmaking: machine #%ld took slot %d (%s, %d player%s)", machine, slot,
		team < 0 ? "no team" : team == 0 ? "red" : "blue", players, players == 1 ? "" : "s");
	return TRUE;
}

/* the players the reserved slots still need that no machine in the game
has claimed (admitted to it, or holding its good ticket while its proof
comes) */
static long reserved_places_open(
	void)
{
	long index, machine, open = 0;

	for (index = 0; index < matchmaking.match.player_count; index++)
	{
		int slot = matchmaking.match.players[index].slot;

		if (matchmaking.slots[slot].arrived)
			continue;
		for (machine = 0; machine < MAXIMUM_MACHINES; machine++)
		{
			if (matchmaking.machines[machine].pending && matchmaking.machines[machine].slot == slot)
				break;
		}
		if (machine == MAXIMUM_MACHINES)
			open += matchmaking.match.players[index].players;
	}
	return open;
}

/* whether machines without a ticket push out reserved players: the game
has no place left, and they have more players than the reserved places
no machine claimed yet (so not all of them can be the match's players).
A machine that joins takes its place in the game before its ticket comes:
its own place is never counted against it */
static boolean crowded_by_unticketed(
	struct network_game *game,
	short const *counts)
{
	long machine, unticketed = 0;

	if (matchmaking.state != _state_waiting || !game)
		return FALSE;
	for (machine = 0; machine < MAXIMUM_MACHINES; machine++)
	{
		if (counts[machine] && !matchmaking.machines[machine].admitted && !matchmaking.machines[machine].pending &&
			!machine_is_bot(machine))
		{
			unticketed += counts[machine];
		}
	}
	return control_link_match_crowded((int)game->maximum_players, (int)game->player_count, (int)unticketed,
		(int)reserved_places_open()) != 0;
}

/* whether the game is full while reserved places are still open (a match
player coming now finds no room) */
static boolean full_with_places_open(
	struct network_game *game)
{
	return matchmaking.state == _state_waiting && game &&
		control_link_match_full((int)game->maximum_players, (int)game->player_count, (int)reserved_places_open());
}

/* (each frame of the wait, before anyone is dropped) the reserved places
open while the game is full and not crowded, for the no-shows */
static void note_room(
	boolean full,
	boolean crowded,
	unsigned long now)
{
	int open[CONTROL_LINK_MATCH_ROOM_SLOTS];
	long index, machine;
	boolean was_full = matchmaking.room.last != 0;

	if (matchmaking.state != _state_waiting)
		return;
	csmemset(open, 0, sizeof(open));
	for (index = 0; index < matchmaking.match.player_count; index++)
	{
		int slot = matchmaking.match.players[index].slot;

		if (slot < 0 || slot >= CONTROL_LINK_MATCH_ROOM_SLOTS || matchmaking.slots[slot].arrived)
			continue;
		for (machine = 0; machine < MAXIMUM_MACHINES; machine++)
		{
			if (matchmaking.machines[machine].pending && matchmaking.machines[machine].slot == slot)
				break;
		}
		open[slot] = machine == MAXIMUM_MACHINES;
	}
	control_link_match_note_room(&matchmaking.room, full, crowded, (unsigned int)now, open,
		CONTROL_LINK_MATCH_ROOM_SLOTS);
	if (!was_full && matchmaking.room.last)
		error(_error_silent, "matchmaking: the game is full and reserved places are still open");
}

/* each machine of the game let in by its ticket, or dropped */
static void admit(
	struct network_game *game)
{
	short counts[MAXIMUM_MACHINES];
	unsigned long now = system_milliseconds();
	long machine;
	boolean open = matchmaking.state == _state_waiting || matchmaking.state == _state_playing;
	boolean crowded, full;

	machine_players(game, counts);
	/* (machines without a ticket that push out reserved players get no
	wait; while the game is full with reserved places open, a short one) */
	crowded = crowded_by_unticketed(game, counts);
	full = full_with_places_open(game);
	note_room(full, crowded, now);
	for (machine = 0; machine < MAXIMUM_MACHINES; machine++)
	{
		unsigned char ticket[SERVER_LINK_TICKET_SIZE];
		unsigned char verified[16];
		unsigned int serial = 0;
		unsigned long wait;

		if (!counts[machine])
		{
			if (matchmaking.machines[machine].present)
			{
				/* (it left: in a game under way, its player quit) */
				if (matchmaking.machines[machine].admitted && matchmaking.state == _state_playing)
				{
					matchmaking.slots[matchmaking.machines[machine].slot].quit = TRUE;
					matchmaking.changed = TRUE;
				}
				csmemset(&matchmaking.machines[machine], 0, sizeof(matchmaking.machines[machine]));
			}
			continue;
		}
		/* (the server's own bots: no ticket, no slot) */
		if (machine_is_bot(machine))
			continue;
		if (!matchmaking.machines[machine].present)
		{
			matchmaking.machines[machine].present = TRUE;
			matchmaking.machines[machine].seen_time = now;
		}
		if (matchmaking.machines[machine].admitted)
		{
			if (counts[machine] > matchmaking.machines[machine].players)
				drop(machine, "more players than its ticket");
			continue;
		}
		if (!open)
		{
			drop(machine, "no match is being played here");
			continue;
		}
		if (delta_peer_game_machine_match_ticket((int)machine, ticket, &serial) &&
			serial != matchmaking.machines[machine].serial)
		{
			unsigned char account[16];
			int slot = 0, team = -1, players = 0, profile = 0;
			char const *why = "";

			matchmaking.machines[machine].serial = serial;
			matchmaking.machines[machine].pending = FALSE;
			if (server_link_check_ticket(ticket, (unsigned int)time(NULL), account, &slot, &team, &players, &profile,
				&why))
			{
				drop(machine, why);
				continue;
			}
			if (counts[machine] > players)
			{
				drop(machine, "more players than its ticket");
				continue;
			}
			if (profile)
			{
				/* (a profile's slot: only that account, verified, takes it) */
				matchmaking.machines[machine].pending = TRUE;
				matchmaking.machines[machine].pending_time = now;
				matchmaking.machines[machine].slot = slot;
				matchmaking.machines[machine].team = team;
				matchmaking.machines[machine].players = players;
				csmemcpy(matchmaking.machines[machine].account, account, sizeof(account));
			}
			else if (!admit_machine(machine, account, slot, team, players))
				drop(machine, "its slot is taken");
			continue;
		}
		if (matchmaking.machines[machine].pending)
		{
			long other;
			int verified_now, action;

			/* (its slot taken by another machine meanwhile: nothing to wait
			for) */
			for (other = 0; other < MAXIMUM_MACHINES; other++)
			{
				if (other != machine && matchmaking.machines[other].admitted &&
					matchmaking.machines[other].slot == matchmaking.machines[machine].slot)
				{
					break;
				}
			}
			verified_now = other == MAXIMUM_MACHINES && delta_peer_game_machine_verified_account((int)machine, verified);
			/* (verified holds the account from here: admit_machine copies it
			into the machine's) */
			action = control_link_match_pending(other < MAXIMUM_MACHINES, verified_now, verified_now &&
				!csmemcmp(verified, matchmaking.machines[machine].account, sizeof(verified)),
				(unsigned int)(now - matchmaking.machines[machine].pending_time), refused_before(machine));
			if (action == CONTROL_LINK_MATCH_PENDING_SLOT_TAKEN)
				drop(machine, "its slot is taken");
			else if (action == CONTROL_LINK_MATCH_PENDING_OTHER_ACCOUNT)
				drop_machine(machine, "verified as another account than its ticket's", TRUE);
			else if (action == CONTROL_LINK_MATCH_PENDING_NOT_VERIFIED)
			{
				/* (remembered: a holder of someone else's ticket gets no second
				long wait to hold its owner out) */
				drop_machine(machine, "not verified as its ticket's account", TRUE);
			}
			else if (action == CONTROL_LINK_MATCH_PENDING_ADMIT && !admit_machine(machine, verified,
				matchmaking.machines[machine].slot, matchmaking.machines[machine].team,
				matchmaking.machines[machine].players))
			{
				drop(machine, "its slot is taken");
			}
			continue;
		}
		/* (no ticket yet: a ticket is always looked at first, above) */
		wait = (unsigned long)control_link_match_ticket_wait(matchmaking.state == _state_playing, full,
			refused_before(machine));
		if (crowded)
			drop(machine, "no ticket, and the game's places are the match's");
		else if (now - matchmaking.machines[machine].seen_time >= wait)
			drop_machine(machine, "no ticket", TRUE);
	}
}

/* each player of the game kept with the slot their machine was admitted to,
once (a datum index is a player's own: a datum used again is another's) */
static void keep_player_slots(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!player_data)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long machine = player->network_player_data.machine_index;
		long index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (index < 0 || index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS ||
			matchmaking.player_slots[index].datum == iterator.datum_index || player->quit_out_of_game ||
			machine < 0 || machine >= MAXIMUM_MACHINES || !matchmaking.machines[machine].admitted)
		{
			continue;
		}
		matchmaking.player_slots[index].datum = iterator.datum_index;
		matchmaking.player_slots[index].slot = matchmaking.machines[machine].slot + 1;
	}
}

/* the reserved slots whose machines came, and their players */
static void arrivals(
	long *slots,
	long *players)
{
	long machine;

	*slots = 0;
	*players = 0;
	for (machine = 0; machine < MAXIMUM_MACHINES; machine++)
	{
		if (matchmaking.machines[machine].admitted)
		{
			(*slots)++;
			*players += matchmaking.machines[machine].players;
		}
	}
}

static void put(
	char *text,
	long size,
	long *length,
	char const *format,
	...)
{
	va_list arguments;
	int written;

	if (*length >= size - 1)
		return;
	va_start(arguments, format);
	written = vsnprintf(text + *length, (size_t)(size - *length), format, arguments);
	va_end(arguments);
	if (written > 0)
		*length += written;
	if (*length > size - 1)
		*length = size - 1;
}

/* the reserved player of a slot: its index in the match's players, NONE for
none */
static long reserved_of_slot(
	int slot)
{
	long index;

	for (index = 0; index < matchmaking.match.player_count; index++)
	{
		if (matchmaking.match.players[index].slot == slot)
			return index;
	}
	return NONE;
}

/* the match's result kept for the site: completed (the game was played to
its end), else why not */
static void keep_result(
	boolean completed,
	char const *reason)
{
	long length = 0;
	long index;
	boolean first = TRUE;
	boolean listed[MAXIMUM_SLOTS];
	boolean teams = matchmaking.match.teams ? TRUE : FALSE;

	csmemset(listed, 0, sizeof(listed));
	put(matchmaking.result, RESULT_SIZE, &length, "{\"id\": \"%s\", \"completed\": %s", matchmaking.match.id,
		completed ? "true" : "false");
	if (reason)
		put(matchmaking.result, RESULT_SIZE, &length, ", \"reason\": \"%s\"", reason);
	put(matchmaking.result, RESULT_SIZE, &length, ", \"seconds\": %lu",
		matchmaking.started ? (system_milliseconds() - matchmaking.start_time) / 1000 : 0UL);
	/* (a veto's next pick played: which, and the vetoes) */
	if (matchmaking.picks_used)
	{
		put(matchmaking.result, RESULT_SIZE, &length, ", \"map\": \"%s\", \"game_type\": \"%s\", \"vetoed\": %d",
			matchmaking.match.map, matchmaking.match.game_type, matchmaking.picks_used);
	}
	if (completed && teams && game_engine)
	{
		put(matchmaking.result, RESULT_SIZE, &length, ", \"team_scores\": [%ld, %ld]", game_engine_get_team_score(0),
			game_engine_get_team_score(1));
	}
	else
		put(matchmaking.result, RESULT_SIZE, &length, ", \"team_scores\": null");
	put(matchmaking.result, RESULT_SIZE, &length, ", \"players\": [");
	/* (the game's players, by the slot their machine was admitted to: kept
	with each player as it was, so two who quit, or one who quit and came
	back, are never another's; a player still in the game first) */
	if (completed && player_data)
	{
		long pass;

		keep_player_slots();
		for (pass = 0; pass < 2; pass++)
		{
			struct data_iterator iterator;
			struct player_datum *player;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				long index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
				long reserved;
				int slot;
				boolean quit;
				char account[33];
				long score = 0;

				if (index < 0 || index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS ||
					matchmaking.player_slots[index].datum != iterator.datum_index || !matchmaking.player_slots[index].slot)
				{
					continue;
				}
				slot = matchmaking.player_slots[index].slot - 1;
				quit = player->quit_out_of_game || matchmaking.slots[slot].quit;
				reserved = reserved_of_slot(slot);
				if (reserved == NONE || listed[slot] || (pass == 0) == quit)
					continue;
				listed[slot] = TRUE;
				hex(matchmaking.match.players[reserved].account, 16, account);
				if (game_engine && game_engine->get_player_score)
					score = game_engine->get_player_score(iterator.datum_index, _get_score_individual);
				put(matchmaking.result, RESULT_SIZE, &length, "%s{\"account\": \"%s\", \"slot\": %d, \"team\": ",
					first ? "" : ", ", account, slot);
				if (teams)
					put(matchmaking.result, RESULT_SIZE, &length, "%d", (int)player->team_index);
				else
					put(matchmaking.result, RESULT_SIZE, &length, "null");
				put(matchmaking.result, RESULT_SIZE, &length, ", \"score\": %ld, \"kills\": %d, \"deaths\": %d, "
					"\"quit\": %s}", score, (int)player->statistics.kills[0], (int)player->statistics.deaths,
					quit ? "true" : "false");
				first = FALSE;
			}
		}
	}
	/* (the reserved players the game has no player of: never came, or quit
	before anything was counted) */
	for (index = 0; index < matchmaking.match.player_count; index++)
	{
		int slot = matchmaking.match.players[index].slot;
		char account[33];

		if (listed[slot])
			continue;
		hex(matchmaking.match.players[index].account, 16, account);
		put(matchmaking.result, RESULT_SIZE, &length, "%s{\"account\": \"%s\", \"slot\": %d, \"team\": ",
			first ? "" : ", ", account, slot);
		if (matchmaking.match.players[index].team >= 0)
			put(matchmaking.result, RESULT_SIZE, &length, "%d", matchmaking.match.players[index].team);
		else
			put(matchmaking.result, RESULT_SIZE, &length, "null");
		/* (a no-show only when the server waited the whole START_WAIT for
		them) */
		put(matchmaking.result, RESULT_SIZE, &length, ", \"arrived\": %s, \"quit\": %s%s}",
			matchmaking.slots[slot].arrived ? "true" : "false", matchmaking.slots[slot].quit ? "true" : "false",
			control_link_match_no_show(matchmaking.slots[slot].arrived, matchmaking.waited,
				control_link_match_kept_out(&matchmaking.room, slot)) ?
			", \"no_show\": true" : "");
		first = FALSE;
	}
	put(matchmaking.result, RESULT_SIZE, &length, "]}");
	snprintf(matchmaking.done_id, sizeof(matchmaking.done_id), "%s", matchmaking.match.id);
	error(_error_silent, "matchmaking: the match %s (%s)", completed ? "was played" : "ended unplayed",
		reason ? reason : "its game ended");
	set_state(_state_done);
}

/* ---------- public code */

boolean server_matchmaking_active(
	void)
{
	if (!matchmaking.initialized)
		initialize();
	return matchmaking.active;
}

char const *server_matchmaking_playlists(
	void)
{
	return server_matchmaking_active() ? matchmaking.playlists : "";
}

long server_matchmaking_bots(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long index, slots, people, reserved = 0, bots;

	if (!server_matchmaking_active() || !matchmaking.bots || matchmaking.match.bots <= 0 || !game ||
		!(matchmaking.state == _state_playing || (matchmaking.state == _state_waiting && matchmaking.started)))
	{
		return 0;
	}
	for (index = 0; index < matchmaking.match.player_count; index++)
		reserved += matchmaking.match.players[index].players;
	arrivals(&slots, &people);
	bots = MIN((long)matchmaking.match.bots, MATCH_BOTS_PER_PLAYER * people);
	/* (the reserved places stay free for their players) */
	bots = MIN(bots, (long)game->maximum_players - reserved);
	return MAX(bots, 0);
}

void server_matchmaking_update(
	void)
{
	static struct server_link_match heard;
	struct network_game_server *server;
	struct network_game *game;
	char cancel[SERVER_LINK_MATCH_ID_SIZE];
	char done[SERVER_LINK_MATCH_ID_SIZE];
	unsigned long now = system_milliseconds();
	word state = SERVER_STATE_PREGAME;
	int news;

	if (!server_matchmaking_active())
		return;
	delta_peer_game_set_match_host(1);
	server = global_network_game_server_get();
	game = server ? network_game_server_get_game(server) : NULL;
	if (server)
		state = network_game_server_get_state(server, NULL);
	/* the site's word */
	news = server_link_take_match(&heard, cancel, done);
	if (news & SERVER_LINK_MATCH_DONE && !strcmp(done, matchmaking.done_id))
	{
		matchmaking.done_id[0] = 0;
		matchmaking.result[0] = 0;
		matchmaking.changed = TRUE;
		if (matchmaking.state == _state_done)
			go_idle();
	}
	if (news & SERVER_LINK_MATCH_CANCEL && matchmaking.state != _state_idle && !strcmp(cancel, matchmaking.match.id))
	{
		if (matchmaking.state == _state_playing || matchmaking.state == _state_done)
			error(_error_silent, "matchmaking: the site cancelled the match, but its game is under way: played on");
		else
		{
			error(_error_silent, "matchmaking: the site cancelled the match");
			go_idle();
		}
	}
	if (donate.active)
	{
		static struct server_link_donate word;

		if (server_link_take_donate(&word))
			donate_take(&word);
	}
	if (news & SERVER_LINK_MATCH_NEW)
		take_match(&heard);
	if (donate.active && matchmaking.state == _state_idle)
		donate_hash_step();
	switch (matchmaking.state)
	{
	case _state_reserved:
		/* (its lobby up on the match's map, with the new invite: the site
		gives the invite to the match's players) */
		if (server && state == SERVER_STATE_PREGAME && network_game_server_lobby_is_open(server) &&
			p2p_hosting_invite(matchmaking.invite, (int)sizeof(matchmaking.invite)))
		{
			struct dedicated_status status;

			dedicated_server_get_status(&status);
			if (status.chosen)
			{
				set_state(_state_waiting);
				break;
			}
		}
		if (now - matchmaking.state_time >= HOST_WAIT_MILLISECONDS)
		{
			refuse(&matchmaking.match, "its game could not be hosted");
			go_idle();
		}
		break;
	case _state_waiting:
	{
		long slots, players;

		admit(game);
		arrivals(&slots, &players);
		if (!matchmaking.started && (slots >= matchmaking.match.player_count ||
			(now - matchmaking.state_time >= START_WAIT_MILLISECONDS && players >= matchmaking.match.minimum_players)))
		{
			if (veto_holds())
				break;
			error(_error_silent, "matchmaking: starting with %ld of %ld machines (%ld players)", slots,
				(long)matchmaking.match.player_count, players);
			matchmaking.waited = slots < matchmaking.match.player_count;
			matchmaking.started = TRUE;
			matchmaking.start_time = now;
			dedicated_server_hold_countdown(FALSE);
			dedicated_server_start_soon();
		}
		else if (!matchmaking.started && now - matchmaking.state_time >= START_WAIT_MILLISECONDS)
		{
			matchmaking.waited = TRUE;
			keep_result(FALSE, "no_players");
			clear_game();
			break;
		}
		if (state == SERVER_STATE_INGAME)
			set_state(_state_playing);
		break;
	}
	case _state_playing:
		admit(game);
		keep_player_slots();
		if (state == SERVER_STATE_POSTGAME)
			keep_result(TRUE, NULL);
		else if (state == SERVER_STATE_PREGAME && !network_game_server_game_is_loading(server))
		{
			/* (back in the lobby without a carnage report: the game ended
			early, as when everyone left) */
			keep_result(TRUE, "ended");
		}
		break;
	case _state_done:
		/* (back in the lobby: everyone out, a new invite; the result stays
		until the site takes it) */
		if (state == SERVER_STATE_PREGAME && (matchmaking.invite[0] || matchmaking.started))
			clear_game();
		if (now - matchmaking.state_time >= DONE_WAIT_MILLISECONDS)
		{
			error(_error_silent, "matchmaking: the site never took the result; letting it go");
			matchmaking.done_id[0] = 0;
			matchmaking.result[0] = 0;
			go_idle();
		}
		break;
	default:
		admit(game);
		break;
	}
}

boolean server_matchmaking_pregame(
	struct network_game *game)
{
	boolean changed = FALSE;
	long index;

	if (!server_matchmaking_active() || !game || !game->variant.universal_variant.teams)
		return FALSE;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *player = &game->players[index];
		long machine;

		if (!network_player_is_valid(player))
			continue;
		machine = player->machine_index;
		if (machine < 0 || machine >= MAXIMUM_MACHINES || !matchmaking.machines[machine].admitted ||
			matchmaking.machines[machine].team < 0 || player->team_index == matchmaking.machines[machine].team)
		{
			continue;
		}
		player->team_index = (char)matchmaking.machines[machine].team;
		changed = TRUE;
	}
	return changed;
}

long server_matchmaking_status_json(
	char *text,
	long size)
{
	long length = 0;
	char const *at;
	boolean first = TRUE;
	long machine;

	if (!server_matchmaking_active())
		return 0;
	put(text, size, &length, "\"match\": {\"state\": \"%s\", \"playlists\": [", state_names[matchmaking.state]);
	for (at = matchmaking.playlists; *at;)
	{
		size_t word = strcspn(at, ", ");

		if (word && word < 64)
		{
			put(text, size, &length, "%s\"%.*s\"", first ? "" : ", ", (int)word, at);
			first = FALSE;
		}
		at += word;
		at += strspn(at, ", ");
	}
	put(text, size, &length, "]");
	/* (additive: Halo 2's and Halo 3's set of files, "mcc", "xbox" or
	"xbox360", so the site gives this server only its set's playlists) */
	{
		char const *id, *name, *files, *files_name;

		server_commands_title(&id, &name, &files, &files_name);
		if (files)
		{
			put(text, size, &length, ", \"files\": \"%s\"", files);
#ifdef HALO_HALO2
			/* (additive: the build stamp its joiners must share, h2_net_stamp.c;
			the site gives this server only a match of players of that stamp, so
			none joins to leave as the game starts) */
			{
				unsigned int h2_net_stamp_build(void);

				put(text, size, &length, ", \"stamp\": %u", h2_net_stamp_build());
			}
			/* (additive, Halo 3: the sets it has, its files and the cross-set
			mark, halo2_files.h's: it lets in joiners on the other set's files on
			the maps measured to play the same, so the site may give it a match
			of both sets' players) */
			if (id && !strcmp(id, "halo3"))
				put(text, size, &length, ", \"has\": [\"%s\", \"" HALO3_FILES_SET_CROSS "\"]", files);
#endif
		}
	}
	if (matchmaking.bots)
		put(text, size, &length, ", \"bots\": true");
	/* (a match's veto is run here) */
	put(text, size, &length, ", \"veto\": true");
	if (matchmaking.state != _state_idle)
	{
		put(text, size, &length, ", \"id\": \"%s\"", matchmaking.match.id);
		/* (the places taken, so the site sees a grown match was: #4128) */
		put(text, size, &length, ", \"places\": %d", matchmaking.match.player_count);
	}
	if ((matchmaking.state == _state_waiting || matchmaking.state == _state_playing) && matchmaking.invite[0])
		put(text, size, &length, ", \"invite\": \"%s\"", matchmaking.invite);
	if (matchmaking.state == _state_waiting || matchmaking.state == _state_playing)
	{
		put(text, size, &length, ", \"arrived\": [");
		first = TRUE;
		for (machine = 0; machine < MAXIMUM_MACHINES; machine++)
		{
			char account[33];

			if (!matchmaking.machines[machine].admitted)
				continue;
			hex(matchmaking.machines[machine].account, 16, account);
			put(text, size, &length, "%s\"%s\"", first ? "" : ", ", account);
			first = FALSE;
		}
		put(text, size, &length, "]");
	}
	if (matchmaking.refused_id[0])
	{
		put(text, size, &length, ", \"refused\": {\"id\": \"%s\", \"reason\": \"", matchmaking.refused_id);
		for (at = matchmaking.refused_reason; *at; at++)
		{
			if (*at >= 0x20 && *at < 0x7F && *at != '"' && *at != '\\')
				put(text, size, &length, "%c", *at);
		}
		put(text, size, &length, "\"}");
	}
	if (matchmaking.result[0])
		put(text, size, &length, ", \"result\": %s", matchmaking.result);
	put(text, size, &length, "}");
	/* (a donated server's own member, beside "match") */
	if (donate.active)
		donate_status_json(text, size, &length);
	return length < size - 1 ? length : 0;
}

boolean server_matchmaking_donated(
	void)
{
	return server_matchmaking_active() && donate.active;
}

void server_matchmaking_mask_address(
	char *text)
{
	if (server_matchmaking_donated())
		server_link_mask_address(text);
}

boolean server_matchmaking_status_changed(
	void)
{
	boolean changed = matchmaking.changed;

	matchmaking.changed = FALSE;
	return changed;
}

#else

/* (the game's own dedicated mode, outside the server program: no site, so
no matchmaking) */

boolean server_matchmaking_active(
	void)
{
	return FALSE;
}

char const *server_matchmaking_playlists(
	void)
{
	return "";
}

void server_matchmaking_update(
	void)
{
}

long server_matchmaking_bots(
	void)
{
	return 0;
}

boolean server_matchmaking_pregame(
	struct network_game *game)
{
	(void)game;
	return FALSE;
}

long server_matchmaking_status_json(
	char *text,
	long size)
{
	(void)text;
	(void)size;
	return 0;
}

boolean server_matchmaking_status_changed(
	void)
{
	return FALSE;
}

boolean server_matchmaking_donated(
	void)
{
	return FALSE;
}

void server_matchmaking_mask_address(
	char *text)
{
	(void)text;
}

#endif

#endif
