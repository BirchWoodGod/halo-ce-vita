/*
CACHE_FILES.C

symbols in this file:
001A9180 00f0:
	_cache_files_map_directory (0000)
001A9270 0030:
	_scenario_tags_unload (0000)
001A92A0 0010:
	_tag_files_open (0000)
001A92B0 0010:
	_tag_files_close (0000)
001A92C0 0040:
	_tag_groups_checksum (0000)
001A9300 0010:
	_cache_files_get_checksum (0000)
001A9310 00b0:
	_tag_loaded (0000)
001A93C0 0020:
	_cache_files_enable_writes (0000)
001A93E0 0090:
	_cache_files_disable_writes (0000)
001A9470 0020:
	_tag_block_resize (0000)
001A9490 0020:
	_tag_data_resize (0000)
001A94B0 0020:
	_tag_block_add_element (0000)
001A94D0 0010:
	_tag_block_delete_element (0000)
001A94E0 0020:
	_tag_load (0000)
001A9500 0010:
	_tag_unload (0000)
001A9510 0020:
	_tag_file_get_path (0000)
001A9530 0010:
	_tag_reference_set (0000)
001A9540 0020:
	_tag_iterator_new (0000)
001A9560 0070:
	_tag_iterator_next (0000)
001A95D0 00f0:
	_cache_get_tag_instance (0000)
001A96C0 0100:
	_cache_file_header_verify (0000)
001A97C0 0090:
	_cache_files_give_time_to_precache (0000)
001A9850 0130:
	_scenario_tags_load (0000)
001A9980 0120:
	_scenario_structure_bsp_load (0000)
001A9AA0 0080:
	_scenario_structure_bsp_unload (0000)
001A9B20 00b0:
	_tag_get (0000)
001A9BD0 0020:
	_tag_get_name (0000)
001A9BF0 0020:
	_tag_get_group_tag (0000)
002A62D8 0009:
	??_C@_08NDLPNBDL@d?3?2maps?2?$AA@ (0000)
002A62E4 000c:
	??_C@_0M@KPLLEAGM@d?3?2maps_it?2?$AA@ (0000)
002A62F0 000c:
	??_C@_0M@OACCOJFB@d?3?2maps_es?2?$AA@ (0000)
002A62FC 000c:
	??_C@_0M@PDFFCMII@d?3?2maps_fr?2?$AA@ (0000)
002A6308 000c:
	??_C@_0M@EADFFBPG@d?3?2maps_de?2?$AA@ (0000)
002A6314 001e:
	??_C@_0BO@JHMCCGLN@no?5valid?5map?5directory?5exists?$AA@ (0000)
002A6334 0023:
	??_C@_0CD@DIDKODIK@c?3?2halo?2SOURCE?2cache?2cache_files@ (0000)
002A6358 001f:
	??_C@_0BP@GJKOKCFG@cache_file_globals?4tags_loaded?$AA@ (0000)
002A6378 0015:
	??_C@_0BF@KAIMLJJI@global_tag_instances?$AA@ (0000)
002A6390 003d:
	??_C@_0DN@EPHHKDMF@tag_block_resize?$CI?$CJ?5is?5not?5suppor@ (0000)
002A63D0 003c:
	??_C@_0DM@FNPDMPEA@tag_data_resize?$CI?$CJ?5is?5not?5support@ (0000)
002A6410 0042:
	??_C@_0EC@MOKCAFPK@tag_block_add_element?$CI?$CJ?5is?5not?5s@ (0000)
002A6458 0045:
	??_C@_0EF@NIGPCFB@tag_block_delete_element?$CI?$CJ?5is?5no@ (0000)
002A64A0 0035:
	??_C@_0DF@IIJGOBIP@tag_load?$CI?$CJ?5is?5not?5supported?5with@ (0000)
002A64D8 0037:
	??_C@_0DH@OJBEKPBJ@tag_unload?$CI?$CJ?5is?5not?5supported?5wi@ (0000)
002A6510 003e:
	??_C@_0DO@CMGIBDCM@tag_file_get_path?$CI?$CJ?5is?5not?5suppo@ (0000)
002A6550 003e:
	??_C@_0DO@PNBFAACM@tag_reference_set?$CI?$CJ?5is?5not?5suppo@ (0000)
002A6590 0022:
	??_C@_0CC@JDEMIPEM@i?5don?8t?5think?5?$CF08x?5is?5a?5tag?5inde@ (0000)
002A65B4 0028:
	??_C@_0CI@MCDCHEHF@?8?$CFs?8?5does?5not?5appear?5to?5be?5a?5cac@ (0000)
002A65DC 0036:
	??_C@_0DG@MBMNLMG@the?5cache?5file?5?8?$CFs?8?5belongs?5to?5a@ (0000)
002A6614 0026:
	??_C@_0CG@GAKJDLAF@the?5cache?5file?5?8?$CFs?8?5is?5an?5old?5ve@ (0000)
002A663C 002e:
	??_C@_0CO@BLPPGPI@signature?5is?5?8?$CFc?$CFc?$CFc?$CFc?8?0?5should?5@ (0000)
002A666C 002b:
	??_C@_0CL@BCHNHKGI@tag_instance?9?$DOgroup_tag?$DN?$DNSTRUCTU@ (0000)
002A6698 001c:
	??_C@_0BM@EFCFDCHK@?$CBtag_instance?9?$DObase_address?$AA@ (0000)
002A66B8 005e:
	??_C@_0FO@FEJCGGNA@cache_file_globals?4structure_bsp@ (0000)
002A6718 001b:
	??_C@_0BL@OICFEJJN@tag_instance?9?$DObase_address?$AA@ (0000)
002A6734 0027:
	??_C@_0CH@HHANGOKG@can?8t?5get?$CI?$CJ?5a?5tag?5with?5a?5base?5ad@ (0000)
002A675C 002e:
	??_C@_0CO@IDEKIPEG@expected?5tag?5group?5?8?$CFs?8?5but?5got?5@ (0000)
00316820 0018:
	_data_00316820 (0000)
004CCB20 080c:
	_bss_004ccb20 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries_windows.h"
#include "errors.h"
#include "tag_files/tag_groups.h"
#include "tag_files/files.h"
#include "cache_files.h"
#include "physical_memory_map.h"
#include "sound_cache.h"
#include "texture_cache.h"
#include "interface/ui_widget.h"
#ifdef HALO_BIG_ENDIAN
/* port: the maps in a big-endian console's byte order */
#include "cache_byte_swap.h"
#include "tag_byte_swap.h"
#endif
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
/* port: the console's swapped copies of a map's tags and BSPs */
#include "map_swap_cache.h"
#endif
#include "scenario/scenario_definitions.h"
#include "scenario/scenario.h"
#include "sound/sound_manager.h"
#include "tag_schema.h"
#include "halo_map_families.h"
/* port: what a map's header is (port/linux/game/content_map_header.h) */
#include "../../port/linux/game/content_map_header.h"
#include "../../port/linux/game/game_assets.h"
/* port: the Shadowrun prototype's pack, on every build: its maps' folder
(cache_files_map_directory) is chosen on the consoles too */
#include "shadowrun_mode.h" /* port: port/common/modes/shadowrun/game/shadowrun_mode.c */
#define CACHE_FILE_VERSION_IS_XBOX(version) \
	(content_map_family_of_version((uint32_t)(version)) == CONTENT_MAP_FAMILY_XBOX)
#ifdef HALO_MAP_LIST
#include "halo_map_packs.h"
#include "stubbs_mode.h"
#include "stubbs_looks.h"
#endif
#include "models/models.h"
#include "mcc_cache.h" /* independent MCC dispatch */
#include "map_kind.h"
#include "mcc_pause_runtime.h"

/* ---------- constants */

enum
{
	/* port: a vertex or index buffer in a cache file (a D3DResource: Common,
	Data, Lock), as cache_files_disable_writes counts them */
	CACHE_FILE_BUFFER_SIZE = 12,
	/* port: what cache_file_read rounds a read's size up to a multiple of
	(cache_files_windows.c) */
	CACHE_FILE_SECTOR_SIZE = 512,
};

/* ---------- macros */

#define STRUCTURE_BSP_TAG 'sbsp'
#ifndef HALO_CONSOLE_NO_FORGE
extern unsigned long cache_files_reserved_after_tags;
#define CACHE_FILES_RESERVED_AFTER_TAGS cache_files_reserved_after_tags
#else
#define CACHE_FILES_RESERVED_AFTER_TAGS 0
#endif
#define CACHE_FILE_TAG_HEADER_SIGNATURE 'tags'
#define CACHE_FILE_STRUCTURE_BSP_HEADER_SIGNATURE 'sbsp'
#define CACHE_FILE_HEADER_SIGNATURE 'head'
#define CACHE_FILE_FOOTER_SIGNATURE 'foot'

/* ---------- structures */

/* (struct cache_file_tag_instance: tag_groups.h) */

struct cache_file_tag_header
{
	/* read from the cache file: Xbox addresses */
	XPTR(struct cache_file_tag_instance) tag_instances;
	long scenario_tag_index;
	unsigned long checksum;
	long tag_count;
	long vertex_buffer_count;
	XPTR(void) vertex_buffers;
	long index_buffer_count;
	XPTR(void) index_buffers;
	unsigned long signature;
};

struct cache_file_structure_bsp_header
{
	/* read from the cache file: Xbox addresses */
	XPTR(void) base_address;
	long vertex_buffer_count;
	XPTR(void) vertex_buffers;
	long index_buffer_count;
	XPTR(void) index_buffers;
	unsigned long signature;
};

#if !defined(HALO_CUSTOM_EDITION) && (defined(HALO_ARK) || defined(HALO_HALO2))
/* port: (a build with the mode and without Halo PC's maps: a console's) */
#include "ark_direct.h"
#ifdef HALO_HALO2
#include "halo2_mode.h"
#endif
#endif
#ifdef HALO_CUSTOM_EDITION
/* port: Custom Edition maps (Halo PC's): their version, their tag cache
(platform.h), and their tag header, which has the models' vertices and
indices in one block of the file rather than Direct3D buffers */
/* (and Halo PC retail's, version 7: HaloMD's maps, played as <name>@md and
read as Custom Edition's are, their stock bitmaps' and sounds' data from
Custom Edition's resource maps, port/common/content/game/ce_resources.c). Which
version is which family: port/linux/game/content_map_header.h */
#define CACHE_FILE_VERSION_IS_PC(version) content_map_version_is_halo_pc((uint32_t)(version))
#define CE_TAG_CACHE_BASE CONTENT_MAP_TAG_BASE_HALO_PC
/* port: Custom Edition's, or OpenSauce's larger one for a map read with its
memory upgrades (port/common/modes/opensauce/game/opensauce_maps.c) */
#include "spv3_mode.h"
#if defined(HALO_HALO2)
#include "ark_direct.h" /* port: Halo 2 mode's levels made as they load */
#endif
#ifdef HALO_HALO2
#include "halo2_mode.h" /* port: port/linux/game/halo2_mode.c */
#endif
#include "opensauce.h"
#include "ce_gearbox_maps.h" /* port: port/common/content/game/ce_gearbox_maps.c */
#include "opensauce_maps.h"
#include "shadowrun_content.h" /* port: port/common/modes/shadowrun/game/shadowrun_content.c */
#define CE_TAG_CACHE_STOCK_SIZE 0x01700000UL
#define CE_TAG_CACHE_SIZE ((unsigned int)opensauce_maps_tag_cache_size(CE_TAG_CACHE_STOCK_SIZE))
/* what its load reads, against what was checked when it was opened
(port/common/content/game/ce_map_checks.c) */
boolean ce_map_loaded_tags_unchanged(void const *tag_data, unsigned long size);
boolean ce_map_loaded_bsp_unchanged(void const *reference, void const *bsp, unsigned long size);
boolean ce_map_loaded_unchanged(void);
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
/* a 64 MB console's Custom Edition tag cache, the Xbox's (port/xbox's
xbox_ce_files.c) */
#define CE_SHARED_TAG_CACHE_SIZE 0x01600000U
extern int platform_ce_alias;
void platform_ce_load_begin(void);
void platform_ce_load_end(void);
void platform_ce_alias_whole(void);
unsigned long platform_ce_room_end(unsigned long end_free);
void *platform_ce_scratch_malloc(size_t size);
void platform_ce_scratch_free(void *address);
#endif

struct cache_file_ce_tag_header
{
	XPTR(struct cache_file_tag_instance) tag_instances;
	long scenario_tag_index;
	unsigned long checksum;
	long tag_count;
	long model_part_count;
	long model_data_file_offset;
	long model_part_count_again;
	long vertex_data_size;
	long model_data_size;
	unsigned long signature;
};

/* port: the loaded Custom Edition map's own tags, before the game adds its
menus' (cache_file_ce_own_tag_count) */
static long cache_file_ce_own_tags;

#endif

/* port: the tag cache filled with 0xCD before a map's tags and around its
structure bsps. Halo 3 mode's tag cache in the 64-bit desktop clients is
larger than most of its levels need, and filled whole it would all be
memory in use: there the mode fills it, as far as levels have written
(halo3_mode_tag_cache_fill, FALSE outside Halo 3 mode:
port/linux/game/halo2_mode.c). A Halo 1 game in a build with the modes
fills it as a build without them does */
#ifdef HALO_HALO2
#define TAG_CACHE_FILL(tag_cache, start, size) \
	do \
	{ \
		if (!(HALO2_MODE() && halo3_mode_tag_cache_fill(tag_cache, start, size))) \
			csmemset(start, 0xCD, size); \
	} while (0)
#else
#define TAG_CACHE_FILL(tag_cache, start, size) csmemset(start, 0xCD, size)
#endif

struct cache_file_header
{
	unsigned long header_signature;
	long version;
	long file_length;
	byte reservedC[4];
	long tag_data_offset;
	long tag_data_size;
	byte reserved18[8];
	char name[0x20];
	char build[0x20];
	byte reserved60[4];
	unsigned long checksum;
	byte reserved68[0x794];
	unsigned long footer_signature;
};

struct cache_file_globals
{
	boolean tags_loaded;
	byte pad1[3];
	struct cache_file_header header;
	struct cache_file_tag_header *tag_header;
	struct cache_file_structure_bsp_header *structure_bsp_header;
};

typedef char verify_cache_file_tag_instance_size[
	sizeof(struct cache_file_tag_instance) == 0x20 ? 1 : -1];

typedef char verify_cache_file_tag_header_count_offset[
	offsetof(struct cache_file_tag_header, tag_count) == 0xC ? 1 : -1];

#ifndef HALO_64BIT
typedef char verify_cache_file_globals_size[
	sizeof(struct cache_file_globals) == 0x80C ? 1 : -1];
#endif
typedef char verify_cache_file_header_size[
	sizeof(struct cache_file_header) == 0x800 ? 1 : -1];

/* port: called with a map's name once its tags have loaded (the renderer's,
d3d8_gl.c, when it wants it) */
void (*cache_file_map_loaded_hook)(char const *map_name);

/* port: the maps' tags let go of so far, which starts tag_get's log of
empty tag references afresh for each map */
static unsigned long tag_get_empty_references_map;

/* ---------- prototypes */

static struct cache_file_tag_instance *cache_get_tag_instance(
	long tag_index);
static struct cache_file_tag_instance *cache_empty_tag_instance(
	long tag_index);
static boolean cache_file_region_contains(
	void const *region,
	unsigned long region_size,
	void const *address,
	long count,
	long element_size);
static boolean cache_file_tag_header_verify(
	struct cache_file_tag_header *tag_header,
	long tag_data_size,
	char const *scenario_name);
static boolean cache_file_structure_bsp_reference_verify(
	struct scenario_structure_bsp_reference *reference);

/* ---------- globals */

static struct cache_file_globals cache_file_globals = { 0 };
#ifdef HALO_CONSOLE_ACCESSOR_STATE
/* port: the loaded tags' count, for the consoles' inline tag_get
(tag_groups.h): the tag header's own while tags are loaded, else a 0 */
static long const cache_file_no_tags = 0;
long const *cache_file_loaded_tag_count = &cache_file_no_tags;
#define CACHE_FILE_TAG_COUNT_FOLLOW(loaded) \
	(cache_file_loaded_tag_count = (loaded) ? &cache_file_globals.tag_header->tag_count : &cache_file_no_tags)
#else
#define CACHE_FILE_TAG_COUNT_FOLLOW(loaded) ((void)0)
#endif
/* port: the name the map loaded last was loaded by (scenario_tags_load) */
static char cache_file_loaded_name[64];
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
/* port: the loaded map's parts as the console keeps their swapped copies
(map_swap_cache.h): set as an Xbox map's tags load, with the setting on, and
kept for its structure BSPs; map_name is empty for a map whose parts are not
kept (any other kind, or a map whose file could not be found) */
static struct map_swap_cache_part cache_file_swap_part;

static unsigned long cache_file_swap_hash(unsigned long hash, void const *data, unsigned long size)
{
	byte const *bytes = (byte const *)data;
	unsigned long index;

	for (index = 0; index < size; index++)
		hash = ((hash ^ bytes[index]) * 16777619UL) & 0xFFFFFFFFUL;
	return hash;
}

