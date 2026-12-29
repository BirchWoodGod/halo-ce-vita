/*
SHADOWRUN_CONTENT.C

The Shadowrun prototype as one game, in Shadowrun mode: as a 2004 arena
loads, the newer builds' content is brought in (forge_ai_tags_import_pack:
each tag with every tag it reaches, read from that map's file, its
pointers and tag indices made this map's) from RNA Yard R6's map (its
carousel.map, read as carousel_r6: every tag of the 2005 build's
missionlet.map as missionlet has it, and R6's globals), else from the 2005
build's missionlet.map: the 2005 weapons, items and characters the arena
has none of, and the newer version of each of its own tags of the groups
that hold how the game plays (globals, weapons, items, bipeds,
projectiles, damage, and the Shadowrun groups).

Each newer copy is brought in beside the map's tag of the same path and
merged into it, field by field through the tag schemas
(tag_schema_shadowrun.c and Halo's): where only one build has a value (a
reference, a block's elements, data, a number that is not zero), it;
where both have one and they differ, a clash, played as the version
setting says (shadowrun_mode_version): the complete game takes the newer
build's (R6 over 2005 over 2004) but where shadowrun_content_choices says
the 2004 build's is the finished one; 2005 and r6 take the newer build's
always; 2004 merges nothing. HALO_SHADOWRUN_CLASHES=1 logs each clash (the
clash list). Nothing of the 2004 build the newer ones lack is dropped. The
addresses of blocks no schema knows (the Shadowrun builds' own, in Halo's
padding) stay the map's.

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
#include "../../../../linux/game/tag_schema.h"
#include "../../../../linux/game/forge_ai_tags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HALO_CONSOLE_NO_FORGE

void *cache_files_tag_instances(long *count);
boolean network_game_distributed_client(void);

/* ---------- constants */

/* the newer builds' map content is read from: RNA Yard R6's (carousel_r6,
xbox_files.c's name for its carousel.map), which has every tag of the
2005 build's missionlet.map as missionlet has it, and R6's globals (its
weapons' and powerups' lists, its multiplayer information); else the 2005
build's missionlet.map */
static char const *const shadowrun_content_maps[] = { "carousel_r6", "missionlet" };

/* what is brought in (each "<group> <path>"): the unit data every player
has (2005's, for its additions; its Rifle with it), the weapons the 2005
build's characters carry, its new items, and its characters' bipeds. Each
of the map's own tags of shadowrun_content_root_groups is brought in too,
for the newer builds' version of it */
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

/* the map's own tags of these groups are roots too */
static unsigned long const shadowrun_content_root_groups[] =
{
	'matg', 'weap', 'eqip', 'bipd', 0
};

/* the groups whose newer copies are brought in beside the map's of the
same path and merged into them: the Shadowrun groups, and Halo's that hold
how the game plays (globals, weapons, items, bipeds, projectiles, damage) */
static unsigned long const shadowrun_content_forced_groups[] =
{
	'srud', 'srwd', 'srac', 'buym', 'm1ed', 'm2ed', 'm3ed', 't1ed', 't2ed', 't3ed',
	'matg', 'weap', 'eqip', 'bipd', 'proj', 'jpt!', 0
};

enum
{
	/* (a structure's bytes a merge looks at, at most: the largest root,
	srac's) */
	SHADOWRUN_CONTENT_MAXIMUM_ELEMENT = 0x1400,
	SHADOWRUN_CONTENT_MAXIMUM_DEPTH = 8,
	/* (forge_ai_tags_import_pack's roots a call) */
	SHADOWRUN_CONTENT_ROOTS_A_CALL = 16,
	SHADOWRUN_CONTENT_MAXIMUM_ROOTS = 128,
	SHADOWRUN_CONTENT_LOCATION = 96,
};

/* (a word that is an address in the tag cache, 0x80000000 and up: Xbox
addresses as the tags hold them) */
#define SHADOWRUN_CONTENT_ADDRESS(value) ((value) >= 0x80000000UL && (value) < 0x84000000UL)

/* ---------- the clashes' winners */

/* Where both the map's (the 2004 build's) and the newer builds' version of
a field have a value and they differ, the newer one's is taken (R6 over
2005 over 2004), but for the fields here: each the 2004 build's, as its
version is the finished one (the newer is a placeholder or unwired). A
field is named as the clash list names it (shadowrun_content_report):
its group, its tag's path ("*" any) and its place in the tag ("0x2c0", a
block's element "0x308[0]+0x4"; "*" anywhere in the tag). A field that is
zero in the newer build's keeps the 2004 build's always: nothing of 2004 the
newer builds lack is dropped. */
enum
{
	_shadowrun_content_newest = 0,
	_shadowrun_content_2004,
};

struct shadowrun_content_choice
{
	unsigned long group;
	char const *path;
	char const *field;
	short winner;
};

