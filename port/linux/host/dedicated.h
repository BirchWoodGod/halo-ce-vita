/*
DEDICATED.H

The dedicated server's director (dedicated.c), as its commands
(server_commands.c) see it.
*/

#ifndef DEDICATED_H
#define DEDICATED_H

enum
{
	/* a playlist's entries, at most */
	DEDICATED_MAXIMUM_ENTRIES = 64,
	/* a map's name or path, and a game type's name, with their ends */
	DEDICATED_MAP_SIZE = 128,
	DEDICATED_VARIANT_SIZE = 32,
	/* the last entry skipped and why, with its end */
	DEDICATED_SKIPPED_SIZE = 256,
};

enum
{
	/* where the server is */
	_dedicated_state_starting,
	_dedicated_state_lobby,
	_dedicated_state_loading,
	_dedicated_state_in_game,
	_dedicated_state_postgame,
};

struct dedicated_status
{
	short state;
	/* what is played (or next, in the lobby): the playlist's entry, or a
	map and game type a command chose (sv_map) */
	char map[DEDICATED_MAP_SIZE];
	char variant[DEDICATED_VARIANT_SIZE];
	boolean chosen;
	/* a map and game type a command chose, to follow the game in progress
	(empty if none) */
	char next_map[DEDICATED_MAP_SIZE];
	char next_variant[DEDICATED_VARIANT_SIZE];
	long entry;
	long entry_count;
	char playlist[DEDICATED_MAP_SIZE];
	/* a playlist to follow the game in progress (sv_playlist_use, or the
	playlist saved again; empty if none) */
	char next_playlist[DEDICATED_MAP_SIZE];
	long minimum_players;
	long maximum_players;
	long idle_limit;
	boolean public_game;
	/* blocked names kicked (sv_name_filter) */
	boolean name_filter;
	/* the carnage report's seconds, and whether the next game starts without
	waiting in the lobby (when enough players stayed) */
	long postgame_seconds;
	boolean skip_lobby;
	boolean playlist_shuffle;
	char name[16];
	unsigned long uptime_seconds;
	/* the last entry skipped and why ("slayer on x@ce: ..."; empty if none) */
	char skipped[DEDICATED_SKIPPED_SIZE];
};

boolean dedicated_server_active(void);
void dedicated_server_get_status(struct dedicated_status *status);

/* the playlist's entries */
long dedicated_playlist_count(void);
char const *dedicated_playlist_map(long entry);
char const *dedicated_playlist_variant(long entry);
/* the entry being played (NONE for a command's game, or no playlist) */
long dedicated_playlist_entry(void);
/* (server_votes.c's) the entry the lobby's vote chose, played after this
carnage report in place of the next; NONE for none */
void dedicated_server_vote_next(long entry);

/* a map (as a playlist names it) and game type played next, at once: the
game in progress ends; then the playlist goes on where it was */
void dedicated_server_play(char const *map, char const *variant);
/* the next of the playlist's entries, at once (the game in progress ends) */
void dedicated_server_skip(void);
/* the game in progress ends, as its score limit would end it; FALSE if none
is */
boolean dedicated_server_end_game(void);

void dedicated_server_set_maximum_players(long maximum_players);
void dedicated_server_set_minimum_players(long minimum_players);
/* the lobby's game started after a short countdown, once it may run */
void dedicated_server_start_soon(void);
void dedicated_server_set_idle_limit(long idle_limit);
void dedicated_server_set_name(char const *name);
void dedicated_server_set_name_filter(boolean name_filter);
void dedicated_server_set_postgame_seconds(long seconds);
void dedicated_server_set_skip_lobby(boolean skip_lobby);
void dedicated_server_set_playlist_shuffle(boolean shuffle);
#ifdef HALO_SERVER
struct server_settings;
/* the combat log's settings (server_combat.h) from the environment, else
the settings file's (NULL: none), else their defaults */
void dedicated_server_combat_settings(struct server_settings const *settings);
#endif

/* a playlist (a path in the data folder, "admin/playlists/x.txt") played
from the next game, or at once in the lobby; from its first entry, or
where the one played was (keep_place: the same playlist saved again). FALSE,
with why in problem, if it cannot be read or has no games */
boolean dedicated_server_use_playlist(char const *path, boolean keep_place, char *problem, long problem_size);
/* a game type's file changed: which of the playlist's games are in teams
read again */
void dedicated_server_gametypes_changed(void);

/* matchmaking (server_matchmaking.c): whether the server can play a map and
game type (FALSE with why in reason), and the lobby's countdown held while
it waits for its match's players (TRUE) */
boolean dedicated_server_can_play(char const *map, char const *variant, char *reason, long reason_size);
void dedicated_server_hold_countdown(boolean hold);

#endif