/* what the map's parts are of: its header, and its file's size and last
write time (a map put in its place has another), for every part */
static void cache_file_swap_part_begin(
	char const *map_name)
{
	char path[256];
	WIN32_FILE_ATTRIBUTE_DATA data;
	unsigned long hash = 2166136261UL;

	csmemset(&cache_file_swap_part, 0, sizeof(cache_file_swap_part));
	if (!map_swap_cache_enabled() ||
		csstrlen(map_name) >= (long)sizeof(cache_file_swap_part.map_name) ||
		!map_family_xbox_path(map_name, path, sizeof(path)) ||
		!GetFileAttributesExA(path, GetFileExInfoStandard, &data))
	{
		return;
	}
	hash = cache_file_swap_hash(hash, &cache_file_globals.header, sizeof(cache_file_globals.header));
	hash = cache_file_swap_hash(hash, &data.nFileSizeLow, sizeof(data.nFileSizeLow));
	hash = cache_file_swap_hash(hash, &data.nFileSizeHigh, sizeof(data.nFileSizeHigh));
	hash = cache_file_swap_hash(hash, &data.ftLastWriteTime, sizeof(data.ftLastWriteTime));
	cache_file_swap_part.map_hash = hash;
	cache_file_swap_part.map_size = data.nFileSizeLow;
	cache_file_swap_part.swap_version = tag_byte_swap_version();
	csstrcpy(cache_file_swap_part.map_name, map_name);
}

/* the part of the loaded map at offset (size bytes, read to address), or
NULL when its parts are not kept. Its copy has as many bytes as the map's
read writes, whole sectors (cache_file_read), so a load from the copy leaves
the memory as the map's read and swap leave it */
static struct map_swap_cache_part const *cache_file_swap_part_get(
	unsigned long kind,
	unsigned long file_offset,
	unsigned long size,
	unsigned long address)
{
	if (!cache_file_swap_part.map_name[0])
		return NULL;
	cache_file_swap_part.kind = kind;
	cache_file_swap_part.file_offset = file_offset;
	cache_file_swap_part.size = (size + 511UL) & ~511UL;
	cache_file_swap_part.address = address;
	return &cache_file_swap_part;
}

/* (a BSP's copy is read while the game plays on: the sound kept going, as
the map's own read does) */
static void cache_file_swap_read_idle(
	void)
{
	if (system_milliseconds() - sound_render_time() > 33)
	{
		sound_idle();
	}
}
#endif
extern struct cache_file_tag_instance *global_tag_instances;
#ifdef HALO_CONSOLE_TAG_LOOKUPS
/* port: the tags tag_loaded's slots are of (below), forgotten wherever
global_tag_instances is set */
static struct cache_file_tag_instance *tag_lookups_instances;
#define TAG_LOOKUPS_FORGET() (tag_lookups_instances = NULL)
#else
#define TAG_LOOKUPS_FORGET() ((void)0)
#endif
static char const *data_00316820[] =
{
	"d:\\maps_de\\",
	"d:\\maps_fr\\",
	"d:\\maps_es\\",
	"d:\\maps_it\\",
	"d:\\maps\\",
	NULL
};

/* ---------- private code */

static struct cache_file_tag_instance *cache_get_tag_instance(
	long tag_index)
{
	short absolute_index;
	struct cache_file_tag_instance *tag_instance;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		518,
		cache_file_globals.tags_loaded);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		519,
		global_tag_instances);

	absolute_index = (short)tag_index;
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		522,
		absolute_index >= 0 && absolute_index < cache_file_globals.tag_header->tag_count,
		csprintf(temporary, "i don't think %08x is a tag index", tag_index));
	/* port: an index that is not a tag (NONE, or one a map's data gave
	that nothing checked) is the empty tag, not whatever lies around the
	tag table */
	if (!cache_file_globals.tags_loaded || !global_tag_instances ||
		absolute_index < 0 || absolute_index >= cache_file_globals.tag_header->tag_count)
	{
		return cache_empty_tag_instance(tag_index);
	}

	tag_instance = &global_tag_instances[absolute_index];
#ifdef HALO_CUSTOM_EDITION
	/* port: a Custom Edition or HaloMD map's references may have the salt
	of another build of its tags (HaloMD's maps, edited by tools that
	renumbered them, do): Halo PC's engine took the index alone, as this
	does for such maps only (tag_get still checks the group). An Xbox map's
	are asserted as they always were */
	if (map_kind_is(MAP_KIND_HALO_PC))
		return tag_instance;
#endif
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		526,
		!(tag_index & 0xFFFF0000) || tag_instance->tag_index == tag_index,
		csprintf(temporary, "i don't think %08x is a tag index", tag_index));
	if ((tag_index & 0xFFFF0000) && tag_instance->tag_index != tag_index)
		return cache_empty_tag_instance(tag_index);

	return tag_instance;
}

/* port: the tag that a tag index that is not one gets (cache_get_tag_instance,
tag_get): no group, no name, and data that is all zeros, which whatever
reads it reads as an empty tag of its group (no elements in its blocks,
no tags referenced), and whatever writes it writes nowhere that matters.
It is zeroed again each time it is given. Logged once */
static struct cache_file_tag_instance *cache_empty_tag_instance(
	long tag_index)
{
	static struct cache_file_tag_instance empty_tag_instance;
	static boolean logged = FALSE;

	if (!logged)
	{
		logged = TRUE;
		error(_error_silent, "%08lx is not a tag index: an empty tag is used", (unsigned long)tag_index);
	}
	csmemset(&empty_tag_instance, 0, sizeof(empty_tag_instance));
	empty_tag_instance.tag_index = NONE;
	empty_tag_instance.group_tag = NONE;
	empty_tag_instance.parent_group_tags[0] = NONE;
	empty_tag_instance.parent_group_tags[1] = NONE;
#ifdef HALO_64BIT
	/* (Xbox addresses: an empty name in the Xbox address space) */
	{
		static char *empty_name;

		if (!empty_name)
			empty_name = malloc(1);
		if (empty_name)
			empty_name[0] = 0;
		empty_tag_instance.name = XBOX_ADDRESS(empty_name);
	}
	empty_tag_instance.base_address = XBOX_ADDRESS(tag_empty_data());
#else
	empty_tag_instance.name = "";
	empty_tag_instance.base_address = tag_empty_data();
#endif

	return &empty_tag_instance;
}

/* port: the tag cache a released build's Xbox maps are linked for, at the
Xbox's address (physical_memory_map.h): its 22 MB, or more for a build
whose executable made it larger (its tags are where an NTSC map's are; its
structure bsps load to the top of the larger cache). A map's header names
its build (port/linux/game/content_map_header.h knows them), so it can claim
only one of these sizes */
enum
{
	/* the Japanese release's (its executable makes and protects 0x1648000
	bytes at 0x803A6000; the NTSC and PAL releases', 0x1600000) */
	CACHE_FILE_JAPANESE_TAG_CACHE_SIZE = 0x1648000,
	/* the Asia release's (its executable's, 0x167D000 bytes at the same
	address: physical_memory_map.h) */
	CACHE_FILE_ASIA_TAG_CACHE_SIZE = TAG_CACHE_ASIA_SIZE,
	/* port: the Shadowrun prototype's (02.03.22.0274: tags at 0x803B0000,
	structure bsps load to 0x81D2D000) */
	CACHE_FILE_SHADOWRUN_TAG_CACHE_SIZE = 0x197D000,
};

/* the tag cache a build's Xbox maps are linked for (build is a cache file
header's, which need not end it): TAG_CACHE_SIZE unless its build's is
larger. It may be more than this build's tag cache (TAG_CACHE_MAXIMUM_SIZE,
a console's): cache_file_header_verify refuses such a map */
unsigned long cache_files_build_tag_cache_size(
	char const *build)
{
	switch (content_map_build_of(build, sizeof(cache_file_globals.header.build)))
	{
	case CONTENT_MAP_BUILD_JAPANESE:
		return CACHE_FILE_JAPANESE_TAG_CACHE_SIZE;
	case CONTENT_MAP_BUILD_ASIA:
		return CACHE_FILE_ASIA_TAG_CACHE_SIZE;
	case CONTENT_MAP_BUILD_SHADOWRUN:
	case CONTENT_MAP_BUILD_SHADOWRUN_2005:
		return CACHE_FILE_SHADOWRUN_TAG_CACHE_SIZE;
	default:
		break;
	}

	return TAG_CACHE_SIZE;
}

/* port: the largest tag cache a map can have here: TAG_CACHE_MAXIMUM_SIZE,
or in Shadowrun mode its own larger region (port/common/modes/stubbs/game/stubbs_mode.c),
less where the open map's cache starts in it */
static unsigned long cache_files_tag_cache_maximum_size(
	boolean open_map)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
	return stubbs_mode_tag_cache_region_size(TAG_CACHE_MAXIMUM_SIZE) - (open_map ? stubbs_mode_tag_cache_offset() : 0);
#else
	(void)open_map;
	return TAG_CACHE_MAXIMUM_SIZE;
#endif
}

/* the tag cache the open Xbox map's tags and structure bsps are checked
against: its build's, never more than this build's tag cache */
static unsigned long cache_file_tag_cache_size(
	void)
{
	unsigned long size = cache_files_build_tag_cache_size(cache_file_globals.header.build);
	unsigned long maximum = cache_files_tag_cache_maximum_size(TRUE);

	return size < maximum ? size : maximum;
}

/* port: whether count elements of element_size bytes at address all lie in
the region_size bytes at region (no elements always do): a map's pointers
and counts are checked so before anything follows them */
static boolean cache_file_region_contains(
	void const *region,
	unsigned long region_size,
	void const *address,
	long count,
	long element_size)
{
	unsigned long offset = (unsigned long)(POINTER_BITS(address) - POINTER_BITS(region));

	if (count == 0)
		return TRUE;

	return count > 0 &&
		POINTER_BITS(address) >= POINTER_BITS(region) &&
		offset <= region_size &&
		(unsigned long)count <= (region_size - offset) / (unsigned long)element_size;
}

/* port: whether the tag header of the tags just read (tag_data_size bytes
at the tag cache's base) can be trusted, as everything after trusts it:
its tag table and vertex and index buffers lie in the tag data, its tags'
count fits a tag index's absolute index, and it names a scenario tag */
static boolean cache_file_tag_header_verify(
	struct cache_file_tag_header *tag_header,
	long tag_data_size,
	char const *scenario_name)
{
	char const *problem = NULL;

	if (tag_header->signature != CACHE_FILE_TAG_HEADER_SIGNATURE)
	{
		problem = "signature";
	}
	else if (tag_header->tag_count <= 0 || tag_header->tag_count > UNSIGNED_SHORT_MAX)
	{
		problem = "tag count";
	}
	else if (!cache_file_region_contains(
		tag_header,
		tag_data_size,
		xbox_pointer(tag_header->tag_instances),
		tag_header->tag_count,
		sizeof(struct cache_file_tag_instance)))
	{
		problem = "tag table";
	}
	else if (!cache_file_region_contains(
		tag_header,
		tag_data_size,
		xbox_pointer(tag_header->vertex_buffers),
		tag_header->vertex_buffer_count,
		CACHE_FILE_BUFFER_SIZE))
	{
		problem = "vertex buffers";
	}
	else if (!cache_file_region_contains(
		tag_header,
		tag_data_size,
		xbox_pointer(tag_header->index_buffers),
		tag_header->index_buffer_count,
		CACHE_FILE_BUFFER_SIZE))
	{
		problem = "index buffers";
	}
	else
	{
		struct cache_file_tag_instance *tag_instances = xbox_pointer(tag_header->tag_instances);
		long scenario_absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_header->scenario_tag_index);
		long absolute_index;

		if (scenario_absolute_index >= tag_header->tag_count ||
			tag_instances[scenario_absolute_index].tag_index != tag_header->scenario_tag_index ||
			tag_instances[scenario_absolute_index].group_tag != SCENARIO_TAG)
		{
			problem = "scenario tag";
		}

		/* port: each tag's data lies in the tag cache, or there is none yet
		(a structure bsp's, set as it loads). Every tag_get goes by these.
		The port's own tags (menu_tags.c) are added after this, and may lie
		elsewhere */
		for (absolute_index = 0;
			!problem && absolute_index < tag_header->tag_count;
			absolute_index++)
		{
			void const *base_address = tag_instances[absolute_index].base_address ?
				xbox_pointer(tag_instances[absolute_index].base_address) : NULL;

			if (base_address &&
				!cache_file_region_contains(tag_header, cache_file_tag_cache_size(), base_address, 1, 1))
			{
				problem = "tag data address";
			}
		}
	}

	if (problem)
	{
		error(_error_silent, "the cache file '%s' is damaged: its tag header's %s is wrong", scenario_name, problem);

		return FALSE;
	}

	return TRUE;
}

/* port: whether a structure bsp reference (the scenario's) may be loaded:
its bytes lie in the map and fit the tag cache after the tag data, where
they are read to (rounded up to whole sectors, as the read is), and it
names a structure bsp tag */
static boolean cache_file_structure_bsp_reference_verify(
	struct scenario_structure_bsp_reference *reference)
{
	byte *tag_cache_base_address = physical_memory_get_tag_cache_base_address();
	long tag_data_size = cache_file_globals.header.tag_data_size;
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(reference->structure_bsp.index);
	unsigned long tag_cache_size = cache_file_tag_cache_size();
	long read_size;

	if (reference->file_offset < 0 ||
		reference->file_size < (long)sizeof(struct cache_file_structure_bsp_header) ||
		(unsigned long)reference->file_size > tag_cache_size ||
		reference->file_offset > cache_file_globals.header.file_length - reference->file_size)
	{
		error(
			_error_silent,
			"a structure bsp is damaged: %08x bytes at %08x, in %08x bytes",
			reference->file_size,
			reference->file_offset,
			cache_file_globals.header.file_length);

		return FALSE;
	}

	read_size = (reference->file_size + CACHE_FILE_SECTOR_SIZE - 1) & ~(CACHE_FILE_SECTOR_SIZE - 1);
	if (!cache_file_region_contains(
		tag_cache_base_address + tag_data_size,
		tag_cache_size - tag_data_size,
		xbox_pointer(reference->base_address),
		read_size,
		1))
	{
		error(
			_error_silent,
			"a structure bsp is damaged: its %08x bytes at %08x would load to %08lx, outside the tag cache",
			reference->file_size,
			reference->file_offset,
			(unsigned long)reference->base_address);

		return FALSE;
	}

	if (reference->structure_bsp.index == NONE ||
		absolute_index >= cache_file_globals.tag_header->tag_count ||
		global_tag_instances[absolute_index].tag_index != reference->structure_bsp.index ||
		global_tag_instances[absolute_index].group_tag != STRUCTURE_BSP_TAG)
	{
		error(
			_error_silent,
			"a structure bsp is damaged: %08x is not a structure bsp tag",
			reference->structure_bsp.index);

		return FALSE;
	}

	return TRUE;
}

/* ---------- public code */

/* (in every build: team_change.c asks it of the consoles without Custom Edition maps too) */
/* whether the loaded map is a Custom Edition map: its bitmaps' pixels are laid
out as Halo PC's (xbox_texture_cache.c) */
boolean cache_file_tags_are_ce(
	void)
{
	return cache_file_globals.tags_loaded && map_kind_is(MAP_KIND_HALO_PC);
}
#ifdef HALO_CUSTOM_EDITION
long cache_file_ce_own_tag_count(
	void)
{
	return cache_file_tags_are_ce() ? cache_file_ce_own_tags : 0;
}
#endif

/* port: the tag cache the map's tags are read into, and its size: a Custom
Edition map's is its own, larger (CE_TAG_CACHE_BASE), the others' the
Xbox's (physical_memory_map.c) */
void *cache_files_tag_cache(
	unsigned long *size)
{
#ifdef HALO_CUSTOM_EDITION
	if (map_kind_is(MAP_KIND_HALO_PC))
	{
		*size = CE_TAG_CACHE_SIZE;

		return xbox_pointer(CE_TAG_CACHE_BASE);
	}
#endif
	*size = cache_file_tag_cache_size();

	return physical_memory_get_tag_cache_base_address();
}

/* port: the open map's build (its header's, 0x20 bytes, not always ended),
for the Shadowrun prototype's two builds' tag caches (shadowrun_mode.c) */
char const *cache_files_open_build(
	void)
{
	return cache_file_globals.header.build;
}

