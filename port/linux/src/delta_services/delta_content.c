/*
DELTA_CONTENT.C

Service 4, content checks (delta_content.h): Project Ark's map identity,
compared the way halo2_mode.c's join check did before it moved here.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_content.h"
#include "delta_titles.h"

#include <stdio.h>
#include <string.h>

/* Halo 2's maps whose Xbox and MCC files were measured to play the same (the
twelve on the Xbox's disc): the structure's collision byte for byte, every
netgame placement, and the weapons', projectiles', damage's, vehicles' and
players' numbers once the Xbox's last title update is applied. The rest
(MCC's other maps, which the Xbox never had) keep the exact-files check */
static const char *const delta_content_halo2_measured[] =
{
	"ascension", "beavercreek", "burial_mounds", "coagulation", "colossus", "cyclotron",
	"foundation", "headlong", "lockout", "midship", "waterworks", "zanzibar",
};

unsigned long delta_content_identity(unsigned long kind, unsigned long map_bits, unsigned long shared_bits)
{
	if (kind < DELTA_CONTENT_KIND_XBOX || kind > DELTA_CONTENT_KIND_XBOX360)
		return 0;
	return kind << DELTA_CONTENT_KIND_SHIFT | (map_bits & DELTA_CONTENT_MAP_MASK) << DELTA_CONTENT_MAP_SHIFT |
		(shared_bits & DELTA_CONTENT_SHARED_MASK);
}

int delta_content_check(int title, unsigned long host, unsigned long mine)
{
	title = titles_known(title);
	/* (Halo CE's joins check their maps their own way) */
	if (title != TITLE_HALO2 && title != TITLE_HALO3)
		return DELTA_CONTENT_NOT_CHECKED;
	host &= 0xFFFFFFFFul;
	mine &= 0xFFFFFFFFul;
	if (!host || !(host >> DELTA_CONTENT_KIND_SHIFT) || !mine)
		return DELTA_CONTENT_NOT_CHECKED;
	if (host == mine)
		return DELTA_CONTENT_SAME;
	if (host >> DELTA_CONTENT_KIND_SHIFT != mine >> DELTA_CONTENT_KIND_SHIFT)
		return DELTA_CONTENT_OTHER_FILES;
	if (((host ^ mine) >> DELTA_CONTENT_MAP_SHIFT) & DELTA_CONTENT_MAP_MASK)
		return DELTA_CONTENT_OTHER_MAP;
	return DELTA_CONTENT_OTHER_SHARED;
}

int delta_content_refused(int verdict)
{
	return verdict == DELTA_CONTENT_OTHER_FILES || verdict == DELTA_CONTENT_OTHER_MAP ||
		verdict == DELTA_CONTENT_OTHER_SHARED;
}

int delta_content_other_set_playable(int title, unsigned long host, unsigned long mine, const char *map_file)
{
	unsigned long host_kind = (host & 0xFFFFFFFFul) >> DELTA_CONTENT_KIND_SHIFT;
	unsigned long mine_kind = (mine & 0xFFFFFFFFul) >> DELTA_CONTENT_KIND_SHIFT;
	size_t i;

	if (titles_known(title) != TITLE_HALO2 || delta_content_check(title, host, mine) != DELTA_CONTENT_OTHER_FILES ||
		!map_file)
	{
		return 0;
	}
	if (!((host_kind == DELTA_CONTENT_KIND_XBOX && mine_kind == DELTA_CONTENT_KIND_MCC) ||
		(host_kind == DELTA_CONTENT_KIND_MCC && mine_kind == DELTA_CONTENT_KIND_XBOX)))
	{
		return 0;
	}
	for (i = 0; i < sizeof(delta_content_halo2_measured) / sizeof(delta_content_halo2_measured[0]); i++)
	{
		if (!strcmp(map_file, delta_content_halo2_measured[i]))
			return 1;
	}
	return 0;
}

/* the files a kind names, as said to the player: the host's ("This server
uses ..."), then the player's ("Yours are ...") */
static const char *kind_host(int title, unsigned long kind)
{
	if (kind == DELTA_CONTENT_KIND_MCC)
		return title == TITLE_HALO3 ? "MCC's Halo 3 files" : "MCC's Halo 2 files";
	if (kind == DELTA_CONTENT_KIND_XBOX360)
		return "the Xbox 360 Halo 3 files";
	return "the Xbox Halo 2 files";
}

static const char *kind_mine(unsigned long kind)
{
	if (kind == DELTA_CONTENT_KIND_MCC)
		return "the MCC files";
	if (kind == DELTA_CONTENT_KIND_XBOX360)
		return "the Xbox 360 files";
	return "the Xbox files";
}

int delta_content_refusal(int title, int verdict, unsigned long host, unsigned long mine, const char *map_title,
	char *text, int size)
{
	int length;

	if (!text || size <= 0)
		return 0;
	text[0] = 0;
	title = titles_known(title);
	host &= 0xFFFFFFFFul;
	mine &= 0xFFFFFFFFul;
	switch (verdict)
	{
	case DELTA_CONTENT_OTHER_FILES:
		length = snprintf(text, (size_t)size, "This server uses %s. Yours are %s.",
			kind_host(title, host >> DELTA_CONTENT_KIND_SHIFT), kind_mine(mine >> DELTA_CONTENT_KIND_SHIFT));
		break;
	case DELTA_CONTENT_OTHER_MAP:
		length = snprintf(text, (size_t)size, "This server has a different version of %s.",
			map_title && map_title[0] ? map_title : "this map");
		break;
	case DELTA_CONTENT_OTHER_SHARED:
		length = snprintf(text, (size_t)size, "This server has a different version of %s's shared.map.",
			title == TITLE_HALO3 ? "Halo 3" : "Halo 2");
		break;
	default:
		return 0;
	}
	if (length < 0)
		length = 0;
	return length < size ? length : size - 1;
}

int delta_content_map_sets(int title, const char *playlist, char *has, int size)
{
	(void)title;
	(void)playlist;
	if (has && size > 0)
		has[0] = 0;
	return DELTA_SERVICE_NOT_YET;
}
