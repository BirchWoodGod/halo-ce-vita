/*
SHADOWRUN_ABILITIES.C

The Shadowrun prototype's abilities on its units, in Shadowrun mode only
(shadowrun_mode.c). Its executable keeps them in its units' objects (0xA80
bytes there, Halo's biped 0x480); here they are a table of our own beside
the players' units, so Halo's unit layout and game state are as they were.
Read from its executable in Ghidra and written fresh on our engine.

Teleport (magic 1) first. Its data is the unit's magic1 tag: the biped's
srud (a reference in Halo's padding, 0x45C), whose magic1 (0x100) is an
m1ed: a cooldown (0x80, ticks), the tick of the blink (0x84, counted down
from it), the time unseen (0x88, seconds), the distance (0x8C) and three
pairs of an effect and a damage effect (windup 0x90/0xA0, before 0xB0/0xC0,
after 0xD0/0xE0). The cast (its 0x15FB50) takes the unit's direction: its
velocity, else straight up standing still (down while 0xAC4, its own
state, is set; along its throttle when it pushes); the blink (0x1585C0)
moves its middle that far along it and looks there, among 45 points around
it, for the first that is not in the level and has room to stand, else it
stays where it was.

The cast is the button its maps' controller preset (the globals'
Shadowrun block, 0x90: 15) puts on abstract button 13, the left trigger,
the one Halo's grenade throw is on too: a player's grenade button.

What a unit owns is bought (shadowrun_buy_menu.c): an ability is a count
(its unit's 0x490 int[18], one at most), a tech a level (0x4D8 int[16]).
Its selected slot (0x534) is 0 for the grenade, else an ability's index
plus one: the grenade button throws with the grenade selected and casts
with a magic (its 0x9B810). Casting costs essence (0xA74, a float from 0
at the unit's start): the m1ed's level block (0xF0, 0x200 each, by the
unit's level 0x730, 0 here) has the cost at 0x100 (2), none in a vehicle
seat; it comes back (its 0x168B60) at the srud level block's (0x160,
0xA00 each) 0x404 a second once 0x408 seconds have passed since the last
spend (0xA78 counts the ticks), up to 0x400 less what tech holds (0xA7C,
0xA6C: not yet, nothing holds any here).

Not yet: the damage effects (camera shakes), the unseen time's move out of
the level (0 on its maps: the blink is in one tick), its 0xAC4 state, the
other magic and the tech's effects. Kept outside the game state: a saved
game or a network client does not carry it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/errors.h"
#include "effects/effects.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "objects/object_types.h"
#include "physics/collisions.h"
#include "objects/damage.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "sound/game_sound.h"
#include "text/text_group.h"
#include "game/game.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "ai/ai.h"
#include "ai/actors.h"
#include "ai/encounters.h"
#include "ai/ai_scenario_definitions.h"
#include "scenario/scenario_definitions.h"
#include "cutscene/recorded_animations.h"
#include "cutscene/recorded_animation_definitions.h"
#include "ai/ai_script.h"
#include "memory/data.h"
#include "scenario/scenario.h"
#include "halo_port_limits.h"
#include "shadowrun_mode.h"
#include "shadowrun_abilities.h"
#include "shadowrun_buy_menu.h"
#include "shadowrun_network.h"
#include "shadowrun_enemies.h"
#include "../../../../linux/game/mcc_grenades.h"
#include "game/game_globals.h"
#include "game/game_allegiance.h"
#include "items/weapons.h"
#include "items/equipment.h"
#include "interface/hud.h"
#include "text/unicode.h"

#include <stddef.h>

/* its steep ground (0.707 at 0x241F44, -0.707 at 0x24DDDC) */
#define SHADOWRUN_STEEP_GROUND_K 0.707f

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	SHADOWRUN_UNIT_DATA_TAG = 0x73727564,   /* 'srud' */
	SHADOWRUN_MAGIC1_TAG = 0x6D316564,      /* 'm1ed' */
	SHADOWRUN_MAGIC2_TAG = 0x6D326564,      /* 'm2ed' */
	SHADOWRUN_MAGIC3_TAG = 0x6D336564,      /* 'm3ed' */
	/* the biped's srud reference's index (its reference at 0x45C) */
	SHADOWRUN_BIPED_UNIT_DATA_INDEX = 0x468,
	/* the srud's magic1 reference's index (its reference at 0x100) */
	SHADOWRUN_UNIT_DATA_MAGIC1_INDEX = 0x10C,
	/* the srud's buy menu reference's index (its reference at 0x4F0), and
	the buym's sound for a cast it cannot pay (its reference at 0x6F0) */
	SHADOWRUN_UNIT_DATA_BUY_MENU_INDEX = 0x4FC,
	SHADOWRUN_BUY_MENU_TAG = 0x6275796D,    /* 'buym' */
	/* its globals' third grenade, the anti-magic grenade (its unit's 0x2E4) */
	SHADOWRUN_ANTIMAGIC_GRENADE_TYPE = 2,
	SHADOWRUN_BUY_MENU_CAST_FAILED_SOUND_INDEX = 0x6FC,
	/* the selected magic slots (its unit's 0x534): an ability's index + 1 */
	SHADOWRUN_MAGIC_TELEPORT = 1,
	SHADOWRUN_MAGIC_GUST = 2,
	SHADOWRUN_MAGIC_TREE_OF_LIFE = 3,
	SHADOWRUN_MAGIC_RESURRECTION = 4,
	SHADOWRUN_MAGIC_STRANGLE = 5,
	SHADOWRUN_MAGIC_SUMMON_ELEMENTAL = 6,
	SHADOWRUN_MAGIC_SPIRIT_ANIMAL = 7,
	SHADOWRUN_MAGIC_GHOST = 9,
	/* its line tests for a cast's aim (0x1000E9: front-facing surfaces,
	invisible ones left out, the structure, water, objects, keeping the
	location valid) */
	SHADOWRUN_CAST_COLLISION_FLAGS = 0x1000E9,
	/* at most this many trees (its unit's 0x594, 0x5A0 < 1) and thorns
	(0x53C, ten) a caster has */
	MAXIMUM_SHADOWRUN_TREES = 1,
	MAXIMUM_SHADOWRUN_THORNS = 10,
	/* the elementals (its unit's 0x5D0, five) and the raised dead (0x5E4,
	twenty) a caster keeps */
	MAXIMUM_SHADOWRUN_SUMMONS = 5,
	MAXIMUM_SHADOWRUN_ZOMBIES = 20,
	/* the summon's second line test, for where it stands (0x61: the
	structure and water, front-facing) */
	SHADOWRUN_SUMMON_PLACE_COLLISION_FLAGS = 0x61,
	/* its collision tests' flags (front-facing surfaces, the structure and
	water) */
	SHADOWRUN_TELEPORT_COLLISION_FLAGS = 0x61,
	NUMBER_OF_SHADOWRUN_TELEPORT_POINTS = 45,
};

/* ---------- structures */

/* the srud's level block's element (0xA00 bytes) as far as essence
reads it */
enum
{
	SHADOWRUN_UNIT_DATA_LEVELS = 0x160,
	SHADOWRUN_UNIT_DATA_LEVEL_SIZE = 0xA00,
	SHADOWRUN_LEVEL_ESSENCE_MAXIMUM = 0x400,     /* long */
	SHADOWRUN_LEVEL_ESSENCE_PER_SECOND = 0x404,  /* real */
	SHADOWRUN_LEVEL_ESSENCE_DELAY = 0x408,       /* real, seconds */
	/* the m1ed's level block's element (0x200 bytes): the cast's cost */
	SHADOWRUN_MAGIC_LEVEL_SIZE = 0x200,
	/* its t2ed's byte that lets Gecko climb with the artifact (0x94) */
	SHADOWRUN_GECKO_WITH_ARTIFACT = 0x94,
	/* its t2ed's Glider: the fall's scale (0x284, 0.2) and its scenery
	(0x288 "glider"); the srud level's scale (0x150) */
	SHADOWRUN_GLIDER_SCALE = 0x284,
	/* its t1ed's Enhanced Vision range (0x180, real) */
	SHADOWRUN_VISION_RANGE = 0x180,
	SHADOWRUN_GLIDER_SCENERY = 0x288,
	SHADOWRUN_LEVEL_GLIDER_SCALE = 0x150,
	SHADOWRUN_MAGIC_LEVEL_ESSENCE = 0x100,       /* long */
};

/* the m1ed tag, as far as Teleport reads it */
struct shadowrun_teleport_definition
{
	byte unknown00[0x80];
	long cooldown_ticks;               /* 0x80 */
	long blink_tick;                   /* 0x84 */
	real unseen_seconds;               /* 0x88 */
	real distance;                     /* 0x8C */
	struct tag_reference windup_effect;       /* 0x90 */
	struct tag_reference windup_damage;       /* 0xA0 */
	struct tag_reference before_effect;       /* 0xB0 */
	struct tag_reference before_damage;       /* 0xC0 */
	struct tag_reference after_effect;        /* 0xD0 */
	struct tag_reference after_damage;        /* 0xE0 */
	struct tag_block levels;                  /* 0xF0 */
};

typedef char verify_shadowrun_teleport_definition_after_damage[
	offsetof(struct shadowrun_teleport_definition, after_damage) == 0xE0 ? 1 : -1];

/* a player's unit's abilities (its own unit's 0x43C to 0x478, 0x534) */
struct shadowrun_unit_abilities
{
	long unit_index;
	long charges[NUMBER_OF_SHADOWRUN_ABILITIES]; /* 0x490 */
	long tech[NUMBER_OF_SHADOWRUN_TECH];          /* 0x4D8 */
	unsigned long tech_off;            /* (a slot's tech turned off: its 2005 toggles, 0x16ECC0) */
	long selected_slot;                /* 0x534 */
	boolean cast_requested;
	real essence;                      /* 0xA74 */
	long essence_ticks;                /* 0xA78 */
	long cooldown;                     /* 0x43C */
	real_vector3d direction;           /* 0x440 */
	real distance;                     /* 0x44C, 0: the tag's */
	boolean teleporting;               /* 0x450 */
	boolean unseen;                    /* 0x452 */
	long unseen_ticks;                 /* 0x454 */
	real_point3d start;                /* 0x464 */
	real_vector3d forward;             /* 0x470 */
	/* Tree of Life's tree (0x594 object, 0x598 its scale, 0x59C the
	ticks it grows yet) and its heal's effect count (the list's 0xC) */
	long tree_index;
	real tree_scale;
	long tree_grow_ticks;
	long tree_effect_ticks;
	/* (its 2005 throw: the grenade in the air, where it was, the cost and
	the grenade in hand before) */
	long tree_grenade_index;
	/* (2005's Smartlink: its laser (its unit's 0x788) and a teammate in
	its sight (0x783)) */
	long laser_index;
	boolean smartlink_friend;
	boolean tree_thrown;
	long tree_thrown_time;
	real_point3d tree_grenade_position;
	real tree_cost;
	short tree_previous_grenade;
	/* Strangle's thorns (0x53C, their scales 0x564) and its growth (0x590,
	shared with Spirit Animal's) */
	long thorn_indices[MAXIMUM_SHADOWRUN_THORNS];
	real thorn_scales[MAXIMUM_SHADOWRUN_THORNS];
	long thorn_count;                  /* 0x58C */
	long thorn_ticks;                  /* how long they stand (its 0x1CC) */
	long grow_ticks;                   /* 0x590 */
	boolean spirit_animal;             /* 0x5A4 */
	boolean ghost;                     /* 0x72C */
	long looping_effect_index;         /* 0x700 */
	/* Summon Elemental's actors (0x5D0) and Resurrection's raised dead
	(0x5E4), and the essence the elementals hold (0xA7C: off its most
	until they die) */
	long summon_actor_indices[MAXIMUM_SHADOWRUN_SUMMONS];
	long zombie_actor_indices[MAXIMUM_SHADOWRUN_ZOMBIES];
	long essence_held;                 /* 0xA7C */
	/* (a network game) its casts counted, the last one's slot; a client's
	count of them seen (their effects played) and its spirit animal's and
	ghost's looks as its host's state has them */
	long casts;
	long cast_slot;
	long casts_seen;
	boolean client_spirit_animal;
	boolean client_ghost;
	/* Glider (its biped's 0xABC cooldown, its object's 0x1A4 gravity scale,
	its glider scenery 0xAF0) */
	long glider_cooldown;
	real gravity_scale;
	long glider_index;
	/* its race's (the 2005 build's unit_update_sr 0x17DF10): its head
	(0xC18, its scenery's definition + 1 here, 0 none made), its heal's
	tick count (0x79C), the troll's rage (0x7A4), its last 15 ticks'
	damage (0x7BC, at 0x7B4) and its hold (0x7B8); the health and shield
	the last tick */
	/* the 2005 build's channelled Resurrection (0x4A8 channelling, 0x440
	its ticks left, 0x4AC its ball) */
	boolean resurrecting;
	long resurrection_ticks;
	long resurrection_ball_index;
	boolean loadout_given;             /* its player's 0x91 */
	long head_index;
	long head_definition;
	long heal_ticks;
	real rage;
	real rage_damage[15];
	long rage_slot;
	long rage_hold;
	real last_vitality;
	/* (an actor's cast, shadowrun_abilities_actor_cast: the point it
	casts at, its aim turned there as the cast is made) */
	/* (a player's melee seen started, logged once a swing) */
	boolean meleeing;
	boolean actor_aims;
	real_point3d actor_target;
	/* (an actor's Strangle or Summon waits for its unit's animation's next
	key frame or end: its unit's 0x554, 4 or 5, fired in 0x1793D0) */
	boolean cast_latched;
	long cast_latched_time;
	/* (an actor's tech dash, its unit's 0x494 ticks, 0x498 and 0x49C:
	shadowrun_abilities_actor_dash) */
	long dash_ticks;
	boolean dash_pending;
	real_point3d dash_target;
};

/* ---------- globals */

/* the offsets around the blink's end it looks at, in its own frame, each
times 0.6 (its table at 0x2935E0) */
static real const shadowrun_teleport_points[NUMBER_OF_SHADOWRUN_TELEPORT_POINTS][3] =
{
	{ 1.0f, 0.0f, 0.0f }, { 1.0f, -1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 1.0f }, { 1.0f, -1.0f, 1.0f },
	{ 1.0f, 1.0f, 1.0f }, { 1.0f, 0.0f, -1.0f }, { 1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, -1.0f },
	{ 0.5f, 0.0f, 0.0f }, { 0.5f, -1.0f, 0.0f }, { 0.5f, 1.0f, 0.0f }, { 0.5f, 0.0f, 1.0f }, { 0.5f, -1.0f, 1.0f },
	{ 0.5f, 1.0f, 1.0f }, { 0.5f, 0.0f, -1.0f }, { 0.5f, -1.0f, -1.0f }, { 0.5f, 1.0f, -1.0f },
	{ 0.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, -1.0f, 1.0f },
	{ 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, -1.0f, -1.0f }, { 0.0f, 1.0f, -1.0f },
	{ -0.5f, 0.0f, 0.0f }, { -0.5f, -1.0f, 0.0f }, { -0.5f, 1.0f, 0.0f }, { -0.5f, 0.0f, 1.0f }, { -0.5f, -1.0f, 1.0f },
	{ -0.5f, 1.0f, 1.0f }, { -0.5f, 0.0f, -1.0f }, { -0.5f, -1.0f, -1.0f }, { -0.5f, 1.0f, -1.0f },
	{ -1.0f, 0.0f, 0.0f }, { -1.0f, -1.0f, 0.0f }, { -1.0f, 1.0f, 0.0f }, { -1.0f, 0.0f, 1.0f }, { -1.0f, -1.0f, 1.0f },
	{ -1.0f, 1.0f, 1.0f }, { -1.0f, 0.0f, -1.0f }, { -1.0f, -1.0f, -1.0f }, { -1.0f, 1.0f, -1.0f },
};

static struct shadowrun_unit_abilities shadowrun_units[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];

/* what each player owns, kept past its unit's death: both builds keep a
player's magic and tech in the player too (2004 player 0xDC and 0x124,
written by 0x9EC30 as its unit's 0x15CF70 gives one; 2005 0x134 and 0x17C,
0xAB4A0 from 0x16CD40), and their spawn gives them all to its new unit
again (2004 0x8C970, 2005 0x89850). Kept from the living unit each update,
given to the next unit it has (shadowrun_unit_abilities_get) */
static struct shadowrun_kept_items
{
	long player_index;
	long charges[NUMBER_OF_SHADOWRUN_ABILITIES];
	long tech[NUMBER_OF_SHADOWRUN_TECH];
} shadowrun_kept_items[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];

/* the actors that cast (the 2005 build's AI casts through its units' own
0x490 on, as players do; shadowrun_enemies.c asks for each cast): a slot
whose unit is gone is free again */
enum { MAXIMUM_SHADOWRUN_ACTOR_CASTERS = 32 };
static struct shadowrun_unit_abilities shadowrun_actor_casters[MAXIMUM_SHADOWRUN_ACTOR_CASTERS];

/* the bipeds' climbing (its biped's 0xADC, 0xAE4, 0xAE8 and 0xAEC, past
Halo's biped fields): a stun's ticks its climbing is off (0xAE8, a Gust's
or a jump's from a wall, counted down in its biped physics 0x152A70), the
ticks it stood on ground of no material (0xAE4), whether Gecko may climb
(0xAEC: on a steep or no ground last tick) and whether its last ground had
no material (0xADC, its physics' 0x90 byte; 1 for a new biped, 0x1545B9).
A slot whose biped is gone is free again */
enum { MAXIMUM_SHADOWRUN_CLIMBERS = 64 };
static struct shadowrun_climber
{
	long object_index;
	long stun_ticks;
	long standing_ticks;
	boolean may_climb;
	boolean no_material;
	boolean climbing;           /* (logged as it starts and stops) */
} shadowrun_climbers[MAXIMUM_SHADOWRUN_CLIMBERS];

/* (a cast made this unit's update: its effects played) */
static boolean shadowrun_cast_made;

/* the casters' creatures (its units' 0x5A5 summoned, 0x5A6 raised, the
caster's player at 0x5C8): their kills are their casters' magic kills
(its 0x98CC0). Filled by Summon Elemental and Resurrection's raised dead;
a slot whose unit is gone is free again */
enum { MAXIMUM_SHADOWRUN_CREATURES = 64 };
static struct
{
	long object_index;
	long caster_player_index;
	boolean raised;
	short name_index;           /* its unit's 0x5CC (NONE: none) */
} shadowrun_creatures[MAXIMUM_SHADOWRUN_CREATURES];

/* a creature's name (its unit's 0x5CC) */
static void shadowrun_creature_name(
	long object_index,
	short name_index)
{
	long creature;

	for (creature = 0; creature < MAXIMUM_SHADOWRUN_CREATURES; creature++)
	{
		if (shadowrun_creatures[creature].object_index == object_index)
			shadowrun_creatures[creature].name_index = name_index;
	}
}

/* ---------- private code */

static long shadowrun_tech_held(struct unit_datum *unit, struct shadowrun_unit_abilities *abilities);
static long shadowrun_tech_essence(struct unit_datum *unit, long tech);
static byte const *shadowrun_tech_tag(struct unit_datum *unit, long which);
static real shadowrun_glider_scale(struct unit_datum *unit);

/* the player's unit's abilities, started again for a new unit */
/* its races (the srud's 0x160 block, 0xA00 each, both builds: human,
troll, elf, dwarf, hologram; its executable's enum at 0x2AA308): each
player's pick (the 2005 build's player 0x214, its unit's 0x794; the 2004
build's unit 0x730, always 0 there), kept across its lives, forgotten
with a new map */
static long shadowrun_player_races[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
static char const *const shadowrun_race_names[] = { "human", "troll", "elf", "dwarf", "hologram" };

static long shadowrun_player_race(
	long player_index)
{
	long absolute_index = player_index == NONE ? NONE : DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

	return VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ? shadowrun_player_races[absolute_index] : 0;
}

static void shadowrun_race_apply(long unit_index);
long shadowrun_campaign_loadout(void);
boolean shadowrun_abilities_apply_loadout(long player_index, long loadout);
static void shadowrun_race_update(long unit_index, struct unit_datum *unit, struct shadowrun_unit_abilities *abilities);
static void shadowrun_race_head_update(long unit_index, struct unit_datum *unit, struct shadowrun_unit_abilities *abilities);
static void shadowrun_unit_abilities_clear(struct shadowrun_unit_abilities *abilities, long unit_index);

static struct shadowrun_unit_abilities *shadowrun_unit_abilities_get(
	long unit_index,
	long player_index)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct shadowrun_unit_abilities *abilities;

	if (!VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS))
		return NULL;
	abilities = &shadowrun_units[absolute_index];
	/* (a new unit starts from nothing, as its executable's object does,
	then has what its player kept: its spawn's 2004 0x8C970, 2005 0x89850) */
	if (abilities->unit_index != unit_index)
	{
		struct shadowrun_kept_items const *kept = &shadowrun_kept_items[absolute_index];

		shadowrun_unit_abilities_clear(abilities, unit_index);
		if (kept->player_index == player_index)
		{
			long index;
			long given = 0;

			for (index = 0; index < NUMBER_OF_SHADOWRUN_ABILITIES; index++)
			{
				abilities->charges[index] = kept->charges[index];
				given += kept->charges[index] > 0;
			}
			for (index = 0; index < NUMBER_OF_SHADOWRUN_TECH; index++)
			{
				abilities->tech[index] = kept->tech[index];
				given += kept->tech[index] > 0;
			}
			if (given)
			{
				shadowrun_mode_log("abilities: player %08lX's new unit %08lX has its %ld kept magic and tech again",
					(unsigned long)player_index, (unsigned long)unit_index, given);
			}
		}
		shadowrun_race_apply(unit_index);
	}
	return abilities;
}

/* a living player unit's magic and tech kept in its player
(shadowrun_kept_items) */
static void shadowrun_kept_items_update(
	long player_index,
	struct unit_datum const *unit,
	struct shadowrun_unit_abilities const *abilities)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct shadowrun_kept_items *kept;

	if (!VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		return;
	}
	kept = &shadowrun_kept_items[absolute_index];
	kept->player_index = player_index;
	csmemcpy(kept->charges, abilities->charges, sizeof(kept->charges));
	csmemcpy(kept->tech, abilities->tech, sizeof(kept->tech));
}

/* an actor's unit's abilities (an AI caster's), added when asked to,
else NULL when it has none */
static struct shadowrun_unit_abilities *shadowrun_actor_caster_get(
	long unit_index,
	boolean add)
{
	long caster;
	long free_caster = NONE;

	for (caster = 0; caster < MAXIMUM_SHADOWRUN_ACTOR_CASTERS; caster++)
	{
		struct shadowrun_unit_abilities *abilities = &shadowrun_actor_casters[caster];

		if (abilities->unit_index == unit_index && unit_index != NONE)
			return abilities;
		if (free_caster == NONE && (abilities->unit_index == NONE || abilities->unit_index == 0 ||
			!object_try_and_get(abilities->unit_index)))
		{
			free_caster = caster;
		}
	}
	if (!add || free_caster == NONE)
		return NULL;
	shadowrun_unit_abilities_clear(&shadowrun_actor_casters[free_caster], unit_index);
	return &shadowrun_actor_casters[free_caster];
}

/* a unit's abilities started again (nothing owned) */
static void shadowrun_unit_abilities_clear(
	struct shadowrun_unit_abilities *abilities,
	long unit_index)
{
	{
		long thorn;

		csmemset(abilities, 0, sizeof(*abilities));
		abilities->unit_index = unit_index;
		abilities->tree_index = NONE;
		abilities->laser_index = NONE;
		abilities->looping_effect_index = NONE;
		abilities->gravity_scale = 1.0f;
		abilities->glider_index = NONE;
		abilities->head_index = NONE;
		abilities->resurrection_ball_index = NONE;
		abilities->last_vitality = -1.0f;
		for (thorn = 0; thorn < MAXIMUM_SHADOWRUN_THORNS; thorn++)
			abilities->thorn_indices[thorn] = NONE;
		for (thorn = 0; thorn < MAXIMUM_SHADOWRUN_SUMMONS; thorn++)
			abilities->summon_actor_indices[thorn] = NONE;
		for (thorn = 0; thorn < MAXIMUM_SHADOWRUN_ZOMBIES; thorn++)
			abilities->zombie_actor_indices[thorn] = NONE;
	}
}

/* the player's unit's abilities, NULL without a unit */
static struct shadowrun_unit_abilities *shadowrun_player_abilities(
	long player_index)
{
	struct player_datum *player;

	if (!shadowrun_mode_active() || player_index == NONE)
		return NULL;
	player = player_try_and_get(player_index);
	if (!player || player->unit_index == NONE)
		return NULL;
	return shadowrun_unit_abilities_get(player->unit_index, player_index);
}

/* a biped's climbing (started as its 0x154540 starts a biped's), NULL
when every slot is taken */
static struct shadowrun_climber *shadowrun_climber_get(
	long biped_index)
{
	long climber;
	long free_climber = NONE;

	for (climber = 0; climber < MAXIMUM_SHADOWRUN_CLIMBERS; climber++)
	{
		if (shadowrun_climbers[climber].object_index == biped_index)
			return &shadowrun_climbers[climber];
		if (free_climber == NONE && (shadowrun_climbers[climber].object_index == NONE ||
			!object_try_and_get(shadowrun_climbers[climber].object_index)))
		{
			free_climber = climber;
		}
	}
	if (free_climber == NONE)
		return NULL;
	shadowrun_climbers[free_climber].object_index = biped_index;
	shadowrun_climbers[free_climber].stun_ticks = 0;
	shadowrun_climbers[free_climber].standing_ticks = 0;
	shadowrun_climbers[free_climber].may_climb = FALSE;
	shadowrun_climbers[free_climber].no_material = TRUE;
	shadowrun_climbers[free_climber].climbing = FALSE;
	return &shadowrun_climbers[free_climber];
}

/* a tag block's element, NULL past its count */
static byte const *shadowrun_block_element(
	struct tag_block const *block,
	long index,
	long size)
{
	if (!block || index < 0 || index >= block->count || !block->address)
		return NULL;
	return (byte const *)tag_block_get_element_with_size(block, index, size);
}

/* the unit's srud level (its 0x156F10: the level block's element at the
unit's level, 0x730, 0 here) */
static byte const *shadowrun_unit_level(
	struct unit_datum *unit)
{
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;

	if (unit->object.type != _object_type_biped)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	if (unit_data_index == NONE)
		return NULL;
	unit_data = (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index);
	if (!unit_data)
		return NULL;
	/* (its race's: the player's pick, else the first, human) */
	{
		struct tag_block const *races = (struct tag_block const *)(unit_data + SHADOWRUN_UNIT_DATA_LEVELS);
		byte const *race = shadowrun_block_element(races, shadowrun_player_race(unit->unit.player_index),
			SHADOWRUN_UNIT_DATA_LEVEL_SIZE);

		return race ? race : shadowrun_block_element(races, 0, SHADOWRUN_UNIT_DATA_LEVEL_SIZE);
	}
}

/* essence back (its 0x168B60): once the delay has passed since the last
spend, the level's rate a second, up to its most less what its elementals
and its tech hold (0xA7C, 0xA6C); the delay counted before that */
static void shadowrun_essence_update(
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	byte const *level = shadowrun_unit_level(unit);
	real maximum = level ? (real)*(long const *)(level + SHADOWRUN_LEVEL_ESSENCE_MAXIMUM) : 0.0f;
	real per_second = level ? *(real const *)(level + SHADOWRUN_LEVEL_ESSENCE_PER_SECOND) : 0.0f;
	real delay = level ? *(real const *)(level + SHADOWRUN_LEVEL_ESSENCE_DELAY) : 0.0f;

	maximum = MAX(maximum - (real)(abilities->essence_held + shadowrun_tech_held(unit, abilities)), 0.0f);
	if ((real)abilities->essence_ticks >= delay * (real)TICKS_PER_SECOND)
		abilities->essence = PIN(abilities->essence + per_second * (1.0f / (real)TICKS_PER_SECOND), 0.0f, maximum);
	else
		abilities->essence_ticks++;
}

/* essence spent (its 0x15CD00): FALSE, and nothing spent, without enough */
static boolean shadowrun_essence_spend(
	struct shadowrun_unit_abilities *abilities,
	real cost)
{
	if (cost == 0.0f)
		return TRUE;
	if (abilities->essence - cost < 0.0f)
		return FALSE;
	abilities->essence -= cost;
	abilities->essence_ticks = 0;
	return TRUE;
}

/* the unit's Teleport (its magic1 tag: its 0x157000), or NULL */
static struct shadowrun_teleport_definition const *shadowrun_teleport_definition(
	struct unit_datum *unit)
{
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;
	long magic_index;

	if (unit->object.type != _object_type_biped)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	if (unit_data_index == NONE)
		return NULL;
	unit_data = (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index);
	magic_index = unit_data ? *(long const *)(unit_data + SHADOWRUN_UNIT_DATA_MAGIC1_INDEX) : NONE;
	if (magic_index == NONE)
		return NULL;
	return (struct shadowrun_teleport_definition const *)tag_get(SHADOWRUN_MAGIC1_TAG, magic_index);
}

/* an effect on the unit, as its 0x79230 makes them */
static void shadowrun_unit_effect(
	long unit_index,
	struct tag_reference const *effect)
{
	if (effect->index != NONE)
		effect_new_from_object(effect->index, unit_index, unit_index, NONE, 0.0f, 0.0f, NULL, NULL);
}

/* a cast it could not pay for (its 0x156FA0 and 0x178720): its buy menu
tag's (the srud's 0x4F0) 0x6F0 sound, for a local player's unit */
static void shadowrun_cast_failed(
	struct unit_datum *unit)
{
	struct player_datum *player = unit->unit.player_index != NONE ? player_try_and_get(unit->unit.player_index) : NULL;
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index, menu_index;
	byte const *menu;

	if (!player || player->local_player_index == NONE || unit->object.type != _object_type_biped)
		return;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	unit_data = unit_data_index != NONE ? (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index) : NULL;
	menu_index = unit_data ? *(long const *)(unit_data + SHADOWRUN_UNIT_DATA_BUY_MENU_INDEX) : NONE;
	menu = menu_index != NONE ? (byte const *)tag_get(SHADOWRUN_BUY_MENU_TAG, menu_index) : NULL;
	if (menu && *(long const *)(menu + SHADOWRUN_BUY_MENU_CAST_FAILED_SOUND_INDEX) != NONE)
		unspatialized_impulse_sound_new(*(long const *)(menu + SHADOWRUN_BUY_MENU_CAST_FAILED_SOUND_INDEX), 1.0f);
}