char const *cache_files_map_directory(
	void)
{
	char const *map_directory;
	struct file_reference reference;
	long directory_index;

	switch (XGetLanguage())
	{
	case XC_LANGUAGE_GERMAN:
		map_directory = "d:\\maps_de\\";
		break;
	case XC_LANGUAGE_FRENCH:
		map_directory = "d:\\maps_fr\\";
		break;
	case XC_LANGUAGE_SPANISH:
		map_directory = "d:\\maps_es\\";
		break;
	case XC_LANGUAGE_ITALIAN:
		map_directory = "d:\\maps_it\\";
		break;
	default:
		map_directory = "d:\\maps\\";
		break;
	}
	/* port: the Shadowrun prototype's maps are its pack's (assets_shadowrun,
	or maps_s: xbox_files.c), never Halo's of the same name */
	if (shadowrun_mode_active())
		map_directory = "d:\\maps_" SHADOWRUN_MODE_PACK_ID "\\";

	if (!file_exists(file_reference_create_from_path(&reference, map_directory, TRUE)))
	{
		for (directory_index = 0; data_00316820[directory_index]; directory_index++)
		{
			if (file_exists(file_reference_create_from_path(
				&reference,
				data_00316820[directory_index],
				TRUE)))
			{
				map_directory = data_00316820[directory_index];
				break;
			}
		}

		match_vassert(
			"c:\\halo\\SOURCE\\cache\\cache_files.c",
			60,
			data_00316820[directory_index],
			"no valid map directory exists");
	}

	return map_directory;
}

void scenario_tags_unload(
	void)
{
	/* port: the high-res HUD forgets this map's bitmaps (port/linux/game/hud_hires_tags.c) */
#ifndef HALO_CONSOLE_NO_HIRES
	{
		extern void hud_hires_tags_unloaded(void);

		hud_hires_tags_unloaded();
	}
#endif
#ifdef HALO_DEVELOPER_FLAMES
	/* port: and the developer flames this map's flame sprite (developer_flames.c) */
	{
		extern void developer_flames_tags_unloaded(void);

		developer_flames_tags_unloaded();
	}
#endif
#ifdef HALO_HALO2
	halo2_mode_level_sounds_unloaded();
#endif
	sound_cache_close();
	texture_cache_close();
#ifdef HALO_VITA
	/* port: the Vita's renderer lets go of this map's decoded textures (its
	texture pool in video memory, the entries that point into it) and counts
	a new map, so the next map starts with the video memory a fresh start
	has. Without it every map a session loads keeps the pool its textures
	filled, and a second level through the menus starts with a few MB of
	video memory (port/vita/platform/d3d8_gxm.c renderer_map_unloaded) */
	{
		extern void (*platform_renderer_map_unloaded)(void);
		extern unsigned long halo_map_generation;

		if (platform_renderer_map_unloaded)
		{
			platform_renderer_map_unloaded();
		}
		halo_map_generation++;
	}
#endif
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: Forge's AI characters go first, the last tags added, after the
	caches that read from them (port/common/modes/forge/game/forge_ai_tags.c) */
	{
		extern void forge_ai_tags_map_unloaded(void);

		forge_ai_tags_map_unloaded();
	}
#endif
#ifdef HALO_HALO2
	halo2_mode_level_unloaded();
#endif
#ifdef HALO_CONSOLE_MARKER_LOOKUPS
	/* port: model_find_marker's remembered answers were this map's */
	model_marker_lookups_forget();
#endif
#ifdef HALO_MODS
	/* port: the mods' tags go, after the sound cache that held their
	sounds (port/common/content/game/mods.c) */
	{
		extern void mods_tags_unloaded(void);

		mods_tags_unloaded();
	}
#endif
#ifdef HALO_CUSTOM_EDITION
	/* port: what an OpenSauce map changed put back (port/common/modes/opensauce/game/opensauce_map.c) */
	opensauce_map_unloaded();
	map_kind_opensauce_unloaded();
#endif
	/* MCC's appended pause table unwinds before the native menu table. */
	{
		mcc_pause_runtime_unload();
	}
	/* port: the menus' tags go, and the map's own table comes back
	(port/linux/game/menu_tags.c): after the texture cache, which writes to
	the bitmaps it has loaded as it closes, theirs among them */
	{
		extern void menu_tags_unloaded(void);

		menu_tags_unloaded();
	}
	cache_file_close();
	if (mcc_cache_tags_loaded())
	{
		mcc_cache_tags_unload();
		cache_file_globals.tags_loaded = FALSE;
		tag_get_empty_references_map++;
		CACHE_FILE_TAG_COUNT_FOLLOW(FALSE);
		global_tag_instances = NULL;
		TAG_LOOKUPS_FORGET();
		return;
	}
#ifdef HALO_CUSTOM_EDITION
	/* (a Custom Edition map registered no Direct3D buffers) */
	if (map_kind_is(MAP_KIND_HALO_PC))
	{
		extern void ce_resources_tags_unloaded(void);
		extern void ce_models_tags_unloaded(void);
		extern void ce_hud_tags_unloaded(void);

		ce_resources_tags_unloaded();
		ce_models_tags_unloaded();
		ce_hud_tags_unloaded();
	}
	else
#endif
	tags_header_deregister_vertex_and_index_buffers(cache_file_globals.tag_header);
	cache_file_globals.tags_loaded = FALSE;
	tag_get_empty_references_map++;
	CACHE_FILE_TAG_COUNT_FOLLOW(FALSE);
	global_tag_instances = NULL;
	TAG_LOOKUPS_FORGET();

	return;
}

#ifndef HALO_CONSOLE_NO_FORGE
/* port: (Forge's AI characters on a multiplayer map, port/common/modes/forge/game/forge_ai_tags.c)
the tag cache's bytes past the map's tags that they hold, which a structure
bsp's load leaves as they are */
unsigned long cache_files_reserved_after_tags;

/* the tag cache's room past an Xbox map's tags, before its structure bsps,
16-byte aligned: its start and its size (0: none) */
void *cache_files_tag_room(
	unsigned long *size)
{
	struct scenario *scenario;
	byte *base = physical_memory_get_tag_cache_base_address();
	unsigned long start = ((unsigned long)cache_file_globals.header.tag_data_size + 15) & ~15UL;
	unsigned long end = cache_file_tag_cache_size();
	long index;

	long scenario_index;

	*size = 0;
#ifdef HALO_XBOX_CONSOLE
	/* port: (the texture cache gives back what it was lent of it) */
	texture_cache_lend(NULL, 0);
#endif
	/* (the scenario: the game's once it has one, else, while the map is
	still loading - Shadowrun mode's 2005 content: shadowrun_content.c -,
	the tag header's) */
	scenario_index = global_scenario_index;
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
	if (scenario_index == NONE && cache_file_globals.tags_loaded && shadowrun_mode_active())
		scenario_index = cache_file_globals.tag_header->scenario_tag_index;
#endif
	if (!cache_file_globals.tags_loaded || mcc_cache_tags_loaded() || scenario_index == NONE
#ifdef HALO_CUSTOM_EDITION
		|| map_kind_is(MAP_KIND_HALO_PC)
#endif
		)
	{
		return NULL;
	}
	scenario = tag_get(SCENARIO_TAG, scenario_index);
	for (index = 0; index < scenario->structure_bsp_references.count; index++)
	{
		struct scenario_structure_bsp_reference *reference = TAG_BLOCK_GET_ELEMENT(
			&scenario->structure_bsp_references, index, struct scenario_structure_bsp_reference);
		unsigned long offset = (unsigned long)((byte *)xbox_pointer(reference->base_address) - base);

		if (offset >= start && offset < end)
			end = offset;
	}
	if (end <= start)
		return NULL;
	*size = end - start;
	return base + start;
}
#endif

/* port: the loaded tags' table, and its tags' count, for the menus' tags
(port/linux/game/menu_tags.c), which a copy with theirs added replaces */
void *cache_files_tag_instances(
	long *count)
{
	*count = cache_file_globals.tags_loaded ? cache_file_globals.tag_header->tag_count : 0;
	return cache_file_globals.tags_loaded ? xbox_pointer(cache_file_globals.tag_header->tag_instances) : NULL;
}

void cache_files_set_tag_instances(
	void *instances,
	long count)
{
	cache_file_globals.tag_header->tag_instances = XBOX_ADDRESS(instances);
	cache_file_globals.tag_header->tag_count = count;
	global_tag_instances = instances;
	TAG_LOOKUPS_FORGET();
}

void tag_files_open(
	void)
{
	cache_files_initialize();

	return;
}

void tag_files_close(
	void)
{
	cache_files_dispose();

	return;
}

unsigned long cache_files_get_checksum(
	void)
{
	return cache_file_globals.header.checksum;
}

unsigned long tag_groups_checksum(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		327,
		cache_file_globals.tags_loaded);

	return cache_file_globals.tag_header->checksum;
}

#ifdef HALO_CONSOLE_TAG_LOOKUPS
/* port: where the last tags looked for by name were found, by the address of
the name asked for: the HUD asks for each of its elements' bitmaps this way
every frame (verify_tag_reference), each time a walk over the map's thousands
of tags. The tag a slot names is compared with the group and the name again,
so a slot left from another map, or half written by another thread, finds
nothing and the walk is made; the slots are cleared when the tags change, as
a walk may then stop at an earlier tag of the same name */
#define TAG_LOOKUP_SLOTS 256
static struct
{
	char const *name;
	long group_tag;
	long absolute_index;
} tag_lookups[TAG_LOOKUP_SLOTS];
static long tag_lookups_count;

static void tag_lookups_clear(
	void)
{
	csmemset(tag_lookups, 0, sizeof(tag_lookups));
}
#endif

long tag_loaded(
	long group_tag,
	char const *name)
{
#ifdef HALO_CONSOLE_TAG_LOOKUPS
	long slot = (long)((((unsigned long)name >> 2) ^ ((unsigned long)name >> 10)) % TAG_LOOKUP_SLOTS);
#endif
	/* port: a long, as the tags' count is (a short wrapped on a count past
	0x7FFF, and the walk never ended) */
	long absolute_index;
	long result = NONE;

	/* port: an empty tag reference (its name NULL, its index NONE) names no
	tag; _stricmp read through the NULL name (a seat HUD reference left empty
	in a mixed map's vehicle, as the PC rocket Warthog's on Xbox maps). From
	jz-k's halo-64 d3245ad */
	if (!name)
		return NONE;

	if (cache_file_globals.tags_loaded)
	{
		match_assert(
			"c:\\halo\\SOURCE\\cache\\cache_files.c",
			346,
			global_tag_instances);

#ifdef HALO_CONSOLE_TAG_LOOKUPS
		if (tag_lookups_instances != global_tag_instances ||
			tag_lookups_count != cache_file_globals.tag_header->tag_count)
		{
			tag_lookups_clear();
			tag_lookups_instances = global_tag_instances;
			tag_lookups_count = cache_file_globals.tag_header->tag_count;
		}
		if (tag_lookups[slot].name == name && tag_lookups[slot].group_tag == group_tag)
		{
			absolute_index = tag_lookups[slot].absolute_index;
			if (absolute_index >= 0 && absolute_index < cache_file_globals.tag_header->tag_count &&
				group_tag == global_tag_instances[absolute_index].group_tag &&
				!_stricmp(name, xbox_pointer(global_tag_instances[absolute_index].name)))
			{
				return global_tag_instances[absolute_index].tag_index;
			}
		}
#endif
		for (absolute_index = 0;
			absolute_index < cache_file_globals.tag_header->tag_count;
			absolute_index++)
		{
			if (group_tag == global_tag_instances[absolute_index].group_tag &&
				!_stricmp(name, xbox_pointer(global_tag_instances[absolute_index].name)))
			{
				result = global_tag_instances[absolute_index].tag_index;
#ifdef HALO_CONSOLE_TAG_LOOKUPS
				tag_lookups[slot].absolute_index = absolute_index;
				tag_lookups[slot].group_tag = group_tag;
				tag_lookups[slot].name = name;
#endif
				break;
			}
		}
	}

	return result;
}

/* port: tag_loaded for a reference that already holds an index: the tag at
that index is the answer when its group and name are the reference's, and the
walk over every tag (a string compare each) is only for one that is not.
The HUD asks for every bitmap it draws, every frame */
long tag_loaded_near(
	long group_tag,
	char const *name,
	long hint_index)
{
	short absolute_index = (short)hint_index;

	if (hint_index != NONE && cache_file_globals.tags_loaded && global_tag_instances &&
		absolute_index >= 0 && absolute_index < cache_file_globals.tag_header->tag_count)
	{
		struct cache_file_tag_instance *tag_instance = &global_tag_instances[absolute_index];

		char const *instance_name = xbox_pointer(tag_instance->name);

		/* (a reference or a tag with no name falls through to tag_loaded) */
		if (name && instance_name && tag_instance->tag_index == hint_index &&
			tag_instance->group_tag == group_tag && !_stricmp(name, instance_name))
		{
			return hint_index;
		}
	}

	return tag_loaded(group_tag, name);
}

void cache_files_enable_writes(
	void)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
	/* port: (Stubbs mode's tag cache is lower: port/common/modes/stubbs/game/stubbs_mode.c) */
	XPhysicalProtect((void *)(__UINTPTR_TYPE__)stubbs_mode_tag_cache_base(0x803A6000),
		stubbs_mode_tag_cache_region_size(TAG_CACHE_MAXIMUM_SIZE), PAGE_READWRITE);
#else
	/* port: (all of it: a map of a build with a larger one may load next) */
	XPhysicalProtect((void *)0x803A6000, TAG_CACHE_MAXIMUM_SIZE, PAGE_READWRITE);
#endif

	return;
}

void cache_files_disable_writes(
	void)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
	/* port: (Stubbs mode's tag cache is lower: port/common/modes/stubbs/game/stubbs_mode.c) */
	XPhysicalProtect((void *)(__UINTPTR_TYPE__)stubbs_mode_tag_cache_base(0x803A6000),
		stubbs_mode_tag_cache_region_size(TAG_CACHE_MAXIMUM_SIZE), PAGE_READONLY);
#else
	/* port: (all of it: past the map's build's tag cache, nothing is
	written either) */
	XPhysicalProtect((void *)0x803A6000, TAG_CACHE_MAXIMUM_SIZE, PAGE_READONLY);
#endif
	XPhysicalProtect(
		xbox_pointer(cache_file_globals.tag_header->vertex_buffers),
		cache_file_globals.tag_header->vertex_buffer_count * 12,
		PAGE_READWRITE);
	XPhysicalProtect(
		xbox_pointer(cache_file_globals.tag_header->index_buffers),
		cache_file_globals.tag_header->index_buffer_count * 12,
		PAGE_READWRITE);

	if (cache_file_globals.structure_bsp_header)
	{
		XPhysicalProtect(
			xbox_pointer(cache_file_globals.structure_bsp_header->vertex_buffers),
			cache_file_globals.structure_bsp_header->vertex_buffer_count * 12,
			PAGE_READWRITE);
		XPhysicalProtect(
			xbox_pointer(cache_file_globals.structure_bsp_header->index_buffers),
			cache_file_globals.structure_bsp_header->index_buffer_count * 12,
			PAGE_READWRITE);
	}

	return;
}

boolean tag_block_resize(
	struct tag_block *block,
	long count)
{
	error(_error_silent, "tag_block_resize() is not supported with a cache file active");

	return FALSE;
}

boolean tag_data_resize(
	struct tag_data *data,
	long size)
{
	error(_error_silent, "tag_data_resize() is not supported with a cache file active");

	return FALSE;
}

long tag_block_add_element(
	struct tag_block *block)
{
	error(_error_silent, "tag_block_add_element() is not supported with a cache file active");

	return NONE;
}

void tag_block_delete_element(
	struct tag_block *block,
	long element_index)
{
	error(_error_silent, "tag_block_delete_element() is not supported with a cache file active");

	return;
}

long tag_load(
	long group_tag,
	char const *name,
	unsigned long flags)
{
	error(_error_silent, "tag_load() is not supported with a cache file active");

	return NONE;
}

void tag_unload(
	long tag_index)
{
	error(_error_silent, "tag_unload() is not supported with a cache file active");

	return;
}

void tag_file_get_path(
	long group_tag,
	char const *name,
	char *path)
{
	error(_error_silent, "tag_file_get_path() is not supported with a cache file active");
	path[0] = 0;

	return;
}

void tag_reference_set(
	struct tag_reference *reference,
	unsigned long group_tag,
	char const *name)
{
	error(_error_silent, "tag_reference_set() is not supported with a cache file active");

	return;
}

void tag_iterator_new(
	struct tag_iterator *iterator,
	long group_tag)
{
	iterator->absolute_index = 0;
	iterator->group_tag = group_tag;

	return;
}

long tag_iterator_next(
	struct tag_iterator *iterator)
{
	long result = NONE;

	while (iterator->absolute_index < cache_file_globals.tag_header->tag_count)
	{
		struct cache_file_tag_instance *tag_instance =
			&global_tag_instances[iterator->absolute_index++];

		if (tag_instance &&
			(iterator->group_tag == NONE ||
			iterator->group_tag == tag_instance->group_tag ||
			iterator->group_tag == tag_instance->parent_group_tags[0] ||
			iterator->group_tag == tag_instance->parent_group_tags[1]))
		{
			result = tag_instance->tag_index;
			break;
		}
	}

	return result;
}

/* port: the name the map loaded (or being loaded) was loaded by: its file's,
<file>@ce and the like for the families past the Xbox's */
char const *cache_file_loaded_map_name(
	void)
{
	return cache_file_loaded_name;
}

