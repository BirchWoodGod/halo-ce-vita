/*
H3_CHARACTERS.C

A Halo 3 mission's characters and squads made this engine's AI (a part of
h2_level.c, compiled after h3_vehicles.c and driven by h3_sandbox.c: it
uses the sandbox's build - its models, shaders and bitmaps - and
h2_weapons.c's model writer; built alone it is empty).

What is Halo 3's, read from the mission's own MCC map:
- the squads (scenario 0x384, 0x40 each: name, team 0x24, parent group
  0x26, zone 0x28, its cells 0x30 - 0x60 each: count 4, character 8, weapon
  0xA, vehicle 0x12, starting locations 0x54 - 0x88 each: position 8, facing
  0x18, character 0x28, weapon 0x2A), the character palette (0x3A8) and the
  weapon palette (0x120), each 0x10 a reference; a zone's firing positions
  (0x390, 0x40 each: firing positions 0x28, 0x28 each, a position first);
- the characters (char): parent 4, unit 0x14, variants 0x54 (a model variant
  name first), general 0x6C (actor type at 4), vitality 0x78 (normal body 4,
  shield 8), perception 0x90, movement 0xA8, charge 0xE4, weapons 0x174
  (0xE0 each: weapon 4, ranges from 0x14, first burst delay 0x50, surprise
  0x58) - a block a character leaves empty is its parent's;
- the units (bipd): its model (hlmt at 0x34: mode 0, coll 0x10, jmad 0x20,
  variants 0x64 - 0x30 each: name, regions 0x14 - 0x14 each: name,
  permutations 8 - 0x18 each: name), its pill's heights and radius (0x340),
  the camera heights (0x2E8);
- the render model in the variant's permutations (h3_spartan.c's reader, as
  the sandbox's weapons), its animation graph (h3_animation.c's source
  through h2_animation.c: Halo 2's maker), its collision model's BSPs on
  its nodes (h3_level.c's converter) and pathfinding spheres.

What is this engine's (Halo CE's AI, as a Halo 2 mission's characters are
put on it by h2_ai.c): each character an actor, each character and weapon
an actor variant, each squad an encounter of one squad with the firing
positions of its zone nearest it. The behaviour is this engine's actors'
with Halo 3's values where they map; Halo 3's own behaviours, objectives
and tasks, orders, styles, vehicles, equipment use, grenades and dialogue
are not here. Squads are placed by h3_campaign.c as the mission's scripts
place them.

The biped tag is the kit's multiplayer cyborg's with Halo 3's model, graph,
collision model, sizes and team; the collision model's vitality and
materials the kit cyborg's (a head material where Halo 3 names one).

Desktop only; HALO_H3_AI=0: none of it (the level as before).
*/

#ifdef H2_LEVEL_INTERNAL

#include "h3_campaign.h"
#include "h3_ai.h"
#include "h3_sandbox.h"
#include "h3_gren1.h"
long h3_weapons_extra_grenade_count(void);
#include "game/game_globals.h"
#include "ai/actor_types.h"
#include "ai/actor_definitions.h"
#include "ai/ai_scenario_definitions.h"
#include "scenario/scenario_definitions.h"
#include "units/biped_definitions.h"
#include "physics/collision_model_definitions.h"

/* (the make's sorts and float maths the same on every machine, #4383) */
#include "h3_make_portable.h"

/* (h3_level.c) this engine's collision BSP (0x60 bytes at field of the
region) from a Halo 3 one in the map's tag data (its eight blocks at
address); FALSE if it cannot be */
boolean h3_level_collision_bsp_write(void *region, unsigned long field, struct h3_cache *cache, unsigned long address,
	long material_count);
boolean h3_spec_squad_wanted(char const *name);

/* ---------- constants */

enum
{
	H3C_SCNR_WEAPON_PALETTE = 0x120,
	H3C_SCNR_SQUADS = 0x384,
	H3C_SCNR_ZONES = 0x390,
	H3C_SCNR_CHARACTERS = 0x3A8,
	H3C_SQUAD_SIZE = 0x40,
	H3C_CELL_SIZE = 0x60,
	H3C_LOCATION_SIZE = 0x88,
	H3C_ZONE_SIZE = 0x40,
	H3C_FIRING_POSITION_SIZE = 0x28,

	H3C_CHAR_PARENT = 0x04,
	H3C_CHAR_UNIT = 0x14,
	H3C_CHAR_VARIANTS = 0x54,
	H3C_CHAR_GENERAL = 0x6C,
	H3C_CHAR_VITALITY = 0x78,
	H3C_CHAR_PERCEPTION = 0x90,
	H3C_CHAR_LOOK = 0x9C,
	H3C_CHAR_MOVEMENT = 0xA8,
	H3C_CHAR_ENGAGE = 0xD8,
	H3C_CHAR_EVASION = 0xF0,
	H3C_CHAR_COVER = 0xFC,
	H3C_CHAR_RETREAT = 0x108,
	H3C_CHAR_SEARCH = 0x114,
	H3C_CHAR_GRENADES = 0x18C,
	H3C_CHAR_METAGAME = 0x1BC,              /* (the metagame properties: read on ODST only) */
	H3C_CHAR_CHARGE = 0xE4,
	H3C_CHAR_WEAPONS = 0x174,
	H3C_CHAR_WEAPON_SIZE = 0xE0,
	H3C_CHAR_FIRING_PATTERNS = 0x180,       /* firing pattern properties: a weapon (0), its patterns (0x10) */
	H3C_CHAR_FIRING_PATTERNS_SIZE = 0x1C,
	H3C_FIRING_PATTERN_SIZE = 0x40,
	H3C_WEAPON_ACCURACY = 0xA0,             /* normal, heroic, legendary: bounds and seconds */

	H3C_BIPD_HLMT = 0x34,
	H3C_BIPD_CAMERA = 0x2E8,
	H3C_BIPD_PILL = 0x340,
	H3C_HLMT_MODE = 0x00,
	H3C_HLMT_COLL = 0x10,
	H3C_HLMT_JMAD = 0x20,
	H3C_HLMT_VARIANTS = 0x64,
	H3C_VARIANT_SIZE = 0x30,
	H3C_VARIANT_REGION_SIZE = 0x14,
	H3C_VARIANT_PERMUTATION_SIZE = 0x18,

	H3C_COLL_MATERIALS = 0x14,
	H3C_COLL_REGIONS = 0x20,
	H3C_COLL_SPHERES = 0x2C,
	H3C_COLL_NODES = 0x38,

	H3C_MAXIMUM_SPECIES = 12,
	H3C_MAXIMUM_BIPEDS = 32,
	H3C_MAXIMUM_CHARACTERS = 48,
	H3C_MAXIMUM_VARIANTS = 64,
	H3C_MAXIMUM_SQUADS = 120,
	H3C_MAXIMUM_LOCATIONS = 24,
	H3C_MAXIMUM_POSITIONS = 512,    /* (this engine's most an encounter takes; it was 128 before) */
	H3C_MAXIMUM_CHAIN = 8,
	H3C_MAXIMUM_WEAPON_PATHS = 32,

	H3C_TEAM_PLAYER = 1,
	H3C_TEAM_HUMAN = 2,
	H3C_TEAM_COVENANT = 3,
	H3C_TEAM_FLOOD = 4,
	H3C_TEAM_SENTINEL = 5,
	H3C_STATE_GUARDING = 8,
};

/* ---------- structures */

/* a Halo 3 model with its graph and collision model: every biped of it
shares them */
enum { H3C_DAMAGE_REGIONS = 4 };

struct h3c_species
{
	long hlmt, mode, coll, jmad;
	char name[32];
	struct h2_graph *graph;
	boolean inheriting;         /* (the players' Elite's) its graph read with the graphs it inherits */
	short first_biped;          /* (the biped whose model's nodes the graph and collision model are made on) */
	boolean dumped;             /* (HALO_H3_DUMP_HLMT: its model dumped) */
	/* (h3pc6) its damage regions: the regions of its model a damage section's
	response takes to a state its variants draw nothing for - a Brute's
	helmet and power armor - each this engine's region (0 the body, the
	rest of the model): h3c_damage_regions_read */
	short region_count;
	char region_names[H3C_DAMAGE_REGIONS][32];
	float region_threshold[H3C_DAMAGE_REGIONS];     /* (its section's vitality, of the body's; 0 none) */
	boolean region_with_shield[H3C_DAMAGE_REGIONS]; /* (its section takes full damage when the shield is depleted) */
	boolean region_head[H3C_DAMAGE_REGIONS];        /* (its section headshotable: the head node's region) */
	unsigned long region_pieces[H3C_DAMAGE_REGIONS][2]; /* (the instance placements its response's instance group takes with it) */
	char section_names[H3C_DAMAGE_REGIONS][32];
};

/* each made biped's own melee damage, as its Halo 3 biped names it (the unit's melee damage effect's lower bound and
upper pair), kept while the level is loaded: an AI's strike asks for it (h3_spec_ai3.c). Begun again
with each level's characters */
static struct
{
	char name[64];
	float damage[3];
} h3c_melee[64];
static long h3c_melee_count;

/* each made biped's Halo 3 biped (its tag's name), kept while the level is loaded: its footsteps ask for it
(h3_sound1.c). Begun again with each level's characters */
static struct
{
	char name[64];
	char path[128];
} h3c_made[H3C_MAXIMUM_BIPEDS];
static long h3c_made_count;

char const *h3_characters_biped_h3_name(char const *biped_tag_name)
{
	long k;

	if (!biped_tag_name || strncmp(biped_tag_name, "h3\\characters\\", 14))
		return NULL;
	for (k = 0; k < h3c_made_count; k++)
	{
		if (!strcmp(h3c_made[k].name, biped_tag_name + 14))
			return h3c_made[k].path;
	}
	return NULL;
}

boolean h3_characters_melee_damage(char const *biped_tag_name, float *damage)
{
	long k;

	if (!biped_tag_name || strncmp(biped_tag_name, "h3\\characters\\", 14))
		return FALSE;
	for (k = 0; k < h3c_melee_count; k++)
	{
		if (!strcmp(h3c_melee[k].name, biped_tag_name + 14))
		{
			damage[0] = h3c_melee[k].damage[0];
			damage[1] = h3c_melee[k].damage[1];
			damage[2] = h3c_melee[k].damage[2];
			return TRUE;
		}
	}
	return FALSE;
}

/* a unit in a model variant */
struct h3c_biped
{
	short species;
	long bipd;
	char variant[32];
	char name[64];
	struct h2w_model model;
	float standing, crouching, radius, camera_standing, camera_crouching;
};

struct h3c_character
{
	long tag;
	char name[96];
	short h3_type, ce_type, team;
	short biped;                /* h3c.bipeds' (NONE: none made) */
	long chain[H3C_MAXIMUM_CHAIN];
	short chain_length;
	unsigned long general, vitality, perception, movement, charge;
	/* (Halo 3's behaviour blocks, the first up the parents; 0 none) */
	unsigned long look, engage, evasion, cover, retreat, search, grenades;
	long berserk_plus1;         /* (h3pc6) its berserk record (h3_ai_berserk_add) + 1, 0 not made yet */
	short kill_points;          /* (ODST: its metagame properties' points - Firefight's score for a kill; 0 none) */
};

struct h3c_variant
{
	short character;
	long weapon;                /* Halo 3's weap tag (NONE) */
};

struct h3c_location
{
	float position[3];
	float facing;
	short variant;
	short conditions[4];    /* (ODST: its fire team's Firefight round range and set range - {0, 0} any -, h3c_odst_conditions) */
};

struct h3c_squad
{
	long h3_index;
	char name[32];
	short zone;
	short team;
	short location_count;
	struct h3c_location locations[H3C_MAXIMUM_LOCATIONS];
};

static struct
{
	boolean gathered;
	struct h3_cache *cache;
	unsigned long scenario;
	struct h3c_species species[H3C_MAXIMUM_SPECIES];
	short species_count;
	struct h3c_biped *bipeds[H3C_MAXIMUM_BIPEDS];
	short biped_count;
	struct h3c_character characters[H3C_MAXIMUM_CHARACTERS];
	short character_count;
	struct h3c_variant variants[H3C_MAXIMUM_VARIANTS];
	short variant_count;
	struct h3c_squad *squads;
	short squad_count;
	long squads_seen, squads_elsewhere, squads_vehicle, locations_unmade, squads_unnamed;
	long dropped;           /* (ODST Firefight: squads put at a drop point, h3c_odst_drop_point; dealt by arena) */
	unsigned long drop_counts[16];
	long template_character, template_weapon;   /* (h3c_odst_template's, NONE none) */
	long templated;         /* (ODST Firefight: bare spawn places given a template's makeup) */
	long crews;                 /* (vehicle cells whose crews are made) */
	long pilots;                /* (dropship cells whose pilots are made) */
	long spares;                /* (named squads past the limit kept for a finished squad's encounter) */
	long kit_biped, kit_collision;  /* the kit's tags the bipeds are written on (NONE) */
	long kit_globals;               /* the kit's game globals (NONE) */
	/* (models that could not be made: not tried again) */
	long failed[H3C_MAXIMUM_SPECIES];
	short failed_count;
} h3c;

/* (h3_players.inc, compiled after this file) a multiplayer level's players: their tags after the characters' */
H2_ALIGN static long h3p_tag_count(void);
H2_ALIGN static void h3p_tag_name(long index, unsigned long *group, char *text, long size);
H2_ALIGN static void h3p_write(struct region *r, unsigned long instances, long tag, long model_first);
H2_ALIGN static void h3p_free(void);

/* ---------- private code: whether */

/* Halo 3: ODST. An ODST mission's squads go through this same
path; what differs in its maps (the kit's own layouts, each offset checked
in sc100.map and sc110.map):
- the scenario's blocks lie higher (h3_level.c's H3_SCNR: weapon palette
  0x13C, squads 0x3B8, zones 0x3C4, character palette 0x3E8);
- a squad is 0x6C bytes: name, team 0x24, parent 0x26, zone 0x28, spawn
  formations 0x30 (0x6C each: position 0x10, facing 0x20), spawn points
  0x3C (0x90 each: its cell 0x10, position 0x14, facing 0x24, character
  0x32, weapon 0x34, vehicle 0x3A), the designer's cells 0x54 and the
  squad template's 0x60 (0x84 each: count 0x10, character choices 0x14 and
  weapon choices 0x20 - 0x10 each, the palette index at 0xC -, vehicle
  0x46). Most squads have one formation and no spawn points: the cells'
  characters stand in rows behind the formation's place;
- a zone is 0x3C bytes, its firing positions at 0x24;
- a biped's camera heights are at 0x310 (standing) and 0x318 (crouching),
  its pill at 0x3A8; a model's variant is 0x48 bytes, its regions at 0x2C;
- a character has three blocks more than Halo 3's: Kung Fu properties
  before the guardian's (0x150), engineer and inspect properties after the
  combat form's (0x174, 0x180). So the guardian's and the combat form's
  blocks lie 0xC higher, and from the scarab's on (weapons 0x198, firing
  patterns 0x1A4, grenades 0x1B0, metagame 0x1E0) 0x24 higher: H3C_CHAR.
The collision model and animation graph tags are as Halo 3's.
HALO_ODST_AI=0: an ODST map has no characters (as before). */
boolean h3_level_odst(void);

H2_ALIGN static boolean h3c_odst(void)
{
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	char const *setting = getenv("HALO_ODST_AI");

	return !h3_level_vita_make() && h3_level_odst() && (!setting || atoi(setting) != 0);
#else
	return FALSE;
#endif
}

#define H3C_AT(h3) ((unsigned long)(h3) + (!h3c_odst() || (h3) < 0x34 ? 0 : (h3) < 0x168 ? 0x1C : (h3) < 0x39C ? 0x34 : 0x40))
/* (a character tag's block at Halo 3's offset h3, where it lies in this map's: see above) */
#define H3C_CHAR(h3) ((unsigned long)(h3) + (!h3_level_odst() || (h3) < 0x150 ? 0 : (h3) < 0x168 ? 0xC : 0x24))

H2_ALIGN static boolean h3c_on(void)
{
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	char const *setting = getenv("HALO_H3_AI");

	/* (the Vita's make on a PC: none, as on the Vita) */
	if (h3_level_vita_make())
		return FALSE;
	/* (an ODST map: HALO_ODST_AI=0 leaves it without characters) */
	if (h3_level_odst() && !h3c_odst())
		return FALSE;
	return !setting || atoi(setting) != 0;
#else
	return FALSE;
#endif
}

/* whether a unit's model is one made (HALO_H3_AI_UNITS: the names wanted,
"grunt,jackal"; else the Covenant's infantry and the Marines) */
/* (h3c_coop_bodies) a co-op player's body made whatever its model's name */
static boolean h3c_any_unit;

H2_ALIGN static boolean h3c_unit_wanted(char const *path)
{
	static char const *const made[] = { "\\grunt\\grunt", "\\jackal\\jackal", "\\brute\\brute", "\\marine\\marine",
		"\\marine_female\\marine_female", "\\dervish\\dervish_ai", "\\elite\\elite", "\\hunter\\hunter" };
	/* (the Flood's and the Sentinels' bipeds, for The Covenant, Cortana and
	Halo: HALO_H3_AI_FLOOD=0 leaves them out, as before) */
	static char const *const flood[] = { "\\floodcombat_human\\floodcombat_human", "\\floodcombat_elite\\floodcombat_elite",
		"\\floodcombat_brute\\floodcombat_brute", "\\floodcarrier\\floodcarrier", "\\flood_infection\\flood_infection",
		"\\sentinel_aggressor\\sentinel_aggressor", "\\flood_ranged\\flood_ranged", "\\flood_stalker\\flood_stalker",
		"\\flood_tank\\flood_tank" };
	char const *setting = getenv("HALO_H3_AI_UNITS");
	char const *last = path ? strrchr(path, '\\') : NULL;
	unsigned long k;

	if (!path || !last)
		return FALSE;
	if (h3c_any_unit)
		return TRUE;
	if (setting && setting[0])
		return strstr(setting, last + 1) != NULL;
	if (!getenv("HALO_H3_AI_FLOOD") || atoi(getenv("HALO_H3_AI_FLOOD")))
	{
		for (k = 0; k < sizeof(flood) / sizeof(flood[0]); k++)
		{
			size_t length = strlen(path), suffix = strlen(flood[k]);

			if (length >= suffix && !strcmp(path + length - suffix, flood[k]))
				return TRUE;
		}
	}
	for (k = 0; k < sizeof(made) / sizeof(made[0]); k++)
	{
		size_t length = strlen(path), suffix = strlen(made[k]);

		if (length >= suffix && !strcmp(path + length - suffix, made[k]))
			return TRUE;
	}
	/* (h3pc7) Halo 3's kinds the missions placed none of: the Brute
	chieftain and the jump pack Brute (a made model's with another role, as
	ODST's: their own bipeds, models and graphs), the Drone ("bugger": its
	graph's flight mode its standing seat, h2_animation.c). HALO_H3_AI_MORE=0:
	not these, as before */
	if (!h3c_odst() && !(getenv("HALO_H3_AI_MORE") && !atoi(getenv("HALO_H3_AI_MORE"))))
	{
		static char const *const more[] = { "\\brute\\brute_chieftain", "\\brute\\brute_jumppack", "\\bugger\\bugger" };

		for (k = 0; k < sizeof(more) / sizeof(more[0]); k++)
		{
			size_t length = strlen(path), suffix = strlen(more[k]);

			if (length >= suffix && !strcmp(path + length - suffix, more[k]))
				return TRUE;
		}
	}
	/* the story's own: Sergeant Johnson's bipeds (120's
	johnson and johnson_boss_squad: a Marine's model and graph with his own
	variants) and 343 Guilty Spark (the monitor: a flier, as the Sentinels).
	Before, 120's squads of them were never made. HALO_H3_AI_HEROES=0: not these */
	if (!h3c_odst() && !(getenv("HALO_H3_AI_HEROES") && !atoi(getenv("HALO_H3_AI_HEROES"))))
	{
		static char const *const heroes[] = { "\\marine\\marine_johnson", "\\marine\\marine_johnson_boss", "\\monitor\\monitor" };

		for (k = 0; k < sizeof(heroes) / sizeof(heroes[0]); k++)
		{
			size_t length = strlen(path), suffix = strlen(heroes[k]);

			if (length >= suffix && !strcmp(path + length - suffix, heroes[k]))
				return TRUE;
		}
	}
	/* (The Ark's landing-zone ODSTs ride the
	opening Pelicans - on a Halo 3 map the ODST unit made too, as on an ODST
	map (the Marine's graph). HALO_H3_AI2_UNLOAD=0: not, as before) */
	if (!h3c_odst() && __extension__ ({ boolean h3_ai2_make_odsts(void); h3_ai2_make_odsts(); }))
	{
		size_t length = strlen(path), suffix = strlen("\\odst\\odst");

		if (length >= suffix && !strcmp(path + length - suffix, "\\odst\\odst"))
			return TRUE;
	}
	/* (ODST: the units that are a made model's with another role - the
	jump pack Brute, the chieftain, the flak Hunter - and the ODSTs and
	police officers, who play the Marine's graph; HALO_ODST_AI_UNITS=0: not these) */
	if (h3c_odst() && !(getenv("HALO_ODST_AI_UNITS") && !atoi(getenv("HALO_ODST_AI_UNITS"))))
	{
		static char const *const odst_made[] = { "\\brute\\brute_jumppack", "\\brute\\brute_chieftain", "\\hunter\\hunter_flak", "\\odst\\odst",
			"\\civilian_police\\civilian_police" };

		for (k = 0; k < sizeof(odst_made) / sizeof(odst_made[0]); k++)
		{
			size_t length = strlen(path), suffix = strlen(odst_made[k]);

			if (length >= suffix && !strcmp(path + length - suffix, odst_made[k]))
				return TRUE;
		}
	}
	boolean h3_survival_asked(void);

	/* (ODST Firefight: the Drone too - Halo 3's made one, its flight its standing seat (h3pc7, above); a third of sc120's
	wave places are Drones'. HALO_ODST_BUGGERS=0: not) */
	if (h3c_odst() && h3_survival_asked() && !(getenv("HALO_ODST_BUGGERS") && !atoi(getenv("HALO_ODST_BUGGERS"))))
	{
		size_t length = strlen(path), suffix = strlen("\\bugger\\bugger");

		if (length >= suffix && !strcmp(path + length - suffix, "\\bugger\\bugger"))
			return TRUE;
	}
	return FALSE;
}

H2_ALIGN static float h3c_real(struct h3_cache *cache, unsigned long address, float fallback)
{
	float value;

	if (!address)
		return fallback;
	value = h3_cache_readf(cache, address);
	return value == value && fabsf(value) < 1.0e6f ? value : fallback;
}

/* (Firefight, h3_survival.c) the points a kill of an actor of this actor variant is worth: its character's metagame points
(ODST's levels; 0 none), kept by variant past the make (h3c is let go after it). The variant's tag name is h3c_tag_name's,
its index last */
static short h3c_variant_points[H3C_MAXIMUM_VARIANTS];

long h3_characters_kill_points(char const *variant_tag_name)
{
	char const *space = variant_tag_name ? strrchr(variant_tag_name, ' ') : NULL;
	long v;

	if (!space || strncmp(variant_tag_name, "h3\\ai\\", 6))
		return 0;
	v = atol(space + 1);
	return v >= 0 && v < H3C_MAXIMUM_VARIANTS ? h3c_variant_points[v] : 0;
}

/* ---------- private code: the gather */

/* a character's property block's first element up its parents (0: none) */
H2_ALIGN static unsigned long h3c_property(struct h3_cache *cache, struct h3c_character const *c, unsigned long field, unsigned long size)
{
	short i;

	for (i = 0; i < c->chain_length; i++)
	{
		struct h3_cache_tag t;
		long count;
		unsigned long elements;

		if (h3_cache_tag_get(cache, c->chain[i], &t) && t.address && h3_cache_block(cache, t.address + field, size, &count, &elements) &&
			count > 0)
		{
			return elements;
		}
	}
	return 0;
}