/* the cast (its 0x15FB50): the direction now, the blink in the tag's ticks */
static void shadowrun_teleport_cast(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	struct shadowrun_teleport_definition const *teleport)
{
	real throttle_squared;

	byte const *level;
	real cost;

	if (abilities->cooldown >= 1)
		return;
	/* (its level's cost, none in a seat: an actor's unit pays too, its
	0x170900, from essence it gains as a player's does) */
	level = shadowrun_block_element(&teleport->levels, 0, SHADOWRUN_MAGIC_LEVEL_SIZE);
	cost = level && unit->object.parent_object_index == NONE ?
		(real)*(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0.0f;
	if (!shadowrun_essence_spend(abilities, cost))
	{
		shadowrun_mode_log("teleport: unit %08lX has %.2f essence, needs %.0f", (unsigned long)unit_index,
			abilities->essence, cost);
		shadowrun_cast_failed(unit);
		return;
	}
	abilities->distance = 0.0f;
	abilities->unseen_ticks = (long)floorf(teleport->unseen_seconds * (real)TICKS_PER_SECOND + 0.5f);
	abilities->direction = unit->object.translational_velocity;
	throttle_squared = magnitude_squared3d(&unit->unit.throttle);
	if (abilities->actor_aims)
	{
		/* (an actor's: toward the point it asked for, level; the 2005
		build's 0x170900 takes that point) */
		abilities->direction.i = abilities->actor_target.x - unit->object.bounding_sphere_center.x;
		abilities->direction.j = abilities->actor_target.y - unit->object.bounding_sphere_center.y;
		abilities->direction.k = 0.0f;
		if (normalize3d(&abilities->direction) == 0.0f)
			abilities->direction = unit->object.forward;
	}
	else if (magnitude_squared3d(&abilities->direction) >= 0.0003f)
	{
		normalize3d(&abilities->direction);
	}
	else if (throttle_squared <= 0.3f)
	{
		/* (standing still: straight up) */
		abilities->direction.i = 0.0f;
		abilities->direction.j = 0.0f;
		abilities->direction.k = 1.0f;
	}
	else
	{
		/* (along the throttle, level, turned as the unit faces) */
		real yaw = (real)atan2(unit->unit.throttle.j, unit->unit.throttle.i) +
			(real)atan2(unit->object.forward.j, unit->object.forward.i);

		abilities->direction.i = (real)cos(yaw);
		abilities->direction.j = (real)sin(yaw);
		abilities->direction.k = 0.0f;
	}
	abilities->cooldown = teleport->cooldown_ticks;
	abilities->teleporting = TRUE;
	shadowrun_cast_made = TRUE;
	shadowrun_unit_effect(unit_index, &teleport->windup_effect);
	shadowrun_mode_log("teleport: cast by unit %08lX, direction (%.2f %.2f %.2f)", (unsigned long)unit_index,
		abilities->direction.i, abilities->direction.j, abilities->direction.k);
}

/* the blink's end: the first of its points around the end with room, else
where it started */
static void shadowrun_teleport_arrive(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	struct shadowrun_teleport_definition const *teleport)
{
	real distance = abilities->distance == 0.0f ? teleport->distance : abilities->distance;
	real_point3d end;
	real_matrix4x3 frame;
	real_vector3d room;
	short point_index;

	end.x = abilities->start.x + distance * abilities->direction.i;
	end.y = abilities->start.y + distance * abilities->direction.j;
	end.z = abilities->start.z + distance * abilities->direction.k;
	matrix4x3_from_point_and_vectors(&frame, &end, &unit->object.forward, &unit->object.up);
	room.i = global_up3d->i * 0.35f;
	room.j = global_up3d->j * 0.35f;
	room.k = global_up3d->k * 0.35f;
	for (point_index = 0; point_index < NUMBER_OF_SHADOWRUN_TELEPORT_POINTS; point_index++)
	{
		real_point3d offset, candidate;
		struct collision_result collision;

		offset.x = shadowrun_teleport_points[point_index][0] * 0.6f;
		offset.y = shadowrun_teleport_points[point_index][1] * 0.6f;
		offset.z = shadowrun_teleport_points[point_index][2] * 0.6f;
		matrix4x3_transform_point(&frame, &offset, &candidate);
		if (collision_test_point(SHADOWRUN_TELEPORT_COLLISION_FLAGS, &candidate, NONE))
			continue;
		if (collision_test_pill(SHADOWRUN_TELEPORT_COLLISION_FLAGS, &candidate, &room, 0.1f, NONE, &collision))
			continue;
		object_set_position(unit_index, &candidate, &abilities->forward, NULL);
		shadowrun_mode_log("teleport: unit %08lX arrived at point %d (%.2f %.2f %.2f)", (unsigned long)unit_index,
			point_index, candidate.x, candidate.y, candidate.z);
		break;
	}
	if (point_index == NUMBER_OF_SHADOWRUN_TELEPORT_POINTS)
	{
		object_set_position(unit_index, &abilities->start, &abilities->forward, NULL);
		shadowrun_mode_log("teleport: unit %08lX found no room, stays", (unsigned long)unit_index);
	}
	shadowrun_unit_effect(unit_index, &teleport->after_effect);
}

/* the blink (its 0x1585C0), each tick of a cast */
static void shadowrun_teleport_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	struct shadowrun_teleport_definition const *teleport)
{
	if (abilities->cooldown == teleport->blink_tick + 1)
		shadowrun_unit_effect(unit_index, &teleport->before_effect);
	if (!abilities->teleporting)
		return;
	if (abilities->cooldown == teleport->blink_tick)
	{
		abilities->start = unit->object.bounding_sphere_center;
		abilities->forward = unit->object.forward;
		abilities->unseen = TRUE;
		/* (its own moves the unit out of the level while unseen; unseen
		for no time on its maps, so it is not moved here) */
		if (unit->object.parent_object_index != NONE)
			abilities->unseen_ticks = 0;
	}
	if (!abilities->unseen)
		return;
	if (abilities->unseen_ticks > 0)
	{
		abilities->unseen_ticks--;
		return;
	}
	abilities->unseen = FALSE;
	abilities->teleporting = FALSE;
	shadowrun_teleport_arrive(unit_index, unit, abilities, teleport);
}

/* ---------- the other magic (its cast table 0x16A340) */

/* a spell's data in the unit's magic tags: m1ed (srud 0x100) holds
Teleport (0x80), Gust (0x180) and Tree of Life (0x280); m2ed (0x110)
Resurrection (0x80), Strangle (0x180) and Summon Elemental (0x280); m3ed
(0x120) Spirit Animal (0x80) and Ghost (0x280). Each has its level block
(0x200 an element, by the unit's level 0x730: 0 here): 0x100 the cast's
cost, 0x104 a second's drain while it lasts, 0x108 the essence it holds */
enum
{
	/* Gust (its 0x165180) */
	GUST_CAST_DAMAGE = 0x180, GUST_CAST_EFFECT = 0x190, GUST_PROJECTILE = 0x1A0, GUST_COOLDOWN = 0x1C0,
	GUST_RANGE = 0x1C8, GUST_RADIUS = 0x1CC, GUST_FULL_RADIUS = 0x1D0, GUST_FORCE = 0x1D4, GUST_EDGE_FORCE = 0x1D8,
	GUST_VEHICLE_SCALE = 0x1DC, GUST_LEVELS = 0x1E0, GUST_DAMAGE = 0x1EC, GUST_STUN_TICKS = 0x204,
	/* Tree of Life (its 0x164660, growth 0x157DA0, heal 0x157CA0) */
	TREE_SCENERY = 0x280, TREE_COOLDOWN = 0x290, TREE_GROW_TICKS = 0x294, TREE_RANGE = 0x29C,
	TREE_SCALE_MINIMUM = 0x2A4, TREE_SCALE_MAXIMUM = 0x2A8, TREE_HEAL_RADIUS = 0x2B0, TREE_HEAL_RATE = 0x2B4,
	TREE_PROJECTILE = 0x2B8, TREE_HEAL_DAMAGE = 0x2C8, TREE_HEAL_EFFECT = 0x2D8, TREE_CAST_DAMAGE = 0x2E8,
	TREE_CAST_EFFECT = 0x2F8, TREE_LEVELS = 0x30C,
	/* Resurrection (its 0x1607F0) */
	RESURRECTION_CAST_DAMAGE = 0x80, RESURRECTION_CAST_EFFECT = 0x90, RESURRECTION_COOLDOWN = 0xA0,
	RESURRECTION_RADIUS = 0xA4, RESURRECTION_ZOMBIE_ENCOUNTER = 0xA8, RESURRECTION_ZOMBIE_MAXIMUM = 0xC8,
	RESURRECTION_ZOMBIE_EFFECT = 0xD0, RESURRECTION_ZOMBIE_DAMAGE = 0xE0, RESURRECTION_PROJECTILE = 0xF4,
	RESURRECTION_ZOMBIES = 0x104, RESURRECTION_LEVELS = 0x108,
	/* (the 2005 build's: its channel's ball, 0x118, and an AI's channel
	ticks, 0x148; 0xA0 is its channel's ticks there) */
	RESURRECTION_BALL = 0x118, RESURRECTION_AI_TICKS = 0x148,
	/* Strangle (its 0x164A30, growth 0x158210) */
	STRANGLE_SCENERY = 0x180, STRANGLE_COOLDOWN = 0x190, STRANGLE_GROW_TICKS = 0x194, STRANGLE_RANGE = 0x19C,
	STRANGLE_SPACING = 0x1A8, STRANGLE_JITTER = 0x1AC, STRANGLE_GROWN_SCALE = 0x1B8,
	STRANGLE_SCALE_MINIMUM = 0x1BC, STRANGLE_SCALE_MAXIMUM = 0x1C0, STRANGLE_DROP = 0x1C4, STRANGLE_COUNT = 0x1C8,
	STRANGLE_LIFETIME = 0x1CC, STRANGLE_DAMAGE = 0x1D8, STRANGLE_PROJECTILE = 0x1E8, STRANGLE_CAST_DAMAGE = 0x1F8,
	STRANGLE_CAST_EFFECT = 0x208, STRANGLE_LEVELS = 0x218,
	/* Summon Elemental (its 0x160150, its actors 0x160030) */
	SUMMON_COOLDOWN = 0x280, SUMMON_RANGE = 0x284, SUMMON_ENCOUNTER = 0x288, SUMMON_MAXIMUM = 0x2A8,
	SUMMON_BIRTH_EFFECT = 0x2B0, SUMMON_DAMAGE = 0x2C0, SUMMON_PROJECTILE = 0x2D4, SUMMON_CAST_DAMAGE = 0x2E4,
	SUMMON_CAST_EFFECT = 0x2F4, SUMMON_LEVELS = 0x308, SUMMON_NAMES = 0x314,
	/* the essence an elemental holds while it lives (its level element's
	0x108) */
	SHADOWRUN_MAGIC_LEVEL_HELD = 0x108,
	/* Spirit Animal (its 0x1656C0, drain and growth 0x165830, end 0x160E40) */
	SPIRIT_COOLDOWN = 0x80, SPIRIT_DAMAGE = 0x84, SPIRIT_EFFECT = 0x94, SPIRIT_CAST_DAMAGE = 0xA8,
	SPIRIT_CAST_EFFECT = 0xB8, SPIRIT_LEVELS = 0xCC,
	/* Ghost (its 0x15F8E0, drain 0x15F9C0, end 0x158300) */
	GHOST_COOLDOWN = 0x280, GHOST_CAST_DAMAGE = 0x298, GHOST_EFFECT = 0x2A8, GHOST_CAST_EFFECT = 0x2B8,
	GHOST_LEVELS = 0x2C8,

	SHADOWRUN_MAGIC_LEVEL_DRAIN = 0x104,         /* real, a second */
	/* the srud level's push a biped takes from Gust (0x160; 0x15C with its
	0xA80 bit, not kept here) */
	SHADOWRUN_LEVEL_GUST_RESISTANCE = 0x160,
};

/* the unit's magic tag (1 to 3), NULL without one */
static byte const *shadowrun_magic_tag(
	struct unit_datum *unit,
	long which)
{
	static unsigned long const groups[3] = { SHADOWRUN_MAGIC1_TAG, SHADOWRUN_MAGIC2_TAG, SHADOWRUN_MAGIC3_TAG };
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;
	long magic_index;

	if (unit->object.type != _object_type_biped || which < 1 || which > 3)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	if (unit_data_index == NONE)
		return NULL;
	unit_data = (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index);
	magic_index = unit_data ? *(long const *)(unit_data + SHADOWRUN_UNIT_DATA_MAGIC1_INDEX + (which - 1) * 0x10) : NONE;
	if (magic_index == NONE)
		return NULL;
	return (byte const *)tag_get(groups[which - 1], magic_index);
}

/* a field of a spell's level block's element (the unit's level, 0 here) */
static byte const *shadowrun_magic_level(
	byte const *magic,
	long levels_offset)
{
	return shadowrun_block_element((struct tag_block const *)(magic + levels_offset), 0, SHADOWRUN_MAGIC_LEVEL_SIZE);
}

static long shadowrun_magic_reference(
	byte const *magic,
	long offset)
{
	return ((struct tag_reference const *)(magic + offset))->index;
}

static long shadowrun_magic_long(byte const *magic, long offset) { return *(long const *)(magic + offset); }
static real shadowrun_magic_real(byte const *magic, long offset) { return *(real const *)(magic + offset); }

/* a damage effect on an object by the caster (its 0xFB7F0 and 0xFCBE0; a
kill it makes is the caster's own, not a magic kill) */
static void shadowrun_magic_damage(
	long caster_unit_index,
	long object_index,
	long damage_definition_index,
	real_vector3d const *direction)
{
	struct unit_datum *caster = unit_get(caster_unit_index);
	struct object_datum *object = object_try_and_get(object_index);
	struct damage_data damage;

	if (damage_definition_index == NONE || !object)
		return;
	damage_data_new(&damage, damage_definition_index);
	damage.owner_player_index = caster->unit.player_index;
	damage.owner_object_index = caster_unit_index;
	damage.owner_team_index = caster->object.owner_team_index;
	damage.location = object->object.location;
	damage.origin = caster->object.position;
	damage.epicenter = object->object.position;
	if (direction)
		damage.direction = *direction;
	damage.scale = 1.0f;
	object_cause_damage(&damage, object_index, NONE, NONE, NONE, NULL);
}

/* a cast's damage effect and effect on the caster (its 0x158DE0) */
static void shadowrun_magic_cast_effects(
	long unit_index,
	byte const *magic,
	long damage_offset,
	long effect_offset)
{
	shadowrun_cast_made = TRUE;
	if (damage_offset != NONE)
		shadowrun_magic_damage(unit_index, unit_index, shadowrun_magic_reference(magic, damage_offset), NULL);
	if (effect_offset != NONE)
		shadowrun_unit_effect(unit_index, (struct tag_reference const *)(magic + effect_offset));
}

/* the essence an elemental holds taken off its most (its 0x15CE50): FALSE,
and none taken, without room under its level's most for it with what is
held already, the elementals' and the tech's (0xA7C, 0xA6C) */
static boolean shadowrun_essence_hold(
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	long held)
{
	byte const *level = shadowrun_unit_level(unit);
	long maximum = level ? *(long const *)(level + SHADOWRUN_LEVEL_ESSENCE_MAXIMUM) : 0;

	if ((real)maximum - ((real)abilities->essence_held + (real)shadowrun_tech_held(unit, abilities) + (real)held) < 0.0f)
		return FALSE;
	abilities->essence_held += held;
	return TRUE;
}

/* a spell's projectile (its 0x15FEB0; Gust's, Tree of Life's, Strangle's
and Summon Elemental's: what is seen flying from the caster): at the
caster's "body" marker along its aim, its own speed from its tag, kept
inside the world from the caster's eye as a player's shots are */
static void shadowrun_magic_projectile(
	long unit_index,
	struct unit_datum *unit,
	byte const *magic,
	long projectile_offset)
{
	long definition_index = shadowrun_magic_reference(magic, projectile_offset);
	struct object_marker marker;
	struct object_placement_data data;
	boolean player = unit->unit.player_index != NONE;
	long projectile_index;

	if (definition_index == NONE)
		return;
	object_placement_data_new(&data, definition_index, unit_index);
	if (object_get_marker_by_name(unit_index, "body", &marker, 1) > 0)
		data.position = marker.matrix.position;
	else
		data.position = unit->object.bounding_sphere_center;
	data.forward = unit->unit.aiming_vector;
	data.up = *global_up3d;
	normalize3d(perpendicular3d(&data.forward, &data.up));
	data.translational_velocity = *global_zero_vector3d;
	if (player)
		SET_FLAG(data.flags, _new_object_never_automatically_delete_bit, TRUE);
	projectile_index = object_new(&data);
	if (projectile_index != NONE && player)
	{
		real_point3d camera_position;

		unit_get_camera_position(unit_index, &camera_position);
		object_force_inside_bsp_ignoring(projectile_index, &camera_position, NONE);
	}
}

/* whether Resurrection raises bodies as zombies (its tag's 0x104; off on
its maps; HALO_SHADOWRUN_TEST_ZOMBIES=1, logged, turns it on to test) */
static boolean shadowrun_resurrection_zombies(
	byte const *magic)
{
	static boolean logged = FALSE;
	char const *value = getenv("HALO_SHADOWRUN_TEST_ZOMBIES");

	if (value && atol(value) != 0)
	{
		if (!logged)
		{
			shadowrun_mode_log("test: Resurrection raises zombies (HALO_SHADOWRUN_TEST_ZOMBIES)");
			logged = TRUE;
		}
		return TRUE;
	}
	return (*(byte const *)(magic + 0x104)) != 0;
}

/* a cast's cost spent (none for an actor: its unit's 0x1B4), FALSE and
nothing spent without enough */
static boolean shadowrun_magic_pay(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic,
	long levels_offset,
	char const *name)
{
	byte const *level = shadowrun_magic_level(magic, levels_offset);
	real cost = level && unit->unit.actor_index == NONE ? (real)*(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0.0f;

	if (shadowrun_essence_spend(abilities, cost))
		return TRUE;
	shadowrun_mode_log("%s: unit %08lX has %.2f essence, needs %.0f", name, (unsigned long)unit_index, abilities->essence,
		cost);
	shadowrun_cast_failed(unit);
	return FALSE;
}

/* a while-it-lasts spell's drain this tick (Spirit Animal's and Ghost's:
the level's 0x104 a second), FALSE without enough */
static boolean shadowrun_magic_drain(
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic,
	long levels_offset)
{
	byte const *level = shadowrun_magic_level(magic, levels_offset);
	real drain = level && unit->unit.actor_index == NONE ? *(real const *)(level + SHADOWRUN_MAGIC_LEVEL_DRAIN) : 0.0f;

	return shadowrun_essence_spend(abilities, drain * (1.0f / (real)TICKS_PER_SECOND));
}

/* where the caster's aim meets something within the range, from its eye a
tenth along its aim (its 0x103DE0 and 0x112610) */
static boolean shadowrun_magic_aim(
	long unit_index,
	struct unit_datum *unit,
	real range,
	real_point3d *origin,
	struct collision_result *collision)
{
	real_vector3d vector;

	unit_get_camera_position(unit_index, origin);
	origin->x += unit->unit.aiming_vector.i * 0.1f;
	origin->y += unit->unit.aiming_vector.j * 0.1f;
	origin->z += unit->unit.aiming_vector.k * 0.1f;
	vector.i = unit->unit.aiming_vector.i * range;
	vector.j = unit->unit.aiming_vector.j * range;
	vector.k = unit->unit.aiming_vector.k * range;
	return collision_test_vector(SHADOWRUN_CAST_COLLISION_FLAGS, origin, &vector, unit_index, collision);
}

/* the spells' scenery the host made, by place (shadowrun_abilities.h),
and a network client's copies of the host's: the object, and the
definition it was made from */
static struct
{
	long object_index;
	long definition_index;
} shadowrun_spell_scenery[MAXIMUM_SHADOWRUN_SPELL_SCENERY];

/* (the host) a spell's scenery given a place, for its clients: a free
one, else the oldest's (its object stays; its clients' copy goes) */
static void shadowrun_spell_scenery_add(
	long object_index,
	long definition_index)
{
	static long next_index;
	long index, free_index = NONE;

	for (index = 0; index < MAXIMUM_SHADOWRUN_SPELL_SCENERY && free_index == NONE; index++)
	{
		long object = shadowrun_spell_scenery[index].object_index;

		if (object == NONE || object == 0 || !object_try_and_get(object) ||
			object_get(object)->definition_index != shadowrun_spell_scenery[index].definition_index)
		{
			free_index = index;
		}
	}
	if (free_index == NONE)
	{
		free_index = next_index;
		next_index = (next_index + 1) % MAXIMUM_SHADOWRUN_SPELL_SCENERY;
	}
	shadowrun_spell_scenery[free_index].object_index = object_index;
	shadowrun_spell_scenery[free_index].definition_index = definition_index;
}

/* a scenery object of the spell's at a point, standing up, facing along the
caster's aim, at a tenth of its scale to grow from (its 0x103BB0 and
0x105BF0; NONE if not made) */
static long shadowrun_magic_scenery_new(
	long unit_index,
	struct unit_datum *unit,
	long definition_index,
	real_point3d const *point,
	real scale)
{
	struct object_placement_data placement;
	long object_index;

	if (definition_index == NONE)
		return NONE;
	object_placement_data_new(&placement, definition_index, unit_index);
	placement.position = *point;
	placement.forward = unit->unit.aiming_vector;
	placement.forward.k = 0.0f;
	if (normalize3d(&placement.forward) == 0.0f)
		placement.forward = unit->object.forward;
	placement.up = *global_up3d;
	object_index = object_new(&placement);
	if (object_index != NONE)
	{
		object_get(object_index)->object.scale = MAX(scale * 0.1f, 0.1f);
		shadowrun_spell_scenery_add(object_index, definition_index);
	}
	return object_index;
}

/* Gust (its 0x165180): a blast along the aim; what is near its line is
pushed away from the caster and up, full within the inner radius, less to
the edge; bipeds by their level's resistance, with its damage effect;
vehicles less */
static void shadowrun_cast_gust(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	struct collision_result collision;
	struct object_iterator iterator;
	struct object_datum *object;
	real_point3d origin, end;
	real range = shadowrun_magic_real(magic, GUST_RANGE);
	real reach = range;
	real radius = shadowrun_magic_real(magic, GUST_RADIUS);
	real full_radius = shadowrun_magic_real(magic, GUST_FULL_RADIUS);
	long pushed = 0;

	if (!shadowrun_magic_pay(unit_index, unit, abilities, magic, GUST_LEVELS, "gust"))
		return;
	shadowrun_magic_projectile(unit_index, unit, magic, GUST_PROJECTILE);
	shadowrun_magic_cast_effects(unit_index, magic, GUST_CAST_DAMAGE, GUST_CAST_EFFECT);
	abilities->cooldown = shadowrun_magic_long(magic, GUST_COOLDOWN);
	if (shadowrun_magic_aim(unit_index, unit, range, &origin, &collision))
		reach = range * collision.t;
	end.x = origin.x + unit->unit.aiming_vector.i * reach;
	end.y = origin.y + unit->unit.aiming_vector.j * reach;
	end.z = origin.z + unit->unit.aiming_vector.k * reach;
	object_iterator_new(&iterator, FLAG(_object_type_biped) | FLAG(_object_type_vehicle), 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		real_vector3d line, away;
		real distance, force;

		/* (the caster too, when the blast hits within 2 of it) */
		if (iterator.index == unit_index && reach > 2.0f)
			continue;
		line.i = end.x - origin.x;
		line.j = end.y - origin.y;
		line.k = end.z - origin.z;
		distance = square_root(point_to_line_distance_squared3d(&object->object.position, &origin, &line));
		if (distance >= radius)
			continue;
		force = distance < full_radius ? shadowrun_magic_real(magic, GUST_FORCE) :
			shadowrun_magic_real(magic, GUST_FORCE) - (shadowrun_magic_real(magic, GUST_FORCE) -
				shadowrun_magic_real(magic, GUST_EDGE_FORCE)) * ((distance - full_radius) / (radius - full_radius));
		away.i = object->object.position.x - origin.x;
		away.j = object->object.position.y - origin.y;
		away.k = 0.0f;
		normalize3d(&away);
		away.k += 0.45f;
		normalize3d(&away);
		if (object->object.type == _object_type_biped)
		{
			byte const *level = shadowrun_unit_level((struct unit_datum *)object);
			real_vector3d back;

			force *= level ? *(real const *)(level + SHADOWRUN_LEVEL_GUST_RESISTANCE) : 1.0f;
			back.i = -unit->unit.aiming_vector.i;
			back.j = -unit->unit.aiming_vector.j;
			back.k = -unit->unit.aiming_vector.k;
			shadowrun_magic_damage(unit_index, iterator.index, shadowrun_magic_reference(magic, GUST_DAMAGE), &back);
			/* (its stun, 0x16565A: the tag's 0x204 when longer than
			what is left, and no climbing until it is on a wall again) */
			{
				struct shadowrun_climber *climber = shadowrun_climber_get(iterator.index);
				long ticks = shadowrun_magic_long(magic, GUST_STUN_TICKS);

				if (climber && ticks > climber->stun_ticks)
				{
					climber->stun_ticks = ticks;
					climber->may_climb = FALSE;
				}
			}
		}
		else
		{
			force *= shadowrun_magic_real(magic, GUST_VEHICLE_SCALE);
		}
		object->object.translational_velocity.i += away.i * force;
		object->object.translational_velocity.j += away.j * force;
		object->object.translational_velocity.k += away.k * force;
		pushed++;
	}
	shadowrun_mode_log("gust: cast by unit %08lX, %.1f along its aim, %ld pushed", (unsigned long)unit_index, reach,
		pushed);
}

/* the tree planted at a point, its cost spent (the cast's and the
thrown grenade's end) */
static boolean shadowrun_tree_plant(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic,
	real_point3d const *point,
	real cost)
{
	real scale = real_random_range(shadowrun_magic_real(magic, TREE_SCALE_MINIMUM),
		shadowrun_magic_real(magic, TREE_SCALE_MAXIMUM));
	long tree_index = shadowrun_magic_scenery_new(unit_index, unit, shadowrun_magic_reference(magic, TREE_SCENERY), point,
		scale);

	if (tree_index == NONE)
		return FALSE;
	abilities->grow_ticks = 0;
	abilities->tree_index = tree_index;
	abilities->tree_scale = scale;
	abilities->tree_grow_ticks = shadowrun_magic_long(magic, TREE_GROW_TICKS);
	abilities->tree_effect_ticks = 0;
	shadowrun_essence_spend(abilities, cost);
	shadowrun_mode_log("tree of life: unit %08lX planted a tree (%.2f) at (%.2f %.2f %.2f)", (unsigned long)unit_index,
		scale, point->x, point->y, point->z);
	return TRUE;
}

/* the 2005 build's Tree of Life is thrown (its dispatcher 0x17A9B0, case
2: the unit's 0x2E6 set to grenade 3, its globals' "tree of life grenade",
then its throw 0x1756F0); the tree stands where the grenade goes off. The
setting shadowrun.tree_of_life: 0 thrown where the globals have that
grenade (the default), 1 planted where the aim meets the ground (2004's) */
static short shadowrun_tree_grenade_type(
	void)
{
	long config_integer(char const *name);
	struct game_globals *globals = scenario_get_game_globals();
	struct game_globals_grenade *grenade;

	if (shadowrun_mode_option_integer("shadowrun.tree_of_life") == 1 || !globals)
		return NONE;
	if (mcc_grenades_type_count() < 4)
	{
		static boolean logged = FALSE;

		if (!logged)
			shadowrun_mode_log("tree of life: planted: the globals have %ld grenades, no fourth", (long)globals->grenades.count);
		logged = TRUE;
		return NONE;
	}
	grenade = TAG_BLOCK_GET_ELEMENT(&globals->grenades, 3, struct game_globals_grenade);
	return grenade->item.index != NONE && strstr(tag_get_name(grenade->item.index), "tree of life grenade") ? 3 : NONE;
}

/* its thrown grenade followed: found in the air, the tree where it went off
(a second without one found: given back) */
static void shadowrun_tree_grenade_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	struct object_datum *grenade;

	if (!abilities->tree_thrown)
		return;
	if (abilities->tree_grenade_index == NONE)
	{
		struct game_globals_grenade *definition =
			TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->grenades, 3, struct game_globals_grenade);
		struct object_iterator iterator;
		struct object_datum *object;

		object_iterator_new(&iterator, _object_mask_projectile, 0);
		while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
		{
			if (object->definition_index == definition->projectile.index && object->object.owner_object_index == unit_index)
			{
				abilities->tree_grenade_index = iterator.index;
				shadowrun_mode_log("tree of life: unit %08lX threw its tree", (unsigned long)unit_index);
				break;
			}
		}
		if (abilities->tree_grenade_index == NONE && game_time_get() - abilities->tree_thrown_time > 2 * TICKS_PER_SECOND)
		{
			abilities->tree_thrown = FALSE;
			mcc_grenades_set(unit_index, 3, 0);
			unit->unit.current_grenade_index = unit->unit.desired_grenade_index = abilities->tree_previous_grenade;
			shadowrun_mode_log("tree of life: unit %08lX threw nothing", (unsigned long)unit_index);
		}
		return;
	}
	grenade = object_try_and_get(abilities->tree_grenade_index);
	if (grenade)
	{
		abilities->tree_grenade_position = grenade->object.position;
		return;
	}
	abilities->tree_thrown = FALSE;
	abilities->tree_grenade_index = NONE;
	unit->unit.current_grenade_index = unit->unit.desired_grenade_index = abilities->tree_previous_grenade;
	shadowrun_tree_plant(unit_index, unit, abilities, magic, &abilities->tree_grenade_position, abilities->tree_cost);
}

/* Tree of Life (its 0x164660): a tree where the aim meets the ground near
by, of a random size it grows to; one at a time */
static void shadowrun_cast_tree_of_life(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	struct collision_result collision;
	real_point3d origin;

	if (abilities->tree_index != NONE && object_try_and_get(abilities->tree_index))
		return;
	abilities->tree_index = NONE;
	if (shadowrun_tree_grenade_type() == NONE &&
		!shadowrun_magic_aim(unit_index, unit, shadowrun_magic_real(magic, TREE_RANGE), &origin, &collision))
	{
		shadowrun_mode_log("tree of life: unit %08lX aims at nothing near", (unsigned long)unit_index);
		return;
	}
	/* (its cost is checked first, spent once the tree stands) */
	{
		byte const *level = shadowrun_magic_level(magic, TREE_LEVELS);
		real cost = level && unit->unit.actor_index == NONE ? (real)*(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0.0f;

		if (abilities->essence < cost)
		{
			shadowrun_mode_log("tree of life: unit %08lX has %.2f essence, needs %.0f", (unsigned long)unit_index,
				abilities->essence, cost);
			shadowrun_cast_failed(unit);
			return;
		}
		if (abilities->tree_thrown)
			return;
		if (shadowrun_tree_grenade_type() != NONE)
		{
			short previous = unit->unit.current_grenade_index;

			unit_add_grenade_type_to_inventory(unit_index, 3, 1);
			if (!unit_throw_grenade_begin(unit_index, NULL))
			{
				mcc_grenades_set(unit_index, 3, 0);
				unit->unit.current_grenade_index = unit->unit.desired_grenade_index = previous;
				shadowrun_mode_log("tree of life: unit %08lX can't throw now", (unsigned long)unit_index);
				return;
			}
			shadowrun_magic_cast_effects(unit_index, magic, TREE_CAST_DAMAGE, TREE_CAST_EFFECT);
			abilities->cooldown = shadowrun_magic_long(magic, TREE_COOLDOWN);
			abilities->tree_thrown = TRUE;
			abilities->tree_thrown_time = game_time_get();
			abilities->tree_grenade_index = NONE;
			abilities->tree_cost = cost;
			abilities->tree_previous_grenade = previous;
			return;
		}
		shadowrun_magic_projectile(unit_index, unit, magic, TREE_PROJECTILE);
		shadowrun_magic_cast_effects(unit_index, magic, TREE_CAST_DAMAGE, TREE_CAST_EFFECT);
		abilities->cooldown = shadowrun_magic_long(magic, TREE_COOLDOWN);
		shadowrun_tree_plant(unit_index, unit, abilities, magic, &collision.point, cost);
	}
}

/* the tree's growth (its 0x157DA0) and its heal (0x157CA0, 0x157A50): each
player's unit within its radius, hurt, is healed a little each tick, the
tree giving up as much of its own; its damage effect and effect on them
each second */
static void shadowrun_tree_update(
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	struct object_datum *tree = abilities->tree_index != NONE ? object_try_and_get(abilities->tree_index) : NULL;
	long grow = shadowrun_magic_long(magic, TREE_GROW_TICKS);
	real radius = shadowrun_magic_real(magic, TREE_HEAL_RADIUS);
	real rate = shadowrun_magic_real(magic, TREE_HEAL_RATE);
	boolean effects_now;
	struct data_iterator iterator;
	struct player_datum *player;

	if (!tree)
	{
		abilities->tree_index = NONE;
		return;
	}
	if (abilities->tree_grow_ticks > 0 && grow > 0)
	{
		abilities->tree_grow_ticks--;
		tree->object.scale = MAX((real)(grow - abilities->tree_grow_ticks) / (real)grow * abilities->tree_scale, 0.1f);
	}
	effects_now = abilities->tree_effect_ticks == 0;
	abilities->tree_effect_ticks = effects_now ? TICKS_PER_SECOND : abilities->tree_effect_ticks - 1;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit;
		real heal;

		if (player->unit_index == NONE)
			continue;
		unit = unit_get(player->unit_index);
		if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
			distance3d(&unit->object.position, &tree->object.position) >= radius || unit->object.body_vitality >= 1.0f)
		{
			continue;
		}
		heal = MIN(rate, 1.0f - unit->object.body_vitality);
		/* (its unit's 0x744 multiplies it: 1 here) */
		unit->object.body_vitality += heal;
		if (tree->object.maximum_body_vitality > 0.0f)
			tree->object.body_vitality -= heal * unit->object.maximum_body_vitality / tree->object.maximum_body_vitality;
		if (effects_now)
		{
			shadowrun_magic_damage(abilities->unit_index, player->unit_index,
				shadowrun_magic_reference(magic, TREE_HEAL_DAMAGE), NULL);
			shadowrun_unit_effect(player->unit_index, (struct tag_reference const *)(magic + TREE_HEAL_EFFECT));
		}
	}
}

