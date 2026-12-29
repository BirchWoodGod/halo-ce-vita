/*
MPBOTS_PLAYLIST.INC

(port) The bots' playlist (mpbots.playlist), included at the end of
mpbots_lobby.c by the builds that ask for it (HALO_MPBOTS_PLAYLIST: the
Vita's Halo: Combat Evolved program): a local (split screen) game with bots
goes on to its next map and game type by itself after the scores, game
after game, until the players leave. Ported from Halo CE Vita 1.1.3's
bots_playlist.c (halo-ce-vita e08267300), whose idea was the MCC mod "HALO:
CE BOT BOOTCAMP"'s Match Composer (none of its files or code), onto this
engine's own lobby and server calls in place of 1.1.3's hooks in the game's
code.

- The lists: "small" (Chill Out, Prisoner, Hang 'Em High, Wizard, Damnation,
  Longest, Rat Race, Battle Creek, Derelict, Chiron TL-34), "big" (Blood
  Gulch, Sidewinder, Boarding Action), "all" (both), each map with the game
  types the bots play there (no CTF on Wizard or Prisoner, no King on Hang
  'Em High: their goals are off the map's walkable surfaces); or "custom",
  mpbots.playlist_file (bots_playlist.txt in the data folder), a game a
  line:

      # map gametype
      bloodgulch ctf+vehicles
      chillout slayer

  The file is the player's, so it is read as untrusted text: 8 KB and 200
  lines at most, a line 120 characters (a longer one is skipped whole), and
  64 games; a map is one of the Xbox's thirteen, a game type one of
  mpbots_playlist_gametypes' names, "+vehicles" after it for every vehicle
  the map places. A line that is none of these is skipped and logged with
  why; with no game left the playlist does nothing (as Off).
- The order: each round of the list shuffled (the seed logged), no map
  twice in a row where the list has another.
- The flow: at the scores the playlist waits MPBOTS_PLAYLIST_SCORES_SECONDS
  and goes back to the lobby as the host's A does there
  (network_game_server_reset_to_pregame); in the lobby (lobby_screen.c's
  local state, its countdown held) the next game's map and game type are
  set on the server as the dedicated server's playlist sets them, with a
  time limit of MPBOTS_PLAYLIST_TIME_LIMIT minutes (no game goes on for
  ever where the bots cannot score), and a moment later the lobby's START
  GAME is pressed for the players. The lobby's CANCEL START (or anything
  else that holds the countdown again) stops the playlist until the
  players leave split screen: the lobby is then as after a game with the
  playlist off. A map this machine does not have is passed over.
- Never in a system link or internet game, nor with no bots wanted, nor in
  co-op (no game engine): nothing of the network protocol changes. Off
  does nothing at all.

halo.log says each step: the list (its games and seed), each line skipped,
the next game, the countdown, the game started, the stop.
*/

#include "game/game_engine_playlist.h"
#include "interface/player_ui.h"
#include "main/main.h"
#include "tag_files/tag_files.h"
#include "text/unicode.h"

#include <stdio.h>
#include <stdlib.h>

char const *config_string(char const *name);
/* (lobby_screen.c's, with this file) START GAME pressed for the players,
and whether the lobby's countdown is let run */
void lobby_screen_playlist_start(void);
boolean lobby_screen_playlist_started(void);
boolean lobby_screen_active(void);

/* ---------- constants */

#define MPBOTS_PLAYLIST_MAXIMUM_GAMES 64
#define MPBOTS_PLAYLIST_FILE_BYTES (8 * 1024)
#define MPBOTS_PLAYLIST_FILE_LINES 200
#define MPBOTS_PLAYLIST_LINE_CHARACTERS 120
#define MPBOTS_PLAYLIST_MAP_NAME_CHARACTERS 25
#define MPBOTS_PLAYLIST_FILE_NAME_CHARACTERS 48
/* the scores shown before the playlist goes back to the lobby (ms) */
#define MPBOTS_PLAYLIST_SCORES_MS 12000
/* the lobby up a moment before its countdown starts (ms) */
#define MPBOTS_PLAYLIST_LOBBY_MS 1500
/* a playlist game's time limit (minutes) */
#define MPBOTS_PLAYLIST_TIME_LIMIT 10