/* port: the loaded map's cache header as its file has it (0x800 bytes), for
the map's facts in a Delta Stats batch (port/linux/src/map_report.h); NULL
while no map is loaded */
void const *cache_file_loaded_header(
	void)
{
	return cache_file_globals.tags_loaded ? &cache_file_globals.header : NULL;
}

#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
/* port: a read of the open map's file for Stubbs mode (stubbs_mode.c) */
static boolean cache_file_stubbs_read(
	long offset,
	long size,
	void *buffer)
{
	boolean read_complete = FALSE;

	if (offset < 0 || size <= 0 || offset > cache_file_globals.header.file_length - size)
		return FALSE;
	cache_file_read(NONE, offset, size, buffer, &read_complete, TRUE);
	while (!*(volatile boolean *)&read_complete)
		SwitchToThread();
	CACHE_FILE_READ_SEEN();
	return read_complete == TRUE;
}
#endif

boolean cache_file_header_verify(
	struct cache_file_header *header,
	char const *scenario_name,
	boolean fatal)
{
#ifdef HALO_BIG_ENDIAN
	/* port: in the console's byte order (a header read from a map; the
	copies on the cache drive are already) */
	cache_file_header_byte_swap(header);
#endif
	if (header->header_signature != CACHE_FILE_HEADER_SIGNATURE ||
		header->footer_signature != CACHE_FILE_FOOTER_SIGNATURE ||
		header->file_length < 0 ||
		(header->file_length > HALO2_ELSE(halo2_mode_file_length_limit(header), 0x11600000)
#ifdef HALO_CUSTOM_EDITION
			/* port: but a Halo PC map, which is read where it is, every
			offset in it checked against its file (ce_map_checks.c): it may
			be larger than the Xbox's largest (the_Cage's is 346 MB) */
			&& !CACHE_FILE_VERSION_IS_PC(header->version)
#endif
		) ||
		/* port: its name ends within its field (csstrlen read on past it) */
		!memchr(header->name, 0, sizeof(header->name)))
	{
		if (fatal)
		{
			match_vassert(
				"c:\\halo\\SOURCE\\cache\\cache_files.c",
				544,
				FALSE,
				csprintf(temporary, "'%s' does not appear to be a cache file", scenario_name));
		}

		return FALSE;
	}

	/* port: a Custom Edition map (Halo PC's, version 609: cache_files_windows.c) */
	if (!CACHE_FILE_VERSION_IS_XBOX(header->version)
#ifdef HALO_CUSTOM_EDITION
		&& !CACHE_FILE_VERSION_IS_PC(header->version)
#endif
		)
	{
		if (fatal)
		{
			match_vassert(
				"c:\\halo\\SOURCE\\cache\\cache_files.c",
				548,
				FALSE,
				csprintf(temporary, "the cache file '%s' is an old version", scenario_name));
		}

		return FALSE;
	}

#ifdef HALO_CUSTOM_EDITION
	/* port: a HaloMD map whose header gives its file's length as its tag
	data's size (as a HaloMD tool wrote nine of the archive's): its tag data
	is the rest of the file, as Halo PC's loader read it
	(port/common/content/game/ce_map_checks.c) */
	{
		extern long ce_map_header_tag_data_size(long version, long file_length, long tag_data_offset,
			long tag_data_size);
		long tag_data_size = ce_map_header_tag_data_size(header->version, header->file_length,
			header->tag_data_offset, header->tag_data_size);

		if (tag_data_size != header->tag_data_size)
		{
			error(_error_silent, "HaloMD map %s: its header gives the file's length (%ld bytes) as its tag data's "
				"size: read as the %ld bytes after its tag data's offset", scenario_name, header->file_length,
				tag_data_size);
			header->tag_data_size = tag_data_size;
		}
	}
#endif
	/* port: the map holds at least its header, and its tag data lies in it
	and fits the tag cache, which it is read into whole (a size rounded up
	to whole sectors still fits, the cache being whole sectors). Checked
	without overflow: the offset and size are each checked first. A
	Custom Edition map's goes in a larger tag cache of its own, and is
	checked further against its file before it is opened: ce_map_checks.c.
	An Xbox map's tag cache is its build's (cache_files_build_tag_cache_size):
	one of a build whose tag cache is larger than this build's (the
	Japanese release's, on a console; the Asia release's, where the data
	folder's own maps are another release's) cannot load, and says so */
	if (CACHE_FILE_VERSION_IS_XBOX(header->version) &&
		cache_files_build_tag_cache_size(header->build) > cache_files_tag_cache_maximum_size(FALSE))
	{
		error(
			_error_silent,
			"the map '%s' cannot load: its build (%.32s) needs a %lu KB tag cache, more than this one's %lu KB",
			scenario_name,
			header->build,
			cache_files_build_tag_cache_size(header->build) / 1024,
			cache_files_tag_cache_maximum_size(FALSE) / 1024);

		return FALSE;
	}
	if (header->file_length < (long)sizeof(struct cache_file_header) ||
		header->tag_data_offset < 0 ||
		header->tag_data_size < 0 ||
#ifdef HALO_CUSTOM_EDITION
		header->tag_data_size > (CACHE_FILE_VERSION_IS_PC(header->version) ?
			(long)opensauce_maps_header_tag_cache_size(header, CE_TAG_CACHE_STOCK_SIZE) :
			(long)cache_files_build_tag_cache_size(header->build)) ||
#else
		header->tag_data_size > (long)cache_files_build_tag_cache_size(header->build) ||
#endif
		header->tag_data_offset > header->file_length - header->tag_data_size)
	{
#ifdef HALO_CONSOLE_OVERSIZED_MAPS
		/* port: a map whose tags are larger than the tag cache (a map
		pack's, built for a larger one) is not damaged; it says so */
		if (header->tag_data_size > TAG_CACHE_SIZE
#ifdef HALO_CUSTOM_EDITION
			&& !CACHE_FILE_VERSION_IS_PC(header->version)
#endif
			)
		{
			error(
				_error_silent,
				"the map '%s' cannot load: its tags need %ld KB, more than the tag cache's %ld MB",
				scenario_name,
				(long)((header->tag_data_size + 1023) / 1024),
				(long)(TAG_CACHE_SIZE / (1024 * 1024)));

			return FALSE;
		}
#endif
		error(
			_error_silent,
			"the cache file '%s' is damaged: %08x bytes of tag data at %08x, in %08x bytes",
			scenario_name,
			header->tag_data_size,
			header->tag_data_offset,
			header->file_length);

		return FALSE;
	}

	return TRUE;
}

/* port: the builds of the released maps, by region (content_map_header.h's
known builds). Any build of a region plays multiplayer with the others; a
map of another build may differ in what machines send each other, so its
players cannot open the multiplayer menu (ui_widget.c,
ui_widget_launch_widget). A PAL build's maps are played as the NTSC maps are
(port/common/content/game/pal_tags.c) */

/* the region of a build's maps ("PAL" or "NTSC") if it is a released one's,
else NULL; build is a cache file header's (which need not end it) */
char const *cache_files_build_region(
	char const *build)
{
	struct content_map_known_build const *known =
		content_map_known_build_of(build, sizeof(cache_file_globals.header.build));

	return known ? known->region : NULL;
}

/* the region of the loaded map's build if it plays multiplayer, else NULL;
build gets the build */
char const *cache_files_multiplayer_region(
	char build[0x20])
{
	csstrncpy(build, cache_file_globals.header.build, 0x20);
	build[0x1F] = 0;
	/* port: the Shadowrun prototype's ui.map (build 02.03.22.0274) opens its
	System Link menus in its own mode, as its maps play there
	(cache_files_map_plays_multiplayer) */
	if (shadowrun_mode_active() &&
		shadowrun_mode_build(cache_file_globals.header.build, sizeof(cache_file_globals.header.build)))
	{
		return "NTSC";
	}

	return cache_files_build_region(cache_file_globals.header.build);
}

/* the header of the named map's file, an Xbox-format map's (version 5), in
header: FALSE when it has none to read, or it is not an Xbox-format map; build
gets its build, empty if unread. *pack whether it is a pack's map
(<file>@<pack>, in maps_<pack>) */
static boolean cache_files_map_xbox_header(
	char const *map_name,
	struct cache_file_header *header,
	char build[0x20],
	boolean *pack)
{
	char path[256];
	HANDLE file;
	boolean result = FALSE;

	build[0] = 0;
	*pack = FALSE;
	if (!map_name || !map_name[0])
		return FALSE;
	*pack = map_family_parse(tag_name_strip_path(map_name), NULL, 0) == _map_family_pack;
	/* port: (a pack's map, <file>@<pack>, in maps_<pack>) */
	if (!map_family_xbox_path(tag_name_strip_path(map_name), path, sizeof(path)))
		return FALSE;
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
		unsigned long bytes_read;

		if (ReadFile(file, header, sizeof(*header), &bytes_read, NULL) &&
			bytes_read == sizeof(*header) &&
			cache_file_header_verify(header, path, FALSE))
		{
			csstrncpy(build, header->build, 0x20);
			build[0x1F] = 0;
			result = CACHE_FILE_VERSION_IS_XBOX(header->version);
		}
		CloseHandle(file);
	}

	return result;
}

/* whether the named map plays multiplayer with the others: FALSE only for
a map other than a pack's whose header is of a build not listed above (a map
whose header cannot be read is left to precaching, which tells of a missing
map); build gets the map's build, empty if unread. The multiplayer menus check the loaded map's
(ui.map's) build; this checks a multiplayer map's own, which may be of
another build: the object and damage messages name definitions by tag
index, which differs between builds.

A pack's map (<file>@<pack>) plays whatever its build, if it is an Xbox-format
map: what makes the tag indexes agree is that every machine has the same
file, and every machine of ours checks that before it plays one (the host's
fingerprint of it, cache_files_map_pack_present, and Delta Peer's MAP). Its
tags are played as they are, as an NTSC map's are (only a listed PAL build's
are put back to the NTSC maps', pal_tags.c): the same on every machine,
since each has the same file. A machine that cannot say which file it has
(OpenCE's) is kept out of a game on one of an unlisted build
(cache_files_map_needs_delta) */
boolean cache_files_map_plays_multiplayer(
	char const *map_name,
	char build[0x20])
{
	struct cache_file_header header;
	boolean pack;

	if (mcc_level_name(map_name))
		return TRUE;
	if (!cache_files_map_xbox_header(map_name, &header, build, &pack))
		return TRUE;
	/* port: the Shadowrun prototype's maps (build 02.03.22.0274) in its own
	mode, whose machines all play its pack's files (shadowrun_mode.c) */
	if (shadowrun_mode_active() &&
		shadowrun_mode_build(header.build, sizeof(header.build)))
	{
		return TRUE;
	}

	return cache_files_build_region(header.build) != NULL || pack;
}

/* whether the named map is a pack's Xbox-format map of a build not listed
above, which a host plays only with machines that check they have its file
(Delta's: network_server_manager.c, network_game_server_delta_refusals). Kept
for the last map asked, by its name */
boolean cache_files_map_needs_delta(
	char const *map_name)
{
	static char last_name[64];
	static boolean last_result;
	struct cache_file_header header;
	char build[0x20];
	boolean pack;

	if (!map_name || !map_name[0] || map_family_parse(tag_name_strip_path(map_name), NULL, 0) != _map_family_pack)
		return FALSE;
	if (last_name[0] && !csstrncmp(last_name, map_name, sizeof(last_name)))
		return last_result;
	last_result = cache_files_map_xbox_header(map_name, &header, build, &pack) && pack &&
		!cache_files_build_region(header.build);
	csstrncpy(last_name, map_name, sizeof(last_name));
	last_name[sizeof(last_name) - 1] = 0;

	return last_result;
}

/* tells the player that maps of a build (a cache file header's) do not play
multiplayer: map_name the map's, or NULL for the player's maps */
void cache_files_show_multiplayer_unavailable(
	char const *map_name,
	char const *build)
{
	void platform_log(char const *format, ...);
	void platform_show_message(char const *title, char const *message);
	char message[320];

	if (map_name)
	{
		platform_log("multiplayer is unavailable: the map %s is of build %s, which is not supported", map_name, build);
		snprintf(
			message,
			sizeof(message),
			"The map %s (build %s) isn't supported for multiplayer.\n\nUse the released version of it, or ask in the Chupathingy Discord to get this build added.",
			tag_name_strip_path(map_name),
			build);
	}
	else
	{
		platform_log("multiplayer is unavailable: maps of build %s are not supported", build);
		snprintf(
			message,
			sizeof(message),
			"Your maps (build %s) aren't supported for multiplayer yet.\n\nAsk in the Chupathingy Discord to get them added.",
			build);
	}
	/* port: in Shadowrun mode, its name, and no word of ours on where to ask
	(its own game has no such message) */
	if (shadowrun_mode_active())
	{
		char *ask = strstr(message, "\n\n");

		if (ask)
			*ask = 0;
		platform_show_message("Shadowrun: multiplayer unavailable", message);
		return;
	}
	platform_show_message("Multiplayer unavailable", message);

	return;
}

/* port: whether a network game this machine hosts may not be on the named
map, a Custom Edition, HaloMD or Halo PC map whose file is on Chupathingy
maps' blacklist (port/linux/src/map_repo_game.c, map_repo_host_refused):
TRUE with what the host is told in message. The menus ask as a hosted game's
map is chosen (not split screen's), the dedicated server for every map it
would play (port/common/server/host/server_commands.c, server_map_playable). A map played
alone or in split screen isn't asked about: the player's copy is theirs */
boolean cache_files_map_host_refused(
	char const *map_name,
	char *message,
	long size)
{
#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION)
	int map_repo_host_refused(char const *path, char const *map_name, char *message, int size);
	char file[64];
	char path[256];
	short family;

	if (!map_name || !map_name[0])
		return FALSE;
	family = map_family_parse(tag_name_strip_path(map_name), file, sizeof(file));
	if (family == _map_family_xbox || family == _map_family_pack || !map_family_find(family, file, path, sizeof(path)))
		return FALSE;
	return map_repo_host_refused(path, file, message, (int)size) != 0;
#else
	(void)map_name;
	(void)message;
	(void)size;
	return FALSE;
#endif
}

/* port: the version of the map a network game is on, which the host sends
in its game record's map version (which the Xbox game left 0): a Custom
Edition map's whole-file hash's first 32 bits, as OpenCE's hosts of network
version 29 send it (port/linux/src/map_archive.h, map_archive_hash_version:
hashed once a run, map_file_hash.c), a HaloMD or Halo PC retail map's header
checksum, as hosts of 23 to 28 sent any Halo PC map's; either differs between
versions of a map. 0, which a client checks nothing for, for the Xbox's
maps, whose builds of other regions play together. A pack's Xbox map's
(<file>@<pack>) is its file's fingerprint (map_pack_fingerprint), on every
build: two versions of a pack have two. */
unsigned long cache_files_map_version(
	char const *map_name)
{
#ifdef HALO_HALO2
	/* (a Halo 2 or Halo 3 mode map: which files it is, and their digest -
	port/linux/game/halo2_mode.c; a client before it reads nothing of it) */
	{
		unsigned long identity = halo2_mode_map_identity(map_name);

		if (identity)
			return identity;
	}
#endif
	if (mcc_level_name(map_name))
		return mcc_cache_checksum(map_name);
#ifdef HALO_MAP_LIST
	{
		char pack_file[64], pack[MAP_PACK_ID_LENGTH + 1];

		if (map_name && map_family_parse(map_name, pack_file, sizeof(pack_file)) == _map_family_pack &&
			map_family_pack_id(map_name, pack, sizeof(pack)))
		{
			return map_pack_fingerprint(pack, pack_file);
		}
	}
#endif
#ifdef HALO_CUSTOM_EDITION
	/* (port/linux/src/map_file_hash.h) */
	int map_file_hash_version(char const *path, unsigned int *version);
	char file[64];
	char path[256];
	short family = map_family_parse(map_name, file, sizeof(file));
	struct cache_file_header header;
	unsigned long bytes_read = 0;
	unsigned int hash_version = 0;
	HANDLE handle;

	if (family == _map_family_xbox || !map_family_find(family, file, path, sizeof(path)))
		return 0;
	if (family == _map_family_custom_edition)
		return map_file_hash_version(path, &hash_version) ? hash_version : 0;
	handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (handle == INVALID_HANDLE_VALUE)
		return 0;
	if (!ReadFile(handle, &header, sizeof(header), &bytes_read, NULL) || bytes_read != sizeof(header))
		header.checksum = 0;
	CloseHandle(handle);
	return header.checksum;
#else
	(void)map_name;
	return 0;
#endif
}