/* Strangle (its 0x164A30): thorns rise around where the aim meets
something, each at a random size, grown over the tag's ticks; they stand
the tag's lifetime (its own lists them at 0x333DF0, cleared each round) */
static void shadowrun_cast_strangle(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	struct collision_result collision;
	real_point3d origin;
	real_vector3d side, ahead;
	long count = MIN(shadowrun_magic_long(magic, STRANGLE_COUNT), MAXIMUM_SHADOWRUN_THORNS);
	real spacing = shadowrun_magic_real(magic, STRANGLE_SPACING);
	real jitter = shadowrun_magic_real(magic, STRANGLE_JITTER);
	long thorn;

	if (!shadowrun_magic_pay(unit_index, unit, abilities, magic, STRANGLE_LEVELS, "strangle"))
		return;
	shadowrun_magic_projectile(unit_index, unit, magic, STRANGLE_PROJECTILE);
	shadowrun_magic_cast_effects(unit_index, magic, STRANGLE_CAST_DAMAGE, STRANGLE_CAST_EFFECT);
	/* (the 2005 build's, where the tag has its wall of fire: the Shaman's
	Firewall, shadowrun_enemies.c) */
	{
		long firewall_cooldown;

		if (shadowrun_firewall_cast(unit_index, magic, abilities->actor_aims ? &abilities->actor_target : NULL,
			&firewall_cooldown))
		{
			abilities->cooldown = firewall_cooldown;
			return;
		}
	}
	abilities->cooldown = shadowrun_magic_long(magic, STRANGLE_COOLDOWN);
	abilities->grow_ticks = 0;
	/* (the last cast's thorns go: its 0x157F50) */
	for (thorn = 0; thorn < abilities->thorn_count; thorn++)
	{
		if (abilities->thorn_indices[thorn] != NONE && object_try_and_get(abilities->thorn_indices[thorn]))
			object_delete(abilities->thorn_indices[thorn]);
		abilities->thorn_indices[thorn] = NONE;
	}
	abilities->thorn_count = 0;
	if (!shadowrun_magic_aim(unit_index, unit, shadowrun_magic_real(magic, STRANGLE_RANGE), &origin, &collision))
	{
		shadowrun_mode_log("strangle: unit %08lX aims at nothing in range", (unsigned long)unit_index);
		return;
	}
	ahead = unit->unit.aiming_vector;
	ahead.k = 0.0f;
	if (normalize3d(&ahead) == 0.0f)
		ahead = unit->object.forward;
	side.i = -ahead.j;
	side.j = ahead.i;
	side.k = 0.0f;
	/* (in a ring around the point, each dropped onto what is below) */
	for (thorn = 0; thorn < count; thorn++)
	{
		real angle = (real)thorn * (2.0f * 3.14159265f) / (real)count;
		real ring = 2.0f * spacing + real_random_range(-jitter, jitter);
		real_point3d start;
		real_vector3d drop;
		struct collision_result ground;
		long thorn_index;
		real scale;

		start.x = collision.point.x + (ahead.i * (real)cos(angle) + side.i * (real)sin(angle)) * ring;
		start.y = collision.point.y + (ahead.j * (real)cos(angle) + side.j * (real)sin(angle)) * ring;
		start.z = collision.point.z + 0.5f;
		drop.i = 0.0f;
		drop.j = 0.0f;
		drop.k = -(shadowrun_magic_real(magic, STRANGLE_DROP) + 0.5f);
		if (!collision_test_vector(SHADOWRUN_CAST_COLLISION_FLAGS, &start, &drop, unit_index, &ground))
			continue;
		scale = real_random_range(shadowrun_magic_real(magic, STRANGLE_SCALE_MINIMUM),
			shadowrun_magic_real(magic, STRANGLE_SCALE_MAXIMUM));
		thorn_index = shadowrun_magic_scenery_new(unit_index, unit, shadowrun_magic_reference(magic, STRANGLE_SCENERY),
			&ground.point, scale);
		if (thorn_index == NONE)
			continue;
		abilities->thorn_indices[abilities->thorn_count] = thorn_index;
		abilities->thorn_scales[abilities->thorn_count] = scale;
		abilities->thorn_count++;
	}
	abilities->thorn_ticks = shadowrun_magic_long(magic, STRANGLE_LIFETIME);
	shadowrun_mode_log("strangle: cast by unit %08lX, %ld thorns (%s) at (%.2f %.2f %.2f)", (unsigned long)unit_index,
		abilities->thorn_count, shadowrun_magic_reference(magic, STRANGLE_SCENERY) != NONE ?
		tag_get_name(shadowrun_magic_reference(magic, STRANGLE_SCENERY)) : "none",
		collision.point.x, collision.point.y, collision.point.z);
}

/* the thorns' growth while the cast's cooldown runs (its 0x158210: to the
tag's grown scale over its ticks), and their end */
static void shadowrun_strangle_update(
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	long grow = MAX(shadowrun_magic_long(magic, STRANGLE_GROW_TICKS), 1);
	long thorn;
	real fraction;

	if (abilities->thorn_count == 0)
		return;
	if (abilities->thorn_ticks > 0 && --abilities->thorn_ticks == 0)
	{
		for (thorn = 0; thorn < abilities->thorn_count; thorn++)
		{
			if (abilities->thorn_indices[thorn] != NONE && object_try_and_get(abilities->thorn_indices[thorn]))
				object_delete(abilities->thorn_indices[thorn]);
			abilities->thorn_indices[thorn] = NONE;
		}
		abilities->thorn_count = 0;
		return;
	}
	if (abilities->cooldown <= 0)
		return;
	abilities->grow_ticks = MIN(abilities->grow_ticks + 1, grow);
	fraction = (real)abilities->grow_ticks / (real)grow * shadowrun_magic_real(magic, STRANGLE_GROWN_SCALE);
	for (thorn = 0; thorn < abilities->thorn_count; thorn++)
	{
		struct object_datum *object = abilities->thorn_indices[thorn] != NONE ?
			object_try_and_get(abilities->thorn_indices[thorn]) : NULL;

		if (!object)
		{
			abilities->thorn_indices[thorn] = NONE;
			continue;
		}
		object->object.scale = MAX(fraction * abilities->thorn_scales[thorn], 0.1f);
	}
}

/* a creature of a caster's (its unit's 0x5A5 summoned or 0x5A6 raised,
its caster's player at 0x5C8), a free slot taken */
static void shadowrun_creature_add(
	long unit_index,
	long caster_player_index,
	boolean raised)
{
	long creature;
	long free_creature = NONE;

	for (creature = 0; creature < MAXIMUM_SHADOWRUN_CREATURES; creature++)
	{
		long object_index = shadowrun_creatures[creature].object_index;

		if (object_index == unit_index || object_index == NONE || !object_try_and_get(object_index))
		{
			free_creature = creature;
			if (object_index == unit_index)
				break;
		}
	}
	if (free_creature == NONE)
	{
		shadowrun_mode_log("creatures: no room for unit %08lX", (unsigned long)unit_index);
		return;
	}
	shadowrun_creatures[free_creature].object_index = unit_index;
	shadowrun_creatures[free_creature].caster_player_index = caster_player_index;
	shadowrun_creatures[free_creature].raised = raised;
	shadowrun_creatures[free_creature].name_index = NONE;
}

/* an actor's unit, NONE when the actor or its unit is gone or dead (its
0x160030's test) */
static long shadowrun_actor_living_unit(
	long actor_index)
{
	struct actor_datum *actor = actor_index != NONE ? actor_try_and_get(actor_index) : NULL;
	struct object_datum *object = actor && actor->meta.unit_index != NONE ? object_try_and_get(actor->meta.unit_index) : NULL;

	if (!object || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		return NONE;
	return actor->meta.unit_index;
}

/* an actor from a scenario encounter (or its squad or platoon) by name, as
its ai_place does (its 0x43030, then 0x4A210: Halo's encounter_create, there
handing back the actor it placed last); NONE when it has none or placed
none */
static long shadowrun_actor_place(
	char const *ai_name)
{
	long ai_reference = NONE;
	long encounter_index, squad_index, platoon_index;
	long before[64];
	long before_count = 0;
	struct data_iterator iterator;
	struct actor_datum *actor;
	long placed = NONE;

	if (!ai_name[0] || !ai_index_from_string(global_scenario_get(), ai_name, &ai_reference) || ai_reference == NONE)
		return NONE;
	encounter_index = ai_reference & UNSIGNED_SHORT_MAX;
	squad_index = ((unsigned long)ai_reference >> 30) == 2 ? (ai_reference >> 16) & UNSIGNED_CHAR_MAX : NONE;
	platoon_index = ((unsigned long)ai_reference >> 30) == 1 ? (ai_reference >> 16) & UNSIGNED_CHAR_MAX : NONE;
	/* (what the encounter had, to find the one it places) */
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) == encounter_index && before_count < NUMBEROF(before))
			before[before_count++] = iterator.datum_index;
	}
	encounter_create(encounter_index, (short)platoon_index, (short)squad_index);
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long index;

		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != encounter_index)
			continue;
		for (index = 0; index < before_count && before[index] != iterator.datum_index; index++)
			;
		if (index == before_count)
			placed = iterator.datum_index;
	}
	return placed;
}

/* the elemental the 2005 build has and never summons: its actor
"characters\elemental\elite commander\elite commander energy sword" sits in
missionlet's actor palette (the 6th) with no squad, its "elemental"
encounter never built, so its spell finds none (GOODIES 12). Ours places
the "spirit" encounter's squad with that palette's actor in place of its
bear, the encounter's places and team kept. The setting
shadowrun.summon_elemental: "elemental" (that actor where the map has it,
the default) or "spirit" (the bear, the map's own) */
static long shadowrun_summon_place(
	char const *name)
{
	long config_integer(char const *name);
	struct scenario *scenario = global_scenario_get();
	long reference = NONE;
	long palette_index;
	struct encounter_definition *encounter;
	struct squad_definition *squad;
	short saved;
	long actor_index;

	if (strcmp(name, "spirit") || shadowrun_mode_option_integer("shadowrun.summon_elemental") == 1 ||
		!ai_index_from_string(scenario, name, &reference) || reference == NONE)
	{
		return shadowrun_actor_place(name);
	}
	for (palette_index = 0; palette_index < scenario->ai_actor_palette.count; palette_index++)
	{
		struct tag_reference *entry = TAG_BLOCK_GET_ELEMENT(&scenario->ai_actor_palette, palette_index, struct tag_reference);

		if (entry->index != NONE && strstr(tag_get_name(entry->index), "characters\\elemental\\"))
			break;
	}
	encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, reference & UNSIGNED_SHORT_MAX, struct encounter_definition);
	if (palette_index >= scenario->ai_actor_palette.count || encounter->squads.count < 1)
		return shadowrun_actor_place(name);
	squad = TAG_BLOCK_GET_ELEMENT(&encounter->squads, 0, struct squad_definition);
	saved = squad->actor_palette_index;
	squad->actor_palette_index = (short)palette_index;
	actor_index = shadowrun_actor_place(name);
	squad->actor_palette_index = saved;
	shadowrun_mode_log("summon elemental: the elemental, %s, from \"%s\"", tag_get_name(TAG_BLOCK_GET_ELEMENT(&scenario->ai_actor_palette, palette_index, struct tag_reference)->index), name);
	return actor_index;
}

/* a caster's creature made the caster's: its actor and unit on the
caster's team, its colors the caster's (its 0x84770), counted as the
caster's for its kills */
static void shadowrun_creature_take(
	long actor_index,
	long caster_player_index,
	boolean raised)
{
	struct actor_datum *actor = actor_get(actor_index);
	long unit_index = actor->meta.unit_index;
	struct player_datum *caster = caster_player_index != NONE ? player_try_and_get(caster_player_index) : NULL;
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;

	if (!caster || !unit)
		return;
	actor->meta.team_index = (short)caster->team_index;
	unit->object.owner_team_index = (short)caster->team_index;
	shadowrun_creature_add(unit_index, caster_player_index, raised);
	{
		union real_rgb_color color;
		short index;

		game_engine_player_get_change_color(&color, caster_player_index);
		for (index = 0; index < NUMBER_OF_OBJECT_CHANGE_COLORS; index++)
			unit->object.base_change_colors[index] = color;
	}
}

/* a caster's creatures no more alive let go (its 0x160030 for the
elementals, giving back the essence each held; 0x1607F0's own loop for
the raised): how many are left */
static long shadowrun_summons_update(
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	byte const *level = shadowrun_magic_level(magic, SUMMON_LEVELS);
	long held = level && unit->unit.actor_index == NONE ? shadowrun_magic_long(level, SHADOWRUN_MAGIC_LEVEL_HELD) : 0;
	long living = 0;
	long index;

	for (index = 0; index < MAXIMUM_SHADOWRUN_SUMMONS; index++)
	{
		long actor_index = abilities->summon_actor_indices[index];

		if (actor_index == NONE)
			continue;
		if (shadowrun_actor_living_unit(actor_index) != NONE)
		{
			living++;
			continue;
		}
		/* (its HUD's marker for it cleared too, 0xC8FC0: not drawn here) */
		abilities->essence_held -= held;
		abilities->summon_actor_indices[index] = NONE;
		shadowrun_mode_log("summon elemental: actor %08lX gone, %ld essence back", (unsigned long)actor_index, held);
	}
	return living;
}

static long shadowrun_zombies_living(
	struct shadowrun_unit_abilities *abilities)
{
	long living = 0;
	long index;

	for (index = 0; index < MAXIMUM_SHADOWRUN_ZOMBIES; index++)
	{
		if (abilities->zombie_actor_indices[index] == NONE)
			continue;
		if (shadowrun_actor_living_unit(abilities->zombie_actor_indices[index]) != NONE)
			living++;
		else
			abilities->zombie_actor_indices[index] = NONE;
	}
	return living;
}

/* a body raised as the caster's zombie (its 0x158E70, Resurrection with
its tag's 0x104 on): an actor of the encounter its tag names (0xA8) where
the body lay, the caster's, with the tag's effect on it (0xD0) and its
damage effect (0xE0); FALSE when none was placed */
static boolean shadowrun_zombie_raise(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic,
	real_point3d const *position)
{
	char name[TAG_STRING_LENGTH + 1];
	long actor_index;
	long zombie_unit_index;
	long index;

	csstrncpy(name, (char const *)(magic + RESURRECTION_ZOMBIE_ENCOUNTER), sizeof(name) - 1);
	name[TAG_STRING_LENGTH] = 0;
	actor_index = shadowrun_actor_place(name);
	zombie_unit_index = actor_index != NONE ? actor_get(actor_index)->meta.unit_index : NONE;
	if (zombie_unit_index == NONE)
	{
		shadowrun_mode_log("resurrection: no zombie placed from \"%s\"", name);
		return FALSE;
	}
	for (index = 0; index < MAXIMUM_SHADOWRUN_ZOMBIES; index++)
	{
		if (abilities->zombie_actor_indices[index] == NONE)
		{
			abilities->zombie_actor_indices[index] = actor_index;
			break;
		}
	}
	if (unit->unit.player_index != NONE)
	{
		shadowrun_creature_take(actor_index, unit->unit.player_index, TRUE);
		/* (its unit's 0x1AC flag 8: raised; its name and HUD: not here) */
		object_set_position(zombie_unit_index, position, NULL, NULL);
		shadowrun_magic_damage(unit_index, unit_index, shadowrun_magic_reference(magic, RESURRECTION_ZOMBIE_DAMAGE), NULL);
		shadowrun_unit_effect(zombie_unit_index, (struct tag_reference const *)(magic + RESURRECTION_ZOMBIE_EFFECT));
	}
	shadowrun_mode_log("resurrection: zombie actor %08lX (unit %08lX) raised for player %08lX", (unsigned long)actor_index,
		(unsigned long)zombie_unit_index, (unsigned long)unit->unit.player_index);
	return TRUE;
}

/* the player a dead body was the unit of (its unit's 0x1DC): the player
whose dead unit it is, else the unit's own */
static long shadowrun_body_player(
	long body_index,
	struct unit_datum *body)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->dead_unit_index == body_index)
			return iterator.datum_index;
	}
	return body->unit.player_index;
}

static void shadowrun_resurrection_raise(long unit_index, struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities, byte const *magic, real size);

/* Resurrection (its 0x1607F0): the dead of the caster's team near it come
back where they lie, their players spawned there at once (its tag's 0x104
off: with it on, its own raises them as actors, not here), their bodies
gone */
static void shadowrun_cast_resurrection(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	byte const *level = shadowrun_magic_level(magic, RESURRECTION_LEVELS);
	real cost = level && unit->unit.actor_index == NONE ? (real)*(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0.0f;
	long zombies = shadowrun_zombies_living(abilities);

	/* (no more than its tag's raised dead alive, twenty at most: 0x1608A0) */
	if (zombies >= MAXIMUM_SHADOWRUN_ZOMBIES || zombies >= shadowrun_magic_long(magic, RESURRECTION_ZOMBIE_MAXIMUM))
		return;
	if (abilities->resurrecting)
		return;
	abilities->cooldown = shadowrun_magic_long(magic, RESURRECTION_COOLDOWN);
	if (abilities->essence < cost)
	{
		shadowrun_mode_log("resurrection: unit %08lX has %.2f essence, needs %.0f", (unsigned long)unit_index,
			abilities->essence, cost);
		shadowrun_cast_failed(unit);
		return;
	}
	/* (the 2005 build's, its 0x171D30: with its ball (0x118) the cast is
	channelled: the ball grows before the caster for 0xA0 ticks (an AI's
	0x148) and only then are the dead raised (0x17D950), within the
	radius times the ball's size; the caster's death ends it, nothing
	raised, nothing spent. Without (the 2004 build's maps) it is at once,
	its 0x1607F0) */
	if (shadowrun_magic_reference(magic, RESURRECTION_BALL) != NONE)
	{
		struct object_placement_data data;

		abilities->resurrecting = TRUE;
		abilities->resurrection_ticks = shadowrun_magic_long(magic,
			unit->unit.actor_index == NONE ? RESURRECTION_COOLDOWN : RESURRECTION_AI_TICKS);
		abilities->cooldown = abilities->resurrection_ticks;
		object_placement_data_new(&data, shadowrun_magic_reference(magic, RESURRECTION_BALL), unit_index);
		data.position = unit->object.position;
		abilities->resurrection_ball_index = object_new(&data);
		if (abilities->resurrection_ball_index != NONE)
			object_get(abilities->resurrection_ball_index)->object.scale = 0.0001f;
		shadowrun_mode_log("resurrection: unit %08lX channels for %ld ticks (ball %08lX)", (unsigned long)unit_index,
			abilities->resurrection_ticks, (unsigned long)abilities->resurrection_ball_index);
		return;
	}
	shadowrun_resurrection_raise(unit_index, unit, abilities, magic, 1.0f);
}

/* Resurrection's raise: the dead of the caster's team within its radius
(times the channel's ball's size) */
static void shadowrun_resurrection_raise(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic,
	real size)
{
	struct object_iterator iterator;
	struct object_datum *object;
	real radius = shadowrun_magic_real(magic, RESURRECTION_RADIUS) * size + unit->object.bounding_sphere_radius;
	byte const *level = shadowrun_magic_level(magic, RESURRECTION_LEVELS);
	real cost = level && unit->unit.actor_index == NONE ? (real)*(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0.0f;
	long raised = 0;
	long zombies = shadowrun_zombies_living(abilities);
	boolean campaign = !game_engine_running();

	shadowrun_magic_cast_effects(unit_index, magic, RESURRECTION_CAST_DAMAGE, RESURRECTION_CAST_EFFECT);
	object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *body = (struct unit_datum *)object;
		long body_index = iterator.index;
		long player_index;
		struct player_datum *player;

		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		{
			shadowrun_mode_log("resurrection: body %08lX team %d (caster's %d) %.2f away (within %.2f)",
				(unsigned long)iterator.index, (int)object->object.owner_team_index, (int)unit->object.owner_team_index,
				sqrtf(distance_squared3d(&object->object.bounding_sphere_center, &unit->object.bounding_sphere_center)), radius);
		}
		if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			(!campaign && object->object.owner_team_index != unit->object.owner_team_index) ||
			distance_squared3d(&object->object.bounding_sphere_center, &unit->object.bounding_sphere_center) >
				radius * radius)
		{
			continue;
		}
		/* (the 2005 build's campaign, its 0x17D950: any body in front of
		the caster, whatever its team) */
		if (campaign)
		{
			real_vector3d to_body;

			vector_from_points3d(&unit->object.bounding_sphere_center, &object->object.bounding_sphere_center, &to_body);
			if (to_body.i * unit->object.forward.i + to_body.j * unit->object.forward.j < 0.0f)
			{
				shadowrun_mode_log("resurrection: body %08lX behind the caster (forward %.2f %.2f, to it %.2f %.2f)",
					(unsigned long)body_index, unit->object.forward.i, unit->object.forward.j, to_body.i, to_body.j);
				continue;
			}
		}
		/* (its tag's 0x104 on: any body of the team rises as the caster's
		zombie, an actor, 0x158E70; off on its maps. The 2005 build's
		campaign, with no game type (0x17D950 to 0x17CD60): every body
		rises as one, from the encounter its tag names (0xA8, "zombie"),
		six at most (its unit's 0x664). missionlet's spawnfightback waits
		for one) */
		if (campaign || shadowrun_resurrection_zombies(magic))
		{
			if (zombies < (campaign ? 6 : MAXIMUM_SHADOWRUN_ZOMBIES) &&
				shadowrun_zombie_raise(unit_index, unit, abilities, magic, &object->object.bounding_sphere_center))
			{
				object_delete(body_index);
				raised++;
				zombies++;
			}
			continue;
		}
		/* (its body's player, 0x1DC: ours is the player whose dead unit it
		is) */
		player_index = shadowrun_body_player(body_index, body);
		player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		if (!player || player->unit_index != NONE)
		{
			shadowrun_mode_log("resurrection: body %08lX has no player waiting (%08lX)", (unsigned long)body_index,
				(unsigned long)player_index);
			continue;
		}
		if (!game_engine_shadowrun_resurrect(player_index, &object->object.bounding_sphere_center))
		{
			shadowrun_mode_log("resurrection: body %08lX: its player %08lX cannot spawn now", (unsigned long)body_index,
				(unsigned long)player_index);
			continue;
		}
		object_delete(body_index);
		raised++;
	}
	if (raised > 0)
		shadowrun_essence_spend(abilities, cost);
	shadowrun_mode_log("resurrection: cast by unit %08lX, %ld raised", (unsigned long)unit_index, raised);
}

/* Summon Elemental (its 0x160150): an actor from the map's encounter its
tag names (0x288, "elemental"), the caster's, standing where its aim meets
the world within the tag's range (0x284), up to the tag's most alive
(0x2A8, five at most: its unit's 0x5D0). It costs the level's essence and
holds more (0x108) off its most until it dies (0x160030 gives it back).
Aimed at one of the caster's own living elementals, the cast sends it away
instead */
static void shadowrun_cast_summon_elemental(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	byte const *level = shadowrun_magic_level(magic, SUMMON_LEVELS);
	boolean paying = level && unit->unit.actor_index == NONE;
	real cost = paying ? (real)shadowrun_magic_long(level, SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0.0f;
	long held = paying ? shadowrun_magic_long(level, SHADOWRUN_MAGIC_LEVEL_HELD) : 0;
	real range = shadowrun_magic_real(magic, SUMMON_RANGE);
	long living = shadowrun_summons_update(unit, abilities, magic);
	struct collision_result collision;
	real_point3d origin, point;
	char name[TAG_STRING_LENGTH + 1];
	long actor_index, summon_unit_index, index;

	if (living >= MAXIMUM_SHADOWRUN_SUMMONS)
		return;
	/* (aimed at its own: sent away, its essence back, 0x1603A4 on) */
	if (shadowrun_magic_aim(unit_index, unit, range, &origin, &collision) && collision.type == _collision_result_object &&
		collision.object_index != NONE)
	{
		for (index = 0; index < MAXIMUM_SHADOWRUN_SUMMONS; index++)
		{
			long actor = abilities->summon_actor_indices[index];

			if (actor != NONE && shadowrun_actor_living_unit(actor) == collision.object_index)
			{
				actor_kill(actor, TRUE, FALSE);
				abilities->essence_held -= held;
				abilities->summon_actor_indices[index] = NONE;
				abilities->cooldown = shadowrun_magic_long(magic, SUMMON_COOLDOWN);
				shadowrun_mode_log("summon elemental: unit %08lX sent its elemental (actor %08lX) away", (unsigned long)unit_index,
					(unsigned long)actor);
				return;
			}
		}
	}
	/* (where it stands: the world along the aim, else the range's end) */
	{
		real_vector3d vector;

		vector.i = unit->unit.aiming_vector.i * range;
		vector.j = unit->unit.aiming_vector.j * range;
		vector.k = unit->unit.aiming_vector.k * range;
		if (collision_test_vector(SHADOWRUN_SUMMON_PLACE_COLLISION_FLAGS, &origin, &vector, unit_index, &collision))
			point = collision.point;
		else
			point_from_line3d(&origin, &vector, 1.0f, &point);
	}
	if (living >= shadowrun_magic_long(magic, SUMMON_MAXIMUM))
		return;
	abilities->cooldown = shadowrun_magic_long(magic, SUMMON_COOLDOWN);
	/* (enough essence, and room under its most for what it holds: 0x15CE50) */
	if (abilities->essence - cost < 0.0f || !shadowrun_essence_hold(unit, abilities, held))
	{
		shadowrun_mode_log("summon elemental: unit %08lX has %.2f essence (%ld held), needs %.0f and %ld to hold",
			(unsigned long)unit_index, abilities->essence, abilities->essence_held, cost, held);
		shadowrun_cast_failed(unit);
		return;
	}
	shadowrun_magic_cast_effects(unit_index, magic, SUMMON_CAST_DAMAGE, SUMMON_CAST_EFFECT);
	csstrncpy(name, (char const *)(magic + SUMMON_ENCOUNTER), sizeof(name) - 1);
	name[TAG_STRING_LENGTH] = 0;
	/* port: the 2005 build's maps (missionlet, the R6 carousel) name the
	encounter "spirit" (their scenario's encounter 3), while its spell's
	tag (shadowrunstuff\magic2 0x288, as the 2004 build's) still says
	"elemental": its executable looks it up (0x46BF0 from 0x171A0C), finds
	none and summons nothing. Here the encounter it was renamed to, where
	the map has no "elemental" */
	{
		static boolean logged = FALSE;
		long reference = NONE;

		if (!strcmp(name, "elemental") &&
			(!ai_index_from_string(global_scenario_get(), name, &reference) || reference == NONE) &&
			ai_index_from_string(global_scenario_get(), "spirit", &reference) && reference != NONE)
		{
			if (!logged)
				shadowrun_mode_log("summon elemental: the map has no \"elemental\" encounter: its \"spirit\" (the 2005 build's name)");
			logged = TRUE;
			csstrncpy(name, "spirit", sizeof(name) - 1);
		}
	}
	actor_index = shadowrun_summon_place(name);
	/* (its spell's projectile from the caster, 0x15FEB0) */
	shadowrun_magic_projectile(unit_index, unit, magic, SUMMON_PROJECTILE);
	summon_unit_index = actor_index != NONE ? actor_get(actor_index)->meta.unit_index : NONE;
	if (summon_unit_index == NONE)
	{
		/* (its essence stays held: as its own, which gives it back only
		when an elemental it keeps dies) */
		shadowrun_mode_log("summon elemental: no actor placed from \"%s\"", name);
		return;
	}
	shadowrun_essence_spend(abilities, cost);
	/* (the 2005 build's guard_caster, its action 14 (0x161E0 on): an
	elemental not fighting goes back to its caster's side (its path to the
	caster's unit, 0x16370). Here Halo's following for the encounter: its
	follow target the caster, near; on both builds' maps) */
	{
		long reference = NONE;

		if (ai_index_from_string(global_scenario_get(), name, &reference) && reference != NONE)
		{
			ai_scripting_follow_target_unit(reference, unit_index);
			ai_scripting_follow_distance(reference, 2.0f);
		}
	}
	for (index = 0; index < MAXIMUM_SHADOWRUN_SUMMONS; index++)
	{
		if (abilities->summon_actor_indices[index] == NONE)
		{
			abilities->summon_actor_indices[index] = actor_index;
			break;
		}
	}
	if (unit->unit.player_index == NONE)
		return;
	shadowrun_creature_take(actor_index, unit->unit.player_index, FALSE);
	/* (its name: one of the tag's string list's (0x314, index at 0x320),
	at random (its 0xE0520/0xE06B0), kept at its unit's 0x5CC with 0x1AC
	flag 4; its HUD draws it at the summon's nav point (0xC99E0 on, the nav
	points 0x2C9F24, taken off as it dies: 0xC8EC0). Picked and logged here,
	not drawn yet) */
	{
		long names_index = shadowrun_magic_reference(magic, SUMMON_NAMES);
		struct tag_block const *names = names_index != NONE ?
			(struct tag_block const *)tag_get(0x75737472 /* 'ustr' */, names_index) : NULL;

		if (names && names->count > 0)
		{
			short name_index = (short)PIN((long)real_random_range(0.0f, (real)names->count), 0, names->count - 1);
			wchar_t const *name = unicode_string_list_get_string(names_index, name_index);
			char text[64];
			long length;

			for (length = 0; name && name[length] && length < (long)sizeof(text) - 1; length++)
				text[length] = name[length] < 0x80 ? (char)name[length] : '?';
			text[length] = 0;
			shadowrun_creature_name(summon_unit_index, name_index);
			shadowrun_mode_log("summon elemental: its name is \"%s\" (%d of %ld)", text, (int)name_index, names->count);
		}
	}
	object_set_position(summon_unit_index, &point, NULL, NULL);
	{
		real_vector3d away;

		away.i = -unit->unit.aiming_vector.i;
		away.j = -unit->unit.aiming_vector.j;
		away.k = -unit->unit.aiming_vector.k;
		shadowrun_magic_damage(unit_index, unit_index, shadowrun_magic_reference(magic, SUMMON_DAMAGE), &away);
	}
	shadowrun_unit_effect(summon_unit_index, (struct tag_reference const *)(magic + SUMMON_BIRTH_EFFECT));
	shadowrun_mode_log("summon elemental: unit %08lX summoned actor %08lX (unit %08lX) at (%.2f %.2f %.2f), %ld alive",
		(unsigned long)unit_index, (unsigned long)actor_index, (unsigned long)summon_unit_index, point.x, point.y, point.z,
		living + 1);
}

/* a lasting spell's looping effect on the caster (its 0x79160, kept at its
0x700), or none */
static void shadowrun_magic_looping_effect(
	long unit_index,
	struct shadowrun_unit_abilities *abilities,
	long definition_index)
{
	if (abilities->looping_effect_index != NONE)
		effect_stop(abilities->looping_effect_index, TRUE);
	abilities->looping_effect_index = NONE;
	if (definition_index != NONE)
		abilities->looping_effect_index = effect_new_looping(definition_index, unit_index, NONE, NONE, NONE);
}

/* Spirit Animal's end (its 0x160E40): its size back */
static void shadowrun_spirit_animal_end(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	unit->object.scale = 1.0f;
	abilities->spirit_animal = FALSE;
	shadowrun_magic_looping_effect(unit_index, abilities, NONE);
	shadowrun_mode_log("spirit animal: unit %08lX is itself again", (unsigned long)unit_index);
}

/* the 2005 build's Smartlink while on (its unit update 0x163ED0 calls
0x16F480 with the unit's 0x782 set): each tick its aim is followed 2000
along; a living unit of its own team there (not a vehicle) holds its
weapon's fire (0x783, read by the trigger 0xE1770); and its laser, the
t1ed's 0x29C projectile ("weapons\laser\laser"), made anew at its eye
along its aim, without speed (0x112720; FASA's hangs it from the weapon's
marker, here from below and right of the eye) */
static void shadowrun_smartlink_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	byte const *tech = shadowrun_tech_tag(unit, 1);
	long laser = tech && *(unsigned long const *)(tech + 0x29C) == 0x70726F6A /* 'proj' */ ?
		*(long const *)(tech + 0x29C + 0xC) : NONE;
	boolean on = unit->unit.player_index != NONE && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit) &&
		shadowrun_abilities_tech_on(unit->unit.player_index, SHADOWRUN_TECH_SMARTLINK);
	struct collision_result collision;
	real_point3d eye;
	real_vector3d reach;

	if (abilities->laser_index != NONE && object_try_and_get(abilities->laser_index))
		object_delete(abilities->laser_index);
	abilities->laser_index = NONE;
	abilities->smartlink_friend = FALSE;
	if (!on || laser == NONE)
		return;
	unit_get_camera_position(unit_index, &eye);
	scale_vector3d(&unit->unit.aiming_vector, 2000.0f, &reach);
	if (collision_test_vector(SHADOWRUN_CAST_COLLISION_FLAGS, &eye, &reach, unit_index, &collision) &&
		collision.type == _collision_result_object)
	{
		struct object_datum *hit = object_try_and_get(collision.object_index);

		if (hit && hit->object.type == _object_type_biped && !TEST_FLAG(hit->object.damage_flags, _object_dead_bit) &&
			hit->object.owner_team_index == unit->object.owner_team_index)
		{
			abilities->smartlink_friend = TRUE;
		}
	}
	{
		struct object_placement_data data;

		real_vector3d right;
		real_vector3d const up = { 0.0f, 0.0f, 1.0f };

		/* (from below and right of the eye, where a weapon's barrel is,
		so the beam is seen from the eye too) */
		cross_product3d(&unit->unit.aiming_vector, &up, &right);
		normalize3d(&right);
		object_placement_data_new(&data, laser, unit_index);
		data.position.x = eye.x + unit->unit.aiming_vector.i * 0.25f + right.i * 0.07f;
		data.position.y = eye.y + unit->unit.aiming_vector.j * 0.25f + right.j * 0.07f;
		data.position.z = eye.z + unit->unit.aiming_vector.k * 0.25f + right.k * 0.07f - 0.08f;
		data.forward = unit->unit.aiming_vector;
		perpendicular3d(&data.forward, &data.up);
		normalize3d(&data.up);
		data.translational_velocity.i = data.translational_velocity.j = data.translational_velocity.k = 0.0f;
		abilities->laser_index = object_new(&data);
	}
	{
		static boolean logged = FALSE;

		if (!logged)
			shadowrun_mode_log("smartlink: unit %08lX's laser (%s) %s", (unsigned long)unit_index, tag_get_name(laser),
				abilities->laser_index != NONE ? "made" : "not made");
		logged = TRUE;
	}
}