/* a character's grenades block element (0x3C each, its type at 4)
of grenade type wanted up its parents, else the first one h3c_property gives */
H2_ALIGN static unsigned long h3c_grenades_of_type(struct h3_cache *cache, struct h3c_character const *c, short wanted)
{
	short i;

	for (i = 0; i < c->chain_length; i++)
	{
		struct h3_cache_tag t;
		long count, k;
		unsigned long elements;

		if (h3_cache_tag_get(cache, c->chain[i], &t) && t.address && h3_cache_block(cache, t.address + H3C_CHAR(H3C_CHAR_GRENADES), 0x3C, &count,
			&elements) && count > 0)
		{
			for (k = 0; k < count; k++)
			{
				if ((short)h3_cache_read16(cache, elements + 0x3C * (unsigned long)k + 4) == wanted)
					return elements + 0x3C * (unsigned long)k;
			}
			return elements;
		}
	}
	return c->grenades;
}

/* this engine's actor type for Halo 3's (Halo 2's numbers: the first are
this engine's, 16 the Brute, 18 the Drone) */
H2_ALIGN static short h3c_actor_type(short h3_type)
{
	if (h3_type >= 0 && h3_type < NUMBER_OF_ACTOR_TYPES)
		return h3_type == _actor_player ? _actor_marine : h3_type;
	return h3_type == 16 ? _actor_elite : _actor_grunt;
}

/* the variant's permutations as h3_model_read's look ("region=permutation,...") */
H2_ALIGN static void h3c_look(struct h3_cache *cache, unsigned long hlmt_address, char const *variant, char *look, long look_size)
{
	long count, i, length = 0;
	unsigned long variants;

	look[0] = 0;
	unsigned long variant_size = h3c_odst() ? 0x48 : H3C_VARIANT_SIZE, variant_regions = h3c_odst() ? 0x2C : 0x14;

	if (!h3_cache_block(cache, hlmt_address + H3C_HLMT_VARIANTS, variant_size, &count, &variants))
		return;
	for (i = 0; i < count; i++)
	{
		unsigned long at = variants + variant_size * (unsigned long)i, regions;
		long region_count, r;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, at));

		if (!name || strcmp(name, variant) || !h3_cache_block(cache, at + variant_regions, H3C_VARIANT_REGION_SIZE, &region_count, &regions))
			continue;
		for (r = 0; r < region_count; r++)
		{
			unsigned long region = regions + H3C_VARIANT_REGION_SIZE * (unsigned long)r, permutations;
			long permutation_count;
			char region_name[48], permutation_name[48];

			if (!h3_cache_block(cache, region + 8, H3C_VARIANT_PERMUTATION_SIZE, &permutation_count, &permutations) || permutation_count < 1)
				continue;
			snprintf(region_name, sizeof(region_name), "%s", h3_cache_string(cache, h3_cache_read32(cache, region)));
			snprintf(permutation_name, sizeof(permutation_name), "%s", h3_cache_string(cache, h3_cache_read32(cache, permutations)));
			if (!region_name[0] || !permutation_name[0] || length + (long)strlen(region_name) + (long)strlen(permutation_name) + 3 >= look_size)
				continue;
			length += snprintf(look + length, (size_t)(look_size - length), "%s%s=%s", length ? "," : "", region_name, permutation_name);
		}
		break;
	}
}

/* (h3c_graph_make's, through h3_animation_graph_memo: the level's pixel pack's where it has it) */
struct h3c_graph_context
{
	struct h3_cache *cache;
	struct h3c_species *species;
	long jmad;
	char (*names)[32];
	struct h2_animation_pose *defaults;
	short *parents;
	short node_count;
	char *why;
	long why_size;
	boolean opened;
};

H2_ALIGN static struct h2_graph *h3c_graph_made(void *context)
{
	struct h3c_graph_context *c = context;
	struct h2_graph_source source;
	struct h3_animation_source *opened;
	struct h2_graph *graph;

	opened = c->species->inheriting ? h3_animation_source_open_inheriting(c->cache, c->jmad, &source, c->why, c->why_size) :
		h3_animation_source_open(c->cache, c->jmad, &source, c->why, c->why_size);
	if (!opened)
		return NULL;
	c->opened = TRUE;
	graph = h2_graph_make_from(&source, c->jmad, (char const (*)[32])c->names, c->defaults, c->parents, c->node_count, FALSE, c->why,
		c->why_size);
	h3_animation_source_close(opened);
	return graph;
}

/* a species' graph made on its first biped's nodes */
H2_ALIGN static boolean h3c_graph_make(struct h3_cache *cache, struct h3c_species *species, struct h2w_model const *model)
{
	char names[H2W_MAXIMUM_NODES][32];
	struct h2_animation_pose defaults[H2W_MAXIMUM_NODES];
	short parents[H2W_MAXIMUM_NODES];
	char why[160];
	long n;
	int k;
	struct h3c_graph_context c;

	long jmad = h3_animation_graph_with_animations(cache, species->jmad);

	why[0] = 0;
	memset(names, 0, sizeof(names));
	memset(defaults, 0, sizeof(defaults));
	memset(parents, 0, sizeof(parents));
	for (n = 0; n < model->node_count; n++)
	{
		struct h2w_node const *node = &model->nodes[n];

		snprintf(names[n], sizeof(names[n]), "%s", node->name);
		parents[n] = node->parent;
		for (k = 0; k < 3; k++)
			defaults[n].translation[k] = node->translation[k];
		/* (this engine's convention: conjugated, as h2_biped.c's model_nodes_read) */
		for (k = 0; k < 3; k++)
			defaults[n].rotation[k] = -node->rotation[k];
		defaults[n].rotation[3] = node->rotation[3];
		defaults[n].scale = 1.0f;
	}
	c.cache = cache;
	c.species = species;
	c.jmad = jmad;
	c.names = names;
	c.defaults = defaults;
	c.parents = parents;
	c.node_count = (short)model->node_count;
	c.why = why;
	c.why_size = sizeof(why);
	c.opened = FALSE;
	species->graph = h3_animation_graph_memo(cache, "characters", jmad, species->inheriting ? 1 : 0, (char const (*)[32])names, defaults,
		parents, (short)model->node_count, h3c_graph_made, &c);
	if (!species->graph)
	{
		platform_log("h3 characters: %s: its animation graph: %s", species->name, why[0] ? why : c.opened ? "not made" : "not read");
		return FALSE;
	}
	{
		struct h2_graph_report report;

		h2_graph_report(species->graph, &report);
		platform_log("h3 characters: %s: its graph Halo 3's: %ld animations of %ld, %d seats, %ld classes, %ld slots missing, %ld KB",
			species->name, report.animations, report.h2_animations, (int)report.seats, report.classes, report.missing, report.bytes / 1024);
	}
	return TRUE;
}

/* (HALO_H3_DUMP_HLMT=1, a debug knob) a unit's model's words, its render
model's regions and permutations, its variants' regions, permutations and
their states, its damage info's words - read to find Halo 3's layouts */
H2_ALIGN static void h3c_dump_words(struct h3_cache *cache, char const *what, unsigned long address, unsigned long size)
{
	unsigned long o;

	for (o = 0; o < size; o += 4)
	{
		unsigned long w = h3_cache_read32(cache, address + o);
		char const *text = h3_cache_string(cache, w);
		float f = h3_cache_readf(cache, address + o);

		platform_log("h3 dump: %s +%03lx: %08lx %g %s", what, o, w, f == f && fabsf(f) < 1e7f && fabsf(f) > 1e-6f ? f : 0.0f,
			text && text[0] && w ? text : "");
	}
}

H2_ALIGN static void h3c_dump_hlmt(struct h3_cache *cache, unsigned long hlmt, long mode_tag)
{
	struct h3_cache_tag mode;
	long count, i, j, k;
	unsigned long block;

	if (mode_tag != NONE && h3_cache_tag_get(cache, mode_tag, &mode) && h3_cache_block(cache, mode.address + 0xC, 0x10, &count, &block))
	{
		for (i = 0; i < count; i++)
		{
			long pc;
			unsigned long pb;

			platform_log("h3 dump: mode region %ld %s", i, h3_cache_string(cache, h3_cache_read32(cache, block + 0x10 * i)));
			if (h3_cache_block(cache, block + 0x10 * i + 4, 0x18, &pc, &pb))
			{
				for (j = 0; j < pc; j++)
					platform_log("h3 dump:   permutation %ld %s mesh %d count %d", j, h3_cache_string(cache, h3_cache_read32(cache, pb + 0x18 * j)),
						h3_cache_read16(cache, pb + 0x18 * j + 4), h3_cache_read16(cache, pb + 0x18 * j + 6));
			}
		}
	}
	if (h3_cache_block(cache, hlmt + 0x64, 0x30, &count, &block))
	{
		for (i = 0; i < count; i++)
		{
			long rc;
			unsigned long rb;

			platform_log("h3 dump: variant %ld %s", i, h3_cache_string(cache, h3_cache_read32(cache, block + 0x30 * i)));
			if (!h3_cache_block(cache, block + 0x30 * i + 0x14, 0x14, &rc, &rb))
				continue;
			for (j = 0; j < rc; j++)
			{
				long pc;
				unsigned long pb;

				platform_log("h3 dump:   region %s (model region %d)", h3_cache_string(cache, h3_cache_read32(cache, rb + 0x14 * j)),
					((unsigned char const *)h3_cache_at(cache, rb + 0x14 * j + 4, 1))[0]);
				if (!h3_cache_block(cache, rb + 0x14 * j + 8, 0x18, &pc, &pb))
					continue;
				for (k = 0; k < pc; k++)
				{
					long sc, m;
					unsigned long sb;
					unsigned char const *p = h3_cache_at(cache, pb + 0x18 * k, 0x18);

					platform_log("h3 dump:     permutation %s (model %d flags %x) probability %.3f", h3_cache_string(cache, h3_cache_read32(cache, pb + 0x18 * k)),
						p ? p[4] : -1, p ? p[5] : 0, h3_cache_readf(cache, pb + 0x18 * k + 8));
					if (!h3_cache_block(cache, pb + 0x18 * k + 0xC, 0x20, &sc, &sb))
						continue;
					for (m = 0; m < sc; m++)
					{
						unsigned char const *q = h3_cache_at(cache, sb + 0x20 * m, 0x20);

						platform_log("h3 dump:       state %s model permutation %d flags %x state %d probability %.3f",
							h3_cache_string(cache, h3_cache_read32(cache, sb + 0x20 * m)), q ? (signed char)q[4] : -1, q ? q[5] : 0,
							h3_cache_read16(cache, sb + 0x20 * m + 6), h3_cache_readf(cache, sb + 0x20 * m + 0x1C));
					}
				}
			}
		}
	}
	if (mode_tag != NONE && h3_cache_tag_get(cache, mode_tag, &mode))
	{
		platform_log("h3 dump: mode instance mesh %ld", (long)h3_cache_read32(cache, mode.address + 0x1C));
		if (h3_cache_block(cache, mode.address + 0x20, 0x3C, &count, &block))
		{
			for (i = 0; i < count; i++)
				platform_log("h3 dump: mode instance %ld %s node %ld scale %.2f at %.3f %.3f %.3f", i,
					h3_cache_string(cache, h3_cache_read32(cache, block + 0x3C * i)), (long)h3_cache_read32(cache, block + 0x3C * i + 4),
					h3_cache_readf(cache, block + 0x3C * i + 8), h3_cache_readf(cache, block + 0x3C * i + 0x30),
					h3_cache_readf(cache, block + 0x3C * i + 0x34), h3_cache_readf(cache, block + 0x3C * i + 0x38));
		}
	}
	if (h3_cache_block(cache, hlmt + 0x70, 0x18, &count, &block))
	{
		for (i = 0; i < count; i++)
		{
			long mc;
			unsigned long mb;

			platform_log("h3 dump: hlmt instance group %ld %s choice %ld", i, h3_cache_string(cache, h3_cache_read32(cache, block + 0x18 * i)),
				(long)h3_cache_read32(cache, block + 0x18 * i + 4));
			if (h3_cache_block(cache, block + 0x18 * i + 8, 0x14, &mc, &mb))
			{
				for (j = 0; j < mc; j++)
					platform_log("h3 dump:   member subgroup %ld instances %s probability %.2f masks %08lx %08lx", (long)h3_cache_read32(cache, mb + 0x14 * j),
						h3_cache_string(cache, h3_cache_read32(cache, mb + 0x14 * j + 4)), h3_cache_readf(cache, mb + 0x14 * j + 8),
						h3_cache_read32(cache, mb + 0x14 * j + 0xC), h3_cache_read32(cache, mb + 0x14 * j + 0x10));
			}
		}
	}
	if (h3_cache_block(cache, hlmt + 0x7C, 0x14, &count, &block))
	{
		for (i = 0; i < count; i++)
			platform_log("h3 dump: hlmt material %ld %s section %d material %s", i, h3_cache_string(cache, h3_cache_read32(cache, block + 0x14 * i)),
				h3_cache_read16(cache, block + 0x14 * i + 6), h3_cache_string(cache, h3_cache_read32(cache, block + 0x14 * i + 0xC)));
	}
	if (h3_cache_block(cache, hlmt + 0x88, 4, &count, &block) && count > 0)
	{
		long sc;
		unsigned long sb;

		h3c_dump_words(cache, "damage info", block, 0xA4);
		if (h3_cache_block(cache, block + 0x68, 4, &sc, &sb))
		{
			unsigned long section_size = (unsigned long)(getenv("HALO_H3_DUMP_SECTION") ? atoi(getenv("HALO_H3_DUMP_SECTION")) : 0x2C);

			h3c_dump_words(cache, "damage sections", sb, section_size * (unsigned long)sc);
			for (i = 0; i < sc; i++)
			{
				long rc;
				unsigned long rb;

				if (h3_cache_block(cache, sb + section_size * (unsigned long)i + 0xC, 4, &rc, &rb) && rc > 0)
				{
					char what[64];

					snprintf(what, sizeof(what), "section %ld (%s) responses %ld", i, h3_cache_string(cache, h3_cache_read32(cache, sb + section_size * (unsigned long)i)), rc);
					h3c_dump_words(cache, what, rb, 0x88 * (unsigned long)rc);
				}
			}
		}
	}
}

/* ---------- private code: damage regions (h3pc6)

A Halo 3 character's armor that comes off - a Brute's helmet and power
armor - read from its model (hlmt), as Halo 3 draws and takes it:
- its damage info (0x88, 0xA4 each): sections 0x68 (0x2C each: name, flags
  4 - bit 7 headshotable, bit 9 takes full damage when the shield is
  depleted -, vitality 8, instant responses 0xC, 0x88 each: region 0x40 and
  its new state 0x44, a second region 0x48 / 0x4C, the instance group it
  destroys 0x50);
- its variants (0x64, 0x30 each): regions 0x14 (0x14 each: name,
  permutations 8 - 0x18 each: name, states 0xC, 0x20 each: model
  permutation 4 (-1 none drawn), state 6), instance group 0x2C;
- its instance groups (0x70, 0x18 each: name, choice 4 - 0 one member by
  probability, 1 all -, members 8, 0x1C each: subgroup 0, probability 8,
  placement masks 0xC): the render model's instance placements drawn - a
  Brute's shoulder, thigh, knee and shin guards, gauntlets, hand guards.
Made as this engine's: each region a response takes to a state its
variants draw nothing for is a region of the biped's model (0 the body)
with a "~damaged" permutation that draws nothing, the pieces its response's
instance group destroys in it; the collision model's region of that name,
its threshold the section's vitality (of the body's), the head node's when
the section is headshotable, flagged when the section takes full damage
as the shield is depleted (damage.c: destroyed with it - a Brute's armor
and helmet as its power armor goes). The one-of instance groups are chosen
once a variant. HALO_H3_DAMAGE_REGIONS=0: one region, no pieces, nothing
popped (as before). */

/* a look's ("region=permutation,...") value for key, the last one named */
H2_ALIGN static boolean h3c_look_value(char const *look, char const *key, char *out, unsigned long size)
{
	char const *at = look;
	unsigned long length = (unsigned long)strlen(key);
	boolean found = FALSE;

	while (at && *at)
	{
		char const *comma = strchr(at, ',');
		unsigned long item = comma ? (unsigned long)(comma - at) : (unsigned long)strlen(at);

		if (item > length + 1 && at[length] == '=' && !strncmp(at, key, length) && item - length - 1 < size)
		{
			memcpy(out, at + length + 1, item - length - 1);
			out[item - length - 1] = 0;
			found = TRUE;
		}
		at = comma ? comma + 1 : NULL;
	}
	return found;
}

H2_ALIGN static boolean h3c_damage_regions_wanted(void)
{
	char const *setting = getenv("HALO_H3_DAMAGE_REGIONS");

	return !h3c_odst() && (!setting || atoi(setting) != 0);
}

/* an instance group's placements into mask (all: every member, whatever
its choice; seed: the one-of choices') */
H2_ALIGN static void h3c_group_mask(struct h3_cache *cache, unsigned long hlmt, long group, boolean all, unsigned long *seed,
	unsigned long mask[2], int depth)
{
	long count, member_count, k, chosen = NONE;
	unsigned long groups, members, at;

	if (depth > 8 || group < 0 || !h3_cache_block(cache, hlmt + 0x70, 0x18, &count, &groups) || group >= count)
		return;
	at = groups + 0x18 * (unsigned long)group;
	if (!h3_cache_block(cache, at + 8, 0x1C, &member_count, &members) || member_count < 1)
		return;
	if (!all && h3_cache_read32(cache, at + 4) == 0)
	{
		float total = 0.0f, roll;

		for (k = 0; k < member_count; k++)
			total += h3c_real(cache, members + 0x1C * (unsigned long)k + 8, 0.0f);
		*seed = *seed * 1103515245UL + 12345UL;
		roll = (float)((*seed >> 8) & 0xFFFF) / 65536.0f * (total > 1.0f ? total : 1.0f);
		for (k = 0; k < member_count && chosen == NONE; k++)
		{
			float probability = h3c_real(cache, members + 0x1C * (unsigned long)k + 8, 0.0f);

			if (roll < probability)
				chosen = k;
			roll -= probability;
		}
		/* (the probabilities short of one: none of them, that often) */
		if (chosen == NONE)
			return;
	}
	for (k = 0; k < member_count; k++)
	{
		unsigned long member = members + 0x1C * (unsigned long)k;
		long subgroup = (long)h3_cache_read32(cache, member);

		if (chosen != NONE && k != chosen)
			continue;
		if (subgroup >= 0)
			h3c_group_mask(cache, hlmt, subgroup, all, seed, mask, depth + 1);
		else
		{
			mask[0] |= h3_cache_read32(cache, member + 0xC);
			mask[1] |= h3_cache_read32(cache, member + 0x10);
		}
	}
}

/* a model variant's address (0: none of that name) */
H2_ALIGN static unsigned long h3c_variant_at(struct h3_cache *cache, unsigned long hlmt, char const *variant)
{
	long count, i;
	unsigned long variants;

	if (!h3_cache_block(cache, hlmt + H3C_HLMT_VARIANTS, H3C_VARIANT_SIZE, &count, &variants))
		return 0;
	for (i = 0; i < count; i++)
	{
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, variants + H3C_VARIANT_SIZE * (unsigned long)i));

		if (name && !strcmp(name, variant))
			return variants + H3C_VARIANT_SIZE * (unsigned long)i;
	}
	return 0;
}

/* whether a variant's region (its first permutation) draws nothing in a
damage state (a state of its with no model permutation) */
H2_ALIGN static boolean h3c_variant_region_gone(struct h3_cache *cache, unsigned long variant, char const *region)
{
	long count, i, permutation_count, state_count, k;
	unsigned long regions, permutations, states;

	if (!variant || !h3_cache_block(cache, variant + 0x14, H3C_VARIANT_REGION_SIZE, &count, &regions))
		return FALSE;
	for (i = 0; i < count; i++)
	{
		unsigned long at = regions + H3C_VARIANT_REGION_SIZE * (unsigned long)i;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, at));

		if (!name || strcmp(name, region) || !h3_cache_block(cache, at + 8, H3C_VARIANT_PERMUTATION_SIZE, &permutation_count, &permutations) ||
			permutation_count < 1 || !h3_cache_block(cache, permutations + 0xC, 0x20, &state_count, &states))
		{
			continue;
		}
		for (k = 0; k < state_count; k++)
		{
			unsigned char const *state = h3_cache_at(cache, states + 0x20 * (unsigned long)k, 8);

			if (state && (signed char)state[4] < 0 && read16(state + 6) >= 1)
				return TRUE;
		}
	}
	return FALSE;
}

/* a species' damage regions from its model's damage sections */
H2_ALIGN static void h3c_damage_regions_read(struct h3_cache *cache, struct h3c_species *species, unsigned long hlmt)
{
	long info_count, section_count, i, k, response_count;
	unsigned long info, sections, responses;
	int side;

	species->region_count = 1;
	snprintf(species->region_names[0], 32, "body");
	if (!h3c_damage_regions_wanted() || !h3_cache_block(cache, hlmt + 0x88, 0xA4, &info_count, &info) || info_count < 1 ||
		!h3_cache_block(cache, info + 0x68, 0x2C, &section_count, &sections))
	{
		return;
	}
	for (i = 0; i < section_count; i++)
	{
		unsigned long section = sections + 0x2C * (unsigned long)i;
		unsigned long flags = h3_cache_read32(cache, section + 4);
		float vitality = h3c_real(cache, section + 8, 0.0f);

		if (!h3_cache_block(cache, section + 0xC, 0x88, &response_count, &responses))
			continue;
		for (k = 0; k < response_count; k++)
		{
			unsigned long response = responses + 0x88 * (unsigned long)k;
			short group = h3_cache_read16(cache, response + 0x50);

			for (side = 0; side < 2; side++)
			{
				char const *name = h3_cache_string(cache, h3_cache_read32(cache, response + (side ? 0x48 : 0x40)));
				short state = h3_cache_read16(cache, response + (side ? 0x4C : 0x44)), r;

				/* (a section that goes with the shield, or takes an instance
				group of pieces with it: a Brute's power armor and helmet. A
				Marine's and a Grunt's helmet sections are left as they were -
				made a region, a Marine's helmet went undrawn in Sierra 117's
				opening views, cause not found) */
				if (!name || !name[0] || state < 1 || (!(flags & (1UL << 9)) && group < 0))
					continue;
				for (r = 1; r < species->region_count && strcmp(species->region_names[r], name); r++)
					;
				if (r == species->region_count)
				{
					if (species->region_count >= H3C_DAMAGE_REGIONS)
						continue;
					species->region_count++;
					snprintf(species->region_names[r], 32, "%s", name);
					snprintf(species->section_names[r], 32, "%s", h3_cache_string(cache, h3_cache_read32(cache, section)));
					species->region_threshold[r] = vitality > 0.0f && vitality < 1.0f ? vitality : 0.0f;
				}
				species->region_with_shield[r] |= (flags & (1UL << 9)) != 0;
				species->region_head[r] |= (flags & (1UL << 7)) != 0;
				if (!side && group >= 0)
				{
					unsigned long seed = 0;

					h3c_group_mask(cache, hlmt, group, TRUE, &seed, species->region_pieces[r], 0);
				}
			}
		}
	}
	for (i = 1; i < species->region_count; i++)
		platform_log("h3 characters: %s: damage region %ld %s (section %s): threshold %.2f%s%s, pieces %08lx:%08lx", species->name, i,
			species->region_names[i], species->section_names[i], species->region_threshold[i],
			species->region_with_shield[i] ? ", gone with the shield" : "", species->region_head[i] ? ", the head's" : "",
			species->region_pieces[i][0], species->region_pieces[i][1]);
}

/* the biped's model in its species' damage regions: region 0 the body and
what no damage takes, each other region its mesh and pieces - in its
"base" permutation alone where the variant draws nothing once it is
damaged, its "~damaged" none. FALSE: not made so */
H2_ALIGN static boolean h3c_biped_regions_add(struct build *build, struct h3_cache *cache, struct h3c_species const *species,
	struct h3c_biped *biped, unsigned long hlmt, char const *look)
{
	struct h3_cache_tag mode;
	unsigned long variant = h3c_variant_at(cache, hlmt, biped->variant), mode_regions, mask[2] = { 0, 0 }, taken[2] = { 0, 0 };
	unsigned long seed = 2166136261UL;
	long mode_region_count = 0, i, k, before;
	char names[16][32];
	short r;
	boolean any = FALSE;

