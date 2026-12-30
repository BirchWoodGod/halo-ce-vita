/*
FILMS.C

Films of your last games (films.h): the recorder.

A film begins as the game's objects are made from its network game
(network_game_create_game_objects), the start the original's film playback
took (its _game_connection_film_playback branch takes the seed from the
film's network game): the film's GAME chunk is that network game, with the
seed the game was loaded with. Each tick's actions are kept until the tick
has run, then written with the state's hash when one is due; ticks gather
in a block in memory and a full block goes to the file, so a film whose
game never ended (the game closed, a crash) keeps all but its last block.
At the game's end the END chunk goes on, the file (<name>.film.part while
it is written) takes its name, and the oldest recorded films past
films.keep are deleted. A .part left by a game that never ended is given
its name when the next film begins.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../include/halo_port_features.h"

#include "cseries.h"
#include "films.h"

#ifndef HALO_CONSOLE_NO_NETWORK_TEST

#include "film_rules.h"
#include "game/game.h"
#include "game/game_modes.h"
#include "game/players.h"
#include "interface/ui_widget.h"
#include "main/main.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "host_rules.h"
#include "../src/build_identity.h"
#include "../src/port_folders.h"
#include "../src/posix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* the films are the player's files, by host path (platform_folder): not the
game's Xbox paths (port/linux/include/stdio.h) */
#ifdef fopen
#undef fopen
#endif
#ifdef remove
#undef remove
#endif
#ifdef rename
#undef rename
#endif

/* the platform layer's (port/linux/src) */
int config_boolean(char const *name);
long config_integer(char const *name);
void platform_log(char const *format, ...);
const char *platform_folder(enum port_folder folder);
/* determinism_check.c's hash of the game's state */
unsigned long long determinism_state_hash(void);

enum
{
	/* a block of ticks in memory before it is written */
	FILM_BLOCK_SIZE = 64 * 1024,
	/* a state hash every second */
	FILM_HASH_TICKS = 30,
	/* the longest film: two hours */
	FILM_MOST_TICKS = 2 * 60 * 60 * 30,
	FILM_PATH_SIZE = 1024,
	/* the most recorded films looked at when pruning */
	FILM_PRUNE_MOST = 512,
};

static struct
{
	/* films.record: 0 not read, 1 on, -1 off */
	int enabled;
	FILE *file;
	char path[FILM_PATH_SIZE];
	char part[FILM_PATH_SIZE];
	struct film_actions actions;
	/* the tick whose actions wait for it to run */
	boolean have_pending;
	long pending_tick;
	boolean pending_dequeued;
	int pending_count;
	unsigned char pending_players[FILM_MAXIMUM_PLAYERS];
	unsigned char pending_actions[FILM_MAXIMUM_PLAYERS * FILM_ACTION_SIZE];
	/* the block being filled: its first tick and how many */
	unsigned char block[FILM_BLOCK_SIZE];
	unsigned long block_size;
	long block_first_tick;
	long block_ticks;
	long next_tick;
	long ticks;
	unsigned long long last_hash;
	boolean failed;
} film_globals;

/* the title this game is: Halo 1's, Halo 2 mode's (its Xbox or MCC files),
or 0 for one films don't record (Halo 3 mode: its own saved films) */
static long film_title(
	long *file_set)
{
	*file_set = 0;
#ifdef HALO_HALO2
	if (HALO2_MODE())
	{
		boolean halo3_mode_active(void);
		const char *halo2_files_set(void);
		const char *set = halo2_files_set();

		if (halo3_mode_active())
			return 0;
		*file_set = set && !strcmp(set, "mcc") ? FILM_FILE_SET_MCC : set && !strcmp(set, "xbox") ?
			FILM_FILE_SET_XBOX : 0;
		return FILM_TITLE_HALO2;
	}
#endif
	return FILM_TITLE_HALO1;
}

static boolean film_enabled(
	void)
{
	if (!film_globals.enabled)
		film_globals.enabled = config_boolean("films.record") ? 1 : -1;
	return film_globals.enabled > 0;
}

static void film_write(
	void const *bytes,
	unsigned long size)
{
	if (film_globals.file && !film_globals.failed && size &&
		fwrite(bytes, 1, (size_t)size, film_globals.file) != (size_t)size)
	{
		platform_log("films: can't write %s: the film stops here", film_globals.part);
		film_globals.failed = TRUE;
	}
}

