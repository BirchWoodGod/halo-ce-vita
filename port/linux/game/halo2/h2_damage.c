/* Rules 1-3 and the shield's recharge are checked against Kirk's Halo 2
decompilation (Halo 2: kirklandsig/halo2-decompiled, src/ paths; credit KirkLazarus and
contributors) and match it:
  rule 1: weapons/damage.cpp:482 damage_get_armor_multiplier @0xd5bc0 (each
        damage group's modifier for each of the two armors, multiplied; a
        pair the table lacks counts as 1);
  rule 2: weapons/damage.cpp:1701 damage_apply_to_shield @0xd9110 (the
        overflow divided by the shield's multiplier into the body);
        k_damage_region_unshielded 0x100 (damage.cpp:392, used at :3247);
  rule 3: k_damage_region_lethal 0x80 (damage.cpp:392), damage.cpp:2002
        damage_region_is_lethal, :2012 damage_apply_to_body @0xd8cb0;
  recharge and overshield: weapons/damage.cpp:3867 object_advance_timers
        (overshield +1 a second to 3, multiplayer drain of 2 over 90 s,
        damage.cpp:119-123); :619 object_start_shield_overcharge @0xd6af0.
Rules 4-6 are not yet checked against it (rule 6's transfer half is
damage.cpp:3369 damage_propagate_to_riders, rule 5's exit :3791
damage_on_vehicle_exit @0xdb670); each is kept as it is until it is,
or until it is observed - the real game (MCC, or the H2EK's tag test run
as a program) against this port on the retail maps.
1) the damage table: a damage effect's damage groups' modifier for each
of the struck material's two armors (general, specific), multiplied.
        Observe: shots to kill each character with each weapon in MCC
        against here (and the published counts); one weapon on the Hunter's
        armor and its back.
2) a shield's overflow reaches the body as raw damage (divided by the
        shield's multiplier); 0x100 sections ignore shields. Observe: a shot
        that ends a shield: the body damage it leaves, read in the H2EK tag
        test against here.
3) the head test: a section flagged 0x80 takes the headshot. Observe:
        headshots with a sniper and a BR on each character class in MCC;
        which regions kill.
4) a body's regeneration: damage past its minimum stuns it for its stun
        time, then it recharges at its rate to its recharge fraction.
        Observe: a hurt Marine's or player's health over time in the tag
        test (no shield: a Flood carrier form's).
5) the riders rule: a vehicle with a living rider (in its seats or its
        turret's) does not die; its body held at none, it dies when the last
        rider dies in it, and is whole again to a quarter when the last
        rider gets out alive. Observe: shoot a manned Warthog to nothing in
        MCC, then kill or eject the riders.
6) damage to riders: a rider hit takes its seat's direct scale times
        the effect's; a vehicle hit passes its damage to each rider with a
        seat entry, the seat's transfer scale (maximum within its fall-off
        radius of the origin, else minimum) times the effect's. Observe: a
        Warthog gunner's and driver's health after rockets near and far from
        them in MCC.
Confirmed (the retail Xbox game against this
port): rule 2 (a Spartan's shield at 4 hit by a
  6-point BR round: shield 0, body -2, both games), the head (shields down, a
  BR round on the head kills; shields up, 6 to the shield, both games: rule 3),
and rule 1 for the BR, SMG, needle, plasma pistol on a Spartan's shield (6,
  4.75, 1.5, 10.5) and the shield's recharge (151 ticks after the last
  damage, 1/60 a tick). Rules 4 to 6 still open. */

/*
H2_DAMAGE.C

port: Halo 2's damage model on a Halo 2 level (h2_damage.h says what is
where). Halo 2's numbers come from the player's own MCC maps: a model's
damage info (hlmt), the globals' damage table and global materials (matg),
a damage effect's damage groups (jpt!). The rules (not yet confirmed: the
table, the shield, the head, the recharge) are on this
engine's damage.c. A vehicle with a living rider does not die: its
body held at none, it dies once its last rider dies in it and is whole
again to a quarter once its last rider gets out alive.

HALO_H2_DAMAGE_LOG: each damage a Halo 2 level's biped takes, logged (its
damage effect, shield and body before and after).
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "math/periodic_functions.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_model_definitions.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/biped_definitions.h"
#include "units/unit_definitions.h"
#include "units/units.h"

#include "h2_cache.h"
#include "h2_damage.h"
#include "h3_level.h"
#include "../halo3/h3_damage_response.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HALO_LINUX
#include "render_epoch.h" /* HALO_ENV_ONCE */
#endif

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
extern unsigned long halo_map_generation;

/* ---------- constants */

enum
{
	/* the hlmt: its damage info block (0xF8 an element) */
	H2D_HLMT_DAMAGE_INFO = 0x60,
	H2D_DAMAGE_INFO_SIZE = 0xF8,
	/* the bipd/vehi: its model */
	H2D_OBJECT_MODEL = 0x34,
	/* the globals: the damage table (a block of one: its groups' block),
	the global materials (0xB4 each: name, general armor 0x10, specific
	armor 0x14) */
	H2D_GLOBALS_DAMAGE_TABLE = 0xD0,
	H2D_GLOBALS_MATERIALS = 0x150,
	H2D_GLOBAL_MATERIAL_SIZE = 0xB4,
	/* a damage effect's damage groups (general, specific) */
	H2D_DAMAGE_GENERAL = 0x50,
	H2D_DAMAGE_SPECIFIC = 0x54,
	/* (the game) vehicles held alive by their riders at once, and the
	riders of one counted */
	H2D_MAXIMUM_HELD = 32,
	H2D_MAXIMUM_RIDERS = 16,
};

/* each species' biped and the material types this engine's tags give its
body and shield (the Elite's are the stock Elite's - its blood and its
shield's hits, h2_biped.c and h2_effects.c; the Spartan's the stock
cyborg's); a damage effect made from Halo 2's has Halo 2's multipliers
for these, the species' own armor's */
static struct
{
	char const *name;
	char const *biped;
	short material_types[NUMBER_OF_H2_DAMAGE_LAYERS];
} const h2d_species[NUMBER_OF_H2_DAMAGE_SPECIES] =
{
	{ "spartan", "objects\\characters\\masterchief\\masterchief_mp", { _material_cyborg, _material_cyborg_energy_shield } },
	{ "elite", "objects\\characters\\elite\\elite_mp", { _material_elite, _material_elite_energy_shield } },
};

/* the armor classes of Halo 2's characters that are none of the species
(the Hunter, Brute, Grunt, Jackal, Marine, Drone, Sentinel, Enforcer, Flood,
the campaign's Elite and Prophets...): a class is one pair of armors of the
damage table (a global material's general and specific armor),
each named here by a global material that has it. The
level builder gives each collision material of such a character its class
(h2_biped.c, damage_resistance_material.pad = class + 1) and each damage
effect made from Halo 2's the damage table's multiplier for every class
(struct h2_class_modifiers, damage.c): this engine's material types are too
few for them (the surfaces, species and vehicles hold most). The classes
are the pairs the characters' hlmts name, 18 of the 24 */
static char const *const h2d_class_materials[] =
{
	"energy_shield_thin_cov",                   /* 0: the Elite's, Prophets', Master Chief's shields */
	"soft_organic_flesh_grunt",                 /* 1: Grunt, Jackal, Marine, Drone flesh */
	"soft_tough_armor_hum_kevlar",              /* 2: the Marine's armor: no armor, x1 */
	"hard_metal_thick_for",                     /* 3: the Enforcer's metal */
	"tough_organic_flesh_brute",                /* 4: Brute flesh and armor */
	"energy_holo_cov",                          /* 5: holograms */
	"hard_metal_thin_cov_elite",                /* 6: Elite, Marine, Prophet armor */
	"tough_organic_flesh_brute_tartarus",       /* 7 */
	"hard_metal_thin_cov_grunt",                /* 8: the Grunt's pack */
	"tough_floodflesh",                         /* 9: Flood combat, carrier and infection forms */
	"hard_floodflesh_juggernaut",               /* 10 */
	"energy_shield_thick_cov_jackal",           /* 11: the Jackal's shield */
	"hard_metal_thin_for_sentinel_enforcer",    /* 12 */
	"energy_shield_invincible",                 /* 13 */
	"brittle_elec_for_sentinel",                /* 14 */
	"hard_metal_solid_cov_hunter",              /* 15: the Hunter's armor */
	"soft_organic_flesh_hunter",                /* 16: the Hunter's belly and back */
	"hard_metal_thin_for_sentinel",             /* 17: the Sentinels' metal */
};

/* the material type of this engine's a class's collision material takes for
its hit effects (the Hunter's own; NONE: the stock model's) */
short h2_damage_class_effect_type(short armor_class)
{
	return armor_class == 15 ? _material_hunter_armor : armor_class == 16 ? _material_hunter_skin : NONE;
}

