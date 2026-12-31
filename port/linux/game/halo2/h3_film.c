/*
H3_FILM.C

Halo 3's saved films: a game recorded as it is played, in the save
folder, to be played back later (h3_film.h).

Halo 3 recorded every game it simulated: the game's options and then each
tick's simulation update (the options once, then an update a tick, as
its recorder stored them), in a BLF file - _blf, chdr (the content
header the film list shows: name, description, date, length, map and game
type, file type 11), athr, flmh (the film's header: build, length in
ticks, the game options), flmd (the updates, each a 4-byte size and its
bits), _eof, padded to 4 KB - written as a temporary file and renamed to
.film when the game ended (as its film closed). Playback ran the same
updates through the same simulation from the same options, which gave the
same game.

This engine has no Halo 3 simulation update; its game is the players'
actions, tick by tick, from a seed. So a film here is the same BLF file
with the same chunks (little-endian, as MCC writes its files), and:

- flmh as Halo 3's (0xfe6c bytes, its offsets), with its network version
  0, which no Xbox 360 film has, and its game options left empty;
- cfst (ours), after flmh: the game as it began - the host's network game
  (map, game variant, its options, machines, players and their teams), its
  seeds, the host's rules that change the game (air turn aim), the tick it
  began at;
- flmd: one record a tick, of every player's action (after the bots'
  controls are put in), each only as far as it changed from the player's
  last: an index, a mask of which of its eight 32-bit words changed, and
  those words, as they were (never rounded). Before a tick, the players
  who came and went since the last; every 30 ticks a check, the state's
  hash after the tick (determinism_check.c's: the random seed, the
  players, every object, the scores);
- what the game takes from outside the players' actions: a seat a bot
  takes itself (bots seat themselves, as the AI does), and on a host with
  players of other machines what it takes of their word (where their
  players and vehicles are: network_objects_reconcile's arguments) and the
  hits they report, each at the point of the tick it came at.

Played back, the bots' machines are bots to the game (their damage, their
vehicles' handling, the crates' rule of one machine) while the bots think
nothing, and the other machines' players' own hits are not dealt by the
host (they came as reports, which the film deals).

What a film records and plays back:

- it is recorded by the machine that runs the game (a host, or a game of
  this machine alone): a joined machine does not run the whole simulation
  (the host's object updates move its objects), so it records nothing;
- a game in progress past the menus, from its first tick until its
  postgame, or until it is left;
- at <save folder>/halo3/films/recent/<date>-<time>_<map>_<game type>.film
  (ODST's under halo3odst/), as .film.part until it ends. The 25 newest
  are kept, as Halo 3's recent films; the oldest goes;
- halo3.films_record (on) records; never in a determinism check's game;
- halo3.film_play plays one back: the game it names hosted again with the
  film's game variant, seeds and players (every player of another machine
  a virtual machine's, as the bots'), each tick's actions the film's, and
  each check compared; halo3.film_verify quits at the film's end, 0 when
  every check matched, 3 when one did not.

A campaign mission or a game of Firefight is recorded too: what its film
keeps besides is in ../halo3/h3_film_campaign.inc.

Halo 1 and Halo 2 are not touched: every entry here returns at once
outside Halo 3 and ODST.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "game/local_players.h"
#include "main/main.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_client_manager.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "networking/network_server_manager_internal.h"
#include "networking/network_server_message_handler.h"
#include "objects/damage.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "units/units.h"
#include "../host_rules.h"
#include "../network_distributed.h"

#include "h3_appearance.h"
#include "h3_film.h"
#include "h3_theater.h"
#include "../halo3/h3_level_names.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* the film is a file of the computer's, by its own path (port/linux/include/stdio.h
sends these through xbox_files.c, which puts every path under the data root) */
#ifdef fopen
#undef fopen
#endif
#ifdef remove
#undef remove
#endif

void platform_log(char const *format, ...);
const char *platform_save_root(void);
int config_boolean(char const *name);
const char *config_string(char const *name);
boolean halo3_mode_active(void);
boolean halo3odst_mode_active(void);
const char *halo3_files_set(void);
char const *cache_file_loaded_map_name(void);
boolean determinism_check_active(void);
boolean determinism_check_state_hash(unsigned long long *all, unsigned long *seed, long *count);
/* (mpbots.c's) */
int mpbots_machine_is_bot(long machine_index);
short mpbots_skill(void);
void mpbots_keep_skill(short skill);
/* (posix.h's) */
int posix_make_directory(const char *path);
int posix_replace_file(const char *from, const char *to);
void *posix_directory_open(const char *path);
int posix_directory_next(void *directory, char *name, unsigned long name_size);
void posix_directory_close(void *directory);

enum
{
	/* A film is played by running its ticks through this build's rules, so a
	change to what a tick computes (damage, aim, melee, healing, who deals a
	hit) is a new version: an older film then shows as another version's,
	not played out of step. 5 (0.9.3b): the host deals its own projectile
	hits for joined players (#4704), the body heals after its own stun
	(#4685), melee (#4687) and aim assist (#4688); 3 before. */
	H3_FILM_VERSION = 5,
	/* a campaign film's (h3_film_campaign.inc: its chunk, its records): 6, as the Theater's multiplayer films are 5
	(4 before, with them at 3) */
	H3_FILM_VERSION_CAMPAIGN = 6,
	/* a check every this many ticks */
	H3_FILM_CHECK_TICKS = 30,
	/* the recent films kept */
	H3_FILM_RECENT_KEPT = 25,
	/* the largest film (Halo 3's: 100 MB) */
	H3_FILM_MAXIMUM_SIZE = 0x6400000,
	H3_FILM_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H3_FILM_ACTION_WORDS = sizeof(struct player_action) / 4,
	H3_FILM_PATH = 1024,
	/* a hosting machine's own index in its game (the first) */
	H3_FILM_HOST_MACHINE = 0,
};

/* the stream's records */
enum
{
	/* a tick: flags (bit 0, the update queue had one), then each player
	whose action changed (index, mask, words), then 0xFF */
	_h3_film_record_tick = 'T',
	/* a player here from this tick: index, datum identifier (2), its network player */
	_h3_film_record_player = 'P',
	/* a player gone from this tick: index */
	_h3_film_record_player_gone = 'G',
	/* the state after a tick: tick (4), hash (8), seed (4), objects (4) */
	_h3_film_record_check = 'C',
	/* the end: why (1) */
	_h3_film_record_end = 'E',
	/* (a host with players of other machines) what it took of a client's word on a player's unit or
	vehicle, in its tick (this and the damage: the record's size (2) first): object (4), which given (1), position, forward, up, velocity, angular
	velocity (12 each), blend distance (4) */
	_h3_film_record_reconcile = 'R',
	/* a client's reported hit dealt, in the host's tick ('D') or between ticks ('d'): object (4),
	node, region, material (2 each), normal given (1), normal (12), damage_data */
	_h3_film_record_damage = 'D',
	_h3_film_record_damage_between = 'd',
	/* a bot got into a vehicle's seat (the bots seat themselves, as the AI does, not with the action
	button), in the tick's players' update, after the tick's record: unit, vehicle, seat (4 each) */
	_h3_film_record_seat = 'S',
	/* (a campaign film, h3_film_campaign.inc; each between two ticks) a pass of the main loop's start that had
	something asked of it: what (4), the structure BSP asked for (2), the game's tick after it (4) */
	_h3_film_record_pass = 'M',
	/* a step of the main loop's wait for a safe moment to save */
	_h3_film_record_save_step = 's',
	/* the player's press that skips a cutscene */
	_h3_film_record_skip = 'K',
	/* (a campaign film, version 2 of its chunk; in the tick, after its record) a cinematic's scene switched to the
	structure BSP it was waiting for */
	_h3_film_record_part = 'B',
};

enum
{
	_h3_film_off,
	_h3_film_recording,
	_h3_film_playing,
};

/* the BLF chunks' sizes (Halo 3's) */
enum
{
	H3_FILM_BLF_HEADER = 0xC,
	H3_FILM_START_SIZE = 0x30,
	H3_FILM_CONTENT_SIZE = 0x108,
	H3_FILM_AUTHOR_SIZE = 0x50,
	H3_FILM_HEADER_SIZE = 0xFE6C,
	H3_FILM_END_SIZE = 0x11,
};