/* port: a host's game's map (map_name, a buffer of size), as its settings
name it and the players' clients look for it: a Custom Edition map whose
file is named for its hash (<file>_<8 hex digits>, a download beside
another version of its name, or an older host's level name) is named by its
own name, as OpenCE's hosts of network version 29 name it, the game
record's version saying which of the files of that name it is; the host
plays that file (map_family_set_game_version). Its version
(cache_files_map_version). */
unsigned long cache_files_map_choose(
	char *map_name,
	long size)
{
#ifdef HALO_CUSTOM_EDITION
	/* (port/linux/src/map_archive.h) */
	int map_archive_hashed_name(char const *name, char *base, int base_size, unsigned int *prefix);
	char file[64];
	char base[64];
	char path[256];
	short family = map_family_parse(map_name, file, sizeof(file));
	unsigned long version;

	map_family_set_game_version(NULL, 0);
	if (family == _map_family_custom_edition && map_archive_hashed_name(file, base, (int)sizeof(base), NULL) &&
		map_family_find(family, file, path, sizeof(path)))
	{
		version = cache_files_map_version(map_name);
		if (version)
		{
			snprintf(map_name, (size_t)size, "%s%s", base, map_family_suffix(family));
			map_family_set_game_version(map_name, version);
			return version;
		}
	}
#endif
	{
		unsigned long chosen = cache_files_map_version(map_name);

#ifdef HALO_HALO2
		/* port: a Halo 2 or Halo 3 custom map's whole identity after its
		name (port/linux/game/halo2_mode.c); outside the modes nothing */
		halo2_mode_map_name_identity(map_name, size);
#endif
		(void)size;
		return chosen;
	}
}

#ifdef HALO_MAP_LIST
/* port: whether this machine has a pack's map (map_name, <file>@<pack>) of
the host's version (version, the host's fingerprint of it; 0 for any): when
not, what the player is told, naming the map and its pack by the library of
known Xbox mod maps (by the host's fingerprint), else by the pack's
maplist.txt, else by its file's name, and where it goes: the pack's folder,
assets_halo/<pack> (halo_map_packs.h, game_assets.h) */
static boolean cache_files_map_pack_present(
	char const *map_name,
	unsigned long version,
	char *message,
	long size)
{
	void platform_log(char const *format, ...);
	char file[64], pack[MAP_PACK_ID_LENGTH + 1], name[96], title[96], path[256];
	char folder[GAME_ASSETS_NAME_LENGTH + 1];
	unsigned long mine;

	map_family_parse(map_name, file, sizeof(file));
	map_family_pack_id(map_name, pack, sizeof(pack));
	game_assets_pack_shown(pack, folder, sizeof(folder));
	mine = map_pack_fingerprint(pack, file);
	if (mine && (!version || mine == version))
	{
		struct cache_file_header header;
		unsigned long bytes_read = 0;
		HANDLE handle;
		boolean verified = FALSE;

		/* (its header checked, as an Xbox map's is: precaching one that does
		not verify stops the game on the header's assert) */
		if (map_family_xbox_path(map_name, path, sizeof(path)) &&
			(handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL)) != INVALID_HANDLE_VALUE)
		{
			verified = ReadFile(handle, &header, sizeof(header), &bytes_read, NULL) && bytes_read == sizeof(header) &&
				cache_file_header_verify(&header, path, FALSE) && CACHE_FILE_VERSION_IS_XBOX(header.version);
			CloseHandle(handle);
		}
		if (verified)
		{
			if (version)
				platform_log("map version: %s is the host's %08lx", map_name, version);
			return TRUE;
		}
		platform_log("map damaged: %s's header does not verify", path);
		snprintf(message, (size_t)size, "Can't load %.63s from %s: the map file is damaged or not this game's",
			file, folder);
		return FALSE;
	}
	map_pack_names(pack, file, version, name, sizeof(name), title, sizeof(title));
	if (!mine)
	{
		platform_log("map missing: %s (maps_%s), the host's %08lx", map_name, pack, version);
		snprintf(message, (size_t)size, "This game uses %.63s's %.63s (%.63s.map in %s). Install it in %s "
			"and join again.", title, name, file, folder, folder);
	}
	else
	{
		platform_log("map version: %s is %08lx here, %08lx on the host", map_name, mine, version);
		snprintf(message, (size_t)size, "This game uses %.63s's %.63s, and your %s/%.63s.map is another "
			"version. Install the host's in %s and join again.", title, name, folder, file, folder);
	}
	return FALSE;
}
#endif

/* port: whether this machine has the map a network game is on (a client
joining it: network_client_manager.c); when not, tells the player which map
is missing and the folder to copy it into, in the error the main menu shows
next, rather than the damaged disc error that precaching a map that is not
there gives (cache_files_give_time_to_precache). A Halo PC map (<file>@ce,
@pc or @md) is looked for in its family's folders (halo_map_families.h), an
Xbox map in maps. (After OpenCE's build-145, which tells its players so.) A
Halo PC map must be the host's version (version, cache_files_map_version's
on the host: a Custom Edition map's hash's since network version 29, its
header checksum before, either taken; 0 for any). */
boolean cache_files_map_present(
	char const *map_name,
	unsigned long version)
{
	void platform_log(char const *format, ...);
	char const *cache_files_map_directory(void);
#ifdef HALO_CUSTOM_EDITION
	/* (port/linux/src/map_archive.h: Halo PC's own maps) */
	int map_archive_stock_name(char const *name);
	int map_archive_stock_message(char const *name, char *text, int size);
#endif
	wchar_t error_text[512];
	char file[64];
	char message[512];
	short family;
	short index;

	if (!map_name || !map_name[0])
		return TRUE;
	if (mcc_level_name(map_name))
		return mcc_cache_require(map_name, version);
#ifdef HALO_HALO2
	/* (Halo 2 mode: a Halo 2 map in maps_halo2, port/linux/game/halo2_mode.c) */
	if (halo2_mode_map_installed(map_name))
		return TRUE;
#endif
	family = map_family_parse(map_name, file, sizeof(file));
	/* (a pack's Xbox map: its maps_<pack> folder's file, of the host's
	fingerprint when the host says which) */
#ifdef HALO_MAP_LIST
	if (family == _map_family_pack)
	{
		if (cache_files_map_pack_present(map_name, version, message, sizeof(message)))
			return TRUE;
	}
	else
#endif
#ifdef HALO_CUSTOM_EDITION
#ifdef HALO_CONSOLE_NO_HALOMD_MAPS
	/* (a HaloMD map, which this console doesn't play: said so, and the map
	the next game opens on is the first one again, not this one, which the
	menus' list leaves out and could not change from) */
	if (family == _map_family_halomd)
	{
		void game_engine_override_map_name(char const *map_name);
		void main_set_multiplayer_map_name(char const *map_name);

		snprintf(message, sizeof(message), "%.63s is a HaloMD map. HaloMD maps can't be played on %s.", file,
			HALO_CONSOLE_NO_HALOMD_MAPS);
		game_engine_override_map_name("levels\\test\\carousel\\carousel");
		main_set_multiplayer_map_name("levels\\test\\carousel\\carousel");
	}
	else
#endif
	/* (Custom Edition's resource maps, which every map past the Xbox's reads:
	without them the map is refused as it loads, so the join is given up here,
	before it is downloaded or loaded, saying what is needed) */
	if (family != _map_family_xbox && !map_family_resources_ready(message, sizeof(message)))
	{
		platform_log("map %s: Custom Edition's resource maps are missing or not Custom Edition's", map_name);
	}
	else if (family != _map_family_xbox)
	{
		char path[256];
		boolean refused = FALSE;

		/* (the host's version of it, when the host says which: its file
		of the map's name, or one of another name of that version, which
		the game then loads: map_family_set_game_version) */
		map_family_set_game_version(map_name, version);
		if (map_family_find_version(family, file, version, path, sizeof(path)))
		{
			if (version)
				platform_log("map version: %s is the host's %08lx (%s)", map_name, version, path);
#ifdef HALO_GAME_BROWSER
			/* (a map on Chupathingy maps' blacklist, however it came here, is
			not played in another's game: port/linux/src/map_repo_game.c says
			why. A host was refused it as it chose it, unless it plays alone
			or in split screen: cache_files_map_host_refused) */
			{
				int map_repo_file_refused(char const *path, char const *map_name, char *message, int size);
				struct network_game_server *global_network_game_server_get(void);

				refused = !global_network_game_server_get() &&
					map_repo_file_refused(path, file, message, (int)sizeof(message)) != 0;
			}
#endif
			if (!refused)
				return TRUE;
		}
		if (refused)
			platform_log("map %s: on Chupathingy maps' blacklist, the join given up", map_name);
		else if (map_family_find(family, file, path, sizeof(path)))
		{
			platform_log("map version: %s is %08lx here, %08lx on the host", map_name, cache_files_map_version(map_name),
				version);
			if (family == _map_family_custom_edition && map_archive_stock_name(file))
			{
				char first[96], second[160], blocker[160];

				map_family_stock_need(file, version, first, sizeof(first), second, sizeof(second), blocker,
					sizeof(blocker));
				snprintf(message, sizeof(message), "Install this map yourself\r\n%s %s", first, second);
			}
			else
				snprintf(message, sizeof(message),
					"Your %s map %.63s is another version than the host's. Copy the host's %.63s.map into %s.",
					map_family_kind(family), file, file, map_family_folder(family));
#ifdef HALO_GAME_BROWSER
			/* (the host's version may be downloaded beside it, named for its
			hash: port/linux/src/map_download.c) */
			if (family == _map_family_custom_edition)
			{
				void browser_screen_map_missing(char const *file, unsigned long version);

				browser_screen_map_missing(file, version);
			}
#endif
		}
		/* (one of Halo PC's own maps, by its name or a hashed name's base:
		the player's to copy from their install, never downloaded:
		port/linux/src/map_archive.h) */
		else if (family == _map_family_custom_edition && map_archive_stock_name(file))
		{
			char first[96], second[160], blocker[160];

			map_family_stock_need(file, version, first, sizeof(first), second, sizeof(second), blocker, sizeof(blocker));
			snprintf(message, sizeof(message), "Install this map yourself\r\n%s %s", first, second);
#ifdef HALO_GAME_BROWSER
			/* (Online Games says so over the main menu, in place of this
			error: port/linux/game/browser_screen.c) */
			{
				void browser_screen_map_missing(char const *file, unsigned long version);

				browser_screen_map_missing(file, version);
			}
#endif
		}
		else
		{
			snprintf(message, sizeof(message), "You don't have the %s map %.63s. If you have it, copy %.63s.map into %s.",
				map_family_kind(family), file, file, map_family_folder(family));
#ifdef HALO_GAME_BROWSER
			/* (a Custom Edition map the player may download: Online Games
			offers it in place of this error once the main menu is back, and
			joins the game again: port/linux/game/browser_screen.c) */
			if (family == _map_family_custom_edition)
			{
				void browser_screen_map_missing(char const *file, unsigned long version);

				browser_screen_map_missing(file, version);
			}
#endif
		}
	}
	else
#endif
	{
		char path[256];
		HANDLE handle;

		if (family != _map_family_xbox)
		{
			snprintf(message, sizeof(message), "The map %.63s is a %s map, which this build doesn't play.", file,
				map_family_kind(family));
		}
		else
		{
			if (cache_files_precache_map_loaded(map_name))
				return TRUE;
			snprintf(path, sizeof(path), "%s%s.map", cache_files_map_directory(), file);
			handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
			if (handle != INVALID_HANDLE_VALUE)
			{
#ifdef HALO_XBOX_CONSOLE
				/* port: a map whose header does not verify is refused here, as
				a missing one is: precaching it (cache_file_read_header_from_dvd)
				halts the console with a blue screen on the header's assert */
				struct cache_file_header header;
				unsigned long bytes_read = 0;

				if (!ReadFile(handle, &header, sizeof(header), &bytes_read, NULL) ||
					bytes_read != sizeof(header) ||
					!cache_file_header_verify(&header, path, FALSE))
				{
					CloseHandle(handle);
					platform_log("map damaged: %s read %lu of %lu header bytes, or its header does not verify "
						"(not a cache file, an old version, or damaged)", path, bytes_read, (unsigned long)sizeof(header));
					snprintf(message, sizeof(message), "Can't load %.63s: the map file is damaged or not this game's", file);
					goto report;
				}
#endif
				CloseHandle(handle);
				return TRUE;
			}
#ifdef HALO_CUSTOM_EDITION
			/* (a host that names a Halo PC map as the game's own maps are
			named: OpenCE's builds before build-145) */
			if (map_family_find(_map_family_custom_edition, file, path, sizeof(path)))
			{
				snprintf(message, sizeof(message),
					"The host's map %.63s is a Halo PC map named for an older version of the game.", file);
			}
			else
#endif
			{
				snprintf(message, sizeof(message), "You don't have the map %.63s. If you have it, copy %.63s.map into maps.",
					file, file);
			}
		}
	}
#ifdef HALO_XBOX_CONSOLE
report:
#endif
	platform_log("map missing: %s", message);
	for (index = 0; message[index] && index < NUMBEROF(error_text) - 1; index++)
		error_text[index] = (wchar_t)(unsigned char)message[index];
	error_text[index] = 0;
	display_error_text_when_main_menu_loaded(error_text);

	return FALSE;
}

/* port: whether this machine has the map (as a game names it) to load:
an Xbox map's file in maps (or the map precached already), a pack's in its
maps_<pack>, a Custom Edition, HaloMD or Halo PC map's in its family's
folders with Custom Edition's resource maps beside them (not a HaloMD map on
a console that doesn't play them). A dedicated server asks the same before
its own checks (server_map_playable). Nothing is shown
to the player: a host asks before it sets a game on the map (a playlist's next
entry, network_game_server_change_map_name), for a map it lacks would take
its own machine, and so the game, down (#1106). An MCC level
(mcc_maps\<package>\<level>: maps_mcc or a Steam Workshop item) is there if
its map is (mcc_cache_available: its resources, the item's own or MCC's
shared sets, are checked as it loads); an MCC-format map in another family's
folder counts as missing (map_family_find_mcc) */
boolean cache_files_map_installed(
	char const *map_name)
{
	char const *cache_files_map_directory(void);
	char file[64];
	char path[256];
	short family;
	HANDLE handle;

	if (!map_name || !map_name[0])
		return FALSE;
	if (mcc_level_name(map_name))
		return mcc_cache_available(map_name);
#ifdef HALO_HALO2
	/* (Halo 2 mode: a Halo 2 map in maps_halo2, port/linux/game/halo2_mode.c) */
	if (halo2_mode_map_installed(map_name))
		return TRUE;
#endif
	family = map_family_parse(map_name, file, sizeof(file));
#ifdef HALO_MAP_LIST
	if (family == _map_family_pack)
	{
		if (!map_family_xbox_path(map_name, path, sizeof(path)))
			return FALSE;
		handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		if (handle == INVALID_HANDLE_VALUE)
			return FALSE;
		CloseHandle(handle);
		return TRUE;
	}
#endif
	if (family != _map_family_xbox)
	{
#ifdef HALO_CUSTOM_EDITION
#ifdef HALO_CONSOLE_NO_HALOMD_MAPS
		/* (a console that doesn't play HaloMD maps: cache_files_map_present) */
		if (family == _map_family_halomd)
			return FALSE;
#endif
		return map_family_resources_ready(NULL, 0) && map_family_find(family, file, path, sizeof(path));
#else
		return FALSE;
#endif
	}
	if (cache_files_precache_map_loaded(map_name))
		return TRUE;
	snprintf(path, sizeof(path), "%s%s.map", cache_files_map_directory(), file);
	handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (handle == INVALID_HANDLE_VALUE)
		return FALSE;
	CloseHandle(handle);
	return TRUE;
}

boolean cache_files_give_time_to_precache(
	char const *map_name)
{
	boolean result = FALSE;

	if (mcc_level_name(map_name))
		return mcc_cache_precache_ready(map_name); /* port: MCC readiness polling, not admission */

	/* port: no map named yet is nothing to precache. A client joining over
	the internet asks for its multiplayer map (network_game_client_update_precache_status)
	before the host's settings name it: an empty name, which matched a cache
	file slot not yet used, and once all six hold maps (two campaign levels,
	the main menu and three multiplayer maps played) matched none, so was
	taken for a map missing from the disc (the damaged disc error) */
	if (!map_name || !map_name[0])
		return FALSE;
	if (cache_files_precache_map_loaded(map_name))
	{
		result = TRUE;
	}
	else
	{
		if (cache_files_precache_in_progress() &&
			!cache_files_precache_is_copying_map(map_name))
		{
			cache_files_precache_map_end();
		}

		/* port: a map whose copy failed, or that can't be copied at all, is
		not tried again each frame, nor the damaged disc error's for good: the
		game that needs it refuses it as it starts (network_game_create_game_objects,
		game_precache_new_map_refusable), and goes back to the menus */
		static char refused_map_name[256];

		if (cache_files_precache_in_progress())
		{
			real progress;
			short status = cache_files_precache_map_status(&progress);

			if (status == 2)
			{
				error(_error_silent, "background copy of map '%s' failed: it is refused when its game starts", map_name);
				cache_files_precache_map_abandon();
				strncpy(refused_map_name, map_name, sizeof(refused_map_name) - 1);
				refused_map_name[sizeof(refused_map_name) - 1] = 0;
			}
			else if (status == 1)
				cache_files_precache_map_end();
		}
		else if (_stricmp(refused_map_name, map_name) != 0)
		{
			cache_files_precache_set_priority(0);
			if (!cache_files_precache_map_begin(map_name, FALSE))
			{
				error(_error_silent, "map '%s' can't be copied: it is refused when its game starts", map_name);
				strncpy(refused_map_name, map_name, sizeof(refused_map_name) - 1);
				refused_map_name[sizeof(refused_map_name) - 1] = 0;
			}
		}
	}

	return result;
}