#define MPBOTS_PLAYLIST_LEVEL_FORMAT "levels\\test\\%s\\%s"

enum
{
	_mpbots_playlist_off = 0,
	_mpbots_playlist_small,
	_mpbots_playlist_big,
	_mpbots_playlist_all,
	_mpbots_playlist_custom,
	NUMBER_OF_MPBOTS_PLAYLISTS
};

enum
{
	/* playing (or nothing to do) */
	_mpbots_playlist_state_idle = 0,
	/* at the scores, waiting to go back to the lobby */
	_mpbots_playlist_state_scores,
	/* back to the lobby asked: the next game set on the server there */
	_mpbots_playlist_state_back,
	/* the next game set: the lobby's START GAME a moment later */
	_mpbots_playlist_state_lobby,
	/* the countdown let run */
	_mpbots_playlist_state_countdown,
};

/* network_server_manager.c's server states */
enum
{
	_mpbots_playlist_server_pregame = 0,
	_mpbots_playlist_server_ingame,
	_mpbots_playlist_server_postgame,
};

enum
{
	_mpbots_playlist_list_small = 1 << 0,
	_mpbots_playlist_list_big = 1 << 1,
};

/* ---------- structures */

struct mpbots_playlist_gametype
{
	char const *name;
	struct game_variant *(*build)(struct game_variant *variant);
	/* as the lobby shows it (the variant's 11 characters) */
	wchar_t const *title;
};

struct mpbots_playlist_game
{
	char map[MPBOTS_PLAYLIST_MAP_NAME_CHARACTERS + 1];
	short gametype;
	boolean vehicles;
};

/* ---------- globals */

static struct mpbots_playlist_gametype const mpbots_playlist_gametypes[] =
{
	{ "slayer", build_game_variant_slayer, L"Slayer" },
	{ "team_slayer", build_game_variant_team_slayer, L"Team Slayer" },
	{ "ctf", build_game_variant_ctf, L"CTF" },
	{ "king", build_game_variant_king, L"King" },
	{ "team_king", build_game_variant_team_king, L"Team King" },
	{ "oddball", build_game_variant_oddball, L"Oddball" },
	{ "team_oddball", build_game_variant_team_oddball, L"Team Ball" },
	{ "race", build_game_variant_race, L"Race" },
	{ "team_race", build_game_variant_team_race, L"Team Race" },
	{ "rockets", build_game_variant_rockets, L"Rockets" },
	{ "snipers", build_game_variant_snipers, L"Snipers" },
	{ "invasion", build_game_variant_invasion, L"Invasion" },
};

/* the Xbox's thirteen multiplayer maps */
static char const *const mpbots_playlist_xbox_maps[] =
{
	"beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout",
	"carousel", "boardingaction", "bloodgulch", "wizard", "putput", "longest",
};

static struct
{
	char const *map;
	char const *gametype;
	unsigned char lists;
} const mpbots_playlist_builtin[] =
{
	{ "chillout", "slayer", _mpbots_playlist_list_small },
	{ "chillout", "king", _mpbots_playlist_list_small },
	{ "prisoner", "slayer", _mpbots_playlist_list_small },
	{ "prisoner", "team_slayer", _mpbots_playlist_list_small },
	{ "hangemhigh", "slayer", _mpbots_playlist_list_small },
	{ "hangemhigh", "ctf", _mpbots_playlist_list_small },
	{ "wizard", "slayer", _mpbots_playlist_list_small },
	{ "wizard", "team_slayer", _mpbots_playlist_list_small },
	{ "damnation", "team_slayer", _mpbots_playlist_list_small },
	{ "damnation", "ctf", _mpbots_playlist_list_small },
	{ "longest", "team_slayer", _mpbots_playlist_list_small },
	{ "longest", "oddball", _mpbots_playlist_list_small },
	{ "ratrace", "king", _mpbots_playlist_list_small },
	{ "ratrace", "slayer", _mpbots_playlist_list_small },
	{ "beavercreek", "ctf", _mpbots_playlist_list_small },
	{ "beavercreek", "team_slayer", _mpbots_playlist_list_small },
	{ "carousel", "oddball", _mpbots_playlist_list_small },
	{ "carousel", "king", _mpbots_playlist_list_small },
	{ "putput", "slayer", _mpbots_playlist_list_small },
	{ "bloodgulch", "ctf+vehicles", _mpbots_playlist_list_big },
	{ "bloodgulch", "team_slayer+vehicles", _mpbots_playlist_list_big },
	{ "bloodgulch", "king", _mpbots_playlist_list_big },
	{ "bloodgulch", "team_race", _mpbots_playlist_list_big },
	{ "sidewinder", "ctf+vehicles", _mpbots_playlist_list_big },
	{ "sidewinder", "team_slayer+vehicles", _mpbots_playlist_list_big },
	{ "boardingaction", "team_slayer", _mpbots_playlist_list_big },
	{ "boardingaction", "slayer", _mpbots_playlist_list_big },
};