/* Halo 2's vehicles' armor (their hlmt's damage info's material, the damage
table's armor by it) on this engine's: each vehicle's collision materials
take one material type (h2_vehicles.c), its own, whose material modifiers a
damage effect made from Halo 2's has the damage table's multiplier for. The
material types are ones no Halo 2 level's object has otherwise (the
Scorpion's and the Wraith's armor is Halo 2's solid metal, which bullets,
plasma and melee do not hurt and grenades a quarter; the others' thick
metal); two vehicles share a type only when their armor is the same (the
Banshee and Spectre the Ghost's: h2_damage_modifiers_write checks) */
static struct
{
	char const *name;           /* (h2_vehicles.c's netgame name, its beginning) */
	char const *model;          /* its hlmt */
	short material_type;
} const h2d_vehicles[] =
{
	{ "warthog", "objects\\vehicles\\warthog\\warthog", _material_thick_metal },
	{ "ghost", "objects\\vehicles\\ghost\\ghost", _material_hollow_metal },
	{ "h_turret_ap", "objects\\vehicles\\h_turret_ap\\h_turret_ap", _material_thin_metal },
	{ "h_turret_mp", "objects\\weapons\\fixed\\h_turret_mp\\h_turret_mp", _material_thin_metal },
	{ "scorpion", "objects\\vehicles\\scorpion\\scorpion", _material_sentinel },
	{ "wraith", "objects\\vehicles\\wraith\\wraith", _material_monitor },
	{ "banshee", "objects\\vehicles\\banshee\\banshee", _material_hollow_metal },
	{ "spectre", "objects\\vehicles\\spectre\\spectre", _material_hollow_metal },
	{ "c_turret_mp", "objects\\weapons\\fixed\\plasma_cannon\\plasma_cannon", _material_hunter_shield },
	{ "c_turret_ap", "objects\\vehicles\\c_turret_ap\\c_turret_ap", _material_engineer_force_field },
	{ "creep", "objects\\vehicles\\creep\\creep", _material_hollow_metal },
	{ "cov_guntower_turret", "scenarios\\objects\\covenant\\military\\cov_guntower\\cov_guntower_turret\\cov_guntower_turret",
		_material_hunter_shield },
};

/* ---------- private code (the builder) */

H2_ALIGN static float h2d_real(struct h2_cache *cache, unsigned long address)
{
	unsigned long bits = h2_cache_read32(cache, address);
	float value;

	memcpy(&value, &bits, sizeof(value));
	return value;
}

H2_ALIGN static unsigned long h2d_globals(struct h2_cache *cache)
{
	long matg = h2_cache_tag_find(cache, 'matg', "globals\\globals");
	struct h2_cache_tag t;

	return matg != NONE && h2_cache_tag_get(cache, matg, &t) ? t.address : 0;
}

/* a global material's (by name) armor: its general and specific armor's
string ids; FALSE: no such material */
H2_ALIGN static boolean h2d_armor(struct h2_cache *cache, unsigned long globals, unsigned long material, unsigned long armor[2])
{
	long count, i;
	unsigned long elements;

	if (!globals || !h2_cache_block(cache, globals + H2D_GLOBALS_MATERIALS, H2D_GLOBAL_MATERIAL_SIZE, &count, &elements))
		return FALSE;
	for (i = 0; i < count; i++)
	{
		unsigned long at = elements + H2D_GLOBAL_MATERIAL_SIZE * i;

		if (h2_cache_read32(cache, at) == material)
		{
			armor[0] = h2_cache_read32(cache, at + 0x10);
			armor[1] = h2_cache_read32(cache, at + 0x14);
			return TRUE;
		}
	}
	return FALSE;
}

/* the damage table's multiplier for damage groups on armors (each
group's modifier for each armor, multiplied; Halo 2: kirklandsig/halo2-decompiled
weapons/damage.cpp:482 damage_get_armor_multiplier @0xd5bc0) */
H2_ALIGN static float h2d_table(struct h2_cache *cache, unsigned long globals, unsigned long const groups[2], unsigned long const armor[2])
{
	long table_count, group_count, i, j, k;
	unsigned long table, group_elements;
	float result = 1.0f;

	if (!h2_cache_block(cache, globals + H2D_GLOBALS_DAMAGE_TABLE, 0x8, &table_count, &table) || table_count < 1 ||
		!h2_cache_block(cache, table, 0xC, &group_count, &group_elements))
	{
		return 1.0f;
	}
	for (i = 0; i < 2; i++)
	{
		for (j = 0; j < group_count; j++)
		{
			unsigned long group = group_elements + 0xC * j;
			long modifier_count;
			unsigned long modifiers;

			if (h2_cache_read32(cache, group) != groups[i])
				continue;
			if (h2_cache_block(cache, group + 4, 0x8, &modifier_count, &modifiers))
			{
				for (k = 0; k < 2; k++)
				{
					long m;

					for (m = 0; m < modifier_count; m++)
					{
						if (h2_cache_read32(cache, modifiers + 0x8 * m) == armor[k])
						{
							result *= h2d_real(cache, modifiers + 0x8 * m + 4);
							break;
						}
					}
				}
			}
			break;
		}
	}
	return result;
}


/* ---------- public code (the builder) */

char const *h2_damage_species_biped(short species)
{
	return species >= 0 && species < NUMBER_OF_H2_DAMAGE_SPECIES ? h2d_species[species].biped : "";
}

short h2_damage_species_named(char const *name)
{
	short s;

	for (s = 0; name && s < NUMBER_OF_H2_DAMAGE_SPECIES; s++)
	{
		if (!strcmp(name, h2d_species[s].name))
			return s;
	}
	return NONE;
}

short h2_damage_player_material_type(short species, short layer)
{
	if (species < 0 || species >= NUMBER_OF_H2_DAMAGE_SPECIES || layer < 0 || layer >= NUMBER_OF_H2_DAMAGE_LAYERS)
		return NONE;
	return h2d_species[species].material_types[layer];
}

H2_ALIGN boolean h2_damage_info_read(struct h2_cache *cache, long object_tag, struct h2_damage_info *info)
{
	struct h2_cache_tag t, model;
	long model_tag, count;
	unsigned long elements;

	memset(info, 0, sizeof(*info));
	if (object_tag == NONE || !h2_cache_tag_get(cache, object_tag, &t) ||
		(model_tag = h2_cache_reference(cache, t.address + H2D_OBJECT_MODEL)) == NONE || !h2_cache_tag_get(cache, model_tag, &model) ||
		!h2_cache_block(cache, model.address + H2D_HLMT_DAMAGE_INFO, H2D_DAMAGE_INFO_SIZE, &count, &elements) || count < 1)
	{
		return FALSE;
	}
	info->body_material = h2_cache_read32(cache, elements + 0x04);
	info->body_vitality = h2d_real(cache, elements + 0x28);
	info->body_minimum_stun_damage = h2d_real(cache, elements + 0x2C);
	info->body_stun_time = h2d_real(cache, elements + 0x30);
	info->body_recharge_time = h2d_real(cache, elements + 0x34);
	info->body_recharge_fraction = h2d_real(cache, elements + 0x38);
	info->shield_vitality = h2d_real(cache, elements + 0x8C);
	info->shield_material = h2_cache_read32(cache, elements + 0x90);
	info->shield_minimum_stun_damage = h2d_real(cache, elements + 0x94);
	info->shield_stun_time = h2d_real(cache, elements + 0x98);
	info->shield_recharge_time = h2d_real(cache, elements + 0x9C);
	info->found = info->body_vitality > 0.0f;
	return info->found;
}

/* the flags of the damage section of a Halo 2 object's model's material
(by its string id): the hlmt's materials at 0x58 (0x14 each: name, the
section at 6), its damage info's sections at 0xBC (0x38 each: flags at 4 -
0x80 headshotable; 0x100 ignores shields) */
H2_ALIGN boolean h2_damage_material_section_flags(
	struct h2_cache *cache,
	long object_tag,
	unsigned long material_name,
	short *section_out,
	unsigned long *flags)
{
	struct h2_cache_tag t, model;
	long model_tag, material_count, info_count, section_count, i;
	unsigned long materials, info, sections;

	*section_out = NONE;
	*flags = 0;
	if (!h2_cache_tag_get(cache, object_tag, &t) ||
		(model_tag = h2_cache_reference(cache, t.address + H2D_OBJECT_MODEL)) == NONE || !h2_cache_tag_get(cache, model_tag, &model) ||
		!h2_cache_block(cache, model.address + 0x58, 0x14, &material_count, &materials) ||
		!h2_cache_block(cache, model.address + H2D_HLMT_DAMAGE_INFO, H2D_DAMAGE_INFO_SIZE, &info_count, &info) || info_count < 1 ||
		!h2_cache_block(cache, info + 0xBC, 0x38, &section_count, &sections))
	{
		return FALSE;
	}
	for (i = 0; i < material_count; i++)
	{
		if (h2_cache_read32(cache, materials + 0x14 * i) == material_name)
		{
			short section = (short)(h2_cache_read32(cache, materials + 0x14 * i + 4) >> 16);

			if (section < 0 || section >= section_count)
				return FALSE;
			*section_out = section;
			*flags = h2_cache_read32(cache, sections + 0x38 * section + 4);
			return TRUE;
		}
	}
	return FALSE;
}

