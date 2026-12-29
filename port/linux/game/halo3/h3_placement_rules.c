/*
H3_PLACEMENT_RULES.C

A Halo 3 scenario's vehicle, weapon, equipment, scenery and crate placements each end in their multiplayer settings.
Two of them are kept here, by the placement's position, for the game to ask as it makes the map's objects:

- the symmetry at 0 (0 every game, 1 symmetric games only, 2 asymmetric games only): the object is made only in
  games whose rules match. The game's item spawns and vehicle placements ask as they make theirs; the map's scenery
  and crates, which the level makes whatever the game, are taken away as the game starts when placed for the other
  kind (h3_placement_rules_update), on every machine alike;
- a weapon's spare clips at 8, when a map variant is laid over the map: the weapon is made with a loaded magazine and
  that many more. A map's own placement leaves a weapon the rounds its tag gives it.

As Halo 3 does it (Aaron Summers' Halo 3 decomp, summers-aaron/halo-3 fd01065: game/game_engine.cpp
game_engine_spawn_variant_objects - an object is made when the game's rules are symmetric and it is placed for
symmetric games, or asymmetric and placed for those, and always in a Forge game; scenario/scenario_map_variant.cpp, the
multiplayer properties applied to a new object - a weapon's total rounds (spare clips + 1) x its magazine's loaded
maximum; items/weapons.cpp weapon_set_total_rounds - the loaded rounds no more than that total, the rest held up to
the magazine's maximum).

HALO_H3_PLACEMENT_RULES=0: none kept, every placement made in every game with its tag's rounds.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "h3_placement_rules.h"

#ifdef HALO_HALO2

#include "../halo2/h3_cache.h"
#include "../halo2/h3_forge.h"
#include "../halo2/h3_level.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "objects/objects.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

void platform_log(const char *format, ...);

/* ---------- constants */

enum
{
	PLACEMENT_FLAGS = 4,
	PLACEMENT_POSITION = 8,
	/* (a placement's multiplayer settings: its last bytes) */
	MULTIPLAYER_SIZE = 0x34,
	MULTIPLAYER_SYMMETRY = 0,
	MULTIPLAYER_SPARE_CLIPS = 8,
	/* (flags of a placement the level does not make: not placed automatically, never placed) */
	PLACEMENT_FLAGS_NOT_MADE = 0x9,
	MAXIMUM_RULES = 1024,
	/* (a level opens its map more than once, and an export opens another map's file beside the one played) */
	MAXIMUM_MAPS = 4,
	SPARE_CLIPS_NONE = -1,
	/* (the map's scenery and crates of the other kind of game: how many are taken away, and how long a joined
	machine waits for its host's word that the game is a Forge game, which shows them all) */
	MAXIMUM_TAKEN = 256,
	TAKEN_CLIENT_WAIT_TICKS = 90,
};

/* (how near a made object's place is to its placement's: the level keeps a placement's position as it is read) */
#define PLACEMENT_EPSILON 0.01f

/* ---------- structures */

struct placement_rule
{
	float position[3];
	/* 1 symmetric games only, 2 asymmetric games only, 0 every game */
	unsigned char symmetry;
	/* (a scenery or crate placement: made by the level, not by the game) */
	boolean scenery;
	short spare_clips;
};

struct placement_map
{
	char name[32];
	unsigned long stamp;
	long count;
	struct placement_rule rules[MAXIMUM_RULES];
};

/* ---------- globals */

static struct
{
	pthread_mutex_t lock;
	unsigned long stamp;
	struct placement_map maps[MAXIMUM_MAPS];
} placement_rules = { PTHREAD_MUTEX_INITIALIZER, 0, { { { 0 }, 0, 0, { { { 0 }, 0, 0, 0 } } } } };

/* (the game's thread) the loaded map's scenery and crates that have a symmetry, found as its first tick runs; taken
away at `due` if the game is of the other kind */
static struct
{
	boolean pending, found;
	long due;
	long count;
	long objects[MAXIMUM_TAKEN];
	unsigned char symmetry[MAXIMUM_TAKEN];
} placement_taken;

