/*
DELTA_CONFIG_FILES.H

Service 7, game files: small files the network signs, one set per title
and language, fetched, cached and checked before use. What they are for
each title:

- Halo CE: the main menu's message of the day, tips, playlists and the
  network settings, updated without a release;
- Halo 2: network_configuration, the 16 playlists (multiplayer_hopper),
  message_of_the_day, the player's own settings file and the matchmaking
  ban list;
- Halo 3: its manifest, network configuration, playlists and their
  descriptions, game sets and variants, the message of the day and its
  picture, tips, ban reason texts, population pictures and the player's
  and machine's standing files.

The format: docs/delta/services.md, "Game files"; game_files.c checks it.
The game list's thread (browser.c) fetches the set for the copy's title in
its language, else English: the manifest and its signature, then each file
of a kind this build knows, each checked against its size and SHA-256. A
set is taken only whole, every check passed and its serial above the one
in use; it is then cached (in the save root, delta_game_files/<title>/
<language>/) and read from the cache, checked again, at the next start.
Anything that fails a check is refused with one log line and the set in
use is kept: the cached one, else none, when each title shows what it
shows today. The site serves none yet: then nothing changes.

The test channel: a tester (network.game_files_test on) asks for the
title's test set first, at /v2/files/<title>/<language>/manifest?channel=test
(its signature and files likewise) with the device's token. The network
answers it only for a device whose profile has the testers' grant; any
other answer, or none there, and the main set is used, as for everyone.
A test set's manifest says "channel": "test" in its signed bytes, has its
own serials and its own cache (delta_game_files/<title>/<language>-test/),
so the main set's serial is never measured against it and going back to
the main channel is never a rollback.

What reads them now: the message of the day and tips, on the Guide's
toast at the main menu (game/guide.c), in every title; the JSON kinds
through their readers (game_files_readers.h), for Halo CE and Halo 2:

- network settings (network.json): each title's table of settings it may
  set (delta_config_files.c), a playlist's over the title's. Halo CE and
  Halo 2's event samples and their most (event_upload.c) take them when
  the player or the server's operator hasn't chosen their own; Halo 2's
  search tuning is read with the original's values for the searches and
  ranks to come;
- playlists (playlists.json): the playlists' names in the set's language,
  over the site's (FIND GAME and Halo 2's OptiMatch, browser.c);
- game sets (game_sets.json) and ban texts (ban_texts.json): read for the
  playlists v2 and bans services to come.

Halo 3's readers are the Halo 3 port's.

The fetching and the cache go through struct delta_config_files_io
(adapters/game_files_io.c fills it with today's calls; a test with its
own), so nothing here talks to the network or the disk itself.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_CONFIG_FILES_H
#define DELTA_CONFIG_FILES_H

struct game_files_keys;

enum
{
	DELTA_CONFIG_FILE_NAME_SIZE = 64,
	DELTA_CONFIG_LANGUAGE_SIZE = 8,
	/* the most of a line the menus are given (a message's heading or
	line, a tip) */
	DELTA_CONFIG_LINE_SIZE = 256,
};

/* a file's kind (game_files.h's numbers) */
enum
{
	DELTA_CONFIG_MOTD = 1,
	DELTA_CONFIG_TIPS,
	DELTA_CONFIG_NETWORK,
	DELTA_CONFIG_PLAYLISTS,
	DELTA_CONFIG_PLAYLIST_DESCRIPTIONS,
	DELTA_CONFIG_GAME_SETS,
	DELTA_CONFIG_BAN_TEXTS,
	/* (not in the manifest: they come with the bans service) */
	DELTA_CONFIG_USER_STANDING,
	DELTA_CONFIG_MACHINE_STANDING,
};

struct delta_config_file
{
	int title;
	int kind;
	char name[DELTA_CONFIG_FILE_NAME_SIZE];
	char language[DELTA_CONFIG_LANGUAGE_SIZE];
	/* the set's serial */
	unsigned int version;
	/* checked against the network's signing key */
	int signed_ok;
	/* its length in bytes (delta_config_file_copy gives them) */
	int size;
};

