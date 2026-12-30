/*
DELTA_FILE_SHARE.H

Service 13, file share: a player's slots and quota for the files they
share (films, clips, screenshots, game variants, Forge layouts), as Halo
3's file share has them, for every title (Halo CE's variants and Forge
layouts too). The rules before a share are delta_file_share_rules.h; the
site's answers are read by delta_profile_parse_file_share. No slots until
the game asks the site (#4215).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_FILE_SHARE_H
#define DELTA_FILE_SHARE_H

enum
{
	/* (a share's name: 32 characters, up to 4 bytes each) */
	DELTA_FILE_NAME_SIZE = 4 * 32 + 1,
	/* the site's file ID ("f" and 16 hex digits) and SHA-256 in hex */
	DELTA_FILE_ID_SIZE = 20,
	DELTA_FILE_SHA256_SIZE = 65,
};

/* a file's state on the site: its player sees each; others, shared alone */
enum
{
	DELTA_FILE_SHARED = 0,
	DELTA_FILE_WAITING,
	DELTA_FILE_SCANNING,
	DELTA_FILE_REFUSED,
	DELTA_FILE_TAKEN_DOWN,
};

/* a file's kind */
enum
{
	DELTA_FILE_FILM = 1,
	DELTA_FILE_CLIP,
	DELTA_FILE_SCREENSHOT,
	DELTA_FILE_GAME_VARIANT,
	DELTA_FILE_MAP_VARIANT,
	DELTA_FILE_FORGE_LAYOUT,
};

struct delta_file_slot
{
	int title;
	int kind;
	char name[DELTA_FILE_NAME_SIZE];
	long long size;
	long long time;
	/* (as the site says them: /v2/fileshare) its slot, 1 up; its ID, its
	SHA-256, and its state */
	int slot;
	char id[DELTA_FILE_ID_SIZE];
	char sha256[DELTA_FILE_SHA256_SIZE];
	int state;
};

struct delta_file_share
{
	int slots;
	int used;
	long long quota_bytes;
};

/* a player's file share: NOT_YET (no slots) */
int delta_file_share_get(int title, unsigned long long player, struct delta_file_share *share);

#endif
