/*
H2_TAG_MAP.C

(Halo 2 and Halo 3 modes) The tags a game's messages name, by name instead
of by index, so that machines on other sets of a map's files play together:
a Halo 2 player on the Xbox's files with one on MCC's.

Each machine makes a level's tags from its own map (h2_level.c, h3_level.c),
and the two sets of files differ in what they hold besides what the game
plays by: MCC's carry more bitmaps, shaders and sounds, and no tag keeps its
index (Halo 2 MCC numbers its tags in one index for the whole game). So the
same weapon is one tag index on one machine and another on the next. A
message that names a tag (the kinds and their fields: network_distributed.h,
H2_TAG_MAP_*) carries the tag's key on the wire: 32 bits of its group and its
name (FNV-1a, the name in lower case), which every machine makes alike for
the tags it shares. A message goes out with each index made its key
(h2_tag_map_out, network_distributed.c's sends) and comes in with each key
made this machine's index (h2_tag_map_in, its handler): a key this machine
has no tag of is NONE, which the kind's own checks refuse (an object the
host made of a tag only its files have is not made here). Two tags of a
group with one name are told apart by their order (logged).

An animation a message names is an index in a graph, and the two sets'
graphs of one tag differ too (the multiplayer Spartan's: 570 animations on
the Xbox, 605 on MCC). A damage animation (its unit's graph) and an actor's
custom animation (the graph the entry names) go as their names' 16-bit keys,
made the same way on every machine and all different in a graph
(h2_tag_map_animation_keys).

The same files make the same tags, so a game on one set plays as before,
the keys turned back into the indices they came from. A build before this
one sends indices, so the change raised the build stamp (h2_net_stamp.c).

A join across sets is let through only on a map measured to play the same on
both (delta_content_other_set_playable, delta_content.c), and after the level
is loaded the host's digest of what it plays by comes with its stamp: the
joiner's must be the same or it leaves and says so (h2_tag_map_digest). It
covers the level's collision, its start points, netgame flags and netgame
items (places rounded to 1/64), and the multiplayer weapons' numbers.

HALO_H2_TAG_MAP_DUMP=<folder>: each level's keys written to
<folder>/<map>.txt (index, group, key, name; a graph's animations' count and
names; the netgame flags), for a test's comparison of two sets.
HALO_H2_TAG_MAP_LOG=1: a line every ten seconds of the keys this copy turned
and those it had no tag for.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* (plain stdio for the dump: a host folder, as h2_tag_dump.c's) */
#define HALO_LINUX_PLATFORM_LAYER 1

#include "cseries.h"
#include "math/real_math.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "cache/cache_files.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "physics/collision_bsp_definitions.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "objects/damage_effect_definitions.h"
#include "models/model_animation_definitions.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"

#include "network_distributed.h"
#include "halo2_mode.h"
#include "content_sha256.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <math.h>

#undef fopen

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
boolean h2_net_kinds_on(void);
char const *cache_file_loaded_map_name(void);
unsigned long tag_get_group_tag(long tag_index);
boolean tag_index_is_group(long tag_index, long group_tag);

extern unsigned long halo_map_generation;

enum
{
	H2_TAG_MAP_LOG_MS = 10000,
	/* (the most fields of a kind's entry that name tags) */
	H2_TAG_MAP_MAXIMUM_FIELDS = 2,
	/* (the most animations of a graph whose animations go by name: a graph
	block's limit) */
	H2_TAG_MAP_MAXIMUM_ANIMATIONS = 4096,
};

/* the kinds whose entries name tags, and where (network_distributed.h's
offsets, checked against each kind's structure in its own module) */
static struct
{
	byte type;
	byte field_count;
	byte fields[H2_TAG_MAP_MAXIMUM_FIELDS];
} const h2_tag_map_kinds[] =
{
	{ _distributed_message_object_changes, 1, { H2_TAG_MAP_OBJECT_CHANGE_DEFINITION } },
	{ _distributed_message_damage_events, 1, { H2_TAG_MAP_DAMAGE_EVENT_DEFINITION } },
	{ _distributed_message_hit_reports, 1, { H2_TAG_MAP_HIT_REPORT_DEFINITION } },
	{ _distributed_message_pickups, 1, { H2_TAG_MAP_PICKUP_DEFINITION } },
	{ _distributed_message_props_states, 1, { H2_TAG_MAP_PROPS_STATE_DEFINITION } },
	{ _distributed_message_actor_states, 2, { H2_TAG_MAP_ACTOR_STATE_SPEECH, H2_TAG_MAP_ACTOR_STATE_GRAPH } },
	{ _distributed_message_damage_animations, 0, { 0 } },
};