/* a title's file of a kind, in the set in use (language: that set's, NULL
for whichever it is): DELTA_SERVICE_OK and file filled; _OFFLINE, no
verified set has it */
int delta_config_file_get(int title, int kind, const char *language, struct delta_config_file *file);
/* its bytes into data (size bytes; a NUL after them): their count, or
_OFFLINE (none), _BAD (it doesn't fit) */
int delta_config_file_copy(int title, int kind, char *data, int size);
/* the set asked for again soon (a title's menus opened): DELTA_SERVICE_OK */
int delta_config_file_refresh(int title);

/* the message of the day (motd.txt: its first line the heading, the rest
the line, joined by spaces), cut at a whole character: DELTA_SERVICE_OK
with the set's serial in *serial, else _OFFLINE */
int delta_config_motd(int title, char *heading, int heading_size, char *line, int line_size, unsigned int *serial);
/* a tip (tips.txt, a tip a line, blank lines skipped): number pick of them,
round: DELTA_SERVICE_OK, else _OFFLINE */
int delta_config_tip(int title, unsigned int pick, char *text, int size);

/* ---------- the JSON kinds (game_files_readers.h reads them; any thread) */

struct game_files_game_set;

/* a network setting of the title (its table's name, delta_config_files.c)
for playlist (NULL or "": the title's) into *value: DELTA_SERVICE_OK with
the set's value, _OFFLINE with the built-in one (no set, no network.json,
or one that doesn't read), _BAD for a name not in the title's table */
int delta_config_setting(int title, const char *playlist, const char *name, long long *value);
/* a playlist's name and line in the set's language (playlists.json):
DELTA_SERVICE_OK, else _OFFLINE (both "") */
int delta_config_playlist_text(int title, const char *playlist, char *name, int name_size, char *description,
	int description_size);
/* a game set by its ID (game_sets.json): DELTA_SERVICE_OK, else _OFFLINE */
int delta_config_game_set(int title, const char *id, struct game_files_game_set *set);
/* the text of a ban's reason number (ban_texts.json): DELTA_SERVICE_OK,
else _OFFLINE ("") */
int delta_config_ban_text(int title, int reason, char *text, int size);

/* ---------- fetching (the game list's thread alone) */

struct delta_config_files_io
{
	/* the title the copy plays (titles.h) */
	int (*title)(void);
	/* the language it asks for first: two lowercase letters ("en" too) */
	void (*language)(char *text, int size);
	/* the site's address ("https://..."), "" for none */
	const char *(*base)(void);
	/* a GET of url: its HTTP status (0: no answer, why in error), its body
	in response (cut to size bytes) and its length in *length */
	int (*get)(const char *url, char *response, int size, int *length, char *error, int error_size);
	/* the cached file of a title and language: its length, -1 none */
	int (*cache_read)(const char *title, const char *language, const char *name, char *data, int size);
	/* it written whole (a new file moved over the old one): 1, else 0 */
	int (*cache_write)(const char *title, const char *language, const char *name, const char *data, int size);
	/* one plain line for the log */
	void (*note)(const char *line);
	/* milliseconds, from anywhere */
	unsigned long (*now)(void);
	/* the keys a manifest is taken from (game_files_delta_keys()) */
	const struct game_files_keys *keys;
	/* the channel asked for first: "" (or NULL) the main one,
	GAME_FILES_TEST_CHANNEL a tester's (network.game_files_test) */
	const char *(*channel)(void);
	/* a GET as get, with this device's token: a channel's sets are only
	for the devices the network grants it (NULL: the main channel alone) */
	int (*get_granted)(const char *url, char *response, int size, int *length, char *error, int error_size);
};

/* what a fetch came to */
enum
{
	/* a newer set taken */
	DELTA_CONFIG_FETCH_TAKEN = 0,
	/* the site's is the one in use */
	DELTA_CONFIG_FETCH_SAME,
	/* the site has none for the title */
	DELTA_CONFIG_FETCH_NONE,
	/* no answer, or something refused (logged): the set in use kept */
	DELTA_CONFIG_FETCH_FAILED,
};

/* the cached set read (at the first call, and when the title changes),
then the site asked when it is time (at the first call, every half hour,
sooner after delta_config_file_refresh, ten minutes after a failure) */
void delta_config_files_poll(const struct delta_config_files_io *io);
/* the cached set read when the title changed, then the site asked now
(the tests'; delta_config_files_poll's) */
int delta_config_files_fetch(const struct delta_config_files_io *io);
/* the set in use dropped and the timing started over (the tests') */
void delta_config_files_reset(void);

#endif