/* whether a Halo 2 object's model's damage section of a material (by its
string id) is flagged "ignores shields" (0x100). The Jackal's body and head,
Regret's: a hit there goes to the body, whatever shield the object has; that
shield is for the sections without it (the Jackal's arm shield) */
H2_ALIGN boolean h2_damage_material_ignores_shields(
	struct h2_cache *cache,
	long object_tag,
	unsigned long material_name)
{
	short section;
	unsigned long flags;

	return h2_damage_material_section_flags(cache, object_tag, material_name, &section, &flags) && (flags & 0x100) != 0;
}

/* a Halo 2 model's (hlmt) damage info */
H2_ALIGN static boolean h2d_model_info_read(struct h2_cache *cache, long model_tag, struct h2_damage_info *info)
{
	struct h2_cache_tag model;
	long count;
	unsigned long elements;

	memset(info, 0, sizeof(*info));
	if (model_tag == NONE || !h2_cache_tag_get(cache, model_tag, &model) ||
		!h2_cache_block(cache, model.address + H2D_HLMT_DAMAGE_INFO, H2D_DAMAGE_INFO_SIZE, &count, &elements) || count < 1)
	{
		return FALSE;
	}
	info->body_material = h2_cache_read32(cache, elements + 0x04);
	info->body_vitality = h2d_real(cache, elements + 0x28);
	info->shield_vitality = h2d_real(cache, elements + 0x8C);
	info->shield_material = h2_cache_read32(cache, elements + 0x90);
	info->found = info->body_vitality > 0.0f;
	return info->found;
}

H2_ALIGN float h2_damage_multiplier(struct h2_cache *cache, long damage_tag, unsigned long global_material)
{
	unsigned long globals = h2d_globals(cache), groups[2], armor[2];
	struct h2_cache_tag d;

	if (!globals || damage_tag == NONE || !h2_cache_tag_get(cache, damage_tag, &d) || !h2d_armor(cache, globals, global_material, armor))
		return 1.0f;
	groups[0] = h2_cache_read32(cache, d.address + H2D_DAMAGE_GENERAL);
	groups[1] = h2_cache_read32(cache, d.address + H2D_DAMAGE_SPECIFIC);
	return h2d_table(cache, globals, groups, armor);
}

H2_ALIGN static unsigned long h2d_material_named(struct h2_cache *cache, char const *name);

/* a global material's armors (string ids) */
H2_ALIGN static boolean h2d_class_armor(struct h2_cache *cache, unsigned long material, unsigned long armor[2])
{
	return h2d_armor(cache, h2d_globals(cache), material, armor);
}

/* a global material's named by its string id: its class */
H2_ALIGN short h2_damage_armor_class(struct h2_cache *cache, unsigned long global_material)
{
	unsigned long armor[2], representative[2];
	long k;

	if (!global_material || !h2d_class_armor(cache, global_material, armor))
		return NONE;
	for (k = 0; k < (long)NUMBEROF(h2d_class_materials); k++)
	{
		unsigned long id = h2d_material_named(cache, h2d_class_materials[k]);

		if (id && h2d_class_armor(cache, id, representative) && representative[0] == armor[0] && representative[1] == armor[1])
			return (short)k;
	}
	return NONE;
}

/* a global material named by its name (not its string id): its class, NONE */
H2_ALIGN short h2_damage_armor_class_named(struct h2_cache *cache, char const *name)
{
	return h2_damage_armor_class(cache, h2d_material_named(cache, name));
}

short h2_damage_vehicle_material_type(char const *name)
{
	long v;

	for (v = 0; name && v < (long)NUMBEROF(h2d_vehicles); v++)
	{
		if (!strncmp(name, h2d_vehicles[v].name, strlen(h2d_vehicles[v].name)))
			return h2d_vehicles[v].material_type;
	}
	return NONE;
}

/* a global material's string id by its name; 0: none */
H2_ALIGN static unsigned long h2d_material_named(struct h2_cache *cache, char const *name)
{
	unsigned long globals = h2d_globals(cache), elements;
	long count, i;
	char text[64];

	if (!globals || !h2_cache_block(cache, globals + H2D_GLOBALS_MATERIALS, H2D_GLOBAL_MATERIAL_SIZE, &count, &elements))
		return 0;
	for (i = 0; i < count; i++)
	{
		unsigned long id = h2_cache_read32(cache, elements + H2D_GLOBAL_MATERIAL_SIZE * i);

		if (h2_cache_string(cache, id, text, sizeof(text)) && !strcmp(text, name))
			return id;
	}
	return 0;
}

H2_ALIGN boolean h2_damage_modifiers_write(struct h2_cache *cache, long damage_tag, void *modifiers,
	void (*write_real)(void *at, float value))
{
	short s, layer;
	long v;
	boolean written = FALSE;
	struct h2_cache_tag d;

	if (damage_tag == NONE || !h2d_globals(cache) || getenv("HALO_H2_DAMAGE_AS_IS"))
		return FALSE;
	/* (its riders' scales: a vehicle's riders' share of it, h2_damage.h) */
	if (h2_cache_tag_get(cache, damage_tag, &d))
	{
		write_real((char *)modifiers + sizeof(float) * H2_DAMAGE_RIDER_SLOT, H2_DAMAGE_RIDER_MAGIC);
		write_real((char *)modifiers + sizeof(float) * (H2_DAMAGE_RIDER_SLOT + 1), h2d_real(cache, d.address + 0x44));
		write_real((char *)modifiers + sizeof(float) * (H2_DAMAGE_RIDER_SLOT + 2), h2d_real(cache, d.address + 0x48));
		write_real((char *)modifiers + sizeof(float) * (H2_DAMAGE_RIDER_SLOT + 3), h2d_real(cache, d.address + 0x4C));
	}
	/* (held props' metal: Zanzibar's crane pin, its awnings' supports) */
	write_real((char *)modifiers + sizeof(float) * H2_DAMAGE_THICK_METAL_SLOT,
		h2_damage_multiplier(cache, damage_tag, h2d_material_named(cache, "hard_metal_thick")));
	write_real((char *)modifiers + sizeof(float) * H2_DAMAGE_THIN_METAL_SLOT,
		h2_damage_multiplier(cache, damage_tag, h2d_material_named(cache, "hard_metal_thin")));
	/* (the vehicles' armor; a type two vehicles share has the first's) */
	for (v = 0; v < (long)NUMBEROF(h2d_vehicles); v++)
	{
		struct h2_damage_info info;
		float multiplier;
		long w;

		if (!h2d_model_info_read(cache, h2_cache_tag_find(cache, 'hlmt', h2d_vehicles[v].model), &info))
			continue;
		multiplier = h2_damage_multiplier(cache, damage_tag, info.body_material);
		for (w = 0; w < v && h2d_vehicles[w].material_type != h2d_vehicles[v].material_type; w++)
			;
		if (w < v)
		{
			struct h2_damage_info first;

			if (h2d_model_info_read(cache, h2_cache_tag_find(cache, 'hlmt', h2d_vehicles[w].model), &first) &&
				h2_damage_multiplier(cache, damage_tag, first.body_material) != multiplier)
			{
				platform_log("h2 damage: %s on the %s: x%.2f, but its material type the %s's (x%.2f)", h2_cache_tag_name(cache, damage_tag),
					h2d_vehicles[v].name, multiplier, h2d_vehicles[w].name, h2_damage_multiplier(cache, damage_tag, first.body_material));
			}
			if (first.found)
				continue;
		}
		write_real((char *)modifiers + sizeof(float) * h2d_vehicles[v].material_type, multiplier);
		if (getenv("HALO_H2_DEBUG"))
			platform_log("h2 damage: %s on the %s: x%.2f", h2_cache_tag_name(cache, damage_tag), h2d_vehicles[v].name, multiplier);
	}
	/* (the characters' armor classes: the damage effect's own bytes, struct
	h2_class_modifiers, past the modifiers' place in the definition) */
	{
		unsigned short *classes = (unsigned short *)((char *)modifiers - offsetof(struct damage_effect_definition, damage.material_modifiers) +
			H2_CLASS_MODIFIERS_OFFSET + offsetof(struct h2_class_modifiers, multiplier));
		unsigned long magic = H2_CLASS_MODIFIERS_MAGIC;
		long k;

		memcpy((char *)classes - offsetof(struct h2_class_modifiers, multiplier), &magic, sizeof(magic));
		for (k = 0; k < (long)NUMBEROF(h2d_class_materials); k++)
		{
			unsigned long material = h2d_material_named(cache, h2d_class_materials[k]);
			float multiplier = material ? h2_damage_multiplier(cache, damage_tag, material) : 1.0f;
			long fixed = (long)(multiplier * 1024.0f + 0.5f);

			classes[k] = (unsigned short)(fixed < 0 ? 0 : fixed > 65535 ? 65535 : fixed);
			if (HALO_ENV_ONCE("HALO_H2_DEBUG"))
				platform_log("h2 damage: %s on class %ld (%s): x%.2f", h2_cache_tag_name(cache, damage_tag), k, h2d_class_materials[k], multiplier);
		}
		written = TRUE;
	}
	for (s = 0; s < NUMBER_OF_H2_DAMAGE_SPECIES; s++)
	{
		struct h2_damage_info info;

		if (!h2_damage_info_read(cache, h2_cache_tag_find(cache, 'bipd', h2d_species[s].biped), &info))
			continue;
		for (layer = 0; layer < NUMBER_OF_H2_DAMAGE_LAYERS; layer++)
		{
			unsigned long material = layer == _h2_damage_body ? info.body_material : info.shield_material;
			float multiplier = h2_damage_multiplier(cache, damage_tag, material);

			write_real((char *)modifiers + sizeof(float) * h2d_species[s].material_types[layer], multiplier);
			written = TRUE;
			if (getenv("HALO_H2_DEBUG"))
				platform_log("h2 damage: %s on the %s's %s: x%.2f", h2_cache_tag_name(cache, damage_tag), h2d_species[s].name,
					layer == _h2_damage_body ? "body" : "shield", multiplier);
		}
	}
	return written;
}