/* the kinds whose entries name an animation of a graph, by its index in it:
the graph is the unit's (unit, an object index) or a tag field of the entry
(graph, turned after the animation going out and before it coming in).
The two sets' graphs of one tag can differ (MCC's dervish has 141
animations, the Xbox's 139), so the animation goes as its name's key */
enum
{
	H2_TAG_MAP_NO_FIELD = 0xFF,
};
static struct
{
	byte type;
	byte unit;
	byte graph;
	byte animation;
} const h2_tag_map_animations[] =
{
	{ _distributed_message_damage_animations, H2_TAG_MAP_DAMAGE_ANIMATION_UNIT, H2_TAG_MAP_NO_FIELD, H2_TAG_MAP_DAMAGE_ANIMATION },
	{ _distributed_message_actor_states, H2_TAG_MAP_NO_FIELD, H2_TAG_MAP_ACTOR_STATE_GRAPH, H2_TAG_MAP_ACTOR_STATE_ANIMATION },
};

static struct
{
	/* the level the keys are of (halo_map_generation, the tags' count) */
	unsigned long generation;
	long count;
	boolean made;
	/* each tag's key by its absolute index, and its index (whole) */
	unsigned long *keys;
	long *indices;
	/* the keys' table: an absolute index + 1 a slot (0: empty) */
	long *slots;
	unsigned long slot_mask;
	long duplicates;
	/* (the log's) */
	unsigned long turned, unknown, logged_at;
	/* (a joiner) the join's sets are another's: the host's word of its
	digest is checked */
	boolean other_set;
	/* the digest of this level's play, 24 bits, 0 not made yet */
	unsigned long digest;
	unsigned long digest_generation;
	long digest_weapons;
	unsigned long digest_part[5];
	long digest_parts;
} h2_tag_map;

static unsigned long h2_tag_map_hash(
	unsigned long group,
	char const *name)
{
	unsigned long hash = 2166136261UL;
	int i;

	for (i = 3; i >= 0; i--)
		hash = ((hash ^ ((group >> (8 * i)) & 0xFF)) * 16777619UL) & 0xFFFFFFFFUL;
	for (; name && *name; name++)
		hash = ((hash ^ (unsigned long)(unsigned char)tolower((unsigned char)*name)) * 16777619UL) & 0xFFFFFFFFUL;
	/* (never NONE's bits, nor 0) */
	if (hash == 0xFFFFFFFFUL || !hash)
		hash = 1;
	return hash;
}

static void h2_tag_map_free(void)
{
	/* (the mode's free takes no NULL) */
	if (h2_tag_map.keys)
		free(h2_tag_map.keys);
	if (h2_tag_map.indices)
		free(h2_tag_map.indices);
	if (h2_tag_map.slots)
		free(h2_tag_map.slots);
	h2_tag_map.keys = NULL;
	h2_tag_map.indices = NULL;
	h2_tag_map.slots = NULL;
	h2_tag_map.made = FALSE;
	h2_tag_map.count = 0;
}

static void h2_tag_map_dump(void)
{
	char const *folder = getenv("HALO_H2_TAG_MAP_DUMP");
	char const *map = cache_file_loaded_map_name();
	char path[400];
	FILE *file;
	long i;

	if (!folder || !folder[0])
		return;
	snprintf(path, sizeof(path), "%s/%s.txt", folder, map && map[0] ? map : "level");
	for (i = (long)strlen(folder) + 1; path[i]; i++)
	{
		if (path[i] == '\\' || path[i] == '/' || path[i] == ':')
			path[i] = '_';
	}
	if (!(file = fopen(path, "w")))
		return;
	for (i = 0; i < h2_tag_map.count; i++)
	{
		unsigned long group = h2_tag_map.indices[i] != NONE ? tag_get_group_tag(h2_tag_map.indices[i]) : 0;

		fprintf(file, "%ld\t%c%c%c%c\t%08lx\t%s", i, (char)(group >> 24), (char)(group >> 16), (char)(group >> 8),
			(char)group, h2_tag_map.keys[i], h2_tag_map.indices[i] != NONE ? tag_get_name(h2_tag_map.indices[i]) : "");
		/* (a graph: its animations' count and their names' key, in order) */
		if (group == ANIMATION_GRAPH_TAG && tag_index_is_group(h2_tag_map.indices[i], ANIMATION_GRAPH_TAG))
		{
			struct animation_graph const *graph = animation_graph_definition_get(h2_tag_map.indices[i]);
			unsigned long names = 0;
			long k;

			for (k = 0; k < graph->animations.count; k++)
			{
				struct animation const *animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, k, struct animation);

				names = h2_tag_map_hash(names, animation->name);
			}
			fprintf(file, "\t%ld animations %08lx", (long)graph->animations.count, names);
		}
		fprintf(file, "\n");
	}
	/* (the netgame flags, which the digest holds) */
	if (global_scenario_get())
	{
		struct scenario *scenario = global_scenario_get();

		for (i = 0; i < scenario->netgame_flags.count; i++)
		{
			struct scenario_netgame_flag const *flag =
				TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, i, struct scenario_netgame_flag);

			fprintf(file, "flag %ld\ttype %d team %d\t(%.6f %.6f %.6f) facing %.6f\n", i, (int)flag->type,
				(int)flag->team_index, (double)flag->position.x, (double)flag->position.y, (double)flag->position.z,
				(double)flag->facing);
		}
	}
	fclose(file);
	platform_log("halo2: the level's tag keys written to %s", path);
}