static char const *const mpbots_playlist_names[NUMBER_OF_MPBOTS_PLAYLISTS] =
{
	"off", "small", "big", "all", "custom",
};

static struct
{
	/* the list, and what it was made from */
	boolean made;
	short made_mode;
	struct mpbots_playlist_game games[MPBOTS_PLAYLIST_MAXIMUM_GAMES];
	short count;
	/* this round's order, and how far into it */
	short order[MPBOTS_PLAYLIST_MAXIMUM_GAMES];
	short position;
	unsigned long random;
	/* the countdown held again by the players: off until they leave split
	screen */
	boolean stopped;
	short state;
	unsigned long state_time;
	/* the game set up in the lobby */
	short next;
	struct game_variant variant;
	struct game_variant_options options;
	char last_map[MPBOTS_PLAYLIST_MAP_NAME_CHARACTERS + 1];
	/* games the playlist has started since split screen was entered */
	long played;
} mpbots_playlist;

/* ---------- private code */

static short mpbots_playlist_mode(void)
{
	char const *name = config_string("mpbots.playlist");
	short mode;

	for (mode = 0; name && mode < NUMBER_OF_MPBOTS_PLAYLISTS; mode++)
	{
		if (!csstrcasecmp(name, mpbots_playlist_names[mode]))
			return mode;
	}
	return _mpbots_playlist_off;
}

/* the custom file's name: a file of the data folder, no folders (letters,
digits, "_", "-" and "." inside), else the default */
static void mpbots_playlist_file_name(char *name, size_t size)
{
	char const *setting = config_string("mpbots.playlist_file");
	size_t length = setting ? strlen(setting) : 0;
	size_t index;
	boolean good = length > 0 && length <= MPBOTS_PLAYLIST_FILE_NAME_CHARACTERS && setting[0] != '.';

	for (index = 0; good && index < length; index++)
	{
		char c = setting[index];

		good = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
			c == '_' || c == '-' || c == '.';
	}
	if (good && strstr(setting, ".."))
		good = FALSE;
	if (!good)
	{
		platform_log("bots playlist: mpbots.playlist_file is not a file name of the data folder; bots_playlist.txt read");
		setting = "bots_playlist.txt";
	}
	snprintf(name, size, "%s", setting);
}

/* a random number of the playlist's (xorshift; its seed logged) */
static unsigned long mpbots_playlist_random(void)
{
	unsigned long x = mpbots_playlist.random ? mpbots_playlist.random : 0x9E3779B9UL;

	x ^= (x << 13) & 0xFFFFFFFFUL;
	x ^= x >> 17;
	x ^= (x << 5) & 0xFFFFFFFFUL;
	mpbots_playlist.random = x & 0xFFFFFFFFUL;
	return mpbots_playlist.random;
}

static short mpbots_playlist_gametype_index(char const *name, boolean *vehicles)
{
	char base[32];
	size_t length = strlen(name);
	short index;

	*vehicles = FALSE;
	if (length > 9 && !csstrcasecmp(name + length - 9, "+vehicles"))
	{
		*vehicles = TRUE;
		length -= 9;
	}
	if (length == 0 || length >= sizeof(base))
		return NONE;
	memcpy(base, name, length);
	base[length] = 0;
	for (index = 0; index < (short)NUMBEROF(mpbots_playlist_gametypes); index++)
	{
		if (!csstrcasecmp(base, mpbots_playlist_gametypes[index].name))
			return index;
	}
	return NONE;
}