static void film_write_chunk(
	unsigned long tag,
	void const *bytes,
	unsigned long size)
{
	unsigned char header[FILM_CHUNK_HEADER_SIZE];

	film_chunk_header(header, tag, size);
	film_write(header, sizeof(header));
	film_write(bytes, size);
}

/* the block in memory to the file */
static void film_flush_block(
	void)
{
	unsigned char header[FILM_CHUNK_HEADER_SIZE + 8];

	if (!film_globals.block_ticks)
		return;
	film_chunk_header(header, FILM_TAG_TICKS, 8 + film_globals.block_size);
	film_put32(header + FILM_CHUNK_HEADER_SIZE, (unsigned long)film_globals.block_first_tick);
	film_put32(header + FILM_CHUNK_HEADER_SIZE + 4, (unsigned long)film_globals.block_ticks);
	film_write(header, sizeof(header));
	film_write(film_globals.block, film_globals.block_size);
	if (film_globals.file)
		fflush(film_globals.file);
	film_globals.block_size = 0;
	film_globals.block_ticks = 0;
}

/* the waiting tick into the block, with the state's hash after it when
has_hash */
static void film_write_pending(
	boolean has_hash,
	unsigned long long hash)
{
	int size;

	if (!film_globals.have_pending)
		return;
	film_globals.have_pending = FALSE;
	/* (a block is ticks in a row: one missed starts the next) */
	if (film_globals.block_ticks && film_globals.pending_tick != film_globals.next_tick)
		film_flush_block();
	if (film_globals.block_size + FILM_TICK_MOST > FILM_BLOCK_SIZE)
		film_flush_block();
	if (!film_globals.block_ticks)
		film_globals.block_first_tick = film_globals.pending_tick;
	size = film_tick_encode(&film_globals.actions, film_globals.pending_dequeued, film_globals.pending_count,
		film_globals.pending_players, film_globals.pending_actions, has_hash, hash,
		film_globals.block + film_globals.block_size);
	if (size < 0)
		return;
	film_globals.block_size += (unsigned long)size;
	film_globals.block_ticks++;
	film_globals.next_tick = film_globals.pending_tick + 1;
	film_globals.ticks++;
}

/* the films folder's file name, as a path; FALSE when it doesn't fit */
static boolean film_folder_path(
	char const *name,
	char *path,
	int size)
{
	char const *folder = platform_folder(_port_folder_films);
	int length = snprintf(path, (size_t)size, "%s/%s", folder ? folder : "films", name);

	return length > 0 && length < size;
}

static int film_compare_names(
	void const *a,
	void const *b)
{
	return strcmp((char const *)a, (char const *)b);
}

/* the folder's .part films given their names (a game that never ended),
and the oldest recorded films past films.keep deleted */
static void film_tidy_folder(
	boolean prune)
{
	static char names[FILM_PRUNE_MOST][FILM_NAME_SIZE];
	char const *folder = platform_folder(_port_folder_films);
	char name[FILM_PATH_SIZE];
	void *directory = folder ? posix_directory_open(folder) : NULL;
	int count = 0, pruned, index;

	if (!directory)
		return;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		size_t length = strlen(name);

		/* (not the one being written) */
		if (length > 5 && !strcmp(name + length - 5, ".part") && length - 5 < FILM_NAME_SIZE &&
			(!film_globals.file || !strstr(film_globals.part, name)))
		{
			char from[FILM_PATH_SIZE], to[FILM_PATH_SIZE];

			name[length - 5] = 0;
			if (film_name_recorded(name) && film_folder_path(name, to, sizeof(to)) &&
				snprintf(from, sizeof(from), "%s.part", to) < (int)sizeof(from))
			{
				rename(from, to);
			}
			length -= 5;
		}
		if (film_name_recorded(name) && length < FILM_NAME_SIZE && count < FILM_PRUNE_MOST)
			memcpy(names[count++], name, length + 1);
	}
	posix_directory_close(directory);
	if (!prune)
		return;
	qsort(names, (size_t)count, sizeof(names[0]), film_compare_names);
	pruned = film_prune_count(count, (int)config_integer("films.keep"));
	for (index = 0; index < pruned; index++)
	{
		char path[FILM_PATH_SIZE];

		if (film_folder_path(names[index], path, sizeof(path)))
			remove(path);
	}
}

void film_record_game_start(
	struct network_game const *game)
{
	unsigned char bytes[FILM_PREAMBLE_SIZE];
	unsigned char info[32];
	struct network_game start;
	char name[FILM_NAME_SIZE];
	time_t now;
	struct tm *local;
	long title, file_set;