H2_ALIGN boolean h2_damage_effect_write(struct h2_cache *cache, long damage_tag, void *definition,
	void (*write_real)(void *at, float value))
{
	struct h2_cache_tag d;
	float lower, upper_minimum, upper;

	if (damage_tag == NONE || !h2_cache_tag_get(cache, damage_tag, &d) || getenv("HALO_H2_DAMAGE_AS_IS"))
		return FALSE;
	/* (Halo 2's lower bound is the damage at no scale - the far end of a
	falloff, an explosion's edge -, its upper bound the random range at full
	scale: this engine's minimum and lower..upper bounds, damage.c's
	(1 - scale) * minimum + scale * random(lower, upper)) */
	lower = h2d_real(cache, d.address + 0x1C);
	upper_minimum = h2d_real(cache, d.address + 0x20);
	upper = h2d_real(cache, d.address + 0x24);
	if (upper_minimum > upper || upper_minimum <= 0.0f)
		upper_minimum = upper;
	write_real((char *)definition + offsetof(struct damage_effect_definition, damage.damage_minimum), lower);
	write_real((char *)definition + offsetof(struct damage_effect_definition, damage.damage_lower_bound), upper_minimum);
	write_real((char *)definition + offsetof(struct damage_effect_definition, damage.damage_upper_bound), upper);
	h2_damage_modifiers_write(cache, damage_tag, (char *)definition + offsetof(struct damage_effect_definition, damage.material_modifiers),
		write_real);
	platform_log("h2 damage: %s: damage %.0f..%.0f", h2_cache_tag_name(cache, damage_tag), lower, upper);
	return TRUE;
}

/* ---------- private code (the game) */

static struct
{
	long scenario;
	unsigned long generation;
	boolean halo2;
	boolean log;
	boolean transferring;       /* (a vehicle's damage passed to its riders: no direct scale again) */
	struct
	{
		long object;
		short stun_ticks;
	} bodies[MAXIMUM_OBJECTS_PER_MAP];
	/* vehicles whose body ran out with riders in them, alive until their
	last rider goes: each one's
	living riders as last seen */
	struct
	{
		long vehicle;
		short rider_count;
		long riders[H2D_MAXIMUM_RIDERS];
	} held[H2D_MAXIMUM_HELD];
} h2d = { NONE };

static void h2d_level(void)
{
	char const *name;
	long i;

	if (h2d.scenario == global_scenario_index && h2d.generation == halo_map_generation)
		return;
	h2d.scenario = global_scenario_index;
	h2d.generation = halo_map_generation;
	name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : "";
	h2d.halo2 = name && !strncmp(name, "h2\\", 3) && !getenv("HALO_H2_DAMAGE_AS_IS");
	h2d.log = getenv("HALO_H2_DAMAGE_LOG") != NULL;
	for (i = 0; i < MAXIMUM_OBJECTS_PER_MAP; i++)
	{
		h2d.bodies[i].object = NONE;
		h2d.bodies[i].stun_ticks = 0;
	}
	for (i = 0; i < H2D_MAXIMUM_HELD; i++)
		h2d.held[i].vehicle = NONE;
}

/* a vehicle's living riders - units in its seats, and in its children's
(a turret's gunner) - up to `maximum` of them in riders; how many
(any unit seated in it or what it carries) */
static short h2d_riders(long vehicle_index, long *riders, short count, short maximum)
{
	struct object_datum *vehicle = object_try_and_get(vehicle_index);
	long child_index = vehicle ? vehicle->object.first_child_object_index : NONE;

	while (child_index != NONE)
	{
		struct object_datum *child = object_get(child_index);

		if (TEST_FLAG(_object_mask_unit, child->object.type) && ((struct unit_datum *)child)->unit.parent_seat_index != NONE &&
			!TEST_FLAG(child->object.damage_flags, _object_dead_bit) && child->object.body_vitality > 0.0f)
		{
			if (count < maximum)
				riders[count] = child_index;
			count++;
		}
		if (child->object.type == _object_type_vehicle)
			count = h2d_riders(child_index, riders, count, maximum);
		child_index = child->object.next_object_index;
	}
	return count;
}

static long h2d_held_slot(long vehicle_index, boolean add)
{
	long i, free_slot = NONE;

	for (i = 0; i < H2D_MAXIMUM_HELD; i++)
	{
		if (h2d.held[i].vehicle == vehicle_index)
			return i;
		if (free_slot == NONE && (h2d.held[i].vehicle == NONE || !object_try_and_get(h2d.held[i].vehicle)))
			free_slot = i;
	}
	if (add && free_slot != NONE)
	{
		h2d.held[free_slot].vehicle = vehicle_index;
		h2d.held[free_slot].rider_count = 0;
	}
	return add ? free_slot : NONE;
}

/* a held vehicle each tick: its riders as they are; once the last is gone,
dead it dies, out alive it is whole again to a quarter */
static void h2d_held_update(long vehicle_index)
{
	long slot = h2d_held_slot(vehicle_index, FALSE), riders[H2D_MAXIMUM_RIDERS];
	struct object_datum *vehicle = object_try_and_get(vehicle_index);
	short count, k;
	boolean died = FALSE;

	if (slot == NONE)
		return;
	if (!vehicle || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) || vehicle->object.body_vitality > 0.0f)
	{
		h2d.held[slot].vehicle = NONE;
		return;
	}
	count = h2d_riders(vehicle_index, riders, 0, H2D_MAXIMUM_RIDERS);
	if (count > 0)
	{
		h2d.held[slot].rider_count = MIN(count, H2D_MAXIMUM_RIDERS);
		csmemcpy(h2d.held[slot].riders, riders, sizeof(long) * h2d.held[slot].rider_count);
		return;
	}
	/* (the last gone: dead, or out alive) */
	for (k = 0; k < h2d.held[slot].rider_count; k++)
	{
		struct object_datum *rider = object_try_and_get(h2d.held[slot].riders[k]);

		if (!rider || TEST_FLAG(rider->object.damage_flags, _object_dead_bit) || rider->object.body_vitality <= 0.0f)
			died = TRUE;
	}
	h2d.held[slot].vehicle = NONE;
	if (died)
	{
		extern void h2_vehicle_damage_body(long vehicle_index, real damage, real_point3d const *point, boolean area, long owner_player_index);

		if (h2d.log)
			platform_log("h2 damage: %08lx's last rider died: it dies", (unsigned long)vehicle_index);
		vehicle->object.body_vitality = -0.001f;
		h2_vehicle_damage_body(vehicle_index, 0.0f, &vehicle->object.bounding_sphere_center, TRUE, NONE);
		object_deplete_body(vehicle_index);
	}
	else
	{
		if (vehicle->object.body_vitality < 0.25f)
			vehicle->object.body_vitality = 0.25f;
		if (h2d.log)
			platform_log("h2 damage: %08lx's last rider got out: its body back to %.2f", (unsigned long)vehicle_index,
				vehicle->object.body_vitality);
	}
}

/* the object's collision model's regeneration (NULL: none) */
static struct damage_resistance const *h2d_regenerates(long object_index, struct object_datum **out)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct object_definition *definition;
	struct collision_model *collision_model;

	if (!object || !TEST_FLAG(_object_mask_unit, object->object.type))
		return NULL;
	definition = object_definition_get(object->definition_index);
	if (definition->object.collision_model.index == NONE ||
		!(collision_model = collision_model_definition_get(definition->object.collision_model.index)) ||
		collision_model->resistance.port_body_recharge_velocity <= 0.0f)
	{
		return NULL;
	}
	*out = object;
	return &collision_model->resistance;
}

/* ---------- public code (the game) */

/* (perf/ce-floor-2, h2_level_fast.h h2_damage_rules_fast) the answer and what
it was found for, read inline by the hot callers */
long h2_damage_rules_seen_scenario = NONE;
unsigned long h2_damage_rules_seen_generation = ~0UL;
boolean h2_damage_rules_answer;