static struct shadowrun_content_choice const shadowrun_content_choices[] =
{
	/* RNA Yard R6's stand-ins, where the 2005 build has none: its artifact
	is the katana renamed, its globals' cheat lists and Oddball's ball the
	flechette and the health pack over and over */
	{ 'weap', "weapons\\flag\\flag", "*", _shadowrun_content_2004 },
	{ 'matg', "globals\\globals", "0x14c*", _shadowrun_content_2004 },
	{ 'matg', "globals\\globals", "0x158*", _shadowrun_content_2004 },
	{ 'matg', "globals\\globals", "0x164[0]+0x4c", _shadowrun_content_2004 },
	/* the unit data's prices the 2005 build set out of reach (99999, 9999:
	not sold there) for what plays here: Razorclaws, Enhanced Vision's
	neighbours Gecko, Zoom, Hologram and Hearing, 0x580's tech, and Summon
	Elemental */
	{ 'srud', "shadowrunstuff\\generic_unit", "0x50c", _shadowrun_content_2004 },
	{ 'srud', "shadowrunstuff\\generic_unit", "0x514", _shadowrun_content_2004 },
	{ 'srud', "shadowrunstuff\\generic_unit", "0x520", _shadowrun_content_2004 },
	{ 'srud', "shadowrunstuff\\generic_unit", "0x574", _shadowrun_content_2004 },
	{ 'srud', "shadowrunstuff\\generic_unit", "0x578", _shadowrun_content_2004 },
	{ 'srud', "shadowrunstuff\\generic_unit", "0x57c", _shadowrun_content_2004 },
	{ 'srud', "shadowrunstuff\\generic_unit", "0x580", _shadowrun_content_2004 },
	{ 0, NULL, NULL, _shadowrun_content_newest }
};

/* ---------- globals */

static struct
{
	boolean merged;
	boolean report;
	/* (a 2004 map loaded: version is the one it was merged as) */
	boolean loaded;
	short version;
	char const *source;
	long tags_brought;
	long fields_filled;
	long clashes;
	long kept_2004;
	long unknown_pointers;
	long first_brought;
	/* (the merge's tag) */
	unsigned long group;
	char const *path;
	/* the names given the newer copies (shadowrun_content_merge), let go at
	the next map's load (the table they were in went with its map) */
	char **names;
	long name_count;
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

static boolean shadowrun_content_forced(
	unsigned long group_tag)
{
	unsigned long const *forced;

	for (forced = shadowrun_content_forced_groups; *forced; forced++)
	{
		if (*forced == group_tag)
			return TRUE;
	}
	return FALSE;
}

static void shadowrun_content_group_name(
	unsigned long group_tag,
	char name[5])
{
	name[0] = (char)(group_tag >> 24);
	name[1] = (char)(group_tag >> 16);
	name[2] = (char)(group_tag >> 8);
	name[3] = (char)group_tag;
	name[4] = 0;
}

/* who wins a clash at a field (location) of the tag being merged */
static short shadowrun_content_winner(
	char const *location)
{
	struct shadowrun_content_choice const *choice;

	/* (one build as it shipped: its own version of each, the newer build's
	here, as the 2004 build's maps are merged with nothing) */
	if (shadowrun_content.version != _shadowrun_version_complete)
		return _shadowrun_content_newest;
	for (choice = shadowrun_content_choices; choice->group; choice++)
	{
		if (choice->group == shadowrun_content.group &&
			(!strcmp(choice->path, "*") || !csstrcasecmp(choice->path, shadowrun_content.path)) &&
			(!strcmp(choice->field, location) || (choice->field[0] && choice->field[strlen(choice->field) - 1] == '*' &&
				!strncmp(choice->field, location, strlen(choice->field) - 1))))
		{
			return choice->winner;
		}
	}
	return _shadowrun_content_newest;
}

/* a clash, counted, logged (HALO_SHADOWRUN_CLASHES=1: the clash list's
lines), and its winner: TRUE the newer build's */
static boolean shadowrun_content_clash(
	char const *location,
	char const *kind,
	char const *mine,
	char const *theirs)
{
	short winner = shadowrun_content_winner(location);
	char group[5];

	shadowrun_content.clashes++;
	if (winner == _shadowrun_content_2004)
		shadowrun_content.kept_2004++;
	if (shadowrun_content.report)
	{
		shadowrun_content_group_name(shadowrun_content.group, group);
		shadowrun_mode_log("clash|%s|%s|%s|%s|%s|%s|%s", group, shadowrun_content.path, location, kind, mine, theirs,
			winner == _shadowrun_content_2004 ? "2004" : "newest");
	}
	return winner == _shadowrun_content_newest;
}

/* a tag's name by its index ("" none) */
static char const *shadowrun_content_tag_name(
	long index)
{
	struct cache_file_tag_instance *instances;
	long count;
	long absolute;
	char const *name;

	if (index == NONE)
		return "";
	instances = cache_files_tag_instances(&count);
	absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(index);
	if (!instances || absolute < 0 || absolute >= count)
		return "?";
	name = xbox_pointer(instances[absolute].name);
	return name ? name : "?";
}

/* the tag a reference of a newer copy names, as the map has it: a newer
copy of a forced group whose path the map has, the map's own (which it is
merged into); any other the same */
static long shadowrun_content_target(
	long index)
{
	struct cache_file_tag_instance *instances;
	long count;
	long absolute;
	long own;
	char const *name;

	if (index == NONE)
		return NONE;
	instances = cache_files_tag_instances(&count);
	absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(index);
	if (!instances || absolute < shadowrun_content.first_brought || absolute >= count ||
		!shadowrun_content_forced((unsigned long)instances[absolute].group_tag))
	{
		return index;
	}
	name = xbox_pointer(instances[absolute].name);
	/* (a copy renamed already: its path after "2005\") */
	if (name && !strncmp(name, "2005\\", 5))
		name += 5;
	/* (the map's own, else the first copy brought in of that path: each
	call of the import brings its own copies) */
	own = tag_loaded(instances[absolute].group_tag, name);
	return own != NONE ? own : index;
}

/* whether a number is a loaded tag's index */
static boolean shadowrun_content_is_tag_index(
	unsigned long value)
{
	struct cache_file_tag_instance *instances;
	long count;
	long absolute = (long)(value & 0xFFFF);

	if (value == (unsigned long)NONE || !(value & 0xFFFF0000UL))
		return FALSE;
	instances = cache_files_tag_instances(&count);
	return instances && absolute < count && (unsigned long)instances[absolute].tag_index == value;
}

/* the bytes of a definition's pointer fields (and its structures'),
strings and runtime values, marked in covered (offset from base): what the
word by word merge leaves to the fields' own */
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
		case _tag_schema_string:
		case _tag_schema_reset:
			length = (long)field->size * field->count;
			break;
		case _tag_schema_tag_index:
			length = 4 * field->count;
			break;
		case _tag_schema_struct:
		{
			short item;

			for (item = 0; item < field->count; item++)
			{
				shadowrun_content_cover(field->definition, base + field->offset + (long)item * field->size, covered,
					size, (short)(depth + 1));
			}
			break;
		}
		}
		if (length > 0 && base + field->offset >= 0 && base + field->offset + length <= size)
			memset(covered + base + field->offset, 1, (size_t)length);
	}
}