/* the scenario's placement blocks: where each is, its elements' size, whether it holds weapons, whether the level
makes its objects itself */
static struct { unsigned long placements, size; boolean weapons, scenery; char const *word; } const placement_blocks[] =
{
	{ 0xE4, 0xA8, FALSE, FALSE, "vehicles" },
	{ 0x114, 0xA8, TRUE, FALSE, "weapons" },
	{ 0xFC, 0x8C, FALSE, FALSE, "equipment" },
	{ 0xB4, 0xB4, FALSE, TRUE, "scenery" },
	{ 0x5BC, 0xB0, FALSE, TRUE, "crates" },
};

/* ---------- code */

static boolean placement_rules_on(void)
{
	char const *setting = getenv("HALO_H3_PLACEMENT_RULES");

	return !(setting && !atoi(setting));
}

static unsigned long get32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

void h3_placement_rules_read(
	struct h3_cache *cache,
	unsigned long scenario,
	float const *variant_positions,
	long variant_count)
{
	/* (made here, under the lock, then kept in its map's place) */
	static struct placement_map scratch;
	struct placement_map *map = &scratch;
	long symmetric = 0, asymmetric = 0, clips = 0, m, oldest = 0;
	boolean variant_laid = variant_positions && variant_count > 0;
	unsigned b;

	pthread_mutex_lock(&placement_rules.lock);
	memset(map, 0, sizeof(*map));
	snprintf(map->name, sizeof(map->name), "%s", h3_cache_name(cache));
	for (b = 0; placement_rules_on() && b < sizeof(placement_blocks) / sizeof(placement_blocks[0]); b++)
	{
		unsigned long size = placement_blocks[b].size, elements;
		long count, i;

		if (!h3_cache_block(cache, scenario + placement_blocks[b].placements, size, &count, &elements) || count > 0x4000)
			continue;
		for (i = 0; i < count && map->count < MAXIMUM_RULES; i++)
		{
			unsigned char head[PLACEMENT_POSITION + 12], mp[MULTIPLAYER_SPARE_CLIPS + 1];
			struct placement_rule rule;
			boolean variants = FALSE;
			long v;
			int k;

			if (!h3_cache_read(cache, elements + size * (unsigned long)i, sizeof(head), head) ||
				!h3_cache_read(cache, elements + size * (unsigned long)i + size - MULTIPLAYER_SIZE, sizeof(mp), mp) ||
				(get32(head + PLACEMENT_FLAGS) & PLACEMENT_FLAGS_NOT_MADE))
			{
				continue;
			}
			rule.symmetry = (unsigned char)(get32(mp + MULTIPLAYER_SYMMETRY) == 1 ? 1 : get32(mp + MULTIPLAYER_SYMMETRY) == 2 ? 2 : 0);
			rule.scenery = placement_blocks[b].scenery;
			for (k = 0; k < 3; k++)
			{
				unsigned int word = (unsigned int)get32(head + PLACEMENT_POSITION + 4 * k);

				memcpy(&rule.position[k], &word, sizeof(float));
			}
			/* (a weapon the variant placed or moved: the variant's spare clips; the map's others keep their tags' rounds) */
			for (v = 0; placement_blocks[b].weapons && !variants && v < variant_count; v++)
				variants = fabsf(variant_positions[3 * v] - rule.position[0]) < PLACEMENT_EPSILON &&
					fabsf(variant_positions[3 * v + 1] - rule.position[1]) < PLACEMENT_EPSILON &&
					fabsf(variant_positions[3 * v + 2] - rule.position[2]) < PLACEMENT_EPSILON;
			rule.spare_clips = (short)(variants ? mp[MULTIPLAYER_SPARE_CLIPS] : SPARE_CLIPS_NONE);
			if (!rule.symmetry && rule.spare_clips == SPARE_CLIPS_NONE)
				continue;
			symmetric += rule.symmetry == 1;
			asymmetric += rule.symmetry == 2;
			clips += rule.spare_clips != SPARE_CLIPS_NONE;
			map->rules[map->count++] = rule;
		}
	}
	for (m = 0; m < MAXIMUM_MAPS; m++)
	{
		if (!strcmp(placement_rules.maps[m].name, map->name))
			break;
		if (placement_rules.maps[m].stamp < placement_rules.maps[oldest].stamp)
			oldest = m;
	}
	if (m == MAXIMUM_MAPS)
		m = oldest;
	/* (the same map opened again says the same once: a level opens its map more than once) */
	if (strcmp(placement_rules.maps[m].name, map->name) || placement_rules.maps[m].count != map->count ||
		memcmp(placement_rules.maps[m].rules, map->rules, sizeof(map->rules[0]) * (size_t)map->count))
	{
		platform_log("h3 placement rules: %s: %ld placements for symmetric games only, %ld for asymmetric games only%s%ld%s",
			map->name, symmetric, asymmetric, variant_laid ? ", a map variant's spare clips on " : "", variant_laid ? clips : 0L,
			variant_laid ? " weapons" : "");
	}
	map->stamp = ++placement_rules.stamp;
	placement_rules.maps[m] = *map;
	pthread_mutex_unlock(&placement_rules.lock);
}

