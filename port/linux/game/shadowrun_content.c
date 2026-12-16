/*
SHADOWRUN_CONTENT.C

The Shadowrun prototype's 2005 build's content on its 2004 build's maps,
in Shadowrun mode: as a 2004 arena loads, the 2005 weapons, items and
characters its maps have none of are brought in from the 2005 build's
missionlet.map (forge_ai_tags_import_pack: each with every tag it
reaches, read from that file, its pointers and tag indices made this
map's), and the 2004 map's own Shadowrun tags get what the 2005 build
added to theirs.

Why this works (the layouts compared tag by tag, every map of both
builds; the numbers in the notes): every group's root is the same size in
both builds, Halo's groups' fields where Halo has them, and the 2005
build only fills Shadowrun fields that are zero in the 2004 build's tags
(the Rifle's reference in a unit data, its price, the Grapple's prices,
the buy menu's new sounds, the magic and tech tags' new effects and the
Grapple's projectile). So its Shadowrun tags are brought in beside the
map's of the same path (forced: tag_schema_shadowrun.c knows their
fields), and each map tag is given, field by field, what its 2005 copy
has where it has nothing: a reference with none, a block with no
elements, a number that is zero. What both have stays the 2004 build's
(its Flechette in the unit data's fifth weapon, where 2005 has its
Pistol): nothing of the 2004 build is dropped.

The 2005 build's map is the s pack's own (its folder assets_shadowrun_2005
or maps_s): nothing happens without it. HALO_SHADOWRUN_CONTENT=2004 keeps
the 2004 maps as they are.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "halo_port_features.h"
#include "shadowrun_mode.h"
#include "shadowrun_content.h"
#include "tag_files/tag_groups.h"
#include "cache/cache_files.h"
#include "tag_schema.h"
#include "forge_ai_tags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HALO_CONSOLE_NO_FORGE

void *cache_files_tag_instances(long *count);

/* ---------- constants */

/* the 2005 build's map, in the s pack's maps folder */
#define SHADOWRUN_CONTENT_MAP "missionlet"

/* what is brought in (each "<group> <path>"): the unit data every player
has (2005's, for its additions; its Rifle with it), the weapons the 2005
build's characters carry, its new items, and its characters' bipeds */
static char const *const shadowrun_content_roots[] =
{
	"srud shadowrunstuff\\generic_unit",
	"weap weapons\\rifle\\rifle",
	"eqip powerups\\rifle ammo\\rifle ammo",
	"eqip shadowrunstuff\\tree of life grenade\\tree of life grenade",
	"eqip powerups\\magic bamf",
	"weap shadowrunstuff\\katana\\ninja_katana",
	"weap weapons\\troll minigun\\minigun",
	"weap weapons\\fireball\\fireball",
	"bipd characters\\sr_player\\sr_player",
	"bipd characters\\crewman\\mage",
	"bipd characters\\marine\\ninja",
	"bipd characters\\marine\\troll",
};
#define NUMBER_OF_SHADOWRUN_CONTENT_ROOTS ((short)NUMBEROF(shadowrun_content_roots))

/* its own groups: brought in beside the map's of the same path, and
merged into them */
static unsigned long const shadowrun_content_forced_groups[] =
{
	'srud', 'srwd', 'srac', 'buym', 'm1ed', 'm2ed', 'm3ed', 't1ed', 't2ed', 't3ed', 0
};

enum
{
	/* (a structure's bytes a merge looks at, at most: the largest root,
	srac's) */
	SHADOWRUN_CONTENT_MAXIMUM_ELEMENT = 0x1400,
	SHADOWRUN_CONTENT_MAXIMUM_DEPTH = 8,
};

/* ---------- globals */

static struct
{
	boolean merged;
	long tags_brought;
	long fields_merged;
	/* the names given the 2005 copies (shadowrun_content_merge), let go at
	the next map's load (the table they were in went with its map) */
	char *names[64];
	short name_count;
} shadowrun_content;

/* ---------- private code */

static struct tag_schema_definition const *shadowrun_content_schema(
	unsigned long group_tag)
{
	struct tag_schema_group const *const *list;

	for (list = tag_schema_shadowrun_group_lists; *list; list++)
	{
		struct tag_schema_group const *group;

		for (group = *list; group->group_tag; group++)
		{
			if (group->group_tag == group_tag)
				return group->definition;
		}
	}
	return NULL;
}

/* the bytes of a definition's pointer fields (and its structures'),
marked in covered (offset from base) */
static void shadowrun_content_cover(
	struct tag_schema_definition const *definition,
	long base,
	byte *covered,
	long size,
	short depth)
{
	struct tag_schema_field const *field;

	if (depth > SHADOWRUN_CONTENT_MAXIMUM_DEPTH)
		return;
	for (field = definition->fields; field->type != _tag_schema_terminator; field++)
	{
		long length = 0;

		switch (field->type)
		{
		case _tag_schema_block:
		case _tag_schema_data:
		case _tag_schema_file_data:
		case _tag_schema_reference:
			length = (long)field->size * field->count;
			break;
		case _tag_schema_tag_index:
			length = 4 * field->count;
			break;
		case _tag_schema_struct:
			shadowrun_content_cover(field->definition, base + field->offset, covered, size, (short)(depth + 1));
			break;
		}
		if (length > 0 && base + field->offset >= 0 && base + field->offset + length <= size)
			memset(covered + base + field->offset, 1, (size_t)length);
	}
}