	if (!h3_cache_tag_get(cache, species->mode, &mode) || !h3_cache_block(cache, mode.address + 0xC, 0x10, &mode_region_count, &mode_regions))
		return FALSE;
	if (mode_region_count > 16)
		mode_region_count = 16;
	for (i = 0; i < mode_region_count; i++)
		snprintf(names[i], 32, "%s", h3_cache_string(cache, h3_cache_read32(cache, mode_regions + 0x10 * (unsigned long)i)));
	/* (the variant's pieces: its one-of choices by its name) */
	for (k = 0; biped->variant[k]; k++)
		seed = (seed ^ (unsigned char)biped->variant[k]) * 16777619UL;
	if (variant)
		h3c_group_mask(cache, hlmt, (long)h3_cache_read32(cache, variant + 0x2C), FALSE, &seed, mask, 0);
	for (r = 1; r < species->region_count; r++)
	{
		taken[0] |= species->region_pieces[r][0];
		taken[1] |= species->region_pieces[r][1];
	}
	for (r = 0; r < species->region_count; r++)
	{
		char region_look[640], wanted[48];
		long length = 0, made_region;
		boolean gone = r > 0 && h3c_variant_region_gone(cache, variant, species->region_names[r]);
		unsigned long pieces[2];
		int pass;

		made_region = h2w_model_region(&biped->model, species->region_names[r]);
		if (made_region == NONE)
			return FALSE;
		if (r > 0)
			h2w_model_permutation(&biped->model, made_region, "~damaged");
		for (pass = 0; pass < 2; pass++)
		{
			long markers = biped->model.marker_count;

			/* (pass 0: its regions' meshes and, in region 0, the pieces no
			damage takes; pass 1: the pieces its response takes) */
			length = 0;
			region_look[0] = 0;
			if (r == 0 && pass == 0)
			{
				length = snprintf(region_look, sizeof(region_look), "%s", look);
				for (k = 1; k < species->region_count; k++)
					length += snprintf(region_look + length, sizeof(region_look) - (size_t)length, "%s%s=-", length ? "," : "",
						species->region_names[k]);
				pieces[0] = mask[0] & ~taken[0];
				pieces[1] = mask[1] & ~taken[1];
			}
			else if (r == 0)
				continue;
			else
			{
				for (k = 0; k < mode_region_count; k++)
				{
					if (pass == 0 && !strcmp(names[k], species->region_names[r]) && h3c_look_value(look, names[k], wanted, sizeof(wanted)))
						length += snprintf(region_look + length, sizeof(region_look) - (size_t)length, "%s%s=%s", length ? "," : "", names[k], wanted);
					else
						length += snprintf(region_look + length, sizeof(region_look) - (size_t)length, "%s%s=-", length ? "," : "", names[k]);
				}
				pieces[0] = pass ? mask[0] & species->region_pieces[r][0] : 0;
				pieces[1] = pass ? mask[1] & species->region_pieces[r][1] : 0;
				if (pass == 0 && !h3c_look_value(look, species->region_names[r], wanted, sizeof(wanted)))
					continue;
				if (pass == 1 && !pieces[0] && !pieces[1])
					continue;
			}
			if (pieces[0] || pieces[1])
				length += snprintf(region_look + length, sizeof(region_look) - (size_t)length, ",instances=%08lx:%08lx", pieces[0], pieces[1]);
			before = biped->model.made.part_count;
			if (h3w_model_add_look(build, &biped->model, cache, species->mode, NULL, NULL, region_look, H2W_MAXIMUM_NODES))
				any = TRUE;
			/* (the markers once, the first read's) */
			if (r > 0 || pass > 0)
				biped->model.marker_count = markers;
			for (k = before; k < biped->model.made.part_count; k++)
			{
				biped->model.made.parts[k].region = (unsigned char)made_region;
				biped->model.made.parts[k].permutation = (unsigned char)(r == 0 ? 0 : pass == 1 || gone ? 0 : MODEL_PERMUTATION_ALL);
			}
			if (getenv("HALO_H3_AI_DEBUG"))
				platform_log("h3 characters: %s: region %d %s pass %d: look '%s': %ld parts%s", biped->name, (int)r, species->region_names[r], pass,
					region_look, biped->model.made.part_count - before, gone ? " (gone when damaged)" : "");
		}
	}
	return any;
}

/* the biped of a Halo 3 unit in a model variant (made the first time);
NONE if it cannot be */
H2_ALIGN static short h3c_biped_for(struct build *build, struct h3_cache *cache, long bipd, char const *variant)
{
	struct h3_cache_tag bt, ht;
	struct h3c_species *species = NULL;
	struct h3c_biped *biped;
	long hlmt;
	short i, s;
	char look[512];
	char const *path = h3_cache_tag_name(cache, bipd);

	if (bipd == NONE || !h3_cache_tag_get(cache, bipd, &bt) || bt.group_tag != 'bipd' || !bt.address || !h3c_unit_wanted(path))
		return NONE;
	/* (a variant the model has not: its default one, the object's at 0x30) */
	if (!variant || !variant[0])
		variant = h3_cache_string(cache, h3_cache_read32(cache, bt.address + 0x30));
	if (!variant)
		variant = "";
	for (i = 0; i < h3c.biped_count; i++)
	{
		if (h3c.bipeds[i]->bipd == bipd && !strcmp(h3c.bipeds[i]->variant, variant))
			return i;
	}
	hlmt = h3_cache_reference(cache, bt.address + H3C_BIPD_HLMT);
	if (hlmt == NONE || !h3_cache_tag_get(cache, hlmt, &ht) || !ht.address || h3c.biped_count >= H3C_MAXIMUM_BIPEDS)
		return NONE;
	for (s = 0; s < h3c.failed_count; s++)
	{
		if (h3c.failed[s] == hlmt)
			return NONE;
	}
	for (s = 0; s < h3c.species_count; s++)
	{
		if (h3c.species[s].hlmt == hlmt)
			species = &h3c.species[s];
	}
	if (!species)
	{
		char const *last = path ? strrchr(path, '\\') : NULL;

		if (h3c.species_count >= H3C_MAXIMUM_SPECIES)
			return NONE;
		species = &h3c.species[h3c.species_count];
		memset(species, 0, sizeof(*species));
		species->hlmt = hlmt;
		species->mode = h3_cache_reference(cache, ht.address + H3C_HLMT_MODE);
		species->coll = h3_cache_reference(cache, ht.address + H3C_HLMT_COLL);
		species->jmad = h3_cache_reference(cache, ht.address + H3C_HLMT_JMAD);
		species->first_biped = NONE;
		snprintf(species->name, sizeof(species->name), "%s", last ? last + 1 : "unit");
		if (species->mode == NONE || species->jmad == NONE)
		{
			platform_log("h3 characters: %s: no model or no graph: not made", species->name);
			return NONE;
		}
		h3c.species_count++;
	}
	s = (short)(species - h3c.species);
	biped = calloc(1, sizeof(*biped));
	if (!biped)
		return NONE;
	biped->species = s;
	biped->bipd = bipd;
	snprintf(biped->variant, sizeof(biped->variant), "%s", variant);
	snprintf(biped->name, sizeof(biped->name), "%s %s", species->name, variant[0] ? variant : "default");
	h3c_look(cache, ht.address, variant, look, sizeof(look));
	if (getenv("HALO_H3_DUMP_HLMT") && species->first_biped == NONE && !species->dumped)
	{
		species->dumped = TRUE;
		platform_log("h3 dump: %s (%s)", species->name, path);
		h3c_dump_hlmt(cache, ht.address, species->mode);
	}
	h2w_model_begin(&biped->model);
	biped->model.regioned = FALSE;
	{
		char unit[96];

		snprintf(unit, sizeof(unit), "the Halo 3 character %s (its model and graph)", biped->name);
		h2_build_heap_unit(unit);
	}
	if (!species->region_count)
		h3c_damage_regions_read(cache, species, ht.address);
	if (!(species->region_count > 1 ? h3c_biped_regions_add(build, cache, species, biped, ht.address, look) :
		h3w_model_add_look(build, &biped->model, cache, species->mode, NULL, NULL, look[0] ? look : NULL, H2W_MAXIMUM_NODES)) ||
		!h2w_model_finish(build, &biped->model))
	{
		platform_log("h3 characters: %s: its model could not be read: not made", biped->name);
		free(biped);
		goto failed;
	}
	/* (its graph: the species', made on the first biped's nodes - every
	variant of a model has the same) */
	if (!species->graph)
	{
		if (species->first_biped != NONE || !h3c_graph_make(cache, species, &biped->model))
		{
			free(biped);
			goto failed;
		}
		species->first_biped = h3c.biped_count;
	}
	/* its pill and camera (plausible ones alone: the kit biped's else) */
	{
		unsigned long pill = h3c_odst() ? 0x3A8 : H3C_BIPD_PILL, camera = h3c_odst() ? 0x310 : H3C_BIPD_CAMERA;

		biped->standing = h3_cache_readf(cache, bt.address + pill);
		biped->crouching = h3_cache_readf(cache, bt.address + pill + 4);
		biped->radius = h3_cache_readf(cache, bt.address + pill + 8);
		biped->camera_standing = h3_cache_readf(cache, bt.address + camera);
		biped->camera_crouching = h3_cache_readf(cache, bt.address + camera + (h3c_odst() ? 8 : 4));
	}
	if (getenv("HALO_H3_AI_DEBUG"))
	{
		long k;

		for (k = 0; k < biped->model.marker_count; k++)
			platform_log("h3 characters: %s: marker '%s' node %d", biped->name, biped->model.markers[k].name, (int)biped->model.markers[k].node);
	}
	platform_log("h3 characters: %s (%s): %ld nodes, %ld markers, look '%s', pill %.2f/%.2f radius %.2f, camera %.2f/%.2f", biped->name,
		path, biped->model.node_count, biped->model.marker_count, look, biped->standing, biped->crouching, biped->radius,
		biped->camera_standing, biped->camera_crouching);
	/* (its unit's melee damage effect, bipd 0x1A8 - the Hunter's cannon reads the same field, h3_weapons.c; ODST's
	layout is not known here) */
	if (!h3c_odst() && h3c_melee_count < (long)NUMBEROF(h3c_melee))
	{
		float hit[4];
		unsigned long flags;
		long jpt = h3_cache_reference(cache, bt.address + 0x1A8);

		if (h3w_damage_read(cache, jpt, hit, &flags, NULL, 0) && hit[2] > 0.0f)
		{
			snprintf(h3c_melee[h3c_melee_count].name, sizeof(h3c_melee[h3c_melee_count].name), "%s", biped->name);
			h3c_melee[h3c_melee_count].damage[0] = hit[0];
			h3c_melee[h3c_melee_count].damage[1] = hit[1];
			h3c_melee[h3c_melee_count].damage[2] = hit[2];
			h3c_melee_count++;
			platform_log("h3 characters: %s: its own melee damage %s: %.1f, %.1f..%.1f", biped->name, h3_cache_tag_name(cache, jpt),
				hit[0], hit[1], hit[2]);
		}
	}
	if (h3c_made_count < (long)NUMBEROF(h3c_made))
	{
		snprintf(h3c_made[h3c_made_count].name, sizeof(h3c_made[h3c_made_count].name), "%s", biped->name);
		snprintf(h3c_made[h3c_made_count].path, sizeof(h3c_made[h3c_made_count].path), "%s", path);
		h3c_made_count++;
	}
	h3c.bipeds[h3c.biped_count] = biped;
	return h3c.biped_count++;

failed:
	/* (a model none of whose bipeds was made: no tags of its own, not tried again) */
	if (species->first_biped == NONE && species == &h3c.species[h3c.species_count - 1])
	{
		if (h3c.failed_count < H3C_MAXIMUM_SPECIES)
			h3c.failed[h3c.failed_count++] = hlmt;
		h3c.species_count--;
	}
	return NONE;
}

/* ---------- the co-op players' bodies

In Halo 3's campaign co-op the second player is the Arbiter and the third and
fourth are Elites: every mission's map holds their player bipeds,
objects\characters\dervish\dervish and objects\characters\elite\elite_sp,
beside the Chief's. In a co-op game (local or network: every machine makes
the same tags) they are made here as the mission's characters are - their
own models, graphs, sizes and cameras -, named h3\characters\coop_dervish
and coop_elite_sp, and a co-op player spawns as its own (h3_appearance.c).
Which body each player takes (the second the Arbiter, the third and fourth
the Elite) is a STAND-IN: the globals' player representations are not read
here yet. HALO_H3_COOP_BODIES=0: every player the Chief, as before */
#define H3C_COOP_BODIES 2
static short h3c_coop_bipeds[H3C_COOP_BODIES] = { NONE, NONE };
static long h3c_coop_bipds[H3C_COOP_BODIES] = { NONE, NONE };

H2_ALIGN static void h3c_coop_bodies(struct build *build, struct h3_cache *cache)
{
	static char const *const paths[H3C_COOP_BODIES] = { "objects\\characters\\dervish\\dervish", "objects\\characters\\elite\\elite_sp" };
	static char const *const names[H3C_COOP_BODIES] = { "coop_dervish", "coop_elite_sp" };
	boolean h3_coop_level_wanted(void);
	short k;

	for (k = 0; k < H3C_COOP_BODIES; k++)
		h3c_coop_bipeds[k] = NONE, h3c_coop_bipds[k] = NONE;
	if (h3c_odst() || !h3c.squad_count || !h3_coop_level_wanted() || (getenv("HALO_H3_COOP_BODIES") && !atoi(getenv("HALO_H3_COOP_BODIES"))))
		return;
	for (k = 0; k < H3C_COOP_BODIES; k++)
	{
		long bipd = h3_cache_find_tag(cache, 'bipd', paths[k]);
		short b;

		if (bipd == NONE)
		{
			platform_log("h3 characters: co-op body %s: not in this map", paths[k]);
			continue;
		}
		h3c_any_unit = TRUE;
		b = h3c_biped_for(build, cache, bipd, NULL);
		h3c_any_unit = FALSE;
		if (b == NONE)
		{
			platform_log("h3 characters: co-op body %s: not made", paths[k]);
			continue;
		}
		snprintf(h3c.bipeds[b]->name, sizeof(h3c.bipeds[b]->name), "%s", names[k]);
		h3c_coop_bipeds[k] = b;
		h3c_coop_bipds[k] = bipd;
		platform_log("h3 characters: co-op body %s made: h3\\characters\\%s", paths[k], names[k]);
	}
}

/* (h3_sandbox.c) a co-op body's biped among the characters' tags (NONE: none), and the map's biped it is */
H2_ALIGN static long h3c_coop_body(short k, long *bipd)
{
	if (k < 0 || k >= H3C_COOP_BODIES || h3c_coop_bipeds[k] == NONE || !h3c.gathered)
		return NONE;
	if (bipd)
		*bipd = h3c_coop_bipds[k];
	return (long)h3c_coop_bipeds[k];
}

/* a character of the map gathered (its index, NONE) */
H2_ALIGN static short h3c_character_for(struct build *build, struct h3_cache *cache, long tag)
{
	struct h3c_character *c;
	long unit = NONE, at = tag;
	char const *variant = NULL;
	short i;

	if (tag == NONE)
		return NONE;
	for (i = 0; i < h3c.character_count; i++)
	{
		if (h3c.characters[i].tag == tag)
			return i;
	}
	if (h3c.character_count >= H3C_MAXIMUM_CHARACTERS)
		return NONE;
	c = &h3c.characters[h3c.character_count];
	memset(c, 0, sizeof(*c));
	c->tag = tag;
	snprintf(c->name, sizeof(c->name), "%s", h3_cache_tag_name(cache, tag));
	/* its parents; its unit and model variant the first up the chain */
	while (at != NONE && c->chain_length < H3C_MAXIMUM_CHAIN)
	{
		struct h3_cache_tag t;
		long count;
		unsigned long elements;
		short k;

		for (k = 0; k < c->chain_length && c->chain[k] != at; k++)
			;
		if (k < c->chain_length || !h3_cache_tag_get(cache, at, &t) || t.group_tag != 'char' || !t.address)
			break;
		c->chain[c->chain_length++] = at;
		if (unit == NONE)
			unit = h3_cache_reference(cache, t.address + H3C_CHAR_UNIT);
		if (!variant && h3_cache_block(cache, t.address + H3C_CHAR_VARIANTS, 0x14, &count, &elements) && count > 0)
			variant = h3_cache_string(cache, h3_cache_read32(cache, elements));
		at = h3_cache_reference(cache, t.address + H3C_CHAR_PARENT);
	}
	c->general = h3c_property(cache, c, H3C_CHAR_GENERAL, 0x1C);
	c->vitality = h3c_property(cache, c, H3C_CHAR_VITALITY, 0x80);
	c->perception = h3c_property(cache, c, H3C_CHAR_PERCEPTION, 0x2C);
	c->movement = h3c_property(cache, c, H3C_CHAR_MOVEMENT, 0x2C);
	c->charge = h3c_property(cache, c, H3C_CHAR_CHARGE, 0x7C);
	c->look = h3c_property(cache, c, H3C_CHAR_LOOK, 0x50);
	c->engage = h3c_property(cache, c, H3C_CHAR_ENGAGE, 0x28);
	c->evasion = h3c_property(cache, c, H3C_CHAR_EVASION, 0x14);
	c->cover = h3c_property(cache, c, H3C_CHAR_COVER, 0x54);
	c->retreat = h3c_property(cache, c, H3C_CHAR_RETREAT, 0x58);
	c->search = h3c_property(cache, c, H3C_CHAR_SEARCH, 0x20);
	c->grenades = h3c_property(cache, c, H3C_CHAR(H3C_CHAR_GRENADES), 0x3C);
	/* (ODST: the metagame properties - flags 0, unit type 1, classification 2, points 4: sc120's grunt 10, jackal
	15, brute 20, elite 50, hunter and brute chieftain 150 -, the first up the parents) */
	if (h3c_odst())
	{
		unsigned long metagame = h3c_property(cache, c, H3C_CHAR(H3C_CHAR_METAGAME), 8);

		c->kill_points = metagame ? h3_cache_read16(cache, metagame + 4) : 0;
		if (c->kill_points < 0)
			c->kill_points = 0;
		if (getenv("HALO_H3_SURVIVAL_LOG") && atoi(getenv("HALO_H3_SURVIVAL_LOG")))
			platform_log("h3 characters: %s: %d points a kill (metagame %lx)", c->name, (int)c->kill_points, metagame);
	}
	c->h3_type = c->general ? h3_cache_read16(cache, c->general + 4) : 7;
	c->ce_type = h3c_actor_type(c->h3_type);
	c->team = c->ce_type == _actor_marine || c->ce_type == _actor_crew ? H3C_TEAM_HUMAN : H3C_TEAM_COVENANT;
	/* (the Arbiter and his Elites are the player's side in Halo 3) */
	if (strstr(c->name, "\\dervish\\") || strstr(c->name, "\\elite\\"))
		c->team = H3C_TEAM_HUMAN;
	/* (Halo 3's flood types - combat, infection, carrier forms, the pure
	forms 19..22 - the Flood's team, the Sentinels theirs; HALO_H3_AI_FLOOD=0:
	the Covenant's, as before) */
	if (!getenv("HALO_H3_AI_FLOOD") || atoi(getenv("HALO_H3_AI_FLOOD")))
	{
		if (c->h3_type == 9 || c->h3_type == 10 || c->h3_type == 11 || (c->h3_type >= 19 && c->h3_type <= 22))
			c->team = H3C_TEAM_FLOOD;
		else if (c->h3_type == 13)
			c->team = H3C_TEAM_SENTINEL;
	}
	c->biped = h3c_biped_for(build, cache, unit, variant);
	if (getenv("HALO_H3_AI_DEBUG"))
		platform_log("h3 characters: character %s: type %d (this engine's %d), team %d, unit %s variant '%s' -> biped %d", c->name,
			(int)c->h3_type, (int)c->ce_type, (int)c->team, unit != NONE ? h3_cache_tag_name(cache, unit) : "(none)", variant ? variant : "",
			(int)c->biped);
	return h3c.character_count++;
}

/* a character's weapons properties for a weapon (that weapon's entry up
the chain, else the chain's first entry; 0 none) */
H2_ALIGN static unsigned long h3c_weapon_properties(struct h3_cache *cache, struct h3c_character const *c, long weapon, long *default_weapon)
{
	unsigned long first = 0;
	short i;

	if (default_weapon)
		*default_weapon = NONE;
	for (i = 0; i < c->chain_length; i++)
	{
		struct h3_cache_tag t;
		long count, k;
		unsigned long elements;

		if (!h3_cache_tag_get(cache, c->chain[i], &t) || !t.address ||
			!h3_cache_block(cache, t.address + H3C_CHAR(H3C_CHAR_WEAPONS), H3C_CHAR_WEAPON_SIZE, &count, &elements))
		{
			continue;
		}
		for (k = 0; k < count; k++)
		{
			unsigned long at = elements + H3C_CHAR_WEAPON_SIZE * (unsigned long)k;
			long tag = h3_cache_reference(cache, at + 4);

			if (!first)
			{
				first = at;
				if (default_weapon)
					*default_weapon = tag;
			}
			if (weapon != NONE && tag == weapon)
				return at;
		}
	}
	return first;
}

H2_ALIGN static short h3c_variant_for(struct h3_cache *cache, short character, long weapon)
{
	short i;

	if (character == NONE)
		return NONE;
	if (weapon == NONE)
		h3c_weapon_properties(cache, &h3c.characters[character], NONE, &weapon);
	for (i = 0; i < h3c.variant_count; i++)
	{
		if (h3c.variants[i].character == character && h3c.variants[i].weapon == weapon)
			return i;
	}
	if (h3c.variant_count >= H3C_MAXIMUM_VARIANTS)
	{
		for (i = 0; i < h3c.variant_count; i++)
		{
			if (h3c.variants[i].character == character)
				return i;
		}
		return NONE;
	}
	h3c.variants[h3c.variant_count].character = character;
	h3c_variant_points[h3c.variant_count] = h3c.characters[character].kill_points;
	h3c.variants[h3c.variant_count].weapon = weapon;
	return h3c.variant_count++;
}

/* a palette's entry's tag (NONE) */
/* whether a vehicle tag is a dropship's (h3_campaign_vehicles.inc's
Phantom and Pelican: its name's last part) */
H2_ALIGN static boolean h3c_dropship_name(char const *name)
{
	char const *last = name ? strrchr(name, '\\') : NULL;

	last = last ? last + 1 : name;
	return last && (!strcmp(last, "phantom") || !strcmp(last, "pelican"));
}

H2_ALIGN static long h3c_palette(struct h3_cache *cache, unsigned long scenario, unsigned long field, short index)
{
	long count;
	unsigned long elements;

	if (index < 0 || !h3_cache_block(cache, scenario + H3C_AT(field), 0x10, &count, &elements) || index >= count)
		return NONE;
	return h3_cache_reference(cache, elements + 0x10 * (unsigned long)index);
}

H2_ALIGN static void h3c_free(void)
{
	short i;

	h3p_free();
	for (i = 0; i < h3c.biped_count; i++)
		free(h3c.bipeds[i]);
	for (i = 0; i < h3c.species_count; i++)
		h2_graph_free(h3c.species[i].graph);
	free(h3c.squads);
	memset(&h3c, 0, sizeof(h3c));
	h3c.template_character = h3c.template_weapon = NONE;
}

/* the weapons the mission's squads may hold (the scenario's weapon palette's
paths: the sandbox makes them with the level's own) */
H2_ALIGN static long h3c_weapon_paths(struct h3_cache *cache, struct h3_sandbox_palettes const *palettes, char const **paths, long room)
{
	long count, i, n = 0;
	unsigned long elements;

	if (!h3c_on() || !cache || !palettes->scenario ||
		!h3_cache_block(cache, palettes->scenario + H3C_AT(H3C_SCNR_WEAPON_PALETTE), 0x10, &count, &elements))
	{
		return 0;
	}
	for (i = 0; i < count && n < room; i++)
	{
		long tag = h3_cache_reference(cache, elements + 0x10 * (unsigned long)i);
		char const *name = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;

		if (name && name[0])
			paths[n++] = name;
	}
	return n;
}