static void shadowrun_content_merge_element(byte *out, byte const *mine, byte const *theirs,
	struct tag_schema_definition const *definition, short depth, char const *location);

/* (the merge) a definition's pointer fields, from the map's tag (mine) and
the newer copy (theirs, whose pointers and indices are already this map's)
into out (one of them): where only one has a reference, a block's elements
or data, it; where both have and they differ, the clash's winner; blocks
both have, element by element. base: the definition's offset in the
element (the fields' places) */
static void shadowrun_content_merge_fields(
	byte *out,
	byte const *mine,
	byte const *theirs,
	struct tag_schema_definition const *definition,
	long base,
	short depth,
	char const *location)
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
			byte *at = out + offset;
			byte const *my = mine + offset;
			byte const *their = theirs + offset;
			char here[SHADOWRUN_CONTENT_LOCATION];

			snprintf(here, sizeof(here), "%s%s0x%lx", location, location[0] ? "+" : "", base + offset);
			switch (field->type)
			{
			case _tag_schema_reference:
			case _tag_schema_tag_index:
			{
				boolean reference = field->type == _tag_schema_reference;
				long my_index = reference ? ((struct tag_reference const *)my)->index : *(long const *)my;
				long their_index = shadowrun_content_target(
					reference ? ((struct tag_reference const *)their)->index : *(long const *)their);
				long result = my_index;

				/* (a tag whose name the newer map lost - RNA Yard R6 has some,
				tag_validate.c empties a name in a tag's data - is no value: it
				can't be matched to the map's) */
				if (their_index == NONE || their_index == my_index || !shadowrun_content_tag_name(their_index)[0])
					break;
				if (my_index == NONE)
				{
					result = their_index;
					shadowrun_content.fields_filled++;
				}
				else if (shadowrun_content_clash(here, reference ? "reference" : "tag index",
					shadowrun_content_tag_name(my_index), shadowrun_content_tag_name(their_index)))
				{
					result = their_index;
				}
				if (reference)
				{
					struct tag_reference value = *(struct tag_reference const *)(result == my_index ? my : their);

					value.index = result;
					*(struct tag_reference *)at = value;
				}
				else
				{
					*(long *)at = result;
				}
				break;
			}
			case _tag_schema_block:
			{
				struct tag_block my_block = *(struct tag_block const *)my;
				struct tag_block their_block = *(struct tag_block const *)their;
				struct tag_schema_definition const *child = field->definition;
				long index;
				long count;
				byte *into;
				boolean take_theirs = FALSE;
				char counts[2][16];

				if (their_block.count <= 0)
					break;
				if (my_block.count <= 0)
				{
					*(struct tag_block *)at = their_block;
					shadowrun_content.fields_filled++;
					break;
				}
				if (child->size <= 0)
					break;
				if (their_block.count != my_block.count)
				{
					snprintf(counts[0], sizeof(counts[0]), "%ld", (long)my_block.count);
					snprintf(counts[1], sizeof(counts[1]), "%ld", (long)their_block.count);
					/* (more elements in the newer build's: its block, with the
					2004 build's elements merged in) */
					take_theirs = shadowrun_content_clash(here, "elements", counts[0], counts[1]) &&
						their_block.count > my_block.count;
				}
				count = MIN(my_block.count, their_block.count);
				into = (byte *)xbox_pointer(take_theirs ? their_block.address : my_block.address);
				for (index = 0; index < count; index++)
				{
					char element[SHADOWRUN_CONTENT_LOCATION];

					snprintf(element, sizeof(element), "%s[%ld]", here, index);
					shadowrun_content_merge_element(into + index * child->size,
						(byte const *)xbox_pointer(my_block.address) + index * child->size,
						(byte const *)xbox_pointer(their_block.address) + index * child->size,
						child, (short)(depth + 1), element);
				}
				*(struct tag_block *)at = take_theirs ? their_block : my_block;
				break;
			}
			case _tag_schema_data:
			case _tag_schema_file_data:
			{
				struct tag_data const *my_data = (struct tag_data const *)my;
				struct tag_data const *their_data = (struct tag_data const *)their;
				char sizes[2][16];

				if (their_data->size <= 0)
					break;
				if (my_data->size <= 0)
				{
					*(struct tag_data *)at = *their_data;
					shadowrun_content.fields_filled++;
					break;
				}
				if (field->type == _tag_schema_data && my_data->size == their_data->size &&
					!memcmp(xbox_pointer(my_data->address), xbox_pointer(their_data->address), (size_t)my_data->size))
				{
					break;
				}
				if (field->type == _tag_schema_file_data && my_data->size == their_data->size)
					break;
				snprintf(sizes[0], sizeof(sizes[0]), "%ld bytes", (long)my_data->size);
				snprintf(sizes[1], sizeof(sizes[1]), "%ld bytes", (long)their_data->size);
				*(struct tag_data *)at = shadowrun_content_clash(here, "data", sizes[0], sizes[1]) ? *their_data : *my_data;
				break;
			}
			case _tag_schema_string:
			{
				char my_text[64], their_text[64];
				long length = MIN((long)field->size, (long)sizeof(my_text) - 1);

				memcpy(my_text, my, (size_t)length);
				my_text[length] = 0;
				memcpy(their_text, their, (size_t)length);
				their_text[length] = 0;
				if (!their_text[0] || !strcmp(my_text, their_text))
					break;
				if (!my_text[0])
					shadowrun_content.fields_filled++;
				else if (!shadowrun_content_clash(here, "string", my_text, their_text))
				{
					memmove(at, my, (size_t)field->size);
					break;
				}
				memmove(at, their, (size_t)field->size);
				break;
			}
			case _tag_schema_struct:
				shadowrun_content_merge_fields(at, my, their, field->definition, base + offset, (short)(depth + 1),
					location);
				break;
			}
		}
	}
}