/* cfst: the game as it began */
struct h3_film_setup
{
	long version;
	long title;
	long action_size;
	long network_game_size;
	long network_player_size;
	long start_tick;
	unsigned long options_seed;
	unsigned long network_seed;
	long rules;
	long host_spectates;
	long local_machine_index;
	long check_ticks;
	char map_name[256];
	char files[16];
	long has_network_game;
	struct network_game game;
	/* the bots' skill, and which machines were the bots' (the game plays them as bots: their
	damage, their vehicles' handling, the crates' rule of one machine) */
	long bot_skill;
	unsigned char bot_machines[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	/* each player's Halo 3 appearance (the Spartan or the Elite, the armour), by player index */
	struct h3_appearance appearances[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	/* whether the host's own player watched (network.host_spectates, which a game of this machine alone does not
	take): played back the same, whatever kind of game plays it back */
	long host_watched;
};

/* clip (ours, after cfst): a part of a film - the film's setup and its ticks up to the part's end; played back,
the ticks before its start are run unseen */
struct h3_film_clip
{
	long version;
	long start_tick;
	long end_tick;
	char film[256];
};

/* cfcg: a campaign film's own settings (h3_film_campaign.inc) */
struct h3_film_campaign_setup
{
	long version;
	/* 1: a campaign level's film */
	long campaign;
	long difficulty;
	/* a game of Firefight */
	long survival;
	/* its players at the start, and the structure BSP it began on */
	long players;
	long structure_bsp;
	long reserved[10];
};

static struct
{
	boolean read;
	boolean record;
	boolean verify;
	long mode;
	char play_path[H3_FILM_PATH];
	/* the game's seed, from its load */
	unsigned long options_seed;
	boolean loaded;
	/* recording */
	FILE *file;
	char part_path[H3_FILM_PATH];
	char final_path[H3_FILM_PATH];
	char folder[H3_FILM_PATH];
	long stream_start;
	/* where the next write goes */
	long position;
	long ticks;
	boolean failed;
	boolean exit_hooked;
	struct h3_film_setup setup;
	struct h3_film_campaign_setup campaign;
	/* (the recorded tick's queue flag, until its actions come) */
	boolean tick_open;
	/* inside a tick (its actions taken, its end not yet) */
	boolean in_tick;
	/* the host taking its clients' word (what network_objects_reconcile is given is recorded) */
	boolean client_state;
	/* the bots' seats taken this tick, written after its record */
	long seats[16][3];
	long seat_count;
	/* each player's last action, and the datum identifier it is of (0: no player) */
	struct player_action last[H3_FILM_PLAYERS];
	short identifiers[H3_FILM_PLAYERS];
	/* playback */
	unsigned char *data;
	long size;
	long cursor;
	long stream_end;
	boolean lobby_done;
	/* the machines here that play a bot of the film's */
	unsigned char bots_here[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	/* the machines here that play one of the film's joined machines (which reported their own hits) */
	unsigned char clients_here[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	/* each player's appearance, the film's */
	struct h3_appearance appearances[H3_FILM_PLAYERS];
	boolean started;
	boolean ended;
	long ticks_played;
	long checks;
	long checks_failed;
	long first_bad_tick;
	long expected_tick;
	char why[128];
	/* ---------- the Theater's playback (h3_film_theater_play): it stops on the film's last tick, and seeks */
	boolean theater;
	/* (the film's game asked to start, once its lobby is the film's) */
	boolean start_asked;
	unsigned long hosted_at;
	/* where the stream's first record is, and the film's length in ticks */
	long stream_begin;
	long length;
	/* the last tick played (the film's game stops before the next: nothing past the film is simulated) */
	boolean at_end;
	/* the film tick a seek goes to (NONE none), and whether the game is restarted first (a seek back) */
	long seek_target;
	boolean restart_pending;
	/* (a mission's film: its level asked for and not loaded yet - the film begins at its first tick, not the level's in) */
	boolean level_pending;
	/* (a clip's game newly loaded: simulated to the clip's start from its first tick) */
	boolean clip_start_pending;
	long restarts;
	/* the playback speed asked (0 paused) */
	real speed;
	/* a clip: its part of the film (NONE: a whole film) */
	struct h3_film_clip clip;
	boolean is_clip;
	/* where the stream was after each tick: the cut a clip's end makes */
	long cut;
	/* the film's file */
	char film_file[256];
	/* the Theater asked to leave the film (its game left) */
	boolean leaving;
} h3_film;

/* the Theater's film left: its lobby to be shown again */
static boolean h3_film_returned;

/* ---------- settings */

static boolean h3_film_title(void)
{
	return halo3_mode_active() || halo3odst_mode_active();
}

static boolean h3_film_load_file(char const *path);
/* (h3_film_campaign.inc) */
static boolean h3_film_game_on(void);
static boolean h3_film_is_campaign(void);
static void h3_film_campaign_begin(void);
static void h3_film_campaign_write_chunk(void);
static boolean h3_film_campaign_read_chunk(unsigned char const *chunk, long chunk_size);
static void h3_film_campaign_playback_frame(void);
static void h3_film_campaign_playback_started(void);
static void h3_film_campaign_tick_begins(long tick);
static void h3_film_mismatch(long tick, char const *what);
static void h3_film_apply_client_records(long kind);
static long h3_film_peek(void);
static long h3_film_get_byte(void);
static boolean h3_film_get(void *data, long size);
static unsigned long h3_film_read_long(unsigned char const *at);
static void h3_film_finish(char const *why);
static void h3_film_end_playback(char const *why);

static void h3_film_read_settings(void)
{
	char const *play;

	if (h3_film.read)
		return;
	h3_film.read = TRUE;
	h3_film.record = config_boolean("halo3.films_record") ? TRUE : FALSE;
	h3_film.verify = config_boolean("halo3.film_verify") ? TRUE : FALSE;
	play = config_string("halo3.film_play");
	if (play && play[0])
	{
		snprintf(h3_film.play_path, sizeof(h3_film.play_path), "%s", play);
		if (h3_film_load_file(h3_film.play_path))
		{
			h3_film.mode = _h3_film_playing;
			h3_film.record = FALSE;
		}
		else if (h3_film.verify)
		{
			platform_log("film: %s can't be played", h3_film.play_path);
			exit(2);
		}
	}
}

/* ---------- writing */

static void h3_film_put(void const *data, long size)
{
	if (!h3_film.file || h3_film.failed)
		return;
	if (h3_film.position + size > H3_FILM_MAXIMUM_SIZE || fwrite(data, 1, (size_t)size, h3_film.file) != (size_t)size)
	{
		platform_log("film: %s can't be written further (%s)", h3_film.part_path,
			h3_film.position + size > H3_FILM_MAXIMUM_SIZE ? "the largest film" : "write failed");
		h3_film.failed = TRUE;
		return;
	}
	h3_film.position += size;
}

static void h3_film_put_byte(long value)
{
	unsigned char byte = (unsigned char)value;

	h3_film_put(&byte, 1);
}

static void h3_film_put_long(unsigned long value)
{
	unsigned char bytes[4] = { (unsigned char)value, (unsigned char)(value >> 8), (unsigned char)(value >> 16),
		(unsigned char)(value >> 24) };

	h3_film_put(bytes, 4);
}

static void h3_film_store_long(unsigned char *at, unsigned long value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

static void h3_film_store_short(unsigned char *at, unsigned long value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
}

static void h3_film_store_quad(unsigned char *at, unsigned long long value)
{
	h3_film_store_long(at, (unsigned long)value);
	h3_film_store_long(at + 4, (unsigned long)(value >> 32));
}

static void h3_film_chunk_header(unsigned char *at, char const *type, long size, long major, long minor)
{
	memcpy(at, type, 4);
	h3_film_store_long(at + 4, (unsigned long)size);
	h3_film_store_short(at + 8, (unsigned long)major);
	h3_film_store_short(at + 10, (unsigned long)minor);
}

/* a level's file name, the end of its scenario path ("cyberdyne"): the film file's name and the flmh's map */
static char const *h3_film_map_base(char const *map)
{
	char const *base = map;
	char const *at;

	for (at = map; *at; at++)
	{
		if (*at == '\\' || *at == '/')
			base = at + 1;
	}
	return base;
}

/* the game type's name for the film file's name: letters and digits, the rest '-' ("Team-Slayer"); "campaign" or
"firefight" for those films */
static void h3_film_variant_name(char *out, long size)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long index;

	snprintf(out, (size_t)size, "game");
	if (h3_film_is_campaign())
	{
		snprintf(out, (size_t)size, "%s", h3_film.campaign.survival ? "firefight" : "campaign");
		return;
	}
	if (!game)
		return;
	for (index = 0; index < size - 1 && index < (long)NUMBEROF(game->variant.human_readable_game_description) &&
		game->variant.human_readable_game_description[index]; index++)
	{
		wchar_t c = game->variant.human_readable_game_description[index];

		out[index] = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ? (char)c : '-';
	}
	if (index > 0)
		out[index] = 0;
}

/* the game type's name as its variant has it, "Team Slayer", for the film list's text (ASCII: the description is) */
static void h3_film_variant_title(char *out, long size)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long index;

	snprintf(out, (size_t)size, "A game");
	if (!game)
		return;
	for (index = 0; index < size - 1 && index < (long)NUMBEROF(game->variant.human_readable_game_description) &&
		game->variant.human_readable_game_description[index]; index++)
	{
		wchar_t c = game->variant.human_readable_game_description[index];

		out[index] = c >= ' ' && c < 0x7F ? (char)c : '?';
	}
	if (index > 0)
		out[index] = 0;
}

/* the start of the file (_blf, chdr, athr, flmh): written empty at the
start, again with the film's length at its end */
static void h3_film_write_head(long ticks, long file_size)
{
	static unsigned char head[H3_FILM_START_SIZE + H3_FILM_CONTENT_SIZE + H3_FILM_AUTHOR_SIZE + H3_FILM_HEADER_SIZE];
	unsigned char *start = head;
	unsigned char *content = start + H3_FILM_START_SIZE;
	unsigned char *author = content + H3_FILM_CONTENT_SIZE;
	unsigned char *header = author + H3_FILM_AUTHOR_SIZE;
	unsigned char *metadata = content + 0x10;
	char const *map = h3_film_map_base(h3_film.setup.map_name);
	char description[128];
	boolean odst = h3_film.setup.title == 4;

	csmemset(head, 0, sizeof(head));
	/* _blf: its byte order mark, -2 as this machine writes it, and the file's name */
	h3_film_chunk_header(start, "_blf", H3_FILM_START_SIZE, 1, 2);
	h3_film_store_short(start + 0xC, 0xFFFE);
	snprintf((char *)start + 0xE, 32, "%s", odst ? "halo 3 odst saved film" : "halo 3 saved film");
	/* chdr: the film list's (saved_game_item_metadata: name, description,
	file type 11, size, date, length, game type) */
	h3_film_chunk_header(content, "chdr", H3_FILM_CONTENT_SIZE, 9, 2);
	/* (named by its level as the level's own .mapinfo names it - "The Pit", "The Ark" -, its file's name only where the
	level has none; the description "Slayer on The Pit", a mission's its name) */
	{
		char const *title = h3_level_display_name(map);
		unsigned char const *at = (unsigned char const *)(title ? title : map);
		long written = 0;

		while (*at && written < 15)
		{
			unsigned long c = *at++;

			/* (UTF-8 to the 16-bit characters the name is: two and three byte sequences) */
			if (c >= 0xE0 && at[0] && at[1])
				c = ((c & 0x0F) << 12) | ((unsigned long)(at[0] & 0x3F) << 6) | (at[1] & 0x3F), at += 2;
			else if (c >= 0xC0 && at[0])
				c = ((c & 0x1F) << 6) | (at[0] & 0x3F), at += 1;
			h3_film_store_short(metadata + 0x8 + written++ * 2, c);
		}
		if (h3_film_is_campaign())
			snprintf(description, sizeof(description), "%s", title ? title : map);
		else
		{
			char game_type[48];

			h3_film_variant_title(game_type, sizeof(game_type));
			snprintf(description, sizeof(description), "%s on %s", game_type, title ? title : map);
		}
	}
	memcpy(metadata + 0x28, description, strlen(description));
	h3_film_store_long(metadata + 0xB8, 11);
	h3_film_store_quad(metadata + 0xC8, (unsigned long long)file_size);
	h3_film_store_quad(metadata + 0xD0, (unsigned long long)time(NULL));
	h3_film_store_long(metadata + 0xD8, (unsigned long)(ticks / 30));
	h3_film_store_long(metadata + 0xDC, (unsigned long)NONE);
	h3_film_store_long(metadata + 0xE0, (unsigned long)NONE);
	h3_film_store_long(metadata + 0xE4, h3_film.setup.has_network_game ?
		(unsigned long)h3_film.setup.game.variant.game_engine_index : (unsigned long)NONE);
	h3_film_store_long(metadata + 0xE8, (unsigned long)NONE);
	/* athr: the build */
	h3_film_chunk_header(author, "athr", H3_FILM_AUTHOR_SIZE, 3, 1);
	snprintf((char *)author + 0xC, 16, "chupathingy");
	snprintf((char *)author + 0x24, 28, "chupathingy film %ld", h3_film.setup.version);
	/* flmh: Halo 3's film header, network version 0 (no Xbox 360 film's), no game options */
	h3_film_chunk_header(header, "flmh", H3_FILM_HEADER_SIZE, 10, 1);
	snprintf((char *)header + 0x10, 32, "chupathingy film %ld", h3_film.setup.version);
	h3_film_store_long(header + 0x30, 0);
	h3_film_store_long(header + 0x34, (unsigned long)h3_film.setup.version);
	h3_film_store_long(header + 0x40, (unsigned long)NONE);
	h3_film_store_long(header + 0x50, (unsigned long)MIN((long)strlen(map), 60));
	memcpy(header + 0x54, map, (size_t)MIN((long)strlen(map), 60));
	header[0x90] = 1;
	snprintf((char *)header + 0x98, 128, "local");
	h3_film_store_long(header + 0xF928, (unsigned long)time(NULL));
	h3_film_store_long(header + 0xF92C, (unsigned long)ticks);
	h3_film_store_long(header + 0xF930, (unsigned long)NONE);
	h3_film_put(head, sizeof(head));
}

static void h3_film_write_setup(void)
{
	unsigned char header[H3_FILM_BLF_HEADER];

	h3_film_chunk_header(header, "cfst", H3_FILM_BLF_HEADER + (long)sizeof(h3_film.setup), 1, 1);
	h3_film_put(header, sizeof(header));
	h3_film_put(&h3_film.setup, sizeof(h3_film.setup));
	h3_film_campaign_write_chunk();
	/* flmd: its size when the film ends */
	h3_film_chunk_header(header, "flmd", 0, 1, 1);
	h3_film_put(header, sizeof(header));
	h3_film.stream_start = h3_film.position;
}

static void h3_film_folder(char *out, long size)
{
	char const *root = platform_save_root();

	snprintf(out, (size_t)size, "%s/%s/films/recent", root ? root : ".", halo3odst_mode_active() ? "halo3odst" : "halo3");
}

static void h3_film_make_folders(char const *path)
{
	char partial[H3_FILM_PATH];
	long index;

	snprintf(partial, sizeof(partial), "%s", path);
	for (index = 1; partial[index]; index++)
	{
		if (partial[index] == '/' || partial[index] == '\\')
		{
			char c = partial[index];

			partial[index] = 0;
			posix_make_directory(partial);
			partial[index] = c;
		}
	}
	posix_make_directory(partial);
}

/* the oldest recent films beyond the kept number removed (their names begin with their date) */
static void h3_film_keep_recent(void)
{
	for (;;)
	{
		void *folder = posix_directory_open(h3_film.folder);
		char name[256];
		char oldest[256] = "";
		long count = 0;

		if (!folder)
			return;
		while (posix_directory_next(folder, name, sizeof(name)))
		{
			size_t length = strlen(name);

			if (length < 6 || strcmp(name + length - 5, ".film"))
				continue;
			count++;
			if (!oldest[0] || strcmp(name, oldest) < 0)
				snprintf(oldest, sizeof(oldest), "%s", name);
		}
		posix_directory_close(folder);
		if (count <= H3_FILM_RECENT_KEPT || !oldest[0])
			return;
		{
			char path[H3_FILM_PATH];

			snprintf(path, sizeof(path), "%s/%s", h3_film.folder, oldest);
			if (remove(path) != 0)
				return;
			platform_log("film: the oldest recent film %s removed (%d kept)", oldest, H3_FILM_RECENT_KEPT);
		}
	}
}

static void h3_film_finish(char const *why)
{
	long end;
	unsigned char footer[H3_FILM_END_SIZE];
	unsigned char data_header[H3_FILM_BLF_HEADER];
	long size;
	long stream_size;
	boolean ok;

	if (h3_film.mode != _h3_film_recording || !h3_film.file)
		return;
	h3_film_put_byte(_h3_film_record_end);
	h3_film_put_byte(0);
	end = h3_film.position;
	stream_size = end - h3_film.stream_start;
	csmemset(footer, 0, sizeof(footer));
	h3_film_chunk_header(footer, "_eof", H3_FILM_END_SIZE, 1, 1);
	h3_film_store_long(footer + 0xC, (unsigned long)(end + H3_FILM_END_SIZE));
	h3_film_put(footer, sizeof(footer));
	/* (padded to 4 KB, as Halo 3's) */
	size = h3_film.position;
	while (!h3_film.failed && (size & 4095))
	{
		h3_film_put_byte(0);
		size++;
	}
	ok = !h3_film.failed && h3_film.ticks > 0;
	if (ok)
	{
		fseek(h3_film.file, 0, SEEK_SET);
		h3_film.position = 0;
		h3_film_write_head(h3_film.ticks, size);
		fseek(h3_film.file, h3_film.stream_start - H3_FILM_BLF_HEADER, SEEK_SET);
		h3_film.position = h3_film.stream_start - H3_FILM_BLF_HEADER;
		h3_film_chunk_header(data_header, "flmd", H3_FILM_BLF_HEADER + stream_size, 1, 1);
		h3_film_put(data_header, sizeof(data_header));
		ok = !h3_film.failed;
	}
	if (fclose(h3_film.file) != 0)
		ok = FALSE;
	h3_film.file = NULL;
	h3_film.mode = _h3_film_off;
	if (ok && posix_replace_file(h3_film.part_path, h3_film.final_path) == 0)
	{
		platform_log("film: recorded %s (%s): %ld ticks, %ld bytes, %.1f KB a minute", h3_film.final_path, why,
			h3_film.ticks, size, h3_film.ticks > 0 ? (double)stream_size / 1024.0 / ((double)h3_film.ticks / 1800.0) : 0.0);
		h3_film_keep_recent();
	}
	else
	{
		platform_log("film: %s not kept (%s)", h3_film.part_path, ok ? "can't rename it" : h3_film.failed ? "write failed" : "no ticks");
		remove(h3_film.part_path);
	}
}

static void h3_film_at_exit(void)
{
	h3_film_finish("the game quit");
	/* (a film still playing: how far it got, said without another exit) */
	if (h3_film.mode == _h3_film_playing && h3_film.started && !h3_film.ended)
	{
		h3_film.verify = FALSE;
		h3_film_end_playback("the game quit");
	}
}

/* the machine this one is in the game: its first local player's, NONE when it has none */
static long h3_film_local_machine(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->local_player_index != NONE)
			return player->network_player_data.machine_index;
	}
	return NONE;
}

/* a game to record: a game in progress, past the menus, that this machine runs */
static boolean h3_film_should_record(void)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!h3_film.record || !h3_film_title() || !h3_film_game_on())
		return FALSE;
	if (determinism_check_active())
		return FALSE;
	/* (a joined machine's game is the host's: it records nothing) */
	if (!server && global_network_game_client_get())
		return FALSE;
	return TRUE;
}