#ifdef HALO_XBOX_CONSOLE
/* port: the original Xbox's tag cache holds an Xbox map's tags at its start
and its structure BSPs where the map says, near its end (a stock
multiplayer map's: about 7 MB and 1 MB of 22 MB). What lies between them
is free while the map is loaded: lent to the texture cache, in whole pages
of its (texture_cache_lend), until the map closes. A BSP is read to its own
place only; a level's several all lie above the lowest.
Only an Xbox map's own (not the menus', not a Custom Edition map's, whose
loader has this whole tag cache: port/xbox's xbox_ce_files.c, nor Stubbs',
OpenSauce's or MCC's), and past anything kept after its tags
(CACHE_FILES_RESERVED_AFTER_TAGS).
Based on Halo 1 Unlimited by Llama Juice (AnthonyChester3D), CC0, commit
e2990206. */
static void cache_file_lend_free_tag_memory(
	void)
{
	byte *tag_cache = physical_memory_get_tag_cache_base_address();
	unsigned long tag_cache_size = cache_file_tag_cache_size();
	byte *start;
	byte *end = tag_cache + tag_cache_size;
	struct cache_file_tag_header *tag_header = cache_file_globals.tag_header;
	struct scenario *scenario;
	long index;

	if (!cache_file_globals.tags_loaded || !tag_header || tag_header->scenario_tag_index == NONE ||
		!map_kind_is(MAP_KIND_XBOX) || mcc_cache_tags_loaded() ||
		map_kind_is(MAP_KIND_HALO_PC | MAP_KIND_MCC | MAP_KIND_OPENSAUCE | MAP_KIND_STUBBS | MAP_KIND_SHADOWRUN |
			MAP_KIND_SPV3) ||
		!_stricmp(cache_file_globals.header.name, "ui") ||
		cache_file_globals.header.tag_data_size <= 0 ||
		(unsigned long)cache_file_globals.header.tag_data_size + CACHE_FILES_RESERVED_AFTER_TAGS >= tag_cache_size)
	{
		return;
	}
	start = tag_cache + ((cache_file_globals.header.tag_data_size + CACHE_FILES_RESERVED_AFTER_TAGS + 0x3FFF) &
		~0x3FFF);
	scenario = tag_get(SCENARIO_TAG, tag_header->scenario_tag_index);
	if (!scenario)
		return;
	for (index = 0; index < scenario->structure_bsp_references.count; index++)
	{
		struct scenario_structure_bsp_reference *reference = TAG_BLOCK_GET_ELEMENT(
			&scenario->structure_bsp_references,
			index,
			struct scenario_structure_bsp_reference);
		byte *bsp = (byte *)xbox_pointer(reference->base_address);

		/* (one that would load over the tags, or outside the cache, is
		refused as it loads: nothing is lent) */
		if (bsp < start || bsp >= tag_cache + tag_cache_size)
		{
			end = start;
			break;
		}
		if (bsp < end)
			end = bsp;
	}
	end = (byte *)((unsigned long)end & ~0x3FFFUL);
	if (end - start >= 0x100000)
		texture_cache_lend(start, (long)(end - start));
	else
	{
		void platform_log(char const *format, ...);

		platform_log("texture cache: none of the tag cache lent for %s: its tags take %ld KB, %ld KB free below "
			"its structure BSPs", cache_file_globals.header.name, (long)(cache_file_globals.header.tag_data_size / 1024),
			end > start ? (long)((end - start) / 1024) : 0L);
	}
}
#endif

