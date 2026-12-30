/*
H3_VARIANTS.C

Halo 3's built-in game variants, read from a level's own files.

A Halo 3 map's multiplayer globals (mulg) name the game engine settings
(wezr): the built-in variants of every game type - Slayer, Team Slayer,
Rockets, Elimination, Duel; Oddball's, Capture the Flag's and so on - each
with its rounds, respawn times, lives, score to win, its weapon and vehicle
sets and the trait set every player has, and the trait sets by name. The
multiplayer globals also name the weapons a trait set or a weapon set can
ask for, and the weapon sets (what each replaces a weapon placed on the map
with).

Read with h3_cache.c as the level is made (MCC's layout; an Xbox 360 map's
is the same once translated; offsets as the public Assembly plugins give
them). The game plays by them in h3_gameplay.c (a stock game type's score
and respawn times) and h3_gametypes.c (the built-in variants by name, their
traits).

The multiplayer globals' universal block (0, 0xD0 an element): the weapon
names at 0x78 (0x18 each: the name's string id, the weapon's reference at
8), the weapon sets at 0xA8 (0x10 each: the name, then the replacements at
4 - 8 bytes each: the placed weapon's name, the name of what replaces it),
the game engine settings' reference at 0xC0.

The game engine settings: the trait sets at 4 (0x40 each: the name, then a
list of one element for the shield traits at 4, the weapon traits at 0x10,
the movement traits at 0x1C, the appearance traits at 0x28 and the sensor
traits at 0x34), then a list of variants for each game type from 0x10, 0xC
apart. Every variant begins alike: its name's string id, its description's,
then four lists of one element - at 8 the rounds (0x8: teams in bit 0 of
its flags, the round's minutes at 4, the rounds at 5, the early victory
count at 6, what a round resets at 7), at 0x14 the respawns (0x10: lives at
2, a team's lives at 3, the respawn time at 4, the suicide penalty at 5,
the betrayal penalty at 6, the respawn time's growth at 7), at 0x20 the
social settings (friendly fire in bit 3) and at 0x2C the map's (0x20:
grenades on the map in bit 0 of its flags, indestructible vehicles in bit
1, the players' trait set at 4, the weapon set at 8, the vehicle set at
0xC). The respawns' element also names the trait set a player has after he
respawns (8) and for how many seconds (0xC). The type's own settings follow
at 0x38, with the trait sets of its roles: Slayer's leader 0x4C; Oddball's
ball carrier 0x4C; CTF's flag carrier 0x4C; Assault's bomb carrier 0x50;
Infection's zombie 0x4C, first zombie 0x50, last human 0x58; King's player
inside the hill 0x48; Juggernaut's juggernaut 0x50; VIP's VIP 0x58.

The multiplayer globals' vehicle names are at 0x84 (0x14 each: the name,
the vehicle's reference at 4) and the vehicle sets at 0xB4, laid out as the
weapon sets.

HALO_H3_VARIANTS_LOG=1: everything read, a line a variant and a trait set.
*/

/* ---------- headers */

#include "cseries.h"
#include "h2_make_state.h"

#include "h3_cache.h"
#include "h3_variants.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	H3V_MAXIMUM_VARIANTS = 64,
	H3V_MAXIMUM_TRAITS = 64,
	H3V_MAXIMUM_WEAPONS = 64,
	H3V_MAXIMUM_WEAPON_SETS = 32,
	H3V_MAXIMUM_SET_ENTRIES = 40,
	H3V_PATH_SIZE = 128,
	H3V_MULG_VEHICLES = 0x84,
	H3V_MULG_VEHICLE_SETS = 0xB4,

	H3V_MULG_WEAPONS = 0x78,
	H3V_MULG_WEAPON_SETS = 0xA8,
	H3V_MULG_SETTINGS = 0xC0,
	H3V_TRAIT_SETS = 0x4,
	H3V_TRAIT_SET_SIZE = 0x40,
	H3V_VARIANTS = 0x10,
};