/* (damage.c's area_of_effect_cause_damage_to_object, on a
Halo 2 level) an earlier change made two changes to how an area of effect reaches its
target, and they are switched apart here:
 (a) one line: a unit is reached only along the straight line from the
     epicenter to its middle - this engine's own test also tries four lines
     from points the core radius to the sides of the epicenter and lets any
     clear one through (round small cover);
 (b) objects: the line(s) meet objects (vehicles, scenery - this port's
     instances and crates are scenery - and machines) as well as the
     structure. This engine's test sets the object types' bits without the
     objects bit itself, so Halo CE's explosions pass through objects.
Retail (Normal, 01b's bulkhead blasts - frag_grenade_explosion, core
radius 0.75, cutoff 1.75): the player 0.94 units from flag 28 with the loose
trashcan on the line is unhurt, and killed at the same spot once the can is
moved; on the flag and 0.96 off in the open he is killed. Like for like here
(01b stand tests): (a) alone (one line, no objects) changes
none of those outcomes, whatever was claimed before; (b) is
what keeps the trashcan's spot unhurt; whether (b) needs (a) is the
"side lines + objects" run. The wave-1 Grunts are no retail evidence: at the
blast they stand 2.4-3.4 units from the flags, outside the cutoff.
  HALO_H2_AOE_SIDE_LINES=1  the four side lines again (objects kept)
  HALO_H2_AOE_NO_OBJECTS=1  the structure alone (one line kept)
  HALO_H2_AOE_SPREAD_OLD=1  both: this engine's test as before */
boolean h2_damage_aoe_direct(void)
{
	return !HALO_ENV_ONCE("HALO_H2_AOE_SPREAD_OLD") && !HALO_ENV_ONCE("HALO_H2_AOE_SIDE_LINES");
}

unsigned long h2_damage_aoe_flags(void)
{
	return HALO_ENV_ONCE("HALO_H2_AOE_SPREAD_OLD") || HALO_ENV_ONCE("HALO_H2_AOE_NO_OBJECTS") ? 0 : FLAG(_collision_test_objects_bit);
}

/* (test log) HALO_H2_AOE_LOG=1: each area of effect's verdict on each
object in reach - distance, blocked or not, and what the straight line from
the epicenter to the object's middle meets first (structure or an object,
by name), and any object whose bounding sphere holds the epicenter (the
blast starting on or inside it: a vehicle's death, a coil, a stuck plasma
grenade). Logging only; nothing decided here */
void h2_damage_aoe_note(struct damage_data const *damage, long object_index, boolean blocked)
{
	struct object_datum *object, *other;
	struct object_iterator iterator;
	struct collision_result hit;
	real_vector3d line;
	char inside[160];
	long parent;
	int n = 0;

	if (!HALO_ENV_ONCE("HALO_H2_AOE_LOG"))
		return;
	object = object_get(object_index);
	parent = object_get_ultimate_parent(object_index);
	inside[0] = 0;
	object_iterator_new(&iterator, FLAG(_object_type_vehicle) | FLAG(_object_type_scenery) | FLAG(_object_type_machine), 0);
	while ((other = object_iterator_next(&iterator)) != NULL && n < (int)sizeof(inside) - 40)
	{
		/* (a small object's sphere only: a hinge or an instance tens of units across holds every blast near it) */
		if (iterator.index != object_index && other->object.bounding_sphere_radius < 4.0f &&
			distance3d(&other->object.bounding_sphere_center, &damage->epicenter) < other->object.bounding_sphere_radius)
		{
			char const *name = tag_get_name(other->definition_index);
			char const *leaf = strrchr(name, '\\');
			n += snprintf(inside + n, sizeof(inside) - n, " %08lx:%s", (unsigned long)iterator.index, leaf ? leaf + 1 : name);
		}
	}
	vector_from_points3d(&damage->epicenter, &object->object.bounding_sphere_center, &line);
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_vehicles_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit), &damage->epicenter, &line, parent, &hit))
	{
		char const *what = hit.type == _collision_result_object ? tag_get_name(object_get(hit.object_index)->definition_index) : "structure";
		char const *leaf = strrchr(what, '\\');
		platform_log("h2 damage: aoe %s at %.2f %.2f %.2f -> %08lx %s (%.2f %.2f %.2f, %.2f off): %s; line meets %s%s%08lx at %.2f%s%s",
			tag_get_name(damage->definition_index), damage->epicenter.x, damage->epicenter.y, damage->epicenter.z,
			(unsigned long)object_index, strrchr(tag_get_name(object->definition_index), '\\') ? strrchr(tag_get_name(object->definition_index), '\\') + 1 : "?",
			object->object.bounding_sphere_center.x, object->object.bounding_sphere_center.y, object->object.bounding_sphere_center.z,
			distance3d(&damage->epicenter, &object->object.bounding_sphere_center), blocked ? "BLOCKED" : "reached",
			leaf ? leaf + 1 : what, hit.type == _collision_result_object ? " " : " ", hit.type == _collision_result_object ? (unsigned long)hit.object_index : 0UL,
			hit.t, inside[0] ? "; epicenter inside" : "", inside);
	}
	else
		platform_log("h2 damage: aoe %s at %.2f %.2f %.2f -> %08lx %s (%.2f off): %s; line clear%s%s",
			tag_get_name(damage->definition_index), damage->epicenter.x, damage->epicenter.y, damage->epicenter.z,
			(unsigned long)object_index, strrchr(tag_get_name(object->definition_index), '\\') ? strrchr(tag_get_name(object->definition_index), '\\') + 1 : "?",
			distance3d(&damage->epicenter, &object->object.bounding_sphere_center), blocked ? "BLOCKED" : "reached",
			inside[0] ? "; epicenter inside" : "", inside);
}

boolean h2_damage_rules(void)
{
	h2d_level();
	h2_damage_rules_answer = h2d.halo2;
	h2_damage_rules_seen_generation = h2d.generation;
	h2_damage_rules_seen_scenario = h2d.scenario;
	return h2d.halo2;
}