static void h3_film_begin(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	char stamp[32];
	char variant[32];
	time_t now = time(NULL);
	struct tm *local = localtime(&now);

	csmemset(&h3_film.setup, 0, sizeof(h3_film.setup));
	h3_film.setup.version = H3_FILM_VERSION;
	h3_film.setup.title = halo3odst_mode_active() ? 4 : 3;
	h3_film.setup.action_size = sizeof(struct player_action);
	h3_film.setup.network_game_size = sizeof(struct network_game);
	h3_film.setup.network_player_size = sizeof(struct network_player);
	h3_film.setup.start_tick = game_time_get();
	h3_film.setup.options_seed = h3_film.options_seed;
	h3_film.setup.network_seed = game ? game->random_seed : 0;
	h3_film.setup.rules = host_rules_host_air_turn_aim() ? 1 : 0;
	h3_film.setup.host_spectates = config_boolean("network.host_spectates") ? 1 : 0;
	h3_film.setup.local_machine_index = h3_film_local_machine();
	h3_film.setup.check_ticks = H3_FILM_CHECK_TICKS;
	snprintf(h3_film.setup.map_name, sizeof(h3_film.setup.map_name), "%s",
		cache_file_loaded_map_name() ? cache_file_loaded_map_name() : "");
	snprintf(h3_film.setup.files, sizeof(h3_film.setup.files), "%s", !halo3odst_mode_active() && halo3_files_set() ? halo3_files_set() : "");
	if (game)
	{
		h3_film.setup.has_network_game = 1;
		h3_film.setup.game = *game;
	}
	h3_film_campaign_begin();
	h3_film.setup.bot_skill = mpbots_skill();
	{
		long index;
		struct data_iterator iterator;
		struct player_datum *player;

		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
			h3_film.setup.bot_machines[index] = mpbots_machine_is_bot(index) ? 1 : 0;
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

			if (absolute_index >= 0 && absolute_index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
				h3_appearance_player(iterator.datum_index, &h3_film.setup.appearances[absolute_index]);
			if (player->local_player_index != NONE && host_rules_host_spectates(iterator.datum_index))
				h3_film.setup.host_watched = 1;
		}
	}
	h3_film_folder(h3_film.folder, sizeof(h3_film.folder));
	h3_film_make_folders(h3_film.folder);
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local ? local : gmtime(&now));
	h3_film_variant_name(variant, sizeof(variant));
	snprintf(h3_film.final_path, sizeof(h3_film.final_path), "%s/%s_%s_%s.film", h3_film.folder, stamp,
		h3_film_map_base(h3_film.setup.map_name), variant);
	snprintf(h3_film.part_path, sizeof(h3_film.part_path), "%s.part", h3_film.final_path);
	h3_film.file = fopen(h3_film.part_path, "w+b");
	h3_film.failed = FALSE;
	h3_film.position = 0;
	h3_film.ticks = 0;
	h3_film.tick_open = FALSE;
	h3_film.seat_count = 0;
	csmemset(h3_film.last, 0, sizeof(h3_film.last));
	csmemset(h3_film.identifiers, 0, sizeof(h3_film.identifiers));
	if (!h3_film.file)
	{
		platform_log("film: can't write %s: not recorded", h3_film.part_path);
		h3_film.record = FALSE;
		return;
	}
	h3_film.mode = _h3_film_recording;
	h3_film_write_head(0, 0);
	h3_film_write_setup();
	if (!h3_film.exit_hooked)
	{
		h3_film.exit_hooked = TRUE;
		atexit(h3_film_at_exit);
	}
	platform_log("film: recording %s from tick %ld (seed %08lx, network seed %08lx, %s machine %ld)",
		h3_film.part_path, h3_film.setup.start_tick, h3_film.setup.options_seed, h3_film.setup.network_seed,
		h3_film.setup.host_spectates ? "watching" : "playing", h3_film.setup.local_machine_index);
}

/* the players who came and went since the last tick (both ways the same:
a player's last action starts again from nothing) */
static void h3_film_write_players(void)
{
	boolean present[H3_FILM_PLAYERS];
	struct data_iterator iterator;
	struct player_datum *player;
	long index;

	csmemset(present, 0, sizeof(present));
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		short identifier = (short)(iterator.datum_index >> 16);

		if (absolute_index < 0 || absolute_index >= H3_FILM_PLAYERS)
			continue;
		present[absolute_index] = TRUE;
		if (h3_film.identifiers[absolute_index] != identifier)
		{
			h3_film.identifiers[absolute_index] = identifier;
			csmemset(&h3_film.last[absolute_index], 0, sizeof(h3_film.last[absolute_index]));
			h3_film_put_byte(_h3_film_record_player);
			h3_film_put_byte(absolute_index);
			h3_film_put_byte(identifier & 0xFF);
			h3_film_put_byte((identifier >> 8) & 0xFF);
			h3_film_put(&player->network_player_data, sizeof(player->network_player_data));
			{
				struct h3_appearance appearance;

				h3_appearance_player(iterator.datum_index, &appearance);
				h3_film_put(&appearance, sizeof(appearance));
			}
		}
	}
	for (index = 0; index < H3_FILM_PLAYERS; index++)
	{
		if (!present[index] && h3_film.identifiers[index])
		{
			h3_film.identifiers[index] = 0;
			h3_film_put_byte(_h3_film_record_player_gone);
			h3_film_put_byte(index);
		}
	}
}

static void h3_film_write_tick(boolean dequeued, struct player_action const *actions)
{
	long index;

	h3_film_write_players();
	h3_film_put_byte(_h3_film_record_tick);
	h3_film_put_byte(dequeued ? 1 : 0);
	for (index = 0; dequeued && index < H3_FILM_PLAYERS; index++)
	{
		unsigned long const *now = (unsigned long const *)&actions[index];
		unsigned long *last = (unsigned long *)&h3_film.last[index];
		long word;
		long mask = 0;

		if (!h3_film.identifiers[index])
			continue;
		for (word = 0; word < H3_FILM_ACTION_WORDS; word++)
		{
			if (now[word] != last[word])
				mask |= 1 << word;
		}
		if (!mask)
			continue;
		h3_film_put_byte(index);
		h3_film_put_byte(mask);
		for (word = 0; word < H3_FILM_ACTION_WORDS; word++)
		{
			if (TEST_FLAG(mask, word))
			{
				h3_film_put_long(now[word]);
				last[word] = now[word];
			}
		}
	}
	h3_film_put_byte(0xFF);
	for (index = 0; index < h3_film.seat_count; index++)
	{
		h3_film_put_byte(_h3_film_record_seat);
		h3_film_put_long((unsigned long)h3_film.seats[index][0]);
		h3_film_put_long((unsigned long)h3_film.seats[index][1]);
		h3_film_put_long((unsigned long)h3_film.seats[index][2]);
	}
	h3_film.seat_count = 0;
	h3_film.ticks++;
}

/* ---------- reading */

static unsigned long h3_film_read_long(unsigned char const *at)
{
	return (unsigned long)at[0] | ((unsigned long)at[1] << 8) | ((unsigned long)at[2] << 16) | ((unsigned long)at[3] << 24);
}

