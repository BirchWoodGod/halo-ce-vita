/*
H2_XBOX_TAGS.C

The Xbox map source's tag translator (h2_map_source.h): an Xbox Halo 2
map's tags whose layout differs from MCC's made again, in MCC's layout, in
the cache's overlay (h2_cache_overlay_alloc) as the map is opened, so the
makers - written against MCC's tags - read them unchanged.

A translation is a table: for a group, its root's MCC size and the spans
copied from the Xbox's struct (MCC offset, Xbox offset, bytes), and the
blocks in it whose elements differ too, each its own struct table. What a
table does not name is zero in MCC's struct; a block a table does not name
keeps the Xbox's elements (its layout the same in both), its pointer copied
with the span that holds it.

Every table was found by matching the same tags of the retail Xbox
maps and MCC maps field by field (a local tool: the values
of each MCC field searched for in the Xbox's struct over every element);
nothing of either program is in it. A table is checked against a tag as it
is applied: an Xbox struct is read whole or the tag is left as it is.

HALO_H2_XBOX_TRANSLATE=0 (h2_cache.c): no tag translated.

The Xbox's gameplay values on MCC's maps (h2_xbox_values_apply): where a
multiplayer tag's value the makers read differs between the Xbox disc's
maps and MCC's (weapon spread, grenade fuses, damage), an MCC map reads the
Xbox's. Found by dumping both maps' tags with HALO_H2_TAG_DUMP and
comparing them; MCC's bytes are written over as they are read
(h2_cache_value_set), the file is left as it is. Multiplayer maps and the
shared map only: the campaign's tags were not compared.
HALO_H2_MCC_VALUES=1 (or all): MCC's own values; a list of kinds -
spread, dual, grenades, melee, bullets - MCC's for those alone.
*/

/* ---------- headers */

#include "h2_cache.h"
#include "h2_map_source.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

void platform_log(const char *format, ...);

#define H2_ALIGN __attribute__((force_align_arg_pointer))

/* ---------- structures */

struct h2x_span
{
	unsigned short mcc, xb, bytes;
};

struct h2x_struct;

struct h2x_block
{
	/* the block field's offset in MCC's struct and in the Xbox's */
	unsigned short mcc, xb;
	struct h2x_struct const *element;
};

struct h2x_struct
{
	unsigned short mcc_size, xb_size;
	struct h2x_span const *spans;
	short span_count;
	struct h2x_block const *blocks;
	short block_count;
};

struct h2x_group
{
	unsigned long group_tag;
	struct h2x_struct const *root;
};

#define H2X_COUNT(a) ((short)(sizeof(a) / sizeof((a)[0])))
#define H2X_STRUCT(mcc_size, xb_size, spans, blocks) { mcc_size, xb_size, spans, H2X_COUNT(spans), blocks, H2X_COUNT(blocks) }
#define H2X_STRUCT_SPANS(mcc_size, xb_size, spans) { mcc_size, xb_size, spans, H2X_COUNT(spans), NULL, 0 }

/* ---------- the tables */

#include "h2_xbox_tags.inc"

/* ---------- private code */

static unsigned long read_le32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static void write_le32(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
}

enum
{
	H2X_MAXIMUM_ELEMENTS = 0x10000,
	H2X_MAXIMUM_DEPTH = 8,
};

static struct
{
	unsigned long structs, bytes, failures;
} h2x_counts;

/* the Xbox's struct at xbox made MCC's into out (mcc_size bytes, zeroed) */
H2_ALIGN static boolean h2x_struct_translate(struct h2_cache *cache, struct h2x_struct const *table, unsigned long xb_address,
	unsigned char *out, int depth)
{
	unsigned char const *in = h2_cache_at(cache, xb_address, table->xb_size);
	short k;

	if (!in || depth > H2X_MAXIMUM_DEPTH)
		return FALSE;
	for (k = 0; k < table->span_count; k++)
	{
		struct h2x_span const *span = &table->spans[k];

		if (span->mcc + span->bytes <= table->mcc_size && span->xb + span->bytes <= table->xb_size)
			memcpy(out + span->mcc, in + span->xb, span->bytes);
	}
	h2x_counts.structs++;
	for (k = 0; k < table->block_count; k++)
	{
		struct h2x_block const *block = &table->blocks[k];
		long count, i;
		unsigned long elements, address;
		unsigned char *made;
		struct h2x_struct const *element = block->element;

		/* (read again: h2_cache_at's bytes are the tag data's, never let go
		for an Xbox map) */
		in = h2_cache_at(cache, xb_address, table->xb_size);
		count = (long)read_le32(in + block->xb);
		elements = read_le32(in + block->xb + 4);
		write_le32(out + block->mcc, 0);
		write_le32(out + block->mcc + 4, 0);
		if (count <= 0 || count > H2X_MAXIMUM_ELEMENTS || !h2_cache_at(cache, elements, (unsigned long)count * element->xb_size))
			continue;
		made = h2_cache_overlay_alloc(cache, (unsigned long)count * element->mcc_size, &address);
		if (!made)
		{
			h2x_counts.failures++;
			continue;
		}
		h2x_counts.bytes += (unsigned long)count * element->mcc_size;
		for (i = 0; i < count; i++)
		{
			if (!h2x_struct_translate(cache, element, elements + (unsigned long)i * element->xb_size,
				made + (unsigned long)i * element->mcc_size, depth + 1))
			{
				h2x_counts.failures++;
			}
		}
		write_le32(out + block->mcc, (unsigned long)count);
		write_le32(out + block->mcc + 4, address);
	}
	return TRUE;
}