/* this level's keys, made once a level (FALSE: no tags loaded) */
static boolean h2_tag_map_make(void)
{
	struct tag_iterator iterator;
	long tag_index, count, absolute, slot_count, occurrence;

	{
		long instances_count = 0;
		void *cache_files_tag_instances(long *count);

		if (!cache_files_tag_instances(&instances_count) || instances_count <= 0)
			return FALSE;
		count = instances_count;
	}
	if (h2_tag_map.made && h2_tag_map.generation == halo_map_generation && h2_tag_map.count == count)
		return TRUE;
	h2_tag_map_free();
	for (slot_count = 64; slot_count < 2 * count; slot_count *= 2)
		;
	/* (malloc, not calloc: the game's free takes back only its malloc's
	blocks, tools/test_h2_allocators.py) */
	h2_tag_map.keys = malloc((size_t)count * sizeof(*h2_tag_map.keys));
	h2_tag_map.indices = malloc((size_t)count * sizeof(*h2_tag_map.indices));
	h2_tag_map.slots = malloc((size_t)slot_count * sizeof(*h2_tag_map.slots));
	if (!h2_tag_map.keys || !h2_tag_map.indices || !h2_tag_map.slots)
	{
		h2_tag_map_free();
		return FALSE;
	}
	memset(h2_tag_map.keys, 0, (size_t)count * sizeof(*h2_tag_map.keys));
	memset(h2_tag_map.slots, 0, (size_t)slot_count * sizeof(*h2_tag_map.slots));
	for (absolute = 0; absolute < count; absolute++)
		h2_tag_map.indices[absolute] = NONE;
	h2_tag_map.slot_mask = (unsigned long)slot_count - 1;
	h2_tag_map.count = count;
	h2_tag_map.duplicates = 0;
	tag_iterator_new(&iterator, NONE);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		unsigned long key, slot;

		absolute = (long)(short)tag_index;
		if (absolute < 0 || absolute >= count)
			continue;
		key = h2_tag_map_hash(tag_get_group_tag(tag_index), tag_get_name(tag_index));
		/* (two tags of one key - one group's two of one name -: the second
		is keyed by its name again with its count, and so on, so that each
		tag has its own key and a game on one set gets back the tag it sent;
		the other set, built in the same order, numbers them alike) */
		for (occurrence = 0;; occurrence++)
		{
			for (slot = key & h2_tag_map.slot_mask; h2_tag_map.slots[slot];
				slot = (slot + 1) & h2_tag_map.slot_mask)
			{
				if (h2_tag_map.keys[h2_tag_map.slots[slot] - 1] == key)
					break;
			}
			if (!h2_tag_map.slots[slot])
				break;
			if (!occurrence && h2_tag_map.duplicates++ < 8)
			{
				platform_log("halo2: tags %ld and %ld share a name (%s): the second keyed by its count", (long)h2_tag_map.slots[slot] - 1,
					absolute, tag_get_name(tag_index));
			}
			{
				char number[12];

				snprintf(number, sizeof(number), "#%ld", occurrence + 1);
				key = h2_tag_map_hash(key, number);
			}
		}
		h2_tag_map.keys[absolute] = key;
		h2_tag_map.indices[absolute] = tag_index;
		h2_tag_map.slots[slot] = absolute + 1;
	}
	h2_tag_map.generation = halo_map_generation;
	h2_tag_map.made = TRUE;
	platform_log("halo2: %ld tags keyed by name for the network (%ld names shared)", count, h2_tag_map.duplicates);
	h2_tag_map_dump();
	return TRUE;
}