static boolean h3_film_load_file(char const *path)
{
	FILE *file = fopen(path, "rb");
	long size;
	long at;
	boolean have_setup = FALSE;

	h3_film.stream_end = 0;
	csmemset(&h3_film.campaign, 0, sizeof(h3_film.campaign));
	if (!file)
	{
		platform_log("film: can't open %s", path);
		return FALSE;
	}
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	fseek(file, 0, SEEK_SET);
	if (size <= 0 || size > H3_FILM_MAXIMUM_SIZE)
	{
		fclose(file);
		platform_log("film: %s is no film (its size)", path);
		return FALSE;
	}
	if (h3_film.data)
		free(h3_film.data);
	h3_film.is_clip = FALSE;
	h3_film.length = 0;
	csmemset(&h3_film.clip, 0, sizeof(h3_film.clip));
	h3_film.data = (unsigned char *)malloc((size_t)size);
	if (!h3_film.data || fread(h3_film.data, 1, (size_t)size, file) != (size_t)size)
	{
		fclose(file);
		platform_log("film: can't read %s", path);
		return FALSE;
	}
	fclose(file);
	h3_film.size = size;
	if (size < H3_FILM_START_SIZE || memcmp(h3_film.data, "_blf", 4))
	{
		platform_log("film: %s is no BLF file", path);
		return FALSE;
	}
	for (at = 0; at + H3_FILM_BLF_HEADER <= size;)
	{
		unsigned char const *chunk = h3_film.data + at;
		long chunk_size = (long)h3_film_read_long(chunk + 4);

		if (chunk_size < H3_FILM_BLF_HEADER || at + chunk_size > size)
			break;
		if (!memcmp(chunk, "flmh", 4) && h3_film_read_long(chunk + 0x30) != 0)
		{
			platform_log("film: %s is an Xbox 360 film (network version %lu): not played here", path,
				h3_film_read_long(chunk + 0x30));
			return FALSE;
		}
		if (!memcmp(chunk, "flmh", 4) && chunk_size >= 0xF930)
			h3_film.length = (long)h3_film_read_long(chunk + 0xF92C);
		if (!memcmp(chunk, "clip", 4) && chunk_size - H3_FILM_BLF_HEADER == (long)sizeof(h3_film.clip))
		{
			memcpy(&h3_film.clip, chunk + H3_FILM_BLF_HEADER, sizeof(h3_film.clip));
			h3_film.is_clip = TRUE;
		}
		if (!memcmp(chunk, "cfst", 4))
		{
			if (chunk_size - H3_FILM_BLF_HEADER != (long)sizeof(h3_film.setup))
			{
				platform_log("film: %s is of another build (its setup's size)", path);
				return FALSE;
			}
			memcpy(&h3_film.setup, chunk + H3_FILM_BLF_HEADER, sizeof(h3_film.setup));
			have_setup = TRUE;
		}
		if (!memcmp(chunk, "cfcg", 4) && !h3_film_campaign_read_chunk(chunk, chunk_size))
		{
			platform_log("film: %s is of another build (its campaign settings)", path);
			return FALSE;
		}
		if (!memcmp(chunk, "flmd", 4))
		{
			h3_film.cursor = at + H3_FILM_BLF_HEADER;
			h3_film.stream_end = at + chunk_size;
		}
		if (!memcmp(chunk, "_eof", 4))
			break;
		at += chunk_size;
	}
	if (!have_setup || !h3_film.stream_end ||
		h3_film.setup.version != (h3_film_is_campaign() ? H3_FILM_VERSION_CAMPAIGN : H3_FILM_VERSION) ||
		h3_film.setup.action_size != (long)sizeof(struct player_action) ||
		h3_film.setup.network_game_size != (long)sizeof(struct network_game) ||
		h3_film.setup.network_player_size != (long)sizeof(struct network_player))
	{
		platform_log("film: %s is not a film of this build", path);
		return FALSE;
	}
	h3_film.stream_begin = h3_film.cursor;
	csmemset(h3_film.last, 0, sizeof(h3_film.last));
	csmemset(h3_film.identifiers, 0, sizeof(h3_film.identifiers));
	memcpy(h3_film.appearances, h3_film.setup.appearances, sizeof(h3_film.appearances));
	h3_film.first_bad_tick = NONE;
	h3_film.expected_tick = h3_film.setup.start_tick;
	if (h3_film.is_clip)
		platform_log("film: %s is a clip of %s: ticks %ld to %ld", path, h3_film.clip.film, h3_film.clip.start_tick, h3_film.clip.end_tick);
	platform_log("film: playing %s: %s from tick %ld, %ld bytes of ticks, seed %08lx, network seed %08lx, machine %ld",
		path, h3_film.setup.map_name, h3_film.setup.start_tick, h3_film.stream_end - h3_film.cursor,
		h3_film.setup.options_seed, h3_film.setup.network_seed, h3_film.setup.local_machine_index);
	return TRUE;
}

static boolean h3_film_get(void *data, long size)
{
	if (h3_film.cursor + size > h3_film.stream_end)
		return FALSE;
	memcpy(data, h3_film.data + h3_film.cursor, (size_t)size);
	h3_film.cursor += size;
	return TRUE;
}

static long h3_film_get_byte(void)
{
	unsigned char byte;

	return h3_film_get(&byte, 1) ? byte : -1;
}

static long h3_film_peek(void)
{
	return h3_film.cursor < h3_film.stream_end ? h3_film.data[h3_film.cursor] : -1;
}

static void h3_film_end_playback(char const *why);

static void h3_film_mismatch(long tick, char const *what)
{
	h3_film.checks_failed++;
	if (h3_film.first_bad_tick == NONE)
	{
		h3_film.first_bad_tick = tick;
		snprintf(h3_film.why, sizeof(h3_film.why), "%s", what);
		platform_log("film: out of sync at tick %ld: %s", tick, what);
		/* (a check stops at the first: nothing after it is the film's game) */
		if (h3_film.verify)
			h3_film_end_playback("out of sync");
	}
}

static void h3_film_end_playback(char const *why)
{
	if (h3_film.ended)
		return;
	/* (the Theater's film stays on its last tick, its game held there, until it is left) */
	if (h3_film.theater && !h3_film.leaving && (main_menu_is_active() ? FALSE : game_in_progress()))
	{
		if (!h3_film.at_end)
		{
			h3_film.at_end = TRUE;
			platform_log("film: the Theater's film at its end, tick %ld: %ld of %ld checks matched (%s)",
				h3_film.expected_tick - 1, h3_film.checks - h3_film.checks_failed, h3_film.checks, why);
		}
		return;
	}
	h3_film.ended = TRUE;
	if (h3_film.checks_failed)
	{
		platform_log("film: OUT OF SYNC from tick %ld (%s); %ld of %ld checks matched, %ld ticks played (%s)",
			h3_film.first_bad_tick, h3_film.why, h3_film.checks - h3_film.checks_failed, h3_film.checks,
			h3_film.ticks_played, why);
	}
	else
	{
		platform_log("film: in sync to tick %ld: %ld of %ld checks matched, %ld ticks played (%s)",
			h3_film.expected_tick - 1, h3_film.checks, h3_film.checks, h3_film.ticks_played, why);
	}
	if (h3_film.verify)
		exit(h3_film.checks_failed || !h3_film.checks ? 3 : 0);
	h3_film.mode = _h3_film_off;
	h3_film.theater = FALSE;
}

/* the players' records before a tick, checked against this game's */
static void h3_film_read_players(long tick)
{
	for (;;)
	{
		long type = h3_film_peek();

		if (type == _h3_film_record_player)
		{
			unsigned char bytes[3];
			struct network_player network_player;
			long index;
			short identifier;
			struct player_datum *player;

			h3_film_get_byte();
			struct h3_appearance appearance;

			if (!h3_film_get(bytes, 3) || !h3_film_get(&network_player, sizeof(network_player)) ||
				!h3_film_get(&appearance, sizeof(appearance)))
			{
				return;
			}
			index = bytes[0];
			identifier = (short)(bytes[1] | (bytes[2] << 8));
			if (index >= H3_FILM_PLAYERS)
				continue;
			h3_film.appearances[index] = appearance;
			h3_film.identifiers[index] = identifier;
			csmemset(&h3_film.last[index], 0, sizeof(h3_film.last[index]));
			player = (struct player_datum *)datum_try_and_get(player_data, ((long)(word)identifier << 16) | index);
			if (!player)
			{
				char what[96];

				snprintf(what, sizeof(what), "player %ld (identifier %d) is not in this game", index, identifier);
				h3_film_mismatch(tick, what);
			}
		}
		else if (type == _h3_film_record_player_gone)
		{
			long index;

			h3_film_get_byte();
			index = h3_film_get_byte();
			if (index >= 0 && index < H3_FILM_PLAYERS)
				h3_film.identifiers[index] = 0;
		}
		else
			return;
	}
}

/* ---------- playback's lobby: the film's game, hosted again */