static void shadowrun_content_merge_element(byte *to, byte const *from, struct tag_schema_definition const *definition,
	short depth);

/* (the merge) a definition's pointer fields: a reference the map's tag has
none of, a block or data it has no elements or bytes of, taken from the
2005 copy (whose pointers and indices are already this map's); blocks
both have, element by element */
static void shadowrun_content_merge_fields(
	byte *to,
	byte const *from,
	struct tag_schema_definition const *definition,
	short depth)
{
	struct tag_schema_field const *field;

	if (depth > SHADOWRUN_CONTENT_MAXIMUM_DEPTH)
		return;
	for (field = definition->fields; field->type != _tag_schema_terminator; field++)
	{
		short item;

		for (item = 0; item < field->count; item++)
		{
			long offset = field->offset + (long)item * field->size;
			byte *at = to + offset;
			byte const *source = from + offset;

			switch (field->type)
			{
			case _tag_schema_reference:
			{
				struct tag_reference *mine = (struct tag_reference *)at;
				struct tag_reference const *theirs = (struct tag_reference const *)source;

				if (mine->index == NONE && theirs->index != NONE)
				{
					*mine = *theirs;
					shadowrun_content.fields_merged++;
				}
				break;
			}
			case _tag_schema_tag_index:
				if (*(long *)at == NONE && *(long const *)source != NONE)
				{
					*(long *)at = *(long const *)source;
					shadowrun_content.fields_merged++;
				}
				break;
			case _tag_schema_block:
			{
				struct tag_block *mine = (struct tag_block *)at;
				struct tag_block const *theirs = (struct tag_block const *)source;
				struct tag_schema_definition const *child = field->definition;

				if (mine->count <= 0 && theirs->count > 0)
				{
					*mine = *theirs;
					shadowrun_content.fields_merged++;
				}
				else if (mine->count > 0 && theirs->count > 0 && child->size > 0)
				{
					long index;
					long count = MIN(mine->count, theirs->count);

					for (index = 0; index < count; index++)
					{
						shadowrun_content_merge_element(
							(byte *)xbox_pointer(mine->address) + index * child->size,
							(byte const *)xbox_pointer(theirs->address) + index * child->size,
							child, (short)(depth + 1));
					}
				}
				break;
			}
			case _tag_schema_data:
			{
				struct tag_data *mine = (struct tag_data *)at;
				struct tag_data const *theirs = (struct tag_data const *)source;

				if (mine->size <= 0 && theirs->size > 0)
				{
					*mine = *theirs;
					shadowrun_content.fields_merged++;
				}
				break;
			}
			case _tag_schema_struct:
				shadowrun_content_merge_fields(at, source, field->definition, (short)(depth + 1));
				break;
			}
		}
	}
}

/* an element of a definition: its pointer fields (merge_fields), then each
other 4 bytes of it that are zero in the map's and not in the 2005 copy */
static void shadowrun_content_merge_element(
	byte *to,
	byte const *from,
	struct tag_schema_definition const *definition,
	short depth)
{
	static byte covered[SHADOWRUN_CONTENT_MAXIMUM_DEPTH + 1][SHADOWRUN_CONTENT_MAXIMUM_ELEMENT];
	long size = definition->size;
	long offset;

	if (depth > SHADOWRUN_CONTENT_MAXIMUM_DEPTH || size <= 0 || size > SHADOWRUN_CONTENT_MAXIMUM_ELEMENT)
		return;
	shadowrun_content_merge_fields(to, from, definition, depth);
	memset(covered[depth], 0, (size_t)size);
	shadowrun_content_cover(definition, 0, covered[depth], size, 0);
	for (offset = 0; offset + 4 <= size; offset += 4)
	{
		unsigned long mine;
		unsigned long theirs;

		if (covered[depth][offset] || covered[depth][offset + 3])
			continue;
		memcpy(&mine, to + offset, 4);
		memcpy(&theirs, from + offset, 4);
		if (!mine && theirs)
		{
			memcpy(to + offset, &theirs, 4);
			shadowrun_content.fields_merged++;
		}
	}
}

