/*
GAME_FILES.H

Delta's game files (docs/delta/services.md, "Game files"): per title and
language, one signed manifest naming small files (the message of the day,
tips, network settings, playlists, ban texts) by kind, size and SHA-256.
game_files.c checks a manifest's signature (Delta's keys, delta_key.h, over
GAME_FILES_CONTEXT and the manifest's exact bytes, the key allowed the
serial's epoch as for the legacy table), reads it strictly, and checks a
file against its entry. The game files service (delta_config_files.c)
fetches, caches and hands them out.

No file, network or game dependency (Monocypher's Ed25519 and the game's
SHA-256 alone). Plain types only.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef GAME_FILES_H
#define GAME_FILES_H

#include <stddef.h>

/* what is signed: this, then the manifest's exact bytes */
#define GAME_FILES_CONTEXT "chupathingy-game-files 1\n"

enum
{
	GAME_FILES_FORMAT = 1,
	/* the limits: anything past one is refused, never cut */
	GAME_FILES_MANIFEST_SIZE = 16384,
	GAME_FILES_MOST = 32,
	GAME_FILES_FILE_SIZE = 262144,
	GAME_FILES_SET_SIZE = 1048576,
	/* the .sig's text: 128 hex digits, a line feed (white space allowed) */
	GAME_FILES_SIGNATURE_TEXT_SIZE = 200,
	GAME_FILES_NAME_SIZE = 64,
	GAME_FILES_KIND_SIZE = 33,
	GAME_FILES_TITLE_SIZE = 16,
	GAME_FILES_LANGUAGE_SIZE = 3,
	GAME_FILES_SHA256_SIZE = 32,
	/* a channel's name: 1 to 15 of a-z ("" the main one's) */
	GAME_FILES_CHANNEL_SIZE = 16,
};

/* the test channel: testers with the network's grant get its sets first */
#define GAME_FILES_TEST_CHANNEL "test"

/* a file's kind; numbers as delta_config_files.h's (0: one this build
doesn't know, skipped) */
enum
{
	GAME_FILES_KIND_UNKNOWN = 0,
	GAME_FILES_KIND_MOTD,
	GAME_FILES_KIND_TIPS,
	GAME_FILES_KIND_NETWORK,
	GAME_FILES_KIND_PLAYLISTS,
	GAME_FILES_KIND_PLAYLIST_DESCRIPTIONS,
	GAME_FILES_KIND_GAME_SETS,
	GAME_FILES_KIND_BAN_TEXTS,
	NUMBER_OF_GAME_FILES_KINDS
};

struct game_files_entry
{
	int kind;
	char name[GAME_FILES_NAME_SIZE];
	unsigned int size;
	unsigned char sha256[GAME_FILES_SHA256_SIZE];
};

struct game_files_manifest
{
	char title[GAME_FILES_TITLE_SIZE];
	char language[GAME_FILES_LANGUAGE_SIZE];
	unsigned int serial;
	/* its "channel" ("" when it has none: the main one's) */
	char channel[GAME_FILES_CHANNEL_SIZE];
	int count;
	struct game_files_entry files[GAME_FILES_MOST];
};

/* the keys a manifest is taken from, and each one's last epoch */
struct game_files_keys
{
	const unsigned char (*keys)[32];
	const unsigned char *last_epochs;
	int count;
};

/* Delta's keys (delta_key.h's, the legacy table's) */
const struct game_files_keys *game_files_delta_keys(void);
/* whether any of the keys is set (a build with none takes no set) */
int game_files_keys_set(const struct game_files_keys *keys);

/* a kind's key ("motd") and its one file name ("motd.txt"); "" for 0 */
const char *game_files_kind_key(int kind);
const char *game_files_kind_name(int kind);

/* the manifest (size bytes) and its signature's text, checked: its size,
then the signature (one of keys' over GAME_FILES_CONTEXT and the exact
bytes), then the document read, then the signer's last epoch; it must be
title's and language's. 1 with it in manifest, else 0 with why */
int game_files_check(const char *document, size_t size, const char *signature, size_t signature_length,
	const struct game_files_keys *keys, const char *title, const char *language, struct game_files_manifest *manifest,
	char *why, int why_size);

/* the document alone read (its signature not checked: the tests' and
game_files_check's) */
int game_files_parse(const char *document, size_t size, struct game_files_manifest *manifest, char *why, int why_size);

/* a file's bytes against its entry: its size, its SHA-256, and UTF-8 text
with line feeds and no byte order mark. 1, else 0 with why */
int game_files_file_check(const struct game_files_entry *entry, const char *data, size_t size, char *why, int why_size);

#endif