/* an element of a definition: its pointer fields (merge_fields), then each
other 4 bytes of it: the newer build's where it has a value (the clash's
winner where the map's has another), else the map's */
static void shadowrun_content_merge_element(
	byte *out,
	byte const *mine,
	byte const *theirs,
	struct tag_schema_definition const *definition,
	short depth,
	char const *location)
{
	static byte covered[SHADOWRUN_CONTENT_MAXIMUM_DEPTH + 1][SHADOWRUN_CONTENT_MAXIMUM_ELEMENT];
	long size = definition->size;
	long offset;

	if (depth > SHADOWRUN_CONTENT_MAXIMUM_DEPTH || size <= 0 || size > SHADOWRUN_CONTENT_MAXIMUM_ELEMENT ||
		mine == theirs)
	{
		return;
	}
	shadowrun_content_merge_fields(out, mine, theirs, definition, 0, depth, location);
	memset(covered[depth], 0, (size_t)size);
	shadowrun_content_cover(definition, 0, covered[depth], size, 0);
	/* (a block or data the schema does not know - the Shadowrun builds' own
	in Halo's padding, the globals' Shadowrun element at 0xEC - whose
	address is a number to it: its address, count and size the map's, as
	the newer copy's bytes there were never kept) */
	for (offset = 0; offset + 4 <= size; offset += 4)
	{
		unsigned long my_value;
		unsigned long their_value;

		if (covered[depth][offset] || covered[depth][offset + 3])
			continue;
		memcpy(&my_value, mine + offset, 4);
		memcpy(&their_value, theirs + offset, 4);
		if (SHADOWRUN_CONTENT_ADDRESS(my_value) || SHADOWRUN_CONTENT_ADDRESS(their_value))
		{
			long from = MAX(0L, offset - 12);

			memset(covered[depth] + from, 1, (size_t)(offset + 4 - from));
			if (my_value != their_value)
				shadowrun_content.unknown_pointers++;
		}
	}
	for (offset = 0; offset + 4 <= size; offset += 4)
	{
		unsigned long my_value;
		unsigned long their_value;
		unsigned long value;

		if (covered[depth][offset] || covered[depth][offset + 3])
			continue;
		memcpy(&my_value, mine + offset, 4);
		memcpy(&their_value, theirs + offset, 4);
		value = my_value;
		/* (a tag index the schema does not list: as a tag index field) */
		if (shadowrun_content_is_tag_index(my_value) || shadowrun_content_is_tag_index(their_value))
		{
			long target = shadowrun_content_is_tag_index(their_value) ?
				shadowrun_content_target((long)their_value) : NONE;

			if (target != NONE && (unsigned long)target != my_value)
			{
				char here[SHADOWRUN_CONTENT_LOCATION];

				snprintf(here, sizeof(here), "%s%s0x%lx", location, location[0] ? "+" : "", offset);
				if (!shadowrun_content_is_tag_index(my_value) || my_value == (unsigned long)NONE)
				{
					value = (unsigned long)target;
					shadowrun_content.fields_filled++;
				}
				else if (shadowrun_content_clash(here, "tag index", shadowrun_content_tag_name((long)my_value),
					shadowrun_content_tag_name(target)))
				{
					value = (unsigned long)target;
				}
			}
			memcpy(out + offset, &value, 4);
			continue;
		}
		if (their_value && their_value != my_value)
		{
			if (!my_value)
			{
				value = their_value;
				shadowrun_content.fields_filled++;
			}
			else
			{
				char here[SHADOWRUN_CONTENT_LOCATION], my_text[16], their_text[16];

				snprintf(here, sizeof(here), "%s%s0x%lx", location, location[0] ? "+" : "", offset);
				snprintf(my_text, sizeof(my_text), "%08lx", my_value);
				snprintf(their_text, sizeof(their_text), "%08lx", their_value);
				if (shadowrun_content_clash(here, "word", my_text, their_text))
					value = their_value;
			}
		}
		memcpy(out + offset, &value, 4);
	}
}

/* (after the merge) a definition's references and tag indices that name a
newer copy merged into the map's tag: the map's */
static void shadowrun_content_point_at_merged(
	byte *element,
	struct tag_schema_definition const *definition,
	short depth)
{
	struct tag_schema_field const *field;

	if (depth > SHADOWRUN_CONTENT_MAXIMUM_DEPTH || !element)
		return;
	for (field = definition->fields; field->type != _tag_schema_terminator; field++)
	{
		short item;

		for (item = 0; item < field->count; item++)
		{
			byte *at = element + field->offset + (long)item * field->size;

			switch (field->type)
			{
			case _tag_schema_reference:
				((struct tag_reference *)at)->index = shadowrun_content_target(((struct tag_reference *)at)->index);
				break;
			case _tag_schema_tag_index:
				*(long *)at = shadowrun_content_target(*(long *)at);
				break;
			case _tag_schema_block:
			{
				struct tag_block *block = (struct tag_block *)at;
				struct tag_schema_definition const *child = field->definition;
				long index;

				if (child && child->size > 0 && block->count > 0)
				{
					for (index = 0; index < block->count; index++)
					{
						shadowrun_content_point_at_merged((byte *)xbox_pointer(block->address) + index * child->size,
							child, (short)(depth + 1));
					}
				}
				break;
			}
			case _tag_schema_struct:
				shadowrun_content_point_at_merged(at, field->definition, (short)(depth + 1));
				break;
			}
		}
	}
}

