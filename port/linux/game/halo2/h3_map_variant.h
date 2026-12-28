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
	/* (the file's own numbers, as read or as h3_map_variant_object_place made them: what is written back) */
	boolean has_parent;
	unsigned long long parent;
	unsigned short cell[3];
	boolean up_default;
	unsigned long up_code;
	unsigned char turn;
	unsigned short sizes[4];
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

/* (the file's header fields this build keeps only to write them back: their meanings are not all known) */
struct h3_map_variant_header
{
	unsigned long long id;
	unsigned short title[16];
	char description[129];
	char author[17];
	unsigned char file_type;
	unsigned char flag;
	unsigned long long owner, size, date;
	unsigned long length, campaign;
	unsigned char engine, difficulty;
	unsigned short hopper;
	unsigned long long game;
	unsigned char version;
	unsigned long checksum;
	unsigned char built_in;
	unsigned char kind;
	unsigned short starts[14];
};

struct h3_map_variant
{
	struct h3_map_variant_header header;
	/* read from an Xbox 360 file (h3_saved_files.h): its quotas' ids are the tags as the map that saved it numbers
	them, until the variant is laid over a map (they are made that map's palettes' then), and its objects' places
	are the file's own floats */
	boolean x360;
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

/* (the files a player imports, h3_import.c) the folder imported map variants are kept in: <save root>/forge/imported */
void h3_map_variant_import_folder(
	char *out,
	size_t size);

/* a map variant's file written (the 'mvar' chunk between the files' own header and end chunks): its size,
0 when room is too small */
unsigned long h3_map_variant_write(
	struct h3_map_variant const *variant,
	unsigned char *out,
	unsigned long room);

/* an object's place set: position, forward and up made the file's numbers (a cell of the variant's bounds,
an up of a cube's face, a turn about it) and read back from them, as a file's would be */
void h3_map_variant_object_place(
	struct h3_map_variant const *variant,
	struct h3_map_variant_object *object,
	float const *position,
	float const *forward,
	float const *up);

/* a boundary's sizes set (shape 0 none, 1 sphere, 2 cylinder, 3 box), made the file's numbers */
void h3_map_variant_object_shape(
	struct h3_map_variant_object *object,
	unsigned char shape,
	float width,
	float length,
	float top,
	float bottom);

/* the map variant games are played on from now on: a file's path, a file's name in the map variant
folders beside the maps folder (map_variants, hopper_map_variants; ".mvar" may be left out) or a
variant's title. NULL or "": none, the maps as they are. Before this is called the setting
HALO_H3_MAP_VARIANT says */
void h3_map_variant_select(
	char const *name);
char const *h3_map_variant_selected(void);

/* (a machine that joined a network game) the host's map variant, which games are played on in place of this machine's
own choice while it is set: a file's path, or "" for none; cleared, this machine's own choice is played again.
h3_map_variant_host_get: whether one is set, and which */
void h3_map_variant_host_set(
	char const *path);
void h3_map_variant_host_clear(
	void);
boolean h3_map_variant_host_get(
	char *path,
	size_t size);

/* (a host) the file of the map variant its games of a map are played on: the one laid over the map, once it is
loaded, else the selected one's file (by its path or its name in the folders; a title alone is found as the map
loads; maps_directory: the maps folder, until a map has opened). FALSE: none, or not found */
boolean h3_map_variant_file(
	char const *map_name,
	char const *maps_directory,
	char *path,
	size_t size);

/* (h3_cache_open) a map just opened: if a map variant is selected and it is this map's, the
scenario's placements are replaced by the variant's for this cache's readers */
void h3_map_variant_cache_opened(
	struct h3_cache *cache,
	char const *maps_directory);

/* the map variant last laid over a map (h3_map_variant_cache_opened): its title, its budget and, of
each kind of its Map Variant palettes with a price, the tag's path, its minimum and maximum and
how many the variant holds - with none chosen, the map's plain variant (its default with its changes taken off),
what Forge starts from. FALSE: neither for that map (map_name: h3_cache_name's) */
enum
{
	H3_MAP_VARIANT_MAXIMUM_KINDS = 160,
	H3_MAP_VARIANT_PATH_SIZE = 128,
};
struct h3_map_variant_kind
{
	char path[H3_MAP_VARIANT_PATH_SIZE];
	unsigned char minimum, maximum, count;
	float price;
};
struct h3_map_variant_applied
{
	char map[32];
	char title[64];
	float budget;
	long kind_count;
	struct h3_map_variant_kind kinds[H3_MAP_VARIANT_MAXIMUM_KINDS];
};
boolean h3_map_variant_applied_get(
	char const *map_name,
	struct h3_map_variant_applied *applied);

/* a layout of the map loaded (by its name or title, or a file's path; "" the chosen one) written as an Xbox 360
map variant file at path: the 360 map's own object numbers and checksum (on the Collection's map, from the player's
360 copy of it in the data folder's maps_halo3_x360, else an imported 360 file of it; refused without either),
objects of kinds the 360 map hasn't left out. Not signed: a 360 takes it once the player's own tools have put it in a
package and signed it. FALSE, why said; how says how the objects were numbered */
boolean h3_map_variant_export_x360(
	char const *layout,
	char const *path,
	char *why,
	size_t why_size,
	char *how,
	size_t how_size);

/* (Forge's save) the session's map saved as a map variant file: the variant laid over the map - or, with none,
the map as it is, made from a variant of the map in the folders with its changes taken off -, the editor's changes
on it: each removed object one of the map's at that place (the nearest within a step), each added one a kind by
its tag's path, placed so. path: the file to write (a host path); title and author the variant's. FALSE, why said,
when it can't be made (no variant of the map to make it from, a full file) */
enum
{
	_h3_map_variant_edit_removed,
	_h3_map_variant_edit_added,
};
struct h3_map_variant_edit
{
	unsigned char kind;
	float position[3], forward[3], up[3];
	char path[H3_MAP_VARIANT_PATH_SIZE];
	/* (an added one's: 8 none, 0 red, 1 blue...; its respawn seconds) */
	unsigned char team, spawn_seconds;
	/* (an added one's) the games it is placed in: 0 every game, 1 symmetric ones, 2 asymmetric ones; a weapon's spare
	clips (NONE: not a weapon's, the shared number as the kind's other objects have it) */
	unsigned char symmetry;
	short spare_clips;
};
boolean h3_map_variant_save(
	char const *map_name,
	char const *path,
	char const *title,
	char const *author,
	struct h3_map_variant_edit const *edits,
	long edit_count,
	char *why,
	long why_size);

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

/* the imported map variants (h3_map_variant_import_folder's) of a map this machine has opened (map_name:
h3_cache_name's), by file name. The count; 0 when the map was never opened */
long h3_map_variant_imported_list(
	char const *map_name,
	struct h3_map_variant_name *names,
	long maximum);

#endif
