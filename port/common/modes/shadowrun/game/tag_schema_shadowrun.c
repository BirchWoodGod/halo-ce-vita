/*
TAG_SCHEMA_SHADOWRUN.C

The Shadowrun prototype's own tag groups (tag_schema.h), and the
references it put in the padding of three of Halo's: a weapon's weapon
data ('srwd', at 0x364), a biped's unit data ('srud', 0x45C) and an actor
variant's actions ('srac', 0x34). Read from both builds' maps (the 2004
arenas, sp2 and 2005's missionlet): every root is the same size in both,
and the 2005 build only fills fields that are zero in 2004's tags (more
references, a block in the second tech's tag), so one schema is both
builds'. What the schemas name are the fields that hold a pointer or a
tag: references, blocks and their elements; plain numbers are not listed.

Used by the Shadowrun layout (tag_schema_groups.c), so its maps' own
tags are checked as Halo's are, and by the tags brought in from its 2005
map (shadowrun_content.c, through forge_ai_tags.c), which follow and move
these references and blocks as any other.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "../../../../linux/game/tag_schema.h"

#include <string.h>

/* ---------- macros */

/* a reference at offset (any of groups, NONE allowed) */
#define SR_REFERENCE(offset, ...) \
	{ _tag_schema_reference, 16, 1, FLAG(_tag_schema_none_bit), (offset), 0, 0, 0, \
		TAG_SCHEMA_GROUPS(__VA_ARGS__), NULL, "reference " #offset }
/* count references one after another */
#define SR_REFERENCES(offset, count, ...) \
	{ _tag_schema_reference, 16, (count), FLAG(_tag_schema_none_bit), (offset), 0, 0, 0, \
		TAG_SCHEMA_GROUPS(__VA_ARGS__), NULL, "references " #offset }
#define SR_BLOCK(offset, definition, maximum) \
	{ _tag_schema_block, 12, 1, 0, (offset), (maximum), 0, 0, &(definition), NULL, "block " #offset }

enum
{
	/* (a block's most elements where the game has no array of them: its
	tags have five, one for each level or race) */
	SHADOWRUN_BLOCK_MAXIMUM = 32,
	/* the races (its enum: human, troll, elf, dwarf, hologram) */
	SHADOWRUN_MAXIMUM_RACES = 5,
};

/* ---------- plain elements (levels: numbers only) */

static struct tag_schema_field const shadowrun_plain_fields[] = { TAG_SCHEMA_END };

static struct tag_schema_definition const shadowrun_level_schema = { "shadowrun_level", 0x200, shadowrun_plain_fields };
/* (a weapon data's levels) */
static struct tag_schema_definition const shadowrun_weapon_level_schema =
	{ "shadowrun_weapon_level", 0x600, shadowrun_plain_fields };

/* ---------- srwd: weapon data */

static struct tag_schema_field const shadowrun_weapon_data_fields[] =
{
	SR_REFERENCES(0x200, 2, 'jpt!'),
	SR_BLOCK(0x500, shadowrun_weapon_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	/* (its smart version: another weapon data) */
	SR_REFERENCE(0x50C, 'srwd'),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_weapon_data_schema =
	{ "shadowrun_weapon_data", 0x600, shadowrun_weapon_data_fields };

/* ---------- srac: an actor's actions */

static struct tag_schema_field const shadowrun_actions_fields[] =
{
	SR_REFERENCE(0x818, 'actv'),
	SR_REFERENCE(0x1004, 'obje'),
	SR_REFERENCE(0x1014, 'effe'),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_actions_schema =
	{ "shadowrun_actions", 0x1400, shadowrun_actions_fields };

/* ---------- srud: unit data */

/* a race (0xA00): its head, its effects, and a block the dwarf has */
static struct tag_schema_field const shadowrun_race_fields[] =
{
	SR_REFERENCE(0x104, 'obje'),
	SR_REFERENCE(0x12C, 'jpt!'),
	SR_REFERENCE(0x13C, 'effe'),
	SR_REFERENCE(0x300, 'jpt!'),
	SR_REFERENCE(0x310, 'effe'),
	SR_REFERENCE(0x33C, 'jpt!'),
	SR_BLOCK(0x35C, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_race_schema = { "shadowrun_race", 0xA00, shadowrun_race_fields };

static struct tag_schema_field const shadowrun_unit_data_fields[] =
{
	SR_REFERENCE(0x100, 'm1ed'),
	SR_REFERENCE(0x110, 'm2ed'),
	SR_REFERENCE(0x120, 'm3ed'),
	SR_REFERENCE(0x130, 't1ed'),
	SR_REFERENCE(0x140, 't2ed'),
	SR_REFERENCE(0x150, 't3ed'),
	SR_BLOCK(0x160, shadowrun_race_schema, SHADOWRUN_MAXIMUM_RACES),
	SR_REFERENCE(0x220, 'srwd'),
	SR_REFERENCE(0x400, 'wphi'),
	SR_REFERENCES(0x410, 2, 'bitm'),
	/* its weapons: eight in 2004, the ninth (0x4B0, the Rifle) 2005's */
	SR_REFERENCES(0x430, 9, 'weap'),
	SR_REFERENCE(0x4F0, 'buym'),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_unit_data_schema =
	{ "shadowrun_unit_data", 0x600, shadowrun_unit_data_fields };

/* ---------- buym: the buy menu's sounds */

static struct tag_schema_field const shadowrun_buy_menu_fields[] =
{
	SR_REFERENCES(0x0, 25, 'snd!'),
	SR_REFERENCES(0x6D0, 4, 'snd!'),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_buy_menu_schema =
	{ "shadowrun_buy_menu", 0x7D0, shadowrun_buy_menu_fields };

/* ---------- m1ed, m2ed, m3ed: the magic's three tags */

static struct tag_schema_field const shadowrun_magic1_fields[] =
{
	SR_REFERENCE(0x90, 'effe'), SR_REFERENCE(0xA0, 'jpt!'), SR_REFERENCE(0xB0, 'effe'), SR_REFERENCE(0xC0, 'jpt!'),
	SR_REFERENCE(0xD0, 'effe'), SR_REFERENCE(0xE0, 'jpt!'),
	SR_BLOCK(0xF0, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x180, 'jpt!'), SR_REFERENCE(0x190, 'effe'), SR_REFERENCE(0x1A0, 'obje'), SR_REFERENCE(0x1B0, 'effe'),
	SR_BLOCK(0x1E0, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x1EC, 'jpt!'),
	SR_REFERENCE(0x280, 'obje'),
	SR_REFERENCE(0x2B8, 'obje'), SR_REFERENCE(0x2C8, 'jpt!'), SR_REFERENCE(0x2D8, 'effe'), SR_REFERENCE(0x2E8, 'jpt!'),
	SR_REFERENCE(0x2F8, 'effe'),
	SR_BLOCK(0x30C, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_magic1_schema = { "shadowrun_magic1", 0x700, shadowrun_magic1_fields };

static struct tag_schema_field const shadowrun_magic2_fields[] =
{
	SR_REFERENCE(0x80, 'jpt!'), SR_REFERENCE(0x90, 'effe'), SR_REFERENCE(0xD0, 'effe'), SR_REFERENCE(0xE0, 'jpt!'),
	SR_REFERENCE(0xF4, 'obje'),
	SR_BLOCK(0x108, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	/* (2005's: its Resurrection's growing object and effects) */
	SR_REFERENCE(0x118, 'obje'), SR_REFERENCE(0x128, 'jpt!'), SR_REFERENCE(0x138, 'jpt!'), SR_REFERENCE(0x150, 'jpt!'),
	SR_REFERENCE(0x180, 'obje'),
	SR_REFERENCE(0x1D8, 'jpt!'), SR_REFERENCE(0x1E8, 'obje'), SR_REFERENCE(0x1F8, 'jpt!'), SR_REFERENCE(0x208, 'effe'),
	SR_BLOCK(0x218, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x2B0, 'effe'), SR_REFERENCE(0x2C0, 'jpt!'), SR_REFERENCE(0x2D4, 'obje'), SR_REFERENCE(0x2E4, 'jpt!'),
	SR_REFERENCE(0x2F4, 'effe'),
	SR_BLOCK(0x308, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x314, 'ustr'),
	SR_REFERENCE(0x328, 'jpt!'), SR_REFERENCE(0x338, 'jpt!'),
	SR_REFERENCE(0x380, 'obje'),
	SR_REFERENCE(0x3C4, 'jpt!'), SR_REFERENCE(0x3D4, 'obje'), SR_REFERENCE(0x3E4, 'jpt!'), SR_REFERENCE(0x3F4, 'effe'),
	SR_REFERENCE(0x404, 'effe'),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_magic2_schema = { "shadowrun_magic2", 0x700, shadowrun_magic2_fields };

static struct tag_schema_field const shadowrun_magic3_fields[] =
{
	SR_REFERENCE(0x84, 'jpt!'), SR_REFERENCE(0x94, 'effe'), SR_REFERENCE(0xA8, 'jpt!'), SR_REFERENCE(0xB8, 'effe'),
	SR_BLOCK(0xCC, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	/* (2005's: its spirit's biped and sounds) */
	SR_REFERENCE(0xD8, 'unit'), SR_REFERENCES(0xE8, 2, 'snd!'),
	SR_REFERENCE(0x298, 'jpt!'), SR_REFERENCES(0x2A8, 2, 'effe'),
	SR_BLOCK(0x2C8, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_magic3_schema = { "shadowrun_magic3", 0x700, shadowrun_magic3_fields };

/* ---------- t1ed, t2ed, t3ed: the tech's three tags */

static struct tag_schema_field const shadowrun_tech1_fields[] =
{
	SR_REFERENCE(0x90, 'effe'), SR_REFERENCE(0xA0, 'jpt!'), SR_REFERENCE(0xB0, 'effe'), SR_REFERENCE(0xC0, 'jpt!'),
	SR_REFERENCE(0xD0, 'effe'), SR_REFERENCE(0xE0, 'jpt!'),
	SR_BLOCK(0x188, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x1A0, 'effe'), SR_REFERENCE(0x1B0, 'jpt!'), SR_REFERENCE(0x1C0, 'effe'), SR_REFERENCE(0x1D0, 'jpt!'),
	SR_BLOCK(0x290, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x29C, 'obje'),
	SR_BLOCK(0x484, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_BLOCK(0x584, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_tech1_schema = { "shadowrun_tech1", 0x800, shadowrun_tech1_fields };

static struct tag_schema_field const shadowrun_tech2_fields[] =
{
	SR_BLOCK(0x88, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	/* (2005's: the Grapple's levels, its projectile, its line's scenery,
	its effects) */
	SR_BLOCK(0x180, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x18C, 'obje'), SR_REFERENCE(0x19C, 'obje'),
	SR_REFERENCES(0x1C0, 11, 'effe'),
	SR_REFERENCE(0x288, 'obje'),
	SR_BLOCK(0x298, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCES(0x384, 2, 'effe'),
	SR_BLOCK(0x484, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x5B4, 'effe'), SR_REFERENCE(0x5C4, 'jpt!'), SR_REFERENCE(0x5D4, 'obje'), SR_REFERENCE(0x5E4, 'jpt!'),
	SR_REFERENCE(0x5F4, 'effe'),
	SR_BLOCK(0x604, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_tech2_schema = { "shadowrun_tech2", 0x800, shadowrun_tech2_fields };

static struct tag_schema_field const shadowrun_tech3_fields[] =
{
	SR_REFERENCES(0x380, 2, 'obje'),
	SR_REFERENCE(0x3A0, 'jpt!'), SR_REFERENCE(0x3B0, 'effe'), SR_REFERENCE(0x3E4, 'jpt!'),
	SR_BLOCK(0x3F4, shadowrun_level_schema, SHADOWRUN_BLOCK_MAXIMUM),
	SR_REFERENCE(0x404, 'jpt!'), SR_REFERENCE(0x418, 'effe'), SR_REFERENCE(0x428, 'jpt!'), SR_REFERENCE(0x438, 'effe'),
	/* (2005's: the anti-magic grenade's lightning, Halo's 'elec') */
	SR_REFERENCE(0x450, 'elec'),
	TAG_SCHEMA_END
};
static struct tag_schema_definition const shadowrun_tech3_schema = { "shadowrun_tech3", 0x800, shadowrun_tech3_fields };

/* ---------- Halo's groups with a reference in their padding */

/* (each the Halo root as a structure at 0, then the reference: filled in
at the start, as Halo's schemas are their files' own) */
static struct tag_schema_field shadowrun_weapon_fields[] =
{
	{ _tag_schema_struct, 0, 1, 0, 0, 0, 0, 0, NULL, NULL, "weapon" },
	SR_REFERENCE(0x364, 'srwd'),
	TAG_SCHEMA_END
};
static struct tag_schema_field shadowrun_biped_fields[] =
{
	{ _tag_schema_struct, 0, 1, 0, 0, 0, 0, 0, NULL, NULL, "biped" },
	SR_REFERENCE(0x45C, 'srud'),
	TAG_SCHEMA_END
};
static struct tag_schema_field shadowrun_actor_variant_fields[] =
{
	{ _tag_schema_struct, 0, 1, 0, 0, 0, 0, 0, NULL, NULL, "actor_variant" },
	SR_REFERENCE(0x34, 'srac'),
	TAG_SCHEMA_END
};
static struct tag_schema_definition shadowrun_weapon_schema = { "shadowrun_weapon", 0, shadowrun_weapon_fields };
static struct tag_schema_definition shadowrun_biped_schema = { "shadowrun_biped", 0, shadowrun_biped_fields };
static struct tag_schema_definition shadowrun_actor_variant_schema =
	{ "shadowrun_actor_variant", 0, shadowrun_actor_variant_fields };

/* ---------- globals */

/* (before Halo's in the Shadowrun layout's lists: the first found is
taken) */
static struct tag_schema_group tag_schema_shadowrun_groups[] =
{
	{ 'srwd', { NONE, NONE }, &shadowrun_weapon_data_schema },
	{ 'srac', { NONE, NONE }, &shadowrun_actions_schema },
	{ 'srud', { NONE, NONE }, &shadowrun_unit_data_schema },
	{ 'buym', { NONE, NONE }, &shadowrun_buy_menu_schema },
	{ 'm1ed', { NONE, NONE }, &shadowrun_magic1_schema },
	{ 'm2ed', { NONE, NONE }, &shadowrun_magic2_schema },
	{ 'm3ed', { NONE, NONE }, &shadowrun_magic3_schema },
	{ 't1ed', { NONE, NONE }, &shadowrun_tech1_schema },
	{ 't2ed', { NONE, NONE }, &shadowrun_tech2_schema },
	{ 't3ed', { NONE, NONE }, &shadowrun_tech3_schema },
	{ 'weap', { 'item', 'obje' }, NULL },
	{ 'bipd', { 'unit', 'obje' }, NULL },
	{ 'actv', { NONE, NONE }, NULL },
	{ 0, { 0, 0 }, NULL }
};

struct tag_schema_group const *const tag_schema_shadowrun_group_lists[] =
{
	tag_schema_shadowrun_groups,
	tag_schema_object_groups,
	tag_schema_model_groups,
	tag_schema_collision_groups,
	tag_schema_render_groups,
	tag_schema_effect_groups,
	tag_schema_scenario_groups,
	NULL
};

/* ---------- private code */

static struct tag_schema_group const *halo_group(
	unsigned long group_tag)
{
	struct tag_schema_group const *group;

	for (group = tag_schema_object_groups; group->group_tag; group++)
	{
		if (group->group_tag == group_tag)
			return group;
	}
	return NULL;
}

/* a wrapper made Halo's root (its size) with the reference after it; a
group Halo has no schema of left out (NULL: no schema) */
static void wrap(
	struct tag_schema_definition *wrapper,
	struct tag_schema_field *fields,
	unsigned long group_tag,
	short entry)
{
	struct tag_schema_group const *halo = halo_group(group_tag);

	if (!halo || !halo->definition)
		return;
	fields[0].definition = halo->definition;
	fields[0].size = (short)halo->definition->size;
	wrapper->size = halo->definition->size;
	tag_schema_shadowrun_groups[entry].parent_group_tags[0] = halo->parent_group_tags[0];
	tag_schema_shadowrun_groups[entry].parent_group_tags[1] = halo->parent_group_tags[1];
	tag_schema_shadowrun_groups[entry].definition = wrapper;
}

/* (at the start, before any map is checked) */
__attribute__((constructor)) static void tag_schema_shadowrun_initialize(
	void)
{
	short entry;

	for (entry = 0; tag_schema_shadowrun_groups[entry].group_tag; entry++)
	{
		switch (tag_schema_shadowrun_groups[entry].group_tag)
		{
		case 'weap':
			wrap(&shadowrun_weapon_schema, shadowrun_weapon_fields, 'weap', entry);
			break;
		case 'bipd':
			wrap(&shadowrun_biped_schema, shadowrun_biped_fields, 'bipd', entry);
			break;
		case 'actv':
			wrap(&shadowrun_actor_variant_schema, shadowrun_actor_variant_fields, 'actv', entry);
			break;
		}
	}
}