static void h3_film_playback_lobby(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game;
	struct network_game const *film = &h3_film.setup.game;
	long machine_of[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	long index;

	if (h3_film.lobby_done || !server || !h3_film.setup.has_network_game || !network_game_server_lobby_is_open(server))
		return;
	game = network_game_server_get_game(server);
	/* (the film's players of this machine in the lobby first, in their slots: the others after them) */
	{
		long film_local = 0;
		long here_local = 0;

		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
		{
			if (network_player_is_valid((struct network_player *)&film->players[index]) &&
				film->players[index].machine_index == h3_film.setup.local_machine_index)
			{
				film_local++;
			}
			if (network_player_is_valid(&game->players[index]) && game->players[index].machine_index == H3_FILM_HOST_MACHINE)
				here_local++;
		}
		if (here_local < film_local)
			return;
	}
	h3_film.lobby_done = TRUE;
	game->variant = film->variant;
	game->variant_options = film->variant_options;
	game->cooperative_flags = film->cooperative_flags;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
		machine_of[index] = NONE;
	/* every other machine's players a virtual machine's, machine by machine */
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *player = &film->players[index];
		long machine = player->machine_index;

		if (!network_player_is_valid((struct network_player *)player) || machine < 0 ||
			machine >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
			continue;
		if (machine == h3_film.setup.local_machine_index)
		{
			machine_of[machine] = H3_FILM_HOST_MACHINE;
			continue;
		}
		if (machine_of[machine] == NONE)
		{
			machine_of[machine] = network_game_server_port_add_virtual_machine(film->machines[machine].name, 0);
			if (machine_of[machine] == NONE)
			{
				platform_log("film: no room for machine %ld", machine);
				continue;
			}
			h3_film.bots_here[machine_of[machine]] = h3_film.setup.bot_machines[machine];
			h3_film.clients_here[machine_of[machine]] = !h3_film.setup.bot_machines[machine];
		}
		if (!network_game_server_port_add_virtual_player(machine_of[machine], player->name, player->primary_color_index))
			platform_log("film: no room for player %ld", index);
	}
	/* the teams, colours and emblems as they were */
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player const *recorded = &film->players[index];
		long slot;

		if (!network_player_is_valid((struct network_player *)recorded) || recorded->machine_index < 0 ||
			recorded->machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
			continue;
		for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
		{
			struct network_player *player = &game->players[slot];

			if (network_player_is_valid(player) && player->machine_index == machine_of[recorded->machine_index] &&
				player->controller_index == recorded->controller_index)
			{
				player->team_index = recorded->team_index;
				player->primary_color_index = recorded->primary_color_index;
				player->icon_index = recorded->icon_index;
				if (slot != index)
					platform_log("film: player %ld is in slot %ld here", index, slot);
				break;
			}
		}
	}
	network_game_server_send_game_data_pregame(server);
	platform_log("film: the lobby set up as the film's (%d players)", (int)game->player_count);
}

/* ---------- a host's clients' word */

struct h3_film_reconcile_record
{
	long object_index;
	unsigned char given;
	real_point3d position;
	real_vector3d forward;
	real_vector3d up;
	real_vector3d velocity;
	real_vector3d angular_velocity;
	real blend_distance;
};

struct h3_film_damage_record
{
	long object_index;
	short node_index;
	short region_index;
	short material_index;
	unsigned char has_normal;
	real_vector3d normal;
	struct damage_data damage;
};

/* a record that says its size, which must be this build's */
static boolean h3_film_get_sized(void *data, long size)
{
	long low = h3_film_get_byte();
	long high = h3_film_get_byte();

	if (low < 0 || high < 0 || (low | (high << 8)) != size)
	{
		platform_log("film: a record of %ld bytes, this build's has %ld", low < 0 || high < 0 ? -1L : (low | (high << 8)), size);
		h3_film.cursor = h3_film.stream_end;
		return FALSE;
	}
	return h3_film_get(data, size);
}

/* the records of kind (and, at the tick's network step, the reconciles) up to the next of another kind, played */
static void h3_film_apply_client_records(long kind)
{
	void network_damage_host_deal_report(struct damage_data *damage, long object_index, short node_index,
		short region_index, short material_index, real_vector3d const *normal);

	for (;;)
	{
		long type = h3_film_peek();

		if (type == _h3_film_record_reconcile && kind == _h3_film_record_damage)
		{
			struct h3_film_reconcile_record record;

			h3_film_get_byte();
			if (!h3_film_get_sized(&record, sizeof(record)))
				return;
			if (object_try_and_get(record.object_index))
			{
				network_objects_reconcile(record.object_index, &record.position, &record.forward, &record.up,
					TEST_FLAG(record.given, 0) ? &record.velocity : NULL,
					TEST_FLAG(record.given, 1) ? &record.angular_velocity : NULL, record.blend_distance);
			}
		}
		else if (type == kind)
		{
			struct h3_film_damage_record record;

			h3_film_get_byte();
			if (!h3_film_get_sized(&record, sizeof(record)))
				return;
			record.damage.material_response = NULL;
			if (object_try_and_get(record.object_index))
			{
				network_damage_host_deal_report(&record.damage, record.object_index, record.node_index,
					record.region_index, record.material_index, record.has_normal ? &record.normal : NULL);
			}
		}
		else
			return;
	}
}

void h3_film_client_state_begin(void)
{
	if (!h3_film.read || !h3_film_title())
		return;
	if (h3_film.mode == _h3_film_recording)
		h3_film.client_state = TRUE;
	else if (h3_film.mode == _h3_film_playing && h3_film.started && !h3_film.ended)
		h3_film_apply_client_records(_h3_film_record_damage);
}

void h3_film_client_state_end(void)
{
	h3_film.client_state = FALSE;
}

/* a record with its size before it (h3_film_get_sized reads it): the type, the size's two bytes, the record */
static void h3_film_put_sized(long type, void const *data, long size)
{
	h3_film_put_byte(type);
	h3_film_put_byte(size & 0xFF);
	h3_film_put_byte(size >> 8);
	h3_film_put(data, size);
}

void h3_film_reconcile(long object_index, real_point3d const *position, real_vector3d const *forward,
	real_vector3d const *up, real_vector3d const *velocity, real_vector3d const *angular_velocity, real blend_distance)
{
	struct h3_film_reconcile_record record;

	if (h3_film.mode != _h3_film_recording || !h3_film.client_state || !h3_film.file)
		return;
	csmemset(&record, 0, sizeof(record));
	record.object_index = object_index;
	record.position = *position;
	record.forward = *forward;
	record.up = *up;
	if (velocity)
	{
		record.given |= 1;
		record.velocity = *velocity;
	}
	if (angular_velocity)
	{
		record.given |= 2;
		record.angular_velocity = *angular_velocity;
	}
	record.blend_distance = blend_distance;
	h3_film_put_sized(_h3_film_record_reconcile, &record, sizeof(record));
}

void h3_film_report_damage(struct damage_data const *damage, long object_index, short node_index,
	short region_index, short material_index, real_vector3d const *normal)
{
	struct h3_film_damage_record record;

	if (h3_film.mode != _h3_film_recording || !h3_film.file)
		return;
	csmemset(&record, 0, sizeof(record));
	record.object_index = object_index;
	record.node_index = node_index;
	record.region_index = region_index;
	record.material_index = material_index;
	record.has_normal = normal ? 1 : 0;
	if (normal)
		record.normal = *normal;
	record.damage = *damage;
	record.damage.material_response = NULL;
	h3_film_put_sized(h3_film.in_tick ? _h3_film_record_damage : _h3_film_record_damage_between, &record, sizeof(record));
}

/* ---------- the hooks */

static void h3_film_theater_frame(void);
static void h3_film_theater_test(void);

void h3_film_game_load(unsigned long *random_seed)
{
	h3_film_read_settings();
	if (!h3_film_title())
		return;
	if (h3_film.mode == _h3_film_recording)
		h3_film_finish("another game");
	if (h3_film.mode == _h3_film_playing)
	{
		void network_game_set_random_seed(long random_seed);

		h3_film.level_pending = FALSE;
		*random_seed = h3_film.setup.options_seed;
		network_game_set_random_seed((long)h3_film.setup.network_seed);
		host_rules_set_air_turn_aim(h3_film.setup.rules & 1 ? TRUE : FALSE);
		return;
	}
	h3_film.options_seed = *random_seed;
	h3_film.loaded = TRUE;
}

boolean h3_film_dequeued(boolean dequeued)
{
	long tick;

	if (!h3_film.read || !h3_film_title())
		return dequeued;
	if (h3_film.mode == _h3_film_playing)
	{
		long type;

		if (h3_film.ended || h3_film.level_pending || !h3_film_game_on())
			return dequeued;
		tick = game_time_get();
		if (!h3_film.started)
		{
			struct network_game_server *server = global_network_game_server_get();
			struct network_game *game = server ? network_game_server_get_game(server) : NULL;

			h3_film.started = TRUE;
			mpbots_keep_skill((short)h3_film.setup.bot_skill);
			if (tick != h3_film.setup.start_tick)
				platform_log("film: the game is at tick %ld, the film began at %ld", tick, h3_film.setup.start_tick);
			if (game && memcmp(&game->variant, &h3_film.setup.game.variant, sizeof(game->variant)))
				platform_log("film: the game's variant is not the film's");
			h3_film_campaign_playback_started();
		}
		h3_film_campaign_tick_begins(tick);
		if (h3_film.ended)
			return dequeued;
		h3_film.in_tick = TRUE;
		if (tick != h3_film.expected_tick)
		{
			char what[64];

			snprintf(what, sizeof(what), "the game's tick is %ld, the film's %ld", tick, h3_film.expected_tick);
			h3_film_mismatch(tick, what);
			h3_film.expected_tick = tick;
		}
		h3_film_read_players(tick);
		type = h3_film_get_byte();
		if (type != _h3_film_record_tick)
		{
			h3_film_end_playback(type == _h3_film_record_end ? "the film ended" : "the film ran out");
			return dequeued;
		}
		dequeued = h3_film_get_byte() & 1 ? TRUE : FALSE;
		if (!dequeued)
		{
			/* (no actions: the tick's end) */
			h3_film_get_byte();
		}
		h3_film.tick_open = dequeued;
		h3_film.expected_tick++;
		h3_film.ticks_played++;
		return dequeued;
	}
	if (h3_film.mode == _h3_film_off && h3_film.loaded && h3_film_should_record())
	{
		h3_film.loaded = FALSE;
		h3_film_begin();
	}
	if (h3_film.mode != _h3_film_recording)
		return dequeued;
	h3_film.in_tick = TRUE;
	if (dequeued)
		h3_film.tick_open = TRUE;
	else
		h3_film_write_tick(FALSE, NULL);
	return dequeued;
}

void h3_film_actions(struct player_action *actions)
{
	long index;

	if (!h3_film.tick_open)
		return;
	h3_film.tick_open = FALSE;
	if (h3_film.mode == _h3_film_recording)
	{
		h3_film_write_tick(TRUE, actions);
		return;
	}
	if (h3_film.mode != _h3_film_playing)
		return;
	for (;;)
	{
		long player_index = h3_film_get_byte();
		long mask;
		long word;

		if (player_index < 0 || player_index == 0xFF)
			break;
		mask = h3_film_get_byte();
		if (player_index >= H3_FILM_PLAYERS || mask < 0)
			break;
		for (word = 0; word < H3_FILM_ACTION_WORDS; word++)
		{
			if (TEST_FLAG(mask, word))
			{
				unsigned char bytes[4];

				if (!h3_film_get(bytes, 4))
					break;
				((unsigned long *)&h3_film.last[player_index])[word] = h3_film_read_long(bytes);
			}
		}
	}
	for (index = 0; index < H3_FILM_PLAYERS; index++)
	{
		if (h3_film.identifiers[index])
			actions[index] = h3_film.last[index];
	}
	while (h3_film_peek() == _h3_film_record_seat)
	{
		unsigned char bytes[12];
		long unit_index, vehicle_index;

		h3_film_get_byte();
		if (!h3_film_get(bytes, sizeof(bytes)))
			break;
		unit_index = (long)h3_film_read_long(bytes);
		vehicle_index = (long)h3_film_read_long(bytes + 4);
		if (object_try_and_get(unit_index) && object_try_and_get(vehicle_index))
			unit_enter_seat(unit_index, vehicle_index, (short)h3_film_read_long(bytes + 8));
	}
}

void h3_film_tick_end(void)
{
	long tick;

	if (!h3_film.read || !h3_film_title())
		return;
	if (h3_film.mode == _h3_film_recording)
	{
		h3_film.in_tick = FALSE;
		tick = game_time_get() - 1;
		if (h3_film.ticks > 0 && (tick - h3_film.setup.start_tick + 1) % H3_FILM_CHECK_TICKS == 0)
		{
			unsigned long long hash;
			unsigned long seed;
			long count;

			if (determinism_check_state_hash(&hash, &seed, &count))
			{
				unsigned char record[21];

				record[0] = _h3_film_record_check;
				h3_film_store_long(record + 1, (unsigned long)tick);
				h3_film_store_quad(record + 5, hash);
				h3_film_store_long(record + 13, seed);
				h3_film_store_long(record + 17, (unsigned long)count);
				h3_film_put(record, sizeof(record));
			}
		}
		if (!h3_film_is_campaign() && (!game_engine_running() || game_engine_postgame_mode() != 0))
			h3_film_finish("the game ended");
		return;
	}
	h3_film.in_tick = FALSE;
	if (h3_film.mode != _h3_film_playing || h3_film.ended || !h3_film.started)
		return;
	tick = game_time_get() - 1;
	if (h3_film_peek() == _h3_film_record_check)
	{
		unsigned char record[20];
		unsigned long long hash;
		unsigned long seed;
		long count;

		h3_film_get_byte();
		if (!h3_film_get(record, sizeof(record)))
			return;
		if ((long)h3_film_read_long(record) != tick)
		{
			char what[64];

			snprintf(what, sizeof(what), "the film's check is of tick %ld", (long)h3_film_read_long(record));
			h3_film_mismatch(tick, what);
		}
		else if (determinism_check_state_hash(&hash, &seed, &count))
		{
			unsigned long long recorded = (unsigned long long)h3_film_read_long(record + 4) |
				((unsigned long long)h3_film_read_long(record + 8) << 32);

			h3_film.checks++;
			if (hash != recorded)
			{
				char what[128];

				snprintf(what, sizeof(what), "hash %016llx, the film's %016llx (seed %08lx / %08lx, objects %ld / %ld)",
					hash, recorded, seed, h3_film_read_long(record + 12), count, (long)h3_film_read_long(record + 16));
				h3_film_mismatch(tick, what);
			}
		}
	}
	h3_film_apply_client_records(_h3_film_record_damage_between);
	h3_film.cut = h3_film.cursor;
	if (h3_film_peek() == _h3_film_record_end || h3_film_peek() < 0)
		h3_film_end_playback(h3_film_peek() < 0 ? "the film ran out" : "the film ended");
}

void h3_film_frame(void)
{
	h3_film_read_settings();
	if (!h3_film_title())
		return;
	if (h3_film.mode == _h3_film_recording && (main_menu_is_active() || !game_in_progress()))
		h3_film_finish("the game was left");
	/* (the game over: its scores may come up with no tick to end) */
	if (h3_film.mode == _h3_film_recording && !h3_film_is_campaign() &&
		(!game_engine_running() || game_engine_postgame_mode() != 0))
	{
		h3_film_finish("the game ended");
	}
	if (h3_film.mode == _h3_film_playing)
	{
		h3_film_campaign_playback_frame();
		h3_film_playback_lobby();
		if (h3_film.theater)
			h3_film_theater_frame();
		if (h3_film.mode == _h3_film_playing && h3_film.started && !h3_film.ended && (main_menu_is_active() || !game_in_progress()))
		{
			h3_film.leaving = FALSE;
			h3_film_end_playback("the game was left");
			if (h3_film.theater || h3_film.mode == _h3_film_off)
			{
				h3_film.theater = FALSE;
				h3_film.mode = _h3_film_off;
				h3_film_returned = TRUE;
			}
		}
	}
	h3_theater_update();
	h3_film_theater_test();
}

boolean h3_film_playing(void)
{
	return h3_film.mode == _h3_film_playing && !h3_film.ended;
}

boolean h3_film_machine_is_bot(long machine_index)
{
	return h3_film.mode == _h3_film_playing && machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
		h3_film.bots_here[machine_index];
}

boolean h3_film_appearance(long player_index, struct h3_appearance *appearance)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

	if (h3_film.mode != _h3_film_playing || player_index == NONE || absolute_index < 0 || absolute_index >= H3_FILM_PLAYERS)
		return FALSE;
	*appearance = h3_film.appearances[absolute_index];
	return TRUE;
}