/* (ODST) the Firefight round and set ranges of the fire team (or spawn point) whose place h3c_odst_location adds next: a spawn
condition's words 2..5 (the ODST decomp ee05873, squad_definitions.h s_odst_spawn_conditions: a difficulty mask, then the round
range, then the set range) */
static short h3c_odst_conditions[4];

H2_ALIGN static void h3c_odst_conditions_read(struct h3_cache *cache, unsigned long conditions)
{
	int k;

	for (k = 0; k < 4; k++)
		h3c_odst_conditions[k] = conditions ? (short)h3_cache_read16(cache, conditions + 4 + 2 * (unsigned long)k) : 0;
}

/* (ODST) a starting location of the squad being gathered: its character and
weapon by the palettes' indices, at a place; whether it was kept */
H2_ALIGN static boolean h3c_odst_location(struct build *build, struct h3_cache *cache, struct h3_sandbox_palettes const *palettes,
	struct h3c_squad *s, float const *position, float facing, short character_index, short weapon_index, long *outside)
{
	struct h3c_location *o = &s->locations[s->location_count];
	short character, variant;
	/* (a squad template's: its tags themselves - h3c_odst_template's -, not the palettes' indices) */
	long character_tag = h3c.template_character != NONE ? h3c.template_character :
		h3c_palette(cache, palettes->scenario, H3C_SCNR_CHARACTERS, character_index);
	long weapon_tag = h3c.template_character != NONE ? h3c.template_weapon :
		h3c_palette(cache, palettes->scenario, H3C_SCNR_WEAPON_PALETTE, weapon_index);