/* the screen flash a damage effect gives the player it hit, Halo 2's
(camera_effects_on_damage, @retail 0x153d10): the tag's player response
for the shields' state after the hit - a shielded one (0 or 2) while the
shields hold, an unshielded one (1 or 2) once they are gone - only says
whether there is a flash (its duration and strength over 0.05). The flash
is the game's own: cyan (0, 0.6, 0.8) on the shields, red on the body; 0.3
strong, gone in 0.2 s on the shields and 0.3 s on the body, faded linearly;
a response longer than half a second, on foot, 0.6 strong for 0.8 s on
Halo 2's curve 1 (an explosion's). Its strength is scaled by the hit's
(curve 2). Lighten, priority 1.

This engine starts a hit's player effect before the damage lands
(object_cause_damage), and Halo 2 after (its damage report, unit_update):
so the hit is kept here, and its flash started at the end of the tick
(player_effect_update), when the shields' state is the hit's; the last
hit of a tick, as Halo 2's last request wins at one priority.
HALO_H2_DAMAGE_FLASH_OLD=1: the tag's own flash, as before */
static struct
{
	boolean pending;
	long definition_index;
	real scale;
} h2d_flash[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

/* (player_effect_start) FALSE: not a Halo 2 level, the tag's own flash;
TRUE: Halo 2's, kept for the tick's end - or on a Halo 3 level Halo 3's
(h3_damage_response.c), not the stand-in damage effect's */
boolean h2_damage_screen_flash(long player_index, long definition_index, real scale, real total_damage)
{
	long local_player_index;

	if (h3_level_direct_loaded())
		return h3_damage_response_hit(player_index, definition_index, scale, total_damage);
	if (!h2_damage_rules() || getenv("HALO_H2_DAMAGE_FLASH_OLD"))
		return FALSE;
	/* (a blast past its damage radius shakes the view and does not flash
	it: area_of_effect_cause_damage, below 0) */
	if (total_damage < 0.0f || player_index == NONE)
		return TRUE;
	local_player_index = player_get(player_index)->local_player_index;
	if (local_player_index >= 0 && local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
	{
		h2d_flash[local_player_index].pending = TRUE;
		h2d_flash[local_player_index].definition_index = definition_index;
		h2d_flash[local_player_index].scale = scale;
	}
	return TRUE;
}

/* (player_effect_update, the tick's end) the flash of a local player's
hit this tick; FALSE: none */
boolean h2_damage_screen_flash_take(short local_player_index, struct screen_flash_definition *flash)
{
	struct damage_effect_definition const *definition;
	struct h2_shielded_screen_flash const *shielded;
	struct screen_flash_definition const *response;
	long player_index;
	struct unit_datum *unit;
	boolean active, long_flash;
	real scale;

	/* (a Halo 3 level's hit: its flash its own, h3_damage_response.c) */
	if (h3_level_direct_loaded())
	{
		h3_damage_response_update(local_player_index);
		return FALSE;
	}
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS || !h2d_flash[local_player_index].pending)
		return FALSE;
	h2d_flash[local_player_index].pending = FALSE;
	scale = h2d_flash[local_player_index].scale;
	player_index = local_player_get_player_index(local_player_index);
	unit = player_index != NONE && player_get(player_index)->unit_index != NONE ? unit_try_and_get(player_get(player_index)->unit_index) : NULL;
	definition = h2d_flash[local_player_index].definition_index != NONE ? (struct damage_effect_definition const *)tag_get('jpt!', h2d_flash[local_player_index].definition_index) : NULL;
	if (!unit || !definition)
		return FALSE;
	active = unit->object.shield_vitality > 0.0f;
	/* (h2_weapons.c: the shielded response beside the tag, the unshielded
	one the tag's own flash) */
	shielded = (struct h2_shielded_screen_flash const *)definition->unused1;
	response = active ? (shielded->magic == H2_SHIELDED_SCREEN_FLASH_MAGIC ? &shielded->screen_flash : NULL) : &definition->screen_flash;
	/* (the response's strength: h2_weapons.c keeps a lighten's colour times
	its alpha, and its maximum 1 - INFERRED: any colour left over 0.05) */
	if (!response || response->type == 0 || response->duration <= 0.05f ||
		MAX(response->screen_flash_color.red, MAX(response->screen_flash_color.green, response->screen_flash_color.blue)) * response->max_intensity <= 0.05f)
	{
		return FALSE;
	}
	long_flash = response->duration > 0.5f && unit->unit.parent_seat_index == NONE;
	csmemset(flash, 0, sizeof(*flash));
	flash->type = 1; /* (lighten: player_effects.c) */
	flash->priority = 1;
	flash->duration = long_flash ? 0.8f : active ? 0.2f : 0.3f;
	/* (Halo 2's curves 1 and 2 as this engine's: h2_weapons.c's map) */
	flash->fade_function = long_flash ? _transition_function_late : _transition_function_linear;
	flash->max_intensity = (long_flash ? 0.6f : 0.3f) * transition_function_evaluate(_transition_function_very_late, scale);
	flash->screen_flash_color.alpha = 1.0f;
	flash->screen_flash_color.red = active ? 0.0f : 1.0f;
	flash->screen_flash_color.green = active ? 0.6f : 0.0f;
	flash->screen_flash_color.blue = active ? 0.8f : 0.0f;
	if (HALO_ENV_ONCE("HALO_H2_DAMAGE_FLASH_LOG"))
		platform_log("h2 damage: %s flashes local player %d %s, %.2f for %.1f s (shield %.2f)", tag_get_name(h2d_flash[local_player_index].definition_index),
			(int)local_player_index, active ? "cyan" : "red", flash->max_intensity, flash->duration, unit->object.shield_vitality);
	return TRUE;
}

/* a rider's seat's Halo 2 damage scales (h2_vehicles.c wrote them:
unit_seat's unused3); FALSE: none (Halo 2's seat has no entry: a gunner) */
static boolean h2d_seat_scales(long rider_index, long *vehicle_index, real scales[4])
{
	struct unit_datum *rider = unit_try_and_get(rider_index);
	struct object_datum *vehicle;
	struct unit_definition *definition;
	struct unit_seat const *seat;
	short seat_index;
	int k;

	if (!rider || rider->object.parent_object_index == NONE || (seat_index = rider->unit.parent_seat_index) < 0 ||
		!(vehicle = object_try_and_get(rider->object.parent_object_index)) || vehicle->object.type != _object_type_vehicle)
	{
		return FALSE;
	}
	definition = unit_definition_get(vehicle->definition_index);
	if (seat_index >= definition->unit.seats.count)
		return FALSE;
	seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
	if ((unsigned long)seat->unused3[0] != H2_DAMAGE_SEAT_MAGIC && (unsigned long)seat->unused3[0] != H2_DAMAGE_SEAT_MAGIC_CHILD)
		return FALSE;
	for (k = 0; k < 4; k++)
		memcpy(&scales[k], &seat->unused3[1 + k], sizeof(real));
	*vehicle_index = rider->object.parent_object_index;
	return TRUE;
}

/* a damage effect's riders' scales (direct, maximum and minimum transfer);
FALSE: not one made from Halo 2's */
static boolean h2d_effect_rider_scales(long definition_index, real scales[3])
{
	struct damage_effect_definition const *effect;
	int k;

	if (definition_index == NONE)
		return FALSE;
	effect = damage_effect_definition_get(definition_index);
	if (effect->damage.material_modifiers[H2_DAMAGE_RIDER_SLOT] != H2_DAMAGE_RIDER_MAGIC)
		return FALSE;
	for (k = 0; k < 3; k++)
		scales[k] = effect->damage.material_modifiers[H2_DAMAGE_RIDER_SLOT + 1 + k];
	return TRUE;
}

real h2_damage_metal_multiplier(long definition_index, boolean thin)
{
	struct damage_effect_definition const *effect = definition_index != NONE ? damage_effect_definition_get(definition_index) : NULL;

	if (!effect || effect->damage.material_modifiers[H2_DAMAGE_RIDER_SLOT] != H2_DAMAGE_RIDER_MAGIC)
		return 1.f;
	return effect->damage.material_modifiers[thin ? H2_DAMAGE_THIN_METAL_SLOT : H2_DAMAGE_THICK_METAL_SLOT];
}

real h2_damage_rider_direct_scale(long definition_index, long rider_index)
{
	real seat[4], effect[3] = { 1.0f, 1.0f, 1.0f };
	long vehicle_index;

	if (!h2_damage_rules() || h2d.transferring || !h2d_seat_scales(rider_index, &vehicle_index, seat))
		return 1.0f;
	h2d_effect_rider_scales(definition_index, effect);
	return seat[0] * effect[0];
}

/* (damage.c, a hit on a unit itself) measured in the original game: Johnson seated in
the 01b turret took plasma x0.75 (120 hits, the turret not hit) or x0.5625 (33, the turret's own hits passed on);
marines on foot took full damage. The seat's and the effect's direct scales (1.0 x 0.75 for plasma) give the first,
the transfer (0.75 x 0.75) the second; the direct one was read but never used. Campaign with the measured rules on only */
boolean h2_spec_damage_on(void);

real h2_spec_rider_direct_scale(long definition_index, long object_index)
{
	struct object_datum *object;

	if (!h2_spec_damage_on() || !(object = object_try_and_get(object_index)) || !TEST_FLAG(_object_mask_unit, object->object.type) ||
		object->object.parent_object_index == NONE)
	{
		return 1.0f;
	}
	return h2_damage_rider_direct_scale(definition_index, object_index);
}

real h2_damage_rider_transfer_scale(long definition_index, long rider_index, real_point3d const *origin)
{
	real seat[4], effect[3] = { 1.0f, 1.0f, 1.0f };
	long vehicle_index;
	struct object_datum *rider = object_try_and_get(rider_index);

	if (!rider || !h2d_seat_scales(rider_index, &vehicle_index, seat))
		return 0.0f;
	h2d_effect_rider_scales(definition_index, effect);
	/* (the rider within the seat's fall-off radius of where
	the damage came, the maximum; farther, the minimum) */
	if (origin && distance_squared3d(&rider->object.bounding_sphere_center, origin) < seat[1] * seat[1])
		return seat[2] * effect[1];
	return seat[3] * effect[2];
}

boolean h2_damage_rider_child_seat(long rider_index)
{
	struct unit_datum *rider = unit_try_and_get(rider_index);
	struct object_datum *vehicle;
	struct unit_definition *definition;
	short seat_index;

	if (!rider || rider->object.parent_object_index == NONE || (seat_index = rider->unit.parent_seat_index) < 0 ||
		!(vehicle = object_try_and_get(rider->object.parent_object_index)) || vehicle->object.type != _object_type_vehicle)
	{
		return FALSE;
	}
	definition = unit_definition_get(vehicle->definition_index);
	return seat_index < definition->unit.seats.count &&
		(unsigned long)TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat)->unused3[0] == H2_DAMAGE_SEAT_MAGIC_CHILD;
}

void h2_damage_transferring(boolean transferring)
{
	h2d.transferring = transferring;
}

void h2_damage_body_damaged(long object_index, real damage)
{
	struct object_datum *object;
	struct damage_resistance const *resistance;
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);

	if (!h2_damage_rules() || slot >= MAXIMUM_OBJECTS_PER_MAP || !(resistance = h2d_regenerates(object_index, &object)))
		return;
	/* (damage past the body's minimum stuns it) */
	if (damage > resistance->port_body_minimum_stun_damage)
	{
		h2d.bodies[slot].object = object_index;
		h2d.bodies[slot].stun_ticks = (short)(resistance->port_body_stun_time * TICKS_PER_SECOND);
	}
}

boolean h2_damage_vehicle_hold(long vehicle_index)
{
	struct object_datum *vehicle = object_try_and_get(vehicle_index);
	long riders[H2D_MAXIMUM_RIDERS], slot;
	short count;

	if (!vehicle || vehicle->object.type != _object_type_vehicle || vehicle->object.body_vitality >= 0.0f ||
		TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) || !h2_damage_rules() || getenv("HALO_H2_VEHICLE_DIES_WITH_RIDERS"))
	{
		return FALSE;
	}
	if ((count = h2d_riders(vehicle_index, riders, 0, H2D_MAXIMUM_RIDERS)) <= 0 || (slot = h2d_held_slot(vehicle_index, TRUE)) == NONE)
		return FALSE;
	if (h2d.log && h2d.held[slot].rider_count == 0)
		platform_log("h2 damage: %08lx's body gone with %d riders in it: held until they go", (unsigned long)vehicle_index, (int)count);
	h2d.held[slot].rider_count = MIN(count, H2D_MAXIMUM_RIDERS);
	csmemcpy(h2d.held[slot].riders, riders, sizeof(long) * h2d.held[slot].rider_count);
	vehicle->object.body_vitality = 0.0f;
	return TRUE;
}