long scenario_tags_load(
	char const *scenario_name)
{
	long result;
	char const *stripped_scenario_name;
	void *tag_cache_base_address;
	boolean read_complete;
#ifdef HALO_CUSTOM_EDITION
	boolean halo_pc_verified;
#endif
#ifndef HALO_CONSOLE_NO_FORGE
	/* (Shadowrun mode: Forge's hook and the import before the units' own tags) */
	boolean shadowrun_tags_first = FALSE;
#endif

	stripped_scenario_name = tag_name_strip_path(scenario_name);
	result = NONE;
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
	/* (none kept until an Xbox map's tags are read) */
	cache_file_swap_part.map_name[0] = 0;
#endif
	/* port: the map being loaded, by its name (cache_file_loaded_map_name) */
	csstrncpy(cache_file_loaded_name, stripped_scenario_name, sizeof(cache_file_loaded_name) - 1);
	cache_file_loaded_name[sizeof(cache_file_loaded_name) - 1] = 0;
	texture_cache_open();
	sound_cache_open();
	if (mcc_level_name(scenario_name))
	{
		cache_file_globals.tag_header = mcc_cache_tags_load(scenario_name, &cache_file_globals.header);
		if (cache_file_globals.tag_header)
		{
			extern void menu_tags_loaded(char const *map_name);
			global_tag_instances = xbox_pointer(cache_file_globals.tag_header->tag_instances);
			TAG_LOOKUPS_FORGET();
			cache_file_globals.tags_loaded = TRUE;
			CACHE_FILE_TAG_COUNT_FOLLOW(TRUE);
			menu_tags_loaded(cache_file_globals.header.name);
			/* port: the MCC map's stock HUD sheets the high-res HUD stands
			for (port/linux/game/hud_hires_tags.c) */
#ifndef HALO_CONSOLE_NO_HIRES
			{
				extern void hud_hires_mcc_tags_loaded(void);

				hud_hires_mcc_tags_loaded();
			}
#endif
			{
				if (!mcc_pause_runtime_load())
				{
					scenario_tags_unload();
					return NONE;
				}
			}
			/* port: the renderer's, as on the Xbox path below, so it makes
			this map's shaders during its loading screen */
			if (cache_file_map_loaded_hook)
				cache_file_map_loaded_hook(cache_file_globals.header.name);
			result = cache_file_globals.tag_header->scenario_tag_index;
		}
		else
		{
			sound_cache_close();
			texture_cache_close();
		}
		return result;
	}
	if (cache_file_open(stripped_scenario_name, &cache_file_globals.header))
	{
		tag_cache_base_address = physical_memory_get_tag_cache_base_address();
#ifdef HALO_CUSTOM_EDITION
		/* port: what kind of map it is, decided once here, for everything
		that plays one kind its own way to read (port/common/content/game/map_kind.c);
		a Custom Edition map's tags, in their own tag cache */
		halo_pc_verified = CACHE_FILE_VERSION_IS_PC(cache_file_globals.header.version) &&
			cache_file_header_verify(&cache_file_globals.header, scenario_name, TRUE);
		map_kind_open(&cache_file_globals.header, cache_file_globals.header.version, stripped_scenario_name,
			halo_pc_verified);
		/* port: on Chimera's list of maps made for Halo PC's look, or not
		(port/common/content/game/ce_gearbox_maps.c): found once its tags are read */
		ce_gearbox_maps_clear();
		if (halo_pc_verified)
		{
			struct cache_file_ce_tag_header *ce_header;
			unsigned long ce_tags_tail;

			/* port: an OpenSauce map's (one with OpenSauce's header) is
			OpenSauce's module's from here until it unloads
			(port/common/modes/opensauce/game/opensauce_map.c); any other map, nothing */
			opensauce_map_opened(&cache_file_globals.header, scenario_name);
			tag_cache_base_address = xbox_pointer(CE_TAG_CACHE_BASE);
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
			/* port: a 64 MB console's tag cache is the Xbox's, by the page
			tables, and the memory the load needs a while the texture cache's,
			lent (port/xbox's xbox_ce_files.c); the map checked here, in it,
			not as it opened (the menus' map was in it then) */
			if (platform_ce_alias)
			{
				extern boolean ce_map_check_deferred(void);

				platform_ce_load_begin();
				if (!ce_map_check_deferred())
				{
					platform_ce_load_end();
					cache_file_close();
					return NONE;
				}
				platform_ce_alias_whole();
				/* (its 22 MB: the range's last megabyte is no memory) */
				csmemset(tag_cache_base_address, 0xCD, CE_SHARED_TAG_CACHE_SIZE);
			}
			else
#endif
			csmemset(tag_cache_base_address, 0xCD, CE_TAG_CACHE_SIZE);
			cache_file_read(NONE, cache_file_globals.header.tag_data_offset, cache_file_globals.header.tag_data_size,
				tag_cache_base_address, &read_complete, TRUE);
			while (!read_complete)
				SwitchToThread();
			CACHE_FILE_READ_SEEN();
			ce_header = tag_cache_base_address;
			/* port: tags that did not all read, or whose header is not a tag
			header (a damaged map, or one in a format this build does not
			read), are not loaded: the map is refused, as an Xbox map's are
			(below), and closed for the next to open. A release build went
			on past the assert and faulted on the header's counts. Nor are
			tags that are not the ones checked when the map was opened (the
			file changed since: port/common/content/game/ce_map_checks.c), which is
			checked again when it is next opened */
			if (read_complete != TRUE || ce_header->signature != CACHE_FILE_TAG_HEADER_SIGNATURE ||
				!ce_map_loaded_tags_unchanged(tag_cache_base_address,
					(unsigned long)cache_file_globals.header.tag_data_size))
			{
				error(_error_silent, "Custom Edition map %s: %s: the map is not loaded", scenario_name,
					read_complete != TRUE ? "its tags could not be read" :
					ce_header->signature != CACHE_FILE_TAG_HEADER_SIGNATURE ? "its tag header is damaged" :
					"its tags are not the ones checked");
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
				/* (what the load borrowed given back) */
				if (platform_ce_alias)
					platform_ce_load_end();
#endif
				cache_file_close();

				return NONE;
			}
			/* (a HaloMD map's last tag that begins where its tag data ends,
			zeroes there, as it was checked: ce_map_checks.c) */
			{
				extern unsigned long ce_map_checked_tags_tail(void);

				ce_tags_tail = ce_map_checked_tags_tail();
				csmemset((byte *)tag_cache_base_address + cache_file_globals.header.tag_data_size, 0, ce_tags_tail);
			}
			cache_file_globals.tag_header = tag_cache_base_address;
			global_tag_instances = xbox_pointer(ce_header->tag_instances);
			TAG_LOOKUPS_FORGET();
			/* port: by its name and its tag header's checksum, before its
			tags are converted (port/common/content/game/ce_gearbox_maps.c) */
			ce_gearbox_maps_select(cache_file_globals.header.name, cache_file_globals.header.version,
				ce_header->checksum);
			cache_file_globals.tags_loaded = TRUE;
			CACHE_FILE_TAG_COUNT_FOLLOW(TRUE);
			error(_error_silent, "Custom Edition map %s: %ld tags, %ld model parts (%ld bytes of model data)",
				scenario_name, ce_header->tag_count, ce_header->model_part_count, ce_header->model_data_size);
			/* its indexed tags, from the resource maps, into the space between
			its tags and its structure BSPs (the lowest of them: the scenario's
			references, port/common/content/game/ce_resources.c) */
			{
				extern boolean ce_resources_tags_loaded(void *tag_instances, long tag_count, unsigned long first_free,
					unsigned long end_free);
				struct cache_file_tag_instance *scenario = &global_tag_instances[ce_header->scenario_tag_index & 0xffff];
				byte *scenario_data = xbox_pointer(scenario->base_address);
				long bsp_count = *(long *)(scenario_data + 0x5A4);
				struct scenario_structure_bsp_reference *bsps =
					xbox_pointer(*(unsigned long *)(scenario_data + 0x5A8));
				unsigned long end_free = CE_TAG_CACHE_BASE + CE_TAG_CACHE_SIZE;
				long bsp_index;

				for (bsp_index = 0; bsp_index < bsp_count; bsp_index++)
				{
					unsigned long bsp_base = (unsigned long)xbox_address(xbox_pointer(bsps[bsp_index].base_address));

					/* (each above the tags, within the tag cache, checked
					before the map was opened: ce_map_checks.c) */
					if (bsp_base > CE_TAG_CACHE_BASE && bsp_base < end_free)
						end_free = bsp_base;
				}
				{
					extern long ce_map_cache_version;

					ce_map_cache_version = cache_file_globals.header.version;
				}
				/* (where its BSPs begin: the conversions read a BSP's
				vertices only above it, port/common/content/game/ce_map_checks.c) */
				{
					extern void ce_loaded_bsps_low(unsigned long bsp_low);

					ce_loaded_bsps_low(end_free);
				}
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
				/* (the BSPs' window made, and the room below what isn't memory) */
				end_free = platform_ce_room_end(end_free);
#endif
				/* (its scenario given the scenario's group first, as it was
				when it was checked: port/common/content/game/ce_repairs.c) */
				{
					extern void ce_repairs_scenario_loaded(void *tag_instances, long tag_count,
						unsigned long scenario_tag_index);

					ce_repairs_scenario_loaded(global_tag_instances, ce_header->tag_count,
						ce_header->scenario_tag_index);
				}
				if (!ce_resources_tags_loaded(global_tag_instances, ce_header->tag_count,
					CE_TAG_CACHE_BASE + cache_file_globals.header.tag_data_size + ce_tags_tail, end_free))
				{
					error(_error_silent, "Custom Edition map %s: its resources could not be loaded", scenario_name);
				}
				/* what Halo PC's engine let be that this one would not,
				repaired as the map was when it was checked
				(port/common/content/game/ce_repairs.c); nothing more of a map whose
				resources are not the ones checked (refused below) */
				if (ce_map_loaded_unchanged())
				{
					extern void ce_repairs_tags_loaded(void *tag_instances, long tag_count,
						unsigned long scenario_tag_index);

					ce_repairs_tags_loaded(global_tag_instances, ce_header->tag_count,
						ce_header->scenario_tag_index);
				}
			}
			/* its function fields naming functions there are none of made
			valid ones (port/common/content/game/ce_functions.c), before the tags are
			checked: a HaloMD tool wrote some in the other byte order (256
			for 1), which the check would make the first function rather
			than the one meant */
			if (ce_map_loaded_unchanged())
			{
				extern void ce_functions_tags_loaded(void *tag_instances, long tag_count);

				ce_functions_tags_loaded(global_tag_instances, ce_header->tag_count);
			}
#ifndef HALO_CONSOLE_NO_TAG_VALIDATE
			/* port: and every tag of it, its own and its resources' (all
			that lies before the room the resources left), checked against
			Halo PC's layout before the conversions read them
			(port/common/content/game/tag_schema_pc.c, tag_validate.c), as an Xbox
			map's tags are against the Xbox's: a map whose tags' pointers
			cannot be trusted is refused; what can be corrected is (not a
			map whose resources are not the ones checked: refused below) */
			if (ce_map_loaded_unchanged())
			{
				extern unsigned long ce_resources_free_mark(void);
				unsigned long tags_end = ce_resources_free_mark();
				unsigned long own_size = (unsigned long)cache_file_globals.header.tag_data_size + ce_tags_tail;
				long tags_size = tags_end > CE_TAG_CACHE_BASE + own_size &&
					tags_end <= CE_TAG_CACHE_BASE + CE_TAG_CACHE_SIZE ?
					(long)(tags_end - CE_TAG_CACHE_BASE) :
					(long)own_size;

				extern unsigned long ce_resources_allocate_tags(unsigned long size);
				boolean tags_valid;

				/* (Custom Edition's and HaloMD's alike, overlapping blocks
				given copies of their own past the tags, or walked as their
				own where safe, as HaloMD plays them: tag_schema_pc.c,
				ce_resources_allocate_tags) */
				tag_validate_room_proc = ce_resources_allocate_tags;
				tags_valid = tag_validate_tags_layout(
					opensauce_map_active() ? &tag_schema_opensauce_layout : &tag_schema_pc_layout,
					tag_cache_base_address, tags_size,
					cache_file_globals.header.file_length, scenario_name);
				tag_validate_room_proc = NULL;
				if (!tags_valid)
				{
					error(_error_silent, "%s map %s: its tags are not %s layout; the map is not loaded",
						map_kind_is(MAP_KIND_HALOMD) ? "HaloMD" : "Custom Edition", scenario_name,
						opensauce_map_active() ? "OpenSauce's" : "Halo PC's");
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
					if (platform_ce_alias)
						platform_ce_load_end();
#endif
					scenario_tags_unload();
					return NONE;
				}
			}
#endif
			/* an OpenSauce map's project_yellow read, once its tags are
			checked (port/common/modes/opensauce/game/opensauce_map.c): nothing for another */
			if (ce_map_loaded_unchanged())
				opensauce_map_tags_loaded(global_tag_instances, ce_header->tag_count, ce_header->scenario_tag_index);
			/* its gbxmodels made models, from its model data block
			(port/common/content/game/ce_models.c), the one checked */
			if (ce_map_loaded_unchanged())
			{
				extern void ce_shaders_tags_loaded(void *tag_instances, long tag_count);
#ifdef HALO_CONSOLE_CE_MODEL_DATA_WINDOWS
				extern boolean ce_models_tags_loaded_read(void *tag_instances, long tag_count,
					unsigned long file_offset, unsigned long size, unsigned long vertex_data_size);

				/* (read whole, or through two small windows if there is no room
				for it: a Halo 2 map's is 14 MB, port/linux/game/ce_map_checks.h) */
				if (!ce_models_tags_loaded_read(global_tag_instances, ce_header->tag_count,
					(unsigned long)ce_header->model_data_file_offset, (unsigned long)ce_header->model_data_size,
					(unsigned long)ce_header->vertex_data_size))
				{
					error(_error_silent, "Custom Edition map %s: its models could not all be made", scenario_name);
				}
				ce_shaders_tags_loaded(global_tag_instances, ce_header->tag_count);
#else
				extern boolean ce_models_tags_loaded(void *tag_instances, long tag_count, byte const *model_data,
					unsigned long vertex_data_size, unsigned long model_data_size);
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
				byte *model_data = platform_ce_alias ? platform_ce_scratch_malloc(ce_header->model_data_size) :
					system_malloc(ce_header->model_data_size);
#else
				byte *model_data = system_malloc(ce_header->model_data_size);
#endif

				if (model_data)
				{
					cache_file_read(NONE, ce_header->model_data_file_offset, ce_header->model_data_size, model_data,
						&read_complete, TRUE);
					while (!read_complete)
						SwitchToThread();
					CACHE_FILE_READ_SEEN();
					if (!ce_models_tags_loaded(global_tag_instances, ce_header->tag_count, model_data,
						ce_header->vertex_data_size, ce_header->model_data_size))
					{
						error(_error_silent, "Custom Edition map %s: its models could not all be made",
							scenario_name);
					}
					ce_shaders_tags_loaded(global_tag_instances, ce_header->tag_count);
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
					if (platform_ce_alias)
						platform_ce_scratch_free(model_data);
					else
#endif
					system_free(model_data);
				}
				else
				{
					error(_error_silent, "Custom Edition map %s: no memory for its model data (%ld bytes): its models "
						"could not be made", scenario_name, ce_header->model_data_size);
				}
#endif
			}

#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
			/* (what the load borrowed given back, before anything of it is drawn) */
			if (platform_ce_alias)
				platform_ce_load_end();
#endif
			/* (none of the high-res HUD: Halo PC's HUD bitmaps are laid out
			otherwise than the Xbox's it was drawn for, so a Custom Edition map
			draws its own) */
#ifndef HALO_CONSOLE_NO_HIRES
			{
				extern void hud_hires_tags_unloaded(void);

				hud_hires_tags_unloaded();
			}
#endif
			/* its HUD interfaces: placements at Halo PC's high resolution
			scale halved, meters' bitmaps sampled in Halo PC's channels
			(port/common/content/game/ce_hud.c) */
			if (ce_map_loaded_unchanged())
			{
				extern void ce_hud_tags_loaded(void *tag_instances, long tag_count);

				ce_hud_tags_loaded(global_tag_instances, ce_header->tag_count);
			}
			/* port: what the game reads of its tags trusting the checks,
			checked again now that the conversions have written them in
			place (port/common/content/game/ce_map_checks.c): a map whose tags moved
			under them is unloaded and refused */
			{
				extern boolean ce_map_check_loaded(void *tag_instances, long tag_count,
					unsigned long scenario_tag_index, char const *map_name);

				/* (and one whose resources or model data are not the ones
				checked: ce_map_loaded_unchanged) */
				if (!ce_map_loaded_unchanged())
				{
					error(_error_silent, "Custom Edition map %s: what it loaded is not what was checked: the map is "
						"not loaded", scenario_name);
					scenario_tags_unload();
					return NONE;
				}
				if (!ce_map_check_loaded(global_tag_instances, ce_header->tag_count, ce_header->scenario_tag_index,
					scenario_name))
				{
					scenario_tags_unload();
					return NONE;
				}
				cache_file_ce_own_tags = ce_header->tag_count;
			}
			/* port: the pause menu's rows, as a stock map's get them
			(port/linux/game/menu_tags.c: Halo PC's CHANGE SETTINGS and GAME
			OPTIONS give way to the menus' own) */
			{
				extern void menu_tags_loaded(char const *map_name);

				menu_tags_loaded(cache_file_globals.header.name);
			}
#ifdef HALO_MODS
			/* port: and the mods' sounds, last (port/common/content/game/mods.c) */
			{
				extern void mods_tags_loaded(char const *map_name);

				mods_tags_loaded(stripped_scenario_name);
			}
#endif
			return ce_header->scenario_tag_index;
		}
#else
		/* port: what kind of map it is (port/common/content/game/map_kind.c) */
		map_kind_open(&cache_file_globals.header, cache_file_globals.header.version, stripped_scenario_name, FALSE);
#endif
		if (cache_file_header_verify(&cache_file_globals.header, scenario_name, TRUE))
		{
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
			struct map_swap_cache_part const *swap_part;
			boolean swapped_copy = FALSE;
			unsigned long swap_start = system_milliseconds();
#endif

#ifdef ARK_DIRECT_LEVELS
			/* port: a Halo 2 mode or Project Ark level, made into the tag cache
			from the player's own map as it loads - no level file, nothing
			read from a cache file (port/linux/game/halo2_mode.c) */
			extern boolean cache_file_open_is_direct(void);
			extern void cache_file_open_direct_header_set(struct cache_file_header const *header);

			if (cache_file_open_is_direct())
			{
				char why[192];

				TAG_CACHE_FILL(tag_cache_base_address, tag_cache_base_address, TAG_CACHE_SIZE);
				if (!ark_direct_make(stripped_scenario_name, tag_cache_base_address, (unsigned long)TAG_CACHE_SIZE,
					&cache_file_globals.header, why, sizeof(why)))
				{
					error(_error_silent, "the level '%s' could not be made: %s", scenario_name, why);
					cache_file_close();

					return NONE;
				}
				cache_file_open_direct_header_set(&cache_file_globals.header);
				read_complete = TRUE;
			}
			else
#endif
			{
			/* port: (as much as the map's build's tag cache is) */
			TAG_CACHE_FILL(tag_cache_base_address, tag_cache_base_address, cache_file_tag_cache_size());
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
			/* port: the tags as an earlier load swapped them, when the console
			kept them (map_swap_cache.h): read in place of the map's, and not
			swapped again */
			cache_file_swap_part_begin(stripped_scenario_name);
			swap_part = cache_file_swap_part_get(MAP_SWAP_CACHE_TAGS,
				(unsigned long)cache_file_globals.header.tag_data_offset,
				(unsigned long)cache_file_globals.header.tag_data_size,
				XBOX_ADDRESS(tag_cache_base_address));
			swapped_copy = swap_part && map_swap_cache_read(swap_part, tag_cache_base_address, NULL);
			if (swapped_copy)
			{
				read_complete = TRUE;
			}
			else
#endif
			{
				cache_file_read(
					NONE,
					cache_file_globals.header.tag_data_offset,
					cache_file_globals.header.tag_data_size,
					tag_cache_base_address,
					&read_complete,
					TRUE);
				while (!read_complete)
				{
					SwitchToThread();
				}
				CACHE_FILE_READ_SEEN();
			}
			}

			/* port: tags that did not all read, or whose header cannot be
			trusted, are not loaded: the map is refused, as one whose header
			is wrong is, and closed for the next to open */
			if (read_complete != TRUE)
			{
				error(_error_silent, "the cache file '%s' could not be read", scenario_name);
				cache_file_close();

				return NONE;
			}
#ifdef HALO_HALO2
			/* port: a Halo 2 mode level's tags made after the level's own
			(its header says which), before any is checked */
			{
				unsigned long made_size = (unsigned long)cache_file_globals.header.tag_data_size;

				if (!halo2_mode_tags_made(&cache_file_globals.header, tag_cache_base_address, &made_size,
					(unsigned long)TAG_CACHE_SIZE, stripped_scenario_name))
				{
					error(_error_silent, "the Halo 2 level '%s': its tags made at load could not be made", scenario_name);
					cache_file_close();

					return NONE;
				}
				cache_file_globals.header.tag_data_size = (long)made_size;
			}
#endif
#ifdef HALO_BIG_ENDIAN
			/* port: the tag header and index in the console's byte order */
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
			if (!swapped_copy)
#endif
			cache_file_tags_byte_swap(
				tag_cache_base_address,
				XBOX_ADDRESS(tag_cache_base_address),
				cache_file_globals.header.tag_data_size);
#endif
			if (!cache_file_tag_header_verify(
				tag_cache_base_address,
				cache_file_globals.header.tag_data_size,
				scenario_name))
			{
				cache_file_close();

				return NONE;
			}
#ifdef HALO_BIG_ENDIAN
			/* port: and the tags themselves in the console's byte order
			(port/console/game/tag_byte_swap.c, which checks every block it
			follows against what was read), before the schema check reads
			their counts */
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
			if (!swapped_copy)
#endif
			tag_byte_swap_tags(
				tag_cache_base_address,
				XBOX_ADDRESS(tag_cache_base_address),
				cache_file_globals.header.tag_data_size);
#endif
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
			/* (and kept for the next load, as swapped, before anything
			else writes in them) */
			if (!swapped_copy && swap_part && tag_byte_swap_last_complete())
			{
				map_swap_cache_write(swap_part, tag_cache_base_address, system_milliseconds() - swap_start);
			}
#endif
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
			/* port: Stubbs the Zombie's tags in Halo's layouts, in Stubbs
			mode only (port/common/modes/stubbs/game/stubbs_mode.c) */
			stubbs_mode_set_file_reader(cache_file_stubbs_read);
			/* (and its looks: port/common/modes/stubbs/game/stubbs_looks.c, which reads
			fields the conversion may move, so first) */
			stubbs_looks_convert_tags(tag_cache_base_address, cache_file_globals.header.tag_data_size);
			stubbs_mode_convert_tags(tag_cache_base_address, cache_file_globals.header.tag_data_size);
#endif
#ifndef HALO_CONSOLE_NO_TAG_VALIDATE
			/* port: and every tag checked against its group's schema before
			anything reads it (port/common/content/game/tag_validate.c): a map whose
			tags' pointers cannot be trusted is refused; what can be
			corrected is */
			HALO2_HOOK_TOOL_MAXIMUMS(&cache_file_globals.header) if (!tag_validate_tags_in(
				tag_cache_base_address,
				HALO2_ELSE(halo2_mode_tags_check_size(cache_file_globals.header.tag_data_size), cache_file_globals.header.tag_data_size),
				cache_file_tag_cache_size(),
				cache_file_globals.header.file_length,
				scenario_name))
			{
				cache_file_close();

				return NONE;
			}
#endif

			cache_file_globals.tag_header = tag_cache_base_address; HALO2(halo2_mode_tags_checked(cache_file_globals.header.tag_data_size);)
			match_vassert(
				"c:\\halo\\SOURCE\\cache\\cache_files.c",
				0x94,
				cache_file_globals.tag_header->signature == CACHE_FILE_TAG_HEADER_SIGNATURE,
				csprintf(
					temporary,
					"signature is '%c%c%c%c', should be '%c%c%c%c'",
#ifdef HALO_BIG_ENDIAN
					/* port: the letters by value, whatever the byte order */
					(char)(cache_file_globals.tag_header->signature >> 24),
					(char)(cache_file_globals.tag_header->signature >> 16),
					(char)(cache_file_globals.tag_header->signature >> 8),
					(char)cache_file_globals.tag_header->signature,
#else
					((char *)&cache_file_globals.tag_header->signature)[3],
					((char *)&cache_file_globals.tag_header->signature)[2],
					((char *)&cache_file_globals.tag_header->signature)[1],
					((char *)&cache_file_globals.tag_header->signature)[0],
#endif
					't',
					'a',
					'g',
					's'));
			global_tag_instances = xbox_pointer(cache_file_globals.tag_header->tag_instances);
			TAG_LOOKUPS_FORGET();
			tags_header_register_vertex_and_index_buffers(cache_file_globals.tag_header);
			cache_file_globals.tags_loaded = TRUE;
			CACHE_FILE_TAG_COUNT_FOLLOW(TRUE);
			/* port: a PAL map played as the NTSC maps are (port/common/content/game/pal_tags.c) */
			{
				extern void pal_tags_loaded(char const *build);

				pal_tags_loaded(cache_file_globals.header.build);
			}
			/* The two powerups' authored render spheres can be smaller than
			 * their rigid meshes. Derive their bounds while tags are writable. */
			models_fix_powerup_render_bounds();
#ifndef HALO_CONSOLE_NO_FORGE
			/* port: in Shadowrun mode, Forge's load hook and then the Shadowrun
			import come first, before any unit adds tags of its own (the menus',
			the high-res HUD's, mods'): the tags brought in then have the same
			indices on every machine (the Xbox's too), as a network game names
			tags by index. Forge's hook lets the last map's brought-in tags go,
			so it runs before the import. Outside the mode the order is as it
			was: both last (below) */
			shadowrun_tags_first = shadowrun_content_tags_first();
			if (shadowrun_tags_first)
			{
				extern void forge_ai_tags_loaded(char const *scenario_name);

				forge_ai_tags_loaded(scenario_name);
				shadowrun_content_tags_loaded(scenario_name);
			}
#endif
			/* port: the menus' tags, added to the map's (port/linux/game/menu_tags.c) */
			{
				extern void menu_tags_loaded(char const *map_name);

				menu_tags_loaded(cache_file_globals.header.name);
			}
			/* port: the renderer's, to make this map's shaders during its
			 * loading screen (port/linux/src/d3d8_gl.c sets it) */
			if (cache_file_map_loaded_hook)
				cache_file_map_loaded_hook(cache_file_globals.header.name);
			/* port: the bitmaps the high-res HUD stands for (port/linux/game/hud_hires_tags.c) */
#ifndef HALO_CONSOLE_NO_HIRES
			{
				extern void hud_hires_tags_loaded(long scenario_index);

				hud_hires_tags_loaded(cache_file_globals.tag_header->scenario_tag_index);
			}
#endif
#ifdef HALO_DEVELOPER_FLAMES
			/* port: the map's flame sprite, for a verified developer's helmet
			(port/linux/game/developer_flames.c) */
			{
				extern void developer_flames_tags_loaded(void);

				developer_flames_tags_loaded();
			}
#endif
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
			/* the Multiplayer menu's ONLINE GAMES (interface/ui_widget.c) */
			{
				extern void ui_widget_online_games_tags_loaded(void);

				ui_widget_online_games_tags_loaded();
			}
#endif
#ifdef HALO_MODS
			/* port: the mods' sounds played over the map's, last, over the
			menus' tags too (the mods folder: port/common/content/game/mods.c) */
			{
				extern void mods_tags_loaded(char const *map_name);

				mods_tags_loaded(stripped_scenario_name);
			}
#endif
#ifndef HALO_CONSOLE_NO_FORGE
			if (!shadowrun_tags_first)
			{
				/* port: Forge's AI characters on a multiplayer map, brought in from
				the player's own campaign maps, last (port/common/modes/forge/game/forge_ai_tags.c) */
				{
					extern void forge_ai_tags_loaded(char const *scenario_name);

					forge_ai_tags_loaded(scenario_name);
				}
				/* port: the Shadowrun prototype's 2005 content on its 2004 maps,
				brought in as Forge's are (port/common/modes/shadowrun/game/shadowrun_content.c) */
				shadowrun_content_tags_loaded(scenario_name);
			}
			/* port: the check of the map as it is played (HALO_SHADOWRUN_DUMP;
			nothing outside Shadowrun mode) */
			shadowrun_content_tags_dump(scenario_name);
#endif
#ifdef HALO_HALO2
			/* port: a Halo 2 mode level's sounds and bitmaps' sources
			(port/linux/game/halo2_mode.c) */
			halo2_mode_level_loaded(stripped_scenario_name, cache_file_globals.tag_header->scenario_tag_index);
#endif
#ifdef HALO_XBOX_CONSOLE
			/* port: the tag cache's memory this map leaves free lent to the
			texture cache, last, once everything kept after the tags is */
			cache_file_lend_free_tag_memory();
#endif
			result = cache_file_globals.tag_header->scenario_tag_index;
		}
		/* port: a map refused is closed for the next to open */
		else
		{
			cache_file_close();
		}
	}

	return result;
}

boolean scenario_structure_bsp_load(
	struct scenario_structure_bsp_reference *reference)
{
	struct cache_file_tag_instance *tag_instance;
	byte *tag_cache_base_address;
	/* port: the bsp's header, once read and checked */
	struct cache_file_structure_bsp_header *structure_bsp_header;

	if (mcc_cache_tags_loaded())
	{
		void *mcc_header, *mcc_structure;
		if (!mcc_cache_bsp_load(reference, &mcc_header, &mcc_structure))
			return FALSE;
		cache_file_globals.structure_bsp_header = mcc_header;
		cache_get_tag_instance(reference->structure_bsp.index)->base_address = xbox_address(mcc_structure);
		return TRUE;
	}

