/*
MAP_KIND.C

What kind of map is loaded, decided once as it opens (map_kind.h): the one
value the game's features read to tell an Xbox map from a Custom Edition,
HaloMD, OpenSauce, MCC or map pack's map, or one played in SPV3 or Stubbs
mode. Before it each feature decided for itself, from the cache's version,
OpenSauce's header, the MCC loader's state, the downloaded list or the mode,
each at its own time; they now ask this, and docs/map-kinds.md says which
feature goes with which kind and which wins where two families name the
same script function or draw the same thing.

Where a map's kinds come from:
  - its cache's version: the Xbox's, Custom Edition's (609), Halo PC
    retail's (7, HaloMD's); MCC's when the MCC loader loads it (mcc_cache.c);
  - OpenSauce's header in the cache header's padding at 0x70
    (opensauce_header_read), for a Halo PC cache whose header was verified,
    in a build that checks tags against OpenSauce's layout;
  - a Chimera Lua script in the cache header, its address at 0x310 and size
    at 0x314 (Chimera's map.hpp, GPL-3.0, read as facts), likewise;
  - the map's name: a map pack's (map_family_parse), one downloaded from a
    server (map_is_downloaded);
  - the mode on: SPV3's (spv3_mode_active), Stubbs' (stubbs_mode_active).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "errors.h"
#include "map_kind.h"
#include "halo_map_families.h"
#include "spv3_mode.h"
#include "stubbs_mode.h"
#ifdef HALO_CUSTOM_EDITION
#include "content_bytes.h"
#include "opensauce.h"
#endif

#include <stdio.h>
#include <string.h>

/* ---------- constants */

/* where Chimera keeps a map's own Lua script in the cache header: the
script's address in the tag data and its size (Chimera's map.hpp) */
#define MAP_KIND_CHIMERA_LUA_ADDRESS_OFFSET 0x310
#define MAP_KIND_CHIMERA_LUA_SIZE_OFFSET 0x314

/* the cache versions (cache_files.c's) */
#define MAP_KIND_CE_VERSION 609
#define MAP_KIND_RETAIL_VERSION 7

/* ---------- globals */

unsigned long map_kind_flags;

/* ---------- private code */

/* where it came from and the mode it is played in, by its name */
static unsigned long map_kind_of_name(
	char const *map_name)
{
	unsigned long kinds = 0;

	if (map_name && *map_name)
	{
		if (map_family_parse(map_name, NULL, 0) == _map_family_pack)
			kinds |= MAP_KIND_PACK;
		if (map_is_downloaded(map_name))
			kinds |= MAP_KIND_DOWNLOADED;
	}
	if (spv3_mode_active())
		kinds |= MAP_KIND_SPV3;
	if (stubbs_mode_active())
		kinds |= MAP_KIND_STUBBS;
	return kinds;
}

static void map_kind_log(
	char const *map_name)
{
	char text[160];

	error(_error_silent, "map kind: %s: %s", map_name ? map_name : "",
		map_kind_describe(map_kind_flags, text, sizeof(text)));
}

/* ---------- public code */

void map_kind_open(
	void const *cache_header,
	long version,
	char const *map_name,
	boolean halo_pc_verified)
{
	unsigned long kinds;

	if (version == MAP_KIND_CE_VERSION)
		kinds = MAP_KIND_CUSTOM_EDITION;
	else if (version == MAP_KIND_RETAIL_VERSION)
		kinds = MAP_KIND_HALOMD;
	else
		kinds = MAP_KIND_XBOX;
#ifdef HALO_CUSTOM_EDITION
	if ((kinds & MAP_KIND_HALO_PC) && halo_pc_verified && cache_header)
	{
		byte const *header = (byte const *)cache_header;

#ifndef HALO_CONSOLE_NO_TAG_VALIDATE
		/* (a build without the tag validator, a console's, can't check a
		map's tags against OpenSauce's layout: its OpenSauce maps play as
		Custom Edition maps, opensauce_map.c) */
		if (opensauce_header_read(cache_header, NULL))
			kinds |= MAP_KIND_OPENSAUCE;
#endif
		if (content_u32le(header + MAP_KIND_CHIMERA_LUA_ADDRESS_OFFSET) &&
			content_u32le(header + MAP_KIND_CHIMERA_LUA_SIZE_OFFSET))
		{
			kinds |= MAP_KIND_CHIMERA_LUA;
		}
	}
#else
	(void)cache_header;
	(void)halo_pc_verified;
#endif
	map_kind_flags = kinds | map_kind_of_name(map_name);
	map_kind_log(map_name);
}

void map_kind_mcc_loaded(
	char const *map_name)
{
	map_kind_flags = MAP_KIND_MCC | map_kind_of_name(map_name);
	map_kind_log(map_name);
}

void map_kind_mcc_unloaded(
	void)
{
	map_kind_flags &= ~(unsigned long)MAP_KIND_MCC;
}

void map_kind_opensauce_unloaded(
	void)
{
	map_kind_flags &= ~(unsigned long)MAP_KIND_OPENSAUCE;
}

char const *map_kind_describe(
	unsigned long kinds,
	char *text,
	long size)
{
	static struct
	{
		unsigned long kind;
		char const *name;
	} const names[] =
	{
		{ MAP_KIND_XBOX, "xbox" },
		{ MAP_KIND_CUSTOM_EDITION, "custom edition" },
		{ MAP_KIND_HALOMD, "halomd" },
		{ MAP_KIND_MCC, "mcc" },
		{ MAP_KIND_OPENSAUCE, "opensauce" },
		{ MAP_KIND_CHIMERA_LUA, "chimera lua" },
		{ MAP_KIND_PACK, "map pack" },
		{ MAP_KIND_DOWNLOADED, "downloaded" },
		{ MAP_KIND_SPV3, "spv3" },
		{ MAP_KIND_STUBBS, "stubbs" },
	};
	long length = 0;
	size_t index;

	if (!text || size <= 0)
		return "";
	text[0] = 0;
	for (index = 0; index < sizeof(names) / sizeof(names[0]); index++)
	{
		if ((kinds & names[index].kind) && length < size)
		{
			int written = snprintf(text + length, (size_t)(size - length), "%s%s", length ? ", " : "",
				names[index].name);

			if (written > 0)
				length += written;
		}
	}
	if (!text[0])
		snprintf(text, (size_t)size, "none");
	return text;
}