/* each type's variants: the element's size and where its score to win is
(NONE: it has none) */
static struct { char const *name; unsigned long size; long score; } const h3v_types[NUMBER_OF_H3_VARIANT_TYPES] =
{
	{ "slayer", 0x50, 0x3A }, { "oddball", 0x50, 0x3E }, { "ctf", 0x50, 0x46 }, { "assault", 0x58, 0x44 },
	{ "infection", 0x5C, NONE }, { "king", 0x4C, 0x3C }, { "territories", 0x4C, NONE }, { "juggernaut", 0x54, 0x44 },
	{ "vip", 0x5C, 0x3C },
};

/* the settings' choices, as the file numbers them (0: unchanged) */
static short const h3v_damage_resistance[] = { NONE, 10, 50, 90, 100, 110, 150, 200, 300, 500, 1000, 2000, H3_TRAIT_INVULNERABLE, H3_TRAIT_INVULNERABLE };
static short const h3v_shields[] = { NONE, 0, 100, 200, 300, 400 };
static short const h3v_shield_recharge[] = { NONE, -25, -10, -5, 0, 50, 90, 100, 110, 200 };
static short const h3v_damage[] = { NONE, 0, 25, 50, 75, 90, 100, 110, 125, 150, 200, 300, H3_TRAIT_FATALITY };
static short const h3v_speed[] = { NONE, 25, 50, 75, 90, 100, 110, 125, 150, 200, 300 };
static short const h3v_gravity[] = { NONE, 50, 75, 100, 150, 200 };
static short const h3v_touch_return[] = { NONE, 0, 5, 10, 15, 20, 30, 45, 60 };
static short const h3v_hill_seconds[] = { 0, 10, 15, 30, 60, 120, 180, 240, 300 };

/* where each type's variant names its roles' trait sets (0: none) */
static unsigned char const h3v_role_offsets[NUMBER_OF_H3_VARIANT_TYPES][NUMBER_OF_H3_VARIANT_ROLES] =
{
	/* (carrier, zombie, first zombie, last human, hill, juggernaut, VIP, leader) */
	/* slayer */      { 0, 0, 0, 0, 0, 0, 0, 0x4C },
	/* oddball */     { 0x4C, 0, 0, 0, 0, 0, 0, 0 },
	/* ctf */         { 0x4C, 0, 0, 0, 0, 0, 0, 0 },
	/* assault */     { 0x50, 0, 0, 0, 0, 0, 0, 0 },
	/* infection */   { 0, 0x4C, 0x50, 0x58, 0, 0, 0, 0 },
	/* king */        { 0, 0, 0, 0, 0x48, 0, 0, 0 },
	/* territories */ { 0, 0, 0, 0, 0, 0, 0, 0 },
	/* juggernaut */  { 0, 0, 0, 0, 0, 0x50, 0, 0 },
	/* vip */         { 0, 0, 0, 0, 0, 0, 0x58, 0 },
};

#define H3V_CHOICE(table, value) ((value) < NUMBEROF(table) ? table[value] : (short)NONE)

/* ---------- globals */

static struct
{
	boolean loaded;
	long variant_count;
	struct h3_variant_settings variants[H3V_MAXIMUM_VARIANTS];
	long trait_count;
	struct h3_variant_traits traits[H3V_MAXIMUM_TRAITS];
	long weapon_count;
	struct { char name[H3_VARIANT_NAME_SIZE]; char path[H3V_PATH_SIZE]; } weapons[H3V_MAXIMUM_WEAPONS];
	long weapon_set_count;
	struct { char name[H3_VARIANT_NAME_SIZE]; long count, emptied; } weapon_sets[H3V_MAXIMUM_WEAPON_SETS];
	/* the weapon sets' ([0]) and the vehicle sets' ([1]) replacements, and the vehicle names */
	struct h3v_set
	{
		char name[H3_VARIANT_NAME_SIZE];
		long count;
#if defined(HALO_VITA)
		/* (the Vita: each name as its index among the weapons' or the vehicles' names (h3v_name_index), not the
		name - 190 KB less of its static memory, the same answers) */
		struct { short from, to; } entries[H3V_MAXIMUM_SET_ENTRIES];
#else
		struct { char from[H3_VARIANT_NAME_SIZE], to[H3_VARIANT_NAME_SIZE]; } entries[H3V_MAXIMUM_SET_ENTRIES];
#endif
	} sets[2][H3V_MAXIMUM_WEAPON_SETS];
	long set_count[2];
	long vehicle_count;
	struct { char name[H3_VARIANT_NAME_SIZE]; char path[H3V_PATH_SIZE]; } vehicles[H3V_MAXIMUM_WEAPONS];
} h3v;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3v);