/* ---------- public code */

H2_ALIGN void h2_xbox_tags_translate(
	struct h2_cache *cache)
{
	long i, count = h2_cache_tag_count(cache), translated = 0;
	short g;

	if (h2_map_source_kind(cache) != _h2_map_source_xbox)
		return;
	memset(&h2x_counts, 0, sizeof(h2x_counts));
	for (i = 0; i < count; i++)
	{
		struct h2_cache_tag t;

		if (!h2_cache_tag_get(cache, i, &t) || !t.address)
			continue;
		for (g = 0; g < H2X_COUNT(h2x_groups); g++)
		{
			struct h2x_struct const *root = h2x_groups[g].root;
			unsigned char *made;
			unsigned long address;

			if (h2x_groups[g].group_tag != t.group_tag)
				continue;
			made = h2_cache_overlay_alloc(cache, root->mcc_size, &address);
			if (made && h2x_struct_translate(cache, root, t.address, made, 0))
			{
				h2_cache_tag_replace(cache, i, address, root->mcc_size);
				translated++;
			}
			break;
		}
	}
	if (translated)
		platform_log("h2 xbox tags: %s: %ld tags made again in MCC's layout (%lu structs, %lu KB of blocks, %lu not made)",
			h2_cache_name(cache), translated, h2x_counts.structs, h2x_counts.bytes / 1024, h2x_counts.failures);
}

/* ---------- the Xbox's gameplay values on MCC's maps */

struct h2x_value
{
	unsigned long group_tag;
	char const *tag;
	/* (a block's element: the block field's offset in the root, its
	element size and which element; 0, 0, 0 the root) */
	unsigned short block, element_size, element;
	unsigned short offset;
	float xbox_value, mcc_value;
	/* (HALO_H2_MCC_VALUES's name for it) */
	char const *kind;
};

#define H2X_JPT_DAMAGE(tag, lower, upper, mcc_lower, mcc_upper, kind) \
	{ 'jpt!', tag, 0, 0, 0, 0x1C, lower, mcc_lower, kind }, \
	{ 'jpt!', tag, 0, 0, 0, 0x20, upper, mcc_upper, kind }, \
	{ 'jpt!', tag, 0, 0, 0, 0x24, upper, mcc_upper, kind }

