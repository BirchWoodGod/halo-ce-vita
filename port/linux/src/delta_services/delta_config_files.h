/*
DELTA_CONFIG_FILES.H

Service 7, game files: small files the network signs, one set per title,
language and version, fetched, cached and checked before use. What they
are for each title:

- Halo CE: the main menu's message of the day, tips, playlists and the
  network settings, updated without a release;
- Halo 2: network_configuration, the 16 playlists (multiplayer_hopper),
  message_of_the_day, the player's own settings file and the matchmaking
  ban list;
- Halo 3: its manifest, network configuration, playlists and their
  descriptions, game sets and variants, the message of the day and its
  picture, tips, ban reason texts, population pictures and the player's
  and machine's standing files.

Not built yet: every call answers DELTA_SERVICE_NOT_YET, and a title
falls back to what it does without them (its built-in defaults). The
format a node serves: docs/delta/services.md, "Game files (proposed)".

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_CONFIG_FILES_H
#define DELTA_CONFIG_FILES_H

enum
{
	DELTA_CONFIG_FILE_NAME_SIZE = 64,
	DELTA_CONFIG_LANGUAGE_SIZE = 8,
};

/* a file's kind */
enum
{
	DELTA_CONFIG_MOTD = 1,
	DELTA_CONFIG_TIPS,
	DELTA_CONFIG_NETWORK,
	DELTA_CONFIG_PLAYLISTS,
	DELTA_CONFIG_PLAYLIST_DESCRIPTIONS,
	DELTA_CONFIG_GAME_SETS,
	DELTA_CONFIG_BAN_TEXTS,
	DELTA_CONFIG_USER_STANDING,
	DELTA_CONFIG_MACHINE_STANDING,
};

struct delta_config_file
{
	int title;
	int kind;
	char name[DELTA_CONFIG_FILE_NAME_SIZE];
	char language[DELTA_CONFIG_LANGUAGE_SIZE];
	unsigned int version;
	/* checked against the network's signing key */
	int signed_ok;
	const unsigned char *data;
	int size;
};

/* a title's file of a kind in a language ("en"), from the cache once
checked: DELTA_SERVICE_OK and file filled; NOT_YET (not built) */
int delta_config_file_get(int title, int kind, const char *language, struct delta_config_file *file);
/* the file asked for again soon (a title's menus opened); NOT_YET */
int delta_config_file_refresh(int title);

#endif