/* ---------- private code */

static boolean h3v_log(void)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H3_VARIANTS_LOG") && atoi(getenv("HALO_H3_VARIANTS_LOG"));
	return log > 0;
}

static unsigned h3v_byte(struct h3_cache *cache, unsigned long address)
{
	unsigned char value = 0;

	h3_cache_read(cache, address, 1, &value);
	return value;
}

static void h3v_string(struct h3_cache *cache, unsigned long address, char *out)
{
	unsigned long id = h3_cache_read32(cache, address);

	snprintf(out, H3_VARIANT_NAME_SIZE, "%s", id ? h3_cache_string(cache, id) : "");
}

/* a list of one element at address: its element (FALSE: none) */
static boolean h3v_single(struct h3_cache *cache, unsigned long address, unsigned long size, unsigned long *element)
{
	long count;

	return h3_cache_block(cache, address, size, &count, element) && count >= 1;
}

/* a yes or no choice: NONE unchanged, else whether - yes numbered 1 (no 2), or 2 (no 1) */
static short h3v_switch(unsigned value, unsigned yes)
{
	return value == 0 || value > 2 ? (short)NONE : (short)(value == yes);
}

static void h3v_traits_read(struct h3_cache *cache, unsigned long at, struct h3_variant_traits *traits)
{
	unsigned long part;

	memset(traits, 0, sizeof(*traits));
	h3v_string(cache, at, traits->name);
	traits->damage_resistance = traits->shield_percent = traits->shield_recharge_percent = traits->damage_percent = NONE;
	traits->speed_percent = traits->gravity_percent = traits->headshot_immunity = traits->recharging_grenades = NONE;
	traits->weapon_pick_up = traits->infinite_ammo = traits->grenades = traits->waypoint = NONE;
	if (h3v_single(cache, at + 0x4, 0x8, &part))
	{
		traits->damage_resistance = H3V_CHOICE(h3v_damage_resistance, h3v_byte(cache, part));
		traits->shield_percent = H3V_CHOICE(h3v_shields, h3v_byte(cache, part + 1));
		traits->shield_recharge_percent = H3V_CHOICE(h3v_shield_recharge, h3v_byte(cache, part + 2));
		traits->headshot_immunity = h3v_switch(h3v_byte(cache, part + 3), 1);
	}
	if (h3v_single(cache, at + 0x10, 0x10, &part))
	{
		unsigned grenades = (unsigned short)h3_cache_read16(cache, part + 0xC);

		traits->damage_percent = H3V_CHOICE(h3v_damage, h3v_byte(cache, part));
		traits->recharging_grenades = h3v_switch(h3v_byte(cache, part + 1), 1);
		traits->weapon_pick_up = h3v_switch(h3v_byte(cache, part + 2), 1);
		traits->infinite_ammo = h3v_switch(h3v_byte(cache, part + 3), 2);
		h3v_string(cache, part + 4, traits->primary_weapon);
		h3v_string(cache, part + 8, traits->secondary_weapon);
		traits->grenades = grenades == 1 ? 1 : grenades == 2 ? 0 : (short)NONE;
	}
	if (h3v_single(cache, at + 0x1C, 0x4, &part))
	{
		unsigned vehicles = h3v_byte(cache, part + 2);

		traits->speed_percent = H3V_CHOICE(h3v_speed, h3v_byte(cache, part));
		traits->gravity_percent = H3V_CHOICE(h3v_gravity, h3v_byte(cache, part + 1));
		traits->vehicles = (short)(vehicles <= _h3_trait_vehicles_full ? vehicles : _h3_trait_vehicles_unchanged);
	}
	if (h3v_single(cache, at + 0x28, 0x4, &part))
	{
		unsigned waypoint = h3v_byte(cache, part + 1);

		traits->waypoint = waypoint >= 1 && waypoint <= 3 ? (short)(waypoint - 1) : (short)NONE;
	}
	/* (a weapon left as it is: the name "unchanged", as well as none) */
	if (!strcmp(traits->primary_weapon, "unchanged"))
		traits->primary_weapon[0] = 0;
	if (!strcmp(traits->secondary_weapon, "unchanged"))
		traits->secondary_weapon[0] = 0;
}