/* Spirit Animal (its 0x1656C0): cast again, it ends; else, paid, the
caster becomes its beast: a looping effect, and it grows */
static void shadowrun_cast_spirit_animal(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	abilities->cooldown = shadowrun_magic_long(magic, SPIRIT_COOLDOWN);
	if (abilities->spirit_animal)
	{
		shadowrun_spirit_animal_end(unit_index, unit, abilities);
		return;
	}
	if (!shadowrun_magic_pay(unit_index, unit, abilities, magic, SPIRIT_LEVELS, "spirit animal"))
		return;
	shadowrun_magic_cast_effects(unit_index, magic, SPIRIT_CAST_DAMAGE, SPIRIT_CAST_EFFECT);
	abilities->grow_ticks = 0;
	abilities->spirit_animal = TRUE;
	shadowrun_magic_looping_effect(unit_index, abilities, shadowrun_magic_reference(magic, SPIRIT_EFFECT));
	shadowrun_mode_log("spirit animal: unit %08lX takes its spirit's shape", (unsigned long)unit_index);
}

/* while a spirit animal (its 0x165830): the drain, its end without the
essence or with another slot taken; it grows to 1.7 over the cast's
first fifteen ticks */
static void shadowrun_spirit_animal_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	if (!abilities->spirit_animal)
		return;
	if (!shadowrun_magic_drain(unit, abilities, magic, SPIRIT_LEVELS) ||
		abilities->selected_slot != SHADOWRUN_MAGIC_SPIRIT_ANIMAL)
	{
		shadowrun_spirit_animal_end(unit_index, unit, abilities);
		return;
	}
	if (abilities->cooldown > 0)
	{
		abilities->grow_ticks = MIN(abilities->grow_ticks + 1, 15);
		unit->object.scale = 1.0f + (real)abilities->grow_ticks * 0.046666667f;
	}
}

/* Ghost's end (its 0x158300): seen again, its shields' most back from its
collision model, full if it has any */
static void shadowrun_ghost_end(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	struct object_definition const *definition = (struct object_definition const *)object_definition_get(unit->definition_index);
	long collision_index = definition->object.collision_model.index;
	byte const *collision_model = collision_index != NONE ? (byte const *)tag_get(0x636F6C6C /* 'coll' */, collision_index) : NULL;

	abilities->ghost = FALSE;
	SET_FLAG(unit->unit.flags, _unit_active_camouflaged_bit, FALSE);
	shadowrun_magic_looping_effect(unit_index, abilities, NONE);
	if (collision_model)
	{
		unit->object.maximum_shield_vitality = *(real const *)(collision_model + 0xCC);
		unit->object.shield_vitality = unit->object.maximum_shield_vitality > 0.0f ? 1.0f : 0.0f;
	}
	shadowrun_mode_log("ghost: unit %08lX is seen again", (unsigned long)unit_index);
}

/* Ghost (its 0x15F8E0): cast again, it ends; else the caster is
camouflaged (its unit's flag 4: Halo's active camouflage), with a looping
effect; nothing paid at the cast */
static void shadowrun_cast_ghost(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	abilities->cooldown = shadowrun_magic_long(magic, GHOST_COOLDOWN);
	if (abilities->ghost)
	{
		shadowrun_ghost_end(unit_index, unit, abilities);
		return;
	}
	abilities->ghost = TRUE;
	SET_FLAG(unit->unit.flags, _unit_active_camouflaged_bit, TRUE);
	shadowrun_magic_cast_effects(unit_index, magic, GHOST_CAST_DAMAGE, GHOST_CAST_EFFECT);
	shadowrun_magic_looping_effect(unit_index, abilities, shadowrun_magic_reference(magic, GHOST_EFFECT));
	shadowrun_mode_log("ghost: unit %08lX is unseen", (unsigned long)unit_index);
}

/* while a ghost (its 0x15F9C0): the drain; it ends without the essence,
when it melees or fires, or another slot is taken */
static void shadowrun_ghost_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	if (!abilities->ghost)
		return;
	if (!shadowrun_magic_drain(unit, abilities, magic, GHOST_LEVELS) ||
		TEST_FLAG(unit->unit.control_flags, _unit_control_use_equipment_bit) ||
		TEST_FLAG(unit->unit.control_flags, _unit_control_weapon_primary_trigger_bit) ||
		abilities->selected_slot != SHADOWRUN_MAGIC_GHOST)
	{
		shadowrun_ghost_end(unit_index, unit, abilities);
		return;
	}
	/* (kept on: Halo's camouflage would wear off) */
	SET_FLAG(unit->unit.flags, _unit_active_camouflaged_bit, TRUE);
}

/* the 2005 build's Resurrection channel each tick (its 0x17D950): the
ball grows from nothing to its full size over the channel, moving out to
one unit before the caster; at its end the ball goes, its effect (0x90)
plays and the dead within its radius are raised. Its caster's death ends
it */
static void shadowrun_resurrection_channel_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *magic)
{
	long total;
	real size;
	struct object_datum *ball;

	if (!abilities->resurrecting)
		return;
	ball = abilities->resurrection_ball_index != NONE ?
		(struct object_datum *)object_try_and_get(abilities->resurrection_ball_index) : NULL;
	if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		if (ball)
			object_delete(abilities->resurrection_ball_index);
		abilities->resurrection_ball_index = NONE;
		abilities->resurrecting = FALSE;
		abilities->resurrection_ticks = 0;
		shadowrun_mode_log("resurrection: unit %08lX died channelling", (unsigned long)unit_index);
		return;
	}
	total = MAX(shadowrun_magic_long(magic,
		unit->unit.actor_index == NONE ? RESURRECTION_COOLDOWN : RESURRECTION_AI_TICKS), 1);
	abilities->resurrection_ticks--;
	size = PIN((real)(total - abilities->resurrection_ticks) / (real)total, 0.0001f, 1.0f);
	if (ball)
	{
		real_vector3d forward = unit->object.forward;
		real_point3d position = unit->object.position;

		forward.k = 0.0f;
		if (normalize3d(&forward) == 0.0f)
			forward = unit->object.forward;
		position.x += forward.i * size;
		position.y += forward.j * size;
		position.z += 0.001f;
		ball->object.scale = size;
		object_set_position(abilities->resurrection_ball_index, &position, NULL, NULL);
	}
	if (abilities->resurrection_ticks >= 1)
		return;
	if (ball)
		object_delete(abilities->resurrection_ball_index);
	abilities->resurrection_ball_index = NONE;
	abilities->resurrecting = FALSE;
	shadowrun_resurrection_raise(unit_index, unit, abilities, magic, size);
}

/* a cast of the selected magic other than Teleport (its table at
0x16A340), and the lasting ones each tick (0x169B5E on) */
static void shadowrun_other_magic_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	boolean cast)
{
	byte const *magic1 = shadowrun_magic_tag(unit, 1);
	byte const *magic2 = shadowrun_magic_tag(unit, 2);
	byte const *magic3 = shadowrun_magic_tag(unit, 3);

	if (cast && abilities->cooldown < 1)
	{
		switch (abilities->selected_slot)
		{
		case SHADOWRUN_MAGIC_GUST: if (magic1) shadowrun_cast_gust(unit_index, unit, abilities, magic1); break;
		case SHADOWRUN_MAGIC_TREE_OF_LIFE: if (magic1) shadowrun_cast_tree_of_life(unit_index, unit, abilities, magic1); break;
		case SHADOWRUN_MAGIC_RESURRECTION: if (magic2) shadowrun_cast_resurrection(unit_index, unit, abilities, magic2); break;
		case SHADOWRUN_MAGIC_STRANGLE: if (magic2) shadowrun_cast_strangle(unit_index, unit, abilities, magic2); break;
		case SHADOWRUN_MAGIC_SUMMON_ELEMENTAL: if (magic2) shadowrun_cast_summon_elemental(unit_index, unit, abilities, magic2); break;
		case SHADOWRUN_MAGIC_SPIRIT_ANIMAL: if (magic3) shadowrun_cast_spirit_animal(unit_index, unit, abilities, magic3); break;
		case SHADOWRUN_MAGIC_GHOST: if (magic3) shadowrun_cast_ghost(unit_index, unit, abilities, magic3); break;
		}
	}
	if (magic1)
		shadowrun_tree_grenade_update(unit_index, unit, abilities, magic1);
	if (magic1)
		shadowrun_tree_update(abilities, magic1);
	if (magic2)
		shadowrun_resurrection_channel_update(unit_index, unit, abilities, magic2);
	if (magic2)
	{
		shadowrun_strangle_update(abilities, magic2);
		/* (its elementals let go as they die, their essence back: 0x160030) */
		shadowrun_summons_update(unit, abilities, magic2);
	}
	if (magic3)
	{
		shadowrun_ghost_update(unit_index, unit, abilities, magic3);
		shadowrun_spirit_animal_update(unit_index, unit, abilities, magic3);
	}
	shadowrun_smartlink_update(unit_index, unit, abilities);
}

/* a test's switch (HALO_SHADOWRUN_TEST_SPELL=<slot>, logged): the first
player's unit has that magic, selected, and casts it every three seconds
once its essence is full, aiming 45 degrees down */
static void shadowrun_test_spell(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	static boolean logged = FALSE;
	char const *value = getenv("HALO_SHADOWRUN_TEST_SPELL");
	long slot = value ? atol(value) : 0;
	real essence;
	long maximum;

	if (slot < 1 || slot > NUMBER_OF_SHADOWRUN_ABILITIES || DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) != 0)
		return;
	if (!logged)
	{
		shadowrun_mode_log("test: the first player casts %s (HALO_SHADOWRUN_TEST_SPELL)", shadowrun_abilities_slot_name(slot));
		logged = TRUE;
	}
	abilities->charges[slot - 1] = 1;
	abilities->selected_slot = slot;
	/* (full: its most less what its elementals hold) */
	if (!shadowrun_abilities_essence(unit->unit.player_index, &essence, &maximum) ||
		essence < (real)(maximum - abilities->essence_held - shadowrun_tech_held(unit, abilities)) ||
		game_time_get() % (3 * TICKS_PER_SECOND) != 0)
	{
		return;
	}
	unit->unit.aiming_vector.i = unit->object.forward.i * 0.7071f;
	unit->unit.aiming_vector.j = unit->object.forward.j * 0.7071f;
	unit->unit.aiming_vector.k = -0.7071f;
	abilities->cast_requested = TRUE;
}

/* a test's switch (HALO_SHADOWRUN_TEST_ANTIMAGIC=1, logged): the first
player's unit gets two anti-magic grenades, once, with them in hand */
static void shadowrun_test_antimagic(
	long unit_index,
	struct unit_datum *unit)
{
	static long given_unit_index = NONE;
	char const *value = getenv("HALO_SHADOWRUN_TEST_ANTIMAGIC");

	if (!value || atol(value) == 0 || DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index) != 0 ||
		given_unit_index == unit_index)
	{
		return;
	}
	given_unit_index = unit_index;
	shadowrun_abilities_add_antimagic_grenade(unit->unit.player_index);
	shadowrun_abilities_add_antimagic_grenade(unit->unit.player_index);
	unit->unit.current_grenade_index = SHADOWRUN_ANTIMAGIC_GRENADE_TYPE;
	unit->unit.desired_grenade_index = SHADOWRUN_ANTIMAGIC_GRENADE_TYPE;
	shadowrun_mode_log("test: the first player has %ld anti-magic grenades in hand (HALO_SHADOWRUN_TEST_ANTIMAGIC)",
		shadowrun_abilities_antimagic_grenades(unit->unit.player_index));
}

/* (a network client) a cast its host made, seen in its state: the cast's
effect on the caster, nothing else (what it did comes with the host's
objects) */
static void shadowrun_client_cast_effect(
	long unit_index,
	struct unit_datum *unit,
	long slot)
{
	struct shadowrun_teleport_definition const *teleport;
	byte const *magic;
	long effect_offset = NONE;

	switch (slot)
	{
	case SHADOWRUN_MAGIC_TELEPORT:
		teleport = shadowrun_teleport_definition(unit);
		if (teleport)
			shadowrun_unit_effect(unit_index, &teleport->windup_effect);
		return;
	case SHADOWRUN_MAGIC_GUST: magic = shadowrun_magic_tag(unit, 1); effect_offset = GUST_CAST_EFFECT; break;
	case SHADOWRUN_MAGIC_TREE_OF_LIFE: magic = shadowrun_magic_tag(unit, 1); effect_offset = TREE_CAST_EFFECT; break;
	case SHADOWRUN_MAGIC_RESURRECTION: magic = shadowrun_magic_tag(unit, 2); effect_offset = RESURRECTION_CAST_EFFECT; break;
	case SHADOWRUN_MAGIC_STRANGLE: magic = shadowrun_magic_tag(unit, 2); effect_offset = STRANGLE_CAST_EFFECT; break;
	case SHADOWRUN_MAGIC_SUMMON_ELEMENTAL: magic = shadowrun_magic_tag(unit, 2); effect_offset = SUMMON_CAST_EFFECT; break;
	case SHADOWRUN_MAGIC_SPIRIT_ANIMAL: magic = shadowrun_magic_tag(unit, 3); effect_offset = SPIRIT_CAST_EFFECT; break;
	case SHADOWRUN_MAGIC_GHOST: magic = shadowrun_magic_tag(unit, 3); effect_offset = GHOST_CAST_EFFECT; break;
	default: return;
	}
	if (magic)
		shadowrun_unit_effect(unit_index, (struct tag_reference const *)(magic + effect_offset));
}

/* (a network client) its host's casts, Ghost and Spirit Animal on its
copy: the cast effects, the looping effects, Ghost's camouflage and the
spirit's size; what the casts do comes with the host's objects */
static void shadowrun_client_unit_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	byte const *magic3 = shadowrun_magic_tag(unit, 3);
	boolean looks_changed = FALSE;

	if (abilities->casts_seen != abilities->casts)
	{
		abilities->casts_seen = abilities->casts;
		shadowrun_client_cast_effect(unit_index, unit, abilities->cast_slot);
		shadowrun_mode_log("network: unit %08lX cast %s (the host's)", (unsigned long)unit_index,
			shadowrun_abilities_slot_name(abilities->cast_slot));
	}
	if (abilities->client_ghost != abilities->ghost)
	{
		abilities->client_ghost = abilities->ghost;
		looks_changed = TRUE;
		if (!abilities->ghost)
			SET_FLAG(unit->unit.flags, _unit_active_camouflaged_bit, FALSE);
	}
	if (abilities->client_spirit_animal != abilities->spirit_animal)
	{
		abilities->client_spirit_animal = abilities->spirit_animal;
		abilities->grow_ticks = 0;
		looks_changed = TRUE;
		if (!abilities->spirit_animal)
			unit->object.scale = 1.0f;
	}
	if (looks_changed)
	{
		shadowrun_magic_looping_effect(unit_index, abilities, !magic3 ? NONE :
			abilities->ghost ? shadowrun_magic_reference(magic3, GHOST_EFFECT) :
			abilities->spirit_animal ? shadowrun_magic_reference(magic3, SPIRIT_EFFECT) : NONE);
	}
	if (abilities->ghost)
		SET_FLAG(unit->unit.flags, _unit_active_camouflaged_bit, TRUE);
	/* (its race's head, from the race in the host's state) */
	shadowrun_race_head_update(unit_index, unit, abilities);
	if (abilities->spirit_animal)
	{
		abilities->grow_ticks = MIN(abilities->grow_ticks + 1, 15);
		unit->object.scale = 1.0f + (real)abilities->grow_ticks * 0.046666667f;
	}
}

/* ---------- public code */

/* Glider's fall (its 0x155B28): the t2ed's 0x284 (0.2), or the srud
level's 0x150 when the unit has a srud level */
static real shadowrun_glider_scale(
	struct unit_datum *unit)
{
	byte const *tech2 = shadowrun_tech_tag(unit, 2);
	byte const *level = shadowrun_unit_level(unit);

	if (level)
		return *(real const *)(level + SHADOWRUN_LEVEL_GLIDER_SCALE);
	return tech2 ? *(real const *)(tech2 + SHADOWRUN_GLIDER_SCALE) : 1.0f;
}

/* its glider scenery off the unit (its 0x105200 / 0x15C820's delete) */
static void shadowrun_glider_remove(
	struct shadowrun_unit_abilities *abilities)
{
	if (abilities->glider_index != NONE && object_try_and_get(abilities->glider_index))
		object_delete(abilities->glider_index);
	abilities->glider_index = NONE;
}

/* Glider (its biped update 0x155ACD, 0x155993): on the ground it ends
(gravity back to 1, the glider scenery gone); in the air the jump button,
once its 30 ticks have passed, opens it (gravity to its scale, a glider
scenery on the unit: 0x15C820, the t2ed's 0x288; a rise stopped) or
closes it */
static void shadowrun_glider_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	if (TEST_FLAG(unit->object.flags, _object_on_ground_bit))
	{
		abilities->gravity_scale = 1.0f;
		shadowrun_glider_remove(abilities);
	}
	if (abilities->glider_cooldown > 0)
	{
		abilities->glider_cooldown--;
		return;
	}
	if (!TEST_FLAG(unit->unit.control_flags, _unit_control_jump_bit) ||
		abilities->tech[SHADOWRUN_TECH_GLIDER] <= 0 || TEST_FLAG(abilities->tech_off, SHADOWRUN_TECH_GLIDER) ||
		TEST_FLAG(unit->object.flags, _object_on_ground_bit))
	{
		return;
	}
	if (abilities->gravity_scale == 1.0f)
	{
		byte const *tech2 = shadowrun_tech_tag(unit, 2);
		long scenery = tech2 ? shadowrun_magic_reference(tech2, SHADOWRUN_GLIDER_SCENERY) : NONE;

		if (abilities->glider_index == NONE && scenery != NONE)
		{
			struct object_placement_data placement;

			object_placement_data_new(&placement, scenery, unit_index);
			placement.position = unit->object.position;
			abilities->glider_index = object_new(&placement);
			if (abilities->glider_index != NONE)
				object_attach_to_marker(unit_index, "", abilities->glider_index, "");
		}
		abilities->gravity_scale = shadowrun_glider_scale(unit);
		shadowrun_mode_log("player %08lX activated glider", (unsigned long)unit->unit.player_index);
		if (unit->object.translational_velocity.k > 0.0f)
			unit->object.translational_velocity.k = 0.0f;
	}
	else
	{
		shadowrun_glider_remove(abilities);
		shadowrun_mode_log("player %08lX deactivated glider", (unsigned long)unit->unit.player_index);
		abilities->gravity_scale = 1.0f;
	}
	abilities->glider_cooldown = 30;
}

real shadowrun_abilities_gravity_scale(
	long biped_index)
{
	struct unit_datum *unit;
	struct shadowrun_unit_abilities *abilities;

	if (!shadowrun_mode_active())
		return 1.0f;
	unit = unit_get(biped_index);
	if (unit->unit.player_index == NONE)
		return 1.0f;
	abilities = shadowrun_unit_abilities_get(biped_index, unit->unit.player_index);
	return abilities ? abilities->gravity_scale : 1.0f;
}

real shadowrun_abilities_camera_height_scale(
	long biped_index)
{
	real scale;

	if (!shadowrun_mode_active())
		return 1.0f;
	/* (its scale over 0: that times 0.8; else 1) */
	scale = object_get(biped_index)->object.scale;
	return scale > 0.0f ? scale * 0.8f : 1.0f;
}

void hud_activate_nav_point_with_object(short nav_index, long player_index, long object_index, float vertical_offset);
void hud_deactivate_nav_point_with_object(long player_index, long object_index);

/* Enhanced Vision (its 0x151850 at the purchase, 0x9F530 at a spawn,
0x1683BB at a death; its nav point type 3, a player, 0xC8AB0): a local
player with it has a nav point 0.4 over every other living player's unit,
its kind by whether they are on its team (its 0x1518A8: 0 the same, 1 not);
gone when either dies or the tech goes. Kept by the units' indexes, made
again as they change (our nav points name objects) */
enum { MAXIMUM_SHADOWRUN_VISION_TARGETS = 16 };
static struct
{
	long viewer_player_index;
	long target_units[MAXIMUM_SHADOWRUN_VISION_TARGETS];
	/* Summon Elemental's (its unit_update 0x169A14: nav point type 5, nav
	index 6, 0.4 over each of the caster's five while Summon is its
	selected slot; their names drawn by 0xC99E7) */
	long summon_units[MAXIMUM_SHADOWRUN_SUMMONS];
} shadowrun_vision[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

static void shadowrun_vision_update(
	void)
{
	short local_player_index;

	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		long viewer_index = local_player_get_player_index(local_player_index);
		struct player_datum *viewer = viewer_index != NONE ? player_try_and_get(viewer_index) : NULL;
		boolean sees = viewer && viewer->unit_index != NONE &&
			!TEST_FLAG(object_get(viewer->unit_index)->object.damage_flags, _object_dead_bit) &&
			shadowrun_abilities_tech_on(viewer_index, SHADOWRUN_TECH_ENHANCED_VISION);
		long wanted[MAXIMUM_SHADOWRUN_VISION_TARGETS];
		long target;

		for (target = 0; target < MAXIMUM_SHADOWRUN_VISION_TARGETS; target++)
			wanted[target] = NONE;
		if (sees)
		{
			struct data_iterator iterator;
			struct player_datum *other;

			data_iterator_new(&iterator, player_data);
			while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

				if (iterator.datum_index == viewer_index || other->unit_index == NONE ||
					!VALID_INDEX(slot, MAXIMUM_SHADOWRUN_VISION_TARGETS) ||
					TEST_FLAG(object_get(other->unit_index)->object.damage_flags, _object_dead_bit))
				{
					continue;
				}
				/* (drawn only within the t1ed's 0x180, 14.82 on its maps:
				its custom_render_nav_point 0xC9253, from the viewer's eye) */
				{
					byte const *tech1 = shadowrun_tech_tag(unit_get(viewer->unit_index), 1);
					real range = tech1 ? *(real const *)(tech1 + SHADOWRUN_VISION_RANGE) : 0.0f;
					real_point3d eye;
					real_point3d const *at = &object_get(other->unit_index)->object.position;

					unit_get_camera_position(viewer->unit_index, &eye);
					if (distance_squared3d(&eye, at) > range * range)
						continue;
				}
				wanted[slot] = other->unit_index;
				hud_activate_nav_point_with_object(other->team_index != viewer->team_index ? 1 : 0, viewer_index,
					other->unit_index, 0.4f);
			}
		}
		for (target = 0; target < MAXIMUM_SHADOWRUN_VISION_TARGETS; target++)
		{
			long old = shadowrun_vision[local_player_index].target_units[target];

			if (old != NONE && old != wanted[target] && shadowrun_vision[local_player_index].viewer_player_index != NONE &&
				player_try_and_get(shadowrun_vision[local_player_index].viewer_player_index))
			{
				hud_deactivate_nav_point_with_object(shadowrun_vision[local_player_index].viewer_player_index, old);
			}
			shadowrun_vision[local_player_index].target_units[target] = wanted[target];
		}
		/* the caster's elementals while Summon Elemental is selected */
		{
			struct shadowrun_unit_abilities *abilities = sees || (viewer && viewer->unit_index != NONE) ?
				shadowrun_player_abilities(viewer_index) : NULL;
			boolean summoning = abilities && abilities->selected_slot == SHADOWRUN_MAGIC_SUMMON_ELEMENTAL &&
				!TEST_FLAG(object_get(viewer->unit_index)->object.damage_flags, _object_dead_bit);
			long summon;

			for (summon = 0; summon < MAXIMUM_SHADOWRUN_SUMMONS; summon++)
			{
				long old = shadowrun_vision[local_player_index].summon_units[summon];
				long actor_index = summoning ? abilities->summon_actor_indices[summon] : NONE;
				long now = actor_index != NONE && actor_try_and_get(actor_index) ?
					actor_get(actor_index)->meta.unit_index : NONE;

				if (now != NONE && (!object_try_and_get(now) ||
					TEST_FLAG(object_get(now)->object.damage_flags, _object_dead_bit)))
				{
					now = NONE;
				}
				if (old != NONE && old != now && shadowrun_vision[local_player_index].viewer_player_index != NONE &&
					player_try_and_get(shadowrun_vision[local_player_index].viewer_player_index))
				{
					hud_deactivate_nav_point_with_object(shadowrun_vision[local_player_index].viewer_player_index, old);
				}
				if (now != NONE)
					hud_activate_nav_point_with_object(6, viewer_index, now, 0.4f);
				shadowrun_vision[local_player_index].summon_units[summon] = now;
			}
		}
		shadowrun_vision[local_player_index].viewer_player_index = viewer_index;
	}
}

boolean shadowrun_abilities_summon_label(
	short local_player_index,
	long summon,
	real_point3d *position,
	wchar_t *name,
	long name_size)
{
	long unit_index;
	long creature;

	if (!shadowrun_mode_active() || local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ||
		summon < 0 || summon >= MAXIMUM_SHADOWRUN_SUMMONS)
	{
		return FALSE;
	}
	unit_index = shadowrun_vision[local_player_index].summon_units[summon];
	if (unit_index == NONE || !object_try_and_get(unit_index))
		return FALSE;
	for (creature = 0; creature < MAXIMUM_SHADOWRUN_CREATURES; creature++)
	{
		struct unit_datum *caster_unit;
		struct player_datum *caster;
		byte const *magic;
		long names_index;
		wchar_t const *text;

		if (shadowrun_creatures[creature].object_index != unit_index || shadowrun_creatures[creature].name_index == NONE)
			continue;
		caster = player_try_and_get(shadowrun_creatures[creature].caster_player_index);
		caster_unit = caster && caster->unit_index != NONE ? unit_get(caster->unit_index) : NULL;
		magic = caster_unit ? shadowrun_magic_tag(caster_unit, 2) : NULL;
		names_index = magic ? shadowrun_magic_reference(magic, SUMMON_NAMES) : NONE;
		text = names_index != NONE ?
			unicode_string_list_get_string(names_index, shadowrun_creatures[creature].name_index) : NULL;
		if (!text)
			return FALSE;
		ustrncpy(name, text, name_size - 1);
		name[name_size - 1] = 0;
		/* (where its nav point's arrow is: the bounding sphere's center,
		0.4 up, as hud_nav_points.c places an object's) */
		*position = object_get(unit_index)->object.bounding_sphere_center;
		position->z += 0.4f;
		return TRUE;
	}
	return FALSE;
}