void h2_damage_body_update(long object_index)
{
	struct object_datum *object;
	struct damage_resistance const *resistance;
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	real fraction;

	if (!h2_damage_rules() || slot >= MAXIMUM_OBJECTS_PER_MAP)
		return;
	h2d_held_update(object_index);
	if (!(resistance = h2d_regenerates(object_index, &object)))
		return;
	if (h2d.bodies[slot].object != object_index)
	{
		h2d.bodies[slot].object = object_index;
		h2d.bodies[slot].stun_ticks = 0;
	}
	if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.body_vitality <= 0.f)
		return;
	fraction = resistance->port_body_recharge_fraction > 0.f ? resistance->port_body_recharge_fraction : 1.f;
	if (object->object.body_vitality >= fraction)
		return;
	/* (stunned, the stun runs down; then the body
	recharges at its rate to the recharge fraction) */
	if (h2d.bodies[slot].stun_ticks > 0)
	{
		h2d.bodies[slot].stun_ticks--;
		return;
	}
	object->object.body_vitality += resistance->port_body_recharge_velocity;
	if (object->object.body_vitality >= fraction)
	{
		object->object.body_vitality = fraction;
		if (h2d.log)
			platform_log("h2 damage: %08lx body recharged to %.3f", (unsigned long)object_index, fraction);
	}
}

void h2_damage_log(long object_index, long definition_index, real shield_before, real body_before)
{
	struct object_datum *object;

	if (!h2_damage_rules() || !h2d.log || !(object = object_try_and_get(object_index)) ||
		(object->object.type != _object_type_biped && object->object.type != _object_type_vehicle))
	{
		return;
	}
	platform_log("h2 damage: %08lx hit by %s: shield %.1f -> %.1f of %.0f, body %.1f -> %.1f of %.0f%s",
		(unsigned long)object_index, definition_index != NONE ? tag_get_name(definition_index) : "(none)",
		shield_before * object->object.maximum_shield_vitality, object->object.shield_vitality * object->object.maximum_shield_vitality,
		object->object.maximum_shield_vitality, body_before * object->object.maximum_body_vitality,
		object->object.body_vitality * object->object.maximum_body_vitality, object->object.maximum_body_vitality,
		TEST_FLAG(object->object.damage_flags, _object_dead_bit) || object->object.body_vitality <= 0.f ? " (dead)" : "");
}

/* (damage.c, a shield's or a body material's modifier) a Halo 2 character's collision material or shield names its
armor class (pad: class + 1, h2_biped.c) and a damage effect made from Halo 2's carries the damage table's multiplier
for each class (h2_damage_modifiers_write): the class's multiplier in place of this engine's material type's. A Marine's
flesh is this engine's material type 21 (for its hit effects), whose modifier is the multiplayer Spartan's body's
(x0.6 for the plasma pistol): a Grunt's plasma pistol bolt did 2.94 to a Marine where the original game does 4.9
(measured: "plain marines on foot took full damage"); its class (soft organic flesh)
is x1 in the table. With the measured rules on (h2_ai_spec_full_damage; HALO_H2_AI_SPEC=0: the material type's, as
before). TRUE: scaled here */
H2_ALIGN boolean h2_damage_class_scale(void const *definition, unsigned short armor_class, real *damage)
{
	extern boolean h2_ai_spec_full_damage(void);
	struct h2_class_modifiers const *modifiers;

	if (armor_class == 0 || armor_class > H2_MAXIMUM_ARMOR_CLASSES || !definition || !h2_ai_spec_full_damage())
		return FALSE;
	modifiers = (struct h2_class_modifiers const *)((char const *)definition -
		offsetof(struct damage_effect_definition, damage) + H2_CLASS_MODIFIERS_OFFSET);
	if (modifiers->magic != H2_CLASS_MODIFIERS_MAGIC)
		return FALSE;
	*damage *= (real)modifiers->multiplier[armor_class - 1] * (1.0f / 1024.0f);
	return TRUE;
}

/* the damage rules measured in the original game: a Halo 2 level's, campaign or
multiplayer, unless HALO_H2_AI_SPEC=0 (as before) */
H2_ALIGN boolean h2_spec_damage_on(void)
{
	static int off = -1;

	if (off < 0)
		off = HALO_ENV_ONCE("HALO_H2_AI_SPEC") && atoi(HALO_ENV_ONCE("HALO_H2_AI_SPEC")) == 0;
	return !off && h2_damage_rules();
}

/* (damage.c, object_cause_damage's draw) (measured on the MP dummies): the player's
standing melee strike (damage.c: a melee-category effect) does the melee effect's lower value, 20 (upper 60: "inferred: more with a lunge", not measured).
Only the player's strike: AI melee, the energy sword and lunges were never measured (AI melee:
"melee by any AI: never seen") and keep this engine's draw. TRUE: the strike does the lower value */
H2_ALIGN boolean h2_spec_player_melee(struct damage_data const *damage, struct damage_definition const *definition)
{
	(void)definition;
	return h2_spec_damage_on() && damage->owner_player_index != NONE &&
		!TEST_FLAG(damage->flags, _damage_area_of_effect_bit);
}

/* (projectiles.c, a projectile's impact damage) (measured in the original game): a projectile hit
does its damage effect's upper value every time - the lower bound is not used (the SMG, lower 0 / upper 4.75, did 4.75 a
round at 3-6, 15.5 and 25.3 wu). This engine scales an impact toward the lower bound as the projectile slows (its
speed between its initial and final velocity): with the measured rules, full scale. The value itself is the draw between
the effect's upper pair (damage.c, unchanged): every retail projectile effect has that pair equal, so the draw is
the one upper value; a pair that differs here (none measured in the retail maps) keeps rolling. Explosions keep their
scale (the blast distance rule below) */
H2_ALIGN real h2_spec_projectile_scale(real scale)
{
	return h2_spec_damage_on() ? 1.0f : scale;
}

/* (projectiles.c, a projectile's impact damage) Halo 2 gives every
projectile full impact damage: its damage scale starts at 1 when it is made,
and only a projectile whose tag says "damage scales with distance" loses it,
by the distance flown (h2_projectiles.c's h2_projectile_distance_scale, the
next hook; on the stock maps only the shotgun's pellet sets that flag). Halo 2
has no damage by a projectile's speed at all (Halo CE's, by its speed
between the tag's initial and final velocities). This engine kept a list of
six measured projectiles here and the speed rule for the rest; on the stock
maps the two gave the same damage (carbine at 20 wu, Brute Shot at 10 wu,
rocket at 15 wu), so the list goes and the rule is Halo 2's for all.
Halo 2: kirklandsig/halo2-decompiled weapons/projectiles.cpp:1396
projectile_initialize @0xf8200 (damage_scale = 1), :2357-2369
projectile_resolve_collision @0xfaa60 (the flag's distance rule, else the
scale as it is); unchanged in the title updates (TU1 @0xf81b0 / @0xfaa10,
TU2 @0xf8470 / @0xfacd0, TU3 @0xfc2e0 / @0xfeb40) */
H2_ALIGN real h2_spec_projectile_scale_for(long projectile_definition_index, real scale)
{
	(void)projectile_definition_index;
	return h2_spec_damage_on() ? 1.0f : scale;
}

/* (damage.c, area_of_effect_cause_damage_to_object) (measured in the original game; corrects
an earlier "origin - 0.165"): an explosion's d is the distance from the blast to the target's collision capsule - a live
biped is a vertical capsule of radius r whose axis runs from r to H above its origin (its feet): d = (the distance from
the blast to the nearest point of that axis) - r, 0 inside. Measured: Master Chief (campaign and MP) and the MP Elite
r 0.175, H 0.55; the campaign Elite r 0.175 (axis to at least 0.52: its top not measured - the Chief's 0.55 here);
Grunt r 0.150 (top not measured); Marine r 0.12 (1 case). A corpse is a sphere resting on the feet, r 0.2975 for the
Chief and Elites (Grunt corpses 0.20-0.26: 0.23 here). Not measured (Jackals, Brutes, Hunters, Drones, other bipeds,
a Grunt's or Marine's top): the biped's own collision pill from its definition (its radius, its standing height - the
measured "collision capsule"), else the Chief's. Not bipeds: this engine's distance to the bounding-sphere middle, as
before ("inferred: the object's bounding sphere"; vehicles and Hunters not measured) */
struct h2_spec_capsule
{
	char const *name;   /* (the biped tag's last path part starts with it) */
	real radius;        /* r (0: the definition's) */
	real top;           /* H, the axis' top above the origin (0: the definition's) */
	real dead;          /* a corpse's sphere radius (0: the Chief's) */
};
static struct h2_spec_capsule const h2_spec_capsules[] =
{
	{ "masterchief", 0.175f, 0.55f, 0.2975f },
	{ "elite", 0.175f, 0.55f, 0.2975f },
	{ "grunt", 0.150f, 0.0f, 0.23f },
	{ "marine", 0.12f, 0.0f, 0.0f },
};
#define H2_SPEC_DEAD_RADIUS 0.2975f
H2_ALIGN real h2_spec_area_distance(long object_index, real_point3d const *epicenter, real distance)
{
	struct object_datum *object;
	struct biped_definition const *definition;
	char const *name, *slash;
	real radius = 0.0f, top = 0.0f, dead = 0.0f, z, d;
	real_point3d axis;
	size_t k;

	if (!h2_spec_damage_on() || !(object = object_try_and_get(object_index)) || object->object.type != _object_type_biped)
		return distance;
	name = tag_get_name(object->definition_index);
	slash = name ? strrchr(name, '\\') : NULL;
	name = slash ? slash + 1 : name ? name : "";
	for (k = 0; k < NUMBEROF(h2_spec_capsules); k++)
	{
		if (!strncmp(name, h2_spec_capsules[k].name, strlen(h2_spec_capsules[k].name)))
		{
			radius = h2_spec_capsules[k].radius;
			top = h2_spec_capsules[k].top;
			dead = h2_spec_capsules[k].dead;
			break;
		}
	}
	definition = (struct biped_definition const *)tag_get('bipd', object->definition_index);
	if (radius <= 0.0f)
		radius = definition && definition->biped.collision_radius > 0.0f ? definition->biped.collision_radius : 0.175f;
	if (top <= 0.0f)
		top = definition && definition->biped.collision_height_standing > radius ? definition->biped.collision_height_standing - radius : 0.55f;
	if (top < radius)
		top = radius;
	axis = object->object.position;
	if (TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		/* (a corpse: a sphere resting on its feet) */
		radius = dead > 0.0f ? dead : H2_SPEC_DEAD_RADIUS;
		z = radius;
	}
	else
	{
		z = epicenter->z - axis.z;
		z = z < radius ? radius : z > top ? top : z;
	}
	axis.z += z;
	d = (real)sqrt(distance_squared3d(epicenter, &axis)) - radius;
	if (HALO_ENV_ONCE("HALO_H2_SPEC_AREA_LOG"))
		platform_log("h2 spec area: %s r %.3f top %.3f (definition r %.3f h %.3f)%s blast %.3f above the origin: d %.4f (middle %.4f)", name,
			radius, top, definition ? definition->biped.collision_radius : -1.0f, definition ? definition->biped.collision_height_standing : -1.0f,
			TEST_FLAG(object->object.damage_flags, _object_dead_bit) ? " dead" : "", epicenter->z - object->object.position.z, d, distance);
	return d > 0.0f ? d : 0.0f;
}