static void h3v_variant_read(struct h3_cache *cache, unsigned long at, short type, struct h3_variant_settings *variant)
{
	char name[H3_VARIANT_NAME_SIZE];
	unsigned long part;

	memset(variant, 0, sizeof(*variant));
	h3v_string(cache, at, name);
	snprintf(variant->name, sizeof(variant->name), "%s", !strncmp(name, "variant_name_", 13) ? name + 13 : name);
	variant->type = type;
	variant->rounds = 1;
	variant->grenades_on_map = TRUE;
	variant->friendly_fire = TRUE;
	variant->score_to_win = NONE;
	variant->ctf_touch_return_seconds = NONE;
	if (h3v_single(cache, at + 0x8, 0x8, &part))
	{
		variant->teams = (h3_cache_read32(cache, part) & 1) != 0;
		variant->round_minutes = (short)h3v_byte(cache, part + 4);
		variant->rounds = (short)h3v_byte(cache, part + 5);
		variant->early_victory_rounds = (short)h3v_byte(cache, part + 6);
		variant->round_reset = (short)h3v_byte(cache, part + 7);
	}
	if (h3v_single(cache, at + 0x14, 0x10, &part))
	{
		variant->lives = (short)h3v_byte(cache, part + 2);
		variant->team_lives = (short)h3v_byte(cache, part + 3);
		variant->respawn_seconds = (short)h3v_byte(cache, part + 4);
		variant->suicide_seconds = (short)h3v_byte(cache, part + 5);
		variant->betrayal_seconds = (short)h3v_byte(cache, part + 6);
		variant->respawn_growth_seconds = (short)h3v_byte(cache, part + 7);
		h3v_string(cache, part + 8, variant->respawn_traits);
		variant->respawn_traits_seconds = (short)h3v_byte(cache, part + 0xC);
	}
	if (h3v_single(cache, at + 0x20, 0x4, &part))
		variant->friendly_fire = (h3_cache_read32(cache, part) & 8) != 0;
	if (h3v_single(cache, at + 0x2C, 0x20, &part))
	{
		unsigned long flags = h3_cache_read32(cache, part);

		variant->grenades_on_map = (flags & 1) != 0;
		variant->indestructible_vehicles = (flags & 2) != 0;
		h3v_string(cache, part + 4, variant->player_traits);
		h3v_string(cache, part + 8, variant->weapon_set);
		h3v_string(cache, part + 0xC, variant->vehicle_set);
	}
	if (h3v_types[type].score != NONE)
		variant->score_to_win = h3_cache_read16(cache, at + (unsigned long)h3v_types[type].score);
	{
		short role;

		for (role = 0; role < NUMBER_OF_H3_VARIANT_ROLES; role++)
		{
			if (h3v_role_offsets[type][role])
				h3v_string(cache, at + h3v_role_offsets[type][role], variant->role_traits[role]);
		}
	}
	switch (type)
	{
	case _h3_variant_slayer:
		variant->kill_points = (short)(signed char)h3v_byte(cache, at + 0x3C);
		variant->suicide_points = (short)(signed char)h3v_byte(cache, at + 0x3F);
		variant->betrayal_points = (short)(signed char)h3v_byte(cache, at + 0x40);
		break;
	case _h3_variant_ctf:
		variant->ctf_game = h3_cache_read16(cache, at + 0x3E);
		variant->ctf_touch_return_seconds = H3V_CHOICE(h3v_touch_return, (unsigned short)h3_cache_read16(cache, at + 0x42));
		variant->ctf_flag_reset_seconds = h3_cache_read16(cache, at + 0x48);
		break;
	case _h3_variant_king:
		variant->king_hill_seconds = H3V_CHOICE(h3v_hill_seconds, (unsigned short)h3_cache_read16(cache, at + 0x40));
		break;
	}
}

