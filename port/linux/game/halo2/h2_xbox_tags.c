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

The Xbox's last title update's gameplay values (h2_xbox_values_apply):
the update sets some of a multiplayer level's tag values as the level loads
(weapon spread, grenade fuses and blasts, melee and bullet damage, Beaver
Creek's teleporter exits). An Xbox map read here would keep the disc's,
so a multiplayer one gets the update's, written into its tag data as it is
opened; MCC's multiplayer maps have them already. HALO_H2_GAMEPLAY (the
setting halo2.gameplay) "disc": the disc's values on every multiplayer map
instead (HALO_H2_MCC_VALUES, set to anything, keeps MCC's - the update's), an MCC map's written over its bytes as they are read
(h2_cache_value_set). The map files are left as they are.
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

/* ---------- the Xbox's last title update's gameplay values */

struct h2x_value
{
	unsigned long group_tag;
	char const *tag;
	/* (a block's element: the block field's offset in the root, its
	element size and which element; 0, 0, 0 the root) */
	unsigned short block, element_size, element;
	unsigned short offset;
	/* the Xbox disc's value (its maps') and the title update's */
	float disc_value, update_value;
	/* (where the update's value is: its default.xbe's file offset) */
	unsigned long xbe_offset;
};

/* The Xbox's last title update (its default.xbe of 2005-03-22) sets these
words of a multiplayer level's tags as the level is loaded - the maps on
the disc, and the downloaded ones, keep the disc's; MCC's multiplayer maps
have the update's in their files, its campaign maps the disc's (the update
leaves the campaign as it was). Each value as the update's code writes it,
found by following its reads from the globals through the tags they name;
the code is not in this file. Weapon barrels at 0x2D0, 0xEC an element. */
static struct h2x_value const h2x_values[] =
{
	/* the battle rifle's spread: 0.3..0.6 degrees on the disc, 0.1 */
	{ 'weap', "objects\\weapons\\rifle\\battle_rifle\\battle_rifle", 0x2D0, 0xEC, 0, 0x74, 0.00523598772f, 0.00174532924f, 0x461774 },
	{ 'weap', "objects\\weapons\\rifle\\battle_rifle\\battle_rifle", 0x2D0, 0xEC, 0, 0x78, 0.0104719754f, 0.00174532924f, 0x461774 },
	/* the melee damage effects' first hits (standing its lower bound, running
	or in the air toward the upper): the slice (the sword's swing, the brute
	shot's blade), the smash (the rocket launcher's, the flag's, the ball's,
	the bomb's), the strike (every other gun's) */
	{ 'jpt!', "objects\\weapons\\damage_effects\\slice_melee", 0, 0, 0, 0x1C, 70.0f, 90.0f, 0x461770 },
	{ 'jpt!', "objects\\weapons\\damage_effects\\slice_melee", 0, 0, 0, 0x20, 70.0f, 120.0f, 0x44D630 },
	{ 'jpt!', "objects\\weapons\\damage_effects\\slice_melee", 0, 0, 0, 0x24, 70.0f, 120.0f, 0x44D630 },
	{ 'jpt!', "objects\\weapons\\damage_effects\\smash_melee", 0, 0, 0, 0x1C, 40.0f, 55.0f, 0x46176C },
	{ 'jpt!', "objects\\weapons\\damage_effects\\smash_melee", 0, 0, 0, 0x20, 120.0f, 90.0f, 0x461770 },
	{ 'jpt!', "objects\\weapons\\damage_effects\\smash_melee", 0, 0, 0, 0x24, 120.0f, 90.0f, 0x461770 },
	{ 'jpt!', "objects\\weapons\\damage_effects\\strike_melee", 0, 0, 0, 0x1C, 20.0f, 55.0f, 0x46176C },
	{ 'jpt!', "objects\\weapons\\damage_effects\\strike_melee", 0, 0, 0, 0x20, 60.0f, 75.0f, 0x461768 },
	{ 'jpt!', "objects\\weapons\\damage_effects\\strike_melee", 0, 0, 0, 0x24, 60.0f, 75.0f, 0x461768 },
	/* the grenades: their blasts' radii, damage and what reaches a vehicle's
	riders; their arming time and the plasma grenade's fuse */
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x00, 0.75f, 0.5f, 0x4614CC },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x20, 150.0f, 160.0f, 0x461760 },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x24, 150.0f, 160.0f, 0x461760 },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x44, 1.0f, 1.5f, 0x4429E8 },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x48, 0.5f, 0.75f, 0x46153C },
	{ 'jpt!', "objects\\weapons\\grenade\\frag_grenade\\damage_effects\\frag_grenade_explosion", 0, 0, 0, 0x4C, 0.5f, 0.75f, 0x46153C },
	{ 'proj', "objects\\weapons\\grenade\\frag_grenade\\frag_grenade", 0, 0, 0, 0xCC, 1.5f, 1.29999995f, 0x46175C },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x00, 0.75f, 0.5f, 0x4614CC },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x04, 1.5f, 1.75f, 0x461764 },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x20, 120.0f, 200.0f, 0x461758 },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x24, 120.0f, 200.0f, 0x461758 },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x44, 1.0f, 1.5f, 0x4429E8 },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x48, 0.5f, 0.75f, 0x46153C },
	{ 'jpt!', "objects\\weapons\\grenade\\plasma_grenade\\damage_effects\\plasma_grenade_explosion", 0, 0, 0, 0x4C, 0.5f, 0.75f, 0x46153C },
	{ 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade", 0, 0, 0, 0xCC, 1.5f, 1.29999995f, 0x46175C },
	{ 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade", 0, 0, 0, 0xD4, 1.5f, 0.899999976f, 0x461594 },
	{ 'proj', "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade", 0, 0, 0, 0xD8, 1.5f, 0.899999976f, 0x461594 },
	/* the magnum's damage, the SMG's, the brute shot's grenade's */
	{ 'jpt!', "objects\\weapons\\pistol\\magnum\\damage_effects\\magnum_bullet", 0, 0, 0, 0x1C, 8.0f, 5.5f, 0x461754 },
	{ 'jpt!', "objects\\weapons\\pistol\\magnum\\damage_effects\\magnum_bullet", 0, 0, 0, 0x20, 8.0f, 5.5f, 0x461754 },
	{ 'jpt!', "objects\\weapons\\pistol\\magnum\\damage_effects\\magnum_bullet", 0, 0, 0, 0x24, 8.0f, 5.5f, 0x461754 },
	{ 'jpt!', "objects\\weapons\\rifle\\smg\\damage_effects\\smg_bullet", 0, 0, 0, 0x20, 4.75f, 4.625f, 0x461750 },
	{ 'jpt!', "objects\\weapons\\rifle\\smg\\damage_effects\\smg_bullet", 0, 0, 0, 0x24, 4.75f, 4.625f, 0x461750 },
	{ 'jpt!', "objects\\weapons\\support_low\\brute_shot\\damage_effects\\shot_grenade_explosion", 0, 0, 0, 0x1C, 25.0f, 30.0f, 0x46160C },
	{ 'jpt!', "objects\\weapons\\support_low\\brute_shot\\damage_effects\\shot_grenade_explosion", 0, 0, 0, 0x20, 50.0f, 60.0f, 0x44D634 },
	{ 'jpt!', "objects\\weapons\\support_low\\brute_shot\\damage_effects\\shot_grenade_explosion", 0, 0, 0, 0x24, 50.0f, 60.0f, 0x44D634 },
	/* the plasma rifle's damage dual wielded */
	{ 'weap', "objects\\weapons\\rifle\\plasma_rifle\\plasma_rifle", 0x2D0, 0xEC, 0, 0x64, 0.75f, 0.699999988f, 0x46162C },
	/* the stationary gun's bounding radius */
	{ 'vehi', "objects\\vehicles\\h_turret_ap\\h_turret_ap", 0, 0, 0, 0x04, 0.419999987f, 0.5f, 0x4614CC },
	/* Beaver Creek: its two teleporters' exits (netgame flags 5 and 6, type
	8) moved 0.75 out from where they stand - the update finds each by the
	disc's point (at the offset given) and moves it */
	{ 'scnr', "scenarios\\multi\\halo\\beavercreek\\beavercreek", 0x118, 0x20, 5, 0x00, 18.3941002f, 19.1441002f, 0x4619B8 },
	{ 'scnr', "scenarios\\multi\\halo\\beavercreek\\beavercreek", 0x118, 0x20, 6, 0x00, -16.4426994f, -17.1926994f, 0x4619B0 },
};

static boolean h2x_same(float a, float b)
{
	return fabsf(a - b) <= 0.0001f * fmaxf(1.0f, fabsf(b));
}

H2_ALIGN void h2_xbox_values_apply(
	struct h2_cache *cache)
{
	char const *scenario = h2_cache_scenario_path(cache), *name = h2_cache_name(cache);
	char const *gameplay = getenv("HALO_H2_GAMEPLAY");
	/* (HALO_H2_MCC_VALUES, the older switch: MCC's numbers, which are the
	update's - "xbox" - whatever kinds it names) */
	boolean disc = gameplay && !strcmp(gameplay, "disc") && !getenv("HALO_H2_MCC_VALUES");
	boolean mcc = h2_cache_is_mcc(cache), debug = getenv("HALO_H2_DEBUG") != NULL;
	long k, set = 0, already = 0, left = 0;

	/* (a multiplayer level's, and MCC's shared map's, which holds the
	multiplayer weapons' tags; the campaign plays the disc's everywhere) */
	if (!(mcc && name && !strcmp(name, "shared")) && !(scenario && strstr(scenario, "\\multi\\")))
		return;
	for (k = 0; k < H2X_COUNT(h2x_values); k++)
	{
		struct h2x_value const *v = &h2x_values[k];
		long index = h2_cache_tag_find(cache, v->group_tag, v->tag);
		unsigned long address = index != NONE ? h2_cache_tag_own_address(cache, index) : 0, bits;
		float now, after, from = disc ? v->update_value : v->disc_value, to = disc ? v->disc_value : v->update_value;

		/* (not this map's tag, or one a shared map holds: that map's own) */
		if (!address)
			continue;
		if (v->block)
		{
			long count;
			unsigned long elements;

			if (!h2_cache_block(cache, address + v->block, v->element_size, &count, &elements) || v->element >= count)
			{
				left++;
				continue;
			}
			address = elements + (unsigned long)v->element * v->element_size;
		}
		address += v->offset;
		bits = h2_cache_read32(cache, address);
		memcpy(&now, &bits, sizeof(now));
		after = now;
		/* (a map with its own tuning - neither value - keeps it) */
		if (h2x_same(now, to))
			already++;
		else if (!h2x_same(now, from))
			left++;
		else
		{
			memcpy(&bits, &to, sizeof(bits));
			if (h2_cache_value_set(cache, address, bits))
			{
				set++;
				after = to;
			}
			else
				left++;
		}
		if (debug && v->block)
			platform_log("h2 gameplay: %s: %s block 0x%X[%u] +0x%X: %g -> %g", name ? name : "", v->tag,
				(unsigned)v->block, (unsigned)v->element, (unsigned)v->offset, (double)now, (double)after);
		else if (debug)
			platform_log("h2 gameplay: %s: %s +0x%X: %g -> %g", name ? name : "", v->tag, (unsigned)v->offset,
				(double)now, (double)after);
	}
	/* (an MCC map, already the update's, says nothing: its shared map opens
	again and again) */
	if (set || left || (debug && already))
		platform_log("h2 gameplay: %s: %s: %ld values set, %ld already so, %ld the map's own", name ? name : "",
			disc ? "the Xbox disc's (halo2.gameplay \"disc\")" : "the Xbox's last title update's", set, already, left);
}

/* ---------- the Xbox's words where MCC's tags differ in play

A Halo 2 game plays by the Xbox's rules whichever files a machine has, so
that players on the two sets play together (h2_tag_map.c) and alike. Most
of what MCC's multiplayer tags change is what is seen and heard; these are
the words that change play, measured on the twelve maps the Xbox shipped
(each MCC tag against the Xbox's, field by field), each set on an MCC map
to the Xbox's as it is opened:
- the ball must be picked up (weap 0x12C bit 7), as the Xbox's;
- the sniper rifle and the beam rifle have their integrated night vision
  (bit 14), as the Xbox's;
- the active camouflage powerup has no collision model (hlmt 0x08), as the
  Xbox's (MCC gives it one: shots and grenades meet it);
- the stationary gun's damage section does not force it to lose its
  vitality ("forces object to lose vitality", instant response flags bit
  25, hlmt new damage info 0x60 > damage sections 0xBC > instant responses
  0x0C, flags at 0x04), as the Xbox's.
HALO_H2_MCC_FLAGS=1 keeps MCC's own. */

struct h2x_flags
{
	unsigned long group_tag;
	char const *tag;
	unsigned short offset;
	unsigned long set, clear;
};

static struct h2x_flags const h2x_flags[] =
{
	{ 'weap', "objects\\weapons\\multiplayer\\ball\\ball", 0x12C, 1UL << 7, 0 },
	{ 'weap', "objects\\weapons\\rifle\\sniper_rifle\\sniper_rifle", 0x12C, 1UL << 14, 0 },
	{ 'weap', "objects\\weapons\\rifle\\beam_rifle\\beam_rifle", 0x12C, 1UL << 14, 0 },
};

static long h2x_flags_said = 0;

static long h2x_flags_word(struct h2_cache *cache, unsigned long address, unsigned long set, unsigned long clear)
{
	unsigned long now = h2_cache_read32(cache, address), after = (now | set) & ~clear;

	return after != now && h2_cache_value_set(cache, address, after) ? 1 : 0;
}

H2_ALIGN void h2_xbox_flags_apply(
	struct h2_cache *cache)
{
	char const *scenario = h2_cache_scenario_path(cache), *name = h2_cache_name(cache);
	long k, set = 0, index;
	unsigned long address;

	if (!h2_cache_is_mcc(cache) || (getenv("HALO_H2_MCC_FLAGS") && atoi(getenv("HALO_H2_MCC_FLAGS"))))
		return;
	if (!(name && !strcmp(name, "shared")) && !(scenario && strstr(scenario, "\\multi\\")))
		return;
	/* (an MCC Workshop item's map, or its own shared.map: its author's
	words stay. These words are written whatever they hold - unlike
	h2_xbox_values_apply's, which change only a value that is stock MCC's -,
	so an author's change to one of them would be lost) */
	if (h2_cache_is_workshop(cache))
		return;
	for (k = 0; k < H2X_COUNT(h2x_flags); k++)
	{
		index = h2_cache_tag_find(cache, h2x_flags[k].group_tag, h2x_flags[k].tag);
		address = index != NONE ? h2_cache_tag_own_address(cache, index) : 0;
		if (address)
			set += h2x_flags_word(cache, address + h2x_flags[k].offset, h2x_flags[k].set, h2x_flags[k].clear);
	}
	/* (the active camouflage's collision model: none) */
	index = h2_cache_tag_find(cache, 'hlmt', "objects\\powerups\\active_camouflage\\active_camouflage");
	address = index != NONE ? h2_cache_tag_own_address(cache, index) : 0;
	if (address && h2_cache_read32(cache, address + 0x0C) != 0xFFFFFFFFUL &&
		h2_cache_value_set(cache, address + 0x0C, 0xFFFFFFFFUL))
	{
		set++;
	}
	/* (the stationary gun's instant responses) */
	index = h2_cache_tag_find(cache, 'hlmt', "objects\\vehicles\\h_turret_ap\\h_turret_ap");
	address = index != NONE ? h2_cache_tag_own_address(cache, index) : 0;
	if (address)
	{
		long info_count, section_count, response_count, i, j, r;
		unsigned long infos, sections, responses;

		if (h2_cache_block(cache, address + 0x60, 0xF8, &info_count, &infos))
		{
			for (i = 0; i < info_count; i++)
			{
				if (!h2_cache_block(cache, infos + 0xF8 * (unsigned long)i + 0xBC, 0x38, &section_count, &sections))
					continue;
				for (j = 0; j < section_count; j++)
				{
					if (!h2_cache_block(cache, sections + 0x38 * (unsigned long)j + 0x0C, 0x50, &response_count, &responses))
						continue;
					for (r = 0; r < response_count; r++)
						set += h2x_flags_word(cache, responses + 0x50 * (unsigned long)r + 0x04, 0, 1UL << 25);
				}
			}
		}
	}
	/* (MCC's shared map, opened again and again, says it once) */
	if (set && !(name && !strcmp(name, "shared") && h2x_flags_said++))
		platform_log("h2 gameplay: %s: %ld words set to the Xbox's (its ball, scopes' night vision, camouflage, stationary gun)",
			name ? name : "", set);
}
