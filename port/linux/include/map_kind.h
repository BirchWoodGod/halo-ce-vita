/*
MAP_KIND.H

What kind of map is loaded, decided once as it opens (port/linux/game/
map_kind.c), for every part of the game that plays one kind its own way to
ask: the cache's format (the Xbox's, Halo PC's Custom Edition, HaloMD's,
MCC's), what a map built with other tools carries (OpenSauce's header, a
Chimera script of its own), where it came from (a map pack's folder, a
server's download) and the mode it is played in (SPV3, Stubbs). A map is
of several at once: an SPV3 level is Custom Edition, OpenSauce and SPV3.

The predicates the game had for each stay, as views of this one value:
cache_file_tags_are_ce (Halo PC's caches), opensauce_map_active (OpenSauce),
mcc_cache_tags_loaded (MCC). How each feature is chosen by kind, and which
wins where two families name the same thing, is docs/map-kinds.md.

A kind stands from the map's open until the next map opens, but OpenSauce's
and MCC's, which stand while their modules hold the map (as those
predicates always did).
*/

#ifndef MAP_KIND_H
#define MAP_KIND_H

/* ---------- constants */

enum
{
	/* the cache's format: one of these, while a map is open */
	MAP_KIND_XBOX = 1 << 0,            /* the Xbox's (its maps, a pack's, Stubbs') */
	MAP_KIND_CUSTOM_EDITION = 1 << 1,  /* Halo PC's Custom Edition (cache version 609) */
	MAP_KIND_HALOMD = 1 << 2,          /* Halo PC retail's (version 7): HaloMD's */
	MAP_KIND_MCC = 1 << 3,             /* MCC's */

	/* what its own tools put in it (a Halo PC cache only) */
	MAP_KIND_OPENSAUCE = 1 << 4,       /* OpenSauce's header, read (opensauce.h) */
	MAP_KIND_CHIMERA_LUA = 1 << 5,     /* a Chimera Lua script of its own in its header */

	/* where it came from */
	MAP_KIND_PACK = 1 << 6,            /* a map pack's folder (maps_<pack>) */
	MAP_KIND_DOWNLOADED = 1 << 7,      /* downloaded from a server (halo_map_families.h) */

	/* the mode it is played in */
	MAP_KIND_SPV3 = 1 << 8,            /* SPV3 mode (spv3_mode.h) */
	MAP_KIND_STUBBS = 1 << 9,          /* Stubbs mode (stubbs_mode.h) */

	/* Halo PC's caches, both versions */
	MAP_KIND_HALO_PC = MAP_KIND_CUSTOM_EDITION | MAP_KIND_HALOMD
};

/* ---------- globals */

/* the open map's kinds (map_kind.c); read through map_kind_is */
extern unsigned long map_kind_flags;

/* ---------- prototypes */

/* whether the open map is any of kinds */
static __inline__ boolean map_kind_is(
	unsigned long kinds)
{
	return (map_kind_flags & kinds) != 0;
}

/* a cache file's map opened (cache_files.c's scenario_tags_load): its kind,
from its header (version, the header as the file has it) and its name.
What its own tools put in it is read only for a Halo PC cache whose header
was verified (halo_pc_verified) */
void map_kind_open(
	void const *cache_header,
	long version,
	char const *map_name,
	boolean halo_pc_verified);

/* an MCC map's tags loaded, or unloaded (mcc_cache.c) */
void map_kind_mcc_loaded(
	char const *map_name);
void map_kind_mcc_unloaded(
	void);

/* an OpenSauce map unloaded (opensauce_map.c) */
void map_kind_opensauce_unloaded(
	void);

/* kinds as words for the log ("custom edition, opensauce, spv3"), in text
(size bytes) */
char const *map_kind_describe(
	unsigned long kinds,
	char *text,
	long size);

#endif