#if defined(HALO_VITA)
enum
{
	/* (a set entry's name that is no weapon's or vehicle's of the lists: "", "none" - nothing, both -, or another) */
	H3V_NAME_EMPTY = -1,
	H3V_NAME_NONE = -2,
	H3V_NAME_OTHER = -3,
};

/* a name's index among the weapons' (which 0) or the vehicles' (1) names, the first it is; else H3V_NAME_EMPTY,
H3V_NAME_NONE or H3V_NAME_OTHER */
static short h3v_name_index(int which, char const *name)
{
	long count = which ? h3v.vehicle_count : h3v.weapon_count, k;

	if (!name[0])
		return H3V_NAME_EMPTY;
	if (!strcmp(name, "none"))
		return H3V_NAME_NONE;
	for (k = 0; k < count; k++)
	{
		if (!strcmp(which ? h3v.vehicles[k].name : h3v.weapons[k].name, name))
			return (short)k;
	}
	return H3V_NAME_OTHER;
}
#endif

/* the weapon sets' (which 0) or the vehicle sets' (1) replacements, each a list of names: the placed one, what it becomes */
static void h3v_sets_read(struct h3_cache *cache, unsigned long universal, int which)
{
#if defined(HALO_VITA)
	/* (as below, each entry's names kept as their indices (h3v_name_index), the log's line made as they are read) */
	unsigned long list;
	long count, k;

	if (!h3_cache_block(cache, universal + (which ? H3V_MULG_VEHICLE_SETS : H3V_MULG_WEAPON_SETS), 0x10, &count, &list))
		return;
	for (k = 0; k < count && h3v.set_count[which] < H3V_MAXIMUM_WEAPON_SETS; k++)
	{
		struct h3v_set *set = &h3v.sets[which][h3v.set_count[which]++];
		unsigned long entries;
		long entry_count, e, changed = 0;
		char line[512];
		int at = 0;

		line[0] = 0;
		h3v_string(cache, list + 0x10 * (unsigned long)k, set->name);
		if (!h3_cache_block(cache, list + 0x10 * (unsigned long)k + 4, 0x8, &entry_count, &entries))
			continue;
		for (e = 0; e < entry_count && set->count < H3V_MAXIMUM_SET_ENTRIES; e++)
		{
			char from[H3_VARIANT_NAME_SIZE], to[H3_VARIANT_NAME_SIZE];

			h3v_string(cache, entries + 8 * (unsigned long)e, from);
			h3v_string(cache, entries + 8 * (unsigned long)e + 4, to);
			set->entries[set->count].from = h3v_name_index(which, from);
			set->entries[set->count].to = h3v_name_index(which, to);
			if (strcmp(from, to))
			{
				changed++;
				if (at < (int)sizeof(line) - 90)
					at += snprintf(line + at, sizeof(line) - (size_t)at, " %s>%s", from, to[0] ? to : "none");
			}
			set->count++;
		}
		if (h3v_log())
			platform_log("h3 variants: %s set %s: %ld named, %ld changed:%s", which ? "vehicle" : "weapon", set->name, set->count, changed, line);
	}
#else
	unsigned long list;
	long count, k;

	if (!h3_cache_block(cache, universal + (which ? H3V_MULG_VEHICLE_SETS : H3V_MULG_WEAPON_SETS), 0x10, &count, &list))
		return;
	for (k = 0; k < count && h3v.set_count[which] < H3V_MAXIMUM_WEAPON_SETS; k++)
	{
		struct h3v_set *set = &h3v.sets[which][h3v.set_count[which]++];
		unsigned long entries;
		long entry_count, e, changed = 0;

		h3v_string(cache, list + 0x10 * (unsigned long)k, set->name);
		if (!h3_cache_block(cache, list + 0x10 * (unsigned long)k + 4, 0x8, &entry_count, &entries))
			continue;
		for (e = 0; e < entry_count && set->count < H3V_MAXIMUM_SET_ENTRIES; e++)
		{
			h3v_string(cache, entries + 8 * (unsigned long)e, set->entries[set->count].from);
			h3v_string(cache, entries + 8 * (unsigned long)e + 4, set->entries[set->count].to);
			changed += strcmp(set->entries[set->count].from, set->entries[set->count].to) != 0;
			set->count++;
		}
		if (h3v_log())
		{
			char line[512];
			int at = 0;

			line[0] = 0;
			for (e = 0; e < set->count && at < (int)sizeof(line) - 90; e++)
			{
				if (strcmp(set->entries[e].from, set->entries[e].to))
					at += snprintf(line + at, sizeof(line) - (size_t)at, " %s>%s", set->entries[e].from, set->entries[e].to[0] ? set->entries[e].to : "none");
			}
			platform_log("h3 variants: %s set %s: %ld named, %ld changed:%s", which ? "vehicle" : "weapon", set->name, set->count, changed, line);
		}
	}
#endif
}