/* one of the Xbox's maps, by its file's name: its index, NONE for none */
static short mpbots_playlist_xbox_map(char const *name)
{
	short index;

	for (index = 0; index < (short)NUMBEROF(mpbots_playlist_xbox_maps); index++)
	{
		if (!csstrcasecmp(name, mpbots_playlist_xbox_maps[index]))
			return index;
	}
	return NONE;
}

static boolean mpbots_playlist_add(char const *map, char const *gametype, char const **why)
{
	struct mpbots_playlist_game *game;
	boolean vehicles;
	short gametype_index = mpbots_playlist_gametype_index(gametype, &vehicles);
	short map_index = mpbots_playlist_xbox_map(map);

	if (gametype_index == NONE)
	{
		*why = "not a game type the bots play";
		return FALSE;
	}
	if (map_index == NONE)
	{
		*why = "not one of the Xbox's multiplayer maps";
		return FALSE;
	}
	if (mpbots_playlist.count >= MPBOTS_PLAYLIST_MAXIMUM_GAMES)
	{
		*why = "the list is full (64 games)";
		return FALSE;
	}
	game = &mpbots_playlist.games[mpbots_playlist.count++];
	/* (the map's name in lower case, as the level list names it) */
	snprintf(game->map, sizeof(game->map), "%s", mpbots_playlist_xbox_maps[map_index]);
	game->gametype = gametype_index;
	game->vehicles = vehicles;
	*why = NULL;
	return TRUE;
}

/* a line's text for the log: printable characters, 40 at most */
static void mpbots_playlist_printable(char const *text, char *printable, size_t size)
{
	size_t length = 0;

	for (; *text && length + 1 < size && length < 40; text++)
		printable[length++] = *text >= ' ' && *text <= '~' ? *text : '?';
	printable[length] = 0;
}

/* the custom file's games (each line it skips logged): its first
MPBOTS_PLAYLIST_FILE_BYTES read whole, then taken a line at a time (a line
with a NUL or a byte that is not printable ASCII, but a tab and the CR of a
CR LF, is skipped) */
static void mpbots_playlist_read_file(char const *file_name)
{
	static char text[MPBOTS_PLAYLIST_FILE_BYTES + 1];
	char path[MPBOTS_PLAYLIST_FILE_NAME_CHARACTERS + 8];
	char line[MPBOTS_PLAYLIST_LINE_CHARACTERS + 1];
	long size;
	long offset = 0;
	boolean truncated;
	short line_number = 0;
	short skipped = 0;
	FILE *file;

	snprintf(path, sizeof(path), "d:\\%s", file_name);
	file = fopen(path, "rb");
	if (!file)
	{
		platform_log("bots playlist: no %s in the data folder: no custom games", file_name);
		return;
	}
	size = (long)fread(text, 1, MPBOTS_PLAYLIST_FILE_BYTES, file);
	truncated = size == MPBOTS_PLAYLIST_FILE_BYTES && fgetc(file) != EOF;
	fclose(file);
	if (size < 0)
		size = 0;
	text[size] = 0;
	/* (a UTF-8 file's mark, at its start) */
	if (size >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
		(unsigned char)text[2] == 0xBF)
	{
		offset = 3;
	}
	while (offset < size && line_number < MPBOTS_PLAYLIST_FILE_LINES)
	{
		char printable[48];
		char const *why = NULL;
		char *map;
		char *gametype;
		char *extra;
		char *rest;
		long start = offset;
		long length;
		long index;
		boolean plain = TRUE;

		while (offset < size && text[offset] != '\n')
			offset++;
		length = offset - start;
		line_number++;
		/* (the last line cut off where the file was cut: not read) */
		if (offset >= size && truncated)
		{
			platform_log("bots playlist: %s read only to line %d (%d bytes at most)", file_name, line_number - 1,
				MPBOTS_PLAYLIST_FILE_BYTES);
			break;
		}
		offset++;
		if (length > 0 && text[start + length - 1] == '\r')
			length--;
		for (index = 0; index < length; index++)
		{
			unsigned char c = (unsigned char)text[start + index];

			if ((c < ' ' && c != '\t') || c > '~')
				plain = FALSE;
		}
		if (length > MPBOTS_PLAYLIST_LINE_CHARACTERS)
			why = "longer than 120 characters";
		else if (!plain)
			why = "not plain text (a NUL, a control character or a byte beyond ASCII)";
		if (why)
		{
			platform_log("bots playlist: %s line %d skipped (%s)", file_name, line_number, why);
			skipped++;
			continue;
		}
		memcpy(line, text + start, (size_t)length);
		line[length] = 0;
		rest = strchr(line, '#');
		if (rest)
			*rest = 0;
		map = strtok_r(line, " \t", &rest);
		if (!map)
			continue;
		gametype = strtok_r(NULL, " \t", &rest);
		extra = gametype ? strtok_r(NULL, " \t", &rest) : NULL;
		if (!gametype)
			why = "a map and a game type are asked";
		else if (extra)
			why = "more than a map and a game type";
		if (why || !mpbots_playlist_add(map, gametype, &why))
		{
			memcpy(line, text + start, (size_t)length);
			line[length] = 0;
			mpbots_playlist_printable(line, printable, sizeof(printable));
			platform_log("bots playlist: %s line %d skipped (%s): %s", file_name, line_number, why, printable);
			skipped++;
		}
	}
	if (offset < size && line_number >= MPBOTS_PLAYLIST_FILE_LINES)
	{
		platform_log("bots playlist: %s read only to line %d (%d lines at most)", file_name, line_number,
			MPBOTS_PLAYLIST_FILE_LINES);
	}
	platform_log("bots playlist: %s: %d games, %d lines skipped", file_name, mpbots_playlist.count, skipped);
}