/* each Shadowrun tag brought in whose path the map has: merged into the
map's, and renamed (its path with "2005\" before it) so that looking its
path up finds the map's alone */
static long shadowrun_content_merge(
	long first_brought)
{
	struct cache_file_tag_instance *instances;
	long count;
	long index;
	long merged = 0;

	instances = cache_files_tag_instances(&count);
	for (index = first_brought; instances && index < count; index++)
	{
		struct cache_file_tag_instance *instance = &instances[index];
		unsigned long group_tag = (unsigned long)instance->group_tag;
		struct tag_schema_definition const *definition;
		char const *name = xbox_pointer(instance->name);
		unsigned long const *forced;
		long own;

		for (forced = shadowrun_content_forced_groups; *forced && *forced != group_tag; forced++)
			;
		if (!*forced || !name)
			continue;
		own = tag_loaded((long)group_tag, name);
		if (own == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(own) >= first_brought)
			continue;
		definition = shadowrun_content_schema(group_tag);
		if (!definition)
			continue;
		shadowrun_content_merge_element(tag_get((long)group_tag, own), xbox_pointer(instance->base_address),
			definition, 0);
		{
			size_t length = strlen(name) + 6;
			char *renamed = malloc(length);

			if (renamed && shadowrun_content.name_count < (short)NUMBEROF(shadowrun_content.names))
			{
				shadowrun_content.names[shadowrun_content.name_count++] = renamed;
				snprintf(renamed, length, "2005\\%s", name);
				instance->name = XBOX_ADDRESS(renamed);
			}
			else
			{
				free(renamed);
			}
		}
		merged++;
	}
	return merged;
}

/* The Artifact (the 2005 build's campaign map) has no multiplayer
globals and no flag weapon to be its artifact: the 2004 build's (its
weapons\flag\flag, from an arena of either the 2004 build or Punny88's
R6) is brought in with all it reaches, for shadowrun_layouts.c to name in
the globals it gives the map in a Shadowrun game */
static char const *const shadowrun_content_artifact_roots[] =
{
	"weap weapons\\flag\\flag",
};

static void shadowrun_content_artifact(
	char const *scenario_name)
{
	static char const *const sources[] = { "carousel", "beavercreek", "longest" };
	char why[160];
	short source;

	if (!strstr(scenario_name, "missionlet") || tag_loaded(0x77656170 /* 'weap' */, "weapons\\flag\\flag") != NONE)
		return;
	for (source = 0; source < (short)NUMBEROF(sources); source++)
	{
		if (!forge_ai_tags_map_readable(sources[source]))
			continue;
		if (forge_ai_tags_import_pack(sources[source], shadowrun_content_artifact_roots,
			(short)NUMBEROF(shadowrun_content_artifact_roots), NULL, why, sizeof(why)) > 0)
		{
			shadowrun_mode_log("content: %s: the artifact (weapons\\flag\\flag) brought in from %s.map",
				scenario_name, sources[source]);
			return;
		}
		shadowrun_mode_log("content: the artifact could not be brought in from %s.map: %s", sources[source], why);
	}
	shadowrun_mode_log("content: %s: no 2004 arena to bring the artifact from", scenario_name);
}

/* ---------- public code */

void shadowrun_content_tags_loaded(
	char const *scenario_name)
{
	char const *setting = getenv("HALO_SHADOWRUN_CONTENT");
	char why[160];
	long before;
	long after;
	long found;
	long merged;
	short name;

	for (name = 0; name < shadowrun_content.name_count; name++)
		free(shadowrun_content.names[name]);
	csmemset(&shadowrun_content, 0, sizeof(shadowrun_content));
	if (!shadowrun_mode_active() || strstr(scenario_name, "levels\\ui\\"))
		return;
	if (shadowrun_mode_open_map_2005())
	{
		shadowrun_content_artifact(scenario_name);
		return;
	}
	if (setting && !strcmp(setting, "2004"))
	{
		shadowrun_mode_log("content: %s keeps the 2004 build's alone (HALO_SHADOWRUN_CONTENT=2004)", scenario_name);
		return;
	}
	if (!forge_ai_tags_map_readable(SHADOWRUN_CONTENT_MAP))
	{
		shadowrun_mode_log("content: no %s.map of the 2005 build in the s pack: %s keeps the 2004 build's alone",
			SHADOWRUN_CONTENT_MAP, scenario_name);
		return;
	}
	cache_files_tag_instances(&before);
	found = forge_ai_tags_import_pack(SHADOWRUN_CONTENT_MAP, shadowrun_content_roots, NUMBER_OF_SHADOWRUN_CONTENT_ROOTS,
		shadowrun_content_forced_groups, why, sizeof(why));
	if (found <= 0)
	{
		shadowrun_mode_log("content: the 2005 build's could not be brought into %s: %s", scenario_name, why);
		return;
	}
	cache_files_tag_instances(&after);
	merged = shadowrun_content_merge(before);
	shadowrun_content.merged = TRUE;
	shadowrun_content.tags_brought = after - before;
	shadowrun_mode_log("content: %s: %ld of %d of the 2005 build's roots, %ld tags brought in; %ld of its Shadowrun tags "
		"merged into the map's (%ld fields)", scenario_name, found, NUMBER_OF_SHADOWRUN_CONTENT_ROOTS,
		shadowrun_content.tags_brought, merged, shadowrun_content.fields_merged);
}

boolean shadowrun_content_2005(
	void)
{
	return shadowrun_mode_open_map_2005() || shadowrun_content.merged;
}

#else

/* (the builds without Forge's tag import: the 2005 maps' own alone) */
boolean shadowrun_content_2005(
	void)
{
	return shadowrun_mode_open_map_2005();
}

#endif
