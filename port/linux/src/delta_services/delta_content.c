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

/* Halo 2's maps whose Xbox and MCC files were measured to play the same: the
structure's collision byte for byte, every netgame placement, and the
weapons', projectiles', damage's, vehicles' and players' numbers once the
Xbox's last title update is applied. The twelve on the Xbox's disc, then
the Xbox's map packs' eleven (Relic once its two teleporter entrances are
the Xbox's, h2_rules.c; Tombstone the packs' last file, highplains2.map,
named highplains.map). The rest - Uplift and District, which only MCC has -
keep the exact-files check */
static const char *const delta_content_halo2_measured[] =
{
	"ascension", "beavercreek", "burial_mounds", "coagulation", "colossus", "cyclotron",
	"foundation", "headlong", "lockout", "midship", "waterworks", "zanzibar",
	"backwash", "containment", "deltatap", "derelict", "dune", "elongation", "gemini", "highplains",
	"triplicate", "turf", "warlock",
};

/* Halo 3's maps whose Xbox 360 and MCC files were measured to play the same:
the level as each machine makes it - its collision, start points, netgame
flags and items, its placed objects in their order, and the weapons',
projectiles' and damage's numbers. Seven of the eleven on the 360's disc.
On The Pit, Sandtrap, Snowbound and Last Resort the level's instanced pieces
are made in another order on each set (some as scenery on one and machines
on the other), so an object's index names another piece; they keep the
exact-files check until the level make orders them the same. MCC's other
maps (the downloadable ones) keep it too: a 360 player has no file of them */
static const char *const delta_content_halo3_measured[] =
{
	"chill", "construct", "deadlock", "guardian", "isolation", "riverworld", "salvation",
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
		verdict == DELTA_CONTENT_OTHER_SHARED || verdict == DELTA_CONTENT_CUSTOM_UNCHECKED ||
		verdict == DELTA_CONTENT_CUSTOM_STOCK || verdict == DELTA_CONTENT_CUSTOM_OTHER_ITEM ||
		verdict == DELTA_CONTENT_CUSTOM_OTHER_VERSION || verdict == DELTA_CONTENT_CUSTOM_OTHER_COPY;
}

