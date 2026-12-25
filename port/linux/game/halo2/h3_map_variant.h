/*
H3_MAP_VARIANT.H

Halo 3's map variants: the files a Forge session saves - the map's objects moved, removed and added -,
read from the player's own files and laid over a multiplayer map's scenario as its level is made
(h3_map_variant.c).
*/

#ifndef __H3_MAP_VARIANT_H
#define __H3_MAP_VARIANT_H

#include "cseries.h"

struct h3_cache;

enum
{
	H3_MAP_VARIANT_MAXIMUM_OBJECTS = 640,
	H3_MAP_VARIANT_MAXIMUM_QUOTAS = 256,
	/* (the file's own version number of the layout read here) */
	H3_MAP_VARIANT_VERSION = 13,
};

struct h3_map_variant_object
{
	boolean exists;
	/* 0x01 in use, 0x02 edited, 0x08 one of the scenario's own, 0x20 removed */
	unsigned short flags;
	/* which of the quotas it is one of (NONE: none) */
	long quota;
	/* it has a place of its own (the rest below) */
	boolean placed;
	float position[3];
	float forward[3], up[3];
	/* 0 an ordinary object, 1 a weapon, 2 a grenade, 4 a powerup, 5 equipment, 6-8 vehicles, 9-11
	teleporters, 12 a spawn point, 13 a respawn zone, 14-23 the game types' objects */
	unsigned char type;
	/* 0x04 placed in symmetric games, 0x08 in asymmetric ones */
	unsigned char mp_flags;
	unsigned short engines;
	/* (a teleporter's channel, a hill's or territory's order, a weapon's spare clips) */
	unsigned char shared;
	unsigned char spawn_seconds;
	unsigned char team;
	/* 0 none, 1 a sphere, 2 a cylinder, 3 a box; its sizes in world units */
	unsigned char shape;
	float width, length, top, bottom;
};

struct h3_map_variant_quota
{
	/* which object: the palette in the high 16 bits - 1 to 7 the scenario's Map Variant palettes
	(vehicles, weapons, equipment, scenery, teleporters, goals, spawners), 8 to 12 its placement
	palettes (scenery, vehicles, weapons, equipment, crates) -, the index in it in the low */
	unsigned long id;
	unsigned char minimum, maximum, count, most;
	float price;
};

struct h3_map_variant
{
	char title[64];
	char author[20];
	unsigned long map_id;
	long scenario_count;
	long object_count;
	long quota_count;
	/* x least and most, y, z */
	float bounds[6];
	float budget, spent;
	struct h3_map_variant_object objects[H3_MAP_VARIANT_MAXIMUM_OBJECTS];
	struct h3_map_variant_quota quotas[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
};

/* a map variant file's bytes read. FALSE: not one this reads, why says */
boolean h3_map_variant_read(
	unsigned char const *data,
	unsigned long size,
	struct h3_map_variant *variant,
	char *why,
	long why_size);

/* the map variant games are played on from now on: a file's path, a file's name in the map variant
folders beside the maps folder (map_variants, hopper_map_variants; ".mvar" may be left out) or a
variant's title. NULL or "": none, the maps as they are. Before this is called the setting
HALO_H3_MAP_VARIANT says */
void h3_map_variant_select(
	char const *name);
char const *h3_map_variant_selected(void);

/* (h3_cache_open) a map just opened: if a map variant is selected and it is this map's, the
scenario's placements are replaced by the variant's for this cache's readers */
void h3_map_variant_cache_opened(
	struct h3_cache *cache,
	char const *maps_directory);

/* the map variants of a map in the folders beside maps_directory, for a list: each one's file name
and title. The count */
struct h3_map_variant_name
{
	char file[96];
	char title[64];
};
long h3_map_variant_list(
	char const *maps_directory,
	unsigned long map_id,
	struct h3_map_variant_name *names,
	long maximum);

#endif