/* the loaded map's rule for what it places at a point. FALSE: none */
static boolean placement_rule_at(float const *position, struct placement_rule *rule)
{
	char const *name = h3_forge_map();
	boolean found = FALSE;
	long m, i;

	if (!h3_level_direct_loaded() || !name || !name[0])
		return FALSE;
	pthread_mutex_lock(&placement_rules.lock);
	for (m = 0; m < MAXIMUM_MAPS && !found; m++)
	{
		struct placement_map const *map = &placement_rules.maps[m];

		if (strcmp(map->name, name))
			continue;
		for (i = 0; i < map->count; i++)
		{
			if (fabsf(map->rules[i].position[0] - position[0]) < PLACEMENT_EPSILON &&
				fabsf(map->rules[i].position[1] - position[1]) < PLACEMENT_EPSILON &&
				fabsf(map->rules[i].position[2] - position[2]) < PLACEMENT_EPSILON)
			{
				*rule = map->rules[i];
				found = TRUE;
				break;
			}
		}
		break;
	}
	pthread_mutex_unlock(&placement_rules.lock);
	return found;
}

/* (HALO_H3_PLACEMENT_LOG=1) what the rules did, said in the log */
static boolean placement_rules_logged(void)
{
	static int logged = -1;

	if (logged < 0)
		logged = getenv("HALO_H3_PLACEMENT_LOG") && atoi(getenv("HALO_H3_PLACEMENT_LOG")) > 0;
	return logged > 0;
}

boolean h3_placement_rules_withheld(
	float const *position)
{
	extern int h3_gametypes_rules_symmetric(void);
	extern boolean forge_game_active(void);
	/* (the log: each placement left out said once a game, the first of them) */
	static float said[64][3];
	static long said_count, said_tick;
	struct placement_rule rule;
	boolean symmetric;

	if (!placement_rule_at(position, &rule) || !rule.symmetry || forge_game_active())
		return FALSE;
	symmetric = h3_gametypes_rules_symmetric() != 0;
	if (symmetric ? rule.symmetry != 2 : rule.symmetry != 1)
		return FALSE;
	if (placement_rules_logged())
	{
		long now = (long)game_time_get(), i;

		if (now < said_tick)
			said_count = 0;
		said_tick = now;
		for (i = 0; i < said_count; i++)
		{
			if (!memcmp(said[i], rule.position, sizeof(said[i])))
				break;
		}
		if (i == said_count && said_count < 64)
		{
			memcpy(said[said_count++], rule.position, sizeof(said[0]));
			platform_log("h3 placement rules: the placement at %.2f %.2f %.2f is for %s games only: not made in this %s game",
				rule.position[0], rule.position[1], rule.position[2], rule.symmetry == 1 ? "symmetric" : "asymmetric",
				symmetric ? "symmetric" : "asymmetric");
		}
	}
	return TRUE;
}

boolean h3_placement_rules_vehicle_withheld(
	void const *placement)
{
	return h3_placement_rules_withheld(((struct scenario_object_datum const *)placement)->position.n);
}

void h3_placement_rules_map_loaded(
	void)
{
	memset(&placement_taken, 0, sizeof(placement_taken));
	placement_taken.pending = TRUE;
}