	if (!film_enabled())
		return;
	/* (one left from a game that never ended here) */
	if (film_globals.file)
		film_record_game_end();
	/* (a game this machine runs alone - split screen, or hosted with no
	other machine in it -, a multiplayer one, Halo 1's or Halo 2 mode's) */
	title = film_title(&file_set);
	if (!game || game_connection() != _game_connection_network_server ||
		!(network_game_port_hosting_local() || game->machine_count <= 1) || !game->variant.game_engine_index ||
		!title)
	{
		return;
	}
	now = time(NULL);
	local = localtime(&now);
	film_name(name, local ? local->tm_year + 1900 : 0, local ? local->tm_mon + 1 : 0, local ? local->tm_mday : 0,
		local ? local->tm_hour : 0, local ? local->tm_min : 0, local ? local->tm_sec : 0, game->map.name);
	film_tidy_folder(FALSE);
	if (!film_folder_path(name, film_globals.path, sizeof(film_globals.path)) ||
		snprintf(film_globals.part, sizeof(film_globals.part), "%s.part", film_globals.path) >=
			(int)sizeof(film_globals.part))
	{
		return;
	}
	film_globals.file = fopen(film_globals.part, "wb");
	if (!film_globals.file)
	{
		platform_log("films: can't write %s", film_globals.part);
		return;
	}
	film_globals.failed = FALSE;
	film_globals.have_pending = FALSE;
	film_globals.block_size = 0;
	film_globals.block_ticks = 0;
	film_globals.ticks = 0;
	film_globals.last_hash = 0;
	film_actions_reset(&film_globals.actions);
	film_preamble(bytes);
	film_write(bytes, sizeof(bytes));
	{
		char const *identity = build_identity();
		unsigned long length = (unsigned long)strlen(identity) + 1;
		unsigned char build[256 + 12];

		if (length > 256)
			length = 256;
		memcpy(build, identity, length);
		build[length - 1] = 0;
		film_put32(build + length, (unsigned long)sizeof(struct player_action));
		film_put32(build + length + 4, (unsigned long)offsetof(struct network_game, local_data));
		film_put32(build + length + 8, HALO_PORT_MAXIMUM_NETWORK_PLAYERS);
		film_write_chunk(FILM_TAG_BUILD, build, length + 12);
	}
	/* (the seed the game was loaded with: the network game's, as
	network_game_create_game_objects gives it a host's game) */
	csmemcpy(&start, game, offsetof(struct network_game, local_data));
	start.random_seed = (unsigned long)network_game_get_random_seed();
	film_put32(info, (unsigned long)title);
	film_put32(info + 4, FILM_KIND_LOCAL);
	film_put64(info + 8, (unsigned long long)now);
	film_put32(info + 16, start.random_seed);
	film_put32(info + 20, host_rules_host_air_turn_aim() ? FLAG(_film_rule_air_turn_aim_bit) : 0);
	film_put32(info + 24, (unsigned long)game_time_get());
	film_put32(info + 28, (unsigned long)file_set);
	film_write_chunk(FILM_TAG_INFO, info, sizeof(info));
	film_write_chunk(FILM_TAG_GAME, &start, (unsigned long)offsetof(struct network_game, local_data));
	film_write_chunk(FILM_TAG_MODE, game_mode_options_get(), GAME_MODE_OPTIONS_SIZE);
	platform_log("films: recording %s (%d machine%s)", name, (int)game->machine_count,
		game->machine_count == 1 ? "" : "s");
}

static void film_end(long reason);

void film_record_actions(
	int dequeued,
	struct player_action const *actions)
{
	struct data_iterator iterator;
	struct network_game const *game;
	long tick;