/* the list for the mode (its seed logged); the first round is shuffled as
the first game is asked for */
static void mpbots_playlist_make(short mode)
{
	char games[256];
	long length = 0;
	short index;

	mpbots_playlist.count = 0;
	mpbots_playlist.made = TRUE;
	mpbots_playlist.made_mode = mode;
	mpbots_playlist.random = (system_milliseconds() * 2654435761UL) & 0xFFFFFFFFUL;
	if (!mpbots_playlist.random)
		mpbots_playlist.random = 1;
	platform_log("bots playlist: %s, seed %lu", mpbots_playlist_names[mode], mpbots_playlist.random);
	if (mode == _mpbots_playlist_custom)
	{
		char file_name[MPBOTS_PLAYLIST_FILE_NAME_CHARACTERS + 1];

		mpbots_playlist_file_name(file_name, sizeof(file_name));
		mpbots_playlist_read_file(file_name);
	}
	else
	{
		unsigned char lists = mode == _mpbots_playlist_small ? _mpbots_playlist_list_small :
			mode == _mpbots_playlist_big ? _mpbots_playlist_list_big :
			(_mpbots_playlist_list_small | _mpbots_playlist_list_big);

		for (index = 0; index < (short)NUMBEROF(mpbots_playlist_builtin); index++)
		{
			char const *why;

			if (mpbots_playlist_builtin[index].lists & lists)
				mpbots_playlist_add(mpbots_playlist_builtin[index].map, mpbots_playlist_builtin[index].gametype, &why);
		}
	}
	games[0] = 0;
	for (index = 0; index < mpbots_playlist.count && length < (long)sizeof(games) - 48; index++)
	{
		length += snprintf(games + length, sizeof(games) - (size_t)length, "%s%s %s%s", index ? ", " : "",
			mpbots_playlist.games[index].map, mpbots_playlist_gametypes[mpbots_playlist.games[index].gametype].name,
			mpbots_playlist.games[index].vehicles ? "+vehicles" : "");
	}
	platform_log("bots playlist: %d games: %s%s", mpbots_playlist.count, games,
		index < mpbots_playlist.count ? ", ..." : "");
	mpbots_playlist.position = mpbots_playlist.count;
}