void h3_placement_rules_update(
	void)
{
	extern int h3_gametypes_rules_symmetric(void);
	extern boolean forge_game_active(void);
	long i, taken = 0;
	boolean symmetric;

	if (!placement_taken.pending || !h3_level_direct_loaded() || !game_engine_running())
		return;
	if (!placement_taken.found)
	{
		/* (now, while each stands where its placement put it) */
		struct object_iterator iterator;
		struct object_datum *object;

		placement_taken.found = TRUE;
		placement_taken.due = (long)game_time_get() + (game_connection() == _game_connection_network_client ? TAKEN_CLIENT_WAIT_TICKS : 0);
		object_iterator_new(&iterator, _object_mask_scenery, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && placement_taken.count < MAXIMUM_TAKEN)
		{
			struct placement_rule rule;

			if (object->object.parent_object_index != NONE || !placement_rule_at(&object->object.position.x, &rule) || !rule.scenery ||
				!rule.symmetry)
			{
				continue;
			}
			placement_taken.objects[placement_taken.count] = iterator.index;
			placement_taken.symmetry[placement_taken.count++] = rule.symmetry;
		}
		if (!placement_taken.count)
			placement_taken.pending = FALSE;
	}
	if (!placement_taken.pending || (long)game_time_get() < placement_taken.due)
		return;
	placement_taken.pending = FALSE;
	/* (a Forge game shows every object) */
	if (forge_game_active())
		return;
	symmetric = h3_gametypes_rules_symmetric() != 0;
	for (i = 0; i < placement_taken.count; i++)
	{
		struct object_datum *object = object_try_and_get(placement_taken.objects[i]);

		if (!object || (symmetric ? placement_taken.symmetry[i] != 2 : placement_taken.symmetry[i] != 1))
			continue;
		if (placement_rules_logged())
			platform_log("h3 placement rules: %s at %.2f %.2f %.2f is for %s games only: taken away in this %s game",
				tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
				symmetric ? "asymmetric" : "symmetric", symmetric ? "symmetric" : "asymmetric");
		object_delete(placement_taken.objects[i]);
		taken++;
	}
	if (taken || placement_rules_logged())
		platform_log("h3 placement rules: %ld of the map's %ld scenery and crates with a symmetry taken away in this %s game", taken,
			placement_taken.count, symmetric ? "symmetric" : "asymmetric");
}

void h3_placement_rules_item_made(
	float const *position,
	long item_index)
{
	struct placement_rule rule;
	struct object_datum *object = item_index != NONE ? object_try_and_get(item_index) : NULL;
	struct weapon_definition const *definition;
	struct weapon_magazine_definition const *magazine;
	struct weapon_magazine *rounds;
	long total;

	if (!object || !placement_rule_at(position, &rule))
		return;
	if (rule.symmetry && placement_rules_logged())
	{
		platform_log("h3 placement rules: %s made at %.2f %.2f %.2f, a placement for %s games only",
			tag_get_name(object->definition_index), position[0], position[1], position[2],
			rule.symmetry == 1 ? "symmetric" : "asymmetric");
	}
	if (object->object.type != _object_type_weapon || rule.spare_clips == SPARE_CLIPS_NONE)
		return;
	definition = weapon_definition_get(object->definition_index);
	if (!definition || definition->weapon.magazines.count <= 0)
		return;
	magazine = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition);
	if (!magazine || magazine->rounds_loaded_maximum <= 0)
		return;
	rounds = &((struct weapon_datum *)object)->weapon.magazines[0];
	total = ((long)rule.spare_clips + 1) * magazine->rounds_loaded_maximum;
	if (rounds->rounds_loaded > total)
		rounds->rounds_loaded = (short)total;
	rounds->rounds_total = (short)MIN(total - rounds->rounds_loaded, (long)MAX(magazine->rounds_total_maximum, 0));
	if (placement_rules_logged())
	{
		platform_log("h3 placement rules: %s made at %.2f %.2f %.2f with %d spare clips: %d loaded, %d held",
			tag_get_name(object->definition_index), position[0], position[1], position[2], (int)rule.spare_clips,
			(int)rounds->rounds_loaded, (int)rounds->rounds_total);
	}
}

#else

void h3_placement_rules_read(struct h3_cache *cache, unsigned long scenario, float const *variant_positions, long variant_count)
{
	(void)cache;
	(void)scenario;
	(void)variant_positions;
	(void)variant_count;
}

boolean h3_placement_rules_withheld(float const *position)
{
	(void)position;
	return FALSE;
}

boolean h3_placement_rules_vehicle_withheld(void const *placement)
{
	(void)placement;
	return FALSE;
}

void h3_placement_rules_map_loaded(void)
{
}

void h3_placement_rules_update(void)
{
}

void h3_placement_rules_item_made(float const *position, long item_index)
{
	(void)position;
	(void)item_index;
}

#endif