/* each newer copy brought in of a forced group whose path the map has:
merged into the map's; then every reference to such a copy (in the tags
brought in and in the map's merged tags) made the map's; then the copies
renamed (their path with "2005\" before it) so that looking a path up
finds the map's alone. How many were merged */
static long shadowrun_content_merge(
	long first_brought)
{
	struct cache_file_tag_instance *instances;
	long count;
	long index;
	long merged = 0;
	long *own_of;

	instances = cache_files_tag_instances(&count);
	if (!instances || count <= first_brought)
		return 0;
	shadowrun_content.first_brought = first_brought;
	own_of = malloc(sizeof(long) * (size_t)(count - first_brought));
	if (!own_of)
		return 0;
	for (index = first_brought; index < count; index++)
	{
		struct cache_file_tag_instance *instance = &instances[index];
		unsigned long group_tag = (unsigned long)instance->group_tag;
		struct tag_schema_definition const *definition;
		char const *name = xbox_pointer(instance->name);
		long own;

		own_of[index - first_brought] = NONE;
		if (!shadowrun_content_forced(group_tag) || !name)
			continue;
		own = tag_loaded((long)group_tag, name);
		if (own == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(own) >= first_brought)
			continue;
		definition = shadowrun_content_schema(group_tag);
		if (!definition)
			continue;
		own_of[index - first_brought] = own;
		shadowrun_content.group = group_tag;
		shadowrun_content.path = name;
		shadowrun_content_merge_element(tag_get((long)group_tag, own), tag_get((long)group_tag, own),
			xbox_pointer(instance->base_address), definition, 0, "");
		merged++;
	}
	/* (references to the copies: the map's merged tags) */
	for (index = first_brought; index < count; index++)
	{
		struct cache_file_tag_instance *instance = &instances[index];
		struct tag_schema_definition const *definition = shadowrun_content_schema((unsigned long)instance->group_tag);

		if (!definition)
			continue;
		shadowrun_content_point_at_merged(xbox_pointer(instance->base_address), definition, 0);
		if (own_of[index - first_brought] != NONE)
		{
			shadowrun_content_point_at_merged(tag_get(instance->group_tag, own_of[index - first_brought]), definition,
				0);
		}
	}
	/* (the copies renamed) */
	/* (by the game's malloc, as its free at the next map takes it: calloc is
	not the game's, and its block has no header for that free) */
	shadowrun_content.names = malloc(((size_t)merged + 1) * sizeof(char *));
	if (shadowrun_content.names)
		csmemset(shadowrun_content.names, 0, ((size_t)merged + 1) * sizeof(char *));
	for (index = first_brought; index < count && shadowrun_content.names; index++)
	{
		struct cache_file_tag_instance *instance = &instances[index];
		char const *name = xbox_pointer(instance->name);
		size_t length;
		char *renamed;

		if (own_of[index - first_brought] == NONE || !name || shadowrun_content.name_count >= merged)
			continue;
		length = strlen(name) + 6;
		renamed = malloc(length);
		if (!renamed)
			continue;
		snprintf(renamed, length, "2005\\%s", name);
		shadowrun_content.names[shadowrun_content.name_count++] = renamed;
		instance->name = XBOX_ADDRESS(renamed);
	}
	free(own_of);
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
	/* (the 2004 build's flag first: R6's is a stand-in made of the katana,
	the clash list's "most finished" call) */
	static char const *const sources[] = { "carousel", "beavercreek", "longest", "carousel_r6" };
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

/* the newer builds' menus with the 2004 build's logo: FASA blanked the
main menu's logo in the 2005 build (ui\\shell\\main_menu\\halo_logo, every
block of it clear), and R6 kept it so; the 2004 build's, read from its
ui.map (as ui_2004, xbox_files.c) at each load of the menus, is put in
the logo widget's place. As shipped (version 2005 or r6) it stays blank;
without the 2004 build's menus, nothing */
static void shadowrun_content_menus_logo(
	char const *scenario_name)
{
	static char const *const roots[] = { "bitm ui\\shell\\main_menu\\halo_logo" };
	static unsigned long const forced[] = { 'bitm', 0 };
	char const *config_string(char const *name);
	char const *menus = config_string("shadowrun.menus");
	char const *build = getenv("HALO_SHADOWRUN_BUILD");
	short version = shadowrun_mode_version();
	struct cache_file_tag_instance *instances;
	long widget = tag_loaded('DeLa', "ui\\shell\\main_menu\\halo_logo");
	long own = tag_loaded('bitm', "ui\\shell\\main_menu\\halo_logo");
	long before;
	long count;
	long index;
	long brought = NONE;
	char why[160];
	byte *data;

	if (!strstr(scenario_name, "levels\\ui\\") || (build && build[0]) || !menus || !_stricmp(menus, "2004") ||
		version == _shadowrun_version_2005 || version == _shadowrun_version_r6 || widget == NONE || own == NONE ||
		!forge_ai_tags_map_readable("ui_2004"))
	{
		return;
	}
	instances = cache_files_tag_instances(&before);
	if (forge_ai_tags_import_pack("ui_2004", roots, 1, forced, why, sizeof(why)) <= 0)
	{
		shadowrun_mode_log("content: the 2004 build's logo could not be brought in: %s", why);
		return;
	}
	instances = cache_files_tag_instances(&count);
	for (index = before; instances && index < count && brought == NONE; index++)
	{
		char const *name = xbox_pointer(instances[index].name);

		if ((unsigned long)instances[index].group_tag == 'bitm' && name &&
			!_stricmp(name, "ui\\shell\\main_menu\\halo_logo"))
		{
			brought = instances[index].tag_index;
		}
	}
	data = (byte *)tag_get('DeLa', widget);
	if (brought == NONE || !data)
		return;
	/* (the widget's background bitmap: its reference's tag index) */
	for (index = 0; index < 0x80; index += 4)
	{
		long value;

		memcpy(&value, data + index, 4);
		if (value == own)
		{
			memcpy(data + index, &brought, 4);
			shadowrun_mode_log("content: the main menu's logo is the 2004 build's (menus %s)", menus);
			return;
		}
	}
}

/* ---------- the check: the loaded map's tags, hashed (HALO_SHADOWRUN_DUMP)

"tags": a line a tag, "srtag|<group>|<path>|<hash>", and one for the map,
"srmap|<scenario>|<tags>|<hash>|<shared>" (shared: the tags the map has once
the merge is done, which every machine has alike; a unit of this machine's
own adds any after them, as the desktop's menus do); "fields:<text>": with them a line a field
of each tag whose path holds the text, "srfield|<group>|<path>|<place>|<value>".
A tag is hashed through its schema as the merge reads it: references and
tag indices by the named tag's group and path, blocks by their elements,
data by its bytes, other words by their value (an address in the tag cache
as "address", where it is: the platforms' tag caches differ). Two machines
that loaded a map as one game write the same lines:
tools/shadowrun_dump_compare.py compares two debug.txt files. */

/* (the map's tags once the merge is done: those every machine has alike;
any after them a unit of this machine's own added, for the check) */
static long shadowrun_content_shared_tags;

struct shadowrun_content_dump
{
	unsigned long hash;
	char const *group;
	char const *path;
	boolean fields;
};

static void shadowrun_content_dump_add(
	struct shadowrun_content_dump *dump,
	char const *location,
	char const *value)
{
	unsigned char const *at;

	for (at = (unsigned char const *)location; *at; at++)
		dump->hash = (dump->hash ^ *at) * 16777619UL & 0xFFFFFFFFUL;
	dump->hash = (dump->hash ^ '=') * 16777619UL & 0xFFFFFFFFUL;
	for (at = (unsigned char const *)value; *at; at++)
		dump->hash = (dump->hash ^ *at) * 16777619UL & 0xFFFFFFFFUL;
	dump->hash = (dump->hash ^ '\n') * 16777619UL & 0xFFFFFFFFUL;
	if (dump->fields)
		shadowrun_mode_log("srfield|%s|%s|%s|%s", dump->group, dump->path, location, value);
}

static void shadowrun_content_dump_tag_named(
	long index,
	char *text,
	size_t size)
{
	struct cache_file_tag_instance *instances;
	long count;
	long absolute;
	char group[5];

	instances = cache_files_tag_instances(&count);
	absolute = index == NONE ? NONE : DATUM_INDEX_TO_ABSOLUTE_INDEX(index);
	if (index == NONE)
		snprintf(text, size, "none");
	else if (!instances || absolute < 0 || absolute >= count)
		snprintf(text, size, "?%08lx", (unsigned long)index);
	else
	{
		shadowrun_content_group_name((unsigned long)instances[absolute].group_tag, group);
		snprintf(text, size, "%s:%s", group, shadowrun_content_tag_name(index));
	}
}

static void shadowrun_content_dump_element(struct shadowrun_content_dump *dump, byte const *element,
	struct tag_schema_definition const *definition, short depth, char const *location);

static void shadowrun_content_dump_fields(
	struct shadowrun_content_dump *dump,
	byte const *element,
	struct tag_schema_definition const *definition,
	long base,
	short depth,
	char const *location)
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
			byte const *at = element + offset;
			char here[SHADOWRUN_CONTENT_LOCATION];
			char value[300];

			snprintf(here, sizeof(here), "%s%s0x%lx", location, location[0] ? "+" : "", base + offset);
			switch (field->type)
			{
			case _tag_schema_reference:
				shadowrun_content_dump_tag_named(((struct tag_reference const *)at)->index, value, sizeof(value));
				shadowrun_content_dump_add(dump, here, value);
				break;
			case _tag_schema_tag_index:
				shadowrun_content_dump_tag_named(*(long const *)at, value, sizeof(value));
				shadowrun_content_dump_add(dump, here, value);
				break;
			case _tag_schema_block:
			{
				struct tag_block const *block = (struct tag_block const *)at;
				struct tag_schema_definition const *child = field->definition;
				long index;

				snprintf(value, sizeof(value), "%ld elements", (long)block->count);
				shadowrun_content_dump_add(dump, here, value);
				if (!child || child->size <= 0 || block->count <= 0 || !block->address)
					break;
				for (index = 0; index < block->count; index++)
				{
					char element_at[SHADOWRUN_CONTENT_LOCATION];

					snprintf(element_at, sizeof(element_at), "%s[%ld]", here, index);
					shadowrun_content_dump_element(dump, (byte const *)xbox_pointer(block->address) + index * child->size,
						child, (short)(depth + 1), element_at);
				}
				break;
			}
			case _tag_schema_data:
			case _tag_schema_file_data:
			{
				struct tag_data const *data = (struct tag_data const *)at;
				unsigned long hash = 2166136261UL;

				if (field->type == _tag_schema_data && data->size > 0 && data->address)
				{
					unsigned char const *bytes = (unsigned char const *)xbox_pointer(data->address);
					long index;

					for (index = 0; index < data->size; index++)
						hash = (hash ^ bytes[index]) * 16777619UL & 0xFFFFFFFFUL;
				}
				snprintf(value, sizeof(value), "%ld bytes %08lx", (long)data->size, hash);
				shadowrun_content_dump_add(dump, here, value);
				break;
			}
			case _tag_schema_string:
			{
				long length = MIN((long)field->size, (long)sizeof(value) - 1);
				long index;

				memcpy(value, at, (size_t)length);
				value[length] = 0;
				for (index = 0; value[index]; index++)
				{
					if ((unsigned char)value[index] < ' ' || value[index] == '|')
						value[index] = '.';
				}
				shadowrun_content_dump_add(dump, here, value);
				break;
			}
			case _tag_schema_struct:
				shadowrun_content_dump_fields(dump, at, field->definition, base + offset, (short)(depth + 1), location);
				break;
			}
		}
	}
}