/* a new round: the list shuffled, no map twice in a row where another can
come between (nor the last game's map first) */
static void mpbots_playlist_shuffle(void)
{
	short count = mpbots_playlist.count;
	short index;

	for (index = 0; index < count; index++)
		mpbots_playlist.order[index] = index;
	for (index = count - 1; index > 0; index--)
	{
		short other = (short)(mpbots_playlist_random() % (unsigned long)(index + 1));
		short kept = mpbots_playlist.order[index];

		mpbots_playlist.order[index] = mpbots_playlist.order[other];
		mpbots_playlist.order[other] = kept;
	}
	for (index = 0; index < count; index++)
	{
		char const *before = index ? mpbots_playlist.games[mpbots_playlist.order[index - 1]].map :
			mpbots_playlist.last_map;
		short other;

		if (csstrcasecmp(mpbots_playlist.games[mpbots_playlist.order[index]].map, before))
			continue;
		for (other = index + 1; other < count; other++)
		{
			if (csstrcasecmp(mpbots_playlist.games[mpbots_playlist.order[other]].map, before))
			{
				short kept = mpbots_playlist.order[index];

				mpbots_playlist.order[index] = mpbots_playlist.order[other];
				mpbots_playlist.order[other] = kept;
				break;
			}
		}
	}
	mpbots_playlist.position = 0;
}

static void mpbots_playlist_build_variant(struct mpbots_playlist_game const *game, struct game_variant *variant)
{
	struct mpbots_playlist_gametype const *gametype = &mpbots_playlist_gametypes[game->gametype];

	csmemset(variant, 0, sizeof(*variant));
	gametype->build(variant);
	/* "+vehicles": every vehicle the map places (the default vehicle set) */
	if (game->vehicles)
		variant->universal_variant.vehicle_set = 0;
	csmemset(variant->human_readable_game_description, 0, sizeof(variant->human_readable_game_description));
	ustrncpy(variant->human_readable_game_description, gametype->title,
		NUMBEROF(variant->human_readable_game_description) - 1);
}

/* the next game of the list set on the server in its lobby, as the
dedicated server's playlist sets its next (a map this machine does not
have passed over): FALSE when none can be */
static boolean mpbots_playlist_set_next(struct network_game_server *server)
{
	short tries;

	if (!mpbots_playlist.made || mpbots_playlist.made_mode != mpbots_playlist_mode())
		mpbots_playlist_make(mpbots_playlist_mode());
	for (tries = 0; tries < mpbots_playlist.count; tries++)
	{
		struct mpbots_playlist_game *game;
		char level[64];

		if (mpbots_playlist.position >= mpbots_playlist.count)
			mpbots_playlist_shuffle();
		game = &mpbots_playlist.games[mpbots_playlist.order[mpbots_playlist.position++]];
		snprintf(level, sizeof(level), MPBOTS_PLAYLIST_LEVEL_FORMAT, game->map, game->map);
		main_set_multiplayer_map_name(level);
		if (!network_game_server_change_map_name(server, level))
		{
			platform_log("bots playlist: %s left out: this machine does not have it", game->map);
			continue;
		}
		mpbots_playlist_build_variant(game, &mpbots_playlist.variant);
		game_variant_options_default(&mpbots_playlist.variant, &mpbots_playlist.options);
		mpbots_playlist.options.time_limit = MPBOTS_PLAYLIST_TIME_LIMIT;
		player_ui_set_game_variant(&mpbots_playlist.variant);
		player_ui_set_game_variant_options(&mpbots_playlist.options);
		network_game_server_change_game_variant(server, &mpbots_playlist.variant);
		snprintf(mpbots_playlist.last_map, sizeof(mpbots_playlist.last_map), "%s", game->map);
		mpbots_playlist.next = (short)(game - mpbots_playlist.games);
		platform_log("bots playlist: next game %ld: %s %s%s, %d min", mpbots_playlist.played + 1, game->map,
			mpbots_playlist_gametypes[game->gametype].name, game->vehicles ? "+vehicles" : "",
			MPBOTS_PLAYLIST_TIME_LIMIT);
		return TRUE;
	}
	platform_log("bots playlist: no game to play: the players pick the next");
	return FALSE;
}

/* the playlist plays in this game: a local game with bots wanted, the
setting on, not stopped */
static boolean mpbots_playlist_plays(struct network_game_server *server)
{
	return server && !mpbots_playlist.stopped && mpbots_playlist_mode() != _mpbots_playlist_off &&
		network_game_is_splitscreen_local() && mpbots_wanted_count() > 0;
}

static void mpbots_playlist_set_state(short state)
{
	mpbots_playlist.state = state;
	mpbots_playlist.state_time = system_milliseconds();
}

static long mpbots_playlist_state_ms(void)
{
	return (long)(system_milliseconds() - mpbots_playlist.state_time);
}

/* ---------- public code */