unsigned long h2_tag_map_key(
	long tag_index)
{
	long absolute = (long)(short)tag_index;

	if (tag_index == NONE || !h2_tag_map_make() || absolute < 0 || absolute >= h2_tag_map.count ||
		h2_tag_map.indices[absolute] != tag_index)
	{
		return 0xFFFFFFFFUL;
	}
	return h2_tag_map.keys[absolute];
}

long h2_tag_map_index(
	unsigned long key)
{
	unsigned long slot;

	if (key == 0xFFFFFFFFUL || !h2_tag_map_make())
		return NONE;
	for (slot = key & h2_tag_map.slot_mask; h2_tag_map.slots[slot]; slot = (slot + 1) & h2_tag_map.slot_mask)
	{
		long absolute = h2_tag_map.slots[slot] - 1;

		if (h2_tag_map.keys[absolute] == key)
			return h2_tag_map.indices[absolute];
	}
	return NONE;
}

static void h2_tag_map_log(void)
{
	static int on = -1;
	unsigned long now;

	if (on < 0)
		on = getenv("HALO_H2_TAG_MAP_LOG") != NULL && atoi(getenv("HALO_H2_TAG_MAP_LOG")) != 0;
	now = system_milliseconds();
	if (!on || (h2_tag_map.logged_at && now - h2_tag_map.logged_at < H2_TAG_MAP_LOG_MS))
		return;
	h2_tag_map.logged_at = now;
	platform_log("halo2: tag keys turned so far %lu, %lu with no tag here", h2_tag_map.turned, h2_tag_map.unknown);
}

/* an animation's key: 16 bits of its name, never NONE's. Two of a graph's
animations with one name (or one name's 16 bits) are told apart by their
order: the second's key is its name's again with its count, and so on - so
the graph's keys are all different and each machine makes the same ones from
the same names, and a game on one set gets back exactly the animation it
sent (h2_tag_map_animation_keys) */
static unsigned short h2_tag_map_fold(
	unsigned long hash)
{
	unsigned short key = (unsigned short)((hash ^ (hash >> 16)) & 0xFFFF);

	return key == 0xFFFF ? 0xFFFE : key;
}

/* each of a graph's animations' keys, in keys (count of them; FALSE when it
has more than the table holds) */
static boolean h2_tag_map_animation_keys(
	struct animation_graph const *graph,
	unsigned short *keys,
	long maximum)
{
	/* (how many of the graph's animations so far had each 16 bits) */
	static byte seen[0x10000];
	long index;

	if (graph->animations.count > maximum)
		return FALSE;
	for (index = 0; index < graph->animations.count; index++)
	{
		struct animation const *animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);
		unsigned long hash = h2_tag_map_hash(2166136261UL, animation->name);
		unsigned short key = h2_tag_map_fold(hash);
		byte *count = &seen[key];

		if (*count)
		{
			char number[4];

			number[0] = '#';
			number[1] = (char)('0' + *count / 10 % 10);
			number[2] = (char)('0' + *count % 10);
			number[3] = 0;
			key = h2_tag_map_fold(h2_tag_map_hash(hash, number));
		}
		if (*count < 0xFF)
			(*count)++;
		keys[index] = key;
	}
	/* (cleared for the next graph) */
	for (index = 0; index < graph->animations.count; index++)
	{
		struct animation const *animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);

		seen[h2_tag_map_fold(h2_tag_map_hash(2166136261UL, animation->name))] = 0;
	}
	return TRUE;
}

/* the graph an entry's animation is of: its unit's, or its graph field's
(this machine's index), or NONE */
static struct animation_graph const *h2_tag_map_entry_graph(
	byte const *entry,
	long entry_size,
	short kind)
{
	long graph_index = NONE;

	if (h2_tag_map_animations[kind].unit != H2_TAG_MAP_NO_FIELD)
	{
		int unit_index;
		struct object_datum *object;

		if (h2_tag_map_animations[kind].unit + 4 > entry_size)
			return NULL;
		csmemcpy(&unit_index, entry + h2_tag_map_animations[kind].unit, 4);
		/* (its definition's graph, as the kind's own check: network_objects.c's distributed_unit_has_animation) */
		object = distributed_object_index_valid((long)unit_index) ?
			object_try_and_get_and_verify_type((long)unit_index, _object_mask_unit) : NULL;
		if (!object)
			return NULL;
		graph_index = unit_definition_get(object->definition_index)->object.animation_graph.index;
	}
	else
	{
		int value;

		if (h2_tag_map_animations[kind].graph + 4 > entry_size)
			return NULL;
		csmemcpy(&value, entry + h2_tag_map_animations[kind].graph, 4);
		graph_index = value;
	}
	if (graph_index == NONE || !tag_index_is_group(graph_index, ANIMATION_GRAPH_TAG))
		return NULL;
	return animation_graph_definition_get(graph_index);
}