	if (film_globals.enabled <= 0 || !film_globals.file || main_menu_is_active())
		return;
	/* (another machine joined the game: the film ends where it was a game
	this machine ran alone) */
	game = network_game_get_game();
	if (game && game->machine_count > 1 && !network_game_port_hosting_local())
	{
		platform_log("films: another machine joined: the film ends here");
		film_end(FILM_END_JOINED);
		return;
	}
	tick = game_time_get();
	/* (a tick whose end never came: written without a hash) */
	if (film_globals.have_pending && film_globals.pending_tick != tick)
		film_write_pending(FALSE, 0);
	if (film_globals.ticks >= FILM_MOST_TICKS)
		return;
	film_globals.have_pending = TRUE;
	film_globals.pending_tick = tick;
	film_globals.pending_dequeued = dequeued ? TRUE : FALSE;
	film_globals.pending_count = 0;
	/* (each player's action, as determinism_check records them) */
	if (dequeued)
	{
		data_iterator_new(&iterator, player_data);
		while (data_iterator_next(&iterator))
		{
			long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

			if (absolute_index < 0 || absolute_index >= FILM_MAXIMUM_PLAYERS ||
				absolute_index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
			{
				continue;
			}
			film_globals.pending_players[film_globals.pending_count] = (unsigned char)absolute_index;
			csmemcpy(film_globals.pending_actions + film_globals.pending_count * FILM_ACTION_SIZE,
				&actions[absolute_index], FILM_ACTION_SIZE);
			film_globals.pending_count++;
		}
	}
}

void film_record_tick_end(
	void)
{
	boolean has_hash;

	if (film_globals.enabled <= 0 || !film_globals.file || !film_globals.have_pending)
		return;
	has_hash = film_globals.ticks % FILM_HASH_TICKS == 0;
	if (has_hash)
		film_globals.last_hash = determinism_state_hash();
	film_write_pending(has_hash, film_globals.last_hash);
}

void film_record_game_end(
	void)
{
	film_end(FILM_END_GAME_OVER);
}

static void film_end(
	long reason)
{
	unsigned char end[16];
	long ticks;

	if (!film_globals.file)
		return;
	film_write_pending(FALSE, 0);
	film_flush_block();
	ticks = film_globals.ticks;
	film_put32(end, (unsigned long)ticks);
	film_put32(end + 4, (unsigned long)(ticks >= FILM_MOST_TICKS ? FILM_END_TOO_LONG : reason));
	film_put64(end + 8, determinism_state_hash());
	film_write_chunk(FILM_TAG_END, end, sizeof(end));
	fclose(film_globals.file);
	film_globals.file = NULL;
	if (film_globals.failed || rename(film_globals.part, film_globals.path))
		platform_log("films: %s kept as it was written", film_globals.part);
	else
		platform_log("films: kept %s, %ld ticks", film_globals.path, ticks);
	film_tidy_folder(TRUE);
}

/* ---------- playback */

enum
{
	/* the largest film read */
	FILM_READ_MOST = 64 * 1024 * 1024,
};

static struct
{
	unsigned char *bytes;
	unsigned long size;
	/* the next chunk, and the block of ticks being read */
	unsigned long offset;
	unsigned char const *block;
	unsigned long block_size;
	unsigned long block_used;
	long block_tick;
	long block_ticks_left;
	struct film_actions actions;
	struct film_tick tick;
} film_reader;

int film_file_is_film(
	char const *path)
{
	unsigned char preamble[FILM_PREAMBLE_SIZE];
	FILE *file = fopen(path, "rb");
	int result = 0;

	if (file)
	{
		result = fread(preamble, 1, sizeof(preamble), file) == sizeof(preamble) &&
			!memcmp(preamble, "HFILM1", 6);
		fclose(file);
	}
	return result;
}

void film_reader_close(
	void)
{
	/* (the game's free takes no NULL) */
	if (film_reader.bytes)
		free(film_reader.bytes);
	csmemset(&film_reader, 0, sizeof(film_reader));
}

int film_reader_open(
	char const *path,
	unsigned long *seed,
	long *rules)
{
	FILE *file = fopen(path, "rb");
	unsigned long offset = FILM_PREAMBLE_SIZE, tag, size;
	unsigned char const *bytes;
	boolean have_build = FALSE, have_info = FALSE;
	long length;

	film_reader_close();
	if (!file)
		return FALSE;
	/* (the whole film, at most FILM_READ_MOST) */
	length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
	if (length > 0 && length <= FILM_READ_MOST && fseek(file, 0, SEEK_SET) == 0)
	{
		film_reader.bytes = (unsigned char *)malloc((size_t)length);
		if (film_reader.bytes)
			film_reader.size = (unsigned long)fread(film_reader.bytes, 1, (size_t)length, file);
	}
	fclose(file);
	if (!film_reader.bytes || !film_preamble_valid(film_reader.bytes, film_reader.size))
	{
		platform_log("films: %s is not a film this machine plays", path);
		film_reader_close();
		return FALSE;
	}
	/* (the chunks before the ticks: this build's, and its seed) */
	while (film_chunk_next(film_reader.bytes, film_reader.size, &offset, &tag, &bytes, &size) > 0 &&
		tag != FILM_TAG_TICKS)
	{
		if (tag == FILM_TAG_BUILD)
		{
			unsigned long length = (unsigned long)strnlen((char const *)bytes, size);

			have_build = length + 13 <= size && !strcmp((char const *)bytes, build_identity()) &&
				film_get32(bytes + length + 1) == sizeof(struct player_action) &&
				film_get32(bytes + length + 5) == offsetof(struct network_game, local_data) &&
				film_get32(bytes + length + 9) == HALO_PORT_MAXIMUM_NETWORK_PLAYERS;
			if (!have_build)
				platform_log("films: %s was made with %.*s, not this build", path, (int)length, (char const *)bytes);
		}
		else if (tag == FILM_TAG_INFO && size >= 32)
		{
			long file_set, title = film_title(&file_set);

			/* (a film plays in its own title, on the same set of files) */
			have_info = title && film_get32(bytes) == (unsigned long)title &&
				film_get32(bytes + 28) == (unsigned long)file_set;
			if (!have_info)
				platform_log("films: %s is another game's film", path);
			*seed = film_get32(bytes + 16);
			*rules = (long)film_get32(bytes + 20);
		}
		film_reader.offset = offset;
	}
	if (!have_build || !have_info)
	{
		film_reader_close();
		return FALSE;
	}
	film_actions_reset(&film_reader.actions);
	return TRUE;
}

int film_reader_next(
	long *tick,
	int *dequeued,
	long *count,
	long *players,
	struct player_action *actions,
	int *has_hash,
	unsigned long long *hash)
{
	long index;
	int used;

	if (!film_reader.bytes)
		return FALSE;
	/* (the next block of ticks; any other chunk passed over) */
	while (film_reader.block_ticks_left <= 0)
	{
		unsigned long tag, size;
		unsigned char const *bytes;

		if (film_chunk_next(film_reader.bytes, film_reader.size, &film_reader.offset, &tag, &bytes, &size) <= 0)
			return FALSE;
		if (tag != FILM_TAG_TICKS || size < 8)
			continue;
		film_reader.block_tick = (long)film_get32(bytes);
		film_reader.block_ticks_left = (long)film_get32(bytes + 4);
		film_reader.block = bytes + 8;
		film_reader.block_size = size - 8;
		film_reader.block_used = 0;
	}
	used = film_tick_decode(&film_reader.actions, film_reader.block + film_reader.block_used,
		film_reader.block_size - film_reader.block_used, &film_reader.tick);
	if (used < 0)
	{
		platform_log("films: a block of ticks is damaged: the film ends here");
		film_reader.block_ticks_left = 0;
		film_reader.offset = film_reader.size;
		return FALSE;
	}
	film_reader.block_used += (unsigned long)used;
	*tick = film_reader.block_tick++;
	film_reader.block_ticks_left--;
	*dequeued = (film_reader.tick.flags & FILM_TICK_DEQUEUED) != 0;
	*has_hash = (film_reader.tick.flags & FILM_TICK_HASH) != 0;
	*hash = film_reader.tick.hash;
	*count = 0;
	for (index = 0; index < film_reader.tick.count; index++)
	{
		if (film_reader.tick.players[index] >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
			continue;
		players[*count] = film_reader.tick.players[index];
		csmemcpy(&actions[*count], film_reader.tick.actions[index], FILM_ACTION_SIZE);
		(*count)++;
	}
	return TRUE;
}

#else

int film_file_is_film(
	char const *path)
{
	(void)path;
	return 0;
}

int film_reader_open(
	char const *path,
	unsigned long *seed,
	long *rules)
{
	(void)path;
	(void)seed;
	(void)rules;
	return 0;
}

int film_reader_next(
	long *tick,
	int *dequeued,
	long *count,
	long *players,
	struct player_action *actions,
	int *has_hash,
	unsigned long long *hash)
{
	(void)tick;
	(void)dequeued;
	(void)count;
	(void)players;
	(void)actions;
	(void)has_hash;
	(void)hash;
	return 0;
}

void film_reader_close(
	void)
{
}

void film_record_game_start(
	struct network_game const *game)
{
	(void)game;
}

void film_record_actions(
	int dequeued,
	struct player_action const *actions)
{
	(void)dequeued;
	(void)actions;
}

void film_record_tick_end(
	void)
{
}

void film_record_game_end(
	void)
{
}

#endif