static void shadowrun_content_dump_element(
	struct shadowrun_content_dump *dump,
	byte const *element,
	struct tag_schema_definition const *definition,
	short depth,
	char const *location)
{
	static byte covered[SHADOWRUN_CONTENT_MAXIMUM_DEPTH + 1][SHADOWRUN_CONTENT_MAXIMUM_ELEMENT];
	long size = definition->size;
	long offset;

	if (depth > SHADOWRUN_CONTENT_MAXIMUM_DEPTH || size <= 0 || size > SHADOWRUN_CONTENT_MAXIMUM_ELEMENT || !element)
		return;
	shadowrun_content_dump_fields(dump, element, definition, 0, depth, location);
	memset(covered[depth], 0, (size_t)size);
	shadowrun_content_cover(definition, 0, covered[depth], size, 0);
	for (offset = 0; offset + 4 <= size; offset += 4)
	{
		unsigned long word;
		char here[SHADOWRUN_CONTENT_LOCATION];
		char value[300];

		if (covered[depth][offset] || covered[depth][offset + 3])
			continue;
		memcpy(&word, element + offset, 4);
		word &= 0xFFFFFFFFUL;
		if (!word)
			continue;
		snprintf(here, sizeof(here), "%s%s0x%lx", location, location[0] ? "+" : "", offset);
		if (SHADOWRUN_CONTENT_ADDRESS(word))
			snprintf(value, sizeof(value), "address");
		else if (shadowrun_content_is_tag_index(word))
			shadowrun_content_dump_tag_named((long)word, value, sizeof(value));
		else
			snprintf(value, sizeof(value), "%08lx", word);
		shadowrun_content_dump_add(dump, here, value);
	}
}