/* ---------- public code */

void h3_variants_level_read(struct h3_cache *cache)
{
	long globals = cache ? h3_cache_find_tag(cache, 'mulg', NULL) : NONE, settings, count, k;
	struct h3_cache_tag tag;
	unsigned long universal, list;
	short type;

	memset(&h3v, 0, sizeof(h3v));
	if (globals == NONE || !h3_cache_tag_get(cache, globals, &tag) || !tag.address || !h3v_single(cache, tag.address, 0xD0, &universal))
		return;
	if (h3_cache_block(cache, universal + H3V_MULG_WEAPONS, 0x18, &count, &list))
	{
		for (k = 0; k < count && h3v.weapon_count < H3V_MAXIMUM_WEAPONS; k++)
		{
			long weapon = h3_cache_reference(cache, list + 0x18 * (unsigned long)k + 8);

			h3v_string(cache, list + 0x18 * (unsigned long)k, h3v.weapons[h3v.weapon_count].name);
			snprintf(h3v.weapons[h3v.weapon_count].path, H3V_PATH_SIZE, "%s", weapon != NONE ? h3_cache_tag_name(cache, weapon) : "");
			if (h3v.weapons[h3v.weapon_count].name[0])
				h3v.weapon_count++;
		}
	}
	if (h3_cache_block(cache, universal + H3V_MULG_WEAPON_SETS, 0x10, &count, &list))
	{
		for (k = 0; k < count && h3v.weapon_set_count < H3V_MAXIMUM_WEAPON_SETS; k++)
		{
			unsigned long entries;
			long entry_count, e;

			h3v_string(cache, list + 0x10 * (unsigned long)k, h3v.weapon_sets[h3v.weapon_set_count].name);
			if (h3_cache_block(cache, list + 0x10 * (unsigned long)k + 4, 0x8, &entry_count, &entries))
			{
				h3v.weapon_sets[h3v.weapon_set_count].count = entry_count;
				for (e = 0; e < entry_count; e++)
				{
					char to[H3_VARIANT_NAME_SIZE];

					h3v_string(cache, entries + 8 * (unsigned long)e + 4, to);
					if (!to[0] || !strcmp(to, "none"))
						h3v.weapon_sets[h3v.weapon_set_count].emptied++;
				}
			}
			if (h3v_log())
				platform_log("h3 variants: weapon set %s: %ld weapons named, %ld taken off the map", h3v.weapon_sets[h3v.weapon_set_count].name,
					h3v.weapon_sets[h3v.weapon_set_count].count, h3v.weapon_sets[h3v.weapon_set_count].emptied);
			h3v.weapon_set_count++;
		}
	}
	if (h3_cache_block(cache, universal + H3V_MULG_VEHICLES, 0x14, &count, &list))
	{
		for (k = 0; k < count && h3v.vehicle_count < H3V_MAXIMUM_WEAPONS; k++)
		{
			long vehicle = h3_cache_reference(cache, list + 0x14 * (unsigned long)k + 4);

			h3v_string(cache, list + 0x14 * (unsigned long)k, h3v.vehicles[h3v.vehicle_count].name);
			snprintf(h3v.vehicles[h3v.vehicle_count].path, H3V_PATH_SIZE, "%s", vehicle != NONE ? h3_cache_tag_name(cache, vehicle) : "");
			if (h3v.vehicles[h3v.vehicle_count].name[0])
				h3v.vehicle_count++;
		}
	}
	h3v_sets_read(cache, universal, 0);
	h3v_sets_read(cache, universal, 1);
	settings = h3_cache_reference(cache, universal + H3V_MULG_SETTINGS);
	if (settings == NONE || !h3_cache_tag_get(cache, settings, &tag) || tag.group_tag != 'wezr' || !tag.address)
	{
		platform_log("h3 variants: the level names no game engine settings: the built-in variants are not read");
		return;
	}
	if (h3_cache_block(cache, tag.address + H3V_TRAIT_SETS, H3V_TRAIT_SET_SIZE, &count, &list))
	{
		for (k = 0; k < count && h3v.trait_count < H3V_MAXIMUM_TRAITS; k++)
		{
			struct h3_variant_traits *traits = &h3v.traits[h3v.trait_count++];

			h3v_traits_read(cache, list + H3V_TRAIT_SET_SIZE * (unsigned long)k, traits);
			if (h3v_log())
				platform_log("h3 variants: traits %s: resistance %d shields %d recharge %d headshot immunity %d, damage %d grenades recharge %d "
					"pick-up %d infinite ammo %d primary '%s' secondary '%s' grenades %d, speed %d gravity %d vehicles %d, waypoint %d",
					traits->name, (int)traits->damage_resistance, (int)traits->shield_percent, (int)traits->shield_recharge_percent,
					(int)traits->headshot_immunity, (int)traits->damage_percent, (int)traits->recharging_grenades, (int)traits->weapon_pick_up,
					(int)traits->infinite_ammo, traits->primary_weapon, traits->secondary_weapon, (int)traits->grenades, (int)traits->speed_percent,
					(int)traits->gravity_percent, (int)traits->vehicles, (int)traits->waypoint);
		}
	}
	for (type = 0; type < NUMBER_OF_H3_VARIANT_TYPES; type++)
	{
		if (!h3_cache_block(cache, tag.address + H3V_VARIANTS + 0xC * (unsigned long)type, h3v_types[type].size, &count, &list))
			continue;
		for (k = 0; k < count && h3v.variant_count < H3V_MAXIMUM_VARIANTS; k++)
		{
			struct h3_variant_settings *variant = &h3v.variants[h3v.variant_count++];

			h3v_variant_read(cache, list + h3v_types[type].size * (unsigned long)k, type, variant);
			if (h3v_log())
				platform_log("h3 variants: %s %s: %s, rounds %d of %d min (early victory %d, reset %d), lives %d team lives %d, respawn %d s "
					"suicide +%d s betrayal +%d s growth %d s, friendly fire %d, grenades on map %d, traits '%s' weapon set '%s' vehicle set '%s', "
					"score to win %d; slayer points %d %d %d; ctf game %d touch return %d s reset %d s; hill %d s; respawn traits '%s' %d s; "
					"role traits '%s' '%s' '%s' '%s' '%s' '%s' '%s' '%s'",
					h3v_types[type].name, variant->name, variant->teams ? "teams" : "free for all", (int)variant->rounds,
					(int)variant->round_minutes, (int)variant->early_victory_rounds, (int)variant->round_reset, (int)variant->lives,
					(int)variant->team_lives, (int)variant->respawn_seconds, (int)variant->suicide_seconds, (int)variant->betrayal_seconds,
					(int)variant->respawn_growth_seconds, (int)variant->friendly_fire, (int)variant->grenades_on_map, variant->player_traits,
					variant->weapon_set, variant->vehicle_set, (int)variant->score_to_win, (int)variant->kill_points, (int)variant->suicide_points,
					(int)variant->betrayal_points, (int)variant->ctf_game, (int)variant->ctf_touch_return_seconds,
					(int)variant->ctf_flag_reset_seconds, (int)variant->king_hill_seconds, variant->respawn_traits,
					(int)variant->respawn_traits_seconds, variant->role_traits[0], variant->role_traits[1], variant->role_traits[2],
					variant->role_traits[3], variant->role_traits[4], variant->role_traits[5], variant->role_traits[6], variant->role_traits[7]);
		}
	}
	h3v.loaded = h3v.variant_count > 0;
	platform_log("h3 variants: the level's game engine settings: %ld built-in variants, %ld trait sets, %ld weapon names, %ld weapon sets",
		h3v.variant_count, h3v.trait_count, h3v.weapon_count, h3v.weapon_set_count);
}