	/* port: the tag data's size was checked as the map loaded
	(cache_file_header_verify); the bsp's reference is the map's, and is
	checked before anything is read where it says */
	if (
#ifdef HALO_CUSTOM_EDITION
		/* (a Custom Edition map's bsps are in its own tag cache, checked
		against its file before it was opened: ce_map_checks.c) */
		!map_kind_is(MAP_KIND_HALO_PC) &&
#endif
		(cache_file_globals.header.tag_data_size < 0 ||
		cache_file_globals.header.tag_data_size > TAG_CACHE_SIZE ||
		!cache_file_structure_bsp_reference_verify(reference)))
	{
		return FALSE;
	}
#ifdef HALO_CUSTOM_EDITION
	/* port: and a Custom Edition map's only as it was checked: the
	conversions of its tags as they loaded wrote in place, and one whose
	block lay over the reference could have moved the BSP's read to bytes,
	or memory, that nothing checked */
	if (map_kind_is(MAP_KIND_HALO_PC))
	{
		extern boolean ce_map_bsp_reference_checked(void const *reference);

		if (!ce_map_bsp_reference_checked(reference))
		{
			error(_error_silent, "Custom Edition map: structure BSP %08lx is not where it was checked; it is not loaded",
				(unsigned long)reference->structure_bsp.index);
			return FALSE;
		}
	}
#endif

	tag_cache_base_address = physical_memory_get_tag_cache_base_address();
#ifdef HALO_CUSTOM_EDITION
	/* port: (not a Custom Edition map's: its tags are in a tag cache of their
	own, and may be more than the Xbox's holds) */
	if (!map_kind_is(MAP_KIND_HALO_PC))
#endif
#ifdef HALO_HALO2
	/* port: (a Halo 2 mode level's tags may be more than the Xbox's 22 MB:
	the rest of its tag cache, port/linux/game/halo2_mode.c) */
	if (halo2_mode_active())
	{
		/* (all but the BSP's own bytes, which its read fills: a Halo 3 mode
		level made from an MCC map has its BSP made there already, in place,
		and its read leaves it as it lies - cleared, it read as 0xCD and the
		level was refused as a damaged structure BSP) */
		byte *clear = tag_cache_base_address + cache_file_globals.header.tag_data_size;
		byte *clear_end = tag_cache_base_address + TAG_CACHE_SIZE;
		byte *bsp = xbox_pointer(reference->base_address);
		byte *bsp_end = bsp + reference->file_size;

		if (bsp >= clear && bsp_end <= clear_end && bsp_end > bsp)
		{
			TAG_CACHE_FILL(tag_cache_base_address, clear, (unsigned long)(bsp - clear));
			TAG_CACHE_FILL(tag_cache_base_address, bsp_end, (unsigned long)(clear_end - bsp_end));
		}
		else
			TAG_CACHE_FILL(tag_cache_base_address, clear, (unsigned long)(clear_end - clear));
	}
	else
#endif
	{
		byte *fill = tag_cache_base_address + cache_file_globals.header.tag_data_size + CACHE_FILES_RESERVED_AFTER_TAGS;

#ifdef HALO_XBOX_CONSOLE
		/* port: not the memory lent to the texture cache: its textures
		are there (texture_cache_lend). Based on Halo 1 Unlimited by Llama
		Juice (AnthonyChester3D), CC0, commit e2990206 */
		{
			byte *lent_end = texture_cache_lent_end();

			if (lent_end && lent_end > fill)
				fill = lent_end;
		}
#endif
		csmemset(
			fill,
			0xCD,
			(tag_cache_base_address + cache_file_tag_cache_size()) - fill);
	}
	{
		boolean read_complete;
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
		/* port: the BSP as an earlier load swapped it, when the console kept
		it (map_swap_cache.h): read in place of the map's, and not swapped
		again */
		struct map_swap_cache_part const *swap_part = cache_file_swap_part_get(MAP_SWAP_CACHE_STRUCTURE_BSP,
			(unsigned long)reference->file_offset, (unsigned long)reference->file_size, reference->base_address);
		unsigned long swap_start = system_milliseconds();
		boolean swapped_copy = swap_part &&
			map_swap_cache_read(swap_part, xbox_pointer(reference->base_address), cache_file_swap_read_idle);

		if (swapped_copy)
		{
			read_complete = TRUE;
		}
		else
#endif
		{
			cache_file_read(
				NONE,
				reference->file_offset,
				reference->file_size,
				xbox_pointer(reference->base_address),
				&read_complete,
				TRUE);
			while (!read_complete)
			{
				SwitchToThread();
				if (system_milliseconds() - sound_render_time() > 33)
				{
					sound_idle();
				}
			}
			CACHE_FILE_READ_SEEN();
		}

#ifdef HALO_CUSTOM_EDITION
		/* port: a Custom Edition map's, only the one checked (the file
		changed since: port/common/content/game/ce_map_checks.c) */
		if (map_kind_is(MAP_KIND_HALO_PC) && read_complete == TRUE &&
			!ce_map_loaded_bsp_unchanged(reference, xbox_pointer(reference->base_address),
				(unsigned long)reference->file_size))
		{
			error(_error_silent, "Custom Edition map: structure BSP %08lx is not the one checked; it is not loaded",
				(unsigned long)reference->structure_bsp.index);
			return FALSE;
		}
#endif
		/* port: a bsp that did not all read, or whose header's pointers
		leave what was read, is not loaded */
		structure_bsp_header = xbox_pointer(reference->base_address);
#ifdef HALO_BIG_ENDIAN
		/* port: its header and buffers in the console's byte order */
		if (read_complete == TRUE
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
			&& !swapped_copy
#endif
			)
		{
			if (cache_file_structure_bsp_byte_swap(
				structure_bsp_header,
				reference->base_address,
				reference->file_size))
			{
				tag_byte_swap_structure_bsp(
					xbox_pointer(structure_bsp_header->base_address),
					structure_bsp_header->base_address,
					reference->base_address,
					reference->file_size);
#ifdef HALO_CONSOLE_MAP_SWAP_CACHE
				/* (and kept for the next load, as swapped) */
				if (swap_part && tag_byte_swap_last_complete())
				{
					map_swap_cache_write(swap_part, structure_bsp_header, system_milliseconds() - swap_start);
				}
#endif
			}
		}
#endif
		if (read_complete != TRUE ||
#ifdef HALO_CUSTOM_EDITION
			(!map_kind_is(MAP_KIND_HALO_PC) && (
#endif
			structure_bsp_header->signature != CACHE_FILE_STRUCTURE_BSP_HEADER_SIGNATURE ||
			!cache_file_region_contains(
				structure_bsp_header,
				reference->file_size,
				xbox_pointer(structure_bsp_header->base_address),
				1,
				1) ||
			!cache_file_region_contains(
				structure_bsp_header,
				reference->file_size,
				xbox_pointer(structure_bsp_header->vertex_buffers),
				structure_bsp_header->vertex_buffer_count,
				CACHE_FILE_BUFFER_SIZE) ||
			!cache_file_region_contains(
				structure_bsp_header,
				reference->file_size,
				xbox_pointer(structure_bsp_header->index_buffers),
				structure_bsp_header->index_buffer_count,
				CACHE_FILE_BUFFER_SIZE)
#ifdef HALO_CUSTOM_EDITION
			))
#endif
			)
		{
			error(
				_error_silent,
				"a structure bsp is damaged: its %08x bytes at %08x %s",
				reference->file_size,
				reference->file_offset,
				read_complete != TRUE ? "could not be read" : "have a wrong header");

			return FALSE;
		}
	}

	/* port: and checked against its schema, as the map's tags were
	(port/common/content/game/tag_validate.c) */
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
	/* (Stubbs mode: port/common/modes/stubbs/game/stubbs_mode.c) */
	stubbs_mode_convert_structure_bsp(xbox_pointer(reference->base_address), reference->file_size);
#endif
#ifndef HALO_CONSOLE_NO_TAG_VALIDATE
#ifdef HALO_CUSTOM_EDITION
	/* (a Custom Edition map's clusters' predicted resources repaired first,
	as its tags' were before they were checked: port/common/content/game/ce_repairs.c,
	which reads only what was checked before the map was opened) */
	if (map_kind_is(MAP_KIND_HALO_PC))
	{
		extern void ce_repairs_bsp_loaded(struct structure_bsp *structure);

		ce_repairs_bsp_loaded(xbox_pointer(structure_bsp_header->base_address));
	}
#endif
	/* (a Custom Edition map's as its tags were, in Halo PC's layout, before
	its vertices are compressed: below) */
	if (
		!tag_validate_structure_bsp(
		reference->structure_bsp.index,
		xbox_pointer(reference->base_address),
		reference->file_size))
	{
		return FALSE;
	}
#endif

	cache_file_globals.structure_bsp_header = structure_bsp_header;
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		0xE0,
		cache_file_globals.structure_bsp_header->signature==CACHE_FILE_STRUCTURE_BSP_HEADER_SIGNATURE);
	structure_bsp_header_register_vertex_buffers(cache_file_globals.structure_bsp_header);
#ifdef HALO_CUSTOM_EDITION
	/* port: a Custom Edition or HaloMD map's BSP: its vertices compressed,
	as the Xbox's are (port/common/content/game/ce_bsp.c; its clusters' predicted
	resources were repaired before it was checked, above) */
	if (map_kind_is(MAP_KIND_HALO_PC))
	{
		extern void ce_bsp_loaded(struct structure_bsp *structure);

		ce_bsp_loaded(xbox_pointer(cache_file_globals.structure_bsp_header->base_address));
	}
#endif
	tag_instance = cache_get_tag_instance(reference->structure_bsp.index);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		0xEA,
		!tag_instance->base_address);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		0xEB,
		tag_instance->group_tag==STRUCTURE_BSP_TAG);
	tag_instance->base_address = cache_file_globals.structure_bsp_header->base_address;

	return TRUE;
}

void scenario_structure_bsp_unload(
	struct scenario_structure_bsp_reference *reference)
{
	struct cache_file_tag_instance *tag_instance;

	if (mcc_cache_tags_loaded())
	{
		mcc_cache_bsp_unload();
		cache_get_tag_instance(reference->structure_bsp.index)->base_address = XBOX_NULL;
		cache_file_globals.structure_bsp_header = NULL;
		return;
	}

	structure_bsp_header_deregister_vertex_buffers(cache_file_globals.structure_bsp_header);
#ifdef HALO_CUSTOM_EDITION
	if (map_kind_is(MAP_KIND_HALO_PC))
	{
		extern void ce_bsp_unloaded(void);

		ce_bsp_unloaded();
	}
#endif
	tag_instance = cache_get_tag_instance(reference->structure_bsp.index);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		256,
		tag_instance->base_address);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		257,
		tag_instance->group_tag==STRUCTURE_BSP_TAG);
	tag_instance->base_address = XBOX_NULL;
	cache_file_globals.structure_bsp_header = NULL;

	return;
}

/* (the name in parentheses: on the consoles it is also the inline form's
macro, tag_groups.h; port: never inlined, so that the caller it logs for an
empty tag reference is the real one, with link-time optimization too) */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void *(tag_get)(
	long group_tag,
	long tag_index)
{
	char expected_group[16];
	char returned_group[16]; HALO2({ boolean h2_rules_level(void); void *tag_empty_data(void); struct cache_file_tag_instance const *h2_instance; static int h2_logged; if (h2_rules_level() && cache_file_globals.tags_loaded && ((short)tag_index < 0 || (short)tag_index >= cache_file_globals.tag_header->tag_count || !(h2_instance = cache_get_tag_instance(tag_index))->base_address || (h2_instance->group_tag != group_tag && h2_instance->parent_group_tags[0] != group_tag && h2_instance->parent_group_tags[1] != group_tag))) { if (h2_logged++ < 8) error(_error_silent, "tag_get: %08lx is no %.4s tag on this Halo 2 level: the empty data", (unsigned long)tag_index, (char const *)&group_tag); return tag_empty_data(); } })
	struct cache_file_tag_instance *tag_instance;

	/* port: a reference that names no tag (NONE, an empty tag reference)
	read as a tag: which group was asked for and where from, once for each
	group and caller in a map, in a release build too (its asserts below say
	neither), so a player's log says which reader it was (debug.txt's
	reference address places the address in the build) */
	if ((short)tag_index < 0 && cache_file_globals.tags_loaded)
	{
		static struct
		{
			long group_tag;
			void *caller;
		} logged[16];
		static unsigned long logged_map;
		void *caller = __builtin_return_address(0);
		short index;

		if (logged_map != tag_get_empty_references_map)
		{
			logged_map = tag_get_empty_references_map;
			csmemset(logged, 0, sizeof(logged));
		}
		for (index = 0; index < NUMBEROF(logged) && logged[index].caller &&
			(logged[index].group_tag != group_tag || logged[index].caller != caller); index++)
			;
		if (index < NUMBEROF(logged) && !logged[index].caller)
		{
			logged[index].group_tag = group_tag;
			logged[index].caller = caller;
			error(_error_silent, "tag_get: an empty '%s' tag reference (%08lx) asked from %p",
				tag_to_string(group_tag, expected_group), (unsigned long)tag_index, caller);
		}
	}
	tag_instance = cache_get_tag_instance(tag_index);
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		298,
		tag_instance->group_tag == group_tag ||
		tag_instance->parent_group_tags[0] == group_tag ||
		tag_instance->parent_group_tags[1] == group_tag,
		csprintf(
			temporary,
			"expected tag group '%s' but got '%s' for %08x",
			tag_to_string(group_tag, expected_group),
			tag_to_string(tag_instance->group_tag, returned_group),
			tag_index)
	);
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\cache_files.c",
		302,
		tag_instance->base_address,
		csprintf(temporary, "can't get() a tag with a base address!")
	);
	/* port: a tag of another group (one a map's data named, which nothing
	checked) is not read as this one: the empty tag's data is given, as
	for an index that is not a tag; nor is a tag with no data (a structure
	bsp not loaded) */
	if ((tag_instance->group_tag != group_tag &&
			tag_instance->parent_group_tags[0] != group_tag &&
			tag_instance->parent_group_tags[1] != group_tag) ||
		!tag_instance->base_address)
	{
		return xbox_pointer(cache_empty_tag_instance(tag_index)->base_address);
	}
	
	return xbox_pointer(tag_instance->base_address);
}

/* whether the index is a loaded tag of the group (or a group it inherits
from): the distributed netcode names tags another machine sent
(port/linux/game/network_damage.c), which tag_get would only assert on */
boolean tag_index_is_group(
	long tag_index,
	long group_tag)
{
	short absolute_index = (short)tag_index;
	struct cache_file_tag_instance *tag_instance;

	if (tag_index == NONE || !cache_file_globals.tags_loaded || !global_tag_instances ||
		absolute_index < 0 || absolute_index >= cache_file_globals.tag_header->tag_count)
	{
		return FALSE;
	}
	tag_instance = &global_tag_instances[absolute_index];
	return tag_instance->tag_index == tag_index && tag_instance->base_address &&
		(tag_instance->group_tag == group_tag || tag_instance->parent_group_tags[0] == group_tag ||
			tag_instance->parent_group_tags[1] == group_tag);
}

/* port: the loaded tag whose data holds an address in the tag cache (a
tag block's, for its log: tag_groups.c), the one whose data begins nearest
below it, and the address's offset in it; NONE if none does */
long tag_index_holding_address(
	void const *address,
	unsigned long *offset)
{
	byte const *best_base = NULL;
	long best = NONE;
	long absolute_index;

	if (!address || !cache_file_globals.tags_loaded || !global_tag_instances)
		return NONE;
	for (absolute_index = 0; absolute_index < cache_file_globals.tag_header->tag_count; absolute_index++)
	{
		struct cache_file_tag_instance const *tag_instance = &global_tag_instances[absolute_index];
		byte const *base = tag_instance->base_address ? (byte const *)xbox_pointer(tag_instance->base_address) : NULL;

		if (base && base <= (byte const *)address && (!best_base || base > best_base))
		{
			best_base = base;
			best = tag_instance->tag_index;
		}
	}
	if (best != NONE)
		*offset = (unsigned long)((byte const *)address - best_base);
	return best;
}

char *tag_get_name(
	long tag_index)
{
	return xbox_pointer(cache_get_tag_instance(tag_index)->name);
}

unsigned long tag_get_group_tag(
	long tag_index)
{
	return cache_get_tag_instance(tag_index)->group_tag;
}

#ifdef HALO_HALO2
/* (port, Halo 3 mode) the loaded tag header's vertex and index buffers from
first, count of them, registered again: a Halo 3 mission's part's models'
buffers, written over the part's before (Project Ark's h3_level_parts.inc) */
void halo_tags_header_register_buffers_in(struct cache_file_tag_header *header, long first, long count);

void halo_tags_header_register_buffers(
	long first,
	long count)
{
	halo_tags_header_register_buffers_in(cache_file_globals.tag_header, first, count);
}
#endif
