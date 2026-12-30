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
  - the mode on: SPV3's, Stubbs' (struct map_kind_mode's active).

The modes' hooks (map_kind.h's struct map_kind_mode) are kept here too, in
the order they registered, and asked for the rest of the map code.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "errors.h"
#include "map_kind.h"
#include "halo_map_families.h"
#include "../../../linux/game/content_map_header.h"
#include "title_overrides.h"

#include <stdio.h>
#include <string.h>

/* ---------- constants */

/* where Chimera keeps a map's own Lua script in the cache header: the
script's address in the tag data and its size (Chimera's map.hpp) */
#define MAP_KIND_CHIMERA_LUA_ADDRESS_OFFSET 0x310
#define MAP_KIND_CHIMERA_LUA_SIZE_OFFSET 0x314

/* the most modes that register (SPV3, OpenSauce, Stubbs, and room) */
#define MAXIMUM_MAP_KIND_MODES 8

/* ---------- globals */

unsigned long map_kind_flags;

/* the modes' hooks, in the order they registered */
static struct
{
	struct map_kind_mode const *modes[MAXIMUM_MAP_KIND_MODES];
	long count;
} map_kind_globals;

/* ---------- private code */

static char const *map_kind_describe(unsigned long kinds, char *text, long size);

/* the kinds of the modes on */
static unsigned long map_kind_modes_on(
	void)
{
	unsigned long kinds = 0;
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->active && mode->active())
			kinds |= mode->kind;
	}
	return kinds;
}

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
	kinds |= map_kind_modes_on();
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

	switch (content_map_family_of_version((uint32_t)version))
	{
	case CONTENT_MAP_FAMILY_CUSTOM_EDITION:
		kinds = MAP_KIND_CUSTOM_EDITION;
		break;
	case CONTENT_MAP_FAMILY_HALO_PC:
		kinds = MAP_KIND_HALOMD;
		break;
	default:
		kinds = MAP_KIND_XBOX;
		break;
	}
#ifdef HALO_CUSTOM_EDITION
	if ((kinds & MAP_KIND_HALO_PC) && halo_pc_verified && cache_header)
	{
		byte const *header = (byte const *)cache_header;
		long index;

		/* (OpenSauce's header: opensauce_map.c, which a build without the
		tag validator doesn't register for it) */
		for (index = 0; index < map_kind_globals.count; index++)
		{
			struct map_kind_mode const *mode = map_kind_globals.modes[index];

			if (mode->header_is && mode->header_is(cache_header))
				kinds |= mode->kind;
		}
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

/* kinds as words for the log ("custom edition, opensauce, spv3"), in text
(size bytes) */
static char const *map_kind_describe(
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
		{ MAP_KIND_SHADOWRUN, "shadowrun" },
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

void map_kind_mode_register(
	struct map_kind_mode const *mode)
{
	long index;

	if (!mode)
		return;
	for (index = 0; index < map_kind_globals.count; index++)
	{
		if (map_kind_globals.modes[index] == mode)
			return;
	}
	if (map_kind_globals.count >= MAXIMUM_MAP_KIND_MODES)
	{
		error(_error_silent, "map kind: more than %d modes registered", MAXIMUM_MAP_KIND_MODES);
		return;
	}
	map_kind_globals.modes[map_kind_globals.count++] = mode;
}

struct map_kind_mode const *map_kind_mode_get(
	long index)
{
	return index >= 0 && index < map_kind_globals.count ? map_kind_globals.modes[index] : NULL;
}

boolean map_kind_mode_on(
	unsigned long kinds)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if ((mode->kind & kinds) && mode->active && mode->active())
			return TRUE;
	}
	return FALSE;
}

boolean map_kind_owns_data(
	void const *address,
	long size)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->owns_data && mode->owns_data(address, size))
			return TRUE;
	}
	return FALSE;
}

unsigned long map_kind_tag_cache_size(
	unsigned long custom_edition_size)
{
	unsigned long size = custom_edition_size;
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->tag_cache_size)
			size = mode->tag_cache_size(size);
	}
	return size;
}

void map_kind_check_started(
	char const *map_name)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->check_started)
			mode->check_started(map_name);
	}
}

boolean map_kind_header_accepted(
	char const *map_name,
	void const *header,
	unsigned long size,
	unsigned short flags)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->header_accepts && mode->header_accepts(map_name, header, size, flags))
			return TRUE;
	}
	return FALSE;
}

short map_kind_online_rule(
	char const *map_name,
	unsigned short flags,
	boolean multiplayer)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];
		short rule;

		if (mode->online_rule && (rule = mode->online_rule(map_name, flags, multiplayer)) != _map_kind_online_allowed)
			return rule;
	}
	return _map_kind_online_allowed;
}

void map_kind_check_done(
	boolean passed)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->check_done)
			mode->check_done(passed);
	}
}

void map_kind_checked(
	char const *map_name,
	char const *refusal)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->checked)
			mode->checked(map_name, refusal);
	}
}

unsigned long map_kind_survey_limit(
	void)
{
	unsigned long limit = 0;
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->survey && mode->survey_tags_limit > limit)
			limit = mode->survey_tags_limit;
	}
	return limit;
}

boolean map_kind_survey_wanted(
	void const *cache_header)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->survey && mode->survey_wanted && mode->survey_wanted(cache_header))
			return TRUE;
	}
	return FALSE;
}

void map_kind_survey(
	char const *map_name,
	void const *cache_header,
	void const *tags,
	unsigned long tag_data_size,
	unsigned long file_size)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->survey)
			mode->survey(map_name, cache_header, tags, tag_data_size, file_size);
	}
}

char const *map_kind_stock_resource_set(
	void)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];
		char const *set;

		if (mode->stock_resource_set && (set = mode->stock_resource_set()) != NULL)
			return set;
	}
	return NULL;
}

void map_kind_resource_miss(
	char const *kind,
	char const *tag_name)
{
	long index;

	for (index = 0; index < map_kind_globals.count; index++)
	{
		struct map_kind_mode const *mode = map_kind_globals.modes[index];

		if (mode->resource_miss)
			mode->resource_miss(kind, tag_name);
	}
}

/* the content played now, for the settings a title needs different on a
renderer (title_overrides.c; the title itself is titles.c's
title_current): SPV3 while its mode is on, OpenSauce while a map with its
header is open */
unsigned title_overrides_content_now(
	void)
{
	unsigned content = 0;

	if (map_kind_mode_on(MAP_KIND_SPV3))
		content |= TITLE_CONTENT_SPV3;
	if (map_kind_is(MAP_KIND_OPENSAUCE))
		content |= TITLE_CONTENT_OPENSAUCE;
	return content;
}