boolean h3_variants_loaded(void)
{
	return h3v.loaded;
}

struct h3_variant_settings const *h3_variants_find(short type, char const *name)
{
	long k;

	for (k = 0; name && k < h3v.variant_count; k++)
	{
		if (h3v.variants[k].type == type && !strcmp(h3v.variants[k].name, name))
			return &h3v.variants[k];
	}
	return NULL;
}

struct h3_variant_traits const *h3_variants_traits(char const *name)
{
	long k;

	if (!name || !name[0])
		return NULL;
	for (k = 0; k < h3v.trait_count; k++)
	{
		if (!strcmp(h3v.traits[k].name, name))
			return &h3v.traits[k];
	}
	return NULL;
}

char const *h3_variants_weapon_path(char const *name)
{
	long k;

	for (k = 0; name && name[0] && k < h3v.weapon_count; k++)
	{
		if (!strcmp(h3v.weapons[k].name, name))
			return h3v.weapons[k].path[0] ? h3v.weapons[k].path : NULL;
	}
	return NULL;
}

boolean h3_variants_weapon_set_empties(char const *name)
{
	long k;

	for (k = 0; name && name[0] && k < h3v.weapon_set_count; k++)
	{
		if (!strcmp(h3v.weapon_sets[k].name, name))
			return h3v.weapon_sets[k].count > 0 && h3v.weapon_sets[k].emptied == h3v.weapon_sets[k].count;
	}
	return FALSE;
}