boolean h3_film_machine_is_client(long machine_index)
{
	return h3_film.mode == _h3_film_playing && machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
		h3_film.clients_here[machine_index];
}

void h3_film_bot_enters_seat(long unit_index, long vehicle_index, long seat_index)
{
	if (h3_film.mode != _h3_film_recording || !h3_film.file || h3_film.seat_count >= (long)NUMBEROF(h3_film.seats))
		return;
	h3_film.seats[h3_film.seat_count][0] = unit_index;
	h3_film.seats[h3_film.seat_count][1] = vehicle_index;
	h3_film.seats[h3_film.seat_count][2] = seat_index;
	h3_film.seat_count++;
}

/* ---------- the Theater (h3_theater.c, the front ends' film lists) */

#include "h3_net.h"

unsigned long system_milliseconds(void);
void network_game_set_random_seed(long random_seed);
boolean cache_files_map_installed(char const *map_name);

/* the film's ticks played */
static long h3_film_now(void)
{
	return h3_film.expected_tick - h3_film.setup.start_tick;
}

static char const *const h3_film_folder_names[NUMBER_OF_H3_FILM_FOLDERS] = { "recent", "saved" };

static void h3_film_folder_of(short folder, char *out, long size)
{
	char const *root = platform_save_root();

	snprintf(out, (size_t)size, "%s/%s/films/%s", root ? root : ".", halo3odst_mode_active() ? "halo3odst" : "halo3",
		h3_film_folder_names[folder == H3_FILM_SAVED ? 1 : 0]);
}


char const *h3_film_unplayable_reason(struct h3_film_entry const *entry)
{
	if (!entry || entry->playable)
		return "";
	if (entry->xbox360)
		return "Recorded on an Xbox 360: it can't be played here.";
	if (entry->survival)
		return "A Firefight film: the Theater does not play those yet.";
	if (entry->local_game)
		return "A Forge film: its edits are not in the film, so the Theater can't play it.";
	if (entry->resumed)
		return "Recorded in a resumed game: the saved game it began from is not in the film, so the Theater can't play it.";
	if (entry->other_files)
		return !strcmp(entry->files, "mcc") ? "Recorded with the MCC files: it plays only with them, not with the Xbox 360 files in use." :
			!strcmp(entry->files, "xbox360") ? "Recorded with the Xbox 360 files: it plays only with them, not with the MCC files in use." :
			"Recorded with another set of Halo 3's files: it can't be played with the files in use.";
	return "Recorded by another version of the game: it can't be played here.";
}
/* a film's entry from its file's chunks (chdr, flmh, cfst, clip): FALSE when it is no film */
static boolean h3_film_entry_read(short folder, char const *name, struct h3_film_entry *entry)
{
	char path[H3_FILM_PATH];
	unsigned char header[H3_FILM_BLF_HEADER];
	long at = 0, file_size;
	boolean have_setup = FALSE;
	FILE *file;
	static struct h3_film_setup setup;

	h3_film_folder_of(folder, path, sizeof(path));
	snprintf(path + strlen(path), sizeof(path) - strlen(path), "/%s", name);
	if (!(file = fopen(path, "rb")))
		return FALSE;
	fseek(file, 0, SEEK_END);
	file_size = ftell(file);
	csmemset(entry, 0, sizeof(*entry));
	entry->folder = folder;
	snprintf(entry->file, sizeof(entry->file), "%s", name);
	entry->engine = NONE;
	for (;;)
	{
		long chunk_size;

		if (at + H3_FILM_BLF_HEADER > file_size || fseek(file, at, SEEK_SET) || fread(header, 1, sizeof(header), file) != sizeof(header))
			break;
		chunk_size = (long)h3_film_read_long(header + 4);
		if (chunk_size < H3_FILM_BLF_HEADER || at + chunk_size > file_size)
			break;
		if (!at && memcmp(header, "_blf", 4))
			break;
		if (!memcmp(header, "chdr", 4) && chunk_size >= H3_FILM_CONTENT_SIZE)
		{
			unsigned char content[H3_FILM_CONTENT_SIZE];
			unsigned char const *metadata = content + 0x10;
			long index;

			if (fseek(file, at, SEEK_SET) || fread(content, 1, sizeof(content), file) != sizeof(content))
				break;
			for (index = 0; index < 15; index++)
				entry->name[index] = (wchar_t)(metadata[0x8 + index * 2] | (metadata[0x9 + index * 2] << 8));
			entry->name[15] = 0;
			memcpy(entry->description, metadata + 0x28, sizeof(entry->description) - 1);
			entry->clip = h3_film_read_long(metadata + 0xB8) == 12;
			entry->date = (long long)((unsigned long long)h3_film_read_long(metadata + 0xD0) |
				((unsigned long long)h3_film_read_long(metadata + 0xD4) << 32));
			entry->seconds = (long)h3_film_read_long(metadata + 0xD8);
			entry->engine = (long)h3_film_read_long(metadata + 0xE4);
		}
		/* (a campaign or Firefight film's settings: a mission's film plays from its level's start, Firefight's not yet) */
		else if (!memcmp(header, "cfcg", 4))
		{
			struct h3_film_campaign_setup campaign;

			entry->campaign = TRUE;
			if (chunk_size - H3_FILM_BLF_HEADER == (long)sizeof(campaign) && fread(&campaign, 1, sizeof(campaign), file) == sizeof(campaign))
				entry->survival = campaign.survival != 0;
			else
				entry->survival = TRUE;
		}
		else if (!memcmp(header, "flmh", 4) && chunk_size >= 0xF930)
		{
			unsigned char bytes[8];

			if (!fseek(file, at + 0x30, SEEK_SET) && fread(bytes, 1, 8, file) == 8 && h3_film_read_long(bytes) != 0)
				entry->xbox360 = TRUE;
			if (!fseek(file, at + 0xF92C, SEEK_SET) && fread(bytes, 1, 4, file) == 4)
				entry->ticks = (long)h3_film_read_long(bytes);
		}
		else if (!memcmp(header, "cfst", 4) && chunk_size - H3_FILM_BLF_HEADER == (long)sizeof(setup))
		{
			if (fread(&setup, 1, sizeof(setup), file) == sizeof(setup))
				have_setup = TRUE;
		}
		else if (!memcmp(header, "clip", 4) && chunk_size - H3_FILM_BLF_HEADER == (long)sizeof(struct h3_film_clip))
		{
			struct h3_film_clip clip;

			if (fread(&clip, 1, sizeof(clip), file) == sizeof(clip))
			{
				entry->clip = TRUE;
				entry->clip_ticks = clip.end_tick - clip.start_tick;
			}
		}
		else if (!memcmp(header, "flmd", 4) || !memcmp(header, "_eof", 4))
			break;
		at += chunk_size;
	}
	fclose(file);
	if (at == 0)
		return FALSE;
	if (have_setup)
	{
		long index;

		snprintf(entry->map, sizeof(entry->map), "%s", h3_film_map_base(setup.map_name));
		snprintf(entry->files, sizeof(entry->files), "%s", setup.files);
		for (index = 0; index < (long)NUMBEROF(entry->variant) - 1 &&
			index < (long)NUMBEROF(setup.game.variant.human_readable_game_description) &&
			setup.game.variant.human_readable_game_description[index]; index++)
		{
			entry->variant[index] = (wchar_t)setup.game.variant.human_readable_game_description[index];
		}
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
		{
			if (setup.has_network_game && network_player_is_valid(&setup.game.players[index]))
				entry->players++;
		}
		/* (a film of the other set of files - MCC's, the Xbox 360's - plays another map's tags: not in step here) */
		entry->other_files = !halo3odst_mode_active() && entry->files[0] && halo3_files_set() &&
			strcmp(entry->files, halo3_files_set()) != 0;
		/* (a mission's film - version 6, its cfcg - is played from its level's start as a solo game; a game's -
		version 5 - in the lobby the Theater hosts for it, and only a hosted game's: a game of this machine alone,
		Forge's, has no lobby to host again) */
		entry->local_game = !entry->campaign && !setup.has_network_game;
		/* (a mission's film plays from its level's start: one begun past it was of a saved game taken - RESUME's -, whose
		state the film does not hold) */
		entry->resumed = entry->campaign && setup.start_tick != 0;
		entry->playable = !entry->xbox360 && !entry->other_files && !entry->survival && !entry->resumed &&
			!(entry->campaign && halo3odst_mode_active()) &&
			setup.version == (entry->campaign ? H3_FILM_VERSION_CAMPAIGN : H3_FILM_VERSION) &&
			setup.action_size == (long)sizeof(struct player_action) &&
			setup.network_game_size == (long)sizeof(struct network_game) &&
			setup.network_player_size == (long)sizeof(struct network_player) &&
			setup.title == (halo3odst_mode_active() ? 4 : 3) && (entry->campaign || setup.has_network_game);
	}
	if (entry->clip && entry->clip_ticks > 0)
		entry->seconds = entry->clip_ticks / 30;
	return TRUE;
}

static int h3_film_entry_newer(void const *a, void const *b)
{
	struct h3_film_entry const *x = (struct h3_film_entry const *)a, *y = (struct h3_film_entry const *)b;

	if (x->folder != y->folder)
		return x->folder < y->folder ? -1 : 1;
	if (x->date != y->date)
		return x->date > y->date ? -1 : 1;
	return strcmp(y->file, x->file);
}

long h3_film_list(struct h3_film_entry *entries, long maximum)
{
	long count = 0;
	short folder;

	if (!h3_film_title() || !entries || maximum <= 0)
		return 0;
	for (folder = 0; folder < NUMBER_OF_H3_FILM_FOLDERS; folder++)
	{
		char path[H3_FILM_PATH];
		char name[256];
		void *directory;

		h3_film_folder_of(folder, path, sizeof(path));
		if (!(directory = posix_directory_open(path)))
			continue;
		while (count < maximum && posix_directory_next(directory, name, sizeof(name)))
		{
			size_t length = strlen(name);

			if (length < 6 || strcmp(name + length - 5, ".film"))
				continue;
			if (h3_film_entry_read(folder, name, &entries[count]))
				count++;
		}
		posix_directory_close(directory);
	}
	qsort(entries, (size_t)count, sizeof(entries[0]), h3_film_entry_newer);
	return count;
}

static boolean h3_film_copy_file(char const *from, char const *to)
{
	FILE *in = fopen(from, "rb");
	FILE *out;
	char part[H3_FILM_PATH];
	unsigned char buffer[65536];
	size_t got;
	boolean ok = TRUE;

	if (!in)
		return FALSE;
	snprintf(part, sizeof(part), "%s.part", to);
	if (!(out = fopen(part, "wb")))
	{
		fclose(in);
		return FALSE;
	}
	while ((got = fread(buffer, 1, sizeof(buffer), in)) > 0)
	{
		if (fwrite(buffer, 1, got, out) != got)
		{
			ok = FALSE;
			break;
		}
	}
	fclose(in);
	if (fclose(out) != 0)
		ok = FALSE;
	if (ok && posix_replace_file(part, to) == 0)
		return TRUE;
	remove(part);
	return FALSE;
}