	if (s->location_count >= H3C_MAXIMUM_LOCATIONS)
		return FALSE;
	memcpy(o->position, position, 12);
	o->facing = facing;
	if (palettes->in_level && !palettes->in_level(palettes->context, o->position))
	{
		if (getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG")) && !*outside)
			platform_log("odst squad %s: outside the structure BSP at %.1f %.1f %.1f", s->name, o->position[0], o->position[1], o->position[2]);
		(*outside)++;
		return FALSE;
	}
	character = h3c_character_for(build, cache, character_tag);
	if (character == NONE || h3c.characters[character].biped == NONE)
	{
		if (getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG")))
		{
			long tag = character_tag;

			platform_log("odst squad %s: a starting location's character not made: %s (%s)", s->name, tag != NONE ? h3_cache_tag_name(cache, tag) : "none",
				character == NONE ? "no character" : "no biped");
		}
		h3c.locations_unmade++;
		return FALSE;
	}
	variant = h3c_variant_for(cache, character, weapon_tag);
	if (variant == NONE)
		return FALSE;
	o->variant = variant;
	memcpy(o->conditions, h3c_odst_conditions, sizeof(o->conditions));
	if (s->team == NONE)
		s->team = h3c.characters[character].team;
	s->location_count++;
	return TRUE;
}

/* (ODST) a cell's first choice of a palette (its choices at field, 0x10
each, the index at 0xC; NONE) */
H2_ALIGN static short h3c_odst_choice(struct h3_cache *cache, unsigned long cell, unsigned long field)
{
	long count;
	unsigned long choices;

	if (!cell || !h3_cache_block(cache, cell + field, 0x10, &count, &choices) || count < 1)
		return NONE;
	return h3_cache_read16(cache, choices + 0xC);
}

boolean h3_survival_asked(void);

/* (ODST) one squad of the scenario gathered: its spawn points where it has
them, else its cells' characters in rows behind its first spawn formation */
/* (ODST Firefight, STAND-IN for the Phantoms) the drop point a wave squad that waits off the map - sc110's and sc130's stand
in a staging grid outside the level and come only by Phantom, which does not fly here - is put at: the scenario's point sets
ps_sur_phantom_NN (ps_sur_<arena>_phantom_NN for a squad sq_sur_<arena>_..), their point "drop", the squads dealt to them
in turn and each a few units along from the last one put at that drop. The scripting data's point sets: scnr 0x45C in ODST
(Halo 3's 0x41C), 0x38 each (name 32, points at 0x20), a point 0x3C (name 32, position at 0x20). FALSE none */
H2_ALIGN static boolean h3c_odst_drop_point(struct h3_cache *cache, unsigned long scenario, char const *squad_name, float *point)
{
	unsigned long *counts = h3c.drop_counts;
	long data_count = 0, set_count = 0, i, found = 0, want;
	unsigned long data = 0, sets = 0;
	char arena[8] = "";
	float drops[16][3];
	char prefix[40];

	if (!scenario || !h3_cache_block(cache, scenario + 0x45C, 0x84, &data_count, &data) || data_count < 1 ||
		!h3_cache_block(cache, data, 0x38, &set_count, &sets))
		return FALSE;
	/* (the arena's letter: sq_sur_b_.. -> b) */
	if (!strncmp(squad_name, "sq_sur_", 7) && squad_name[7] && squad_name[8] == '_' && squad_name[7] >= 'a' && squad_name[7] <= 'e')
		arena[0] = squad_name[7], arena[1] = 0;
	for (want = arena[0] ? 1 : 0; want >= 0 && !found; want--)
	{
		if (want)
			snprintf(prefix, sizeof(prefix), "ps_sur_%s_phantom_", arena);
		else
			snprintf(prefix, sizeof(prefix), "ps_sur_phantom_");
		for (i = 0; i < set_count && found < (long)NUMBEROF(drops); i++)
		{
			unsigned long set = sets + 0x38UL * (unsigned long)i, points;
			char set_name[33];
			long point_count = 0, k;

			memset(set_name, 0, sizeof(set_name));
			if (!h3_cache_read(cache, set, 32, set_name) || strncmp(set_name, prefix, strlen(prefix)) || set_name[strlen(prefix)] < '0' ||
				set_name[strlen(prefix)] > '9' || !h3_cache_block(cache, set + 0x20, 0x3C, &point_count, &points))
				continue;
			for (k = 0; k < point_count; k++)
			{
				unsigned char const *pt = h3_cache_at(cache, points + 0x3CUL * (unsigned long)k, 0x3C);

				if (pt && !strncmp((char const *)pt, "drop", 32))
				{
					memcpy(drops[found++], pt + 0x20, 12);
					break;
				}
			}
		}
	}
	if (!found)
		return FALSE;
	{
		/* (dealt in turn: the squads of an arena go round its drops; a few units along the x axis from the drop's last one) */
		unsigned long *count = &counts[(arena[0] ? arena[0] - 'a' + 1 : 0) % NUMBEROF(h3c.drop_counts)];
		long drop = (long)(*count % (unsigned long)found), along = (long)((*count / (unsigned long)found) % 4);

		(*count)++;
		point[0] = drops[drop][0] + 2.5f * (float)(along % 2 ? -(along + 1) / 2 : along / 2);
		point[1] = drops[drop][1] + (along % 2 ? 1.5f : 0.0f);
		point[2] = drops[drop][2];
	}
	return TRUE;
}

/* (ODST Firefight, STAND-IN for the variant's waves) a bare spawn place - l200's sq_sur_wave_NN: a formation, no cells; in
ODST its wave's squad template, which the game variant names, is placed there - given a makeup: the squad template
ai\squad_templates\<one of a stand-in list by the place's number>, its first cell: its count (+0x10) and its first
character and weapon (choices at +0x14 and +0x20, 0x20 each, the tag reference at +0x0C). A template's cell is 0x60.
FALSE none */
H2_ALIGN static boolean h3c_odst_template(struct h3_cache *cache, char const *squad_name, long *count, long *character, long *weapon)
{
	static char const *const names[] = { "sq_sur_grunt", "sq_sur_jackal", "sq_sur_covenant", "sq_sur_brute_pack", "sq_sur_jackal_sniper",
		"sq_sur_brute_jetpack", "sq_sur_brute_stealth", "sq_sur_chieftain" };
	char const *tail = strrchr(squad_name, '_');
	long number = tail ? atol(tail + 1) : 0, cell_count = 0, choice_count = 0, tag, k;
	unsigned long cells = 0, choices = 0;
	char path[80];

	for (k = 0; k < (long)NUMBEROF(names); k++)
	{
		snprintf(path, sizeof(path), "ai\\squad_templates\\%s", names[(number + k) % (long)NUMBEROF(names)]);
		tag = h3_cache_find_tag(cache, 'sqtm', path);
		if (tag == NONE)
			continue;
		{
			struct h3_cache_tag t;

			if (!h3_cache_tag_get(cache, tag, &t) || !t.address || !h3_cache_block(cache, t.address + 4, 0x60, &cell_count, &cells) ||
				cell_count < 1)
				continue;
		}
		*count = h3_cache_read16(cache, cells + 0x10);
		if (!h3_cache_block(cache, cells + 0x14, 0x20, &choice_count, &choices) || choice_count < 1)
			continue;
		*character = h3_cache_reference(cache, choices + 0x0C);
		*weapon = h3_cache_block(cache, cells + 0x20, 0x20, &choice_count, &choices) && choice_count > 0 ?
			h3_cache_reference(cache, choices + 0x0C) : NONE;
		if (*character != NONE)
			return TRUE;
	}
	return FALSE;
}

H2_ALIGN static void h3c_odst_squad(struct build *build, struct h3_cache *cache, struct h3_sandbox_palettes const *palettes,
	unsigned long squad, long index)
{
	unsigned long cells = 0, points = 0, formations = 0;
	long cell_count = 0, point_count = 0, formation_count = 0, k, n, outside = 0, vehicle_cells = 0, placed = 0;
	struct h3c_squad *s;
	char name[32];
	boolean firefight = h3_survival_asked() && !(getenv("HALO_ODST_SURVIVAL_SQUADS") && !atoi(getenv("HALO_ODST_SURVIVAL_SQUADS")));
	static struct h3c_squad spare;
	float drop_moved[3] = { 0.0f, 0.0f, 0.0f };
	boolean drop_on = FALSE;

	if (!h3_cache_read(cache, squad, 32, name))
		return;
	name[31] = 0;
	h3c.squads_seen++;
	h3c_odst_conditions_read(cache, 0);
	/* (Firefight: its survival squads alone - sq_sur_..: the mission's own are never placed -, and those past the encounters'
	limit kept as spares, placed in a finished squad's encounter: sc120 has 167 of them, its bosses' and bonus round's last.
	HALO_ODST_SURVIVAL_SQUADS=0: in order, as before) */
	if (firefight && !h3_campaign_squad_named(index))
	{
		h3c.squads_unnamed++;
		return;
	}
	if (h3c.squad_count >= H3C_MAXIMUM_SQUADS && !firefight && !(getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG"))))
		return;
	/* (the designer's cells, else the squad template's) */
	if (!h3_cache_block(cache, squad + 0x54, 0x84, &cell_count, &cells) || cell_count < 1)
	{
		cell_count = 0;
		if (!h3_cache_block(cache, squad + 0x60, 0x84, &cell_count, &cells))
			cell_count = 0;
	}
	if (!h3_cache_block(cache, squad + 0x3C, 0x90, &point_count, &points))
		point_count = 0;
	if (!h3_cache_block(cache, squad + 0x30, 0x6C, &formation_count, &formations))
		formation_count = 0;
	/* (HALO_ODST_SQUAD_LOG=1: every squad's shape - its group, cells, spawn points, formations and each cell's first
	character - for reading a level's Firefight squads) */
	if (getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG")))
	{
		long designer = 0, templated = 0;
		unsigned long at = 0;
		char line[400];
		long length = 0;

		if (!h3_cache_block(cache, squad + 0x54, 0x84, &designer, &at))
			designer = 0;
		if (!h3_cache_block(cache, squad + 0x60, 0x84, &templated, &at))
			templated = 0;
		line[0] = 0;
		for (k = 0; k < cell_count && length < 330; k++)
		{
			unsigned long cell = cells + 0x84UL * (unsigned long)k;
			long tag = h3c_palette(cache, palettes->scenario, H3C_SCNR_CHARACTERS, h3c_odst_choice(cache, cell, 0x14));
			char const *path = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;
			char const *leaf = path && strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path ? path : "-";

			length += snprintf(line + length, sizeof(line) - (size_t)length, " %dx%s%s", (int)h3_cache_read16(cache, cell + 0x10), leaf,
				h3_cache_read16(cache, cell + 0x46) != NONE ? "(vehicle)" : "");
		}
		platform_log("odst squad %ld %s: group %d, zone %d, cells %ld designer %ld templated, %ld points, %ld formations:%s", index, name,
			(int)h3_cache_read16(cache, squad + 0x26), (int)h3_cache_read16(cache, squad + 0x28), designer, templated, point_count,
			formation_count, line);
	}
	if (h3c.squad_count >= H3C_MAXIMUM_SQUADS && !firefight)
		return;
	s = h3c.squad_count >= H3C_MAXIMUM_SQUADS ? &spare : &h3c.squads[h3c.squad_count];
	memset(s, 0, sizeof(*s));
	s->h3_index = index;
	snprintf(s->name, sizeof(s->name), "%s", name);
	s->zone = h3_cache_read16(cache, squad + 0x28);
	s->team = NONE;
	for (n = 0; n < point_count; n++)
	{
		unsigned char const *l = h3_cache_at(cache, points + 0x90UL * (unsigned long)n, 0x90);
		short cell_index, character_index, weapon_index;
		unsigned long cell;

		if (!l)
			continue;
		cell_index = (short)read16(l + 0x10);
		cell = cell_index >= 0 && cell_index < cell_count ? cells + 0x84UL * (unsigned long)cell_index : 0;
		if ((short)read16(l + 0x3A) != NONE || (cell && h3_cache_read16(cache, cell + 0x46) != NONE))
		{
			vehicle_cells++;
			continue;
		}
		character_index = (short)read16(l + 0x32);
		weapon_index = (short)read16(l + 0x34);
		/* (the point's fire team's conditions, else the point's own) */
		h3c_odst_conditions_read(cache, cell);
		if (!h3c_odst_conditions[0] && !h3c_odst_conditions[1] && !h3c_odst_conditions[2] && !h3c_odst_conditions[3])
			h3c_odst_conditions_read(cache, points + 0x90UL * (unsigned long)n);
		if (character_index == NONE)
			character_index = h3c_odst_choice(cache, cell, 0x14);
		if (weapon_index == NONE)
			weapon_index = h3c_odst_choice(cache, cell, 0x20);
		{
			float position[3], facing;

			memcpy(position, l + 0x14, 12);
			memcpy(&facing, l + 0x24, 4);
			h3c_odst_location(build, cache, palettes, s, position, facing, character_index, weapon_index, &outside);
		}
	}
	for (k = 0; !point_count && formation_count > 0 && k < cell_count; k++)
	{
		unsigned long cell = cells + 0x84UL * (unsigned long)k;
		unsigned char const *f = h3_cache_at(cache, formations + 0x6CUL * (unsigned long)(k < formation_count ? k : 0), 0x6C);
		long wanted = h3_cache_read16(cache, cell + 0x10);
		short character_index = h3c_odst_choice(cache, cell, 0x14), weapon_index = h3c_odst_choice(cache, cell, 0x20);
		float origin[3], facing;

		if (!f)
			continue;
		if (h3_cache_read16(cache, cell + 0x46) != NONE)
		{
			vehicle_cells++;
			continue;
		}
		memcpy(origin, f + 0x10, 12);
		memcpy(&facing, f + 0x20, 4);
		h3c_odst_conditions_read(cache, cell);
		/* (Firefight: a wave squad off the map, waiting for its Phantom: at a drop point - h3c_odst_drop_point. HALO_ODST_DROP_POINTS=0
		not) */
		if (firefight && k == 0 && palettes->in_level && !palettes->in_level(palettes->context, origin) &&
			!(getenv("HALO_ODST_DROP_POINTS") && !atoi(getenv("HALO_ODST_DROP_POINTS"))))
		{
			float drop[3];

			if (h3c_odst_drop_point(cache, palettes->scenario, name, drop))
			{
				if (getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG")))
					platform_log("odst squad %s: off the map at %.1f %.1f %.1f: at the drop point %.1f %.1f %.1f (a stand-in for its Phantom)", name,
						origin[0], origin[1], origin[2], drop[0], drop[1], drop[2]);
				drop_moved[0] = drop[0] - origin[0], drop_moved[1] = drop[1] - origin[1], drop_moved[2] = drop[2] - origin[2];
				drop_on = TRUE;
				h3c.dropped++;
			}
		}
		if (drop_on)
			origin[0] += drop_moved[0], origin[1] += drop_moved[1], origin[2] += drop_moved[2];
		if (wanted < 1)
			wanted = 1;
		for (n = 0; n < wanted; n++, placed++)
		{
			/* (rows of three, 1.2 world units apart, the first at the formation's place) */
			long row = placed / 3, column = placed % 3;
			float back = 1.2f * (float)row, side = column == 0 ? 0.0f : column == 1 ? 1.2f : -1.2f;
			float position[3];

			position[0] = origin[0] - back * cosf(facing) - side * sinf(facing);
			position[1] = origin[1] - back * sinf(facing) + side * cosf(facing);
			position[2] = origin[2];
			h3c_odst_location(build, cache, palettes, s, position, facing, character_index, weapon_index, &outside);
		}
	}
	/* (Firefight: a bare spawn place - sq_sur_wave_NN, a formation and no cells - given a squad template's makeup,
	h3c_odst_template. HALO_ODST_WAVE_TEMPLATES=0 not) */
	if (firefight && !cell_count && !point_count && formation_count > 0 && !strncmp(name, "sq_sur_wave_", 12) &&
		strspn(name + 12, "0123456789") == strlen(name + 12) && name[12] &&
		!(getenv("HALO_ODST_WAVE_TEMPLATES") && !atoi(getenv("HALO_ODST_WAVE_TEMPLATES"))))
	{
		unsigned char const *f = h3_cache_at(cache, formations, 0x6C);
		long wanted = 0, character_tag = NONE, weapon_tag = NONE;

		if (f && h3c_odst_template(cache, name, &wanted, &character_tag, &weapon_tag))
		{
			float origin[3], facing;

			memcpy(origin, f + 0x10, 12);
			memcpy(&facing, f + 0x20, 4);
			h3c.template_character = character_tag, h3c.template_weapon = weapon_tag;
			for (n = 0; n < PIN(wanted, 1, 6); n++, placed++)
			{
				long row = placed / 3, column = placed % 3;
				float back = 1.2f * (float)row, side = column == 0 ? 0.0f : column == 1 ? 1.2f : -1.2f;
				float position[3];

				position[0] = origin[0] - back * cosf(facing) - side * sinf(facing);
				position[1] = origin[1] - back * sinf(facing) + side * cosf(facing);
				position[2] = origin[2];
				h3c_odst_location(build, cache, palettes, s, position, facing, NONE, NONE, &outside);
			}
			h3c.template_character = h3c.template_weapon = NONE;
			if (s->location_count)
				h3c.templated++;
			if (getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG")))
				platform_log("odst squad %s: a bare spawn place: %ld of %s with %s (a stand-in for its wave's template)", name, s->location_count,
					character_tag != NONE ? h3_cache_tag_name(cache, character_tag) : "-", weapon_tag != NONE ? h3_cache_tag_name(cache, weapon_tag) : "-");
		}
	}
	if (!s->location_count)
	{
		if (outside)
			h3c.squads_elsewhere++;
		else if (vehicle_cells)
			h3c.squads_vehicle++;
		return;
	}
	h3c_odst_conditions_read(cache, 0);
	/* (Firefight: places whose fire team plays only some rounds or sets - sc100's Bugger squads: four Buggers in round 1, a captain and
	three after - given to the scripts' side, which places those whose ranges hold. HALO_ODST_SPAWN_CONDITIONS=0: every place always) */
	if (firefight && !(getenv("HALO_ODST_SPAWN_CONDITIONS") && !atoi(getenv("HALO_ODST_SPAWN_CONDITIONS"))))
	{
		boolean bounded = FALSE;

		for (n = 0; n < s->location_count && !bounded; n++)
			bounded = s->locations[n].conditions[0] || s->locations[n].conditions[1] || s->locations[n].conditions[2] ||
				s->locations[n].conditions[3];
		if (bounded)
		{
			short conditions[H3C_MAXIMUM_LOCATIONS][4];

			for (n = 0; n < s->location_count; n++)
				memcpy(conditions[n], s->locations[n].conditions, sizeof(conditions[n]));
			h3_campaign_squad_conditions(s->h3_index, s->location_count, conditions);
		}
	}
	if (s == &spare)
	{
		float positions[H3C_MAXIMUM_LOCATIONS][4];
		short variants[H3C_MAXIMUM_LOCATIONS];

		for (n = 0; n < s->location_count; n++)
		{
			memcpy(positions[n], s->locations[n].position, 12);
			positions[n][3] = s->locations[n].facing;
			variants[n] = s->locations[n].variant;
		}
		h3_campaign_spare_squad(s->h3_index, s->team != NONE ? s->team : H3C_TEAM_COVENANT, s->location_count, positions, variants);
		h3c.spares++;
		return;
	}
	h3c.squad_count++;
}

/* the mission's squads in the level gathered, their characters' bipeds
made into the build (their models, shaders and bitmaps the sandbox's) */
static struct h3_cache *h3c_falling_cache;
static long h3c_falling_kit = NONE;

/* (h3_level.c) a kept multiplayer level put in place (h2_level_keep.h): the
game left as h3c_gather leaves it for one - no mission's characters or
scripts, the last level's let go, and its machines gathered alone from its
map (its automatic doors). cache NULL: the map could not be opened, no
machines */
void h3_characters_kept_level(struct h3_cache *cache)
{
	h3c_free();
	h3c_melee_count = 0;
	h3c_made_count = 0;
	memset(h3c_variant_points, 0, sizeof(h3c_variant_points));
	h3c_falling_cache = NULL;
	h3c_falling_kit = NONE;
	h3_campaign_clear();
	if (cache)
		h3_campaign_gather_machines(cache);
}

H2_ALIGN static void h3c_gather(struct build *build, struct h3_cache *cache, struct h3_sandbox_palettes const *palettes, unsigned char *kit)
{
	long squad_count, i;
	unsigned long squads;
	unsigned long long started = vita_host_time_us();

	h3c_free();
	h3c_melee_count = 0;
	h3c_made_count = 0;
	memset(h3c_variant_points, 0, sizeof(h3c_variant_points));
	/* (the falling damage's, every level's: h3c_falling_write) */
	h3c_falling_cache = cache;
	h3c_falling_kit = scene_pack_find(kit, 'matg', "globals\\globals");
	/* (HALO_ODST_SQUAD_LOG=1: the map's squad template tags - a Firefight wave's makeup -: each one's group, its first words and
	which tags' data name it) */
	if (cache && h3c_odst() && getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG")))
	{
		long tag_count = h3_cache_tag_count(cache), t;

		for (t = 0; t < tag_count; t++)
		{
			struct h3_cache_tag tag;
			char const *name = h3_cache_tag_name(cache, t);
			unsigned char const *head;

			if (!name || !strstr(name, "squad_templates") || !h3_cache_tag_get(cache, t, &tag))
				continue;
			if (!strstr(name, "sq_sur"))
				continue;
			head = tag.address ? h3_cache_at(cache, tag.address, 0x40) : NULL;
			platform_log("odst template tag %ld '%c%c%c%c' %s at %08lx: %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx", t,
				(int)(tag.group_tag >> 24) & 0xFF, (int)(tag.group_tag >> 16) & 0xFF, (int)(tag.group_tag >> 8) & 0xFF, (int)tag.group_tag & 0xFF,
				name, tag.address, head ? read32(head) : 0, head ? read32(head + 4) : 0, head ? read32(head + 8) : 0, head ? read32(head + 12) : 0,
				head ? read32(head + 16) : 0, head ? read32(head + 20) : 0, head ? read32(head + 24) : 0, head ? read32(head + 28) : 0);
		}
	}
	/* (the same log: the scenario's blocks whose elements begin with a squad template's reference) */
	if (cache && palettes->scenario && h3c_odst() && getenv("HALO_ODST_SQUAD_LOG") && atoi(getenv("HALO_ODST_SQUAD_LOG")))
	{
		unsigned long at;

		for (at = 0; at < 0xA00; at += 4)
		{
			long count = 0, k;
			unsigned long elements = 0;
			unsigned long sizes[3] = { 0x10, 0x14, 0x20 };
			int z;

			if (!h3_cache_block(cache, palettes->scenario + at, 0x10, &count, &elements) || count < 1 || count > 512 ||
				h3_cache_read32(cache, elements) != 'sqtm')
				continue;
			for (z = 0; z < 3; z++)
			{
				if (count < 2 || h3_cache_read32(cache, elements + sizes[z]) == 'sqtm')
					break;
			}
			platform_log("odst scenario block at %lx: %ld squad template references (element %lx)", at, count, z < 3 ? sizes[z] : 0UL);
			for (k = 0; z < 3 && k < count; k++)
			{
				long tag = h3_cache_reference(cache, elements + sizes[z] * (unsigned long)k);

				platform_log("odst scenario template %ld: %s", k, tag != NONE ? h3_cache_tag_name(cache, tag) : "(none)");
			}
		}
	}
	if (!h3c_on() || !cache || !palettes->scenario ||
		!h3_cache_block(cache, palettes->scenario + H3C_AT(H3C_SCNR_SQUADS), h3c_odst() ? 0x6CUL : (unsigned long)H3C_SQUAD_SIZE, &squad_count, &squads) ||
		squad_count < 1)
	{
		h3_campaign_clear();
		/* (h3 campaign: a mission with no squads - 130_epilogue, its
		cinematics - still runs its scripts, to its game_won.
		HALO_H3_SCRIPTS_NO_SQUADS=0: not, as before) */
		if (h3c_on() && cache && palettes->scenario && !h3c_odst() &&
			!(getenv("HALO_H3_SCRIPTS_NO_SQUADS") && !atoi(getenv("HALO_H3_SCRIPTS_NO_SQUADS"))))
		{
			h3_campaign_gather(cache, palettes->scenario);
		}
		/* (a multiplayer level: no mission, but machines - its automatic doors open as a mission's do) */
		else if (cache && !palettes->scenario)
			h3_campaign_gather_machines(cache);
		return;
	}
	h3c.cache = cache;
	h3c.scenario = palettes->scenario;
	h3c.kit_biped = scene_pack_find(kit, 'bipd', "characters\\cyborg_mp\\cyborg_mp");
	h3c.kit_collision = scene_pack_find(kit, 'coll', "characters\\cyborg\\cyborg");
	h3c.kit_globals = scene_pack_find(kit, 'matg', "globals\\globals");
	h3c.squads = calloc(H3C_MAXIMUM_SQUADS, sizeof(*h3c.squads));
	if (!h3c.squads)
		return;
	h3_campaign_gather(cache, palettes->scenario);
	/* (tests, Firefight: the map's squad templates in its tag order - which squads a game variant's wave squad types name is not
	known; HALO_H3_SURVIVAL_LOG=2) */
	if (h3c_odst() && h3_survival_asked() && getenv("HALO_H3_SURVIVAL_LOG") && atoi(getenv("HALO_H3_SURVIVAL_LOG")) >= 2)
	{
		long t, n = 0;

		for (t = 0; t < h3_cache_tag_count(cache); t++)
		{
			struct h3_cache_tag tag;

			if (h3_cache_tag_get(cache, t, &tag) && tag.group_tag == 'sqtm')
				platform_log("h3 characters: squad template %ld (tag %ld): %s", n++, t, h3_cache_tag_name(cache, t));
		}
	}
	for (i = 0; i < squad_count; i++)
	{
		unsigned long squad = squads + H3C_SQUAD_SIZE * (unsigned long)i, cells;
		long cell_count, k, outside = 0, vehicle_cells = 0;
		struct h3c_squad *s;
		char name[32];

		if (h3c_odst())
		{
			h3c_odst_squad(build, cache, palettes, squads + 0x6CUL * (unsigned long)i, i);
			continue;
		}
		if (!h3_cache_read(cache, squad, 32, name) || !h3_cache_block(cache, squad + 0x30, H3C_CELL_SIZE, &cell_count, &cells))
			continue;
		name[31] = 0;
		h3c.squads_seen++;
		/* (h3 campaign: a mission with more squads than this engine has
		encounters for - 128, game state - makes only those its scripts
		place: Sierra 117's first 120 of 136 were made and the dam's fight,
		last in the list, never came. HALO_H3_SQUADS_NAMED=0: in order, as
		before) */
		if (squad_count > H3C_MAXIMUM_SQUADS && !h3_campaign_squad_named(i) &&
			!(getenv("HALO_H3_SQUADS_NAMED") && !atoi(getenv("HALO_H3_SQUADS_NAMED"))))
		{
			h3c.squads_unnamed++;
			continue;
		}
		/* (tests: HALO_H3_SQUADS_ONLY=prefix,prefix..: only
		the squads whose names begin so are made - a test range's squads when
		the mission has more than the encounters' limit) */
		if (getenv("HALO_H3_SQUADS_ONLY") && !h3_spec_squad_wanted(name)) /* (h3_spec_ai.c) */
		{
			h3c.squads_unnamed++;
			continue;
		}
		/* (past the encounters' limit, a named squad is gathered as
		a spare - its starting locations and variants kept by h3_campaign.c,
		which places it in a finished squad's encounter when the scripts
		place it: 100's trickled Elites. HALO_H3_SPARE_SQUADS=0: none) */
		if (h3c.squad_count >= H3C_MAXIMUM_SQUADS)
		{
			static struct h3c_squad spare;

			if (getenv("HALO_H3_SPARE_SQUADS") && !atoi(getenv("HALO_H3_SPARE_SQUADS")))
				break;
			s = &spare;
		}
		else
			s = &h3c.squads[h3c.squad_count];
		memset(s, 0, sizeof(*s));
		s->h3_index = i;
		snprintf(s->name, sizeof(s->name), "%s", name);
		s->zone = h3_cache_read16(cache, squad + 0x28);
		s->team = NONE;
		for (k = 0; k < cell_count; k++)
		{
			unsigned long cell = cells + H3C_CELL_SIZE * (unsigned long)k, locations;
			long location_count, n, wanted;
			short cell_character = h3_cache_read16(cache, cell + 8), cell_weapon = h3_cache_read16(cache, cell + 0xA);

			/* (a cell in a vehicle - a Phantom's pilot, a Banshee's -: not here;
			a crew of a vehicle this engine makes - a Ghost's, a
			Warthog's, a Wraith's - made, the scripts' vehicle seats it once it
			is there (h3_campaign_vehicles.inc): it drives, flies and guns it.
			HALO_H3_CREWS=0: none, as before) */
			boolean dropship = FALSE;

			if (h3_cache_read16(cache, cell + 0x12) != NONE)
			{
				long vehicle = h3c_palette(cache, palettes->scenario, 0xF0, h3_cache_read16(cache, cell + 0x12));

				vehicle_cells++;
				/* (a dropship's - a Phantom's, a Pelican's - pilots made,
				one a starting location (the scripts place them one at a time):
				h3_campaign_vehicles.inc holds each in its dropship's driver's
				seat. HALO_H3_DROPSHIP_PILOTS=0: none, as before) */
				if (vehicle != NONE && h3c_dropship_name(h3_cache_tag_name(cache, vehicle)) &&
					!(getenv("HALO_H3_DROPSHIP_PILOTS") && !atoi(getenv("HALO_H3_DROPSHIP_PILOTS"))))
				{
					dropship = TRUE;
					h3c.pilots++;
				}
				else if (vehicle == NONE || h3_vehicles_for(h3_cache_tag_name(cache, vehicle)) == NONE ||
					(getenv("HALO_H3_CREWS") && !atoi(getenv("HALO_H3_CREWS"))))
					continue;
				else
					h3c.crews++;
			}
			if (!h3_cache_block(cache, cell + 0x54, H3C_LOCATION_SIZE, &location_count, &locations))
				continue;
			/* (its count of its locations: the first of them - Halo 3 picks
			among them) */
			wanted = h3_cache_read16(cache, cell + 4);
			if (wanted <= 0 || wanted > location_count)
				wanted = location_count;
			if (dropship)
				wanted = location_count;
			for (n = 0; n < wanted && s->location_count < H3C_MAXIMUM_LOCATIONS; n++)
			{
				unsigned char const *l = h3_cache_at(cache, locations + H3C_LOCATION_SIZE * (unsigned long)n, H3C_LOCATION_SIZE);
				struct h3c_location *o = &s->locations[s->location_count];
				short character_index, weapon_index, character, variant;

				if (!l)
					continue;
				memcpy(o->position, l + 8, 12);
				memcpy(&o->facing, l + 0x18, 4);
				if (palettes->in_level && !palettes->in_level(palettes->context, o->position))
				{
					outside++;
					continue;
				}
				character_index = (short)read16(l + 0x28);
				weapon_index = (short)read16(l + 0x2A);
				if (character_index == NONE)
					character_index = cell_character;
				if (weapon_index == NONE)
					weapon_index = cell_weapon;
				character = h3c_character_for(build, cache, h3c_palette(cache, palettes->scenario, H3C_SCNR_CHARACTERS, character_index));
				if (character == NONE || h3c.characters[character].biped == NONE)
				{
					h3c.locations_unmade++;
					continue;
				}
				variant = h3c_variant_for(cache, character, h3c_palette(cache, palettes->scenario, H3C_SCNR_WEAPON_PALETTE, weapon_index));
				if (variant == NONE)
					continue;
				o->variant = variant;
				if (s->team == NONE)
					s->team = h3c.characters[character].team;
				s->location_count++;
			}
		}
		if (!s->location_count)
		{
			if (outside)
				h3c.squads_elsewhere++;
			else if (vehicle_cells)
				h3c.squads_vehicle++;
			continue;
		}
		if (h3c.squad_count >= H3C_MAXIMUM_SQUADS)
		{
			float positions[H3C_MAXIMUM_LOCATIONS][4];
			short variants[H3C_MAXIMUM_LOCATIONS];
			long n;

			for (n = 0; n < s->location_count; n++)
			{
				memcpy(positions[n], s->locations[n].position, 12);
				positions[n][3] = s->locations[n].facing;
				variants[n] = s->locations[n].variant;
			}
			h3_campaign_spare_squad(s->h3_index, s->team != NONE ? s->team : H3C_TEAM_COVENANT, s->location_count, positions, variants);
			h3c.spares++;
			continue;
		}
		/* (a made squad's places kept too - its encounter lent while
		it is not in play: h3_campaign_squad_places. HALO_H3_LEND_ENCOUNTERS=0: not) */
		if (squad_count > H3C_MAXIMUM_SQUADS && !(getenv("HALO_H3_LEND_ENCOUNTERS") && !atoi(getenv("HALO_H3_LEND_ENCOUNTERS"))))
		{
			float positions[H3C_MAXIMUM_LOCATIONS][4];
			short variants[H3C_MAXIMUM_LOCATIONS];
			long n;

			for (n = 0; n < s->location_count; n++)
			{
				memcpy(positions[n], s->locations[n].position, 12);
				positions[n][3] = s->locations[n].facing;
				variants[n] = s->locations[n].variant;
			}
			h3_campaign_squad_places(s->h3_index, s->team != NONE ? s->team : H3C_TEAM_COVENANT, s->location_count, positions, variants);
		}
		h3c.squad_count++;
	}
	/* (a test knob, HALO_H3_AI_ALL_VARIANTS=1 or a model's name: every variant of each model (or that one)
made, each biped tag there for @biped - h3\\characters\\<model> <variant>:
the ranks' shots) */
	if (getenv("HALO_H3_AI_ALL_VARIANTS") && getenv("HALO_H3_AI_ALL_VARIANTS")[0])
	{
		char const *only = getenv("HALO_H3_AI_ALL_VARIANTS");
		short species_count = h3c.species_count, k;

		for (k = 0; k < species_count; k++)
		{
			struct h3_cache_tag ht;
			long count, v;
			unsigned long variants;
			short b, bipd_from = NONE;

			for (b = 0; b < h3c.biped_count && bipd_from == NONE; b++)
			{
				if (h3c.bipeds[b]->species == k)
					bipd_from = b;
			}
			/* (a name: that model's alone - "brute") */
			if (strcmp(only, "1") && strcmp(h3c.species[k].name, only))
				continue;
			if (bipd_from == NONE || !h3_cache_tag_get(cache, h3c.species[k].hlmt, &ht) ||
				!h3_cache_block(cache, ht.address + H3C_HLMT_VARIANTS, H3C_VARIANT_SIZE, &count, &variants))
			{
				continue;
			}
			for (v = 0; v < count; v++)
			{
				char const *name = h3_cache_string(cache, h3_cache_read32(cache, variants + H3C_VARIANT_SIZE * (unsigned long)v));

				if (name && name[0])
					h3c_biped_for(build, cache, h3c.bipeds[bipd_from]->bipd, name);
			}
		}
	}
	h3c_coop_bodies(build, cache);
	h3c.gathered = h3c.squad_count > 0;
	platform_log("h3 characters: %s: %d of %ld squads in this level (%ld in other BSPs, %ld vehicles' crews, %ld no script places, %ld starting locations of "
		"characters not made; %ld crews' cells made; %ld dropships' pilots' cells made; %ld spare squads, %ld at drop points, %ld spawn places given a template), %d characters, %d actor variants, %d bipeds of %d models, %.0f ms", h3_cache_name(cache), (int)h3c.squad_count,
		h3c.squads_seen, h3c.squads_elsewhere, h3c.squads_vehicle, h3c.squads_unnamed, h3c.locations_unmade, h3c.crews, h3c.pilots, h3c.spares, h3c.dropped, h3c.templated, (int)h3c.character_count, (int)h3c.variant_count,
		(int)h3c.biped_count, (int)h3c.species_count, (double)(vita_host_time_us() - started) / 1000.0);
}

/* a place beside the first squad of the player's side (else beside the
first squad): its first starting location, a step behind it */
H2_ALIGN static boolean h3c_friendly_start(float *start)
{
	short i, chosen = NONE;

	if (!h3c.gathered)
		return FALSE;
	for (i = 0; i < h3c.squad_count && chosen == NONE; i++)
	{
		if (h3c.squads[i].team == H3C_TEAM_HUMAN)
			chosen = i;
	}
	if (chosen == NONE)
		return FALSE;
	start[0] = h3c.squads[chosen].locations[0].position[0] - 0.6f * cosf(h3c.squads[chosen].locations[0].facing);
	start[1] = h3c.squads[chosen].locations[0].position[1] - 0.6f * sinf(h3c.squads[chosen].locations[0].facing);
	start[2] = h3c.squads[chosen].locations[0].position[2] + 0.1f;
	start[3] = h3c.squads[chosen].locations[0].facing;
	return TRUE;
}

/* ---------- private code: the tags

From the characters' first: each biped's bipd, each model's coll and antr,
each character's actr, each actor variant's actv */

H2_ALIGN static long h3c_own_tag_count(void)
{
	return h3c.gathered ? h3c.biped_count + 2 * h3c.species_count + h3c.character_count + h3c.variant_count : 0;
}

H2_ALIGN static long h3c_tag_count(void)
{
	/* (and a multiplayer level's players' tags, after them: h3_players.inc) */
	return h3c_own_tag_count() + h3p_tag_count();
}

#define H3C_TAG_BIPED(i) ((long)(i))
#define H3C_TAG_COLLISION(s) ((long)h3c.biped_count + (long)(s))
#define H3C_TAG_GRAPH(s) ((long)h3c.biped_count + (long)h3c.species_count + (long)(s))
#define H3C_TAG_ACTOR(c) ((long)h3c.biped_count + 2 * (long)h3c.species_count + (long)(c))
#define H3C_TAG_VARIANT(v) ((long)h3c.biped_count + 2 * (long)h3c.species_count + (long)h3c.character_count + (long)(v))

H2_ALIGN static void h3c_tag_name(long index, unsigned long *group, char *text, long size)
{
	if (index >= h3c_own_tag_count())
		h3p_tag_name(index - h3c_own_tag_count(), group, text, size);
	else if (index < H3C_TAG_COLLISION(0))
		*group = 'bipd', snprintf(text, (size_t)size, "h3\\characters\\%s", h3c.bipeds[index]->name);
	else if (index < H3C_TAG_GRAPH(0))
		*group = 'coll', snprintf(text, (size_t)size, "h3\\characters\\%s", h3c.species[index - H3C_TAG_COLLISION(0)].name);
	else if (index < H3C_TAG_ACTOR(0))
		*group = 'antr', snprintf(text, (size_t)size, "h3\\characters\\%s", h3c.species[index - H3C_TAG_GRAPH(0)].name);
	else if (index < H3C_TAG_VARIANT(0))
		*group = 'actr', snprintf(text, (size_t)size, "h3\\ai\\%s", tag_short_name(h3c.characters[index - H3C_TAG_ACTOR(0)].name));
	else
	{
		struct h3c_variant const *v = &h3c.variants[index - H3C_TAG_VARIANT(0)];

		*group = 'actv';
		snprintf(text, (size_t)size, "h3\\ai\\%s %s %ld", tag_short_name(h3c.characters[v->character].name),
			v->weapon != NONE ? tag_short_name(h3_cache_tag_name(h3c.cache, v->weapon)) : "unarmed", index - H3C_TAG_VARIANT(0));
	}
}

/* ---------- private code: writing */

/* (h2_graph_write) the level's tag data as the graph writer's host */
H2_ALIGN static unsigned long h3c_host_alloc(void *context, unsigned long size)
{
	return region_alloc(context, size);
}

H2_ALIGN static unsigned char *h3c_host_at(void *context, unsigned long offset)
{
	return region_at(context, offset);
}

H2_ALIGN static unsigned long h3c_host_block(void *context, unsigned long field, long count, unsigned long element_size)
{
	return region_block(context, field, count, element_size);
}

H2_ALIGN static void h3c_host_data(void *context, unsigned long field, void const *bytes, unsigned long size)
{
	region_data(context, field, bytes, size);
}

H2_ALIGN static boolean h3c_host_failed(void *context)
{
	return ((struct region *)context)->b.failed;
}

H2_ALIGN static void h3c_set_root(struct region *r, unsigned long instances, long tag, unsigned long root)
{
	write32(region_at(r, instances + XBOX_TAG_INSTANCE_SIZE * tag + 20), r->link + root);
}

/* a species' collision model: the kit cyborg's (its vitality, its
materials' kinds) with the model's nodes, Halo 3's collision BSPs on them
and its pathfinding spheres */
H2_ALIGN static boolean h3c_collision_write(struct region *r, unsigned long instances, long tag, struct h3_cache *cache,
	struct h3c_species const *species, struct h2w_model const *model, long kit_collision)
{
	struct h3_cache_tag t;
	unsigned long kit_root = kit_collision != NONE ? h2w_root(r, instances, kit_collision) : 0;
	unsigned long root, nodes, h3_materials, h3_regions, h3_nodes, h3_spheres, field, kit_materials;
	long material_count = 0, region_count = 0, node_count = 0, sphere_count = 0, kit_material_count, i, kept = 0, left_out = 0;
	short coll_node[64];

	if (!kit_root || species->coll == NONE || !h3_cache_tag_get(cache, species->coll, &t) || !t.address)
		return FALSE;
	root = h2w_tag_copy(r, kit_root, sizeof(struct collision_model), 'coll');
	if (r->b.failed)
		return FALSE;
	h3c_set_root(r, instances, tag, root);
	/* (Halo 3's collision nodes: the model's of the same names, NONE one it lacks) */
	if (h3_cache_block(cache, t.address + H3C_COLL_NODES, 0xC, &node_count, &h3_nodes))
	{
		for (i = 0; i < node_count && i < 64; i++)
		{
			char name[32];

			h3w_name(cache, h3_cache_read32(cache, h3_nodes + 0xC * (unsigned long)i), name, sizeof(name));
			coll_node[i] = h2w_model_node(model, name);
		}
	}
	if (node_count > 64)
		node_count = 64;
	/* its materials: one for each of Halo 3's, in its order (the surfaces keep
	their indices) - the kit's head material where Halo 3's name says head
	(a hit there a headshot), else its body's */
	kit_material_count = (long)read32(region_at(r, root + offsetof(struct collision_model, resistance.materials)));
	kit_materials = read32(region_at(r, root + offsetof(struct collision_model, resistance.materials) + 4));
	if (h3_cache_block(cache, t.address + H3C_COLL_MATERIALS, 4, &material_count, &h3_materials) && material_count > 0 &&
		kit_material_count >= 2 && kit_materials >= r->link)
	{
		struct damage_resistance_material kit[2];
		unsigned long out;

		memcpy(kit, region_at(r, kit_materials - r->link), sizeof(kit));
		out = region_block(r, root + offsetof(struct collision_model, resistance.materials), material_count,
			sizeof(struct damage_resistance_material));
		if (r->b.failed)
			return FALSE;
		for (i = 0; i < material_count; i++)
		{
			struct damage_resistance_material *m = (struct damage_resistance_material *)region_at(r,
				out + sizeof(struct damage_resistance_material) * (unsigned long)i);
			char const *name = h3_cache_string(cache, h3_cache_read32(cache, h3_materials + 4 * (unsigned long)i));

			*m = kit[name && strstr(name, "head") ? 0 : 1];
			snprintf(m->name, sizeof(m->name), "%s", name && name[0] ? name : "body");
			/* (its armor class -
			the global material's general armor - for the damage table,
			h3_weapons.c h3w_armor_classes; a shield's below keeps none) */
			{
				/* (the collision material's name is the model's material's: the
				hlmt's materials, 0x7C, 0x14 each - name, its global material at
				0xC, as h3c_dump_hlmt reads them) */
				char global_material[64] = "", general_armor[48] = "", specific_armor[48] = "";
				long armor_class = NONE;
				struct h3_cache_tag ht;
				long hm_count, k;
				unsigned long hm;

				if (name && !strstr(name, "shield") && species->hlmt != NONE && h3_cache_tag_get(cache, species->hlmt, &ht) && ht.address &&
					h3_cache_block(cache, ht.address + 0x7C, 0x14, &hm_count, &hm))
				{
					for (k = 0; k < hm_count && !global_material[0]; k++)
					{
						if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, hm + 0x14 * (unsigned long)k)), name))
							snprintf(global_material, sizeof(global_material), "%s",
								h3_cache_string(cache, h3_cache_read32(cache, hm + 0x14 * (unsigned long)k + 0xC)));
					}
					armor_class = h3w_material_armor_class_armors(cache, global_material, general_armor, specific_armor, sizeof(general_armor));
				}

				if (armor_class != NONE)
				{
					m->body_unused[0] = (long)H3_ARMOR_CLASS_MAGIC;
					m->body_unused[1] = armor_class;
				}
				if (getenv("HALO_H3_SPEC_LOG"))
					platform_log("h3 characters: %s: collision material %ld %s (%s; general armor %s, specific %s): armor class %ld", species->name,
						i, name ? name : "?", global_material, general_armor, specific_armor, armor_class);
			}
			/* (a Jackal's arm shield: what hits it does the body no harm - as
			h2_biped.c's shield material; it is not worn down here) */
			if (name && strstr(name, "shield"))
			{
				m->material_type = 30;
				m->shield_leak_fraction = 0.0f;
				m->shield_damage_multiplier = 1.0f;
				m->body_damage_multiplier = 0.0f;
			}
		}
		/* (h3pc7) its indirect damage - an explosion's, a script's damage -
		on its first body material (not a head's or a shield's), as the kit
		cyborg's indirect material is its body's: with none, damage.c's
		default material multiplies by 0, and a grenade or rocket's blast and
		damage_object did a Halo 3 character no harm. HALO_H3_INDIRECT_DAMAGE=0:
		none, as before */
		{
			short indirect = NONE;

			if (!(getenv("HALO_H3_INDIRECT_DAMAGE") && !atoi(getenv("HALO_H3_INDIRECT_DAMAGE"))))
			{
				for (i = 0; i < material_count && indirect == NONE; i++)
				{
					char const *name = h3_cache_string(cache, h3_cache_read32(cache, h3_materials + 4 * (unsigned long)i));

					if (!name || (!strstr(name, "head") && !strstr(name, "shield")))
						indirect = (short)i;
				}
			}
			write16(region_at(r, root + offsetof(struct collision_model, resistance.indirect_damage_material_index)),
				(unsigned short)indirect);
		}
	}
	else
		material_count = kit_material_count;
	/* (no shield of the kit cyborg's: a character's shield is its actor variant's) */
	writef(region_at(r, root + offsetof(struct collision_model, resistance.maximum_shield_vitality)), 0.0f);
	/* the nodes: the model's, a BSP on each that Halo 3 gives one (each
	region's first permutation's; a node's second left out) */
	nodes = region_block(r, root + offsetof(struct collision_model, nodes), model->node_count, 64);
	if (r->b.failed)
		return FALSE;
	for (i = 0; i < model->node_count; i++)
	{
		unsigned long node = nodes + 64 * (unsigned long)i;
		long child, sibling;

		snprintf((char *)region_at(r, node), 32, "%s", model->nodes[i].name);
		write16(region_at(r, node + 0x20), (unsigned short)-1);
		write16(region_at(r, node + 0x22), (unsigned short)model->nodes[i].parent);
		for (sibling = i + 1; sibling < model->node_count && model->nodes[sibling].parent != model->nodes[i].parent; sibling++)
			;
		for (child = 0; child < model->node_count && model->nodes[child].parent != i; child++)
			;
		write16(region_at(r, node + 0x24), (unsigned short)(sibling < model->node_count ? sibling : -1));
		write16(region_at(r, node + 0x26), (unsigned short)(child < model->node_count ? child : -1));
	}
	if (h3_cache_block(cache, t.address + H3C_COLL_REGIONS, 0x10, &region_count, &h3_regions))
	{
		for (i = 0; i < region_count; i++)
		{
			long permutation_count, bsp_count, b;
			unsigned long permutations, bsps;

			if (!h3_cache_block(cache, h3_regions + 0x10 * (unsigned long)i + 4, 0x28, &permutation_count, &permutations) ||
				permutation_count < 1 || !h3_cache_block(cache, permutations + 4, 0x64, &bsp_count, &bsps))
			{
				continue;
			}
			for (b = 0; b < bsp_count; b++)
			{
				unsigned long bsp = bsps + 0x64 * (unsigned long)b, node, out;
				short h3_node = h3_cache_read16(cache, bsp), n;

				n = h3_node >= 0 && h3_node < node_count ? coll_node[h3_node] : NONE;
				if (n == NONE)
				{
					left_out++;
					continue;
				}
				node = nodes + 64 * (unsigned long)n;
				if (read32(region_at(r, node + 0x34)))
				{
					left_out++;
					continue;
				}
				out = region_block(r, node + 0x34, 1, 0x60);
				if (r->b.failed)
					return FALSE;
				if (!h3_level_collision_bsp_write(r, out, cache, bsp + 4, material_count))
				{
					memset(region_at(r, node + 0x34), 0, 12);
					left_out++;
					continue;
				}
				write16(region_at(r, node + 0x20), 0);
				kept++;
			}
		}
	}
	/* (h3pc6) its damage regions (h3c_damage_regions_read): the body's,
then each region a damage section's response takes, its threshold the
section's vitality, flagged (bit 16, damage.c) when it goes with the
shield; a headshotable section's region the head node's */
	if (species->region_count > 1)
	{
		unsigned long out = region_block(r, root + offsetof(struct collision_model, resistance.regions), species->region_count, 0x54);
		short k;

		for (k = 0; k < species->region_count && !r->b.failed; k++)
		{
			unsigned char *o = region_at(r, out + 0x54 * (unsigned long)k);

			snprintf((char *)o, 32, "%s", species->region_names[k]);
			write32(o + 0x20, species->region_with_shield[k] ? 1UL << 16 : 0);
			writef(o + 0x28, species->region_threshold[k]);
			region_reference(r, out + 0x54 * (unsigned long)k + 0x38, 'effe', 0xFFFFFFFFUL);
			if (species->region_head[k])
			{
				for (i = 0; i < model->node_count; i++)
				{
					if (!strcmp(model->nodes[i].name, "head") && (short)read16(region_at(r, nodes + 64 * (unsigned long)i + 0x20)) >= 0)
						write16(region_at(r, nodes + 64 * (unsigned long)i + 0x20), (unsigned short)k);
				}
			}
		}
	}
	/* its pathfinding spheres */
	field = root + offsetof(struct collision_model, pathfinding_spheres);
	memset(region_at(r, field), 0, 12);
	if (h3_cache_block(cache, t.address + H3C_COLL_SPHERES, 0x14, &sphere_count, &h3_spheres) && sphere_count > 0)
	{
		unsigned long out = region_block(r, field, sphere_count, sizeof(struct pathfinding_sphere));

		for (i = 0; i < sphere_count && !r->b.failed; i++)
		{
			unsigned char const *s = h3_cache_at(cache, h3_spheres + 0x14 * (unsigned long)i, 0x14);
			struct pathfinding_sphere *o = (struct pathfinding_sphere *)region_at(r, out + sizeof(struct pathfinding_sphere) * (unsigned long)i);
			short h3_node = s ? (short)read16(s) : NONE;

			o->node_index = h3_node >= 0 && h3_node < node_count && coll_node[h3_node] != NONE ? coll_node[h3_node] : 0;
			if (s)
			{
				memcpy(&o->center, s + 4, 12);
				memcpy(&o->radius, s + 0x10, 4);
			}
		}
	}
	platform_log("h3 characters: %s: its collision model: %ld of Halo 3's BSPs on its nodes (%ld left out), %ld materials, %ld spheres",
		species->name, kept, left_out, material_count, sphere_count);
	return !r->b.failed && kept > 0;
}

/* an actor's behaviour values that Halo 3's character has a field for (the
blocks' first elements; the fields this engine's actors read as Halo 2's
characters' are put on them by h2_ai.c's actor_write - the layouts are the
same but for the cover block's order). HALO_H3_AI_TAGS_OLD=1: the earlier
fixed values. */
H2_ALIGN static void h3c_actor_behaviour(struct h3c_character const *c, struct actor_definition *a)
{
	struct h3_cache *cache = h3c.cache;
	unsigned long p = c->perception, l = c->look, r = c->retreat, v = c->cover, e = c->evasion, s = c->search, g = c->charge;
	float t;

	/* perception: the time to notice (0x24) */
	t = h3c_real(cache, p ? p + 0x24 : 0, 0.5f);
	if (t > 0.0f)
	{
		a->perception.combat_awareness_time = t;
		a->perception.runtime_awareness_delta_combat = 1.0f / (t * 30.0f);
	}
	/* looking (the look properties) */
	if (l)
	{
		float yaw = h3c_real(cache, l + 0x00, 0.0f), pitch = h3c_real(cache, l + 0x04, 0.0f);

		if (yaw > 0.0f && pitch > 0.0f)
		{
			a->looking.maximum_aiming_deviation.yaw = yaw;
			a->looking.maximum_aiming_deviation.pitch = pitch;
		}
		yaw = h3c_real(cache, l + 0x08, 0.0f);
		pitch = h3c_real(cache, l + 0x0C, 0.0f);
		if (yaw > 0.0f && pitch > 0.0f)
		{
			a->looking.maximum_looking_deviation.yaw = yaw;
			a->looking.maximum_looking_deviation.pitch = pitch;
		}
		a->looking.noncombat_looking_delta_angles[0] = h3c_real(cache, l + 0x20, 0.52f);
		a->looking.noncombat_looking_delta_angles[1] = h3c_real(cache, l + 0x24, 0.52f);
		a->looking.combat_looking_delta_angles[0] = h3c_real(cache, l + 0x28, 0.79f);
		a->looking.combat_looking_delta_angles[1] = h3c_real(cache, l + 0x2C, 0.79f);
		a->looking.idle_look_noncombat.idle_look_time_lower_bound = h3c_real(cache, l + 0x30, 1.5f);
		a->looking.idle_look_noncombat.idle_look_time_upper_bound = h3c_real(cache, l + 0x34, 3.0f);
		a->looking.idle_look_noncombat.idle_aim_time_lower_bound = h3c_real(cache, l + 0x38, 2.0f);
		a->looking.idle_look_noncombat.idle_aim_time_upper_bound = h3c_real(cache, l + 0x3C, 4.0f);
		a->looking.idle_look_guard = a->looking.idle_look_noncombat;
		a->looking.idle_look_search_combat.idle_look_time_lower_bound = h3c_real(cache, l + 0x40, 0.5f);
		a->looking.idle_look_search_combat.idle_look_time_upper_bound = h3c_real(cache, l + 0x44, 1.5f);
		a->looking.idle_look_search_combat.idle_aim_time_lower_bound = h3c_real(cache, l + 0x48, 1.0f);
		a->looking.idle_look_search_combat.idle_aim_time_upper_bound = h3c_real(cache, l + 0x4C, 2.0f);
		a->looking.runtime_maximum_aiming_deviation_cosine.yaw = cosf(a->looking.maximum_aiming_deviation.yaw);
		a->looking.runtime_maximum_aiming_deviation_cosine.pitch = cosf(a->looking.maximum_aiming_deviation.pitch);
		a->looking.runtime_maximum_looking_deviation_cosine.yaw = cosf(a->looking.maximum_looking_deviation.yaw);
		a->looking.runtime_maximum_looking_deviation_cosine.pitch = cosf(a->looking.maximum_looking_deviation.pitch);
	}
	/* panic (the retreat properties: the forced cower, the dead leader and peers) */
	if (r)
	{
		a->panic.cower_time_lower_bound = h3c_real(cache, r + 0x14, 2.0f);
		a->panic.cower_time_upper_bound = h3c_real(cache, r + 0x18, 4.0f);
		a->panic.panic_chance_leader_type_killed = h3c_real(cache, r + 0x2C, 0.0f);
		a->panic.panic_chance_friend_killed = h3c_real(cache, r + 0x30, 0.0f);
		/* (a Grunt's leader in Halo 3 is the Brute of its pack) */
		a->panic.panic_leader_type = c->ce_type == _actor_grunt ? h3c_actor_type(16) : _actor_none;
	}
	/* defensive (the cover and evasion properties) */
	if (v)
	{
		a->defensive.hide_time_lower_bound = h3c_real(cache, v + 0x04, 3.0f);
		a->defensive.hide_time_upper_bound = h3c_real(cache, v + 0x08, 6.0f);
		/* (a character with no shield never hides for it: -1) */
		a->defensive.shield_fraction_hide = h3c_real(cache, c->vitality ? c->vitality + 0x08 : 0, 0.0f) > 0.0f ?
			h3c_real(cache, v + 0x0C, 0.0f) : -1.0f;
		a->defensive.cover_damage_threshold = h3c_real(cache, v + 0x10, 0.5f);
		a->defensive.defensive_threshold_attacking = h3c_real(cache, v + 0x18, 4.0f);
		a->defensive.defensive_threshold_defending = h3c_real(cache, v + 0x1C, 8.0f);
		t = h3c_real(cache, v + 0x34, 0.0f);
		a->defensive.shield_fraction_emerge_attack = t > 0.0f ? t : 1.0f;
	}
	if (e)
	{
		a->defensive.evasion_danger_threshold_attacking = h3c_real(cache, e + 0x00, 4.0f);
		a->defensive.evasion_danger_threshold_defending = h3c_real(cache, e + 0x00, 4.0f);
		a->defensive.evasion_delay_timer = h3c_real(cache, e + 0x04, 4.0f);
		a->defensive.evasion_seek_cover_chance = h3c_real(cache, e + 0x08, 0.5f);
		a->moving.cover_dive_chance = h3c_real(cache, e + 0x10, 0.3f);
	}
	/* pursuit (the search properties' time) */
	if (s)
	{
		float lower = h3c_real(cache, s + 0x04, 10.0f), upper = h3c_real(cache, s + 0x08, 20.0f);

		if (lower > 0.0f && upper >= lower)
		{
			a->pursuit.target_location_time_lower_bound = lower;
			a->pursuit.target_location_time_upper_bound = upper;
		}
	}
	/* berserk (the charge properties: melee) */
	if (g)
	{
		a->berserk.melee_attack_delay_timer = h3c_real(cache, g + 0x18, 1.0f);
		a->berserk.melee_attack_charge_timer = h3c_real(cache, g + 0x14, 2.0f);
		a->berserk.melee_leap_range_lower_bound = h3c_real(cache, g + 0x1C, 0.0f);
		a->berserk.melee_leap_range_upper_bound = h3c_real(cache, g + 0x20, 0.0f);
		a->berserk.melee_leap_chance = h3c_real(cache, g + 0x24, 0.0f);
		a->berserk.melee_leap_velocity = h3c_real(cache, g + 0x28, 0.0f) / 30.0f;
		a->berserk.melee_leap_ballistic = h3c_real(cache, g + 0x30, 0.0f);
	}
}

/* an actor (actr) of a character: this engine's, with Halo 3's values where they map */
H2_ALIGN static void h3c_actor_write(struct h3c_character const *c, struct actor_definition *a)
{
	struct h3_cache *cache = h3c.cache;
	float camera_standing = c->biped != NONE ? h3c.bipeds[c->biped]->camera_standing : 0.0f;
	float camera_crouching = c->biped != NONE ? h3c.bipeds[c->biped]->camera_crouching : 0.0f;
	unsigned long p = c->perception, m = c->movement, g = c->charge;
	float t;

	memset(a, 0, sizeof(*a));
	a->type = c->ce_type;
	if (c->ce_type == _actor_grunt)
		SET_FLAG(a->flags, _actor_definition_panic_on_surprise_bit, TRUE);
	SET_FLAG(a->flags, _actor_definition_avoid_friend_line_of_fire_bit, TRUE);
	SET_FLAG(a->flags, _actor_definition_crouch_in_line_of_fire_bit, TRUE);
	/* perception (Halo 3's: distance 4, central 8, maximum 0xC and peripheral
	0x10 angles, peripheral distance 0x14, hearing 0x18, the chances 0x1C and
	0x20, the surprise distance 0x28) */
	a->perception.maximum_vision_distance = h3c_real(cache, p ? p + 0x04 : 0, 30.0f);
	a->perception.central_vision_angle = h3c_real(cache, p ? p + 0x08 : 0, 0.35f);
	a->perception.maximum_vision_angle = h3c_real(cache, p ? p + 0x0C : 0, 1.4f);
	a->perception.peripheral_vision_angle = h3c_real(cache, p ? p + 0x10 : 0, 2.1f);
	a->perception.peripheral_distance = h3c_real(cache, p ? p + 0x14 : 0, 3.0f);
	a->perception.hearing_distance = h3c_real(cache, p ? p + 0x18 : 0, 15.0f);
	a->perception.notice_projectile_chance = h3c_real(cache, p ? p + 0x1C : 0, 0.5f);
	a->perception.notice_vehicle_chance = h3c_real(cache, p ? p + 0x20 : 0, 0.5f);
	a->perception.combat_awareness_time = 0.5f;
	a->perception.guard_awareness_time = 1.0f;
	a->perception.non_combat_awareness_time = 1.5f;
	a->panic.surprise_distance = h3c_real(cache, p ? p + 0x28 : 0, 2.0f);
	if (a->perception.maximum_vision_distance <= 0.0f)
		a->perception.maximum_vision_distance = 30.0f;
	t = a->perception.combat_awareness_time;
	a->perception.runtime_awareness_delta_combat = 1.0f / (t * 30.0f);
	t = a->perception.guard_awareness_time;
	a->perception.runtime_awareness_delta_guard = 1.0f / (t * 30.0f);
	t = a->perception.non_combat_awareness_time;
	a->perception.runtime_awareness_delta_non_combat = 1.0f / (t * 30.0f);
	a->perception.gun_offset_stand.k = camera_standing > 0.1f && camera_standing < 2.0f ? camera_standing : 0.62f;
	a->perception.gun_offset_crouch.k = camera_crouching > 0.05f && camera_crouching <= a->perception.gun_offset_stand.k ?
		camera_crouching : 0.6f * a->perception.gun_offset_stand.k;
	/* moving (Halo 3's movement: pathfinding radius 4, dive grenade chance 0xC) */
	a->moving.pathfinding_radius = h3c_real(cache, m ? m + 0x04 : 0, 0.25f);
	if (a->moving.pathfinding_radius <= 0.0f)
		a->moving.pathfinding_radius = 0.25f;
	a->moving.grenade_dive_chance = h3c_real(cache, m ? m + 0x0C : 0, 0.5f);
	a->moving.cover_dive_chance = 0.3f;
	a->moving.cover_emerge_chance = 0.5f;
	a->moving.stationary_moving_distance = 0.5f;
	/* looking, unopposable, panic, defence, pursuit: this engine's own values
	(h2_ai.c's fallbacks - Halo 3's blocks for them are not read) */
	a->looking.maximum_aiming_deviation.yaw = 1.05f;
	a->looking.maximum_aiming_deviation.pitch = 1.05f;
	a->looking.maximum_looking_deviation.yaw = 1.57f;
	a->looking.maximum_looking_deviation.pitch = 1.05f;
	a->looking.noncombat_looking_delta_angles[0] = a->looking.noncombat_looking_delta_angles[1] = 0.52f;
	a->looking.combat_looking_delta_angles[0] = a->looking.combat_looking_delta_angles[1] = 0.79f;
	a->looking.idle_aiming_deviation.yaw = 0.17f;
	a->looking.idle_aiming_deviation.pitch = 0.09f;
	a->looking.idle_looking_deviation.yaw = 0.52f;
	a->looking.idle_looking_deviation.pitch = 0.17f;
	a->looking.event_look_modifier_lower_bound = 1.0f;
	a->looking.event_look_modifier_upper_bound = 1.0f;
	a->looking.idle_look_noncombat.idle_facing_time_lower_bound = 4.0f;
	a->looking.idle_look_noncombat.idle_facing_time_upper_bound = 8.0f;
	a->looking.idle_look_noncombat.idle_aim_time_lower_bound = 2.0f;
	a->looking.idle_look_noncombat.idle_aim_time_upper_bound = 4.0f;
	a->looking.idle_look_noncombat.idle_look_time_lower_bound = 1.5f;
	a->looking.idle_look_noncombat.idle_look_time_upper_bound = 3.0f;
	a->looking.idle_look_guard = a->looking.idle_look_noncombat;
	a->looking.idle_look_search_combat.idle_facing_time_lower_bound = 2.0f;
	a->looking.idle_look_search_combat.idle_facing_time_upper_bound = 4.0f;
	a->looking.idle_look_search_combat.idle_aim_time_lower_bound = 1.0f;
	a->looking.idle_look_search_combat.idle_aim_time_upper_bound = 2.0f;
	a->looking.idle_look_search_combat.idle_look_time_lower_bound = 0.5f;
	a->looking.idle_look_search_combat.idle_look_time_upper_bound = 1.5f;
	a->looking.runtime_maximum_aiming_deviation_cosine.yaw = cosf(a->looking.maximum_aiming_deviation.yaw);
	a->looking.runtime_maximum_aiming_deviation_cosine.pitch = cosf(a->looking.maximum_aiming_deviation.pitch);
	a->looking.runtime_maximum_looking_deviation_cosine.yaw = cosf(a->looking.maximum_looking_deviation.yaw);
	a->looking.runtime_maximum_looking_deviation_cosine.pitch = cosf(a->looking.maximum_looking_deviation.pitch);
	a->unopposable.trigger_time_lower_bound = 2.0f;
	a->unopposable.trigger_time_upper_bound = 4.0f;
	a->unopposable.retreat_time_lower_bound = 3.0f;
	a->unopposable.retreat_time_upper_bound = 6.0f;
	a->panic.cower_time_lower_bound = 2.0f;
	a->panic.cower_time_upper_bound = 4.0f;
	a->panic.panic_chance_friend_killed = c->ce_type == _actor_grunt ? 0.25f : 0.0f;
	a->panic.panic_leader_type = c->ce_type == _actor_grunt ? _actor_elite : _actor_none;
	a->panic.panic_chance_leader_type_killed = c->ce_type == _actor_grunt ? 0.5f : 0.0f;
	a->defensive.hide_time_lower_bound = 3.0f;
	a->defensive.hide_time_upper_bound = 6.0f;
	a->defensive.hide_target_not_visible_time = 1.0f;
	a->defensive.shield_fraction_hide = -1.0f;
	a->defensive.shield_fraction_emerge_attack = 1.0f;
	a->defensive.shield_fraction_emerge_pursue = 1.0f;
	a->defensive.defensive_threshold_attacking = 4.0f;
	a->defensive.defensive_threshold_defending = 8.0f;
	a->defensive.defensive_crouch_min_stand_time = 1.0f;
	a->defensive.defensive_crouch_min_crouch_time = 1.0f;
	a->defensive.defending_hide_time_modifier = 1.0f;
	a->defensive.evasion_danger_threshold_attacking = 4.0f;
	a->defensive.evasion_danger_threshold_defending = 4.0f;
	a->defensive.evasion_delay_timer = 4.0f;
	a->defensive.evasion_seek_cover_chance = 0.5f;
	a->defensive.cover_max_distance = 10.0f;
	a->defensive.cover_damage_threshold = 0.5f;
	a->defensive.stalking_discovery_time = 1.0f;
	a->defensive.stalking_max_distance = 5.0f;
	a->defensive.stationary_facing_angle = 1.05f;
	a->defensive.change_facing_stand_time = 1.0f;
	a->pursuit.uncover_delay_time_lower_bound = 1.0f;
	a->pursuit.uncover_delay_time_upper_bound = 3.0f;
	a->pursuit.target_location_time_lower_bound = 10.0f;
	a->pursuit.target_location_time_upper_bound = 20.0f;
	a->pursuit.pursuit_position_time_lower_bound = 2.0f;
	a->pursuit.pursuit_position_time_upper_bound = 5.0f;
	a->pursuit.coordinated_pursuit_positions = 4;
	a->pursuit.uncoordinated_pursuit_positions = 4;
	/* berserk (Halo 3's charge: melee range 0xC) */
	a->berserk.melee_attack_delay_timer = 1.0f;
	a->berserk.melee_attack_range = h3c_real(cache, g ? g + 0x0C : 0, 1.0f);
	if (a->berserk.melee_attack_range <= 0.0f || a->berserk.melee_attack_range > 5.0f)
		a->berserk.melee_attack_range = 1.0f;
	a->berserk.melee_attack_charge_timer = 2.0f;
	a->firing_position.guard_position_time_lower_bound = 4.0f;
	a->firing_position.guard_position_time_upper_bound = 8.0f;
	a->firing_position.combat_position_time_lower_bound = 3.0f;
	a->firing_position.combat_position_time_upper_bound = 8.0f;
	a->firing_position.old_avoidance_radius = 2.0f;
	a->firing_position.friend_avoidance_radius = 1.0f;
	a->communication.idle_noncombat_time_lower_bound = 10.0f;
	a->communication.idle_noncombat_time_upper_bound = 30.0f;
	a->communication.idle_combat_time_lower_bound = 5.0f;
	a->communication.idle_combat_time_upper_bound = 15.0f;
	if (!getenv("HALO_H3_AI_TAGS_OLD"))
		h3c_actor_behaviour(c, a);
}

/* a character's firing patterns for a weapon (its firing pattern properties'
entry for that weapon, the first up its parents): how many read (0 to 2),
16 reals each */
H2_ALIGN static short h3c_firing_patterns(struct h3_cache *cache, struct h3c_character const *c, long weapon, float *out)
{
	short i;

	if (weapon == NONE)
		return 0;
	for (i = 0; i < c->chain_length; i++)
	{
		struct h3_cache_tag t;
		long count, k;
		unsigned long elements;

		if (!h3_cache_tag_get(cache, c->chain[i], &t) || !t.address ||
			!h3_cache_block(cache, t.address + H3C_CHAR(H3C_CHAR_FIRING_PATTERNS), H3C_CHAR_FIRING_PATTERNS_SIZE, &count, &elements))
		{
			continue;
		}
		for (k = 0; k < count; k++)
		{
			unsigned long at = elements + H3C_CHAR_FIRING_PATTERNS_SIZE * (unsigned long)k, patterns;
			long pattern_count, n, f;

			if (h3_cache_reference(cache, at) != weapon ||
				!h3_cache_block(cache, at + 0x10, H3C_FIRING_PATTERN_SIZE, &pattern_count, &patterns) || pattern_count < 1)
			{
				continue;
			}
			if (pattern_count > 2)
				pattern_count = 2;
			for (n = 0; n < pattern_count; n++)
			{
				for (f = 0; f < H3_AI_PATTERN_FIELDS; f++)
					out[H3_AI_PATTERN_FIELDS * n + f] = h3c_real(cache, patterns + H3C_FIRING_PATTERN_SIZE * (unsigned long)n + 4 * (unsigned long)f, 0.0f);
			}
			return (short)pattern_count;
		}
	}
	return 0;
}

/* whether a Halo 3 weapon fires while its trigger is held */
H2_ALIGN static boolean h3c_weapon_automatic(char const *path)
{
	return path && (strstr(path, "assault_rifle") || strstr(path, "\\smg") || strstr(path, "spike_rifle") || strstr(path, "plasma_rifle") ||
		strstr(path, "needler") || strstr(path, "sentinel") || strstr(path, "flamethrower") || strstr(path, "turret"));
}

/* an actor variant (actv) of a character and weapon (its references the caller's) */
H2_ALIGN static void h3c_variant_write(struct h3c_character const *c, long weapon, struct actor_variant_definition *v)
{
	struct h3_cache *cache = h3c.cache;
	unsigned long w = h3c_weapon_properties(cache, c, weapon, NULL);
	struct actor_ranged_combat_properties *r = &v->ranged_combat;
	char const *path = weapon != NONE ? h3_cache_tag_name(cache, weapon) : NULL;

	v->flags = 0;
	v->unused[0] = v->unused[1] = 0;
	/* (h3pc6) its berserk values, the character's charge properties (h3_ai.c's
	rules; HALO_H3_BERSERK=0: none) */
	v->unused[2] = 0;
	if (c->charge && !(getenv("HALO_H3_BERSERK") && !atoi(getenv("HALO_H3_BERSERK"))))
	{
		struct h3c_character *character = (struct h3c_character *)c;

		if (!character->berserk_plus1)
		{
			struct h3_ai_charge charge;
			short k;
			long limit_count = 0;
			unsigned long limits = 0;

			memset(&charge, 0, sizeof(charge));
			charge.flags = h3_cache_read32(cache, c->charge + 0x00);
			charge.leader_chance = h3c_real(cache, c->charge + 0x38, 0.0f);
			charge.shield_chance[0] = h3c_real(cache, c->charge + 0x3C, 0.0f);
			charge.shield_chance[1] = h3c_real(cache, c->charge + 0x40, 0.0f);
			charge.shield_range[0] = h3c_real(cache, c->charge + 0x44, 0.0f);
			charge.shield_range[1] = h3c_real(cache, c->charge + 0x48, 0.0f);
			charge.cooldown = h3c_real(cache, c->charge + 0x5C, 0.0f);
			charge.kamikaze_chance = h3c_real(cache, c->charge + 0x60, 0.0f);
			if (h3_cache_block(cache, c->charge + 0x70, 6, &limit_count, &limits))
			{
				for (k = 0; k < 4 && k < limit_count; k++)
				{
					charge.most_kamikaze[k] = h3_cache_read16(cache, limits + 6 * (unsigned long)k + 0);
					charge.most_berserk[k] = h3_cache_read16(cache, limits + 6 * (unsigned long)k + 2);
				}
			}
			charge.body_vitality = h3c_real(cache, c->vitality ? c->vitality + 4 : 0, 0.0f);
			character->berserk_plus1 = 1 + h3_ai_berserk_add(tag_short_name(c->name), &charge);
		}
		if (character->berserk_plus1 > 0)
			v->unused[2] = H3_AI_BERSERK_MARK | (unsigned long)(character->berserk_plus1 - 1);
	}
	v->movement_switching.movement_type = 0;
	v->movement_switching.initial_crouch_chance = 0.0f;
	v->movement_switching.crouch_time_lower_bound = 1.0f;
	v->movement_switching.crouch_time_upper_bound = 2.0f;
	v->movement_switching.run_time_lower_bound = 2.0f;
	v->movement_switching.run_time_upper_bound = 4.0f;
	/* ranged combat (Halo 3's weapons properties: maximum firing range 0x14,
	normal combat range 0x1C, first burst delay 0x50, surprise delay 0x58 and
	fire wildly time 0x5C, death fire wildly chance 0x60 and time 0x64) */
	r->maximum_firing_range = h3c_real(cache, w ? w + 0x14 : 0, 15.0f);
	if (r->maximum_firing_range <= 0.0f)
		r->maximum_firing_range = 15.0f;
	r->combat_range_lower_bound = h3c_real(cache, w ? w + 0x1C : 0, 3.0f);
	r->combat_range_upper_bound = h3c_real(cache, w ? w + 0x20 : 0, 8.0f);
	if (r->combat_range_upper_bound <= r->combat_range_lower_bound)
		r->combat_range_upper_bound = r->combat_range_lower_bound + 2.0f;
	r->first_burst_delay_lower_bound = h3c_real(cache, w ? w + 0x50 : 0, 0.2f);
	r->first_burst_delay_upper_bound = h3c_real(cache, w ? w + 0x54 : 0, 1.0f);
	r->surprise_delay_time = h3c_real(cache, w ? w + 0x58 : 0, 0.5f);
	r->surprise_wildfire_time = h3c_real(cache, w ? w + 0x5C : 0, 0.0f);
	r->death_wildfire_chance = h3c_real(cache, w ? w + 0x60 : 0, 0.0f);
	r->death_wildfire_time = h3c_real(cache, w ? w + 0x64 : 0, 0.0f);
	/* (the firing pattern: Halo 3 keeps none in these characters - this
	engine's own bursts, the trigger held for a weapon that fires so) */
	r->rate_of_fire = h3c_weapon_automatic(path) ? 0.0f : 2.5f;
	r->target_track_fraction = 1.0f;
	r->target_lead_fraction = 1.0f;
	r->burst_geometry.burst_origin_radius = 0.5f;
	r->burst_geometry.burst_origin_angle = 0.52f;
	r->burst_geometry.burst_return_length_lower_bound = 0.5f;
	r->burst_geometry.burst_return_length_upper_bound = 1.0f;
	r->burst_geometry.burst_return_angle = 0.52f;
	r->burst_geometry.burst_duration_lower_bound = 0.6f;
	r->burst_geometry.burst_duration_upper_bound = 1.4f;
	r->burst_geometry.burst_separation_lower_bound = 0.8f;
	r->burst_geometry.burst_separation_upper_bound = 1.8f;
	r->burst_geometry.burst_maximum_angular_velocity = 6.28f;
	r->weapon_damage_modifier = 1.0f;
	r->projectile_error_angle = 0.035f;
	r->new_target_pattern.burst_duration_modifier = 1.0f;
	r->new_target_pattern.burst_separation_modifier = 1.0f;
	r->new_target_pattern.rate_of_fire_modifier = 1.0f;
	r->new_target_pattern.error_angle_modifier = 1.0f;
	r->moving_pattern = r->new_target_pattern;
	r->berserk_pattern = r->new_target_pattern;
	r->new_target_pattern_time = 1.0f;
	r->melee_range = h3c_real(cache, c->charge ? c->charge + 0x0C : 0, 1.0f);
	if (r->melee_range <= 0.0f || r->melee_range > 5.0f)
		r->melee_range = 1.0f;
	r->melee_abort_range = r->melee_range + 1.0f;
	r->berserk_firing_range_lower_bound = 0.0f;
	r->berserk_firing_range_upper_bound = 4.0f;
	r->berserk_melee_range = r->melee_range;
	r->berserk_melee_abort_range = r->melee_abort_range;
	/* Halo 3's firing patterns for this weapon and its accuracy ramps: blended
	as the actor fires (h3_ai.c); the first pattern the variant's own values */
	{
		float patterns[2 * H3_AI_PATTERN_FIELDS], ramps[9];
		short count = h3c_firing_patterns(cache, c, weapon, patterns), k;

		if (count > 0 && w && !getenv("HALO_H3_FIRE_OLD"))
		{
			char name[96];
			long source;

			for (k = 0; k < 9; k++)
				ramps[k] = h3c_real(cache, w + H3C_WEAPON_ACCURACY + 4 * (unsigned long)k, 0.0f);
			snprintf(name, sizeof(name), "%s with %s", strrchr(c->name, '\\') ? strrchr(c->name, '\\') + 1 : c->name,
				path && strrchr(path, '\\') ? strrchr(path, '\\') + 1 : "-");
			source = h3_ai_source_add(name, patterns, count, ramps);
			if (source != NONE)
			{
				v->unused[0] = H3_AI_VARIANT_MARK;
				v->unused[1] = (unsigned long)source;
			}
			r->rate_of_fire = patterns[0];
			r->target_track_fraction = patterns[1];
			r->target_lead_fraction = patterns[2];
			r->burst_geometry.burst_origin_radius = patterns[3];
			r->burst_geometry.burst_origin_angle = patterns[4];
			r->burst_geometry.burst_return_length_lower_bound = patterns[5];
			r->burst_geometry.burst_return_length_upper_bound = patterns[6];
			r->burst_geometry.burst_return_angle = patterns[7];
			r->burst_geometry.burst_duration_lower_bound = patterns[8];
			r->burst_geometry.burst_duration_upper_bound = patterns[9];
			r->burst_geometry.burst_separation_lower_bound = patterns[10];
			r->burst_geometry.burst_separation_upper_bound = patterns[11];
			r->projectile_error_angle = patterns[13];
		}
	}
	v->items.weapon_loaded_lower_bound = 0.5f;
	v->items.weapon_loaded_upper_bound = 1.0f;
	if (!getenv("HALO_H3_AI_TAGS_OLD"))
	{
		unsigned long g = c->grenades;
		/* (the kind an AI
		throws is the one it carries - a Grunt plasma, a Brute spike grenades -,
		not its grenades block's first (the Brute's reads the frag): its
		general block's default grenade type (0x18: 0 none, then 1 frag .. 4
		firebomb - read off the retail characters: Grunt 2, Brute 3, Jackal 0,
		Brute stalker 4 -, so one less is the grenade type of the grenades
		blocks and the globals), and the grenades block element of that type for
		its chance, delay and ranges (the Brute's spike block, 12 s),
		else the first as before. STAND-IN: the squad's own grenade setting
		(in Halo 3 the squad decides) is not read. HALO_H3_GREN1_AI_TYPES=0:
		the first block's) */
		short carried = c->general ? (short)((short)h3_cache_read16(cache, c->general + 0x18) - 1) : -1;

		if (g && h3_gren1_on("AI_TYPES") && carried >= 0 && carried <= 3)
			g = h3c_grenades_of_type(cache, c, carried);
		/* (a character whose retail default is "none" - Jackals,
		Hunters, Drones, the Flood, Johnson, the Monitor, Sentinels - carries and
		throws none, whatever grenades block its parents hold) */
		if (c->general && carried < 0 && h3_gren1_on("AI_TYPES"))
		{
			v->grenade_combat.grenade_type = NONE;
			v->grenade_combat.throw_grenade_chance = 0.0f;
			v->items.grenades_lower_bound = v->items.grenades_upper_bound = 0;
			platform_log("h3 gren1: %s carries no grenades (its default grenade type none)", h3_cache_tag_name(cache, c->chain[0]));
			g = 0;
		}
		float abort_range = h3c_real(cache, c->charge ? c->charge + 0x10 : 0, 0.0f);

		if (abort_range > r->melee_range)
			r->melee_abort_range = r->berserk_melee_abort_range = abort_range;
		if (w)
		{
			v->items.weapon_loaded_lower_bound = h3c_real(cache, w + 0x94, 0.5f);
			v->items.weapon_loaded_upper_bound = h3c_real(cache, w + 0x98, 1.0f);
		}
		/* grenades (Halo 3's grenades properties, as Halo 2's are put on this
		engine's: thrown at a target it sees, the velocity a tick's, each actor
		its own delay). Halo 3's types: 0 frag, 1 plasma, 2 spike, 3 firebomb -
		this engine has the first two; the others are thrown as plasma grenades.
		HALO_H3_AI_GRENADES=0: none thrown (as before) */
		if (g && (!getenv("HALO_H3_AI_GRENADES") || atoi(getenv("HALO_H3_AI_GRENADES"))))
		{
			struct actor_grenade_combat_properties *n = &v->grenade_combat;
			short lower = (short)h3_cache_read16(cache, g + 0x34), upper = (short)h3_cache_read16(cache, g + 0x36);
			short type = (short)h3_cache_read16(cache, g + 0x04);

			if (lower >= 0 && upper >= lower && upper > 0 && upper <= 8 && h3c_real(cache, g + 0x24, 0.0f) > 0.0f)
			{
				/* (a Brute throws spike grenades - Halo 3's
				type 2, the firebomb 3 - when the level made them (h3_weapons.c); else
				plasma as before. HALO_H3_GREN1_AI_TYPES=0: the block's type, as before.
				The carried type is chosen before the engine's type is set) */
				if (h3_gren1_on("AI_TYPES") && carried >= 0 && carried <= 3)
					type = carried;
				n->grenade_type = type == 0 ? 0 : 1;
				if (type >= 2 && type < 2 + h3_weapons_extra_grenade_count() && h3_gren1_on("AI_TYPES"))
					n->grenade_type = type;
				platform_log("h3 gren1: %s throws grenade type %d (carried %d, its block's %d)", h3_cache_tag_name(cache, c->chain[0]),
					(int)n->grenade_type, (int)carried, (int)h3_cache_read16(cache, g + 0x04));
				n->trajectory_type = (short)h3_cache_read16(cache, g + 0x06);
				if (n->trajectory_type < 0 || n->trajectory_type > 2)
					n->trajectory_type = 0;
				n->stimulus_type = 1;
				n->minimum_enemy_count = (short)h3_cache_read16(cache, g + 0x0A);
				n->enemy_radius = h3c_real(cache, g + 0x0C, 4.0f);
				n->grenade_maximum_velocity = h3c_real(cache, g + 0x14, 4.0f) / 30.0f;
				n->grenade_range_lower_bound = h3c_real(cache, g + 0x18, 2.0f);
				n->grenade_range_upper_bound = h3c_real(cache, g + 0x1C, 15.0f);
				n->collateral_damage_radius = h3c_real(cache, g + 0x20, 0.0f);
				n->throw_grenade_chance = h3c_real(cache, g + 0x24, 0.3f);
				n->throw_grenade_delay = h3c_real(cache, g + 0x28, 6.0f);
				n->encounter_grenade_timeout = 0.0f;
				v->items.grenades_lower_bound = lower;
				v->items.grenades_upper_bound = upper;
				v->items.dont_drop_grenades_chance = h3c_real(cache, g + 0x38, 0.5f);
				/* (for "almost no grenades": what each character throws by, once) */
				platform_log("h3 characters: %s grenades: type %d, chance %.2f, delay %.1f s, range %.1f..%.1f, at least %d enemies within %.1f wu of "
					"the target, carries %d..%d", c->name, (int)type, (double)n->throw_grenade_chance, (double)n->throw_grenade_delay,
					(double)n->grenade_range_lower_bound, (double)n->grenade_range_upper_bound, (int)n->minimum_enemy_count, (double)n->enemy_radius,
					(int)lower, (int)upper);
			}
		}
	}
	/* its vitality: Halo 3's normal body and shield */
	v->unit.maximum_body_vitality = h3c_real(cache, c->vitality ? c->vitality + 0x04 : 0, 0.0f);
	v->unit.maximum_shield_vitality = h3c_real(cache, c->vitality ? c->vitality + 0x08 : 0, 0.0f);
	if (v->unit.maximum_body_vitality < 0.0f)
		v->unit.maximum_body_vitality = 0.0f;
	if (v->unit.maximum_shield_vitality < 0.0f)
		v->unit.maximum_shield_vitality = 0.0f;
	/* (h3pc5: a body's energy shield is an Elite's alone - the Arbiter's
	too - and a Brute's power armor's. A Jackal's character holds 40 for its
	arm gauntlet, which its collision model's shield material already
	stops (h3c_collision: what hits it does the body no harm); as a body
	shield it made every Jackal flare and soak 40 more, as no Jackal does.
	HALO_H3_BODY_SHIELDS_OLD=1: every character's as read) */
	if (v->unit.maximum_shield_vitality > 0.0f && !strstr(c->name, "\\elite\\") && !strstr(c->name, "\\dervish\\") &&
		!strstr(c->name, "\\brute\\") && !(getenv("HALO_H3_BODY_SHIELDS_OLD") && atoi(getenv("HALO_H3_BODY_SHIELDS_OLD"))))
	{
		v->unit.maximum_shield_vitality = 0.0f;
	}
	if (getenv("HALO_H3_AI_DEBUG"))
		platform_log("h3 characters: %s: vitality body %.1f shield %.1f (its vitality block %s)", c->name,
			v->unit.maximum_body_vitality, v->unit.maximum_shield_vitality, c->vitality ? "read" : "none");
	v->unit.forced_shader_permutation_index = NONE;
}

/* (h3pc5) a biped's change colors for its variant: the object's change
colors (obje 0xD4, 0x18 each: its initial permutations a block at 0, 0x20
each - weight 0, color lower bound 4, upper 0x10, a variant's name 0x1C),
the primary and the secondary, each the permutations of the variant's name
(else those of no name), weighted - Halo 3's ranks: a Grunt minor orange, a
major red, a Brute captain's armor, a Jackal's skin. How many of the two
were found */
H2_ALIGN static int h3c_change_colors(struct h3_cache *cache, long bipd, char const *variant, float lower[2][3], float upper[2][3])
{
	struct h3_cache_tag bt;
	long count = 0, k;
	unsigned long colors = 0;
	int found = 0, k0, c0;

	/* (both white first: a biped of one change color - a Sentinel's - left
	the secondary's stack bytes as its color, and the actor's unit halted
	on them in rgb_colors_interpolate: The Ark at 211 s) */
	for (k0 = 0; k0 < 2; k0++)
		for (c0 = 0; c0 < 3; c0++)
			lower[k0][c0] = upper[k0][c0] = 1.0f;
	if (bipd == NONE || !h3_cache_tag_get(cache, bipd, &bt) || !bt.address ||
		!h3_cache_block(cache, bt.address + 0xD4, 0x18, &count, &colors) || count < 1)
	{
		return 0;
	}
	for (k = 0; k < count && k < 2; k++)
	{
		long permutation_count = 0, j, pass;
		unsigned long permutations = 0;
		float total = 0.0f;
		int c;

		lower[k][0] = lower[k][1] = lower[k][2] = upper[k][0] = upper[k][1] = upper[k][2] = 1.0f;
		if (!h3_cache_block(cache, colors + 0x18 * (unsigned long)k, 0x20, &permutation_count, &permutations) || permutation_count < 1)
			continue;
		for (pass = 0; pass < 2 && total <= 0.0f; pass++)
		{
			float l[3] = { 0.0f, 0.0f, 0.0f }, u[3] = { 0.0f, 0.0f, 0.0f };

			for (j = 0; j < permutation_count; j++)
			{
				unsigned long at = permutations + 0x20 * (unsigned long)j;
				char const *name = h3_cache_string(cache, h3_cache_read32(cache, at + 0x1C));
				float weight = h3_cache_readf(cache, at);

				if (pass == 0 ? !(variant && variant[0] && name && !strcmp(name, variant)) : (name && name[0]))
					continue;
				if (!(weight > 0.0f))
					weight = 1.0f;
				for (c = 0; c < 3; c++)
				{
					l[c] += weight * h3_cache_readf(cache, at + 4 + 4 * c);
					u[c] += weight * h3_cache_readf(cache, at + 0x10 + 4 * c);
				}
				total += weight;
			}
			for (c = 0; c < 3 && total > 0.0f; c++)
			{
				lower[k][c] = l[c] / total;
				upper[k][c] = u[c] / total;
				if (!(lower[k][c] >= 0.0f && lower[k][c] <= 1.0f))
					lower[k][c] = 1.0f;
				if (!(upper[k][c] >= 0.0f && upper[k][c] <= 1.0f))
					upper[k][c] = 1.0f;
			}
		}
		if (total > 0.0f)
			found++;
	}
	/* ("a block that does not exist at all gives black" - a biped of one change
	colour block draws its mask-G areas black; a block with no entry for the variant stays white, as above.
	HALO_H3_CHANGE_COLOR_MISSING_BLACK=0: white, as before) */
	if (found && !(getenv("HALO_H3_CHANGE_COLOR_MISSING_BLACK") && !atoi(getenv("HALO_H3_CHANGE_COLOR_MISSING_BLACK"))))
		for (k = count; k < 2; k++)
			for (c0 = 0; c0 < 3; c0++)
				lower[k][c0] = upper[k][c0] = 0.0f;
	return found;
}

/* (Firefight) the middle of the level's survival player starts (the starts marked for it: h3_level.c); FALSE none */
H2_ALIGN static boolean h3c_survival_centre(struct h3_cache *cache, float *centre)
{
	long count = 0, i, found = 0;
	unsigned long starts = 0;

	centre[0] = centre[1] = centre[2] = 0.0f;
	if (!h3_cache_block(cache, h3c.scenario + H3C_AT(0x24C), 0x1C, &count, &starts))
		return FALSE;
	for (i = 0; i < count; i++)
	{
		unsigned char const *e = h3_cache_at(cache, starts + 0x1CUL * (unsigned long)i, 0x1C);
		float p[3];

		if (!e || !(read16(e + 0x16) & 1))
			continue;
		memcpy(p, e, 12);
		centre[0] += p[0], centre[1] += p[1], centre[2] += p[2];
		found++;
	}
	if (!found)
		return FALSE;
	centre[0] /= (float)found, centre[1] /= (float)found, centre[2] /= (float)found;
	return TRUE;
}

/* a squad's zone's firing positions nearest it, in the level: how many written */
H2_ALIGN static long h3c_positions(struct h3c_squad const *s, struct h3_sandbox_palettes const *palettes,
	struct firing_position_definition *out, long room)
{
	struct h3_cache *cache = h3c.cache;
	long zone_count, position_count, i, k, written = 0;
	unsigned long zones, positions;
	float centre[3] = { 0.0f, 0.0f, 0.0f }, goal[3] = { 0.0f, 0.0f, 0.0f };
	float *distances;
	boolean toward;

	long zone, zone_first, zone_last;

	if (!h3_cache_block(cache, h3c.scenario + H3C_AT(H3C_SCNR_ZONES), h3c_odst() ? 0x3CUL : (unsigned long)H3C_ZONE_SIZE, &zone_count, &zones) || zone_count < 1)
		return 0;
	/* (a squad with no zone of its own - its objective's tasks name its areas -: every zone's positions) */
	zone_first = s->zone >= 0 && s->zone < zone_count ? s->zone : 0;
	zone_last = s->zone >= 0 && s->zone < zone_count ? s->zone : zone_count - 1;
	for (i = 0; i < s->location_count; i++)
	{
		for (k = 0; k < 3; k++)
			centre[k] += s->locations[i].position[k] / (float)s->location_count;
	}
	/* (Firefight: a survival squad's positions are the nearest to the way from its place to the players' starts, not to its
	place alone - it has to come to the players, and this engine's actors move among their encounter's positions only. A stand-in
	for the survival objective's areas, which are not read on an ODST level) */
	toward = h3c_odst() && !strncmp(s->name, "sq_sur_", 7) && __extension__ ({ boolean h3_survival_asked(void); h3_survival_asked(); }) &&
		h3c_survival_centre(cache, goal);
	distances = malloc(sizeof(float) * (size_t)room);
	if (!distances)
		return 0;
	/* (the room's nearest: kept sorted, the farthest pushed out) */
	for (zone = zone_first; zone <= zone_last; zone++)
	{
	if (!h3_cache_block(cache, zones + (h3c_odst() ? 0x3CUL : (unsigned long)H3C_ZONE_SIZE) * (unsigned long)zone + (h3c_odst() ? 0x24 : 0x28), H3C_FIRING_POSITION_SIZE, &position_count, &positions))
		continue;
	for (i = 0; i < position_count; i++)
	{
		float position[3], d;
		long at;

		if (!h3_cache_read(cache, positions + H3C_FIRING_POSITION_SIZE * (unsigned long)i, 12, position))
			continue;
		d = (position[0] - centre[0]) * (position[0] - centre[0]) + (position[1] - centre[1]) * (position[1] - centre[1]) +
			(position[2] - centre[2]) * (position[2] - centre[2]);
		if (toward)
		{
			/* (its distance from the segment centre .. goal) */
			float along[3], length = 0.0f, t = 0.0f;

			for (k = 0; k < 3; k++)
			{
				along[k] = goal[k] - centre[k];
				length += along[k] * along[k];
				t += (position[k] - centre[k]) * along[k];
			}
			t = length > 0.0f ? t / length : 0.0f;
			t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
			d = 0.0f;
			for (k = 0; k < 3; k++)
				d += (position[k] - centre[k] - t * along[k]) * (position[k] - centre[k] - t * along[k]);
		}
		if (written == room && d >= distances[room - 1])
			continue;
		if (palettes && palettes->in_level && !palettes->in_level(palettes->context, position))
			continue;
		for (at = written < room ? written : room - 1; at > 0 && distances[at - 1] > d; at--)
		{
			distances[at] = distances[at - 1];
			out[at] = out[at - 1];
		}
		distances[at] = d;
		memset(&out[at], 0, sizeof(out[at]));
		memcpy(&out[at].position, position, 12);
		out[at].group_index = 0;
		out[at].cluster_index = NONE;
		out[at].surface_index = NONE;
		if (written < room)
			written++;
	}
	}
	free(distances);
	return written;
}

/* a mission's difficulty scales: Halo 3's globals' (block at 0x410, laid
out as this engine's - enemy damage, vitality, shield, recharge, the
friends', infection forms, then the AI's rate of fire, errors, delays,
grenades and upgrades, easy to legendary each: checked value by value
against the kit's globals tag) over the kit's Halo CE ones, as Halo 2's
levels take theirs (h2_biped.c globals_write): normal enemy damage 0.775,
not 1. HALO_H3_DIFFICULTY_OLD=1 keeps the kit's */
H2_ALIGN static void h3c_difficulty_write(struct region *r, unsigned long instances)
{
	struct h3_cache_tag t;
	long globals_tag, count = 0;
	unsigned long address = 0, root, field, block;
	float values[32][4];
	short v, k;

	if (getenv("HALO_H3_DIFFICULTY_OLD") && atoi(getenv("HALO_H3_DIFFICULTY_OLD")))
		return;
	globals_tag = h3_cache_find_tag(h3c.cache, 'matg', NULL);
	if (h3c.kit_globals == NONE || globals_tag == NONE || !h3_cache_tag_get(h3c.cache, globals_tag, &t) || !t.address ||
		!h3_cache_block(h3c.cache, t.address + 0x410, sizeof(values), &count, &address) || count < 1 ||
		!h3_cache_read(h3c.cache, address, sizeof(values), values))
	{
		platform_log("h3 difficulty: Halo 3's block not found: the kit's scales stay");
		return;
	}
	/* (taken whole when its first value is enemy damage's: rising from easy
	to legendary) */
	if (!(values[0][0] > 0.0f && values[0][0] <= values[0][3] && values[0][3] < 10.0f))
	{
		platform_log("h3 difficulty: Halo 3's block not taken (first %.2f..%.2f)", values[0][0], values[0][3]);
		return;
	}
	root = h2w_root(r, instances, h3c.kit_globals);
	if (!root)
		return;
	field = root + offsetof(struct game_globals, difficulty_information);
	block = read32(region_at(r, field + 4));
	if ((long)read32(region_at(r, field)) < 1 || block < r->link)
		return;
	{
		struct game_globals_difficulty_information *d =
			(struct game_globals_difficulty_information *)region_at(r, block - r->link);

		for (v = 0; v < 32 && v < NUMBER_OF_GAME_DIFFICULTY_VALUES; v++)
			for (k = 0; k < 4; k++)
				d->values[v][k] = values[v][k];
	}
	platform_log("h3 difficulty: Halo 3's scales (enemy damage %.2f/%.2f/%.2f/%.2f, enemy recharge %.2f/%.2f/%.2f/%.2f, "
		"grenade chance %.2f/%.2f/%.2f/%.2f)", values[0][0], values[0][1], values[0][2], values[0][3], values[3][0], values[3][1],
		values[3][2], values[3][3], values[23][0], values[23][1], values[23][2], values[23][3]);
}

/* port: Halo 3's falling damage over the kit's Halo CE one, as Halo 2's levels
take theirs (h2_biped.c globals_write). Halo 3's globals (Assembly's Halo3MCC
matg plugin: falling damage 0x458, 0x78 each: harmful distance 0x0..0x4,
maximum distance 0x58, maximum falling velocity 0x6C, damage velocity bounds
0x70/0x74, all a second) - the retail game: harmful 6..10, deadly at 14, speeds
6.2/8.0/9.5. With the kit's, a short drop on Construct (the bot stepping off
its spawn ledge) killed the player outright. HALO_H3_FALLING_OLD=1 keeps the kit's */
struct h3c_ce_falling_damage
{
	long unused0[2];
	real falling_distance_lower_bound;
	real falling_distance_upper_bound;
	struct tag_reference falling_damage;
	long terminal_velocity_unused[2];
	real maximum_distance;
	struct tag_reference references[5];
	long unused7c[4];
	real runtime_maximum_falling_velocity;
	real runtime_minimum_damage_velocity;
	real runtime_maximum_damage_velocity;
};

typedef char verify_h3c_ce_falling_damage_size[sizeof(struct h3c_ce_falling_damage) == 0x98 ? 1 : -1];

H2_ALIGN static void h3c_falling_write(struct region *r, unsigned long instances)
{
	struct h3_cache_tag t;
	long globals_tag, count = 0;
	unsigned long address = 0, root, field, block;
	float lower, upper, deadly, most, low_speed, high_speed;

	if ((getenv("HALO_H3_FALLING_OLD") && atoi(getenv("HALO_H3_FALLING_OLD"))) || !h3c_falling_cache)
		return;
	globals_tag = h3_cache_find_tag(h3c_falling_cache, 'matg', NULL);
	if (h3c_falling_kit == NONE || globals_tag == NONE || !h3_cache_tag_get(h3c_falling_cache, globals_tag, &t) || !t.address ||
		!h3_cache_block(h3c_falling_cache, t.address + 0x458, 0x78, &count, &address) || count < 1)
	{
		platform_log("h3 falling damage: Halo 3's block not found: the kit's stays");
		return;
	}
	lower = h3_cache_readf(h3c_falling_cache, address);
	upper = h3_cache_readf(h3c_falling_cache, address + 0x4);
	deadly = h3_cache_readf(h3c_falling_cache, address + 0x58);
	most = h3_cache_readf(h3c_falling_cache, address + 0x6C);
	low_speed = h3_cache_readf(h3c_falling_cache, address + 0x70);
	high_speed = h3_cache_readf(h3c_falling_cache, address + 0x74);
	if (!(lower > 0.0f && upper > lower && deadly > upper && low_speed > 0.0f && high_speed > low_speed && most > high_speed && most < 100.0f))
	{
		platform_log("h3 falling damage: Halo 3's block not taken (%.2f..%.2f, %.2f; speeds %.2f %.2f %.2f)", lower, upper, deadly,
			low_speed, high_speed, most);
		return;
	}
	root = h2w_root(r, instances, h3c_falling_kit);
	if (!root)
		return;
	field = root + offsetof(struct game_globals, falling_damage);
	block = read32(region_at(r, field + 4));
	if ((long)read32(region_at(r, field)) < 1 || block < r->link)
		return;
	{
		struct h3c_ce_falling_damage *f = (struct h3c_ce_falling_damage *)region_at(r, block - r->link);

		platform_log("h3 falling damage: Halo 3's: harmful %.1f..%.1f, deadly %.1f, speeds %.2f/%.2f/%.2f wu/s "
			"(the kit's %.1f..%.1f, %.1f, %.2f/%.2f/%.2f)", lower, upper, deadly, low_speed, high_speed, most,
			f->falling_distance_lower_bound, f->falling_distance_upper_bound, f->maximum_distance,
			f->runtime_minimum_damage_velocity * 30.0f, f->runtime_maximum_damage_velocity * 30.0f,
			f->runtime_maximum_falling_velocity * 30.0f);
		f->falling_distance_lower_bound = lower;
		f->falling_distance_upper_bound = upper;
		f->maximum_distance = deadly;
		/* (this engine keeps them a tick's) */
		f->runtime_minimum_damage_velocity = low_speed / 30.0f;
		f->runtime_maximum_damage_velocity = high_speed / 30.0f;
		f->runtime_maximum_falling_velocity = most / 30.0f;
	}
}

/* the characters' tags written (first: their first tag; model_first: the
sandbox's models'; weapons_first: its weapons'), the scenario's actor
palette and encounters */
H2_ALIGN static boolean h3c_write(struct build *build, struct region *r, unsigned long instances, long first, long model_first,
	long weapons_first, unsigned long scenario_root, struct h3_sandbox_palettes const *palettes)
{
	long kit_biped = h3c.kit_biped, kit_collision = h3c.kit_collision, i, positions_written = 0, unarmed = 0;
	struct h2_biped_host host;
	boolean collision_made[H3C_MAXIMUM_SPECIES];
	struct firing_position_definition *positions;
	unsigned long encounters;

	(void)build;
	/* (every level's, multiplayer's too: before the characters' gathering is asked) */
	h3c_falling_write(r, instances);
	/* (a multiplayer level's players: h3_players.inc) */
	h3p_write(r, instances, first + h3c_own_tag_count(), model_first);
	if (!h3c.gathered)
		return !r->b.failed;
	if (kit_biped == NONE || !h2w_root(r, instances, kit_biped))
	{
		platform_log("h3 characters: the kit has no multiplayer cyborg biped: no characters written");
		return TRUE;
	}
	h3c_difficulty_write(r, instances);
	if (kit_collision == NONE)
	{
		/* (the kit biped's own collision model) */
		unsigned long id = read32(region_at(r, h2w_root(r, instances, kit_biped) + offsetof(struct biped_definition, object.collision_model) + 12));

		kit_collision = id != 0xFFFFFFFFUL ? (long)(id & 0xFFFF) : NONE;
	}
	/* the models' nodes and markers */
	for (i = 0; i < h3c.biped_count; i++)
	{
		struct h3c_biped *biped = h3c.bipeds[i];
		int h3_held_weapon_hand_on(void);

		/* (its "right hand" found where it holds its weapon - Halo 3's units hold theirs in hand
		(the original game: the Ark camp's Brutes hold their spikers); a marker written on every permutation
		was found by no lookup and the weapon taken in hand was put at the unit's pelvis, inside its body: every
		Brute's spiker, every Grunt's pistol was drawn there) */
		biped->model.hand_on_first_permutation = h3_held_weapon_hand_on() == 2;
		h2w_model_write(r, h2w_root(r, instances, model_first + biped->model.model), &biped->model);
	}
	/* each model's collision model and graph */
	memset(&host, 0, sizeof(host));
	host.context = r;
	host.alloc = h3c_host_alloc;
	host.at = h3c_host_at;
	host.block = h3c_host_block;
	host.data = h3c_host_data;
	host.failed = h3c_host_failed;
	host.link = r->link;
	for (i = 0; i < h3c.species_count && !r->b.failed; i++)
	{
		struct h3c_species *species = &h3c.species[i];
		unsigned long root;

		collision_made[i] = FALSE;
		if (species->first_biped == NONE || !species->graph)
			continue;
		collision_made[i] = h3c_collision_write(r, instances, first + H3C_TAG_COLLISION(i), h3c.cache, species,
			&h3c.bipeds[species->first_biped]->model, kit_collision);
		if (!collision_made[i])
			platform_log("h3 characters: %s: its collision model could not be made: the kit cyborg's", species->name);
		root = h2_graph_write(species->graph, &host);
		if (!root || r->b.failed)
		{
			platform_log("h3 characters: %s: its graph could not be written", species->name);
			return FALSE;
		}
		h3c_set_root(r, instances, first + H3C_TAG_GRAPH(i), root);
	}
	/* the bipeds: the kit's multiplayer cyborg with Halo 3's model, graph,
	collision model, pill, camera heights and team */
	for (i = 0; i < h3c.biped_count && !r->b.failed; i++)
	{
		struct h3c_biped const *biped = h3c.bipeds[i];
		struct h3c_species const *species = &h3c.species[biped->species];
		unsigned long root = h2w_tag_copy(r, h2w_root(r, instances, kit_biped), sizeof(struct biped_definition), 'bipd');
		struct biped_definition *d;
		short team = H3C_TEAM_COVENANT, c, n;

		if (r->b.failed)
			break;
		h3c_set_root(r, instances, first + H3C_TAG_BIPED(i), root);
		region_reference(r, root + offsetof(struct biped_definition, object.model), 'mode', tag_id(model_first + biped->model.model));
		region_reference(r, root + offsetof(struct biped_definition, object.animation_graph), 'antr', tag_id(first + H3C_TAG_GRAPH(biped->species)));
		if (collision_made[biped->species])
			region_reference(r, root + offsetof(struct biped_definition, object.collision_model), 'coll',
				tag_id(first + H3C_TAG_COLLISION(biped->species)));
		region_reference(r, root + offsetof(struct biped_definition, object.modifier_shader), 'shdr', 0xFFFFFFFFUL);
		for (c = 0; c < h3c.character_count; c++)
		{
			if (h3c.characters[c].biped == i)
				team = h3c.characters[c].team;
		}
		d = (struct biped_definition *)region_at(r, root);
		d->unit.default_team = team;
		memset(&d->unit.initial_weapons, 0, sizeof(d->unit.initial_weapons));
		d->object.bounding_radius = build->models[biped->model.model].radius > 0.1f ? build->models[biped->model.model].radius : 1.0f;
		d->object.bounding_offset.x = d->object.bounding_offset.y = d->object.bounding_offset.z = 0.0f;
		if (biped->standing > 0.2f && biped->standing < 2.5f && biped->crouching > 0.1f && biped->crouching <= biped->standing &&
			biped->radius > 0.05f && biped->radius < 1.5f)
		{
			d->biped.collision_height_standing = biped->standing;
			d->biped.collision_height_crouching = biped->crouching;
			d->biped.collision_radius = biped->radius;
		}
		if (biped->camera_standing > 0.1f && biped->camera_standing < 2.5f && biped->camera_crouching > 0.05f &&
			biped->camera_crouching <= biped->camera_standing)
		{
			d->biped.standing_camera_height = biped->camera_standing;
			d->biped.crouching_camera_height = biped->camera_crouching;
		}
		/* (the nodes the engine keeps by index: the pelvis and the head) */
		n = h2w_model_node(&biped->model, "pelvis");
		d->biped.runtime_pelvis_node_index = n != NONE ? n : 0;
		n = h2w_model_node(&biped->model, "head");
		d->biped.runtime_head_node_index = n != NONE ? n : 0;
		(void)species;
	}
	/* the actors */
	for (i = 0; i < h3c.character_count && !r->b.failed; i++)
	{
		unsigned long root;

		/* (a character whose unit is not made has no variant, but its tag is whole) */
		root = region_alloc(r, sizeof(struct actor_definition));
		if (r->b.failed)
			break;
		h3c_actor_write(&h3c.characters[i], (struct actor_definition *)region_at(r, root));
		h3c_set_root(r, instances, first + H3C_TAG_ACTOR(i), root);
	}
	/* the actor variants (their firing patterns: h3_ai.c's sources, begun again) */
	h3_ai_sources_reset();
	for (i = 0; i < h3c.variant_count && !r->b.failed; i++)
	{
		struct h3c_variant const *v = &h3c.variants[i];
		struct h3c_character const *c = &h3c.characters[v->character];
		long made = v->weapon != NONE ? h3_weapons_for(h3_cache_tag_name(h3c.cache, v->weapon)) : NONE;
		unsigned long root = region_alloc(r, sizeof(struct actor_variant_definition));

		if (r->b.failed)
			break;
		h3c_variant_write(c, v->weapon, (struct actor_variant_definition *)region_at(r, root));
		h3c_set_root(r, instances, first + H3C_TAG_VARIANT(i), root);
		region_reference(r, root + offsetof(struct actor_variant_definition, actor_reference), 'actr', tag_id(first + H3C_TAG_ACTOR(v->character)));
		region_reference(r, root + offsetof(struct actor_variant_definition, unit_reference), 'bipd', tag_id(first + H3C_TAG_BIPED(c->biped)));
		region_reference(r, root + offsetof(struct actor_variant_definition, major_upgrade_reference), 'actv', 0xFFFFFFFFUL);
		region_reference(r, root + offsetof(struct actor_variant_definition, ranged_combat.reference), 'weap',
			made != NONE ? tag_id(weapons_first + made) : 0xFFFFFFFFUL);
		region_reference(r, root + offsetof(struct actor_variant_definition, items.equipment_reference), 'eqip', 0xFFFFFFFFUL);
		if (made == NONE)
			unarmed++;
		/* (h3pc5: its biped's change colors for its variant - this
		engine's C and D, the shaders' primary and secondary, A and B white:
		the actor's unit takes them as it is made, actors.c. Without them a
		Grunt's armor and tank drew white, washed over as if shielded.
		HALO_H3_CHANGE_COLORS=0: none, as before) */
		if (c->biped != NONE && !(getenv("HALO_H3_CHANGE_COLORS") && !atoi(getenv("HALO_H3_CHANGE_COLORS"))))
		{
			float lower[2][3], upper[2][3];
			struct h3c_biped const *b = h3c.bipeds[c->biped];
			int found = h3c_change_colors(h3c.cache, b->bipd, b->variant, lower, upper);

			if (found)
			{
				unsigned long colors = region_block(r, root + offsetof(struct actor_variant_definition, change_colors), 4,
					0x20);
				int k, q;

				for (k = 0; k < 4 && !r->b.failed; k++)
				{
					unsigned char *o = region_at(r, colors + 0x20 * (unsigned long)k);

					for (q = 0; q < 3; q++)
					{
						writef(o + 4 * q, k < 2 ? 1.0f : lower[k - 2][q]);
						writef(o + 12 + 4 * q, k < 2 ? 1.0f : upper[k - 2][q]);
					}
				}
				if (getenv("HALO_H3_AI_DEBUG"))
					platform_log("h3 characters: %s (%s): change colors primary %.2f %.2f %.2f..%.2f %.2f %.2f, secondary %.2f %.2f %.2f..%.2f %.2f %.2f",
						c->name, b->variant, lower[0][0], lower[0][1], lower[0][2], upper[0][0], upper[0][1], upper[0][2],
						lower[1][0], lower[1][1], lower[1][2], upper[1][0], upper[1][1], upper[1][2]);
			}
		}
		if (getenv("HALO_H3_AI_DEBUG"))
			platform_log("h3 characters: variant %ld: %s with %s -> weapon %ld, biped %s", i, c->name,
				v->weapon != NONE ? h3_cache_tag_name(h3c.cache, v->weapon) : "(none)", made, h3c.bipeds[c->biped]->name);
	}
	/* the scenario's actor palette */
	{
		unsigned long palette = region_block(r, scenario_root + offsetof(struct scenario, ai_actor_palette), h3c.variant_count,
			sizeof(struct tag_reference));

		for (i = 0; i < h3c.variant_count && !r->b.failed; i++)
			region_reference(r, palette + sizeof(struct tag_reference) * (unsigned long)i, 'actv', tag_id(first + H3C_TAG_VARIANT(i)));
	}
	/* the encounters: a squad each, not created until the scripts place it */
	positions = malloc(sizeof(*positions) * H3C_MAXIMUM_POSITIONS);
	if (!positions)
		return FALSE;
	encounters = region_block(r, scenario_root + offsetof(struct scenario, ai_encounters), h3c.squad_count, sizeof(struct encounter_definition));
	for (i = 0; i < h3c.squad_count && !r->b.failed; i++)
	{
		struct h3c_squad const *s = &h3c.squads[i];
		unsigned long encounter = encounters + sizeof(struct encounter_definition) * (unsigned long)i, squad, locations;
		struct encounter_definition *e;
		struct squad_definition *d;
		/* up to 512 of its zone's firing positions, nearest its start first (this engine's most for an
		encounter): with 128 a squad's area ended about its start and it never came at a player outside it - the
		retail game's jungle walk grunts came to 13 units of the player at tv_jw_04 and fired (in Xenia), this port's held at
		16+ units, beyond their 14-unit firing range, for 100 s. HALO_H3_AI_POSITIONS=n: n at most (128 as before) */
		long room = getenv("HALO_H3_AI_POSITIONS") ? atol(getenv("HALO_H3_AI_POSITIONS")) : H3C_MAXIMUM_POSITIONS;
		long count, k;

		if (room < 16 || room > H3C_MAXIMUM_POSITIONS)
			room = H3C_MAXIMUM_POSITIONS;
		count = h3c_positions(s, palettes, positions, room);

		if (count)
		{
			unsigned long out = region_block(r, encounter + offsetof(struct encounter_definition, firing_positions), count,
				sizeof(struct firing_position_definition));

			if (r->b.failed)
				break;
			memcpy(region_at(r, out), positions, sizeof(*positions) * (unsigned long)count);
			positions_written += count;
		}
		squad = region_block(r, encounter + offsetof(struct encounter_definition, squads), 1, sizeof(struct squad_definition));
		if (r->b.failed)
			break;
		locations = region_block(r, squad + offsetof(struct squad_definition, starting_locations), s->location_count,
			sizeof(struct actor_starting_location));
		if (r->b.failed)
			break;
		for (k = 0; k < s->location_count; k++)
		{
			struct actor_starting_location *o = (struct actor_starting_location *)region_at(r,
				locations + sizeof(struct actor_starting_location) * (unsigned long)k);

			memcpy(&o->position, s->locations[k].position, 12);
			o->facing = s->locations[k].facing;
			o->cluster_index = NONE;
			o->noncombat_sequence_id = NONE;
			o->actor_variant_index = s->locations[k].variant;
			o->command_list_index = NONE;
		}
		d = (struct squad_definition *)region_at(r, squad);
		snprintf(d->name, sizeof(d->name), "%s", s->name);
		d->actor_palette_index = s->locations[0].variant;
		d->platoon_index = NONE;
		d->initial_state = H3C_STATE_GUARDING;
		d->default_state = H3C_STATE_GUARDING;
		d->unique_leader_type = 1;
		d->maneuver_squad_index = NONE;
		d->min_count = d->max_count = s->location_count;
		d->major_upgrade = _actor_major_upgrade_none;
		for (k = 0; k < MAXIMUM_NUMBER_OF_FIRING_POSITION_GROUPS; k++)
			d->firing_position_groups[k] = 1;
		e = (struct encounter_definition *)region_at(r, encounter);
		snprintf(e->name, sizeof(e->name), "%s", s->name);
		e->team_index = s->team != NONE ? s->team : H3C_TEAM_COVENANT;
		SET_FLAG(e->flags, 0, TRUE);    /* (not initially created) */
		e->manual_structure_bsp_reference_index = NONE;
		e->runtime_structure_bsp_reference_index = NONE;
		h3_campaign_squad_encounter(s->h3_index, (short)i);
	}
	free(positions);
	platform_log("h3 characters: written: %d bipeds, %d collision models and graphs, %d actors, %d actor variants (%ld unarmed), "
		"%d encounters, %ld firing positions", (int)h3c.biped_count, (int)h3c.species_count, (int)h3c.character_count,
		(int)h3c.variant_count, unarmed, (int)h3c.squad_count, positions_written);
	return !r->b.failed;
}

#else

/* (built alone: nothing - h2_level.c compiles it) */
typedef int h3_characters_compiled_in_h2_level;

#endif
