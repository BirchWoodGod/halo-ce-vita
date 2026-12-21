/*
DELTA_FILE_SHARE.H

Service 13, file share: a player's slots and quota for the files they
share (films, clips, screenshots, game variants, Forge layouts), as Halo
3's file share has them, for every title (Halo CE's variants and Forge
layouts too). Planned after New Year: no slots until then.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_FILE_SHARE_H
#define DELTA_FILE_SHARE_H

enum
{
	DELTA_FILE_NAME_SIZE = 48,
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