/* ---------- the 2005 campaign's dynamic difficulty (FASA's: its
dynamic_difficulty_enabled 0x297FF8, on; its ratio 0x297FF4, its encounter
level 0x297108; its counts 0x2B8440 encounters, 0x2B8444 deaths, 0x2B8448
the adjustment). An enemy encounter's first loss is a partial success
(0x85910: encounters up, deaths none), its last a pass (0x858C0: deaths and
the adjustment none); a player's death (0x859F0 from 0xAA330: deaths up,
encounters none); after each, its update (0x85A30) moves the ratio and the
level. The ratio scales the globals' difficulty values (0xA4870:
shadowrun_abilities_difficulty_scale). Not here: its squads grown or cut to
the level (0x4D0D0, encounter_adjust_difficulty_levels) and a per-value
mask it reads at its globals' 0x930 (values kept from going over theirs) */
enum { MAXIMUM_SHADOWRUN_DIFFICULTY_ENCOUNTERS = 256 };
static struct
{
	boolean started;
	real ratio;
	short level;
	long deaths;
	long encounters;
	long adjustment;
	byte encounter_state[MAXIMUM_SHADOWRUN_DIFFICULTY_ENCOUNTERS]; /* (1 partial, 2 passed) */
	/* (each encounter's level, its datum's 0x70: one more, 0 not yet seen) */
	byte encounter_level[MAXIMUM_SHADOWRUN_DIFFICULTY_ENCOUNTERS];
	boolean player_dead[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
} shadowrun_difficulty;

static boolean shadowrun_difficulty_enabled(
	void)
{
	boolean config_boolean(char const *name);

	return shadowrun_mode_active() && !game_engine_running() && shadowrun_mode_option_boolean("shadowrun.dynamic_difficulty");
}

/* its encounter_adjust_difficulty_levels (0x4D0D0), as the level rises:
each encounter not at the level and not passed, but its "zombie", "spirit",
"elemental" and "hologram", has each squad's living members brought to the
level's count (0 the squad's normal count, 3 its insane count, 1 and 2 a
third and two thirds between): extras deleted; or, the squad placed and
none of it lost or fighting yet, more placed */
static void shadowrun_difficulty_adjust_encounters(
	void)
{
	static char const *const kept[] = { "zombie", "spirit", "elemental", "hologram" };
	short target_level = shadowrun_difficulty.level;
	struct data_iterator iterator;
	struct encounter_datum *encounter;

	shadowrun_mode_log("dynamic difficulty: encounters to level %d", (int)target_level);
	data_iterator_new(&iterator, encounter_data);
	while ((encounter = (struct encounter_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long encounter_index = iterator.datum_index;
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(encounter_index);
		struct encounter_definition *definition;
		short squad_index;
		long name;

		if (absolute >= MAXIMUM_SHADOWRUN_DIFFICULTY_ENCOUNTERS || shadowrun_difficulty.encounter_state[absolute] == 2)
			continue;
		if (!shadowrun_difficulty.encounter_level[absolute])
			shadowrun_difficulty.encounter_level[absolute] = (byte)(game_difficulty_level_get() + 1);
		if (shadowrun_difficulty.encounter_level[absolute] == target_level + 1)
			continue;
		definition = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->ai_encounters, absolute, struct encounter_definition);
		for (name = 0; name < (long)NUMBEROF(kept) && strcmp(definition->name, kept[name]); name++)
			;
		if (name < (long)NUMBEROF(kept))
			continue;
		shadowrun_mode_log("dynamic difficulty: + adjusting encounter '%s' (%d squads) from level %d to level %d",
			definition->name, (int)encounter->squad_count, (int)shadowrun_difficulty.encounter_level[absolute] - 1,
			(int)target_level);
		for (squad_index = 0; squad_index < encounter->squad_count && squad_index < definition->squads.count; squad_index++)
		{
			struct squad_definition *squad_definition =
				TAG_BLOCK_GET_ELEMENT(&definition->squads, squad_index, struct squad_definition);
			struct squad_datum *squad = encounter_get_squad(encounter, squad_index);
			short low = squad_definition->min_count, high = squad_definition->max_count;
			short target = target_level <= 0 ? low : target_level >= 3 ? high : (short)(low + (high - low) * target_level / 3);
			struct data_iterator actors;
			struct actor_datum *actor;
			short members = 0;

			data_iterator_new(&actors, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&actors)) != NULL)
			{
				if (actor->meta.encounter_index == encounter_index && actor->meta.squad_index == squad_index)
					members++;
			}
			if (members > target)
			{
				short extra = members - target;

				data_iterator_new(&actors, actor_data);
				while (extra > 0 && (actor = (struct actor_datum *)data_iterator_next(&actors)) != NULL)
				{
					long unit_index = actor->meta.unit_index;

					if (actor->meta.encounter_index != encounter_index || actor->meta.squad_index != squad_index)
						continue;
					actor_delete(actors.datum_index, FALSE);
					if (unit_index != NONE && object_try_and_get(unit_index))
						object_delete(unit_index);
					extra--;
				}
				shadowrun_mode_log("dynamic difficulty: %s's squad %s: %d members, %d at the level: removed %d",
					definition->name, squad_definition->name, (int)members, (int)target, (int)(members - target));
			}
			else if (members < target)
				shadowrun_mode_log("dynamic difficulty: %s's squad %s: %d members (%d placed), %d at the level: %s",
					definition->name, squad_definition->name, (int)members, (int)squad->original_count, (int)target,
					squad->original_count >= target ? "all placed already" : members == 0 ? "none left" :
					shadowrun_difficulty.encounter_state[absolute] ? "it has lost some" :
					encounter->current_in_combat_count ? "it is fighting" : "added");
			if (members < target && squad->original_count < target && members != 0 && shadowrun_difficulty.encounter_state[absolute] == 0 &&
				encounter->current_in_combat_count == 0)
			{
				short more = target - squad->original_count;
				short added;

				for (added = 0; added < more; added++)
					encounter_spawn_actor(encounter_index, squad_index);
				shadowrun_mode_log("dynamic difficulty: %s's squad %s: %d members, %d at the level: added %d",
					definition->name, squad_definition->name, (int)members, (int)target, (int)more);
			}
		}
		shadowrun_difficulty.encounter_level[absolute] = (byte)(target_level + 1);
	}
}

static void shadowrun_difficulty_update_ratio(
	char const *why)
{
	short base = game_difficulty_level_get();
	short level = shadowrun_difficulty.level;
	short next = level;
	real ratio = shadowrun_difficulty.ratio;

	if (shadowrun_difficulty.deaths == 0)
	{
		if (shadowrun_difficulty.adjustment <= 2 && shadowrun_difficulty.encounters >= 4)
		{
			ratio += 0.3f;
			if (ratio >= 1.0f)
				next = level + 1;
			shadowrun_difficulty.adjustment = 3;
		}
		else if (shadowrun_difficulty.adjustment <= 1 && shadowrun_difficulty.encounters >= 2)
		{
			ratio += 0.2f;
			if (ratio >= 1.0f)
				next = level + 1;
			shadowrun_difficulty.adjustment = 2;
		}
		else if (shadowrun_difficulty.adjustment < 1 && shadowrun_difficulty.encounters >= 1)
		{
			ratio += 0.1f;
			if (level < base)
				next = level + 1;
			shadowrun_difficulty.adjustment = 1;
		}
	}
	else
	{
		if (shadowrun_difficulty.adjustment >= -2 && shadowrun_difficulty.deaths >= 8)
		{
			shadowrun_difficulty.adjustment = -3;
			ratio -= 0.3f;
			next = level - 1;
		}
		else if (shadowrun_difficulty.adjustment >= -1 && shadowrun_difficulty.deaths >= 4)
		{
			shadowrun_difficulty.adjustment = -2;
			ratio -= 0.2f;
			next = level - 1;
		}
		else if (shadowrun_difficulty.deaths >= 2)
		{
			ratio -= 0.1f;
			if (base < level)
				next = level - 1;
			shadowrun_difficulty.adjustment = -1;
		}
	}
	/* (its setter 0xA47E0: 0.2 to 2) */
	shadowrun_difficulty.ratio = PIN(ratio, 0.2f, 2.0f);
	shadowrun_difficulty.level = (short)PIN(next, 0, 3);
	shadowrun_mode_log("dynamic difficulty: %s; deaths %ld, encounters %ld, adjustment %ld: ratio %.2f, encounter level %d",
		why, shadowrun_difficulty.deaths, shadowrun_difficulty.encounters, shadowrun_difficulty.adjustment,
		shadowrun_difficulty.ratio, (int)shadowrun_difficulty.level);
	if (shadowrun_difficulty.level > level)
		shadowrun_difficulty_adjust_encounters();
}

static void shadowrun_difficulty_update(
	void)
{
	struct data_iterator iterator;
	struct encounter_datum *encounter;
	short local_player_index;

	if (!shadowrun_difficulty_enabled())
		return;
	if (!shadowrun_difficulty.started)
	{
		csmemset(&shadowrun_difficulty, 0, sizeof(shadowrun_difficulty));
		shadowrun_difficulty.started = TRUE;
		shadowrun_difficulty.ratio = 1.0f;
		shadowrun_difficulty.level = game_difficulty_level_get();
	}
	data_iterator_new(&iterator, encounter_data);
	while ((encounter = (struct encounter_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		byte *state;

		if (index >= MAXIMUM_SHADOWRUN_DIFFICULTY_ENCOUNTERS || !game_team_is_enemy(_game_team_player, encounter->team_index) ||
			encounter->original_count <= 0 || encounter->current_count >= encounter->original_count)
		{
			continue;
		}
		state = &shadowrun_difficulty.encounter_state[index];
		if (*state >= 2 || (*state == 1 && encounter->current_count > 0))
			continue;
		if (*state == 0)
		{
			shadowrun_difficulty.encounters++;
			shadowrun_difficulty.deaths = 0;
		}
		if (encounter->current_count == 0)
		{
			shadowrun_difficulty.deaths = 0;
			shadowrun_difficulty.adjustment = 0;
		}
		shadowrun_difficulty_update_ratio(encounter->current_count == 0 ?
			(*state == 0 ? "an encounter's first loss and its last" : "an encounter passed") : "an encounter's first loss");
		*state = encounter->current_count == 0 ? 2 : 1;
	}
	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		boolean dead = player && (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit));

		if (dead && !shadowrun_difficulty.player_dead[local_player_index])
		{
			shadowrun_difficulty.deaths++;
			shadowrun_difficulty.encounters = 0;
			shadowrun_difficulty_update_ratio("a player died");
		}
		shadowrun_difficulty.player_dead[local_player_index] = dead;
	}
}

real shadowrun_abilities_difficulty_scale(
	real value,
	real lower,
	real upper)
{
	if (!shadowrun_difficulty_enabled() || !shadowrun_difficulty.started)
		return value;
	/* (a value that grows with the difficulty by the ratio; one that
	shrinks by two less the ratio) */
	return lower < upper ? value * shadowrun_difficulty.ratio : value * (2.0f - shadowrun_difficulty.ratio);
}

boolean shadowrun_abilities_difficulty_command(
	char const *command,
	char const *arguments)
{
	if (!shadowrun_mode_active())
		return FALSE;
	if (!strcmp(command, "game_difficulty_set_ratio") && arguments)
	{
		if (!shadowrun_difficulty.started)
		{
			csmemset(&shadowrun_difficulty, 0, sizeof(shadowrun_difficulty));
			shadowrun_difficulty.started = TRUE;
			shadowrun_difficulty.level = game_difficulty_level_get();
		}
		shadowrun_difficulty.ratio = PIN((real)atof(arguments), 0.2f, 2.0f);
	}
	shadowrun_mode_log("dynamic difficulty: ratio %.2f, encounter level %d (%s)", shadowrun_difficulty.started ?
		shadowrun_difficulty.ratio : 1.0f, (int)shadowrun_difficulty.level,
		shadowrun_difficulty_enabled() ? "on" : "off");
	return TRUE;
}

/* ---------- the prototype's unused content, by the console */

/* where the console's objects go: up to 2 along the unit's aim, short of
the first wall, at its feet */
static void shadowrun_console_place(
	long unit_index,
	struct unit_datum *unit,
	real_point3d *position)
{
	struct collision_result collision;
	real_point3d origin;
	real along = 2.0f;

	if (shadowrun_magic_aim(unit_index, unit, 2.0f, &origin, &collision))
		along = MAX(collision.t * 2.0f - 0.6f, 0.0f);
	*position = unit->object.position;
	position->x += unit->unit.aiming_vector.i * along;
	position->y += unit->unit.aiming_vector.j * along;
}

/* "shadowrun_spawn <tag path>": a weapon, equipment, vehicle, biped or
scenery tag of the map's at the first player's feet (an effect, on its
unit) (or, a vehicle or
biped, 2 along its aim), for what no scenario places (the 2005 build's
sniper rifle, rocket launcher, their ammo, the sentinel's and the cameras,
crane, pallet and signs in its palettes); with "list", the palettes' tags
no scenario object uses */
boolean shadowrun_abilities_spawn_command(
	char const *arguments)
{
	static unsigned long const groups[] =
	{
		0x77656170 /* 'weap' */, 0x65716970 /* 'eqip' */, 0x76656869 /* 'vehi' */,
		0x62697064 /* 'bipd' */, 0x7363656E /* 'scen' */, 0x6D616368 /* 'mach' */,
		0x7373636E /* 'sscn' */, 0x6374726C /* 'ctrl' */, 0x6F626A65 /* 'obje' */
	};
	char path[256];
	long player_index = local_player_get_player_index(0);
	long unit_index = player_index != NONE ? player_get(player_index)->unit_index : NONE;
	long definition_index = NONE;
	long group;
	struct object_placement_data data;
	struct unit_datum *unit;
	long object_index;
	long length;

	if (!shadowrun_mode_active() || !arguments)
		return FALSE;
	while (*arguments == ' ' || *arguments == '"')
		arguments++;
	csstrncpy(path, arguments, sizeof(path) - 1);
	path[sizeof(path) - 1] = 0;
	for (length = (long)strlen(path); length > 0 && (path[length - 1] == ' ' || path[length - 1] == '"' || path[length - 1] == ')'); length--)
		path[length - 1] = 0;
	if (!strcmp(path, "list"))
	{
		struct scenario *scenario = global_scenario_get();
		/* (Halo's element sizes: scenery 0x48, equipment 0x28, weapons 0x5C,
		vehicles and bipeds 0x78; each begins with its palette index) */
		struct { struct tag_block *palette; struct tag_block *objects; long size; char const *kind; } const sets[] =
		{
			{ &scenario->weapon_palette, &scenario->weapons, 0x5C, "weapon" },
			{ &scenario->equipment_palette, &scenario->equipment, 0x28, "equipment" },
			{ &scenario->scenery_palette, &scenario->scenery, 0x48, "scenery" },
			{ &scenario->vehicle_palette, &scenario->vehicles, 0x78, "vehicle" },
			{ &scenario->biped_palette, &scenario->bipeds, 0x78, "biped" },
		};
		long set, entry, placed;

		for (set = 0; set < (long)NUMBEROF(sets); set++)
		{
			for (entry = 0; entry < sets[set].palette->count; entry++)
			{
				struct scenario_object_palette_entry const *palette_entry = TAG_BLOCK_GET_ELEMENT(
					sets[set].palette, entry, struct scenario_object_palette_entry);
				long used = 0;

				for (placed = 0; placed < sets[set].objects->count; placed++)
				{
					short const *object = (short const *)tag_block_get_element_with_size(sets[set].objects, placed, sets[set].size);

					used += *object == entry;
				}
				if (!used && palette_entry->reference.index != NONE)
					shadowrun_mode_log("spawn: unplaced %s: %s", sets[set].kind, tag_get_name(palette_entry->reference.index));
			}
		}
		return TRUE;
	}
	if (unit_index == NONE || (unit = unit_get(unit_index)) == NULL)
		return TRUE;
	for (group = 0; group < (long)NUMBEROF(groups) && definition_index == NONE; group++)
		definition_index = tag_loaded(groups[group], path);
	/* (an effect: played on the player's unit) */
	if (definition_index == NONE && (definition_index = tag_loaded(0x65666665 /* 'effe' */, path)) != NONE)
	{
		shadowrun_mode_log("spawn: effect %s on the player: %08lX", path,
			(unsigned long)effect_new_from_object(definition_index, unit_index, unit_index, NONE, 0.0f, 0.0f, NULL, NULL));
		return TRUE;
	}
	if (definition_index == NONE)
	{
		shadowrun_mode_log("spawn: no tag \"%s\" on this map", path);
		return TRUE;
	}
	group--;
	object_placement_data_new(&data, definition_index, NONE);
	data.position = unit->object.position;
	if (group >= 2)
	{
		shadowrun_console_place(unit_index, unit, &data.position);
		data.forward.i = -unit->unit.aiming_vector.i;
		data.forward.j = -unit->unit.aiming_vector.j;
		data.forward.k = 0.0f;
		normalize3d(&data.forward);
	}
	data.position.z += 0.3f;
	object_index = object_new(&data);
	shadowrun_mode_log("spawn: %s (%s) at the player: %08lX", path, tag_get_name(definition_index), (unsigned long)object_index);
	return TRUE;
}

/* "shadowrun_recording <name> [object]": one of the map's recorded
animations (The Artifact has 15 its scripts never play: insert,
insert_exit, EXT6, EXT8, NINJA, tgif, nin2, IN1, s1..s7) played on the
named scenario object, or on a biped made 2 along the first player's
aim; "list" lists them */
boolean shadowrun_abilities_recording_command(
	char const *arguments)
{
	struct scenario *scenario = global_scenario_get();
	char name[64] = "";
	char object_name[64] = "";
	long player_index = local_player_get_player_index(0);
	long unit_index = player_index != NONE ? player_get(player_index)->unit_index : NONE;
	short index;

	if (!shadowrun_mode_active() || !arguments)
		return FALSE;
	sscanf(arguments, " %63[^ )\"] %63[^ )\"]", name, object_name);
	for (index = 0; index < scenario->recorded_animations.count; index++)
	{
		struct recorded_animation_definition const *recording = TAG_BLOCK_GET_ELEMENT(
			&scenario->recorded_animations, index, struct recorded_animation_definition);

		if (!strcmp(name, "list"))
			shadowrun_mode_log("recording: %d %s, %.1f s", (int)index, recording->name,
				(real)recording->length_in_ticks / TICKS_PER_SECOND);
		else if (!_stricmp(name, recording->name))
			break;
	}
	if (!strcmp(name, "list"))
		return TRUE;
	if (index >= scenario->recorded_animations.count)
	{
		shadowrun_mode_log("recording: no recording \"%s\" on this map", name);
		return TRUE;
	}
	if (object_name[0])
	{
		short name_index;

		for (name_index = 0; name_index < scenario->object_names.count; name_index++)
		{
			if (!_stricmp(TAG_BLOCK_GET_ELEMENT(&scenario->object_names, name_index, struct scenario_object_name)->name, object_name))
				break;
		}
		unit_index = name_index < scenario->object_names.count ? object_index_from_name_index(name_index) : NONE;
		if (unit_index == NONE)
		{
			shadowrun_mode_log("recording: no object \"%s\" in the game", object_name);
			return TRUE;
		}
	}
	else if (unit_index != NONE)
	{
		/* (never the player's own unit, whose controls are the player's:
		a biped of the map's, the ninja its palette never places if it has
		one, 2 along the player's aim, facing it) */
		long player_unit_index = unit_index;
		struct unit_datum *player_unit = unit_get(player_unit_index);
		long biped = tag_loaded(0x62697064 /* 'bipd' */, "characters\\marine\\ninja");
		struct object_placement_data data;

		if (biped == NONE && scenario->biped_palette.count > 0)
			biped = TAG_BLOCK_GET_ELEMENT(&scenario->biped_palette, 0, struct scenario_object_palette_entry)->reference.index;
		unit_index = NONE;
		if (biped != NONE)
		{
			object_placement_data_new(&data, biped, NONE);
			shadowrun_console_place(player_unit_index, player_unit, &data.position);
			data.position.z += 0.1f;
			data.forward.i = -player_unit->unit.aiming_vector.i;
			data.forward.j = -player_unit->unit.aiming_vector.j;
			data.forward.k = 0.0f;
			normalize3d(&data.forward);
			unit_index = object_new(&data);
		}
	}
	if (unit_index == NONE)
		return TRUE;
	shadowrun_mode_log("recording: %s on %08lX: %s", name, (unsigned long)unit_index,
		recorded_animation_play(unit_index, index) ? "playing" : "not played");
	return TRUE;
}

/* ---------- magic and tech pickups, and the AI's drops */

/* the 2005 build's equipment pickup (0xAD010) gives magic for a powerup
type 7..0x18 (the magic by type less 7) and tech for 0x19..0x2D (by type
less 0x19); Halo's types stop at 6, so the type is by the tag here: of
those only "powerups\magic bamf" (type 7, Teleport) was ever built */
static long shadowrun_pickup_type(
	long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;

	return name && !strcmp(name, "powerups\\magic bamf") ? 7 : NONE;
}

boolean shadowrun_abilities_touch_item(
	long player_index,
	long item_index)
{
	struct object_datum *item = object_try_and_get(item_index);
	long type = item && item->object.type == _object_type_equipment ? shadowrun_pickup_type(item->definition_index) : NONE;
	struct player_datum *player = player_try_and_get(player_index);

	if (type == NONE || !player)
		return FALSE;
	if (type >= 7 && type <= 0x18)
	{
		/* (one held already: it stays where it lies) */
		if (!shadowrun_abilities_give(player_index, type - 7))
		{
			static long logged_item = NONE;

			if (logged_item != item_index)
			{
				logged_item = item_index;
				shadowrun_mode_log("pickup: player %08lX has %s already; %s stays", (unsigned long)player_index,
					shadowrun_abilities_slot_name(type - 7 + 1), tag_get_name(item->definition_index));
			}
			return TRUE;
		}
	}
	else if (type >= 0x19 && type <= 0x2D)
		shadowrun_abilities_give_tech(player_index, type - 0x19, TRUE);
	/* (its ui.map's "Picked up a ... Spell": the HUD's pickup line here) */
	if (player->local_player_index != NONE)
	{
		hud_picked_up_powerup(player->local_player_index, item->definition_index);
		equipment_handle_pickup(item_index);
	}
	shadowrun_mode_log("pickup: player %08lX picked up %s (%s)", (unsigned long)player_index,
		tag_get_name(item->definition_index), type <= 0x18 ? shadowrun_abilities_slot_name(type - 7 + 1) : "tech");
	object_delete(item_index);
	return TRUE;
}

/* the actors marked to drop something (ai_drop_equipment_when_dead, its
0xB0EE0 to 0x49FA0: the actor's 0x7E4/0x7E6), the drop at its death
(0x3E4C0: the matg's SR 0x310 health pack for 5, 0x300 magic bamf for 7) */
enum { MAXIMUM_SHADOWRUN_DROPS = 128 };
static struct shadowrun_drop
{
	long actor_index;
	long type;
	real_point3d position;
} shadowrun_drops[MAXIMUM_SHADOWRUN_DROPS];
static long shadowrun_drop_count = 0;

boolean shadowrun_abilities_drop_command(
	char const *arguments)
{
	char name[64];
	long type = 7;
	long ai_reference = NONE;
	long encounter_index;
	struct data_iterator iterator;
	struct actor_datum *actor;
	long marked = 0;

	if (!shadowrun_mode_active() || !arguments)
		return FALSE;
	name[0] = 0;
	if (sscanf(arguments, "%63s %ld", name, &type) < 1)
		return FALSE;
	if (type != 5 && type != 7)
	{
		shadowrun_mode_log("ai_drop_equipment_when_dead: type %ld drops nothing (5 a health pack, 7 Teleport)", type);
		return FALSE;
	}
	if (!ai_index_from_string(global_scenario_get(), name, &ai_reference) || ai_reference == NONE)
	{
		shadowrun_mode_log("ai_drop_equipment_when_dead: no encounter \"%s\"", name);
		return FALSE;
	}
	encounter_index = ai_reference & UNSIGNED_SHORT_MAX;
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long index;

		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != encounter_index ||
			shadowrun_actor_living_unit(iterator.datum_index) == NONE)
		{
			continue;
		}
		for (index = 0; index < shadowrun_drop_count && shadowrun_drops[index].actor_index != iterator.datum_index; index++)
			;
		if (index == shadowrun_drop_count)
		{
			if (shadowrun_drop_count >= MAXIMUM_SHADOWRUN_DROPS)
				break;
			shadowrun_drop_count++;
		}
		shadowrun_drops[index].actor_index = iterator.datum_index;
		shadowrun_drops[index].type = type;
		shadowrun_drops[index].position = object_get(actor->meta.unit_index)->object.bounding_sphere_center;
		marked++;
	}
	shadowrun_mode_log("ai_drop_equipment_when_dead: %ld of \"%s\" drop %s", marked, name,
		type == 5 ? "a health pack" : "Teleport");
	return marked > 0;
}

static void shadowrun_drops_update(
	void)
{
	static long last_time = NONE;
	long index;

	/* (once a tick, from any unit's update: the campaign has no game
	engine's) */
	if (last_time == game_time_get())
		return;
	last_time = game_time_get();
	shadowrun_difficulty_update();

	/* (config.toml's shadowrun.ai_drops, the menus' AI DROPS: in a
	campaign, every enemy marked as the command marks an encounter's, 7 a
	Teleport, 5 a health pack) */
	{
		long config_integer(char const *name);
		long type = shadowrun_mode_option_integer("shadowrun.ai_drops");

		if ((type == 5 || type == 7) && !game_engine_running())
		{
			struct data_iterator iterator;
			struct actor_datum *actor;

			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL &&
				shadowrun_drop_count < MAXIMUM_SHADOWRUN_DROPS)
			{
				struct encounter_datum *encounter = actor->meta.encounter_index != NONE ?
					encounter_try_and_get(actor->meta.encounter_index) : NULL;
				long marked;

				if (!encounter || !game_team_is_enemy(_game_team_player, encounter->team_index) ||
					shadowrun_actor_living_unit(iterator.datum_index) == NONE)
				{
					continue;
				}
				for (marked = 0; marked < shadowrun_drop_count && shadowrun_drops[marked].actor_index != iterator.datum_index;
					marked++)
					;
				if (marked < shadowrun_drop_count)
					continue;
				shadowrun_drops[shadowrun_drop_count].actor_index = iterator.datum_index;
				shadowrun_drops[shadowrun_drop_count].type = type;
				shadowrun_drops[shadowrun_drop_count].position = object_get(actor->meta.unit_index)->object.bounding_sphere_center;
				shadowrun_drop_count++;
			}
		}
	}

	for (index = 0; index < shadowrun_drop_count; index++)
	{
		struct shadowrun_drop *drop = &shadowrun_drops[index];
		long unit_index = shadowrun_actor_living_unit(drop->actor_index);
		long definition_index;

		if (unit_index != NONE)
		{
			drop->position = object_get(unit_index)->object.bounding_sphere_center;
			continue;
		}
		definition_index = tag_loaded(0x65716970 /* 'eqip' */,
			drop->type == 5 ? "powerups\\health pack" : "powerups\\magic bamf");
		if (definition_index != NONE)
		{
			struct object_placement_data data;
			long object_index;

			object_placement_data_new(&data, definition_index, NONE);
			data.position = drop->position;
			object_index = object_new(&data);
			shadowrun_mode_log("drop: actor %08lX died; %s %s at (%.2f %.2f %.2f)", (unsigned long)drop->actor_index,
				tag_get_name(definition_index), object_index != NONE ? "dropped" : "not made",
				drop->position.x, drop->position.y, drop->position.z);
		}
		shadowrun_drops[index] = shadowrun_drops[--shadowrun_drop_count];
		index--;
	}
}

void shadowrun_abilities_update(
	void)
{
	if (!shadowrun_mode_active())
		return;
	shadowrun_vision_update();
	shadowrun_enemies_update();
}

/* a test's switch (HALO_SHADOWRUN_TEST_PLACE, logged): the first local
player's unit put at each "<x> <y> <z> <yaw> <pitch>@<seconds>" in turn
(";" between), facing that way, once each at its time: a tour of a
campaign map's places (The Artifact's trigger volumes) for pictures. Works
in a solo game too, unlike debug.network_test_place */
static void shadowrun_test_place(
	long unit_index)
{
	static char const *next = NULL;
	char const *text = getenv("HALO_SHADOWRUN_TEST_PLACE");
	float x, y, z, yaw, pitch, seconds = 1.0f;
	char const *at;
	real_point3d position;
	real_vector3d facing;

	if (!text || !*text || local_player_get_player_index(0) == NONE ||
		player_get(local_player_get_player_index(0))->unit_index != unit_index)
	{
		return;
	}
	if (!next)
		next = text;
	if (!*next)
		return;
	at = strchr(next, '@');
	if (at && (!strchr(next, ';') || at < strchr(next, ';')))
		seconds = (float)atof(at + 1);
	if (game_time_get() < (long)(seconds * TICKS_PER_SECOND))
		return;
	if (sscanf(next, "%f %f %f %f %f", &x, &y, &z, &yaw, &pitch) == 5)
	{
		position.x = x;
		position.y = y;
		position.z = z;
		object_set_position(unit_index, &position, NULL, NULL);
		facing.i = cosf(yaw * 0.017453292f) * cosf(pitch * 0.017453292f);
		facing.j = sinf(yaw * 0.017453292f) * cosf(pitch * 0.017453292f);
		facing.k = sinf(pitch * 0.017453292f);
		player_control_set_facing(0, &facing);
		shadowrun_mode_log("test: place: the first player put at (%.2f %.2f %.2f) facing %.0f %.0f "
			"(HALO_SHADOWRUN_TEST_PLACE)", x, y, z, yaw, pitch);
		{
			struct data_iterator iterator;
			struct actor_datum *actor;
			long actors = 0, nearest = NONE;
			real nearest_distance = 0.f;

			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
			{
				long actor_unit = actor->meta.unit_index;

				actors++;
				if (actor_unit != NONE && object_try_and_get(actor_unit))
				{
					real_point3d origin;
					real distance;

					object_get_origin(actor_unit, &origin);
					distance = square_root(distance_squared3d(&origin, &position));
					if (nearest == NONE || distance < nearest_distance)
					{
						nearest = actor_unit;
						nearest_distance = distance;
					}
				}
			}
			shadowrun_mode_log("test: place: %ld actors; the nearest's unit %08lX %.1f away", actors,
				(unsigned long)nearest, nearest_distance);
		}
	}
	next = strchr(next, ';') ? strchr(next, ';') + 1 : next + strlen(next);
}

/* ---------- the 2005 build's loadouts (its matg Shadowrun element's
0x600 block, 0x124 each: a name, then at 0x24 its flags; applied by its
0xAB830) */

enum
{
	SHADOWRUN_GLOBALS_ELEMENT_OFFSET = 0xEC,
	SHADOWRUN_GLOBALS_LOADOUTS = 0x600,
	SHADOWRUN_LOADOUT_SIZE = 0x124,
	SHADOWRUN_LOADOUT_FLAGS = 0x24,
};

static byte const *shadowrun_loadout(
	long loadout)
{
	struct tag_block const *block = global_game_globals ?
		(struct tag_block const *)((byte const *)global_game_globals + SHADOWRUN_GLOBALS_ELEMENT_OFFSET) : NULL;
	byte const *element;

	if (!block || block->count < 1 || !block->address || !shadowrun_mode_open_map_2005())
		return NULL;
	element = (byte const *)tag_block_get_element_with_size(block, 0, 1);
	return shadowrun_block_element((struct tag_block const *)(element + SHADOWRUN_GLOBALS_LOADOUTS), loadout,
		SHADOWRUN_LOADOUT_SIZE);
}

long shadowrun_abilities_loadout_count(
	void)
{
	long count = 0;

	while (count < 32 && shadowrun_loadout(count))
		count++;
	return count;
}

char const *shadowrun_abilities_loadout_name(
	long loadout)
{
	byte const *element = shadowrun_loadout(loadout);

	return element ? (char const *)element : "";
}

/* the campaign's loadout (config.toml's shadowrun.campaign_loadout; FASA's
first spawn takes 0, "E3 demo") */
long shadowrun_campaign_loadout(
	void)
{
	long config_integer(char const *name);

	/* (online, FASA's own first loadout: the others, "Everything (testing
	only!)" among them, are cheats there) */
	if (shadowrun_mode_online_game())
		return 0;
	return config_integer("shadowrun.campaign_loadout");
}

