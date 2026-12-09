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
	MAP_KIND_SHADOWRUN = 1 << 10,      /* SPIKE: Shadowrun mode (shadowrun_mode.h) */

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

/* ---------- a mode's hooks

What a mode (SPV3, Stubbs) or a family a map's header names (OpenSauce)
changes in how maps are found, listed, checked and read. The map code
(map_kind.c, map_families.c, map_packs.c, ce_map_checks.c, ce_resources.c,
tag_validate.c) asks these, never a mode by name. Each mode fills its own
(spv3_mode.c, opensauce_map.c, stubbs_mode.c) and registers it once, at the
start of main (shell_xbox.c), before any map is listed or opened; they are
asked in that order. A hook left NULL changes nothing. */

/* what an OpenSauce map's online check says (map_kind_online_rule) */
enum
{
	_map_kind_online_allowed,
	_map_kind_online_refused,
	/* (joined) the host's map not known yet: asked again, not refused for
	good */
	_map_kind_online_wait,
	/* (joined) the host's file is another than this machine's */
	_map_kind_online_needs_host_file,
};

struct map_kind_mode
{
	/* its kind (MAP_KIND_SPV3, MAP_KIND_STUBBS, MAP_KIND_OPENSAUCE) */
	unsigned long kind;
	/* whether the mode is on (its kind then given to every map) */
	boolean (*active)(void);
	/* whether a verified Halo PC cache's header is of its kind */
	boolean (*header_is)(void const *cache_header);

	/* a Custom Edition map's file, <file>.yelo (or .map), into path: looked
	for before Custom Edition's own places (first) and after them (last) */
	boolean (*map_path_first)(char const *file, char *path, long size);
	boolean (*map_path_last)(char const *file, char *path, long size);
	/* a folder ("maps_os") whose Custom Edition campaigns, <file>.yelo or
	<file>.map, are in the campaign's lists too, found by map_path_last */
	char const *campaign_folder;
	/* a resource map (bitmaps, sounds, loc) of its own into path */
	boolean (*resource_path)(char const *name, char *path, long size);
	/* whether a cache's header (its first 0x78 bytes) is for local play
	only: never in the lists games are hosted from */
	boolean (*header_local_only)(void const *cache_header);

	/* whether a pack's folder has menus of its kind (game.pack_menus) */
	boolean (*pack_present)(char const *pack);
	/* the pack whose levels are the mode's own campaign, not a pack's */
	char const *own_campaign_pack;

	/* whether tag data is in a block of its own (tag_validate.c) */
	boolean (*owns_data)(void const *address, long size);
	/* the Custom Edition tag cache's size, from the size so far */
	unsigned long (*tag_cache_size)(unsigned long size);

	/* a Custom Edition map's checks (ce_map_checks.c): they start; whether
	what its OpenSauce header asks for (flags; the header's bytes from its
	signature) can be met; whether it may load in the session played now
	(_map_kind_online_*); they end, passed or not; and what came of them
	(refusal NULL when it passed) */
	void (*check_started)(char const *map_name);
	boolean (*header_accepts)(char const *map_name, void const *header, unsigned long size, unsigned short flags);
	short (*online_rule)(char const *map_name, unsigned short flags, boolean multiplayer);
	void (*check_done)(boolean passed);
	void (*checked)(char const *map_name, char const *refusal);
	/* the survey logged as a map is checked, for tag data up to
	survey_tags_limit: whether a cache's header (0x800 bytes) wants its tags
	read too, and the survey of the header and the tags (NULL when not
	wanted) */
	unsigned long survey_tags_limit;
	boolean (*survey_wanted)(void const *cache_header);
	void (*survey)(char const *map_name, void const *cache_header, void const *tags, unsigned long tag_data_size,
		unsigned long file_size);

	/* the resource maps' (ce_resources.c): the set whose resources must be
	the stock files' own (NULL for none), and a resource missing from them */
	char const *(*stock_resource_set)(void);
	void (*resource_miss)(char const *kind, char const *tag_name);
};

/* a mode's hooks, once, at the start (shell_xbox.c): kept, not copied */
void map_kind_mode_register(
	struct map_kind_mode const *mode);

/* the modes registered, in order: NULL past the last */
struct map_kind_mode const *map_kind_mode_get(
	long index);

/* whether a mode of any of kinds is on */
boolean map_kind_mode_on(
	unsigned long kinds);

/* whether tag data is in a mode's own block */
boolean map_kind_owns_data(
	void const *address,
	long size);

/* the Custom Edition tag cache's size: custom_edition_size, or a mode's
for the map being checked or loaded */
unsigned long map_kind_tag_cache_size(
	unsigned long custom_edition_size);

/* a Custom Edition map's checks, through the modes' hooks (above).
map_kind_header_accepted is FALSE when no mode meets what the header asks;
map_kind_online_rule is the first answer that isn't allowed, else
_map_kind_online_allowed; map_kind_survey_limit is 0 when no mode surveys */
void map_kind_check_started(
	char const *map_name);
boolean map_kind_header_accepted(
	char const *map_name,
	void const *header,
	unsigned long size,
	unsigned short flags);
short map_kind_online_rule(
	char const *map_name,
	unsigned short flags,
	boolean multiplayer);
void map_kind_check_done(
	boolean passed);
void map_kind_checked(
	char const *map_name,
	char const *refusal);
unsigned long map_kind_survey_limit(
	void);
boolean map_kind_survey_wanted(
	void const *cache_header);
void map_kind_survey(
	char const *map_name,
	void const *cache_header,
	void const *tags,
	unsigned long tag_data_size,
	unsigned long file_size);

/* the set whose resources must be the stock resource maps' own, NULL for
none; and a resource the resource maps lack */
char const *map_kind_stock_resource_set(
	void);
void map_kind_resource_miss(
	char const *kind,
	char const *tag_name);

#endif