/* every frame (mpbots_lobby_update, before the bots join or leave) */
void mpbots_playlist_update(void)
{
	struct network_game_server *server = global_network_game_server_get();
	word state;

	/* (split screen left: all anew the next time, the file read again) */
	if (!server || !network_game_is_splitscreen_local())
	{
		if (mpbots_playlist.made || mpbots_playlist.stopped || mpbots_playlist.state != _mpbots_playlist_state_idle)
		{
			if (mpbots_playlist.played)
				platform_log("bots playlist: split screen left after %ld games", mpbots_playlist.played);
			mpbots_playlist.made = FALSE;
			mpbots_playlist.stopped = FALSE;
			mpbots_playlist.next = NONE;
			mpbots_playlist.played = 0;
			mpbots_playlist.last_map[0] = 0;
			mpbots_playlist_set_state(_mpbots_playlist_state_idle);
		}
		return;
	}
	state = network_game_server_get_state(server, NULL);
	switch (mpbots_playlist.state)
	{
	case _mpbots_playlist_state_idle:
	case _mpbots_playlist_state_scores:
		/* the scores shown a while: back to the lobby, as the host's A
		there */
		if (mpbots_playlist_plays(server) && game_engine_running() && game_engine_showing_postgame() &&
			state == _mpbots_playlist_server_postgame)
		{
			char const *current = main_get_multiplayer_map_name();

			if (mpbots_playlist.state != _mpbots_playlist_state_scores)
			{
				mpbots_playlist_set_state(_mpbots_playlist_state_scores);
				platform_log("bots playlist: the scores; the next game in %d s", MPBOTS_PLAYLIST_SCORES_MS / 1000);
			}
			else if (mpbots_playlist_state_ms() >= MPBOTS_PLAYLIST_SCORES_MS)
			{
				/* (the game just played: not again first) */
				if (current && current[0])
				{
					snprintf(mpbots_playlist.last_map, sizeof(mpbots_playlist.last_map), "%s",
						tag_name_strip_path(current));
				}
				mpbots_playlist_set_state(_mpbots_playlist_state_back);
				network_game_server_reset_to_pregame(server);
			}
		}
		else
			mpbots_playlist.state = _mpbots_playlist_state_idle;
		break;
	case _mpbots_playlist_state_back:
		/* the lobby (its countdown held): the next game set */
		if (state == _mpbots_playlist_server_pregame && network_game_server_lobby_is_open(server))
		{
			if (mpbots_playlist_plays(server) && mpbots_playlist_set_next(server))
				mpbots_playlist_set_state(_mpbots_playlist_state_lobby);
			else
				mpbots_playlist_set_state(_mpbots_playlist_state_idle);
		}
		else if (state != _mpbots_playlist_server_postgame || mpbots_playlist_state_ms() > 30000)
			mpbots_playlist_set_state(_mpbots_playlist_state_idle);
		break;
	case _mpbots_playlist_state_lobby:
		if (state != _mpbots_playlist_server_pregame || !mpbots_playlist_plays(server))
		{
			mpbots_playlist_set_state(_mpbots_playlist_state_idle);
			break;
		}
		/* (the lobby up and the bots in: START GAME, for the players) */
		if (mpbots_playlist_state_ms() >= MPBOTS_PLAYLIST_LOBBY_MS && lobby_screen_active())
		{
			lobby_screen_playlist_start();
			mpbots_playlist_set_state(_mpbots_playlist_state_countdown);
			platform_log("bots playlist: the countdown (CANCEL START stops the playlist)");
		}
		break;
	case _mpbots_playlist_state_countdown:
		if (network_game_server_playing(server) || state == _mpbots_playlist_server_ingame)
		{
			mpbots_playlist.played++;
			mpbots_playlist_set_state(_mpbots_playlist_state_idle);
			platform_log("bots playlist: game %ld started", mpbots_playlist.played);
			break;
		}
		/* the countdown held again by the players: the playlist stops */
		if (state == _mpbots_playlist_server_pregame && !lobby_screen_playlist_started())
		{
			mpbots_playlist.stopped = TRUE;
			mpbots_playlist_set_state(_mpbots_playlist_state_idle);
			platform_log("bots playlist: stopped (the countdown held): off until split screen is left");
		}
		break;
	}
}