/* a loadout given (its 0xAB830): its techs 1, 2, 5, 6, 11, 12 and 13 taken
away first, then its flags' magic (bits 0 to 6: Teleport, Gust, Tree of
Life, Resurrection, Strangle, Summon Elemental, Smoke) and tech (7 to 13:
Enhanced Vision, Smartlink, Grapple, Glider, Zoom, Hologram, Hearing) */
boolean shadowrun_abilities_apply_loadout(
	long player_index,
	long loadout)
{
	static long const magic[7] = { _shadowrun_magic_teleport, _shadowrun_magic_gust, _shadowrun_magic_tree_of_life,
		_shadowrun_magic_resurrection, _shadowrun_magic_strangle, _shadowrun_magic_summon_elemental, _shadowrun_magic_ghost };
	static long const tech[7] = { 1, 2, 5, 6, 11, 12, 13 };
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);
	byte const *element = shadowrun_loadout(loadout);
	unsigned long flags;
	long bit;

	if (!abilities || !element)
		return FALSE;
	flags = *(unsigned long const *)(element + SHADOWRUN_LOADOUT_FLAGS);
	for (bit = 0; bit < 7; bit++)
		abilities->tech[tech[bit]] = 0;
	for (bit = 0; bit < 7; bit++)
	{
		if (TEST_FLAG(flags, bit))
			abilities->charges[magic[bit]] = 1;
		if (TEST_FLAG(flags, bit + 7))
			abilities->tech[tech[bit]] = 1;
	}
	shadowrun_mode_log("loadout %ld \"%s\" (flags %04lX) given to player %08lX", loadout,
		shadowrun_abilities_loadout_name(loadout), flags, (unsigned long)player_index);
	return TRUE;
}

/* the console's "cheats_loadout <n>" (its 0xAFFB0 to 0xACAA0): every local
player given loadout n */
boolean shadowrun_abilities_loadout_command(
	char const *arguments)
{
	long loadout = arguments ? atol(arguments) : 0;
	struct data_iterator iterator;
	struct player_datum *player;
	boolean given = FALSE;

	if (!shadowrun_mode_active())
		return FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->local_player_index != NONE && shadowrun_abilities_apply_loadout(iterator.datum_index, loadout))
			given = TRUE;
	}
	if (!given)
		shadowrun_mode_log("cheats_loadout %ld: no loadout %ld here (this map has %ld)", loadout, loadout,
			shadowrun_abilities_loadout_count());
	return given;
}

/* the tech dash (the 2005 build's 0x1676D0 and 0x167DD0): its t1ed's
block at 0x80, laid out as the m1ed's Teleport, to a point an actor's AI
picks (its alternate dodge, 0x1DAD0): the windup's effect, its ticks
(0x80), the effect a tick before the blink (0x84), then the first of the
blink's points around that point with room (none: it stays), with the
after effect */
static void shadowrun_dash_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	struct shadowrun_teleport_definition const *dash =
		(struct shadowrun_teleport_definition const *)shadowrun_tech_tag(unit, 1);
	real_matrix4x3 frame;
	real_vector3d room;
	short point_index;

	if (!dash || abilities->dash_ticks < 1)
		return;
	abilities->dash_ticks--;
	if (abilities->dash_ticks == dash->blink_tick + 1)
		shadowrun_unit_effect(unit_index, &dash->before_effect);
	if (!abilities->dash_pending || abilities->dash_ticks != dash->blink_tick)
		return;
	abilities->dash_pending = FALSE;
	matrix4x3_from_point_and_vectors(&frame, &abilities->dash_target, &unit->object.forward, &unit->object.up);
	room.i = global_up3d->i * 0.35f;
	room.j = global_up3d->j * 0.35f;
	room.k = global_up3d->k * 0.35f;
	for (point_index = 0; point_index < NUMBER_OF_SHADOWRUN_TELEPORT_POINTS; point_index++)
	{
		real_point3d offset, candidate;
		struct collision_result collision;

		offset.x = shadowrun_teleport_points[point_index][0] * 0.6f;
		offset.y = shadowrun_teleport_points[point_index][1] * 0.6f;
		offset.z = shadowrun_teleport_points[point_index][2] * 0.6f;
		matrix4x3_transform_point(&frame, &offset, &candidate);
		if (collision_test_point(SHADOWRUN_TELEPORT_COLLISION_FLAGS, &candidate, NONE) ||
			collision_test_pill(SHADOWRUN_TELEPORT_COLLISION_FLAGS, &candidate, &room, 0.1f, NONE, &collision))
		{
			continue;
		}
		object_set_position(unit_index, &candidate, &unit->object.forward, NULL);
		shadowrun_mode_log("dash: unit %08lX arrived at point %d", (unsigned long)unit_index, point_index);
		break;
	}
	shadowrun_unit_effect(unit_index, &dash->after_effect);
}

boolean shadowrun_abilities_actor_dash(
	long unit_index,
	real_point3d const *target)
{
	struct unit_datum *unit = shadowrun_mode_active() && unit_index != NONE ?
		(struct unit_datum *)object_try_and_get(unit_index) : NULL;
	struct shadowrun_teleport_definition const *dash;
	struct shadowrun_unit_abilities *abilities;

	if (!unit || unit->object.type != _object_type_biped || unit->unit.player_index != NONE || shadowrun_network_client())
		return FALSE;
	dash = (struct shadowrun_teleport_definition const *)shadowrun_tech_tag(unit, 1);
	abilities = dash ? shadowrun_actor_caster_get(unit_index, TRUE) : NULL;
	if (!abilities || abilities->dash_ticks > 0)
		return FALSE;
	abilities->dash_target = *target;
	abilities->dash_ticks = dash->cooldown_ticks;
	abilities->dash_pending = TRUE;
	shadowrun_unit_effect(unit_index, &dash->windup_effect);
	shadowrun_mode_log("dash: unit %08lX dashes in %ld ticks", (unsigned long)unit_index, dash->blink_tick);
	return TRUE;
}

/* an actor's unit's abilities this tick: its asked-for cast, aimed at its
point, then what lasts (its Teleport's blink, thorns, fire, channel) */
static void shadowrun_actor_caster_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	struct shadowrun_teleport_definition const *teleport = shadowrun_teleport_definition(unit);
	boolean cast = abilities->cast_requested && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);

	/* (its essence comes back as a player's does, its 0x168B60 on every
	unit: from its first cast here) */
	shadowrun_essence_update(unit, abilities);
	shadowrun_cast_made = FALSE;
	if (cast && abilities->actor_aims)
	{
		real_point3d eye;
		real_vector3d aim;

		unit_get_camera_position(unit_index, &eye);
		vector_from_points3d(&eye, &abilities->actor_target, &aim);
		if (normalize3d(&aim) != 0.0f)
			unit->unit.aiming_vector = aim;
	}
	if (cast && teleport && abilities->selected_slot == SHADOWRUN_MAGIC_TELEPORT)
		shadowrun_teleport_cast(unit_index, unit, abilities, teleport);
	shadowrun_other_magic_update(unit_index, unit, abilities, cast &&
		abilities->selected_slot > SHADOWRUN_MAGIC_TELEPORT && abilities->selected_slot <= NUMBER_OF_SHADOWRUN_ABILITIES);
	abilities->cast_requested = FALSE;
	shadowrun_cast_made = FALSE;
	if (teleport && abilities->selected_slot == SHADOWRUN_MAGIC_TELEPORT)
		shadowrun_teleport_update(unit_index, unit, abilities, teleport);
	shadowrun_dash_update(unit_index, unit, abilities);
	if (abilities->cooldown > 0)
		abilities->cooldown--;
}

boolean shadowrun_abilities_actor_cast(
	long unit_index,
	long slot,
	real_point3d const *target)
{
	struct unit_datum *unit = shadowrun_mode_active() && unit_index != NONE ?
		(struct unit_datum *)object_try_and_get(unit_index) : NULL;
	struct shadowrun_unit_abilities *abilities;

	if (!unit || unit->object.type != _object_type_biped || unit->unit.player_index != NONE ||
		slot < 1 || slot > NUMBER_OF_SHADOWRUN_ABILITIES || shadowrun_network_client())
	{
		return FALSE;
	}
	abilities = shadowrun_actor_caster_get(unit_index, TRUE);
	if (!abilities || abilities->cooldown > 0 || abilities->teleporting || abilities->resurrecting ||
		abilities->cast_requested || abilities->cast_latched)
	{
		return FALSE;
	}
	abilities->charges[slot - 1] = 1;
	abilities->selected_slot = slot;
	abilities->actor_aims = target != NULL;
	if (target)
		abilities->actor_target = *target;
	/* (Strangle and Summon are held for the animation, 0x167570 and
	0x1681A0; Teleport and Resurrection are cast at once, 0x170900 and
	0x17D7C0) */
	if ((slot == SHADOWRUN_MAGIC_STRANGLE || slot == SHADOWRUN_MAGIC_SUMMON_ELEMENTAL) &&
		unit->object.animation.state.index != NONE)
	{
		abilities->cast_latched = TRUE;
		abilities->cast_latched_time = game_time_get();
		return TRUE;
	}
	abilities->cast_requested = TRUE;
	return TRUE;
}

void shadowrun_abilities_unit_animation_event(
	long unit_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_actor_caster_get(unit_index, FALSE);

	if (!abilities || !abilities->cast_latched)
		return;
	abilities->cast_latched = FALSE;
	abilities->cast_requested = TRUE;
	shadowrun_mode_log("enemies: unit %08lX casts at its animation's key, %ld ticks after it chose to",
		(unsigned long)unit_index, game_time_get() - abilities->cast_latched_time);
}

void shadowrun_abilities_actor_prepare(
	long unit_index)
{
	struct unit_datum *unit = shadowrun_mode_active() && unit_index != NONE ?
		(struct unit_datum *)object_try_and_get(unit_index) : NULL;

	if (unit && unit->object.type == _object_type_biped && unit->unit.player_index == NONE && !shadowrun_network_client())
		shadowrun_actor_caster_get(unit_index, TRUE);
}

boolean shadowrun_abilities_actor_busy(
	long unit_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_actor_caster_get(unit_index, FALSE);

	return abilities && (abilities->cooldown > 0 || abilities->teleporting || abilities->resurrecting ||
		abilities->cast_requested || abilities->cast_latched);
}

void shadowrun_abilities_unit_update(
	long unit_index)
{
	struct unit_datum *unit;
	struct shadowrun_unit_abilities *abilities;
	struct shadowrun_teleport_definition const *teleport;

	if (!shadowrun_mode_active())
		return;
	shadowrun_drops_update();
	/* (the casting enemies' tick, once, in the campaign too: no game
	engine there) */
	shadowrun_enemies_update();
	unit = unit_get(unit_index);
	/* (an actor's unit casts when its AI asks: shadowrun_abilities_actor_cast) */
	if (unit->unit.player_index == NONE && unit->object.type == _object_type_biped)
	{
		abilities = shadowrun_actor_caster_get(unit_index, FALSE);
		if (abilities && !shadowrun_network_client())
			shadowrun_actor_caster_update(unit_index, unit, abilities);
		return;
	}
	/* (a player's unit: the cast is a player's button) */
	if (unit->unit.player_index == NONE || unit->object.type != _object_type_biped)
		return;
	shadowrun_test_place(unit_index);
	abilities = shadowrun_unit_abilities_get(unit_index, unit->unit.player_index);
	if (!abilities)
		return;
	shadowrun_kept_items_update(unit->unit.player_index, unit, abilities);
	{
		boolean meleeing = ((struct biped_datum *)unit)->biped.player_melee_ticks != 0;

		if (meleeing && !abilities->meleeing)
			shadowrun_mode_log("melee: player %08lX's unit swings", (unsigned long)unit->unit.player_index);
		abilities->meleeing = meleeing;
	}
	shadowrun_essence_update(unit, abilities);
	/* (the campaign's starting loadout, its 0x89850: a unit given none yet,
	with no game type running) */
	if (!abilities->loadout_given && !game_engine_running() && !shadowrun_network_client())
	{
		abilities->loadout_given = TRUE;
		shadowrun_abilities_apply_loadout(unit->unit.player_index, shadowrun_campaign_loadout());
	}
	/* (a network client: the host casts; its state says what it did) */
	if (shadowrun_network_client())
	{
		abilities->cast_requested = FALSE;
		shadowrun_client_unit_update(unit_index, unit, abilities);
		if (abilities->cooldown > 0)
			abilities->cooldown--;
		return;
	}
	shadowrun_cast_made = FALSE;
	shadowrun_glider_update(unit_index, unit, abilities);
	shadowrun_test_spell(unit_index, unit, abilities);
	shadowrun_test_antimagic(unit_index, unit);
	shadowrun_race_update(unit_index, unit, abilities);
	teleport = shadowrun_teleport_definition(unit);
	/* (the cast: its 0x169A87, the button with a magic selected) */
	if (abilities->cast_requested && teleport &&
		abilities->selected_slot == SHADOWRUN_MAGIC_TELEPORT &&
		abilities->charges[_shadowrun_magic_teleport] > 0 &&
		!TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		shadowrun_teleport_cast(unit_index, unit, abilities, teleport);
	}
	/* (the other magic: casts and what lasts) */
	shadowrun_other_magic_update(unit_index, unit, abilities, abilities->cast_requested &&
		abilities->selected_slot > SHADOWRUN_MAGIC_TELEPORT && abilities->selected_slot <= NUMBER_OF_SHADOWRUN_ABILITIES &&
		abilities->charges[abilities->selected_slot - 1] > 0 && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit));
	abilities->cast_requested = FALSE;
	if (shadowrun_cast_made)
	{
		abilities->casts++;
		abilities->cast_slot = abilities->selected_slot;
		shadowrun_cast_made = FALSE;
	}
	if (teleport && abilities->selected_slot == SHADOWRUN_MAGIC_TELEPORT)
		shadowrun_teleport_update(unit_index, unit, abilities, teleport);
	shadowrun_dash_update(unit_index, unit, abilities);
	if (abilities->cooldown > 0)
		abilities->cooldown--;
}

boolean shadowrun_abilities_network(
	long player_index,
	struct shadowrun_network_abilities *network)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);
	long index;

	csmemset(network, 0, sizeof(*network));
	if (!abilities)
		return FALSE;
	for (index = 0; index < NUMBER_OF_SHADOWRUN_ABILITIES; index++)
	{
		if (abilities->charges[index] > 0)
			network->charges |= 1UL << index;
	}
	for (index = 0; index < NUMBER_OF_SHADOWRUN_TECH; index++)
		network->tech[index] = (byte)PIN(abilities->tech[index], 0, 0xFF);
	network->selected_slot = abilities->selected_slot;
	network->essence = abilities->essence;
	network->essence_held = abilities->essence_held;
	network->cooldown = abilities->cooldown;
	network->ghost = abilities->ghost;
	network->spirit_animal = abilities->spirit_animal;
	network->gliding = abilities->gravity_scale < 1.0f;
	network->casts = abilities->casts & 0xFF;
	network->cast_slot = abilities->cast_slot;
	return TRUE;
}

void shadowrun_abilities_network_set(
	long player_index,
	struct shadowrun_network_abilities const *network,
	boolean keep_selection)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);
	long index;

	if (!abilities)
		return;
	for (index = 0; index < NUMBER_OF_SHADOWRUN_ABILITIES; index++)
		abilities->charges[index] = (network->charges >> index) & 1 ? 1 : 0;
	for (index = 0; index < NUMBER_OF_SHADOWRUN_TECH; index++)
		abilities->tech[index] = network->tech[index];
	if (!keep_selection)
		abilities->selected_slot = network->selected_slot;
	abilities->essence = network->essence;
	abilities->essence_held = network->essence_held;
	abilities->cooldown = network->cooldown;
	abilities->ghost = network->ghost;
	abilities->spirit_animal = network->spirit_animal;
	abilities->casts = network->casts;
	abilities->cast_slot = network->cast_slot;
	/* (its glider scenery comes as the host's object) */
	if (network->gliding != (abilities->gravity_scale < 1.0f))
		abilities->gravity_scale = network->gliding ? shadowrun_glider_scale(unit_get(abilities->unit_index)) : 1.0f;
}

void shadowrun_abilities_player_control(
	long player_index,
	word *control_flags)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_mode_active() ? shadowrun_player_abilities(player_index) : NULL;

	/* (2005's Smartlink: a teammate in its sight holds the fire) */
	if (abilities && abilities->smartlink_friend && TEST_FLAG(*control_flags, _unit_control_weapon_primary_trigger_bit))
	{
		static long logged_time = NONE;

		SET_FLAG(*control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
		if (logged_time == NONE || game_time_get() - logged_time > 3 * TICKS_PER_SECOND)
			shadowrun_mode_log("smartlink: player %08lX's fire held: a teammate in its sight", (unsigned long)player_index);
		logged_time = game_time_get();
	}
	if (!shadowrun_mode_active() || !TEST_FLAG(*control_flags, _unit_control_throw_grenade_bit) ||
		shadowrun_abilities_selected(player_index) == 0)
	{
		return;
	}
	SET_FLAG(*control_flags, _unit_control_throw_grenade_bit, FALSE);
	shadowrun_abilities_request_cast(player_index);
}

long shadowrun_abilities_item_essence(
	long player_index,
	long item_id)
{
	/* (its 0x87190 for the magic, 0x870B0 for the tech: the item's tag
	and level block, the element's 0x100 at the player's level, 0x19C: 0
	here) */
	static struct { long id; unsigned long group; long reference; long levels; } const items[] =
	{
		{ 0x09, SHADOWRUN_MAGIC1_TAG, 0x10C, 0xF0 },       /* Teleport */
		{ 0x0A, SHADOWRUN_MAGIC1_TAG, 0x10C, 0x30C },      /* Tree of Life */
		{ 0x0B, SHADOWRUN_MAGIC2_TAG, 0x11C, 0x308 },      /* Summon Elemental */
		{ 0x0C, SHADOWRUN_MAGIC2_TAG, 0x11C, 0x218 },      /* Strangle */
		{ 0x0D, SHADOWRUN_MAGIC3_TAG, 0x12C, 0x2C8 },      /* Ghost */
		{ 0x0E, SHADOWRUN_MAGIC1_TAG, 0x10C, 0x1E0 },      /* Gust */
		{ 0x0F, SHADOWRUN_MAGIC2_TAG, 0x11C, 0x108 },      /* Resurrection */
		{ 0x12, 0x74316564 /* 't1ed' */, 0x13C, 0x188 },  /* Enhanced Vision */
		{ 0x13, 0x74326564 /* 't2ed' */, 0x14C, 0x298 },  /* Glider */
		{ 0x14, 0x74326564, 0x14C, 0x88 },                 /* Gecko */
		{ 0x15, 0x74316564, 0x13C, 0x484 },                /* Zoom */
		{ 0x16, 0x74316564, 0x13C, 0x584 },                /* Hologram */
		{ 0x17, 0x74326564, 0x14C, 0x484 },                /* Hearing */
		{ 0x19, 0x74316564, 0x13C, 0x290 },                /* Smartlink */
	};
	struct player_datum *player;
	struct unit_datum *unit;
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;
	long entry;

	if (!shadowrun_mode_active() || player_index == NONE)
		return 0;
	player = player_get(player_index);
	if (player->unit_index == NONE)
		return 0;
	unit = unit_get(player->unit_index);
	if (unit->object.type != _object_type_biped)
		return 0;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	unit_data = unit_data_index != NONE ? (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index) : NULL;
	for (entry = 0; unit_data && entry < (long)NUMBEROF(items); entry++)
	{
		long tag_index;
		byte const *tag;
		byte const *level;

		if (items[entry].id != item_id)
			continue;
		tag_index = *(long const *)(unit_data + items[entry].reference);
		tag = tag_index != NONE ? (byte const *)tag_get(items[entry].group, tag_index) : NULL;
		level = tag ? shadowrun_magic_level(tag, items[entry].levels) : NULL;
		return level ? *(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0;
	}
	return 0;
}

long shadowrun_abilities_spirit_animal_melee(
	long unit_index)
{
	struct unit_datum *unit;
	struct shadowrun_unit_abilities *abilities;
	byte const *magic3;

	if (!shadowrun_mode_active() || unit_index == NONE)
		return NONE;
	unit = unit_get(unit_index);
	if (unit->unit.player_index == NONE || unit->object.type != _object_type_biped ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		return NONE;
	}
	abilities = shadowrun_unit_abilities_get(unit_index, unit->unit.player_index);
	if (!abilities || !abilities->spirit_animal || !(magic3 = shadowrun_magic_tag(unit, 3)))
		return NONE;
	return shadowrun_magic_reference(magic3, SPIRIT_DAMAGE);
}

long shadowrun_abilities_creature_caster(
	long object_index)
{
	long creature;

	if (!shadowrun_mode_active() || object_index == NONE)
		return NONE;
	for (creature = 0; creature < MAXIMUM_SHADOWRUN_CREATURES; creature++)
	{
		if (shadowrun_creatures[creature].object_index == object_index)
			return shadowrun_creatures[creature].caster_player_index;
	}
	return NONE;
}

/* a new round (both builds' new round: 2004 0x97A10 calls 0x162990 over
the unit's 0x5D0 list, 2005 0xA2B30 calls 0x174250 over its 0x650 list,
with dl 1): each caster's summoned elementals killed (0x3E3D0, Halo's
actor_kill), its essence they held given back. Logged */
void shadowrun_abilities_new_round(
	void)
{
	long absolute_index;

	for (absolute_index = 0; absolute_index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; absolute_index++)
	{
		struct shadowrun_unit_abilities *abilities = &shadowrun_units[absolute_index];
		struct unit_datum *unit = abilities->unit_index != NONE && abilities->unit_index != 0 ?
			(struct unit_datum *)object_try_and_get(abilities->unit_index) : NULL;
		byte const *magic = unit ? shadowrun_magic_tag(unit, 2) : NULL;
		byte const *level = magic ? shadowrun_magic_level(magic, SUMMON_LEVELS) : NULL;
		long held = level && unit->unit.actor_index == NONE ? shadowrun_magic_long(level, SHADOWRUN_MAGIC_LEVEL_HELD) : 0;
		long index;

		for (index = 0; index < MAXIMUM_SHADOWRUN_SUMMONS; index++)
		{
			long actor_index = abilities->summon_actor_indices[index];

			/* (0: a slot never set up, its memory zero) */
			if (actor_index == NONE || actor_index == 0)
				continue;
			if (actor_try_and_get(actor_index))
				actor_kill(actor_index, TRUE, FALSE);
			abilities->essence_held -= held;
			abilities->summon_actor_indices[index] = NONE;
			shadowrun_mode_log("summon elemental: actor %08lX killed for the new round, %ld essence back",
				(unsigned long)actor_index, held);
		}
	}
	/* port: and every caster's creature still about, living or dead, gone
	(HCH found the executables' summoned Elites lasting through rounds: a
	caster's list is its current unit's, so a respawned caster's earlier
	summons, the raised dead and their bodies stayed) */
	{
		long creature;

		for (creature = 0; creature < MAXIMUM_SHADOWRUN_CREATURES; creature++)
		{
			long object_index = shadowrun_creatures[creature].object_index;
			struct unit_datum *unit = object_index != NONE ? (struct unit_datum *)object_try_and_get(object_index) : NULL;

			shadowrun_creatures[creature].object_index = NONE;
			if (!unit)
				continue;
			if (unit->unit.actor_index != NONE && actor_try_and_get(unit->unit.actor_index))
				actor_kill(unit->unit.actor_index, TRUE, FALSE);
			object_delete(object_index);
			shadowrun_mode_log("creatures: unit %08lX (%s) removed for the new round", (unsigned long)object_index,
				shadowrun_creatures[creature].raised ? "raised" : "summoned");
		}
	}
	for (absolute_index = 0; absolute_index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; absolute_index++)
	{
		long index;

		for (index = 0; index < MAXIMUM_SHADOWRUN_ZOMBIES; index++)
			shadowrun_units[absolute_index].zombie_actor_indices[index] = NONE;
	}
}

boolean shadowrun_abilities_spell_scenery(
	long index,
	struct shadowrun_spell_scenery *scenery)
{
	long object_index = VALID_INDEX(index, MAXIMUM_SHADOWRUN_SPELL_SCENERY) ?
		shadowrun_spell_scenery[index].object_index : NONE;
	struct object_datum *object = object_index != NONE && object_index != 0 ? object_try_and_get(object_index) : NULL;

	/* (a place whose object is gone, destroyed or deleted: none there,
	and free) */
	if (!object || object->definition_index != shadowrun_spell_scenery[index].definition_index ||
		TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		if (VALID_INDEX(index, MAXIMUM_SHADOWRUN_SPELL_SCENERY))
			shadowrun_spell_scenery[index].object_index = NONE;
		return FALSE;
	}
	scenery->definition_index = object->definition_index;
	scenery->position = object->object.position;
	scenery->forward_i = object->object.forward.i;
	scenery->forward_j = object->object.forward.j;
	scenery->scale = object->object.scale;
	return TRUE;
}

/* cache_files.c's */
boolean tag_index_is_group(long tag_index, long group_tag);

void shadowrun_abilities_network_set_spell_scenery(
	long index,
	struct shadowrun_spell_scenery const *scenery)
{
	long object_index;
	struct object_datum *object;

	if (!VALID_INDEX(index, MAXIMUM_SHADOWRUN_SPELL_SCENERY) || !shadowrun_network_client())
		return;
	object_index = shadowrun_spell_scenery[index].object_index;
	object = object_index != NONE && object_index != 0 ? object_try_and_get(object_index) : NULL;
	if (object && (!scenery || object->definition_index != scenery->definition_index))
	{
		object_delete(object_index);
		object = NULL;
	}
	if (!scenery || scenery->definition_index == NONE ||
		!tag_index_is_group(scenery->definition_index, 0x7363656E /* 'scen' */) ||
		!(fabs(scenery->position.x) < 100000.0 && fabs(scenery->position.y) < 100000.0 &&
			fabs(scenery->position.z) < 100000.0 && scenery->scale > 0.0f && scenery->scale < 100.0f))
	{
		shadowrun_spell_scenery[index].object_index = NONE;
		return;
	}
	/* (made again when its copy is gone and the host's stands) */
	if (!object)
	{
		struct object_placement_data placement;

		object_placement_data_new(&placement, scenery->definition_index, NONE);
		placement.position = scenery->position;
		placement.forward.i = scenery->forward_i;
		placement.forward.j = scenery->forward_j;
		placement.forward.k = 0.0f;
		if (normalize3d(&placement.forward) == 0.0f)
			placement.forward = *global_forward3d;
		placement.up = *global_up3d;
		object_index = object_new(&placement);
		shadowrun_spell_scenery[index].object_index = object_index;
		shadowrun_spell_scenery[index].definition_index = scenery->definition_index;
		if (object_index == NONE)
			return;
		object = object_get(object_index);
	}
	if (distance_squared3d(&object->object.position, &scenery->position) > 0.0001f)
		object_set_position(object_index, &scenery->position, NULL, NULL);
	object->object.scale = scenery->scale;
}

/* (a test plan's heads:<ticks>) each player's unit's race head: how far,
across the ground, from its unit's head marker and from its unit, the
most of each over the ticks, logged at the end */
void shadowrun_abilities_test_heads(
	boolean report)
{
	static real most_marker[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static real most_body[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static long samples[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static long missing[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long index;

	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct shadowrun_unit_abilities *abilities = &shadowrun_units[index];
		struct unit_datum *unit = abilities->unit_index != NONE && abilities->unit_index != 0 ?
			(struct unit_datum *)object_try_and_get(abilities->unit_index) : NULL;
		struct object_datum *head = unit && abilities->head_index != NONE && abilities->head_index != 0 ?
			object_try_and_get(abilities->head_index) : NULL;
		struct object_marker marker;
		real_point3d origin;

		if (report)
		{
			if (samples[index] || missing[index])
			{
				shadowrun_mode_log("test: heads: player %ld's head: at most %.3f from its marker, %.3f from its body "
					"(%ld ticks, %ld with none)", index, most_marker[index], most_body[index], samples[index], missing[index]);
			}
			most_marker[index] = most_body[index] = 0.0f;
			samples[index] = missing[index] = 0;
			continue;
		}
		if (!unit || unit->object.type != _object_type_biped || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
			unit->unit.player_index == NONE || !shadowrun_unit_level(unit) ||
			*(long const *)(shadowrun_unit_level(unit) + 0x110) == NONE)
		{
			continue;
		}
		if (!head)
		{
			missing[index]++;
			continue;
		}
		samples[index]++;
		object_get_origin(abilities->head_index, &origin);
		most_body[index] = MAX(most_body[index], (real)sqrt(
			(origin.x - unit->object.position.x) * (origin.x - unit->object.position.x) +
			(origin.y - unit->object.position.y) * (origin.y - unit->object.position.y)));
		if (object_get_marker_by_name(abilities->unit_index, "head", &marker, 1) > 0)
		{
			most_marker[index] = MAX(most_marker[index], (real)sqrt(
				(origin.x - marker.matrix.position.x) * (origin.x - marker.matrix.position.x) +
				(origin.y - marker.matrix.position.y) * (origin.y - marker.matrix.position.y)));
		}
	}
}

void shadowrun_abilities_reset(
	void)
{
	long creature;

	for (creature = 0; creature < MAXIMUM_SHADOWRUN_CREATURES; creature++)
		shadowrun_creatures[creature].object_index = NONE;
	for (creature = 0; creature < MAXIMUM_SHADOWRUN_SPELL_SCENERY; creature++)
		shadowrun_spell_scenery[creature].object_index = NONE;
	shadowrun_drop_count = 0;
	shadowrun_difficulty.started = FALSE;
	csmemset(shadowrun_player_races, 0, sizeof(shadowrun_player_races));
	for (creature = 0; creature < MAXIMUM_SHADOWRUN_CLIMBERS; creature++)
		shadowrun_climbers[creature].object_index = NONE;
	for (creature = 0; creature < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; creature++)
	{
		long target;

		shadowrun_vision[creature].viewer_player_index = NONE;
		for (target = 0; target < MAXIMUM_SHADOWRUN_VISION_TARGETS; target++)
			shadowrun_vision[creature].target_units[target] = NONE;
		for (target = 0; target < MAXIMUM_SHADOWRUN_SUMMONS; target++)
			shadowrun_vision[creature].summon_units[target] = NONE;
	}
	csmemset(shadowrun_units, 0, sizeof(shadowrun_units));
	csmemset(shadowrun_actor_casters, 0, sizeof(shadowrun_actor_casters));
	for (creature = 0; creature < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; creature++)
	{
		csmemset(&shadowrun_kept_items[creature], 0, sizeof(shadowrun_kept_items[creature]));
		shadowrun_kept_items[creature].player_index = NONE;
	}
	shadowrun_enemies_reset();
}

long shadowrun_abilities_count(
	long player_index,
	long ability)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities && VALID_INDEX(ability, NUMBER_OF_SHADOWRUN_ABILITIES) ? abilities->charges[ability] : 0;
}

long shadowrun_abilities_selected(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities ? abilities->selected_slot : 0;
}

/* its 0x15D050: the first ability it has after the selected one; else the
grenade when it has any grenade; else the first it has up to the selected
one; else none (0) */
long shadowrun_abilities_next(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);
	struct player_datum *player;
	long slot;
	short grenade;

	if (!abilities)
		return 0;
	for (slot = abilities->selected_slot; slot < NUMBER_OF_SHADOWRUN_ABILITIES; slot++)
	{
		if (abilities->charges[slot] > 0)
			return slot + 1;
	}
	player = player_get(player_index);
	for (grenade = 0; grenade < NUMBER_OF_UNIT_GRENADE_TYPES; grenade++)
	{
		if (unit_get_grenade_count(player->unit_index, grenade) > 0)
			return 0;
	}
	if (mcc_grenades_get(player->unit_index, SHADOWRUN_ANTIMAGIC_GRENADE_TYPE) > 0)
		return 0;
	for (slot = 0; slot <= abilities->selected_slot && slot < NUMBER_OF_SHADOWRUN_ABILITIES; slot++)
	{
		if (abilities->charges[slot] > 0)
			return slot + 1;
	}
	return 0;
}

void shadowrun_abilities_select(
	long player_index,
	long slot)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (abilities && slot >= 0 && slot <= NUMBER_OF_SHADOWRUN_ABILITIES &&
		(slot == 0 || abilities->charges[slot - 1] > 0))
	{
		abilities->selected_slot = slot;
	}
}

long shadowrun_abilities_tech_level(
	long player_index,
	long tech)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities && VALID_INDEX(tech, NUMBER_OF_SHADOWRUN_TECH) ? abilities->tech[tech] : 0;
}