/* an entry's animation turned: out (its index made its name's key) or in
(the key made the index of the animation of that name) */
static void h2_tag_map_turn_animation(
	byte *entry,
	long entry_size,
	short kind,
	boolean out)
{
	static unsigned short keys[H2_TAG_MAP_MAXIMUM_ANIMATIONS];
	struct animation_graph const *graph;
	short value, index;

	if (h2_tag_map_animations[kind].animation + 2 > entry_size)
		return;
	csmemcpy(&value, entry + h2_tag_map_animations[kind].animation, 2);
	if (value == NONE)
		return;
	graph = h2_tag_map_entry_graph(entry, entry_size, kind);
	if (!graph || !h2_tag_map_animation_keys(graph, keys, NUMBEROF(keys)))
		value = NONE;
	else if (out)
		value = value >= 0 && value < graph->animations.count ? (short)keys[value] : NONE;
	else
	{
		short found = NONE;

		for (index = 0; index < graph->animations.count && found == NONE; index++)
		{
			if (keys[index] == (unsigned short)value)
				found = index;
		}
		value = found;
	}
	if (value == NONE)
		h2_tag_map.unknown++;
	h2_tag_map.turned++;
	csmemcpy(entry + h2_tag_map_animations[kind].animation, &value, 2);
}

/* a message's tag fields turned: out (an index made its key) or in */
static void const *h2_tag_map_turn(
	void const *message,
	word size,
	boolean out)
{
	static union
	{
		struct distributed_message_header header;
		byte bytes[sizeof(message_header) + MAXIMUM_MESSAGE_SIZE];
	} buffers[2];
	struct distributed_message_header header;
	byte *copy, *entries;
	long entries_size, entry_size;
	short kind, entry, field, animation_kind;

	if (!message || size < sizeof(header) || size > sizeof(buffers[0].bytes) || !h2_net_kinds_on())
		return message;
	csmemcpy(&header, message, sizeof(header));
	for (kind = 0; kind < (short)NUMBEROF(h2_tag_map_kinds) && h2_tag_map_kinds[kind].type != header.type; kind++)
		;
	entries_size = (long)size - (long)sizeof(header);
	if (kind == (short)NUMBEROF(h2_tag_map_kinds) || header.count <= 0 || entries_size <= 0 ||
		entries_size % header.count || !h2_tag_map_make())
	{
		return message;
	}
	entry_size = entries_size / header.count;
	copy = buffers[out ? 0 : 1].bytes;
	csmemcpy(copy, message, size);
	entries = copy + sizeof(header);
	for (animation_kind = 0; animation_kind < (short)NUMBEROF(h2_tag_map_animations) &&
		h2_tag_map_animations[animation_kind].type != header.type; animation_kind++)
		;
	if (animation_kind == (short)NUMBEROF(h2_tag_map_animations))
		animation_kind = NONE;
	for (entry = 0; entry < header.count; entry++)
	{
		if (out && animation_kind != NONE)
			h2_tag_map_turn_animation(entries + entry * entry_size, entry_size, animation_kind, TRUE);
		for (field = 0; field < h2_tag_map_kinds[kind].field_count; field++)
		{
			long offset = h2_tag_map_kinds[kind].fields[field];
			unsigned long value;

			if (offset + 4 > entry_size)
				continue;
			csmemcpy(&value, entries + entry * entry_size + offset, 4);
			value &= 0xFFFFFFFFUL;
			if (value == 0xFFFFFFFFUL)
				continue;
			if (out)
				value = h2_tag_map_key((long)(int)value);
			else
			{
				long index = h2_tag_map_index(value);

				if (index == NONE)
					h2_tag_map.unknown++;
				value = (unsigned long)index & 0xFFFFFFFFUL;
			}
			h2_tag_map.turned++;
			{
				unsigned int word32 = (unsigned int)value;

				csmemcpy(entries + entry * entry_size + offset, &word32, 4);
			}
		}
		if (!out && animation_kind != NONE)
			h2_tag_map_turn_animation(entries + entry * entry_size, entry_size, animation_kind, FALSE);
	}
	h2_tag_map_log();
	return copy;
}