boolean h3_film_save(struct h3_film_entry const *entry)
{
	char from[H3_FILM_PATH], to[H3_FILM_PATH];

	if (!h3_film_title() || !entry || entry->folder != H3_FILM_RECENT || !entry->file[0] || strchr(entry->file, '/'))
		return FALSE;
	h3_film_folder_of(H3_FILM_RECENT, from, sizeof(from));
	snprintf(from + strlen(from), sizeof(from) - strlen(from), "/%s", entry->file);
	h3_film_folder_of(H3_FILM_SAVED, to, sizeof(to));
	h3_film_make_folders(to);
	snprintf(to + strlen(to), sizeof(to) - strlen(to), "/%s", entry->file);
	if (!h3_film_copy_file(from, to))
	{
		platform_log("film: %s can't be saved", entry->file);
		return FALSE;
	}
	platform_log("film: %s saved (films/saved)", entry->file);
	return TRUE;
}

/* the Theater's START FILM: the film's game hosted on this machine alone, its lobby the film's, and played (a
mission's film: its level started as a solo game) */
boolean h3_film_theater_play(struct h3_film_entry const *entry)
{
	char path[H3_FILM_PATH];
	struct h3_net_game game;

	h3_film_read_settings();
	if (entry && !entry->playable)
		platform_log("film: the Theater does not play %s: %s", entry->file, h3_film_unplayable_reason(entry));
	if (!h3_film_title() || !entry || !entry->playable || h3_film.mode == _h3_film_recording)
		return FALSE;
	h3_film_folder_of(entry->folder, path, sizeof(path));
	snprintf(path + strlen(path), sizeof(path) - strlen(path), "/%s", entry->file);
	if (!h3_film_load_file(path))
		return FALSE;
	h3_film.mode = _h3_film_playing;
	h3_film.theater = TRUE;
	h3_film.lobby_done = FALSE;
	csmemset(h3_film.bots_here, 0, sizeof(h3_film.bots_here));
	csmemset(h3_film.clients_here, 0, sizeof(h3_film.clients_here));
	h3_film.started = FALSE;
	h3_film.ended = FALSE;
	h3_film.at_end = FALSE;
	h3_film.leaving = FALSE;
	h3_film.start_asked = FALSE;
	h3_film.ticks_played = 0;
	h3_film.checks = 0;
	h3_film.checks_failed = 0;
	h3_film.restarts = 0;
	h3_film.restart_pending = FALSE;
	h3_film.speed = 1.0f;
	h3_film.cut = h3_film.stream_begin;
	if (h3_net_mode() != H3_NET_NONE)
		h3_net_leave("the Theater's film");
	/* (a mission's film: its level started as the film's game was - solo, or split-screen co-op with the film's local
	players -, at the film's difficulty - the film's own records play the main loop's saves, reverts and switches
	between its ticks, h3_film_campaign.inc -, from its start: a clip of one is not made, nor is it sought through) */
	if (h3_film_is_campaign())
	{
		void h3_coop_solo_start(void);

		char level[H3_FILM_PATH];
		char const *base = h3_film_map_base(h3_film.setup.map_name);

		snprintf(h3_film.film_file, sizeof(h3_film.film_file), "%s", entry->file);
		h3_film.seek_target = NONE;
		h3_film.clip_start_pending = FALSE;
		snprintf(level, sizeof(level), "levels\\solo\\%s\\%s", base, base);
		main_set_difficulty((short)h3_film.campaign.difficulty);
		h3_coop_solo_start();
		/* (a co-op film: each of its players again, the first controllers - played back, their actions are the film's.
		Started solo, the second player was not in the game and the film went out of sync at its first tick) */
		if (h3_film.campaign.players > 1 && h3_film.campaign.players <= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		{
			short local;

			player_spawn_count = (short)h3_film.campaign.players;
			for (local = 1; local < player_spawn_count; local++)
				player_ui_set_single_player_local_player_controller(local, local);
		}
		h3_film.level_pending = TRUE;
		main_set_map_name(level);
		/* (from the level's own start, as the film began: a saved game of the level - SAVE AND QUIT's - is not taken, its
		clock, objects and players another game's) */
		main_disallow_persistent_storage();
		h3_film.hosted_at = system_milliseconds();
		platform_log("film: the Theater plays %s (%s, a mission's film, %ld ticks)", entry->file, level, h3_film.length);
		return TRUE;
	}
	/* (a clip: its ticks before its start run unseen - h3_film_theater_frame) */
	h3_film.seek_target = NONE;
	h3_film.clip_start_pending = h3_film.is_clip && h3_film.clip.start_tick > 0;
	snprintf(h3_film.film_file, sizeof(h3_film.film_file), "%s", entry->file);
	csmemset(&game, 0, sizeof(game));
	snprintf(game.map, sizeof(game.map), "%s", h3_film.setup.map_name);
	if (!cache_files_map_installed(game.map))
	{
		char const *base = h3_film_map_base(h3_film.setup.map_name);

		snprintf(game.map, sizeof(game.map), "levels\\multi\\%s\\%s", base, base);
	}
	snprintf(game.variant, sizeof(game.variant), "slayer");
	if (!h3_net_host(H3_NET_LOCAL, &game))
	{
		platform_log("film: the Theater can't host %s's game", entry->file);
		h3_film.mode = _h3_film_off;
		h3_film.theater = FALSE;
		return FALSE;
	}
	h3_film.hosted_at = system_milliseconds();
	platform_log("film: the Theater plays %s (%s, %ld ticks%s)", entry->file, game.map, h3_film.length,
		h3_film.is_clip ? ", a clip" : "");
	return TRUE;
}

boolean h3_film_theater_active(void)
{
	return h3_film.theater && h3_film.mode == _h3_film_playing && !h3_film.ended;
}

boolean h3_film_theater_watching(void)
{
	/* (from the film's first tick on, through its game started over by a seek back) */
	return h3_film_theater_active() && (h3_film.started || h3_film.restarts > 0) && !h3_film.leaving && !main_menu_is_active() &&
		game_in_progress();
}

/* (game_time.c, before each tick) whether the Theater's film holds its game where it is: on its last tick, or at
the tick a seek goes to */
boolean h3_film_holds(void)
{
	if (!h3_film_theater_active() || !h3_film.started)
		return FALSE;
	return h3_film.at_end || (h3_film.seek_target != NONE && h3_film_now() >= h3_film.seek_target);
}

long h3_film_theater_tick(void)
{
	return h3_film_theater_active() ? h3_film_now() : 0;
}

long h3_film_theater_length(void)
{
	return h3_film_theater_active() ? h3_film.length : 0;
}

/* the first tick that may be shown: a clip's start */
long h3_film_theater_first_tick(void)
{
	return h3_film_theater_active() && h3_film.is_clip ? h3_film.clip.start_tick : 0;
}

boolean h3_film_theater_at_end(void)
{
	return h3_film_theater_active() && h3_film.at_end;
}

boolean h3_film_theater_seeking(void)
{
	return h3_film_theater_active() && (h3_film.seek_target != NONE || h3_film.restart_pending || h3_film.clip_start_pending);
}

boolean h3_film_theater_in_sync(long *checks, long *failed)
{
	if (checks)
		*checks = h3_film.checks;
	if (failed)
		*failed = h3_film.checks_failed;
	return h3_film.checks_failed == 0;
}

void h3_film_theater_set_speed(real speed)
{
	h3_film.speed = speed > 0.0f ? (speed < 3.0f ? speed : 3.0f) : 0.0f;
}

real h3_film_theater_speed(void)
{
	return h3_film.speed;
}

boolean h3_film_theater_seek(long tick)
{
	long first = h3_film_theater_first_tick();

	if (!h3_film_theater_active() || !h3_film.started)
		return FALSE;
	/* (a mission's film is watched from its start alone: its level loaded again in place - RESTART FILM - was another
	game from its first save on, the main loop's save wait not begun again with it; it is started again from the
	Theater's lobby) */
	if (h3_film_is_campaign())
		return FALSE;
	tick = PIN(tick, first, MAX(first, h3_film.length));
	if (tick == h3_film_now() && h3_film.seek_target == NONE)
		return FALSE;
	if (tick < h3_film_now())
		h3_film.restart_pending = TRUE;
	else if (h3_film.at_end)
		return FALSE;
	h3_film.seek_target = tick;
	platform_log("film: seek from tick %ld to %ld%s", h3_film_now(), tick, h3_film.restart_pending ? " (the game started over)" : "");
	return TRUE;
}

void h3_film_theater_leave(void)
{
	if (!h3_film_theater_active() || h3_film.leaving)
		return;
	h3_film.leaving = TRUE;
	h3_film.seek_target = NONE;
	h3_film.restart_pending = FALSE;
	h3_film.clip_start_pending = FALSE;
	h3_film.at_end = FALSE;
	platform_log("film: the Theater leaves %s (%ld of %ld checks matched, %ld restarts)", h3_film.film_file,
		h3_film.checks - h3_film.checks_failed, h3_film.checks, h3_film.restarts);
	if (h3_film_is_campaign())
	{
		void main_goto_main_menu(void);

		main_goto_main_menu();
		return;
	}
	network_game_client_local_player_quit(0);
}

/* the film's game started over where it is - its objects, players and clock from the film's seed, the map not
loaded again (as a map's reset: main.c's main_reset_map_private, with the network game's players in their slots as
network_game_load makes them) - and its stream from its first record */
static void h3_film_restart_game(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	short machine = global_network_game_client_get() ? network_game_client_get_local_machine_index() : NONE;
	long slot;

	if (!game || !game_in_progress())
		return;
	h3_film.cursor = h3_film.stream_begin;
	h3_film.cut = h3_film.stream_begin;
	csmemset(h3_film.last, 0, sizeof(h3_film.last));
	csmemset(h3_film.identifiers, 0, sizeof(h3_film.identifiers));
	memcpy(h3_film.appearances, h3_film.setup.appearances, sizeof(h3_film.appearances));
	h3_film.expected_tick = h3_film.setup.start_tick;
	h3_film.started = FALSE;
	h3_film.at_end = FALSE;
	game_dispose_from_old_map();
	/* (what the Halo 3 systems keep of a game outside its state - the vehicles', the pickups', the physics' tables -
	is kept by the map's generation: a new one, as a structure BSP put in gives, and each starts over with the game) */
	{
		extern unsigned long halo_map_generation;

		halo_map_generation++;
	}
	game_initialize_for_new_map();
	network_game_set_random_seed((long)h3_film.setup.network_seed);
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		if (!network_player_is_valid(&game->players[slot]))
			continue;
		game->players[slot].player_list_index = (char)slot;
		if (!network_game_spawn_player(&game->players[slot]))
		{
			platform_log("film: player %ld not made again", slot);
			continue;
		}
		/* (this machine's players its local players again, as the network game's load makes them: the views, the
		HUD and the Theater's camera are a local player's - without them nothing was drawn after the restart) */
		if (machine != NONE && game->players[slot].machine_index == machine)
			local_player_set_player_index(game->players[slot].controller_index, unstrip_player_index(game->players[slot].player_list_index));
	}
	game_time_start();
	game_initial_pulse();
	h3_film.restarts++;
	platform_log("film: the game started over (%ld)", h3_film.restarts);
}