/* a tech owned and not turned off from its slot */
boolean shadowrun_abilities_tech_on(
	long player_index,
	long tech)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	return abilities && VALID_INDEX(tech, NUMBER_OF_SHADOWRUN_TECH) && abilities->tech[tech] > 0 &&
		!TEST_FLAG(abilities->tech_off, tech);
}

/* Smartlink (2004's: its add 0x15EBA0 sets the unit's 0x72D, and its
weapon data lookup 0x1642D0 then gives the weapon's smart weapon data, the
srwd's 0x50C, for its own): the spread, the srwd's 0x120 (0x124 the same
in every tag), as the smart one's over the weapon's own: half for the rifle
and pistol, three quarters for the shotgun. The R6 maps carry the smart
data too; the 2005 build's missionlet has none (its Smartlink is the laser
sight, t1ed 0x29C, not here). Its other changes (0x104 3 to 4, 0x184 4 to
5, 0x188 25 to 15) feed fields not ported */
real shadowrun_abilities_weapon_error_scale(
	long player_index,
	long weapon_index)
{
	static long logged_weapon = NONE;
	byte const *weapon_definition;
	byte const *data;
	byte const *smart;
	long data_index, smart_index;
	real scale;

	if (!shadowrun_abilities_tech_on(player_index, SHADOWRUN_TECH_SMARTLINK))
		return 1.0f;
	weapon_definition = (byte const *)object_definition_get(object_get(weapon_index)->definition_index);
	data_index = *(unsigned long const *)(weapon_definition + 0x364) == 0x73727764 /* 'srwd' */ ?
		*(long const *)(weapon_definition + 0x364 + 0xC) : NONE;
	data = data_index != NONE ? (byte const *)tag_get(0x73727764, data_index) : NULL;
	smart_index = data && *(unsigned long const *)(data + 0x50C) == 0x73727764 ? *(long const *)(data + 0x50C + 0xC) : NONE;
	smart = smart_index != NONE ? (byte const *)tag_get(0x73727764, smart_index) : NULL;
	if (!smart || *(real const *)(data + 0x120) <= 0.0f)
		return 1.0f;
	scale = PIN(*(real const *)(smart + 0x120) / *(real const *)(data + 0x120), 0.0f, 1.0f);
	if (logged_weapon != weapon_index)
	{
		logged_weapon = weapon_index;
		shadowrun_mode_log("smartlink: player %08lX's %s fires with %s's spread (%.2f of its own)",
			(unsigned long)player_index, tag_get_name(object_get(weapon_index)->definition_index),
			tag_get_name(smart_index), scale);
	}
	return scale;
}

/* a tech's slot pressed (the 2005 build's slots take tech too, its
0x948F0 with the slot's kind byte): Grapple fires (shadowrun_grapple.c);
the rest turn on and off, as its Smartlink toggle (0x16ECC0) does */
void shadowrun_abilities_use_tech(
	long player_index,
	long tech)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (!abilities || !VALID_INDEX(tech, NUMBER_OF_SHADOWRUN_TECH) || abilities->tech[tech] <= 0)
		return;
	if (tech == SHADOWRUN_TECH_GRAPPLE)
	{
		void shadowrun_grapple_request(long unit_index);

		if (abilities->unit_index != NONE)
			shadowrun_grapple_request(abilities->unit_index);
		return;
	}
	SET_FLAG(abilities->tech_off, tech, !TEST_FLAG(abilities->tech_off, tech));
	shadowrun_mode_log("player %08lX turned %s %s", (unsigned long)player_index, shadowrun_abilities_tech_name(tech),
		TEST_FLAG(abilities->tech_off, tech) ? "off" : "on");
}

/* a tech's name, as its buy menu has it */
char const *shadowrun_abilities_tech_name(
	long tech)
{
	switch (tech)
	{
	case SHADOWRUN_TECH_ENHANCED_VISION: return "Enhanced Vision";
	case SHADOWRUN_TECH_SMARTLINK: return "Smartlink";
	case SHADOWRUN_TECH_GECKO: return "Gecko";
	case SHADOWRUN_TECH_GRAPPLE: return "Grapple";
	case SHADOWRUN_TECH_GLIDER: return "Glider";
	case SHADOWRUN_TECH_ZOOM: return "Zoom";
	case SHADOWRUN_TECH_HOLOGRAM: return "Hologram";
	case SHADOWRUN_TECH_HEARING: return "Hearing";
	}
	return "Tech";
}

boolean shadowrun_abilities_give(
	long player_index,
	long ability)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (!abilities || !VALID_INDEX(ability, NUMBER_OF_SHADOWRUN_ABILITIES) || abilities->charges[ability] == 1)
		return FALSE;
	abilities->charges[ability] = 1;
	shadowrun_mode_log("player %08lX has %s", (unsigned long)player_index, shadowrun_abilities_slot_name(ability + 1));
	return TRUE;
}

void shadowrun_abilities_give_tech(
	long player_index,
	long tech,
	boolean add)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (!abilities || !VALID_INDEX(tech, NUMBER_OF_SHADOWRUN_TECH))
		return;
	abilities->tech[tech] = MAX(abilities->tech[tech] + (add ? 1 : -1), 0);
	shadowrun_mode_log("player %08lX tech %ld at level %ld (holds %ld essence)", (unsigned long)player_index, tech,
		abilities->tech[tech], abilities->unit_index != NONE ? shadowrun_tech_essence(unit_get(abilities->unit_index), tech) : 0);
}

long shadowrun_abilities_antimagic_grenades(
	long player_index)
{
	struct player_datum *player = shadowrun_mode_active() && player_index != NONE ? player_try_and_get(player_index) : NULL;

	return player && player->unit_index != NONE ? mcc_grenades_get(player->unit_index, SHADOWRUN_ANTIMAGIC_GRENADE_TYPE) : 0;
}

/* (its third grenade type, thrown and picked up as Halo's two through the
port's extra grenade types, mcc_grenades.c) */
void shadowrun_abilities_add_antimagic_grenade(
	long player_index)
{
	struct player_datum *player = shadowrun_mode_active() && player_index != NONE ? player_try_and_get(player_index) : NULL;
	short count;

	if (!player || player->unit_index == NONE)
		return;
	count = mcc_grenades_get(player->unit_index, SHADOWRUN_ANTIMAGIC_GRENADE_TYPE);
	if (count < 2)
		mcc_grenades_set(player->unit_index, SHADOWRUN_ANTIMAGIC_GRENADE_TYPE, (short)(count + 1));
}

void shadowrun_abilities_request_cast(
	long player_index)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);

	if (abilities)
		abilities->cast_requested = TRUE;
}

boolean shadowrun_abilities_essence(
	long player_index,
	real *essence,
	long *maximum)
{
	struct shadowrun_unit_abilities *abilities = shadowrun_player_abilities(player_index);
	byte const *level;

	if (!abilities)
		return FALSE;
	level = shadowrun_unit_level(unit_get(abilities->unit_index));
	*essence = abilities->essence;
	*maximum = level ? *(long const *)(level + SHADOWRUN_LEVEL_ESSENCE_MAXIMUM) : 0;
	return TRUE;
}

char const *shadowrun_abilities_slot_name(
	long slot)
{
	static char const *const names[NUMBER_OF_SHADOWRUN_ABILITIES + 1] =
	{
		"Grenade", "Teleport", "Gust", "Tree of Life", "Resurrection", "Strangle", "Summon Elemental",
		"Spirit Animal", "Pillar of Salt", "Ghost", "magic_unused2", "magic_unused3", "magic_unused4",
		"magic_unused5", "magic_unused6", "magic_unused7", "magic_unused8", "magic_unused9", "magic_unused10",
	};

	/* (the 2005 build's list, 0x2A5C00, calls Ghost "Smoke") */
	if (slot == SHADOWRUN_MAGIC_GHOST && shadowrun_mode_open_map_2005())
		return "Smoke";
	return slot >= 0 && slot <= NUMBER_OF_SHADOWRUN_ABILITIES ? names[slot] : "";
}

/* the unit's tech tag (1 t1ed, 2 t2ed: the srud's 0x130 and 0x140; its
0x157120, 0x157180), NULL without one */
static byte const *shadowrun_tech_tag(
	struct unit_datum *unit,
	long which)
{
	static unsigned long const groups[2] = { 0x74316564 /* 't1ed' */, 0x74326564 /* 't2ed' */ };
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;
	long tech_index;

	if (unit->object.type != _object_type_biped || which < 1 || which > 2)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	if (unit_data_index == NONE)
		return NULL;
	unit_data = (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index);
	tech_index = unit_data ? *(long const *)(unit_data + 0x13C + (which - 1) * 0x10) : NONE;
	return tech_index != NONE ? (byte const *)tag_get(groups[which - 1], tech_index) : NULL;
}

/* the essence a tech holds while the unit has it (its 0x157390: the
tech's level block's element at the unit's level, 0 here, its 0x100;
below 0 it gives essence back) */
static long shadowrun_tech_essence(
	struct unit_datum *unit,
	long tech)
{
	/* (its tech numbers to their tag and level block) */
	static struct { long tech; long which; long levels; } const techs[] =
	{
		{ 1, 1, 0x188 },    /* Enhanced Vision */
		{ 2, 1, 0x290 },    /* Smartlink */
		{ 4, 2, 0x88 },     /* Gecko */
		{ 6, 2, 0x298 },    /* Glider */
		{ 11, 1, 0x484 },   /* Zoom */
		{ 12, 1, 0x584 },   /* Hologram */
		{ 13, 2, 0x484 },   /* Hearing */
		{ 14, 2, 0x604 },
	};
	long entry;

	for (entry = 0; entry < (long)NUMBEROF(techs); entry++)
	{
		byte const *tag;
		byte const *level;

		if (techs[entry].tech != tech)
			continue;
		tag = shadowrun_tech_tag(unit, techs[entry].which);
		level = tag ? shadowrun_magic_level(tag, techs[entry].levels) : NULL;
		return level ? *(long const *)(level + SHADOWRUN_MAGIC_LEVEL_ESSENCE) : 0;
	}
	return 0;
}

/* what the unit's tech holds (its 0xA6C, added at a tech's purchase by its
0x15CDC0 and taken off at its removal by 0x15CE10, unless the srud
level's (0x156F10) 0xFC has its bit 1): kept as the sum of what it owns */
static long shadowrun_tech_held(
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	byte const *level = shadowrun_unit_level(unit);
	long tech;
	long held = 0;

	if (level && TEST_FLAG(*(level + 0xFC), 1))
		return 0;
	for (tech = 0; tech < NUMBER_OF_SHADOWRUN_TECH; tech++)
	{
		if (abilities->tech[tech] > 0)
			held += shadowrun_tech_essence(unit, tech);
	}
	return held;
}

/* Gecko may climb (its 0x151680): the biped's unit has the Gecko (its
biped's 0xADF, set by its 0x151740 at the purchase), unless it holds the
artifact (its 0xD3000) and the t2ed's 0x94 is off */
static boolean shadowrun_gecko_allowed(
	long biped_index)
{
	struct unit_datum *unit = unit_get(biped_index);
	struct shadowrun_unit_abilities *abilities;
	long weapon_index;

	if (unit->unit.player_index == NONE)
		return FALSE;
	abilities = shadowrun_unit_abilities_get(biped_index, unit->unit.player_index);
	if (!abilities || abilities->tech[SHADOWRUN_TECH_GECKO] <= 0 || TEST_FLAG(abilities->tech_off, SHADOWRUN_TECH_GECKO))
		return FALSE;
	weapon_index = unit->unit.current_weapon_index != NONE ?
		unit_inventory_get_weapon(biped_index, unit->unit.current_weapon_index) : NONE;
	if (weapon_index != NONE && weapon_is_flag(weapon_index))
	{
		byte const *tech2 = shadowrun_tech_tag(unit, 2);

		if (!tech2 || !*(tech2 + SHADOWRUN_GECKO_WITH_ARTIFACT))
			return FALSE;
	}
	return TRUE;
}

void shadowrun_abilities_biped_physics(
	long biped_index,
	boolean airborne,
	boolean *climbs)
{
	struct shadowrun_climber *climber;

	if (!shadowrun_mode_active() || !(climber = shadowrun_climber_get(biped_index)))
		return;
	/* (its 0x152AC9: Gecko climbs where it may; then a stun takes it
	away, or 16 ticks standing on ground of no material start one of 60) */
	if (shadowrun_gecko_allowed(biped_index) && climber->may_climb)
		*climbs = TRUE;
	if (climber->stun_ticks < 1)
	{
		if (!airborne && climber->no_material)
		{
			if (climber->standing_ticks < 16)
			{
				climber->standing_ticks++;
			}
			else
			{
				*climbs = FALSE;
				climber->stun_ticks = 60;
			}
		}
		else
		{
			climber->standing_ticks = 0;
		}
	}
	else
	{
		*climbs = FALSE;
		climber->stun_ticks--;
	}
	if (*climbs != climber->climbing && unit_get(biped_index)->unit.player_index != NONE)
	{
		struct object_datum *object = object_get(biped_index);

		shadowrun_mode_log("gecko: unit %08lX %s climbing at (%.2f %.2f %.2f)%s", (unsigned long)biped_index,
			*climbs ? "starts" : "stops", object->object.position.x, object->object.position.y,
			object->object.position.z, climber->stun_ticks > 0 ? " (stunned)" : "");
	}
	climber->climbing = *climbs;
}

void shadowrun_abilities_biped_physics_done(
	long biped_index,
	real last_ground_k,
	boolean airborne,
	long no_material)
{
	struct shadowrun_climber *climber;

	if (!shadowrun_mode_active() || !(climber = shadowrun_climber_get(biped_index)))
		return;
	if (no_material != NONE)
		climber->no_material = no_material != 0;
	/* (its 0x154151: Gecko may climb next tick when the ground it stood on
	before this tick was steep (its normal's up at most 0.707) or it was
	in the air; on a ceiling (below -0.707) it falls off, stunned for 15) */
	climber->may_climb = last_ground_k <= SHADOWRUN_STEEP_GROUND_K || airborne;
	if (climber->may_climb && last_ground_k < -SHADOWRUN_STEEP_GROUND_K)
	{
		climber->may_climb = FALSE;
		climber->stun_ticks = 15;
	}
}

boolean shadowrun_abilities_biped_jump(
	long biped_index,
	real_plane3d const *ground_plane,
	real_vector3d *up)
{
	struct shadowrun_climber *climber;

	/* (its jump 0x1528A0, with its 0x151700: from steep ground the jump is
	along the ground's normal, off the wall, and climbing stops for 15) */
	if (!shadowrun_mode_active() || ground_plane->n.k > SHADOWRUN_STEEP_GROUND_K)
		return FALSE;
	if ((climber = shadowrun_climber_get(biped_index)) != NULL)
		climber->stun_ticks = 15;
	*up = ground_plane->n;
	return TRUE;
}

/* its race applied to a unit (its 0x1740D0): its size (the race's 0x100)
and its health's most (0x128, a real; a unit without its own, 0x1B8); its
essence's most and rate follow its race's level (shadowrun_unit_level).
Its head, heal and the troll's rage each tick: shadowrun_race_update */
static void shadowrun_race_apply(
	long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? (struct unit_datum *)object_try_and_get(unit_index) : NULL;
	byte const *race;

	if (!unit || unit->object.type != _object_type_biped)
		return;
	race = shadowrun_unit_level(unit);
	if (!race)
		return;
	if (*(real const *)(race + 0x100) > 0.0f)
		unit->object.scale = *(real const *)(race + 0x100);
	if (*(real const *)(race + 0x128) > 0.0f)
		unit->object.maximum_body_vitality = *(real const *)(race + 0x128);
}

/* the dwarf's antimagic field (its 0x1724D0): see shadowrun_race_update */
static void shadowrun_antimagic_field_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities,
	byte const *race)
{
	real radius = *(real const *)(race + 0x320);
	struct tag_block const *drains = (struct tag_block const *)(race + 0x35C);
	long effect = *(long const *)(race + 0x31C);
	byte const *level = race;
	real maximum = (real)*(long const *)(level + SHADOWRUN_LEVEL_ESSENCE_MAXIMUM);
	boolean once_a_second = game_time_get() % TICKS_PER_SECOND == 0;
	long index;

	if (radius <= 0.0f)
		return;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct shadowrun_unit_abilities *other = &shadowrun_units[index];

		if (other == abilities || other->unit_index == NONE)
			continue;
		/* (its end to the other's magic in the field, 0x172350: its
		creatures within three quarters of the radius killed, its tree
		taken; FASA's shrinks the tree by its own rate, here at once) */
		{
			long creature;

			for (creature = 0; creature < MAXIMUM_SHADOWRUN_SUMMONS + MAXIMUM_SHADOWRUN_ZOMBIES; creature++)
			{
				long actor_index = creature < MAXIMUM_SHADOWRUN_SUMMONS ? other->summon_actor_indices[creature] :
					other->zombie_actor_indices[creature - MAXIMUM_SHADOWRUN_SUMMONS];
				long creature_unit = actor_index != NONE ? shadowrun_actor_living_unit(actor_index) : NONE;

				if (creature_unit != NONE && distance_squared3d(&object_get(creature_unit)->object.bounding_sphere_center,
					&unit->object.bounding_sphere_center) <= 0.5625f * radius * radius)
				{
					unit_kill(creature_unit);
					shadowrun_mode_log("antimagic: dwarf %08lX ends unit %08lX's creature %08lX", (unsigned long)unit_index,
						(unsigned long)other->unit_index, (unsigned long)creature_unit);
				}
			}
			if (other->tree_index != NONE && object_try_and_get(other->tree_index) &&
				distance_squared3d(&object_get(other->tree_index)->object.bounding_sphere_center,
					&unit->object.bounding_sphere_center) <= radius * radius)
			{
				object_delete(other->tree_index);
				other->tree_index = NONE;
				shadowrun_mode_log("antimagic: dwarf %08lX ends unit %08lX's tree", (unsigned long)unit_index,
					(unsigned long)other->unit_index);
			}
		}
	}
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct shadowrun_unit_abilities *other = &shadowrun_units[index];
		struct unit_datum *other_unit;
		byte const *drain_element;
		real drain;

		if (other == abilities || other->unit_index == NONE || other->unit_index == 0 ||
			!(other_unit = (struct unit_datum *)object_try_and_get(other->unit_index)) ||
			other_unit->object.type != _object_type_biped ||
			TEST_FLAG(other_unit->object.damage_flags, _object_dead_bit) || other->essence <= 0.0f)
		{
			continue;
		}
		if (distance_squared3d(&other_unit->object.bounding_sphere_center, &unit->object.bounding_sphere_center) >
			radius * radius)
		{
			continue;
		}
		drain_element = shadowrun_block_element(drains, shadowrun_player_race(other_unit->unit.player_index), 0x200);
		drain = drain_element ? *(real const *)(drain_element + 0x100) / (real)TICKS_PER_SECOND : 0.0f;
		if (drain <= 0.0f)
			continue;
		drain = MIN(drain, other->essence);
		other->essence -= drain;
		other->essence_ticks = 0;
		abilities->essence = MIN(abilities->essence + drain, maximum);
		if (once_a_second)
		{
			if (effect != NONE)
				effect_new_from_object(effect, other->unit_index, other->unit_index, NONE, 0.0f, 0.0f, NULL, NULL);
			shadowrun_mode_log("antimagic: dwarf %08lX drains unit %08lX (%.1f essence left; the dwarf %.1f)",
				(unsigned long)unit_index, (unsigned long)other->unit_index, other->essence, abilities->essence);
		}
	}
}

/* its race's head (the 2005 build's 0x1740D0 to 0x16C670): made and kept
on the unit's head marker, on the host and, from the race in its host's
state, on a network client (the head is scenery, which the netcode does
not send) */
static void shadowrun_race_head_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	byte const *race = shadowrun_unit_level(unit);
	long head_definition = race ? *(long const *)(race + 0x110) : NONE;
	boolean dead = TEST_FLAG(unit->object.damage_flags, _object_dead_bit);

	if (!race)
		return;
	/* (made again when its race changes, when it is gone, and, a head
	not made (no room for it), every half second until it is) */
	if (abilities->head_definition != head_definition + 1 ||
		(abilities->head_index != NONE && !object_try_and_get(abilities->head_index)) ||
		(abilities->head_index == NONE && head_definition != NONE && !dead && game_time_get() % 15 == 0))
	{
		if (abilities->head_index != NONE && object_try_and_get(abilities->head_index))
			object_delete(abilities->head_index);
		abilities->head_index = NONE;
		abilities->head_definition = head_definition + 1;
		if (head_definition != NONE && !dead)
		{
			struct object_placement_data data;

			object_placement_data_new(&data, head_definition, unit_index);
			data.position = unit->object.position;
			abilities->head_index = object_new(&data);
			if (abilities->head_index != NONE)
			{
				struct object_marker marker;
				short markers = object_get_marker_by_name(unit_index, "head", &marker, 1);

				object_attach_to_marker(unit_index, "head", abilities->head_index, "");
				shadowrun_mode_log("race: unit %08lX's %s head %08lX (%d head markers, at %.2f %.2f %.2f; the unit at %.2f %.2f %.2f)",
					(unsigned long)unit_index,
					shadowrun_abilities_race_name(shadowrun_player_race(unit->unit.player_index)),
					(unsigned long)abilities->head_index, (int)markers,
					marker.matrix.position.x, marker.matrix.position.y, marker.matrix.position.z,
					unit->object.position.x, unit->object.position.y, unit->object.position.z);
			}
		}
	}
}

/* its race each tick (the 2005 build's unit_update_sr 0x17DF10, at its
0x17E4CF), from the race's flags (0xFC):
- its head (0x1740D0 to 0x16C670): the race's scenery (0x104, its index
  0x110) made and kept on the unit (FASA's sets the scenery's 0x1B4 to
  the unit and its flag 0x4000000; here it rides the unit's head marker);
- 1, the heal (0x170580): hurt (and, with 0x16C over 0.01, under that
  much health), each second the race's essence 0x14C spent for its 0x120
  health, with its effect (0x13C, index 0x148). The 2005 human (4 health a
  second for no essence) and elf (5 for 0.4) have it; the 2004 data has
  it for the elf only. Not here: its delay after a hit (0x7A0), its sound
  (0x11A) and damage (0x12C);
- 4, the troll's rage (0x170180, the damage side 0x1663D0 from the
  damage 0x109520): its last 15 ticks' damage over 0x200 adds this tick's
  to the rage (each spent as essence times 0x224 when that is over 0),
  held a while (0x218 ticks here; FASA's a random count), then less by
  0x214 a tick; its size grows from 0x100 to 0x228 with the rage's root,
  0x22C a second. Not here: its colors and the 0x204..0x220 pairs it
  also blends by the rage;
- 8, the dwarf's antimagic field (0x1724D0, 0x172350): each unit within
  its radius (0x320) with essence loses its race's drain a second (the
  block at 0x35C, 0x200 each, its 0x100: 5 a human's, troll's and elf's,
  none a dwarf's), which the dwarf takes (0x16C9B0) up to its most; its
  effect (0x310, index 0x31C) on each such unit, once a second. Its end to magic in the field (0x172350): the others' creatures within three
  quarters of the radius killed, their trees taken (FASA's shrinks them by
  the field's rate first, flags 1 and 2 of an object's 0x1B0) */
static void shadowrun_race_update(
	long unit_index,
	struct unit_datum *unit,
	struct shadowrun_unit_abilities *abilities)
{
	byte const *race = shadowrun_unit_level(unit);
	unsigned long flags = race ? *(unsigned long const *)(race + 0xFC) : 0;
	boolean dead = TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
	real vitality = unit->object.body_vitality + unit->object.shield_vitality;

	if (!race)
		return;
	/* (its head) */
	shadowrun_race_head_update(unit_index, unit, abilities);
	if (dead)
	{
		abilities->last_vitality = -1.0f;
		return;
	}
	/* (the heal) */
	if (TEST_FLAG(flags, 0) && unit->object.body_vitality < 1.0f &&
		(*(real const *)(race + 0x16C) <= 0.01f || unit->object.body_vitality < *(real const *)(race + 0x16C)))
	{
		if (abilities->heal_ticks == 0 && shadowrun_essence_spend(abilities, *(real const *)(race + 0x14C)))
		{
			long effect = *(long const *)(race + 0x148);

			if (unit->object.maximum_body_vitality > 0.0f)
			{
				unit->object.body_vitality = PIN(unit->object.body_vitality +
					*(real const *)(race + 0x120) / unit->object.maximum_body_vitality, 0.0f, 1.0f);
			}
			if (effect != NONE)
				effect_new_from_object(effect, unit_index, unit_index, NONE, 0.0f, 0.0f, NULL, NULL);
			/* (logged once it is whole: a heal a second filled the log) */
			if (unit->object.body_vitality >= 1.0f)
				shadowrun_mode_log("race: %s %08lX healed to %.2f (essence %.1f)",
					shadowrun_abilities_race_name(shadowrun_player_race(unit->unit.player_index)),
					(unsigned long)unit_index, unit->object.body_vitality, abilities->essence);
		}
		abilities->heal_ticks = abilities->heal_ticks == 0 ? TICKS_PER_SECOND : abilities->heal_ticks - 1;
	}
	/* (the troll's rage) */
	if (TEST_FLAG(flags, 2))
	{
		real damage = abilities->last_vitality >= 0.0f ? MAX(abilities->last_vitality - vitality, 0.0f) : 0.0f;
		real sum = 0.0f;
		real scale;
		real rise;
		long slot;

		abilities->rage_damage[abilities->rage_slot] = PIN(abilities->rage_damage[abilities->rage_slot] + damage, 0.0f, 1.0f);
		for (slot = 0; slot < (long)NUMBEROF(abilities->rage_damage); slot++)
			sum += abilities->rage_damage[slot];
		if (damage > 0.0f && sum > *(real const *)(race + 0x200))
			abilities->rage_hold = (long)*(real const *)(race + 0x218);
		if (sum > *(real const *)(race + 0x200))
		{
			rise = abilities->rage_damage[abilities->rage_slot];
			if (*(real const *)(race + 0x224) <= 0.0f ||
				shadowrun_essence_spend(abilities, rise * *(real const *)(race + 0x224)))
			{
				abilities->rage += rise;
			}
		}
		if (abilities->rage_hold > 0)
			abilities->rage_hold--;
		else
			abilities->rage -= *(real const *)(race + 0x214);
		abilities->rage = PIN(abilities->rage, 0.0f, 1.0f);
		scale = *(real const *)(race + 0x100) + (*(real const *)(race + 0x228) - *(real const *)(race + 0x100)) *
			(real)sqrt(abilities->rage);
		rise = *(real const *)(race + 0x22C) / (real)TICKS_PER_SECOND;
		if (unit->object.scale < scale)
			unit->object.scale = MIN(unit->object.scale + rise, scale);
		else if (unit->object.scale > scale)
			unit->object.scale = MAX(unit->object.scale - rise, scale);
		abilities->rage_slot = (abilities->rage_slot + 1) % (long)NUMBEROF(abilities->rage_damage);
		abilities->rage_damage[abilities->rage_slot] = 0.0f;
		{
			static long logged_ticks = 0;

			if (abilities->rage > 0.0f && ++logged_ticks % 30 == 1)
				shadowrun_mode_log("race: troll %08lX's rage %.2f, its size %.2f", (unsigned long)unit_index,
					abilities->rage, unit->object.scale);
		}
	}
	/* (the dwarf's antimagic field) */
	if (TEST_FLAG(flags, 3))
		shadowrun_antimagic_field_update(unit_index, unit, abilities, race);
	abilities->last_vitality = vitality;
}

long shadowrun_abilities_race_count(
	long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct unit_datum *unit;
	byte const *biped_definition;
	byte const *unit_data;
	long unit_data_index;
	long count;

	if (!shadowrun_mode_active() || !player || player->unit_index == NONE)
		return 0;
	unit = (struct unit_datum *)object_try_and_get(player->unit_index);
	if (!unit || unit->object.type != _object_type_biped)
		return 0;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	unit_data = unit_data_index != NONE ? (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index) : NULL;
	count = unit_data ? ((struct tag_block const *)(unit_data + SHADOWRUN_UNIT_DATA_LEVELS))->count : 0;
	/* (its menu lists the four playable: the fifth is the hologram's) */
	return MIN(count, 4);
}

char const *shadowrun_abilities_race_name(
	long race)
{
	return race >= 0 && race < (long)NUMBEROF(shadowrun_race_names) ? shadowrun_race_names[race] : "";
}

long shadowrun_abilities_race(
	long player_index)
{
	return shadowrun_player_race(player_index);
}

/* a network client: a player's race from its host's state (its size now,
its head as its unit updates; the host gives the money) */
void shadowrun_abilities_network_set_race(
	long player_index,
	long race)
{
	long absolute_index = player_index == NONE ? NONE : DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (!player || !VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ||
		race < 0 || race >= shadowrun_abilities_race_count(player_index) ||
		shadowrun_player_races[absolute_index] == race)
	{
		return;
	}
	shadowrun_player_races[absolute_index] = race;
	if (player->unit_index != NONE && object_try_and_get(player->unit_index))
		shadowrun_race_apply(player->unit_index);
	shadowrun_mode_log("network: player %08lX is a %s (the host's)", (unsigned long)player_index,
		shadowrun_abilities_race_name(race));
}

/* its race page's pick (its 0x93A90 with 0x413CF5 set): the race's money
(0x154: 1500 a human's) given once, its unit made it now */
boolean shadowrun_abilities_set_race(
	long player_index,
	long race)
{
	long absolute_index = player_index == NONE ? NONE : DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (!player || !VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ||
		race < 0 || race >= shadowrun_abilities_race_count(player_index))
	{
		return FALSE;
	}
	shadowrun_player_races[absolute_index] = race;
	shadowrun_race_apply(player->unit_index);
	{
		struct unit_datum *unit = (struct unit_datum *)object_try_and_get(player->unit_index);
		byte const *level = unit ? shadowrun_unit_level(unit) : NULL;
		long money = level ? *(long const *)(level + 0x154) : 0;

		if (money > 0 && game_engine_shadowrun_running())
			game_engine_shadowrun_set_money(player_index, game_engine_shadowrun_money(player_index) + money);
		shadowrun_mode_log("race: player %08lX is a %s (%.2f size, %ld health, %ld money)", (unsigned long)player_index,
			shadowrun_abilities_race_name(race), unit ? unit->object.scale : 0.0f,
			unit ? (long)unit->object.maximum_body_vitality : 0L, money);
	}
	return TRUE;
}

/* ---------- the prototype's unused content, from the menus

The Guide's SHADOWRUN page's EXTRAS (port/common/ui/game/guide.c): each row a
pick (left and right) and a press (A) that does what its console command
does, in a game on this machine (not a network game: a host would hand
itself things the others can't): the 2005 campaign's loadouts
(cheats_loadout), the open map's unused enemies (sr_place_ninjas), The
Artifact's recordings no script plays (shadowrun_recording) and the
palettes' items no scenario places (shadowrun_spawn). */

static struct
{
	long pick[NUMBER_OF_SHADOWRUN_EXTRAS];
	char text[96];
} shadowrun_extras;