void *h2_tag_map_out(
	void *message,
	word size)
{
	return (void *)h2_tag_map_turn(message, size, TRUE);
}

void const *h2_tag_map_in(
	void const *message,
	word size)
{
	return h2_tag_map_turn(message, size, FALSE);
}

/* ---------- the digest of what a level plays by */

/* the digest so far, kept for the log line (which part of two machines'
digests differs) */
static void h2_tag_map_digest_part(
	struct content_sha256 const *context)
{
	struct content_sha256 copy = *context;
	unsigned char digest[CONTENT_SHA256_SIZE];

	content_sha256_end(&copy, digest);
	if (h2_tag_map.digest_parts < (long)NUMBEROF(h2_tag_map.digest_part))
	{
		h2_tag_map.digest_part[h2_tag_map.digest_parts++] =
			((unsigned long)digest[0] << 16 | (unsigned long)digest[1] << 8 | digest[2]) & 0xFFFFFF;
	}
}

static void h2_tag_map_digest_block(
	struct content_sha256 *context,
	struct tag_block const *block,
	long element_size)
{
	byte count_bytes[4];
	long count = block ? block->count : 0;
	void const *first;

	count_bytes[0] = (byte)count;
	count_bytes[1] = (byte)(count >> 8);
	count_bytes[2] = (byte)(count >> 16);
	count_bytes[3] = (byte)(count >> 24);
	content_sha256_add(context, count_bytes, sizeof(count_bytes));
	if (count <= 0 || !(first = tag_block_get_element_with_size(block, 0, element_size)))
		return;
	content_sha256_add(context, first, (unsigned long)count * (unsigned long)element_size);
}

/* a place's numbers (a point, a facing) to 1/64 of a unit or radian: MCC's
files keep a few of the Xbox's in another rounding (Beaver Creek's
teleporter exit faces 3.110316, the Xbox's 3.110311), which plays the same */
static void h2_tag_map_digest_place(
	struct content_sha256 *context,
	real const *values,
	int count)
{
	int i;

	for (i = 0; i < count; i++)
	{
		long step = (long)floor((double)values[i] * 64.0 + 0.5);

		content_sha256_add(context, &step, sizeof(step));
	}
}

static void h2_tag_map_digest_reals(
	struct content_sha256 *context,
	real const *values,
	int count)
{
	content_sha256_add(context, values, (unsigned long)count * sizeof(real));
}

static void h2_tag_map_digest_key(
	struct content_sha256 *context,
	long tag_index)
{
	unsigned int key = (unsigned int)h2_tag_map_key(tag_index);

	content_sha256_add(context, &key, sizeof(key));
}

/* a damage effect's numbers (its reach and how much it deals) */
static void h2_tag_map_digest_damage(
	struct content_sha256 *context,
	long tag_index)
{
	struct damage_effect_definition const *damage;
	real values[7];

	h2_tag_map_digest_key(context, tag_index);
	if (!tag_index_is_group(tag_index, DAMAGE_EFFECT_DEFINITION_TAG))
		return;
	damage = damage_effect_definition_get(tag_index);
	values[0] = damage->falloff_radius;
	values[1] = damage->cutoff_radius;
	values[2] = damage->damage.area_of_effect_core_radius;
	values[3] = damage->damage.damage_minimum;
	values[4] = damage->damage.damage_lower_bound;
	values[5] = damage->damage.damage_upper_bound;
	values[6] = damage->damage.vehicle_passthrough_penalty;
	h2_tag_map_digest_reals(context, values, NUMBEROF(values));
}

/* a projectile's flight and what it deals */
static void h2_tag_map_digest_projectile(
	struct content_sha256 *context,
	long tag_index)
{
	struct projectile_definition const *projectile;
	real values[8];

	h2_tag_map_digest_key(context, tag_index);
	if (!tag_index_is_group(tag_index, PROJECTILE_DEFINITION_TAG))
		return;
	projectile = projectile_definition_get(tag_index);
	values[0] = projectile->projectile.initial_velocity;
	values[1] = projectile->projectile.final_velocity;
	values[2] = projectile->projectile.air_gravity_scale;
	values[3] = projectile->projectile.arming_time;
	values[4] = projectile->projectile.timer_lower_bound;
	values[5] = projectile->projectile.timer_upper_bound;
	values[6] = projectile->projectile.maximum_range;
	values[7] = projectile->projectile.guided_angular_velocity;
	h2_tag_map_digest_reals(context, values, NUMBEROF(values));
	h2_tag_map_digest_damage(context, projectile->projectile.impact_damage.index);
	h2_tag_map_digest_damage(context, projectile->projectile.attached_detonation_damage.index);
}