/* the Theater's film, each pass of the main loop: its lobby's start, a seek's ticks, the speed asked */
static void h3_film_theater_frame(void)
{
	unsigned long now = system_milliseconds();

	if (h3_film.leaving)
	{
		/* (the game left: the lobby the film's game was hosted in let go too) */
		if (!game_in_progress() || main_menu_is_active())
		{
			h3_film.leaving = FALSE;
			h3_film.ended = TRUE;
			h3_film.mode = _h3_film_off;
			h3_film.theater = FALSE;
			h3_film_returned = TRUE;
			if (h3_net_mode() != H3_NET_NONE)
				h3_net_leave("the Theater's film left");
		}
		return;
	}
	/* (the lobby the film's: its game started) */
	if (h3_film.lobby_done && !h3_film.start_asked && now - h3_film.hosted_at >= 1500)
	{
		h3_film.start_asked = h3_net_start();
		if (h3_film.start_asked)
			platform_log("film: the Theater's game asked to start");
	}
	if (!h3_film.started || main_menu_is_active() || !game_in_progress())
		return;
	/* (a clip's ticks before its start: simulated unseen from its game's first tick, as a seek ahead's are) */
	if (h3_film.clip_start_pending)
	{
		h3_film.clip_start_pending = FALSE;
		h3_film.seek_target = h3_film.clip.start_tick;
	}
	if (h3_film.restart_pending)
	{
		h3_film.restart_pending = FALSE;
		h3_film_restart_game();
	}
	if (h3_film.seek_target != NONE)
	{
		unsigned long begin = system_milliseconds();
		long ran = 0;

		/* (the ticks to it run here, as fast as they go, a few hundredths of a second a frame so the Theater stays
		drawn; the game holds at the tick) */
		while (h3_film.started && h3_film_now() < h3_film.seek_target && !h3_film.at_end && game_in_progress() &&
			system_milliseconds() - begin < 40)
		{
			long before = h3_film_now();

			game_time_set_speed(1.0f);
			game_time_update(1.0f);
			ran += h3_film_now() - before;
			if (h3_film_now() == before)
				break;
		}
		if (h3_film_now() >= h3_film.seek_target || h3_film.at_end)
		{
			platform_log("film: at tick %ld (%ld of %ld checks matched)", h3_film_now(), h3_film.checks - h3_film.checks_failed,
				h3_film.checks);
			h3_film.seek_target = NONE;
		}
		else
		{
			game_time_set_speed(1.0f);
			return;
		}
	}
	if (!h3_film.at_end)
		game_time_set_speed(h3_film.speed);
}

boolean h3_film_theater_returning(void)
{
	return h3_film_returned;
}

boolean h3_film_theater_returned(void)
{
	boolean returned = h3_film_returned;

	h3_film_returned = FALSE;
	return returned;
}

/* a clip of the film played: its setup and its ticks up to the end, with a clip chunk; in films/saved */
boolean h3_film_theater_save_clip(long start_tick, long end_tick, wchar_t const *name)
{
	char folder[H3_FILM_PATH], path[H3_FILM_PATH], part[H3_FILM_PATH], stamp[32];
	long flmh = NONE, cfst = NONE, flmd = NONE, at, stream_size, size, index;
	unsigned char header[H3_FILM_BLF_HEADER];
	struct h3_film_clip clip;
	time_t now = time(NULL);
	struct tm *local = localtime(&now);
	FILE *file;
	boolean ok;

	if (!h3_film_theater_active() || !h3_film.started || end_tick <= start_tick || end_tick != h3_film_now() ||
		h3_film.seek_target != NONE || h3_film_is_campaign())
	{
		return FALSE;
	}
	/* (the original file's chunks: chdr athr flmh cfst [clip] flmd) */
	for (at = 0; at + H3_FILM_BLF_HEADER <= h3_film.size;)
	{
		unsigned char const *chunk = h3_film.data + at;
		long chunk_size = (long)h3_film_read_long(chunk + 4);

		if (chunk_size < H3_FILM_BLF_HEADER || at + chunk_size > h3_film.size)
			break;
		if (!memcmp(chunk, "flmh", 4))
			flmh = at;
		if (!memcmp(chunk, "cfst", 4))
			cfst = at;
		if (!memcmp(chunk, "flmd", 4))
		{
			flmd = at;
			break;
		}
		at += chunk_size;
	}
	if (flmh == NONE || cfst == NONE || flmd == NONE || h3_film.cut <= flmd + H3_FILM_BLF_HEADER)
		return FALSE;
	csmemset(&clip, 0, sizeof(clip));
	clip.version = 1;
	clip.start_tick = h3_film.is_clip ? MAX(start_tick, h3_film.clip.start_tick) : start_tick;
	clip.end_tick = end_tick;
	snprintf(clip.film, sizeof(clip.film), "%s", h3_film.is_clip ? h3_film.clip.film : h3_film.film_file);
	h3_film_folder_of(H3_FILM_SAVED, folder, sizeof(folder));
	h3_film_make_folders(folder);
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local ? local : gmtime(&now));
	snprintf(path, sizeof(path), "%s/%s_%s_clip.film", folder, stamp, h3_film_map_base(h3_film.setup.map_name));
	snprintf(part, sizeof(part), "%s.part", path);
	if (!(file = fopen(part, "wb")))
		return FALSE;
	/* _blf chdr athr flmh as the film's, the chdr a clip's */
	{
		static unsigned char head[H3_FILM_START_SIZE + H3_FILM_CONTENT_SIZE + H3_FILM_AUTHOR_SIZE];
		unsigned char *metadata = head + H3_FILM_START_SIZE + 0x10;
		char description[128];

		memcpy(head, h3_film.data, sizeof(head));
		for (index = 0; index < 16; index++)
			h3_film_store_short(metadata + 0x8 + index * 2, (unsigned long)(index < 15 && name && name[index] ? name[index] : 0));
		if (!name || !name[0])
		{
			char text[16];

			snprintf(text, sizeof(text), "%s clip", h3_film_map_base(h3_film.setup.map_name));
			for (index = 0; index < 15 && text[index]; index++)
				h3_film_store_short(metadata + 0x8 + index * 2, (unsigned char)text[index]);
		}
		csmemset(metadata + 0x28, 0, 0x80);
		snprintf(description, sizeof(description), "Clip of %.100s", (char const *)(h3_film.data + H3_FILM_START_SIZE + 0x10 + 0x28));
		memcpy(metadata + 0x28, description, MIN(strlen(description), (size_t)0x7F));
		h3_film_store_long(metadata + 0xB8, 12);
		h3_film_store_quad(metadata + 0xD0, (unsigned long long)now);
		h3_film_store_long(metadata + 0xD8, (unsigned long)((end_tick - clip.start_tick) / 30));
		ok = fwrite(head, 1, sizeof(head), file) == sizeof(head);
		/* (from flmh: its own chunk, the length the clip's ticks) */
		if (ok)
		{
			unsigned char *film_header = (unsigned char *)malloc(H3_FILM_HEADER_SIZE);

			ok = film_header != NULL;
			if (ok)
			{
				memcpy(film_header, h3_film.data + flmh, H3_FILM_HEADER_SIZE);
				h3_film_store_long(film_header + 0xF92C, (unsigned long)end_tick);
				ok = fwrite(film_header, 1, H3_FILM_HEADER_SIZE, file) == H3_FILM_HEADER_SIZE;
				free(film_header);
			}
		}
	}
	/* cfst as the film's, then the clip chunk */
	if (ok)
		ok = fwrite(h3_film.data + cfst, 1, H3_FILM_BLF_HEADER + sizeof(struct h3_film_setup), file) ==
			H3_FILM_BLF_HEADER + sizeof(struct h3_film_setup);
	h3_film_chunk_header(header, "clip", H3_FILM_BLF_HEADER + (long)sizeof(clip), 1, 1);
	if (ok)
		ok = fwrite(header, 1, sizeof(header), file) == sizeof(header) && fwrite(&clip, 1, sizeof(clip), file) == sizeof(clip);
	/* flmd: the stream up to the tick played, then the end */
	stream_size = h3_film.cut - (flmd + H3_FILM_BLF_HEADER);
	h3_film_chunk_header(header, "flmd", H3_FILM_BLF_HEADER + stream_size + 2, 1, 1);
	if (ok)
		ok = fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
			fwrite(h3_film.data + flmd + H3_FILM_BLF_HEADER, 1, (size_t)stream_size, file) == (size_t)stream_size;
	if (ok)
	{
		unsigned char end[2] = { _h3_film_record_end, 0 };
		unsigned char footer[H3_FILM_END_SIZE];

		ok = fwrite(end, 1, 2, file) == 2;
		size = ftell(file);
		csmemset(footer, 0, sizeof(footer));
		h3_film_chunk_header(footer, "_eof", H3_FILM_END_SIZE, 1, 1);
		h3_film_store_long(footer + 0xC, (unsigned long)(size + H3_FILM_END_SIZE));
		ok = ok && fwrite(footer, 1, sizeof(footer), file) == sizeof(footer);
		size += H3_FILM_END_SIZE;
		while (ok && (size & 4095))
		{
			ok = fputc(0, file) != EOF;
			size++;
		}
		/* (the chdr's size: the file's) */
		if (ok)
		{
			unsigned char bytes[8];

			h3_film_store_quad(bytes, (unsigned long long)size);
			ok = !fseek(file, H3_FILM_START_SIZE + 0x10 + 0xC8, SEEK_SET) && fwrite(bytes, 1, 8, file) == 8;
		}
	}
	if (fclose(file) != 0)
		ok = FALSE;
	if (!ok || posix_replace_file(part, path) != 0)
	{
		remove(part);
		platform_log("film: the clip can't be written (%s)", path);
		return FALSE;
	}
	platform_log("film: clip saved: %s, ticks %ld to %ld of %s", path, clip.start_tick, clip.end_tick, clip.film);
	return TRUE;
}

int h3_film_host_watches(long player_index)
{
	struct player_datum *player;

	if (h3_film.mode != _h3_film_playing || !h3_film_title())
		return -1;
	player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	return h3_film.setup.host_watched && player && player->local_player_index != NONE ? 1 : 0;
}

/* (tests) HALO_TEST_H3_THEATER_FILM=<file name, or "newest">: once a front end is up (8 s after the first frame), that
film played in the Theater as its START FILM plays it; once it is left (the control pad's exit) and the front end is
back, the game quits - 0 when every check matched, 3 when one did not or none was made */
static void h3_film_theater_test(void)
{
	static unsigned long first_frame, left_at;
	static boolean asked, played;
	char const *wanted = getenv("HALO_TEST_H3_THEATER_FILM");
	boolean h3_menu_scene(void);
	unsigned long now = system_milliseconds();

	if (!wanted || !wanted[0] || !h3_film_title())
		return;
	if (!first_frame)
		first_frame = now;
	if (!asked && now - first_frame >= 8000 && (h3_menu_scene() || main_menu_is_active()) && h3_film.mode == _h3_film_off)
	{
		static struct h3_film_entry entries[64];
		long count = h3_film_list(entries, 64), index, chosen = NONE;

		asked = TRUE;
		for (index = 0; index < count; index++)
		{
			platform_log("film: test: listed %s/%s (%s, %ld s, %d players%s%s)", h3_film_folder_names[entries[index].folder],
				entries[index].file, entries[index].map, entries[index].seconds, (int)entries[index].players,
				entries[index].clip ? ", a clip" : "", entries[index].playable ? "" : entries[index].other_files ? ", other files" : ", not playable here");
			if (chosen == NONE && (!strcmp(wanted, "newest") ? entries[index].playable : !strcmp(entries[index].file, wanted)))
				chosen = index;
		}
		if (chosen == NONE || !h3_film_theater_play(&entries[chosen]))
		{
			platform_log("film: test: %s can't be played in the Theater", wanted);
			exit(2);
		}
		played = TRUE;
	}
	if (played && h3_film.mode == _h3_film_off && (h3_menu_scene() || main_menu_is_active()))
	{
		if (!left_at)
			left_at = now;
		else if (now - left_at >= 3000)
		{
			platform_log("film: test: the Theater's film left: %ld of %ld checks matched, %ld restarts", h3_film.checks -
				h3_film.checks_failed, h3_film.checks, h3_film.restarts);
			exit(h3_film.checks_failed || !h3_film.checks ? 3 : 0);
		}
	}
}

/* ---------- a campaign level's film */

#include "../halo3/h3_film_campaign.inc"