/* a path's last name */
static char const *h3v_leaf(char const *path)
{
	char const *slash = path ? strrchr(path, '\\') : NULL;

	return slash ? slash + 1 : path;
}

char const *h3_variants_set_replaces(boolean vehicles, char const *set_name, char const *path)
{
	int which = vehicles ? 1 : 0;
	char const *leaf = h3v_leaf(path), *from = NULL, *to = NULL;
	struct h3v_set const *set = NULL;
	long count = vehicles ? h3v.vehicle_count : h3v.weapon_count, k;

	if (!set_name || !set_name[0] || !leaf || !leaf[0])
		return NULL;
	for (k = 0; k < h3v.set_count[which] && !set; k++)
	{
		if (!strcmp(h3v.sets[which][k].name, set_name))
			set = &h3v.sets[which][k];
	}
	/* (the name the multiplayer globals give the tag: the one whose tag has that last name - a tag made of a
	level's has its last name, some with "h3_" before it) */
	for (k = 0; set && k < count && !from; k++)
	{
		char const *named = h3v_leaf(vehicles ? h3v.vehicles[k].path : h3v.weapons[k].path);

		if (named && named[0] && (!strcmp(named, leaf) || (!strncmp(leaf, "h3_", 3) && !strcmp(named, leaf + 3))))
			from = vehicles ? h3v.vehicles[k].name : h3v.weapons[k].name;
	}
#if defined(HALO_VITA)
	if (set && from)
	{
		short own = h3v_name_index(which, from), into = H3V_NAME_OTHER;
		boolean found = FALSE;

		(void)to;
		for (k = 0; k < set->count && !found; k++)
		{
			if (set->entries[k].from == own)
			{
				into = set->entries[k].to;
				found = TRUE;
			}
		}
		if (!found || into == own)
			return NULL;
		if (into < 0)
			return "";
		return vehicles ? h3v.vehicles[into].path : h3v.weapons[into].path;
	}
	return NULL;
#else
	for (k = 0; set && from && k < set->count && !to; k++)
	{
		if (!strcmp(set->entries[k].from, from))
			to = set->entries[k].to;
	}
	if (!to || !strcmp(to, from))
		return NULL;
	if (!to[0] || !strcmp(to, "none"))
		return "";
	for (k = 0; k < count; k++)
	{
		if (!strcmp(vehicles ? h3v.vehicles[k].name : h3v.weapons[k].name, to))
			return vehicles ? h3v.vehicles[k].path : h3v.weapons[k].path;
	}
	return "";
#endif
}