/* a weapon's triggers: how fast and how true each fires, and what */
static void h2_tag_map_digest_weapon(
	struct content_sha256 *context,
	long tag_index)
{
	struct weapon_definition const *weapon;
	long trigger_index;

	h2_tag_map_digest_key(context, tag_index);
	if (!tag_index_is_group(tag_index, WEAPON_DEFINITION_TAG))
		return;
	weapon = weapon_definition_get(tag_index);
	for (trigger_index = 0; trigger_index < weapon->weapon.triggers.count; trigger_index++)
	{
		struct weapon_trigger_definition const *trigger =
			TAG_BLOCK_GET_ELEMENT(&weapon->weapon.triggers, trigger_index, struct weapon_trigger_definition);
		real values[6];

		values[0] = trigger->initial_rate_of_fire;
		values[1] = trigger->final_rate_of_fire;
		values[2] = trigger->initial_error;
		values[3] = trigger->final_error;
		values[4] = trigger->projectile_error_angle_lower_bound;
		values[5] = trigger->projectile_error_angle_upper_bound;
		h2_tag_map_digest_reals(context, values, NUMBEROF(values));
		h2_tag_map_digest_projectile(context, trigger->projectile.index);
	}
}

/* the multiplayer weapons whose play the digest takes: those the Xbox's
multiplayer globals hand out (multiplayer\\multiplayer_globals, its runtime
weapons), which MCC's hand out too, as the level's makers name them
(h2_weapons.c: "h2\\weapons\\" and the Halo 2 tag's last part) */
static char const *const h2_tag_map_digest_weapons[] =
{
	"battle_rifle", "beam_rifle", "brute_plasma_rifle", "brute_shot", "covenant_carbine", "energy_blade",
	"magnum", "needler", "plasma_pistol", "plasma_rifle", "rocket_launcher", "sentinel_aggressor_beam",
	"shotgun", "smg", "sniper_rifle", "ball", "assault_bomb",
};

static boolean h2_tag_map_digest_weapon_named(
	char const *name)
{
	static char const prefix[] = "h2\\weapons\\";
	int i;

	if (!name || strncmp(name, prefix, sizeof(prefix) - 1))
		return FALSE;
	for (i = 0; i < (int)NUMBEROF(h2_tag_map_digest_weapons); i++)
	{
		if (!strcmp(name + sizeof(prefix) - 1, h2_tag_map_digest_weapons[i]))
			return TRUE;
	}
	return FALSE;
}