/* (Lockout's tags, the Xbox disc's and MCC's; the multiplayer weapons are
the same on every map. Weapon barrels at 0x2D0, 0xEC an element) */
static struct h2x_value const h2x_values[] =
{
	/* the battle rifle's spread: 0.3..0.6 degrees, MCC's 0.1 */
	{ 'weap', "objects\\weapons\\rifle\\battle_rifle\\battle_rifle", 0x2D0, 0xEC, 0, 0x74, 0.0052359877f, 0.0017453292f, "spread" },
	{ 'weap', "objects\\weapons\\rifle\\battle_rifle\\battle_rifle", 0x2D0, 0xEC, 0, 0x78, 0.0104719754f, 0.0017453292f, "spread" },
	/* the plasma rifle's damage dual wielded */
	{ 'weap', "objects\\weapons\\rifle\\plasma_rifle\\plasma_rifle", 0x2D0, 0xEC, 0, 0x64, 0.75f, 0.7f, "dual" },
	/* the grenades' arming time and the plasma grenade's fuse */
	{ 'proj', "objects\\weapons\\grenade\\frag_grenade\\frag_grenade", 0, 0, 0, 0xCC, 1.5f, 1.3f, "grenades" },
	{ 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade", 0, 0, 0, 0xCC, 1.5f, 1.3f, "grenades" },
	{ 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade", 0, 0, 0, 0xD4, 1.5f, 0.9f, "grenades" },
	{ 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade", 0, 0, 0, 0xD8, 1.5f, 0.9f, "grenades" },
	/* the grenades' blasts: radii, damage, what reaches a vehicle's riders */
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x00, 0.75f, 0.5f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x20, 150.0f, 160.0f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x24, 150.0f, 160.0f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x44, 1.0f, 1.5f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x48, 0.5f, 0.75f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x4C, 0.5f, 0.75f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x00, 0.75f, 0.5f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x04, 1.5f, 1.75f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x20, 120.0f, 200.0f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x24, 120.0f, 200.0f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x44, 1.0f, 1.5f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x48, 0.5f, 0.75f, "grenades" },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x4C, 0.5f, 0.75f, "grenades" },
	/* melee, the first hit's (standing its lower bound, running or in the
	air toward the upper): the strike (every gun's), the smash (the rocket
	launcher's, the flag's, the ball's, the bomb's), the slice (the sword's
	swing, the brute shot's blade) */
	H2X_JPT_DAMAGE("objects\\weapons\\damage_effects\\strike_melee", 20.0f, 60.0f, 55.0f, 75.0f, "melee"),
	H2X_JPT_DAMAGE("objects\\weapons\\damage_effects\\smash_melee", 40.0f, 120.0f, 55.0f, 90.0f, "melee"),
	H2X_JPT_DAMAGE("objects\\weapons\\damage_effects\\slice_melee", 70.0f, 70.0f, 90.0f, 120.0f, "melee"),
	/* bullets and the brute shot's grenade */
	H2X_JPT_DAMAGE("objects\\weapons\\pistol\\magnum\\damage_effects\\magnum_bullet", 8.0f, 8.0f, 5.5f, 5.5f, "bullets"),
	{ 'jpt!', "objects\\weapons\\rifle\\smg\\damage_effects\\smg_bullet", 0, 0, 0, 0x20, 4.75f, 4.625f, "bullets" },
	{ 'jpt!', "objects\\weapons\\rifle\\smg\\damage_effects\\smg_bullet", 0, 0, 0, 0x24, 4.75f, 4.625f, "bullets" },
	H2X_JPT_DAMAGE("objects\\weapons\\support_low\\brute_shot\\damage_effects\\shot_grenade_explosion", 25.0f, 50.0f, 30.0f, 60.0f, "bullets"),
};

/* whether kind is one of list's comma-separated names */
static boolean h2x_named(char const *list, char const *kind)
{
	size_t length = strlen(kind);

	while (*list)
	{
		size_t n = strcspn(list, ",");

		if (n == length && !strncmp(list, kind, n))
			return TRUE;
		list += n;
		list += *list == ',';
	}
	return FALSE;
}

H2_ALIGN void h2_xbox_values_apply(
	struct h2_cache *cache)
{
	char const *scenario = h2_cache_scenario_path(cache), *name = h2_cache_name(cache);
	char const *mcc_values = getenv("HALO_H2_MCC_VALUES");
	long k, set = 0, skipped = 0;

	if (!h2_cache_is_mcc(cache) || (mcc_values && (atoi(mcc_values) || !strcmp(mcc_values, "all"))))
		return;
	if (!(name && !strcmp(name, "shared")) && !(scenario && strstr(scenario, "\\multi\\")))
		return;
	for (k = 0; k < H2X_COUNT(h2x_values); k++)
	{
		struct h2x_value const *v = &h2x_values[k];
		long index = h2_cache_tag_find(cache, v->group_tag, v->tag);
		unsigned long address = index != NONE ? h2_cache_tag_own_address(cache, index) : 0, bits;
		float now;

		/* (HALO_H2_MCC_VALUES=melee,grenades: those kinds MCC's) */
		if (mcc_values && *mcc_values && h2x_named(mcc_values, v->kind))
			continue;
		/* (a tag this map lists but a shared map holds: the shared map's own) */
		if (!address)
			continue;
		if (v->block)
		{
			long count;
			unsigned long elements;

			if (!h2_cache_block(cache, address + v->block, v->element_size, &count, &elements) || v->element >= count)
			{
				skipped++;
				continue;
			}
			address = elements + (unsigned long)v->element * v->element_size;
		}
		address += v->offset;
		bits = h2_cache_read32(cache, address);
		memcpy(&now, &bits, sizeof(now));
		/* (only MCC's value as it was compared: a map with its own tuning keeps it) */
		if (fabsf(now - v->mcc_value) > 0.0001f * fmaxf(1.0f, fabsf(v->mcc_value)))
		{
			skipped++;
			continue;
		}
		memcpy(&bits, &v->xbox_value, sizeof(bits));
		if (h2_cache_value_set(cache, address, bits))
			set++;
		else
			skipped++;
	}
	if (set || skipped)
		platform_log("h2 xbox values: %s: %ld of MCC's gameplay values read as the Xbox's, %ld left as they are (HALO_H2_MCC_VALUES=1: none)",
			name ? name : "", set, skipped);
}