/* (measured in the original game: 25 of 25 sticks killed a full-health dummy): a plasma grenade
stuck to a unit kills it outright with its attached-explosion damage, then the explosion hits everyone else by the blast distance rule above.
TRUE with the measured damage rules on when the object it is stuck to is an infantry biped (projectiles.c, Halo 2
mode's attached detonation damage). Only bipeds were measured,
so vehicles (a Scorpion, Wraith, Banshee, Phantom, turret) and Hunters (never measured) take the grenade's ordinary
damage. HALO_H2_STUCK_KILLS_ALL_UNITS=1: every unit, as before */
/* (a later, corrected measurement): the attached effect is 400 raw points through the
normal shield / body rules (an explosion's x0.5 on a shield: shield 70 = 140 raw, body 260 -> a full MP Spartan or
Elite dies, 3 of 3; a 3x overshield, 210 points, survives with 9.45 left) and it is for bipeds only - on a Ghost,
Wraith, Banshee, Warthog or Scorpion it did nothing (0 of 10; the grenade's ordinary blast is what hurts a vehicle).
So not "killed outright": HALO_H2_SPEC_STUCK (ON; =0 the outright kill as before). Hunters (not measured) and the
other units (turrets...) keep the effect's own damage. The stuck object noted for the damage that follows at once
(projectiles.c calls object_cause_damage right after this) */
static struct { long object; long tick; } h2_spec_stuck = { NONE, 0 };
/* (the biped the 400 went into this update - its own grenade's blast spares it) */
static struct { long object; long tick; } h2_spec_stuck_spared = { NONE, 0 };

static int h2_spec_stuck_400(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *own = getenv("HALO_H2_SPEC_STUCK"), *all = getenv("HALO_H2_SPEC_PLAY");

		on = own && *own ? atoi(own) != 0 : !(all && *all && !atoi(all));
	}
	return on;
}

H2_ALIGN void h2_spec_stuck_damage(long object_index, long definition_index, unsigned long damage_flags, real *total_damage)
{
	struct object_datum *object;
	char const *name, *slash;
	static char const *const vehicles[] = { "ghost", "wraith", "banshee", "warthog", "scorpion" };
	size_t k;

	if (HALO_ENV_ONCE("HALO_H2_SPEC_VEHICLE_DAMAGE_LOG") && (object = object_try_and_get(object_index)) != NULL &&
		object->object.type == _object_type_vehicle)
	{
		platform_log("h2 spec vehicle damage %ld: %s %08lx takes %s %.3f (area %d) body %.1f",
			(long)game_time_get(), tag_get_name(object->definition_index), (unsigned long)object_index,
			definition_index != NONE ? tag_get_name(definition_index) : "-", *total_damage,
			TEST_FLAG(damage_flags, _damage_area_of_effect_bit) ? 1 : 0, object->object.body_vitality);
	}
	/* ("then the explosion hits everyone else" - the grenade's own damage (its blast, its
	other effects) does not land again on the biped it was stuck to, in the update the 400 went in: the measured 3x
	overshield took 200 in all, 9.45 left) */
	if (h2_spec_stuck_spared.object == object_index && h2_spec_stuck_spared.tick == (long)game_time_get() &&
		definition_index != NONE && tag_get_name(definition_index) && strstr(tag_get_name(definition_index), "grenade"))
	{
		if (HALO_ENV_ONCE("HALO_H2_SPEC_AREA_LOG"))
			platform_log("h2 spec stuck: %08lx: its own grenade's %s %.1f (area %d) -> 0 (D-15b: the others)", (unsigned long)object_index,
				tag_get_name(definition_index), *total_damage, TEST_FLAG(damage_flags, _damage_area_of_effect_bit) ? 1 : 0);
		*total_damage = 0.0f;
		return;
	}
	if (h2_spec_stuck.object == NONE || h2_spec_stuck.object != object_index || h2_spec_stuck.tick != (long)game_time_get() ||
		TEST_FLAG(damage_flags, _damage_area_of_effect_bit))
	{
		return;
	}
	h2_spec_stuck.object = NONE;
	if (!(object = object_try_and_get(object_index)))
		return;
	name = tag_get_name(object->definition_index);
	slash = name ? strrchr(name, '\\') : NULL;
	name = slash ? slash + 1 : name ? name : "";
	if (object->object.type == _object_type_biped && !strstr(name, "hunter"))
	{
		/* (the measured 400 raw takes the shield at x0.5 - 200 shield points. A shield
		holding more than 200 (an overshield: 3x = 210 survived with 9.45, 2 of 2; 2x = 140 died) keeps the rest
		and the body is untouched: done here, the engine's own shield multiplier for this effect is not the measured one.
		At 200 or less the 400 raw goes through the engine as before: the shield breaks and the body dies) */
		real shield_points = object->object.shield_vitality * object->object.maximum_shield_vitality;

		h2_spec_stuck_spared.object = object_index;
		h2_spec_stuck_spared.tick = (long)game_time_get();
		if (shield_points > 200.0f && object->object.maximum_shield_vitality > 0.0f)
		{
			object->object.shield_vitality -= 200.0f / object->object.maximum_shield_vitality;
			if (HALO_ENV_ONCE("HALO_H2_SPEC_AREA_LOG"))
				platform_log("h2 spec stuck: %s %08lx: the attached effect %.1f -> 200 off a %.1f-point shield (%.1f left), body untouched", name,
					(unsigned long)object_index, *total_damage, shield_points, shield_points - 200.0f);
			*total_damage = 0.0f;
			return;
		}
		if (HALO_ENV_ONCE("HALO_H2_SPEC_AREA_LOG"))
			platform_log("h2 spec stuck: %s %08lx: the attached effect %.1f -> 400 raw", name, (unsigned long)object_index, *total_damage);
		*total_damage = 400.0f;
		return;
	}
	if (object->object.type == _object_type_vehicle)
	{
		for (k = 0; k < NUMBEROF(vehicles); k++)
		{
			size_t n = strlen(vehicles[k]);

			if (!strncmp(name, vehicles[k], n) && (name[n] == 0 || name[n] == '_'))
			{
				if (HALO_ENV_ONCE("HALO_H2_SPEC_AREA_LOG"))
					platform_log("h2 spec stuck: %s %08lx: the attached effect %.1f -> 0", name, (unsigned long)object_index, *total_damage);
				*total_damage = 0.0f;
				return;
			}
		}
	}
}

boolean h2_spec_stuck_kills(long object_index)
{
	struct object_datum *object;
	char const *name;

	if (!h2_spec_damage_on() || object_index == NONE || (object = object_try_and_get(object_index)) == NULL)
		return FALSE;
	if (h2_spec_stuck_400())
	{
		h2_spec_stuck.object = object_index;
		h2_spec_stuck.tick = (long)game_time_get();
		return FALSE;
	}
	if (getenv("HALO_H2_STUCK_KILLS_ALL_UNITS") && atoi(getenv("HALO_H2_STUCK_KILLS_ALL_UNITS")))
		return TEST_FLAG(_object_mask_unit, object->object.type);
	if (object->object.type != _object_type_biped)
		return FALSE;
	name = tag_get_name(object->definition_index);
	return !(name && strstr(name, "hunter"));
}