/* (the net stamp's three bytes) the digest of this level's play: its
structure's collision, its netgame placements, and for each of the weapons
the multiplayer game places its triggers, projectiles and damage, each tag by
its key. 0: none (not a level of the modes, or not loaded yet) */
unsigned long h2_tag_map_digest(void)
{
	struct scenario *scenario;
	struct structure_bsp *structure_bsp;
	struct content_sha256 context;
	unsigned char digest[CONTENT_SHA256_SIZE];
	long index;

	if (!h2_net_kinds_on() || !h2_tag_map_make())
		return 0;
	if (h2_tag_map.digest && h2_tag_map.digest_generation == halo_map_generation)
		return h2_tag_map.digest;
	scenario = global_scenario_get();
	structure_bsp = global_structure_bsp_get();
	if (!scenario || !structure_bsp)
		return 0;
	content_sha256_begin(&context);
	h2_tag_map.digest_parts = 0;
	for (index = 0; index < structure_bsp->collision_bsp.count; index++)
	{
		struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&structure_bsp->collision_bsp, index, struct collision_bsp);

		h2_tag_map_digest_block(&context, &bsp->bsp3d.nodes, sizeof(struct bsp3d_node));
		h2_tag_map_digest_block(&context, &bsp->bsp3d.planes, sizeof(real_plane3d));
		h2_tag_map_digest_block(&context, &bsp->leaves, 8);
		h2_tag_map_digest_block(&context, &bsp->bsp2d_references, 8);
		h2_tag_map_digest_block(&context, &bsp->bsp2d.nodes, sizeof(struct bsp2d_node));
		h2_tag_map_digest_block(&context, &bsp->surfaces, sizeof(struct collision_surface));
		h2_tag_map_digest_block(&context, &bsp->edges, sizeof(struct collision_edge));
		h2_tag_map_digest_block(&context, &bsp->vertices, sizeof(struct collision_vertex));
	}
	h2_tag_map_digest_part(&context);
	for (index = 0; index < scenario->players.count; index++)
	{
		struct encounter_player_starting_location const *start =
			TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct encounter_player_starting_location);

		h2_tag_map_digest_place(&context, &start->position.x, 3);
		h2_tag_map_digest_place(&context, &start->facing, 1);
		content_sha256_add(&context, &start->team_index, sizeof(start->team_index));
		content_sha256_add(&context, start->game_types, sizeof(start->game_types));
	}
	h2_tag_map_digest_part(&context);
	for (index = 0; index < scenario->netgame_flags.count; index++)
	{
		struct scenario_netgame_flag const *flag =
			TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);

		h2_tag_map_digest_place(&context, &flag->position.x, 3);
		h2_tag_map_digest_place(&context, &flag->facing, 1);
		content_sha256_add(&context, &flag->type, sizeof(flag->type));
		content_sha256_add(&context, &flag->team_index, sizeof(flag->team_index));
	}
	h2_tag_map_digest_part(&context);
	for (index = 0; index < scenario->netgame_equipment.count; index++)
	{
		struct scenario_netgame_equipment const *equipment =
			TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment, index, struct scenario_netgame_equipment);

		content_sha256_add(&context, &equipment->flags, sizeof(equipment->flags));
		content_sha256_add(&context, equipment->game_type, sizeof(equipment->game_type));
		content_sha256_add(&context, &equipment->team_index, sizeof(equipment->team_index));
		content_sha256_add(&context, &equipment->spawn_time, sizeof(equipment->spawn_time));
		h2_tag_map_digest_place(&context, &equipment->position.x, 3);
		h2_tag_map_digest_place(&context, &equipment->facing, 1);
		h2_tag_map_digest_key(&context, equipment->item_collection.index);
	}
	h2_tag_map_digest_part(&context);
	/* (the multiplayer weapons, in their keys' order: an index differs
	between the sets, and a tag one set alone has - MCC's hidden ones - is
	left out by the list) */
	{
		struct tag_iterator iterator;
		long tag_index, weapons[64];
		unsigned long weapon_count = 0, i, j;

		tag_iterator_new(&iterator, WEAPON_DEFINITION_TAG);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE && weapon_count < NUMBEROF(weapons))
		{
			if (h2_tag_map_digest_weapon_named(tag_get_name(tag_index)))
				weapons[weapon_count++] = tag_index;
		}
		for (i = 1; i < weapon_count; i++)
		{
			for (j = i; j > 0 && h2_tag_map_key(weapons[j - 1]) > h2_tag_map_key(weapons[j]); j--)
			{
				long swapped = weapons[j];

				weapons[j] = weapons[j - 1];
				weapons[j - 1] = swapped;
			}
		}
		for (i = 0; i < weapon_count; i++)
			h2_tag_map_digest_weapon(&context, weapons[i]);
		content_sha256_add(&context, &weapon_count, sizeof(weapon_count));
		h2_tag_map.digest_weapons = (long)weapon_count;
	}
	h2_tag_map_digest_part(&context);
	content_sha256_end(&context, digest);
	h2_tag_map.digest = ((unsigned long)digest[0] << 16 | (unsigned long)digest[1] << 8 | digest[2]) & 0xFFFFFF;
	if (!h2_tag_map.digest)
		h2_tag_map.digest = 1;
	h2_tag_map.digest_generation = halo_map_generation;
	platform_log("halo2: this level's play digest %06lx (its collision, %ld start points, %ld flags, %ld netgame items, %ld weapons;"
		" so far after each: %06lx %06lx %06lx %06lx %06lx)",
		h2_tag_map.digest, (long)scenario->players.count, (long)scenario->netgame_flags.count,
		(long)scenario->netgame_equipment.count, h2_tag_map.digest_weapons, h2_tag_map.digest_part[0],
		h2_tag_map.digest_part[1], h2_tag_map.digest_part[2], h2_tag_map.digest_part[3], h2_tag_map.digest_part[4]);
	return h2_tag_map.digest;
}

/* (a joiner, halo2_mode.c's join check) the host's files are the other set
of a map measured to play the same: its digest is checked when it comes */
void h2_tag_map_set_other_set(
	boolean other_set)
{
	h2_tag_map.other_set = other_set;
}

boolean h2_tag_map_other_set(void)
{
	return h2_tag_map.other_set;
}