/* the palettes' tags no scenario object uses: their count, and the
wanted one's (from 0) path */
static long shadowrun_unplaced_items(
	long wanted,
	char *path,
	long size)
{
	struct scenario *scenario = global_scenario_get();
	long set, entry, placed, count = 0;

	if (size > 0)
		path[0] = 0;
	if (!scenario)
		return 0;
	{
		/* (as shadowrun_abilities_spawn_command's list) */
		struct { struct tag_block *palette; struct tag_block *objects; long size; } const sets[] =
		{
			{ &scenario->weapon_palette, &scenario->weapons, 0x5C },
			{ &scenario->equipment_palette, &scenario->equipment, 0x28 },
			{ &scenario->scenery_palette, &scenario->scenery, 0x48 },
			{ &scenario->vehicle_palette, &scenario->vehicles, 0x78 },
			{ &scenario->biped_palette, &scenario->bipeds, 0x78 },
		};

		for (set = 0; set < (long)NUMBEROF(sets); set++)
		{
			for (entry = 0; entry < sets[set].palette->count; entry++)
			{
				struct scenario_object_palette_entry const *palette_entry = TAG_BLOCK_GET_ELEMENT(
					sets[set].palette, entry, struct scenario_object_palette_entry);
				long used = 0;

				for (placed = 0; placed < sets[set].objects->count && !used; placed++)
				{
					short const *object = (short const *)tag_block_get_element_with_size(sets[set].objects, placed,
						sets[set].size);

					used = *object == entry;
				}
				if (used || palette_entry->reference.index == NONE)
					continue;
				if (count == wanted && size > 0)
				{
					csstrncpy(path, tag_get_name(palette_entry->reference.index), size - 1);
					path[size - 1] = 0;
				}
				count++;
			}
		}
	}
	return count;
}

/* the open map's recordings */
static long shadowrun_recordings(
	void)
{
	struct scenario *scenario = global_scenario_get();

	return scenario ? scenario->recorded_animations.count : 0;
}

static char const *shadowrun_recording_name(
	long index)
{
	struct scenario *scenario = global_scenario_get();

	if (!scenario || index < 0 || index >= scenario->recorded_animations.count)
		return "";
	return TAG_BLOCK_GET_ELEMENT(&scenario->recorded_animations, index, struct recorded_animation_definition)->name;
}

/* the local players in the game (split screen) */
static long shadowrun_extras_local_players(
	void)
{
	long local, count = 0;

	for (local = 0; local < MAXIMUM_LOCAL_PLAYERS; local++)
	{
		long player_index = local_player_get_player_index((short)local);

		if (player_index != NONE && player_get(player_index)->unit_index != NONE)
			count++;
		else
			break;
	}
	return count;
}

/* a teleport pick's two local players: who goes, to whom */
static void shadowrun_extras_teleport_pair(
	long pick,
	short *from,
	short *to)
{
	long players = shadowrun_extras_local_players();
	long other = players > 1 ? pick % (players - 1) : 0;

	*from = (short)(players > 1 ? pick / (players - 1) : 0);
	*to = (short)(other >= *from ? other + 1 : other);
}

/* how many picks a row has now */
static long shadowrun_extra_choices(
	short extra)
{
	switch (extra)
	{
	case _shadowrun_extra_loadout: return shadowrun_abilities_loadout_count();
	case _shadowrun_extra_enemies: return 4;
	case _shadowrun_extra_recording: return shadowrun_recordings();
	case _shadowrun_extra_item: return shadowrun_unplaced_items(-1, NULL, 0);
	case _shadowrun_extra_teleport:
	{
		long players = shadowrun_extras_local_players();

		return players * (players - 1);
	}
	default: return 0;
	}
}

/* whether a game on this machine is under way with its first player in it */
static boolean shadowrun_extras_in_game(
	void)
{
	long player_index;

	/* (cheats: never in an online game; system link and offline are fine) */
	if (!shadowrun_mode_active() || !game_in_progress() || shadowrun_mode_online_game())
		return FALSE;
	player_index = local_player_get_player_index(0);
	return player_index != NONE && player_get(player_index)->unit_index != NONE;
}

short shadowrun_extras_count(
	void)
{
	return shadowrun_mode_active() ? NUMBER_OF_SHADOWRUN_EXTRAS : 0;
}

char const *shadowrun_extras_key(
	short extra)
{
	static char const *const keys[NUMBER_OF_SHADOWRUN_EXTRAS] =
	{
		"@sr_loadout", "@sr_enemies", "@sr_recording", "@sr_item", "@sr_teleport",
	};

	return extra >= 0 && extra < NUMBER_OF_SHADOWRUN_EXTRAS ? keys[extra] : "";
}

char const *shadowrun_extras_label(
	short extra)
{
	static char const *const labels[NUMBER_OF_SHADOWRUN_EXTRAS] =
	{
		"LOADOUT", "UNUSED ENEMIES", "RECORDING", "UNUSED ITEM", "TELEPORT PLAYER",
	};

	return extra >= 0 && extra < NUMBER_OF_SHADOWRUN_EXTRAS ? labels[extra] : "";
}

char const *shadowrun_extras_word(
	short extra)
{
	static char const *const words[NUMBER_OF_SHADOWRUN_EXTRAS] =
	{
		"GIVE", "PLACE", "PLAY", "SPAWN", "TELEPORT",
	};

	return extra >= 0 && extra < NUMBER_OF_SHADOWRUN_EXTRAS ? words[extra] : "";
}

/* why a row can't be used now, or NULL */
char const *shadowrun_extras_note(
	short extra)
{
	if (shadowrun_mode_active() && game_in_progress() && shadowrun_mode_online_game())
		return "Not in online games.";
	if (!shadowrun_extras_in_game())
		return "Start a game first.";
	if (extra == _shadowrun_extra_teleport && shadowrun_extra_choices(extra) < 1)
		return "Needs two players in split screen.";
	if (shadowrun_extra_choices(extra) < 1)
		return "None on this map.";
	return NULL;
}

void shadowrun_extras_value(
	short extra,
	char *text,
	int size)
{
	long choices;
	long pick;
	long index;

	if (size < 1)
		return;
	text[0] = 0;
	if (extra < 0 || extra >= NUMBER_OF_SHADOWRUN_EXTRAS)
		return;
	if (!shadowrun_extras_in_game())
	{
		snprintf(text, (size_t)size, "-");
		return;
	}
	choices = shadowrun_extra_choices(extra);
	if (choices < 1)
	{
		snprintf(text, (size_t)size, "NONE");
		return;
	}
	pick = shadowrun_extras.pick[extra] = PIN(shadowrun_extras.pick[extra], 0, choices - 1);
	switch (extra)
	{
	case _shadowrun_extra_loadout:
		snprintf(text, (size_t)size, "%s", shadowrun_abilities_loadout_name(pick));
		break;
	case _shadowrun_extra_enemies:
		snprintf(text, (size_t)size, "%ld", pick + 1);
		break;
	case _shadowrun_extra_recording:
		snprintf(text, (size_t)size, "%s", shadowrun_recording_name(pick));
		break;
	case _shadowrun_extra_item:
	{
		char path[256];
		char const *name;

		shadowrun_unplaced_items(pick, path, sizeof(path));
		name = strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path;
		snprintf(text, (size_t)size, "%s", name);
		break;
	}
	case _shadowrun_extra_teleport:
	{
		short from, to;

		shadowrun_extras_teleport_pair(pick, &from, &to);
		snprintf(text, (size_t)size, "PLAYER %d TO %d", from + 1, to + 1);
		break;
	}
	}
	for (index = 0; text[index]; index++)
		text[index] = (char)(text[index] >= 'a' && text[index] <= 'z' ? text[index] - 'a' + 'A' : text[index]);
}

void shadowrun_extras_step(
	short extra,
	short direction)
{
	long choices;

	if (extra < 0 || extra >= NUMBER_OF_SHADOWRUN_EXTRAS || !shadowrun_extras_in_game())
		return;
	choices = shadowrun_extra_choices(extra);
	if (choices < 1)
		return;
	shadowrun_extras.pick[extra] = (PIN(shadowrun_extras.pick[extra], 0, choices - 1) + (direction < 0 ? choices - 1 : 1)) %
		choices;
}

/* A on a row: done, and a word on it (NULL: nothing to say) */
char const *shadowrun_extras_do(
	short extra)
{
	char const *note = extra >= 0 && extra < NUMBER_OF_SHADOWRUN_EXTRAS ? shadowrun_extras_note(extra) : "";
	long pick;
	char argument[288];

	if (note)
		return note;
	pick = shadowrun_extras.pick[extra] = PIN(shadowrun_extras.pick[extra], 0, shadowrun_extra_choices(extra) - 1);
	switch (extra)
	{
	case _shadowrun_extra_loadout:
		snprintf(argument, sizeof(argument), "%ld", pick);
		return shadowrun_abilities_loadout_command(argument) ? "Given." : "Not given.";
	case _shadowrun_extra_enemies:
	{
		long placed = shadowrun_enemies_place_near_player(pick + 1);

		if (placed < 1)
			return "No room for them here.";
		snprintf(shadowrun_extras.text, sizeof(shadowrun_extras.text), "%ld placed.", placed);
		return shadowrun_extras.text;
	}
	case _shadowrun_extra_recording:
		snprintf(argument, sizeof(argument), "%s", shadowrun_recording_name(pick));
		shadowrun_abilities_recording_command(argument);
		return "Playing.";
	case _shadowrun_extra_item:
		shadowrun_unplaced_items(pick, argument, sizeof(argument));
		shadowrun_abilities_spawn_command(argument);
		return "Spawned.";
	case _shadowrun_extra_teleport:
	{
		short from, to;

		/* (Halo's debug_teleport_player, which the prototype's notes name) */
		shadowrun_extras_teleport_pair(pick, &from, &to);
		debug_player_teleport(from, to);
		shadowrun_mode_log("extras: player %d teleported to player %d", from + 1, to + 1);
		return "Teleported.";
	}
	}
	return NULL;
}

/* ---------- PROTOTYPE SETTINGS

The prototype's settings and extras on one screen in FASA's menus, in
their look: the Multiplayer menu's frame and its rows' and description's
fonts (the ui.map's own widgets), a list in three groups (LOOK, GAME,
EXTRAS) with each row's value between arrows, the row chosen's help under
them. Left and right change a value at once (the state is the control),
A on an extra does it, B goes back. EDIT PROFILE's PROTOTYPE SETTINGS row
opens it (ui_widget.c). Rows this build has no setting for show nothing:
the Guide's SHADOWRUN page has the same rows (settings_rows.c). In an
online game the extras are greyed and refused (shadowrun_mode.c's
shadowrun_mode_cheat_refused), and so is choosing a loadout. */

#ifdef HALO_GUIDE

#include "interface/ui_widget.h"
#include "input/input.h"
#include "../../../../linux/src/settings_rows.h"
#include "../../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"

#include <stdio.h>

unsigned long system_milliseconds(void);

#define SR_SETTINGS_FRAME "ui\\shell\\main_menu\\multiplayer_type_select\\multiplayer_type_select_screen"
#define SR_SETTINGS_LIST "ui\\shell\\main_menu\\multiplayer_type_select\\multiplayer_type_select_list"
#define SR_SETTINGS_TEXT "ui\\shell\\main_menu\\multiplayer_type_select\\multiplayer_options_txt"

enum
{
	SR_SETTINGS_ROWS_MOST = 32,
	SR_SETTINGS_SHOWN = 12,
	SR_SETTINGS_SOUND_CURSOR = 0,
	SR_SETTINGS_SOUND_FORWARD = 2,
	SR_SETTINGS_SOUND_BACK = 3,
	SR_SETTINGS_SOUND_FAILURE = 5,
	SR_SETTINGS_OPEN_SETTLE = 300,
	SR_SETTINGS_COLOR_TITLE = 0x2E8BFFFF,
	SR_SETTINGS_COLOR_TITLE_GLOW = 0x2E8BFF90,
	SR_SETTINGS_COLOR_CAPTION = 0x5FA8FFFF,
	SR_SETTINGS_COLOR_LABEL = 0x2896FFFF,
	SR_SETTINGS_COLOR_LIT = 0xFFFFFFFF,
	SR_SETTINGS_COLOR_OFF = 0x2896FF70,
	SR_SETTINGS_COLOR_FRAME = 0x2896FFFF,
	SR_SETTINGS_COLOR_PANEL = 0x04112ACC,
};

#define SR_SETTINGS_X0 56.0f
#define SR_SETTINGS_X1 584.0f
#define SR_SETTINGS_TOP 84.0f
#define SR_SETTINGS_ROW 22.0f
#define SR_SETTINGS_VALUE_X 380.0f
#define SR_SETTINGS_HELP_Y 362.0f
#define SR_SETTINGS_PROMPT_Y 412.0f

/* the rows: "#CAPTION", a setting's key, or an extra's key ("@sr_...") */
static char const *const sr_settings_lines[] =
{
	"#LOOK",
	"shadowrun.menus", "shadowrun.hud", "shadowrun.wheel", "shadowrun.buy_menu", "shadowrun.objective_marker",
	"#GAME",
	"shadowrun.weapon_slots",
	"shadowrun.version", "shadowrun.campaign", "shadowrun.campaign_loadout", "shadowrun.dynamic_difficulty",
	"shadowrun.ai_drops", "shadowrun.unused_enemies", "shadowrun.summon_elemental", "shadowrun.tree_of_life",
	"shadowrun.gun_melee",
	"#EXTRAS",
	"@sr_loadout", "@sr_enemies", "@sr_recording", "@sr_item", "@sr_teleport",
	NULL
};

struct sr_settings_row
{
	char const *caption;
	struct settings_row const *setting;
	short extra;
};

static struct
{
	short chosen;
	short first;
	/* the row's places shown, for the pointer */
	float places[SR_SETTINGS_SHOWN][4];
	short placed[SR_SETTINGS_SHOWN];
	short place_count;
	float back[4];
	char message[64];
	unsigned long message_time;
	boolean dumped;
} sr_settings;

static short sr_settings_extra_of_key(
	char const *key)
{
	short extra;

	for (extra = 0; extra < shadowrun_extras_count(); extra++)
	{
		if (!strcmp(shadowrun_extras_key(extra), key))
			return extra;
	}
	return NONE;
}

static short sr_settings_rows(
	struct sr_settings_row *rows)
{
	char const *const *line;
	short count = 0;

	for (line = sr_settings_lines; *line && count < SR_SETTINGS_ROWS_MOST; line++)
	{
		rows[count].caption = NULL;
		rows[count].setting = NULL;
		rows[count].extra = NONE;
		if ((*line)[0] == '#')
			rows[count].caption = *line + 1;
		else if ((*line)[0] == '@')
		{
			rows[count].extra = sr_settings_extra_of_key(*line);
			if (rows[count].extra == NONE)
				continue;
		}
		else if ((rows[count].setting = settings_row_for_key(*line)) == NULL)
			continue;
		count++;
	}
	return count;
}

/* why a row can't be used now (NULL: it can) */
static char const *sr_settings_row_note(
	struct sr_settings_row const *row)
{
	if (row->extra != NONE)
		return shadowrun_extras_note(row->extra);
	if (row->setting && !strcmp(settings_row_key(row->setting), "shadowrun.campaign_loadout") &&
		game_in_progress() && shadowrun_mode_online_game())
	{
		return "Not in online games.";
	}
	if (row->setting && settings_row_unavailable(row->setting))
		return settings_row_note(row->setting);
	return NULL;
}

static void sr_settings_open(
	void)
{
	struct sr_settings_row rows[SR_SETTINGS_ROWS_MOST];
	short count = sr_settings_rows(rows);

	sr_settings.first = 0;
	sr_settings.message[0] = 0;
	/* (the first row that is no caption) */
	for (sr_settings.chosen = 0; sr_settings.chosen < count && rows[sr_settings.chosen].caption; sr_settings.chosen++)
		;
}

static void sr_settings_move(
	short direction)
{
	struct sr_settings_row rows[SR_SETTINGS_ROWS_MOST];
	short count = sr_settings_rows(rows);
	short row = sr_settings.chosen;
	short tries;

	for (tries = 0; tries < count; tries++)
	{
		row = (short)((row + direction + count) % count);
		if (!rows[row].caption)
			break;
	}
	sr_settings.chosen = row;
	ui_play_audio_feedback_sound(SR_SETTINGS_SOUND_CURSOR);
}

static void sr_settings_step(
	short direction)
{
	struct sr_settings_row rows[SR_SETTINGS_ROWS_MOST];
	short count = sr_settings_rows(rows);
	struct sr_settings_row const *row;

	if (sr_settings.chosen < 0 || sr_settings.chosen >= count)
		return;
	row = &rows[sr_settings.chosen];
	if (row->extra != NONE)
	{
		shadowrun_extras_step(row->extra, direction);
		ui_play_audio_feedback_sound(SR_SETTINGS_SOUND_CURSOR);
		return;
	}
	if (row->setting && !sr_settings_row_note(row))
	{
		int choices = settings_row_choice_count(row->setting);
		int now = settings_row_choice_now(row->setting);
		char value[96];

		if (choices <= 0)
			return;
		now = now < 0 ? 0 : (now + direction + choices) % choices;
		if (settings_row_choose(row->setting, now))
		{
			settings_row_choice(row->setting, now, value, sizeof(value), NULL, 0);
			shadowrun_mode_log("menus: PROTOTYPE SETTINGS: %s = %s", settings_row_key(row->setting), value);
		}
		ui_play_audio_feedback_sound(SR_SETTINGS_SOUND_CURSOR);
	}
}

static void sr_settings_accept(
	void)
{
	struct sr_settings_row rows[SR_SETTINGS_ROWS_MOST];
	short count = sr_settings_rows(rows);
	struct sr_settings_row const *row;
	char const *said;

	if (sr_settings.chosen < 0 || sr_settings.chosen >= count || menu_screens_open_time() < SR_SETTINGS_OPEN_SETTLE)
		return;
	row = &rows[sr_settings.chosen];
	if (row->extra == NONE)
	{
		sr_settings_step(1);
		return;
	}
	if (sr_settings_row_note(row))
	{
		ui_play_audio_feedback_sound(SR_SETTINGS_SOUND_FAILURE);
		return;
	}
	said = shadowrun_extras_do(row->extra);
	ui_play_audio_feedback_sound(SR_SETTINGS_SOUND_FORWARD);
	snprintf(sr_settings.message, sizeof(sr_settings.message), "%s", said ? said : "");
	sr_settings.message_time = system_milliseconds();
}

static void sr_settings_press(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		sr_settings_accept();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		ui_play_audio_feedback_sound(SR_SETTINGS_SOUND_BACK);
		menu_screens_close();
		break;
	case _gamepad_binary_button_dpad_up:
		sr_settings_move(-1);
		break;
	case _gamepad_binary_button_dpad_down:
		sr_settings_move(1);
		break;
	case _gamepad_binary_button_dpad_left:
		sr_settings_step(-1);
		break;
	case _gamepad_binary_button_dpad_right:
		sr_settings_step(1);
		break;
	default:
		break;
	}
}

static boolean sr_settings_inside(
	float const box[4],
	short x,
	short y)
{
	return box[2] > box[0] && x >= box[0] && x < box[2] && y >= box[1] && y < box[3];
}

static void sr_settings_pointer(
	struct halo_ui_pointer const *pointer)
{
	short place;

	if (pointer->right_clicks)
	{
		sr_settings_press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		sr_settings_move(pointer->wheel_steps > 0 ? -1 : 1);
	if (pointer->moved)
	{
		for (place = 0; place < sr_settings.place_count; place++)
		{
			if (sr_settings_inside(sr_settings.places[place], pointer->x, pointer->y))
				sr_settings.chosen = sr_settings.placed[place];
		}
	}
	if (!pointer->left_clicks)
		return;
	if (sr_settings_inside(sr_settings.back, pointer->click_x, pointer->click_y))
	{
		sr_settings_press(_gamepad_analog_button_b);
		return;
	}
	for (place = 0; place < sr_settings.place_count; place++)
	{
		if (!sr_settings_inside(sr_settings.places[place], pointer->click_x, pointer->click_y))
			continue;
		if (sr_settings.chosen != sr_settings.placed[place])
		{
			sr_settings.chosen = sr_settings.placed[place];
			ui_play_audio_feedback_sound(SR_SETTINGS_SOUND_CURSOR);
		}
		/* (a click on the value's left half steps it back) */
		else if (pointer->click_x >= SR_SETTINGS_VALUE_X && pointer->click_x < (SR_SETTINGS_VALUE_X + SR_SETTINGS_X1) / 2.0f)
			sr_settings_step(-1);
		else
			sr_settings_accept();
	}
}

/* FASA's Multiplayer menu's frame: its own picture and its pictures (not
its title's, its lists, nor its prompts); FALSE without it */
static boolean sr_settings_frame(
	void)
{
	struct menu_widget_look look;
	short child;

	if (!pc_menu_widget_look(SR_SETTINGS_FRAME, &look))
		return FALSE;
	if (look.bitmap)
		menu_widget_picture(&look, 0, 0.0f, 0.0f, 0xFFFFFFFF);
	for (child = 0; child < look.child_count; child++)
	{
		struct menu_widget_look child_look;
		char const *name;
		short x, y;

		if (!pc_menu_widget_child(SR_SETTINGS_FRAME, child, &name, &x, &y) || !pc_menu_widget_look(name, &child_look))
			continue;
		if (!sr_settings.dumped)
		{
			shadowrun_mode_log("menus: PROTOTYPE SETTINGS frame: %s at %d,%d (%s%s%d children)", name, x, y,
				child_look.bitmap ? "picture, " : "", child_look.font ? "text, " : "", child_look.child_count);
		}
		if (child_look.bitmap && !child_look.font && !child_look.child_count && !strstr(name, "header") &&
			!strstr(name, "title") && !strstr(name, "butn") && !strstr(name, "button") && !strstr(name, "prompt"))
		{
			menu_widget_picture(&child_look, 0, x, y, 0xFFFFFFFF);
		}
	}
	sr_settings.dumped = TRUE;
	return TRUE;
}

/* a font of FASA's menus: its rows' (the Multiplayer list's first row's),
or its description's */
static char const *sr_settings_font(
	boolean rows)
{
	struct menu_widget_look look;
	char const *name;
	short x, y;

	if (rows)
	{
		if (pc_menu_widget_child(SR_SETTINGS_LIST, 0, &name, &x, &y) && pc_menu_widget_look(name, &look) && look.font)
			return look.font;
		return NULL;
	}
	return pc_menu_widget_look(SR_SETTINGS_TEXT, &look) ? look.font : NULL;
}

static void sr_settings_text(
	char const *font,
	float x0,
	float y0,
	float x1,
	short justification,
	unsigned int color,
	char const *text)
{
	if (!font || !menu_text(font, x0, y0, x1, y0 + 40.0f, justification, FALSE, color, text))
	{
		ui_overlay_text(UI_FONT_MENU, 15.6f, justification == 2 ? x1 : x0, y0, justification == 2 ? UI_ALIGN_RIGHT : UI_ALIGN_LEFT,
			color, text);
	}
}

static void sr_settings_prompt(
	int glyph,
	char const *word,
	float x,
	float box[4])
{
	float width = ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE, x, SR_SETTINGS_PROMPT_Y + 2.0f, 0xFFFFFFFF) - 1.0f;
	char text[32];

	snprintf(text, sizeof(text), "=%s", word);
	width += ui_overlay_text(UI_FONT_MENU, 17.5f, x + width, SR_SETTINGS_PROMPT_Y, UI_ALIGN_LEFT, SR_SETTINGS_COLOR_LABEL, text);
	if (box)
	{
		box[0] = x - 2.0f;
		box[1] = SR_SETTINGS_PROMPT_Y - 3.0f;
		box[2] = x + width + 2.0f;
		box[3] = SR_SETTINGS_PROMPT_Y + 22.0f;
	}
}

static void sr_settings_render(
	void)
{
	struct sr_settings_row rows[SR_SETTINGS_ROWS_MOST];
	short count = sr_settings_rows(rows);
	char const *row_font = sr_settings_font(TRUE);
	char const *text_font = sr_settings_font(FALSE);
	char const *help = NULL;
	unsigned int help_color = SR_SETTINGS_COLOR_LABEL;
	short index;

	if (!sr_settings_frame())
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x020814FF);
	ui_overlay_text_glow(UI_FONT_TITLE, 17.5f, 68.0f, 44.0f, UI_ALIGN_LEFT, SR_SETTINGS_COLOR_TITLE,
		SR_SETTINGS_COLOR_TITLE_GLOW, "PROTOTYPE SETTINGS");
	/* the list's panel, as the Multiplayer menu's description's */
	ui_overlay_rect(SR_SETTINGS_X0 - 8.0f, SR_SETTINGS_TOP - 8.0f, SR_SETTINGS_X1 - SR_SETTINGS_X0 + 16.0f,
		SR_SETTINGS_HELP_Y + 36.0f - SR_SETTINGS_TOP, 10.0f, SR_SETTINGS_COLOR_PANEL);
	ui_overlay_outline(SR_SETTINGS_X0 - 8.0f, SR_SETTINGS_TOP - 8.0f, SR_SETTINGS_X1 - SR_SETTINGS_X0 + 16.0f,
		SR_SETTINGS_HELP_Y + 36.0f - SR_SETTINGS_TOP, 10.0f, 2.0f, SR_SETTINGS_COLOR_FRAME);
	if (sr_settings.chosen >= count)
		sr_settings.chosen = (short)(count - 1);
	if (sr_settings.chosen < sr_settings.first)
		sr_settings.first = sr_settings.chosen;
	else if (sr_settings.chosen >= sr_settings.first + SR_SETTINGS_SHOWN)
		sr_settings.first = (short)(sr_settings.chosen - SR_SETTINGS_SHOWN + 1);
	/* (a caption over the first row shown, when one is) */
	if (sr_settings.first > 0 && rows[sr_settings.first - 1].caption && sr_settings.chosen == sr_settings.first)
		sr_settings.first--;
	sr_settings.place_count = 0;
	for (index = sr_settings.first; index < count && index < sr_settings.first + SR_SETTINGS_SHOWN; index++)
	{
		struct sr_settings_row const *row = &rows[index];
		float y = SR_SETTINGS_TOP + (index - sr_settings.first) * SR_SETTINGS_ROW;
		boolean lit = index == sr_settings.chosen;
		char const *note = sr_settings_row_note(row);
		char value[96];
		char label[96];

		if (row->caption)
		{
			sr_settings_text(row_font, SR_SETTINGS_X0, y + 2.0f, SR_SETTINGS_X1, 0, SR_SETTINGS_COLOR_CAPTION, row->caption);
			ui_overlay_rect(SR_SETTINGS_X0, y + SR_SETTINGS_ROW - 3.0f, SR_SETTINGS_X1 - SR_SETTINGS_X0, 1.0f, 0.0f,
				SR_SETTINGS_COLOR_OFF);
			continue;
		}
		if (row->extra != NONE)
		{
			snprintf(label, sizeof(label), "%s", shadowrun_extras_label(row->extra));
			shadowrun_extras_value(row->extra, value, sizeof(value));
		}
		else
		{
			snprintf(label, sizeof(label), "%s", settings_row_label(row->setting));
			settings_row_value(row->setting, value, sizeof(value));
		}
		if (lit)
		{
			ui_overlay_outline(SR_SETTINGS_X0 + 6.0f, y - 1.0f, SR_SETTINGS_X1 - SR_SETTINGS_X0 - 6.0f, SR_SETTINGS_ROW, 9.0f,
				2.0f, SR_SETTINGS_COLOR_FRAME);
			menu_screens_focus_plasma(SR_SETTINGS_X0 + 6.0f, y - 1.0f, SR_SETTINGS_X1, y - 1.0f + SR_SETTINGS_ROW);
			help = note ? note : row->extra != NONE ? NULL : settings_row_help(row->setting);
			if (note)
				help_color = SR_SETTINGS_COLOR_OFF;
		}
		sr_settings_text(row_font, SR_SETTINGS_X0 + 16.0f, y + 1.0f, SR_SETTINGS_VALUE_X - 8.0f, 0,
			note ? SR_SETTINGS_COLOR_OFF : lit ? SR_SETTINGS_COLOR_LIT : SR_SETTINGS_COLOR_LABEL, label);
		{
			unsigned int color = note ? SR_SETTINGS_COLOR_OFF : lit ? SR_SETTINGS_COLOR_LIT : SR_SETTINGS_COLOR_LABEL;
			float right = SR_SETTINGS_X1 - 22.0f;

			sr_settings_text(row_font, SR_SETTINGS_VALUE_X, y + 1.0f, right, 2, color, value);
			if (lit && !note)
			{
				ui_overlay_text(UI_FONT_MENU, 15.6f, SR_SETTINGS_VALUE_X - 14.0f, y + 1.0f, UI_ALIGN_LEFT, color, "<");
				ui_overlay_text(UI_FONT_MENU, 15.6f, SR_SETTINGS_X1 - 8.0f, y + 1.0f, UI_ALIGN_RIGHT, color, ">");
			}
		}
		if (sr_settings.place_count < SR_SETTINGS_SHOWN)
		{
			float *place = sr_settings.places[sr_settings.place_count];

			place[0] = SR_SETTINGS_X0;
			place[1] = y - 1.0f;
			place[2] = SR_SETTINGS_X1;
			place[3] = y - 1.0f + SR_SETTINGS_ROW;
			sr_settings.placed[sr_settings.place_count++] = index;
		}
	}
	/* the row chosen's help, or what its A did */
	if (sr_settings.message[0] && system_milliseconds() - sr_settings.message_time < 3000)
	{
		help = sr_settings.message;
		help_color = SR_SETTINGS_COLOR_LIT;
	}
	ui_overlay_rect(SR_SETTINGS_X0, SR_SETTINGS_HELP_Y - 6.0f, SR_SETTINGS_X1 - SR_SETTINGS_X0, 1.0f, 0.0f, SR_SETTINGS_COLOR_OFF);
	if (help && help[0])
		sr_settings_text(text_font, SR_SETTINGS_X0 + 8.0f, SR_SETTINGS_HELP_Y, SR_SETTINGS_X1 - 8.0f, 0, help_color, help);
	/* the prompts */
	sr_settings_prompt(UI_BUTTON_B, "BACK", 330.0f, sr_settings.back);
	if (sr_settings.chosen >= 0 && sr_settings.chosen < count && rows[sr_settings.chosen].extra != NONE &&
		!sr_settings_row_note(&rows[sr_settings.chosen]))
		sr_settings_prompt(UI_BUTTON_A, shadowrun_extras_word(rows[sr_settings.chosen].extra), 470.0f, NULL);
}

static struct menu_screen_class const shadowrun_settings_screen =
{
	"ui\\shell\\shadowrun_prototype_settings",
	"shadowrun prototype settings",
	FALSE,
	sr_settings_open,
	sr_settings_press,
	sr_settings_pointer,
	sr_settings_render,
	NULL,
	NULL,
};

/* the pause menu's Y=PROTOTYPE SETTINGS, under its list's box (ui_widget.c
takes the Y) */
void shadowrun_settings_pause_prompt(
	long screen_tag)
{
	char const *name = screen_tag != NONE ? tag_get_name(screen_tag) : NULL;

	boolean solo;
	short button;
	float x;
	float y;

	if (!name || !strstr(name, "\\pause_game\\"))
		return;
	/* (Y under the solo game's pause menu; X under the multiplayer game's,
	whose Y is the host's moderation: ui_widget.c) */
	solo = strstr(name, "\\solo_game\\") ? TRUE : FALSE;
	button = solo ? UI_BUTTON_Y : UI_BUTTON_X;
	x = solo ? 72.0f : 219.0f;
	y = solo ? 327.0f : 236.0f;
	ui_overlay_button(button, UI_PROMPT_BUTTON_SIZE_SMALL, x, y, 0xFFFFFFFF);
	ui_overlay_text(UI_FONT_MENU, 15.6f, x + ui_overlay_button_width(button, UI_PROMPT_BUTTON_SIZE_SMALL), y - 2.0f,
		UI_ALIGN_LEFT, SR_SETTINGS_COLOR_LABEL, "=PROTOTYPE SETTINGS");
}

boolean shadowrun_settings_open(
	void)
{
	if (!shadowrun_mode_active())
		return FALSE;
	return menu_screens_open_class(&shadowrun_settings_screen);
}

#else

boolean shadowrun_settings_open(
	void)
{
	return FALSE;
}

void shadowrun_settings_pause_prompt(
	long screen_tag)
{
	(void)screen_tag;
}

#endif