static void shadowrun_content_dump_map(
	char const *scenario_name)
{
	char const *setting = getenv("HALO_SHADOWRUN_DUMP");
	char const *filter = NULL;
	struct cache_file_tag_instance *instances;
	unsigned long map_hash = 2166136261UL;
	long count;
	long index;

	if (!setting || !setting[0])
		return;
	if (!strncmp(setting, "fields:", 7))
		filter = setting + 7;
	instances = cache_files_tag_instances(&count);
	if (!instances)
		return;
	for (index = 0; index < count; index++)
	{
		struct cache_file_tag_instance *instance = &instances[index];
		struct tag_schema_definition const *definition = shadowrun_content_schema((unsigned long)instance->group_tag);
		struct shadowrun_content_dump dump;
		char group[5];
		char const *name = xbox_pointer(instance->name);

		shadowrun_content_group_name((unsigned long)instance->group_tag, group);
		dump.hash = 2166136261UL;
		dump.group = group;
		dump.path = name ? name : "?";
		dump.fields = filter && filter[0] && name && strstr(name, filter) != NULL;
		if (definition)
			shadowrun_content_dump_element(&dump, (byte const *)xbox_pointer(instance->base_address), definition, 0, "");
		else
			shadowrun_content_dump_add(&dump, "", "no schema");
		shadowrun_mode_log("srtag|%s|%s|%08lx", group, dump.path, dump.hash);
		map_hash = (map_hash ^ dump.hash) * 16777619UL & 0xFFFFFFFFUL;
	}
	shadowrun_mode_log("srmap|%s|%ld|%08lx|%ld", scenario_name, count, map_hash, shadowrun_content_shared_tags);
}

/* ---------- public code */

