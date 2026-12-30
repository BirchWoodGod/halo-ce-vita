/*
H3_FORGE.H

Halo 3 Forge's palette: a Halo 3 multiplayer map's
own Map Variant palettes - its vehicles, weapons, equipment, scenery and
teleporters, each with its display name, the most a map variant may hold
(0 or less: no limit of its own) and its price -, and the map's Sandbox
Budget, kept as the level is made (h3_level.c) with the made tag each entry
became. The port's Forge (port/common/modes/forge/game/forge.c) offers these on a Halo 3
map instead of every tag of the level, and counts the budget in Halo 3's
money as well as its own object count.

Offsets: Assembly's Halo3MCC scnr plugin (the 360 map is translated to MCC's
layout by h3_x360.c): Sandbox Budget 0x14; Map Variant Vehicle / Weapon /
Equipment / Scenery / Teleporter / Goal / Spawner palettes 0x1E0, 0x1EC,
0x1F8, 0x204, 0x210, 0x21C, 0x228, 0x1C each: object 0, display name 0x10,
maximum allowed 0x14, price per instance 0x18.
*/

#ifndef H3_FORGE_H
#define H3_FORGE_H

enum
{
	H3_FORGE_VEHICLES,
	H3_FORGE_WEAPONS,
	H3_FORGE_EQUIPMENT,
	H3_FORGE_SCENERY,
	H3_FORGE_TELEPORTERS,
	NUMBER_OF_H3_FORGE_PALETTES
};

#define H3_FORGE_MAXIMUM_ENTRIES 256
#define H3_FORGE_NAME_SIZE 48
#define H3_FORGE_PATH_SIZE 128

struct h3_forge_entry
{
	short palette;                        /* H3_FORGE_* */
	char path[H3_FORGE_PATH_SIZE];        /* Halo 3's tag */
	char display[H3_FORGE_NAME_SIZE];     /* its display name, made words ("Fusion Coil") */
	unsigned long display_id;             /* (its string id: its words in the map's locale, h3_forge_ui.c) */
	long maximum;                         /* the most a variant holds; 0 or less: no limit of its own */
	float price;
	/* the made tag (this engine's) and its group; made_name empty: not made */
	char made_name[H3_FORGE_PATH_SIZE];
	unsigned long made_group;
};

/* (h3_level.c, as a multiplayer level is made) the map's palette begun,
its entries added, done */
void h3_forge_begin(
	char const *map_name,
	float budget);
void h3_forge_add(
	struct h3_forge_entry const *entry);
void h3_forge_end(void);
/* (a level that is not a Halo 3 multiplayer map's) none */
void h3_forge_clear(void);

/* the palette of the level made last: its map ("" none), budget, entries */
char const *h3_forge_map(void);
float h3_forge_budget(void);
long h3_forge_count(void);
struct h3_forge_entry const *h3_forge_get(
	long index);

/* (h3_gametypes.c) whether the game played has symmetric rules (Halo 3's: One Flag, One Bomb, Infection,
Juggernaut and one-sided VIP games do not) */
int h3_gametypes_rules_symmetric(void);

#endif