int delta_content_other_set_playable(int title, unsigned long host, unsigned long mine, const char *map_file)
{
	unsigned long host_kind = (host & 0xFFFFFFFFul) >> DELTA_CONTENT_KIND_SHIFT;
	unsigned long mine_kind = (mine & 0xFFFFFFFFul) >> DELTA_CONTENT_KIND_SHIFT;
	unsigned long console_kind;
	const char *const *measured;
	size_t i, count;

	title = titles_known(title);
	if ((title != TITLE_HALO2 && title != TITLE_HALO3) ||
		delta_content_check(title, host, mine) != DELTA_CONTENT_OTHER_FILES || !map_file)
	{
		return 0;
	}
	/* (each title's console files against MCC's: Halo 2's Xbox, Halo 3's 360) */
	console_kind = title == TITLE_HALO3 ? DELTA_CONTENT_KIND_XBOX360 : DELTA_CONTENT_KIND_XBOX;
	if (!((host_kind == console_kind && mine_kind == DELTA_CONTENT_KIND_MCC) ||
		(host_kind == DELTA_CONTENT_KIND_MCC && mine_kind == console_kind)))
	{
		return 0;
	}
	measured = title == TITLE_HALO3 ? delta_content_halo3_measured : delta_content_halo2_measured;
	count = title == TITLE_HALO3 ? sizeof(delta_content_halo3_measured) / sizeof(delta_content_halo3_measured[0]) :
		sizeof(delta_content_halo2_measured) / sizeof(delta_content_halo2_measured[0]);
	for (i = 0; i < count; i++)
	{
		if (!strcmp(map_file, measured[i]))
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
			kind_host(title, (host >> DELTA_CONTENT_KIND_SHIFT) & 7), kind_mine((mine >> DELTA_CONTENT_KIND_SHIFT) & 7));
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

/* ---------- custom maps */

static void put16(unsigned char *at, unsigned value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
}

int delta_content_custom_pack(char *name, const struct delta_content_custom *custom)
{
	unsigned char *tail;
	int k;

	if (!name || memchr(name, 0, DELTA_CONTENT_CUSTOM_OFFSET) == NULL)
		return 0;
	tail = (unsigned char *)name + DELTA_CONTENT_CUSTOM_OFFSET;
	memset(tail, 0, DELTA_CONTENT_CUSTOM_SIZE);
	if (!custom || (custom->title != TITLE_HALO2 && custom->title != TITLE_HALO3))
		return 0;
	tail[0] = 'C';
	tail[1] = 'M';
	tail[2] = DELTA_CONTENT_CUSTOM_LAYOUT;
	tail[3] = (unsigned char)custom->title;
	for (k = 0; k < 8; k++)
		tail[4 + k] = (unsigned char)(custom->workshop_id >> (8 * k));
	for (k = 0; k < 3; k++)
		put16(tail + 12 + 2 * k, custom->version[k]);
	memcpy(tail + 20, custom->digest, DELTA_CONTENT_CUSTOM_DIGEST_SIZE);
	return 1;
}

int delta_content_custom_unpack(const char *name, struct delta_content_custom *custom)
{
	const unsigned char *tail;
	int k;

	if (custom)
		memset(custom, 0, sizeof(*custom));
	if (!name || !custom || memchr(name, 0, DELTA_CONTENT_CUSTOM_OFFSET) == NULL)
		return 0;
	tail = (const unsigned char *)name + DELTA_CONTENT_CUSTOM_OFFSET;
	if (tail[0] != 'C' || tail[1] != 'M' || tail[2] != DELTA_CONTENT_CUSTOM_LAYOUT ||
		(tail[3] != TITLE_HALO2 && tail[3] != TITLE_HALO3))
	{
		return 0;
	}
	custom->title = tail[3];
	for (k = 0; k < 8; k++)
		custom->workshop_id |= (unsigned long long)tail[4 + k] << (8 * k);
	for (k = 0; k < 3; k++)
		custom->version[k] = (unsigned short)(tail[12 + 2 * k] | tail[13 + 2 * k] << 8);
	memcpy(custom->digest, tail + 20, DELTA_CONTENT_CUSTOM_DIGEST_SIZE);
	return 1;
}

int delta_content_custom_check(int title, unsigned long host, const struct delta_content_custom *host_custom,
	unsigned long mine, const struct delta_content_custom *mine_custom)
{
	title = titles_known(title);
	if (title != TITLE_HALO2 && title != TITLE_HALO3)
		return DELTA_CONTENT_NOT_CHECKED;
	host &= 0xFFFFFFFFul;
	mine &= 0xFFFFFFFFul;
	/* (a stock map on both: the stock check's) */
	if (!(host & DELTA_CONTENT_CUSTOM) && !mine_custom)
		return delta_content_check(title, host, mine);
	/* (no identity at all, or a custom one without its whole identity: never joined unchecked) */
	if (!host || ((host & DELTA_CONTENT_CUSTOM) && (!host_custom || host_custom->title != title)))
		return DELTA_CONTENT_CUSTOM_UNCHECKED;
	if (!(host & DELTA_CONTENT_CUSTOM) || !mine_custom)
		return DELTA_CONTENT_CUSTOM_STOCK;
	if (!mine || ((host >> DELTA_CONTENT_KIND_SHIFT) & 7) != ((mine >> DELTA_CONTENT_KIND_SHIFT) & 7))
		return mine ? DELTA_CONTENT_OTHER_FILES : DELTA_CONTENT_CUSTOM_UNCHECKED;
	if (host_custom->workshop_id != mine_custom->workshop_id)
		return DELTA_CONTENT_CUSTOM_OTHER_ITEM;
	if (memcmp(host_custom->version, mine_custom->version, sizeof(host_custom->version)))
		return DELTA_CONTENT_CUSTOM_OTHER_VERSION;
	if (memcmp(host_custom->digest, mine_custom->digest, sizeof(host_custom->digest)))
		return DELTA_CONTENT_CUSTOM_OTHER_COPY;
	if ((host ^ mine) & DELTA_CONTENT_SHARED_MASK)
		return DELTA_CONTENT_OTHER_SHARED;
	return DELTA_CONTENT_SAME;
}

int delta_content_custom_refusal(int title, int verdict, unsigned long host,
	const struct delta_content_custom *host_custom, unsigned long mine, const struct delta_content_custom *mine_custom,
	const char *map_title, char *text, int size)
{
	const char *name = map_title && map_title[0] ? map_title : "this map";
	int length;

	if (!text || size <= 0)
		return 0;
	text[0] = 0;
	switch (verdict)
	{
	case DELTA_CONTENT_CUSTOM_UNCHECKED:
		length = snprintf(text, (size_t)size, "This server's custom map can't be checked. The host needs a newer "
			"version of the game.");
		break;
	case DELTA_CONTENT_CUSTOM_STOCK:
		length = snprintf(text, (size_t)size, (host & 0xFFFFFFFFul & DELTA_CONTENT_CUSTOM) ?
			"This server's %s is a custom map. Yours is the stock map." :
			"This server has the stock %s. Yours is a custom map.", name);
		break;
	case DELTA_CONTENT_CUSTOM_OTHER_ITEM:
		if (host_custom && host_custom->workshop_id)
			length = snprintf(text, (size_t)size, "This server's %s is a different map (Workshop item %llu).", name,
				host_custom->workshop_id);
		else
			length = snprintf(text, (size_t)size, "This server's %s is a different map.", name);
		break;
	case DELTA_CONTENT_CUSTOM_OTHER_VERSION:
		length = snprintf(text, (size_t)size, "This server has version %u.%u.%u of %s. Yours is %u.%u.%u.",
			host_custom ? host_custom->version[0] : 0u, host_custom ? host_custom->version[1] : 0u,
			host_custom ? host_custom->version[2] : 0u, name, mine_custom ? mine_custom->version[0] : 0u,
			mine_custom ? mine_custom->version[1] : 0u, mine_custom ? mine_custom->version[2] : 0u);
		break;
	case DELTA_CONTENT_CUSTOM_OTHER_COPY:
		length = snprintf(text, (size_t)size, "This server's copy of %s is different from yours.", name);
		break;
	default:
		return delta_content_refusal(title, verdict, host, mine, map_title, text, size);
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