static void shadowrun_content_tags_merge(
	char const *scenario_name)
{
	char const *report = getenv("HALO_SHADOWRUN_CLASHES");
	char const *source = NULL;
	char const *roots[SHADOWRUN_CONTENT_MAXIMUM_ROOTS];
	char *root_text = NULL;
	struct cache_file_tag_instance *instances;
	char why[160];
	long before;
	long after;
	long found = 0;
	long merged;
	long index;
	short root_count = 0;
	short first;
	short map;

	for (index = 0; index < shadowrun_content.name_count; index++)
		free(shadowrun_content.names[index]);
	/* (the game's free takes no null) */
	if (shadowrun_content.names)
		free(shadowrun_content.names);
	csmemset(&shadowrun_content, 0, sizeof(shadowrun_content));
	if (!shadowrun_mode_active())
		return;
	if (strstr(scenario_name, "levels\\ui\\"))
	{
		shadowrun_content_menus_logo(scenario_name);
		/* (the level LOAD CAMPAIGN will play, in the log as the menus
		open: shadowrun_mode.c) */
		shadowrun_mode_campaign_level();
		return;
	}
	if (shadowrun_mode_open_map_2005())
	{
		shadowrun_content_artifact(scenario_name);
		return;
	}
	/* (a game this machine hosts or plays alone: its own setting's version;
	a client's is the host's, shadowrun_network.c) */
	if (!network_game_distributed_client())
		shadowrun_mode_set_host_version(NONE);
	shadowrun_content.version = shadowrun_mode_version();
	shadowrun_content.loaded = TRUE;
	if (shadowrun_content.version == _shadowrun_version_2004)
	{
		shadowrun_mode_log("content: %s keeps the 2004 build's alone (version 2004)", scenario_name);
		return;
	}
	for (map = 0; !source && map < (short)NUMBEROF(shadowrun_content_maps); map++)
	{
		/* (version 2005: the 2005 build's own, R6's not read) */
		if (shadowrun_content.version == _shadowrun_version_2005 && strcmp(shadowrun_content_maps[map], "missionlet"))
			continue;
		if (forge_ai_tags_map_readable(shadowrun_content_maps[map]))
			source = shadowrun_content_maps[map];
	}
	if (!source)
	{
		shadowrun_mode_log("content: no missionlet.map (2005) or RNA Yard R6 in the s pack: %s keeps the 2004 build's alone",
			scenario_name);
		return;
	}
	shadowrun_content.source = source;
	if (shadowrun_content.version == _shadowrun_version_r6 && strcmp(source, "carousel_r6"))
		shadowrun_mode_log("content: version r6, but no RNA Yard R6 in the s pack: the 2005 build's played");
	shadowrun_content.report = report && report[0] == '1';
	/* the roots: the fixed ones, then the map's own of the root groups
	(each "<group> <path>", kept until the import is done) */
	for (index = 0; index < NUMBER_OF_SHADOWRUN_CONTENT_ROOTS; index++)
		roots[root_count++] = shadowrun_content_roots[index];
	instances = cache_files_tag_instances(&before);
	root_text = malloc((size_t)SHADOWRUN_CONTENT_MAXIMUM_ROOTS * 256);
	for (index = 0; root_text && instances && index < before && root_count < SHADOWRUN_CONTENT_MAXIMUM_ROOTS; index++)
	{
		unsigned long const *group;
		char const *name = xbox_pointer(instances[index].name);
		char *text = root_text + root_count * 256;
		char group_name[5];
		short other;

		for (group = shadowrun_content_root_groups; *group && *group != (unsigned long)instances[index].group_tag; group++)
			;
		if (!*group || !name || strlen(name) > 240)
			continue;
		shadowrun_content_group_name(*group, group_name);
		snprintf(text, 256, "%s %s", group_name, name);
		for (other = 0; other < root_count && csstrcasecmp(roots[other], text); other++)
			;
		if (other == root_count)
			roots[root_count++] = text;
	}
	/* (brought in some roots a call: forge_ai_tags_import_pack's most) */
	for (first = 0; first < root_count; first += SHADOWRUN_CONTENT_ROOTS_A_CALL)
	{
		short count = (short)MIN(SHADOWRUN_CONTENT_ROOTS_A_CALL, root_count - first);
		long brought;

		shadowrun_mode_log("content: %s: roots %d to %d of %d from %s.map, from %s", scenario_name, first,
			first + count - 1, root_count, source, roots[first]);
		brought = forge_ai_tags_import_pack(source, roots + first, count, shadowrun_content_forced_groups, why,
			sizeof(why));

		if (brought > 0)
			found += brought;
		else if (brought == NONE || first == 0)
			shadowrun_mode_log("content: %s's roots %d to %d could not be brought into %s: %s", source, first,
				first + count - 1, scenario_name, why);
	}
	if (root_text)
		free(root_text);
	if (found <= 0)
	{
		shadowrun_mode_log("content: nothing of %s.map could be brought into %s", source, scenario_name);
		return;
	}
	cache_files_tag_instances(&after);
	merged = shadowrun_content_merge(before);
	shadowrun_content.merged = TRUE;
	shadowrun_content.tags_brought = after - before;
	shadowrun_mode_log("content: version %s: %s: %ld of %d roots found in %s.map, %ld tags brought in; %ld of its tags merged into the "
		"map's: %ld fields filled, %ld clashes (%ld kept the 2004 build's, the rest the newer build's), %ld addresses of "
		"blocks the schemas do not know kept the map's", shadowrun_mode_version_name(shadowrun_content.version),
		scenario_name, found, root_count, source,
		shadowrun_content.tags_brought, merged, shadowrun_content.fields_filled, shadowrun_content.clashes,
		shadowrun_content.kept_2004, shadowrun_content.unknown_pointers);
}

void shadowrun_content_tags_loaded(
	char const *scenario_name)
{
	shadowrun_content_tags_merge(scenario_name);
	cache_files_tag_instances(&shadowrun_content_shared_tags);
}

boolean shadowrun_content_tags_first(void)
{
	return shadowrun_mode_active();
}

/* (once every unit has added its tags: the map as it is played) */
void shadowrun_content_tags_dump(
	char const *scenario_name)
{
	if (shadowrun_mode_active() && !strstr(scenario_name, "levels\\ui\\"))
		shadowrun_content_dump_map(scenario_name);
}

boolean shadowrun_content_2005(
	void)
{
	return shadowrun_mode_open_map_2005() || shadowrun_content.merged;
}

short shadowrun_content_version_played(
	void)
{
	return shadowrun_content.loaded ? shadowrun_content.version : NONE;
}

#else

short shadowrun_content_version_played(
	void)
{
	return NONE;
}

/* (the builds without Forge's tag import: the 2005 maps' own alone) */
boolean shadowrun_content_2005(
	void)
{
	return shadowrun_mode_open_map_2005();
}

#endif
