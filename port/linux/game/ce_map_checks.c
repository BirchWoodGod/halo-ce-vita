/*
CE_MAP_CHECKS.C

Custom Edition maps checked before they are played (cache_files_windows.c,
ce_map_open). Players drop in any .map file, made by any tool over twenty
years, so nothing in one is trusted: before a map is given its slot, it is
read as it would be loaded (its tags into an image of its tag cache, its
resource maps' tags copied in and relocated after them, its model data and
its structure BSPs into memory of their own) and every offset, count, size
and index the port's loading and converting code reads is checked against
what it points into, with arithmetic that cannot overflow:

  - the header: the file's length, the tag data's range in the file and its
    size against the tag cache;
  - the tag index: the instances within the tag data, each one's handle its
    own index, its name within the tag data and terminated, its data within
    the tag data (a structure BSP's none: it is read when the BSP loads), and
    only bitmaps, sounds, fonts and strings held by the resource maps;
  - the scenario and its structure BSPs: each one's range in the file and its
    place in the tag cache (above the tags, below the cache's end), its
    header and its lightmaps' materials' vertices (ce_bsp.c);
  - the resource maps' tags: each resource within its file and the room left
    in the tag cache, and every block and data in it within it once it is
    relocated (ce_resources.c);
  - every bitmap's format and size (the game's own bitmap_verify) and its
    pixels within the file they are read from, and every sound's pitch
    ranges and permutations, and their samples within theirs (ce_resources.c);
  - every model's geometries, parts, nodes, shaders, strips and vertices
    against the model data and each other, and the room the converted parts
    need (ce_models.c);
  - every shader's type against its group (ce_models.c);
  - every animation graph's nodes and animations against the arrays the game
    poses them in, and each object's graph against its model (ce_models.c);
  - the scenario's scripts' syntax, which the game indexes where it is;
  - the HUD interfaces' blocks the port rescales (ce_hud.c).

What Halo PC's engine read without checking and this one would not (bad
predicted resources, an object typed as another group's, a model shader that
is not a shader) is repaired first, as it is when the map loads
(ce_repairs.c), so that the checks see the map as it will play.

The maps of both families past the Xbox's are checked so: Custom Edition's
(cache version 609) and HaloMD's (Halo PC retail's, 7: their stock bitmaps'
and sounds' data are found in Custom Edition's resource maps by their tags'
paths, ce_resources.c).

A map that fails a check is refused: it is not opened, the reason is logged
to debug.txt and shown on the console, and the game goes on as for a map
that is not there. The check is what the port reads; the rest of a map's
tags are checked as they load, against Halo PC's tag schema (tag_schema_pc.c,
tag_validate.c), as the Xbox's maps' are against theirs.

What the check read, the load reads again (the tags, the resource maps' tags
copied in, the model data, each structure BSP as it loads): each is hashed
(SHA-256) as it is checked, and again as it loads, and a map whose bytes
are not the ones checked is refused then (ce_map_loaded_*), and checked
again the next time it is opened. Each byte is hashed once each time: the
tags as they are read, and then only what copying the resource maps' tags
in wrote (ce_resources_place: the copies, the tags' addresses, a retail
map's bitmaps and sounds it changed), not the tags whole again. The hashing uses the processor's SHA-256
instructions where it has them (content_sha256.c). The original Xbox has none,
and hashes nothing (CE_MAP_HASHED): its maps are checked, not compared
with the check as they load.
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"
#include "cseries_windows.h"
#include "errors.h"
#include "main/console.h"
#include "tag_files/tag_groups.h"
#include "ce_map_checks.h"
#include "content_sha256.h"
#include "content_map_header.h"
#include "../../port/third_party/zlib/zlib_prefixed.h"
#include "map_kind.h"
#ifdef HALO_HALO2
#include "ce_map_tags.h"
#ifdef _WIN32
/* (the Windows build gives this file no POSIX include folder: the port's
own pthread layer, win32_posix.c) */
#include "../../windows/include/posix/pthread.h"
#else
#include <pthread.h>
#endif
#endif

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
/* a 64 MB console's tag cache, the Xbox's own (port/xbox's xbox_ce_files.c):
22 MB of it, and the end of the room below a map's BSPs */
#define CE_ALIAS_CACHE_SIZE 0x01600000UL
extern int platform_ce_alias;
unsigned long platform_ce_room_end(unsigned long end_free);
#endif

/* ---------- constants */

enum
{
	CE_HEADER_SIZE = 0x800,
	/* (a tag handle's index: 16 bits) */
	CE_MAXIMUM_TAG_COUNT = 0xffff,
	/* a tag's name, with its terminator (Halo's tools' paths) */
	CE_MAXIMUM_TAG_NAME_LENGTH = 256,
	/* the files read: no larger than a signed 32-bit offset reaches */
	CE_MAXIMUM_FILE_SIZE = 0x7fffffff,

	/* the tag header (cache_files.c's cache_file_ce_tag_header) */
	CE_TAG_HEADER_SIZE = 0x28,
	CE_TAG_HEADER_SIGNATURE = 'tags',

	/* the scenario's structure BSPs (scenario_definitions.h) */
	CE_SCENARIO_GROUP = 'scnr',
	CE_SCENARIO_BSPS_OFFSET = 0x5a4,
	CE_SCENARIO_BSP_REFERENCE_SIZE = 0x20,
	CE_MAXIMUM_BSPS = 16, /* (scenario.h's MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO) */
	CE_BSP_GROUP = 'sbsp',
	/* a HaloMD map's last tag whose data begins where its tag data ends
	(ce_tags_tail): a sound environment (sound_environment_definitions.h)
	or a wind (wind_definitions.h), its root's bytes */
	CE_SOUND_ENVIRONMENT_GROUP = 'snde',
	CE_SOUND_ENVIRONMENT_SIZE = 0x48,
	CE_WIND_GROUP = 'wind',
	CE_WIND_SIZE = 0x40,
	/* a weapon's magazines and triggers (weapon_definitions.h), no more
	than its datum has room for (weapons.h: two of each), and a trigger's
	magazine, NONE or one of them */
	CE_WEAPON_GROUP = 'weap',
	CE_WEAPON_MAGAZINES_OFFSET = 0x4f0,
	CE_WEAPON_TRIGGERS_OFFSET = 0x4fc,
	CE_WEAPON_HEADER_SIZE = 0x508,
	CE_WEAPON_MAGAZINE_SIZE = 0x70,
	CE_WEAPON_TRIGGER_SIZE = 0x114,
	CE_WEAPON_TRIGGER_MAGAZINE_OFFSET = 0x20,
	CE_MAXIMUM_WEAPON_MAGAZINES = 2,
	CE_MAXIMUM_WEAPON_TRIGGERS = 2,
	CE_BSP_HEADER_SIZE = 0x18,

	/* the scenario's scripts (scenario_definitions.h): their syntax, a data
	array (data.h) the game uses in place, and their strings */
	CE_SCENARIO_SCRIPT_SYNTAX_OFFSET = 0x474,
	CE_SCENARIO_SCRIPT_STRINGS_OFFSET = 0x488,
	CE_DATA_ARRAY_HEADER_SIZE = 0x38,
	CE_DATA_ARRAY_MAXIMUM_COUNT_OFFSET = 0x20,
	CE_DATA_ARRAY_ELEMENT_SIZE_OFFSET = 0x22,
	CE_DATA_ARRAY_FIRST_FREE_OFFSET = 0x2c,
	CE_DATA_ARRAY_COUNT_OFFSET = 0x2e,
	CE_SCRIPT_SYNTAX_NODE_SIZE = 0x14, /* (hs_compile.c's hs_syntax_node) */

	/* OpenSauce's header, in the padding of a Custom Edition cache's
	(content_map_header.h): its signature, then its version (a short) and
	its flags (a short), which ask for what only OpenSauce provides (memory
	upgrades, mod data files, game state upgrades and the like); and the
	bytes of it read, to its mod data set's name (opensauce_mod_sets.h's
	OPENSAUCE_MOD_SET_HEADER_SIZE) */
	CE_OPENSAUCE_HEADER_FLAGS_OFFSET = 0x06,
	CE_OPENSAUCE_HEADER_READ_SIZE = 0x60,

	/* what Halo CE itself takes, past which a map still loads here but
	won't run there (ce_map_note_limits): its file size, its tag
	instances' count (more with OpenSauce's memory upgrades), and the
	scenario name in its header (cache_files_decompress_windows.c's
	cache_file_header), which must be its file's name */
	CE_HALO_CE_MAXIMUM_FILE_SIZE = 384 * 1024 * 1024,
	CE_HALO_CE_MAXIMUM_TAG_COUNT = 5120,
	CE_HALO_CE_OPENSAUCE_MAXIMUM_TAG_COUNT = 7680,
	CE_HEADER_NAME_OFFSET = 0x20,
	CE_HEADER_NAME_SIZE = 0x20,
	/* (the checksum its tools wrote in its header: c20's map file header) */
	CE_HEADER_CHECKSUM_OFFSET = 0x64,
};

/* ---------- structures */

struct ce_tag_header
{
	unsigned long tag_instances;
	unsigned long scenario_tag_index;
	unsigned long checksum;
	unsigned long tag_count;
	unsigned long model_part_count;
	unsigned long model_data_file_offset;
	unsigned long model_part_count_again;
	unsigned long vertex_data_size;
	unsigned long model_data_size;
	unsigned long signature;
};

struct ce_bsp_reference
{
	unsigned long file_offset;
	unsigned long file_size;
	unsigned long base_address;
	unsigned long unused;
	unsigned long group_tag;
	unsigned long name;
	unsigned long name_length;
	unsigned long tag_index;
};

/* ---------- prototypes */

boolean ce_resources_check(struct ce_image *image, void *tag_instances, long tag_count, unsigned long end_free,
	unsigned long map_file_size, unsigned long *next_free);
boolean ce_models_check(struct ce_image const *image, void const *tag_instances, long tag_count,
	struct ce_model_data *data, unsigned long *bytes);
boolean ce_shaders_check(struct ce_image const *image, void const *tag_instances, long tag_count);
boolean ce_hud_check(struct ce_image const *image, void const *tag_instances, long tag_count);
boolean ce_bsp_check(struct ce_image const *image, unsigned long *bytes);
boolean ce_animations_check(struct ce_image const *image, void const *tag_instances, long tag_count);
void ce_repairs_apply(struct ce_image const *image, void *tag_instances, long tag_count,
	unsigned long scenario_tag_index);
boolean ce_repairs_scenario_group(void *tag_instances, long tag_count, unsigned long scenario_tag_index);
long ce_repairs_bsp_addresses(void *tag_instances, long tag_count);

/* ---------- globals */

static char ce_refusal[256];
/* the tag header and tag index no conversion writes over (ce_tags_guard_begin),
and whether one conversion logged what it passed over */
static struct
{
	byte const *header;
	byte const *instances;
	unsigned long instances_size;
	boolean logged;
} ce_guard;
/* the reason in a player's words, when the refusal is one a player can act
on (ce_refusal_explain), and the message the game shows */
static char ce_explanation[192];
static char ce_message[320];
static boolean ce_checking;
/* whether the last refusal is one to ask again (ce_map_refusal_retry) */
static boolean ce_retry;
/* the scenario's structure BSPs' references as the map open was checked
(ce_bsps_check), and those of the map being checked: a BSP loads only from
one of the first (ce_map_bsp_reference_checked). Its tags' conversions write
in place as the map loads, and a block that lies over a reference could
otherwise move a BSP's read to bytes, or to memory, nothing checked */
static struct ce_bsp_reference ce_checked_bsps[CE_MAXIMUM_BSPS];
static long ce_checked_bsp_count;
static struct ce_bsp_reference ce_checking_bsps[CE_MAXIMUM_BSPS];
static long ce_checking_bsp_count;
/* what the map open was checked from, hashed (and that of the map being
checked): its tag data as read, its tags with its resource maps' copied in
(ce_resources.c), its model data and each of its BSPs as read. The load
reads them again, and refuses a map whose bytes are not these
(ce_map_loaded_*) */
struct ce_map_digests
{
	byte tags[CE_DIGEST_SIZE];
	byte resources[CE_DIGEST_SIZE];
	byte model_data[CE_DIGEST_SIZE];
	byte bsps[CE_MAXIMUM_BSPS][CE_DIGEST_SIZE];
	/* and the zeroes read after its tag data as its last tag's
	(ce_tags_tail), which the load gives it too */
	unsigned long tags_tail;
	/* and the room it leaves free past what its models and BSP buffers
	need (ce_map_checked_spare_room) */
	unsigned long spare_room;
	/* and its checksum as Halo PC computes it (ce_map_crc32_add): the CRC
	of its structure BSPs and then its model data, that of its tag data
	(read first, and repaired in place after), and the two joined */
	unsigned long crc32_bsps_models;
	unsigned long crc32_tags;
	unsigned long crc32;
	boolean crc32_known;
};
static struct ce_map_digests ce_checked_digests;
static struct ce_map_digests ce_checking_digests;
/* the tags' count of the map being checked (ce_map_note_limits) */
static long ce_checking_tag_count;
/* the map open has changed since it was checked: a load of it found so
(ce_map_loaded_changed), and the next open checks it again */
static boolean ce_checked_stale;
/* and the load under way found so, which stops it */
static boolean ce_load_changed;

long ce_map_cache_version = CE_CACHE_VERSION_CUSTOM_EDITION;

#ifdef HALO_HALO2
/* where the check keeps its image of the tag cache for ce_map_tags_read
(ce_map_tags.h); NULL when the game checks a map to open it */
static struct ce_map_tags *ce_kept_tags;
/* one check at a time: the game's (to open a map, on its thread) and the
kit reader's (on its builder's), which share the check's state */
static pthread_mutex_t ce_check_lock = PTHREAD_MUTEX_INITIALIZER;
/* (a check for ce_map_tags_read: of no map the game opens, off its
thread - so it tells the game nothing: no survey, no console, no mod data
set or note for the map it has open; only the log) */
#define CE_KEEPING() (ce_kept_tags != NULL)
#else
#define CE_KEEPING() FALSE
#endif

/* ---------- private code */

/* the SHA-256 of size bytes at data */
static void ce_digest(
	void const *data,
	unsigned long size,
	byte digest[CE_DIGEST_SIZE])
{
	struct content_sha256 context;
	byte const *at = data;

	content_sha256_begin(&context);
	while (size)
	{
		unsigned long chunk = size < 0x40000000UL ? size : 0x40000000UL;

		content_sha256_add(&context, at, chunk);
		at += chunk;
		size -= chunk;
	}
	content_sha256_end(&context, digest);
}

static boolean ce_file_read(
	HANDLE file,
	unsigned long offset,
	void *buffer,
	unsigned long size)
{
	unsigned long bytes_read = 0;

	if (SetFilePointer(file, (long)offset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
		return FALSE;
	return ReadFile(file, buffer, size, &bytes_read, NULL) && bytes_read == size;
}

#ifdef HALO_CONSOLE_CE_MODEL_DATA_WINDOWS
/* the map's model data, read through windows (ce_map_checks.h) */
struct ce_model_data_file
{
	HANDLE file;
	unsigned long offset;
};

static boolean ce_model_data_file_read(
	void *context,
	unsigned long offset,
	void *buffer,
	unsigned long size)
{
	struct ce_model_data_file const *model_file = (struct ce_model_data_file const *)context;

	return ce_file_read(model_file->file, model_file->offset + offset, buffer, size);
}
#endif

void ce_refusal_explain_room(
	void)
{
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	if (platform_ce_alias)
	{
		ce_refusal_explain("It needs more memory than a 64 MB console has.");
		return;
	}
#endif
	ce_refusal_explain("It is too big for the game's tag cache.");
}

/* the reason for a refusal for want of memory to check it, on a console */
static void ce_refusal_explain_memory(
	void)
{
#ifdef HALO_CONSOLE_CE_MODEL_DATA_WINDOWS
	ce_refusal_explain("It needs more memory than this console has free.");
#endif
}

/* whether a cache needs OpenSauce: its header says so, by setting any of
its flags. A cache that carries OpenSauce's header with none set (SPV3's
releases that also run on stock Custom Edition) needs nothing of it, and its
OpenSauce tags (project_yellow) nothing here reads. One that asks for
OpenSauce's memory upgrades has tags laid out past Custom Edition's tag cache,
which the checks below would refuse with no reason a player could act on.
(As OpenCE's build-145 refuses them, MrBruh's finding.) */
static boolean ce_needs_opensauce(
	HANDLE file,
	char const *map_name,
	unsigned short *opensauce_flags)
{
	byte header[CE_OPENSAUCE_HEADER_READ_SIZE];
	unsigned short flags;

	*opensauce_flags = 0;
	if (!ce_file_read(file, CONTENT_MAP_OPENSAUCE_OFFSET, header, sizeof(header)))
		return FALSE;
	memcpy(&flags, header + CE_OPENSAUCE_HEADER_FLAGS_OFFSET, sizeof(flags));
	if (!content_map_opensauce_block(header) || !flags)
		return FALSE;
	*opensauce_flags = flags;
	/* (a mod data set's name, for the stock resource maps' check, and
	OpenSauce's memory upgrades, read with the larger tag window, and nothing
	else of its header's asks: opensauce_map.c's hooks) */
	return !map_kind_header_accepted(map_name, header, sizeof(header), flags);
}

/* whether a map is a multiplayer map: its header's scenario type */
static boolean ce_map_multiplayer(
	HANDLE file)
{
	byte type[2];

	return ce_file_read(file, CONTENT_MAP_TYPE_OFFSET, type, sizeof(type)) &&
		content_u16le(type) == CONTENT_MAP_TYPE_MULTIPLAYER;
}

/* a mode's survey of a map (map_kind_survey: an OpenSauce map's, and any
map's in SPV3 mode, port/linux/game/opensauce_survey.c): its header and its
tag data read again, for the log only */
static void ce_survey(
	HANDLE file,
	char const *map_name,
	unsigned long file_size,
	unsigned long tag_data_offset,
	unsigned long tag_data_size)
{
	unsigned long limit = map_kind_survey_limit();
	byte header[CE_HEADER_SIZE];
	byte *tags;

	if (!limit || !ce_range_within(tag_data_offset, tag_data_size, file_size) || tag_data_size > limit ||
		!ce_file_read(file, 0, header, sizeof(header)))
	{
		return;
	}
	if (!map_kind_survey_wanted(header))
	{
		/* (no survey: the last one's over) */
		map_kind_survey(map_name, header, NULL, 0, file_size);
		return;
	}
	tags = malloc(tag_data_size);
	if (tags && ce_file_read(file, tag_data_offset, tags, tag_data_size))
		map_kind_survey(map_name, header, tags, tag_data_size, file_size);
	free(tags);
}

/* the instance at a tag handle, if it is the handle of one */
static struct ce_tag_instance const *ce_tag_instance_get(
	struct ce_tag_instance const *instances,
	long tag_count,
	unsigned long tag_index)
{
	unsigned long index = tag_index & 0xffff;

	if (tag_index == 0xffffffff || index >= (unsigned long)tag_count || instances[index].tag_index != tag_index)
		return NULL;
	return &instances[index];
}

/* the bytes of zeroes a HaloMD map's last tag is read as, or 0: a sound
environment or wind whose data begins exactly where the tag data ends
(tags_end), with no bytes of its own. Some HaloMD tool wrote ten of the
archive's maps so (alternate_1, corrupted_1, vast_1), and Halo PC read the
tag from whatever followed its tag data; here it is an empty one, all
zeroes, in room kept for it after the tag data (as the load keeps it:
ce_map_checked_tags_tail). No other tag, and no other address, is taken */
static unsigned long ce_tags_tail(
	struct ce_tag_instance const *instances,
	long tag_count,
	unsigned long tags_end)
{
	struct ce_tag_instance const *last = &instances[tag_count - 1];

	if (ce_map_cache_version != CE_CACHE_VERSION_RETAIL || last->indexed || last->base_address != tags_end ||
		(last->tag_index & 0xffff) != (unsigned long)(tag_count - 1))
	{
		return 0;
	}
	return last->group_tag == CE_SOUND_ENVIRONMENT_GROUP ? CE_SOUND_ENVIRONMENT_SIZE :
		last->group_tag == CE_WIND_GROUP ? CE_WIND_SIZE : 0;
}

static boolean ce_tag_index_check(
	struct ce_image const *image,
	struct ce_tag_instance *instances,
	long tag_count)
{
	long index;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = &instances[index];
		char const *name = ce_image_pointer(image, instance->name, 1);

		if ((instance->tag_index & 0xffff) != (unsigned long)index)
			return ce_refuse("tag %ld's handle is %08lx", index, instance->tag_index);
		if (!name || !memchr(name, 0, image->base + image->size - instance->name))
			return ce_refuse("tag %ld's name is not in its tag data", index);
		/* (no longer than a tag's path is: the game copies and formats
		names into buffers of that size, game_state.c's, objects.c's) */
		if (!memchr(name, 0, MIN(image->base + image->size - instance->name,
			(unsigned long)CE_MAXIMUM_TAG_NAME_LENGTH)))
			return ce_refuse("tag %ld's name is longer than %d characters", index, CE_MAXIMUM_TAG_NAME_LENGTH - 1);
		if (instance->indexed)
		{
			switch (instance->group_tag)
			{
			case 'bitm':
			case 'snd!':
			case 'font':
			case 'ustr':
			case 'hmt ':
				break;
			default:
				return ce_refuse("%s is held by a resource map, which keeps no tags of its kind", name);
			}
			/* (its resource: ce_resources_check) */
		}
		else if (instance->group_tag == CE_BSP_GROUP)
		{
			/* (its address is set when the BSP loads: cache_files.c; one a
			map tool left there is cleared, ce_repairs_bsp_addresses) */
		}
		else if (!ce_image_pointer(image, instance->base_address, 4))
		{
			return ce_refuse("%s is not in its tag data", name);
		}
	}
	return TRUE;
}

/* the scenario's scripts: their syntax's data array (which the game uses
where it is, hs.c's hs_scenario_postprocess, and indexes up to its counts:
data.c) of syntax nodes, its elements all in it, and their strings in the
tags */
static boolean ce_scripts_check(
	struct ce_image const *image,
	byte const *scenario)
{
	unsigned long syntax_size, strings_size;
	byte *syntax, *strings;
	short maximum_count, element_size, first_free, count;

	if (!ce_image_data(image, scenario + CE_SCENARIO_SCRIPT_SYNTAX_OFFSET, "its scripts' syntax", &syntax_size,
		&syntax) ||
		!ce_image_data(image, scenario + CE_SCENARIO_SCRIPT_STRINGS_OFFSET, "its scripts' strings", &strings_size,
			&strings))
	{
		return FALSE;
	}
	/* (none at all: the map has no scripts. The game postprocesses the
	syntax only when it has some (hs.c's hs_initialize) and runs none
	without it (hs_allocate). Halo PC's tools could strip a scenario's
	scripts so, and Halo PC's tag schema leaves a map's scripts so when
	their syntax is damaged (tag_schema_scenario.c, scenario_check_scripts),
	before the map is checked again as it loads) */
	if (!syntax_size)
		return TRUE;
	if (syntax_size < CE_DATA_ARRAY_HEADER_SIZE)
		return ce_refuse("its scripts' syntax (%lu bytes) has no header", syntax_size);
	memcpy(&maximum_count, syntax + CE_DATA_ARRAY_MAXIMUM_COUNT_OFFSET, sizeof(maximum_count));
	memcpy(&element_size, syntax + CE_DATA_ARRAY_ELEMENT_SIZE_OFFSET, sizeof(element_size));
	memcpy(&first_free, syntax + CE_DATA_ARRAY_FIRST_FREE_OFFSET, sizeof(first_free));
	memcpy(&count, syntax + CE_DATA_ARRAY_COUNT_OFFSET, sizeof(count));
	if (element_size != CE_SCRIPT_SYNTAX_NODE_SIZE || maximum_count < 0 || count < 0 || count > maximum_count ||
		first_free < 0 || first_free > maximum_count ||
		(unsigned long)maximum_count * CE_SCRIPT_SYNTAX_NODE_SIZE > syntax_size - CE_DATA_ARRAY_HEADER_SIZE)
	{
		return ce_refuse("its scripts' syntax (%d of %d nodes of %d bytes) is not in its %lu bytes", count,
			maximum_count, element_size, syntax_size);
	}
	return TRUE;
}

/* the weapons' magazines and triggers: no more of each than a weapon's
datum holds (weapons.c indexes them by the definition's counts), and each
trigger's magazine none or one of the weapon's */
static boolean ce_weapons_check(
	struct ce_image const *image,
	struct ce_tag_instance const *instances,
	long tag_count)
{
	long index;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = &instances[index];
		char const *name;
		byte *weapon, *magazines, *triggers;
		long magazine_count, trigger_count, trigger;

		if (instance->group_tag != CE_WEAPON_GROUP)
			continue;
		name = ce_image_tag_name(image, instance);
		weapon = ce_image_pointer(image, instance->base_address, CE_WEAPON_HEADER_SIZE);
		if (!weapon)
			return ce_refuse("weapon %s is not in the tags", name);
		if (!ce_image_block(image, weapon + CE_WEAPON_MAGAZINES_OFFSET, CE_WEAPON_MAGAZINE_SIZE,
			CE_MAXIMUM_WEAPON_MAGAZINES, name, &magazine_count, &magazines) ||
			!ce_image_block(image, weapon + CE_WEAPON_TRIGGERS_OFFSET, CE_WEAPON_TRIGGER_SIZE,
				CE_MAXIMUM_WEAPON_TRIGGERS, name, &trigger_count, &triggers))
		{
			return FALSE;
		}
		for (trigger = 0; trigger < trigger_count; trigger++)
		{
			short magazine;

			memcpy(&magazine, triggers + trigger * CE_WEAPON_TRIGGER_SIZE + CE_WEAPON_TRIGGER_MAGAZINE_OFFSET,
				sizeof(magazine));
			if (magazine != NONE && (magazine < 0 || magazine >= magazine_count))
			{
				return ce_refuse("weapon %s: trigger %ld uses magazine %d of %ld", name, trigger, magazine,
					magazine_count);
			}
		}
	}
	return TRUE;
}

/* the scenario's structure BSPs: each one read and checked (ce_bsp.c); the
lowest's address (the tag cache's room ends there) and the room the most
needy's conversion takes */
static boolean ce_bsps_check(
	HANDLE file,
	unsigned long file_size,
	struct ce_image const *image,
	struct ce_tag_instance const *instances,
	long tag_count,
	byte const *scenario,
	unsigned long *end_free,
	unsigned long *bsp_bytes)
{
	long count, index;
	byte *references;
	unsigned long tags_end = image->base + image->size;

	*end_free = CE_IMAGE_TAG_CACHE_BASE + CE_IMAGE_TAG_CACHE_SIZE;
	*bsp_bytes = 0;
	if (!ce_image_block(image, scenario + CE_SCENARIO_BSPS_OFFSET, CE_SCENARIO_BSP_REFERENCE_SIZE, CE_MAXIMUM_BSPS,
		"the scenario's structure BSPs", &count, &references))
	{
		return FALSE;
	}
	if (!count)
		return ce_refuse("its scenario has no structure BSP");
	for (index = 0; index < count; index++)
	{
		struct ce_bsp_reference reference;
		struct ce_tag_instance const *instance;
		struct ce_image bsp;
		unsigned long bytes = 0;
		boolean valid;

		memcpy(&reference, references + index * CE_SCENARIO_BSP_REFERENCE_SIZE, sizeof(reference));
		instance = ce_tag_instance_get(instances, tag_count, reference.tag_index);
		if (!instance || instance->group_tag != CE_BSP_GROUP)
			return ce_refuse("structure BSP %ld is not a structure BSP's tag", index);
		if (reference.file_size < CE_BSP_HEADER_SIZE || !ce_range_within(reference.file_offset, reference.file_size,
			file_size))
		{
			return ce_refuse("structure BSP %ld (%lu bytes at %lu) is not in the file", index, reference.file_size,
				reference.file_offset);
		}
		/* (above the tags, within the tag cache: cache_files.c reads it
		there; ce_resources.c fills the room below the lowest) */
		if (reference.base_address < tags_end || reference.base_address % 4 ||
			!ce_range_within(reference.base_address - CE_IMAGE_TAG_CACHE_BASE, reference.file_size,
				CE_IMAGE_TAG_CACHE_SIZE))
		{
			return ce_refuse("structure BSP %ld (%lu bytes at %08lx) is not in the tag cache, above the tags", index,
				reference.file_size, reference.base_address);
		}
		if (reference.base_address < *end_free)
			*end_free = reference.base_address;
		bsp.base = reference.base_address;
		bsp.size = reference.file_size;
#ifdef HALO_CONSOLE_CE_MOVED_TAG_CACHE
		/* (checked where it loads, in the tag cache, where the port moves it) */
		bsp.data = xbox_pointer(reference.base_address);
#else
		bsp.data = malloc(reference.file_size);
#endif
		if (!bsp.data)
		{
			ce_refusal_explain_memory();
			return ce_refuse("no memory to check structure BSP %ld (%lu bytes)", index, reference.file_size);
		}
		valid = ce_file_read(file, reference.file_offset, bsp.data, reference.file_size);
		if (valid)
		{
			if (CE_MAP_HASHED)
			{
				ce_digest(bsp.data, reference.file_size, ce_checking_digests.bsps[ce_checking_bsp_count]);
				ce_checking_digests.crc32_bsps_models = ce_map_crc32_add(ce_checking_digests.crc32_bsps_models,
					bsp.data, reference.file_size);
			}
#ifdef HALO_CONSOLE_CE_MOVED_TAG_CACHE
			valid = platform_ce_bsp_read(bsp.data, reference.file_size, reference.base_address);
#endif
#ifdef HALO_CE_MCC_MAPS
			/* (an MCC map's vertices, a block of the file of their own
			that its header gives the size and place of: ce_bsp.c) */
			if (valid)
			{
				unsigned long words[3];

				memcpy(words, bsp.data, sizeof(words));
				if (words[1] && !ce_range_within(words[2], words[1], file_size))
				{
					ce_refuse("structure BSP %ld's vertices (%lu bytes at %lu) are not in the file", index, words[1],
						words[2]);
					valid = FALSE;
				}
			}
#endif
#if defined(HALO_CONSOLE_CE_MOVED_TAG_CACHE) || defined(HALO_CE_MCC_MAPS)
			valid = valid && ce_bsp_check(&bsp, &bytes);
#else
			valid = ce_bsp_check(&bsp, &bytes);
#endif
		}
#ifndef HALO_CONSOLE_CE_MOVED_TAG_CACHE
		if (bsp.data)
			free(bsp.data);
#endif
		if (!valid)
			return ce_refuse("structure BSP %ld could not be read", index);
		if (bytes > *bsp_bytes)
			*bsp_bytes = bytes;
		ce_checking_bsps[ce_checking_bsp_count++] = reference;
	}
	return TRUE;
}

static boolean ce_map_check_tags(
	HANDLE file,
	unsigned long file_size,
	unsigned long tag_data_offset,
	unsigned long tag_data_size)
{
	struct ce_image image, tags;
	struct ce_tag_header header;
	struct ce_tag_instance *instances;
	struct ce_tag_instance const *scenario_instance;
	byte *scenario;
	byte *model_data = NULL;
	struct ce_model_data models;
	unsigned long end_free, bsp_bytes, next_free, model_bytes = 0;
	long tag_count;
	boolean valid = FALSE;
#ifdef HALO_CONSOLE_CE_MODEL_DATA_WINDOWS
	struct ce_model_data_file model_file;
#endif

	memset(&models, 0, sizeof(models));
	if (tag_data_offset < CE_HEADER_SIZE || tag_data_size < CE_TAG_HEADER_SIZE ||
		!ce_range_within(tag_data_offset, tag_data_size, file_size))
	{
		return ce_refuse("its tag data (%lu bytes at %lu) is not in the file", tag_data_size, tag_data_offset);
	}
	if (tag_data_size > CE_IMAGE_TAG_CACHE_SIZE)
	{
		ce_refusal_explain("It is too big for the game's tag cache.");
		return ce_refuse("its tag data (%lu bytes) is larger than the tag cache (%lu bytes)", tag_data_size,
			(unsigned long)CE_IMAGE_TAG_CACHE_SIZE);
	}
	/* (an image of the whole tag cache: the resource maps' tags are copied
	in after the tags, as they are when the map loads) */
	image.base = CE_IMAGE_TAG_CACHE_BASE;
	image.size = tag_data_size;
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	/* (a 64 MB console's: no room for an image, the map checked in the tag
	cache itself as it loads, which is then read again: cache_files.c. Its
	first 22 MB, the Xbox tag cache's pages: port/xbox's xbox_ce_files.c) */
	if (platform_ce_alias)
	{
#ifdef HALO_CONSOLE_CE_MOVED_TAG_CACHE
		image.data = xbox_pointer(CE_IMAGE_TAG_CACHE_BASE);
#else
		image.data = (byte *)CE_IMAGE_TAG_CACHE_BASE;
#endif
		memset(image.data, 0xcd, CE_ALIAS_CACHE_SIZE);
	}
	else
#endif
	{
		image.data = malloc(CE_IMAGE_TAG_CACHE_SIZE);
		if (!image.data)
		{
			ce_refusal_explain_memory();
			return ce_refuse("no memory to check it");
		}
		memset(image.data, 0xcd, CE_IMAGE_TAG_CACHE_SIZE);
	}
	if (!ce_file_read(file, tag_data_offset, image.data, tag_data_size))
	{
		ce_refuse("its tag data could not be read");
		goto done;
	}
	if (CE_MAP_HASHED)
	{
		ce_digest(image.data, tag_data_size, ce_checking_digests.tags);
		ce_checking_digests.crc32_tags = ce_map_crc32_add(0, image.data, tag_data_size);
	}
#ifdef HALO_CONSOLE_CE_MOVED_TAG_CACHE
	/* (moved to the tag cache from where the map links them, once they are
	hashed: a console that moves them checks them in the tag cache itself) */
	if (!platform_ce_alias || !platform_ce_tags_read(image.data, tag_data_size))
	{
		ce_refuse("its tags could not be moved to the tag cache");
		goto done;
	}
#endif
	memcpy(&header, image.data, sizeof(header));
	if (header.signature != CE_TAG_HEADER_SIGNATURE)
	{
		ce_refuse("its tag header's signature is %08lx", header.signature);
		goto done;
	}
	tag_count = (long)header.tag_count;
	ce_checking_tag_count = tag_count;
	if (tag_count <= 0 || tag_count > CE_MAXIMUM_TAG_COUNT)
	{
		ce_refuse("it has %ld tags", tag_count);
		goto done;
	}
	instances = ce_image_pointer(&image, header.tag_instances, (unsigned long)tag_count * CE_TAG_INSTANCE_SIZE);
	if (!instances || header.tag_instances % 4)
	{
		ce_refuse("its %ld tags' instances (at %08lx) are not in its tag data", tag_count, header.tag_instances);
		goto done;
	}
	/* (a HaloMD map's last tag that begins where its tag data ends, read
	as zeroes after it: ce_tags_tail) */
	ce_checking_digests.tags_tail = ce_tags_tail(instances, tag_count, image.base + image.size);
	if (ce_checking_digests.tags_tail)
	{
		struct ce_tag_instance const *last = &instances[tag_count - 1];
		char const *name = ce_image_pointer(&image, last->name, 1);

		if (tag_data_size > CE_IMAGE_TAG_CACHE_SIZE - ce_checking_digests.tags_tail)
		{
			ce_refusal_explain("It is too big for the game's tag cache.");
			ce_refuse("its tag data (%lu bytes) and its last tag's are larger than the tag cache (%lu bytes)",
				tag_data_size, (unsigned long)CE_IMAGE_TAG_CACHE_SIZE);
			goto done;
		}
		memset(image.data + image.size, 0, ce_checking_digests.tags_tail);
		image.size += ce_checking_digests.tags_tail;
		error(_error_silent, "%s map: its last tag, %s, begins where its tag data ends: read as an empty one",
			ce_map_family_name(), name && memchr(name, 0, image.base + image.size - last->name) ? name : "(no name)");
	}
	if (!ce_tag_index_check(&image, instances, tag_count))
		goto done;
	/* (what the checks repair, as loading does, writes nothing over the tag
	header or tag index, which they read on from: ce_tags_writable) */
	ce_tags_guard_begin(image.data, instances, tag_count);
	/* (a protected map's scenario may have another group, and a map tool
	may leave a structure BSP's tag an address: ce_repairs.c) */
	ce_repairs_scenario_group(instances, tag_count, header.scenario_tag_index);
	ce_repairs_bsp_addresses(instances, tag_count);
	scenario_instance = ce_tag_instance_get(instances, tag_count, header.scenario_tag_index);
	scenario = scenario_instance && scenario_instance->group_tag == CE_SCENARIO_GROUP ?
		ce_image_pointer(&image, scenario_instance->base_address, CE_SCENARIO_BSPS_OFFSET + 0xc) : NULL;
	if (!scenario)
	{
		ce_refuse("its scenario (tag %08lx) is not a scenario", header.scenario_tag_index);
		goto done;
	}
	if (!ce_scripts_check(&image, scenario) ||
		!ce_bsps_check(file, file_size, &image, instances, tag_count, scenario, &end_free, &bsp_bytes))
	{
		goto done;
	}
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	/* (and on a 64 MB console, below what isn't memory beneath the BSPs:
	its tags and the zeroes kept after them for its last tag, ce_tags_tail) */
	end_free = platform_ce_room_end(end_free);
	if (end_free < image.base + image.size)
	{
		ce_refusal_explain_room();
		ce_refuse("its tags and structure BSPs (from %08lx) need more of the tag cache than a 64 MB console has",
			end_free);
		goto done;
	}
#endif
	/* the resource maps' tags copied in and relocated, and every bitmap and
	sound checked (ce_resources.c); the image then reaches past them */
	/* (the map's own tags, in the tag data: what follows is the resource
	maps') */
	tags = image;
	if (!ce_resources_check(&image, instances, tag_count, end_free, file_size, &next_free))
		goto done;
	/* what Halo PC's engine let be that this one would not, repaired as it
	is when the map loads (ce_repairs.c), before what follows checks it */
	ce_repairs_apply(&image, instances, tag_count, header.scenario_tag_index);
	/* the models, from the model data (ce_models.c) */
	if (header.vertex_data_size > header.model_data_size ||
		!ce_range_within(header.model_data_file_offset, header.model_data_size, file_size))
	{
		ce_refuse("its model data (%lu bytes at %lu, %lu of vertices) is not in the file", header.model_data_size,
			header.model_data_file_offset, header.vertex_data_size);
		goto done;
	}
	models.size = header.model_data_size;
	models.vertex_data_size = header.vertex_data_size;
#ifdef HALO_CONSOLE_CE_MODEL_DATA_WINDOWS
	/* (read whole, or through windows if there is no room for that:
	ce_map_checks.h) */
	model_file.file = file;
	model_file.offset = header.model_data_file_offset;
	models.read = ce_model_data_file_read;
	models.context = &model_file;
	if (!ce_model_data_begin(&models))
	{
		ce_refusal_explain_memory();
		ce_refuse("no memory to read its model data (%lu bytes), even in parts", header.model_data_size);
		goto done;
	}
	if (CE_MAP_HASHED && !ce_model_data_digest(&models, ce_checking_digests.model_data,
		&ce_checking_digests.crc32_bsps_models))
	{
		ce_refuse("its model data (%lu bytes) could not be read", header.model_data_size);
		goto done;
	}
#else
	model_data = malloc(header.model_data_size ? header.model_data_size : 1);
	if (!model_data || !ce_file_read(file, header.model_data_file_offset, model_data, header.model_data_size))
	{
		ce_refuse("its model data (%lu bytes) could not be read", header.model_data_size);
		goto done;
	}
	models.whole = model_data;
	if (CE_MAP_HASHED)
		ce_model_data_digest(&models, ce_checking_digests.model_data, &ce_checking_digests.crc32_bsps_models);
#endif
	if (CE_MAP_HASHED)
	{
		/* (Halo's tools keep the CRC without its final inversion) */
		ce_checking_digests.crc32 = ~z_crc32_combine(ce_checking_digests.crc32_bsps_models,
			ce_checking_digests.crc32_tags, (z_off_t)tag_data_size) & 0xffffffffUL;
		ce_checking_digests.crc32_known = TRUE;
	}
	if (!ce_models_check(&tags, instances, tag_count, &models, &model_bytes))
		goto done;
	/* (the room left: the models' parts, strips and buffers, then the
	loaded BSP's buffers, below the BSP and then above the tag cache,
	ce_resources_allocate: less, there, what the first allocation that goes
	there may leave unused below the BSP, at most a strip of the most
	triangles) */
	{
		unsigned long room = end_free - next_free;

		if (CE_CONVERSION_ROOM > CE_LARGEST_CONVERSION_ALLOCATION)
			room += CE_CONVERSION_ROOM - CE_LARGEST_CONVERSION_ALLOCATION;
		if (model_bytes > room || bsp_bytes > room - model_bytes)
		{
			unsigned long needed = model_bytes + bsp_bytes;

			ce_refusal_explain_room();
			ce_refuse("its models and structure BSP buffers need %lu bytes of the tag cache, and %lu bytes "
				"are free between its tags and its BSP and above the tag cache (%lu too few)", needed, room,
				needed - room);
			goto done;
		}
		ce_checking_digests.spare_room = room - model_bytes - bsp_bytes;
	}
	valid = ce_shaders_check(&tags, instances, tag_count) && ce_hud_check(&tags, instances, tag_count) &&
		ce_animations_check(&tags, instances, tag_count) && ce_weapons_check(&tags, instances, tag_count);

done:
	ce_tags_guard_end();
#ifdef HALO_HALO2
	/* (ce_map_tags_read's: the image as checked, given to the reader) */
	if (valid && ce_kept_tags && image.data)
	{
		ce_kept_tags->data = image.data;
		ce_kept_tags->base = image.base;
		ce_kept_tags->size = image.size;
		ce_kept_tags->tags_size = tag_data_size + ce_checking_digests.tags_tail;
		ce_kept_tags->tag_instances = header.tag_instances;
		ce_kept_tags->scenario_tag_index = header.scenario_tag_index;
		ce_kept_tags->checksum = header.checksum;
		ce_kept_tags->tag_count = (int32_t)header.tag_count;
		ce_kept_tags->model_data_file_offset = header.model_data_file_offset;
		ce_kept_tags->model_data_size = header.model_data_size;
		ce_kept_tags->vertex_data_size = header.vertex_data_size;
		image.data = NULL;
	}
#endif
	ce_model_data_end(&models);
	if (model_data)
		free(model_data);
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	if (platform_ce_alias)
		image.data = NULL;
#endif
	if (image.data)
		free(image.data);
	return valid;
}

/* ---------- public code */

boolean ce_range_within(
	unsigned long offset,
	unsigned long size,
	unsigned long limit)
{
	return offset <= limit && size <= limit - offset;
}

void *ce_image_pointer(
	struct ce_image const *image,
	unsigned long address,
	unsigned long size)
{
	if (address < image->base || !ce_range_within(address - image->base, size, image->size))
		return NULL;
	return image->data + (address - image->base);
}

boolean ce_image_block(
	struct ce_image const *image,
	void const *field,
	unsigned long element_size,
	unsigned long maximum_count,
	char const *what,
	long *count,
	byte **elements)
{
	long block_count;
	unsigned long address;

	memcpy(&block_count, field, sizeof(block_count));
	memcpy(&address, (byte const *)field + 4, sizeof(address));
	*count = 0;
	*elements = NULL;
	if (block_count < 0 || (unsigned long)block_count > maximum_count)
		return ce_refuse("%s: %ld of them (at most %lu)", what, block_count, maximum_count);
	if (!block_count)
		return TRUE;
	/* (maximum_count is small: the product cannot overflow) */
	*elements = ce_image_pointer(image, address, (unsigned long)block_count * element_size);
	if (!*elements)
		return ce_refuse("%s: %ld of them at %08lx, not in the tags", what, block_count, address);
	*count = block_count;
	return TRUE;
}

boolean ce_image_data(
	struct ce_image const *image,
	void const *field,
	char const *what,
	unsigned long *size,
	byte **data)
{
	long data_size;
	unsigned long address;

	memcpy(&data_size, field, sizeof(data_size));
	memcpy(&address, (byte const *)field + 12, sizeof(address));
	*size = 0;
	*data = NULL;
	if (data_size < 0)
		return ce_refuse("%s: %ld bytes", what, data_size);
	if (!data_size)
		return TRUE;
	*data = ce_image_pointer(image, address, (unsigned long)data_size);
	if (!*data)
		return ce_refuse("%s: %ld bytes at %08lx, not in the tags", what, data_size, address);
	*size = (unsigned long)data_size;
	return TRUE;
}

char const *ce_image_tag_name(
	struct ce_image const *image,
	void const *instance)
{
	struct ce_tag_instance const *tag = instance;
	char const *name = ce_image_pointer(image, tag->name, 1);

	/* (checked to be terminated: ce_tag_index_check) */
	return name ? name : "<unnamed>";
}

/* the loaded map's tags: where they end, and the blocks of tag data the
conversions placed past them (ce_loaded_tags_add: the most a map's button
icons take, four allocations for each of four bitmaps) */
enum
{
	CE_LOADED_MAXIMUM_PLACED = 32,
};

static struct
{
	unsigned long end;
	/* the lowest of its BSPs, as it loads (cache_files.c): where its BSPs
	begin, which ce_loaded_bsp_pointer reads from (on a 64 MB console the
	BSPs' window, with a megabyte that is no memory below it) */
	unsigned long bsp_low;
	long placed_count;
	unsigned long placed[CE_LOADED_MAXIMUM_PLACED][2];
} ce_loaded_tags;

void ce_loaded_tags_end(
	unsigned long end)
{
	ce_loaded_tags.end = end;
	if (!end)
		ce_loaded_tags.placed_count = 0;
}

void ce_loaded_bsps_low(
	unsigned long bsp_low)
{
	ce_loaded_tags.bsp_low = bsp_low;
}

void ce_loaded_tags_add(
	unsigned long address,
	unsigned long size)
{
	if (address && ce_loaded_tags.placed_count < CE_LOADED_MAXIMUM_PLACED)
	{
		ce_loaded_tags.placed[ce_loaded_tags.placed_count][0] = address;
		ce_loaded_tags.placed[ce_loaded_tags.placed_count][1] = size;
		ce_loaded_tags.placed_count++;
	}
}

void *ce_loaded_pointer(
	unsigned long address,
	unsigned long size)
{
	long index;

	if (address >= CE_IMAGE_TAG_CACHE_BASE && ce_loaded_tags.end > CE_IMAGE_TAG_CACHE_BASE &&
		ce_range_within(address - CE_IMAGE_TAG_CACHE_BASE, size, ce_loaded_tags.end - CE_IMAGE_TAG_CACHE_BASE))
	{
		return xbox_pointer(address);
	}
	for (index = 0; index < ce_loaded_tags.placed_count; index++)
	{
		unsigned long base = ce_loaded_tags.placed[index][0];

		if (address >= base && ce_range_within(address - base, size, ce_loaded_tags.placed[index][1]))
			return xbox_pointer(address);
	}
	return NULL;
}

void *ce_loaded_bsp_pointer(
	unsigned long address,
	unsigned long size)
{
	unsigned long end = CE_IMAGE_TAG_CACHE_BASE + CE_IMAGE_TAG_CACHE_SIZE;

	/* (from the lowest BSP up: the top of the tag cache, which a 64 MB
	console's BSPs' window ends at too) */
	if (!ce_loaded_tags.bsp_low || address < ce_loaded_tags.bsp_low || address < ce_loaded_tags.end || address > end ||
		size > end - address)
	{
		return NULL;
	}
	return xbox_pointer(address);
}

char const *ce_loaded_tag_name(
	void const *instance)
{
	unsigned long address = ((struct ce_tag_instance const *)instance)->name;
	unsigned long end = ce_loaded_tags.end;
	char const *name = address >= CE_IMAGE_TAG_CACHE_BASE && address < end ? ce_loaded_pointer(address, 1) : NULL;

	/* (terminated within a tag's path's length, and in the tags) */
	if (!name || !memchr(name, 0, MIN(end - address, (unsigned long)CE_MAXIMUM_TAG_NAME_LENGTH)))
		return "<unnamed>";
	return name;
}

void ce_tags_guard_begin(
	void const *tags,
	void const *instances,
	long tag_count)
{
	ce_guard.header = tags;
	ce_guard.instances = instances;
	ce_guard.instances_size = tag_count > 0 ? (unsigned long)tag_count * CE_TAG_INSTANCE_SIZE : 0;
	ce_guard.logged = FALSE;
}

void ce_tags_guard_begin_loaded(
	void const *instances,
	long tag_count)
{
	ce_tags_guard_begin(xbox_pointer(CE_IMAGE_TAG_CACHE_BASE), instances, tag_count);
}

void ce_tags_guard_end(
	void)
{
	ce_guard.header = NULL;
	ce_guard.instances = NULL;
	ce_guard.instances_size = 0;
	ce_guard.logged = FALSE;
}

/* whether [at, at + size) and [other, other + other_size) share a byte (as
addresses: they need not be of one object) */
static boolean ce_overlaps(
	byte const *at,
	unsigned long size,
	byte const *other,
	unsigned long other_size)
{
	size_t first = (size_t)at, second = (size_t)other;

	return size && other_size && first < second + other_size && second < first + size;
}

boolean ce_tags_writable(
	void const *field,
	unsigned long size)
{
	if (!ce_guard.header)
		return TRUE;
	if (ce_overlaps(field, size, ce_guard.header, CE_TAG_HEADER_SIZE) ||
		ce_overlaps(field, size, ce_guard.instances, ce_guard.instances_size))
	{
		ce_contained("a tag's field lies over its tag header or tag index (%lu bytes at %lu in its tags)", size,
			(unsigned long)((size_t)field - (size_t)ce_guard.header));
		return FALSE;
	}
	return TRUE;
}

void ce_contained(
	char const *format,
	...)
{
	char what[192];
	va_list arguments;

	if (ce_checking || ce_guard.logged)
		return;
	ce_guard.logged = TRUE;
	va_start(arguments, format);
	vsnprintf(what, sizeof(what), format, arguments);
	va_end(arguments);
	error(_error_silent, "%s map: %s; passed over (and any more like it)", ce_map_family_name(), what);
}

boolean ce_room_add(
	unsigned long *bytes,
	unsigned long more,
	char const *what)
{
	unsigned long limit = CE_IMAGE_TAG_CACHE_SIZE + CE_CONVERSION_ROOM;

	if (more > limit || *bytes > limit - more)
	{
		ce_refusal_explain_room();
		return ce_refuse("%s need more than the tag cache's %lu bytes", what, limit);
	}
	*bytes += more;
	return TRUE;
}

boolean ce_refuse(
	char const *format,
	...)
{
	if (!ce_refusal[0])
	{
		va_list arguments;

		va_start(arguments, format);
		vsnprintf(ce_refusal, sizeof(ce_refusal), format, arguments);
		va_end(arguments);
	}
	return FALSE;
}

void ce_refusal_explain(
	char const *format,
	...)
{
	if (!ce_explanation[0] && !ce_refusal[0])
	{
		va_list arguments;

		va_start(arguments, format);
		vsnprintf(ce_explanation, sizeof(ce_explanation), format, arguments);
		va_end(arguments);
	}
	return;
}

char const *ce_map_refusal_message(
	void)
{
	return ce_message;
}

boolean ce_map_refusal_retry(
	void)
{
	return ce_retry;
}

boolean ce_map_checking(
	void)
{
	return ce_checking;
}

char const *ce_map_family_name(
	void)
{
	return ce_map_cache_version == CE_CACHE_VERSION_RETAIL ? "HaloMD" : "Custom Edition";
}

/* an element of a tag block or the bytes of a tag data the game reads
(tag_groups.c), at an Xbox address: with a Custom Edition map loaded, whose
tags were checked only as far as the port reads them, not read outside its
tag cache (where its tags, resources, models and BSP are) and the room above
it (where its models' converted parts go once the tag cache is full,
ce_resources_allocate: SPV3's levels' first-person weapons and arms), but
from zeroed bytes of their own, and logged; else, as always, the address */
#define CE_TAGS_SCRATCH_LIMIT 0x40000UL
#ifdef HALO_CUSTOM_EDITION
/* (the bounds the consoles' inline TAG_BLOCK_GET_ELEMENT checks: tag_groups.h;
Custom Edition's, as no console maps OpenSauce's larger window) */
typedef char ce_tags_inline_bounds_assert[
	TAG_GROUPS_CE_TAG_CACHE_BASE == CE_IMAGE_TAG_CACHE_BASE && TAG_GROUPS_CE_TAG_CACHE_SIZE == CE_IMAGE_TAG_CACHE_STOCK_SIZE ? 1 : -1];
#endif

void *ce_tags_pointer(
	unsigned long address,
	long size)
{
	extern boolean cache_file_tags_are_ce(void);
	extern boolean pc_menu_owns(unsigned long address, long size);
	/* (the zeroes: most reads are a block's few elements, so 16 KB; a
	longer one, up to CE_TAGS_SCRATCH_LIMIT: each from memory taken the
	first time one comes and kept, which a console spares only then) */
	enum { SMALL_SCRATCH_SIZE = 0x4000 };
	static byte *small_scratch;
	static byte *large_scratch;
	static long misses;
	byte *zeroes;

	/* (the bounds first: they pass for nearly every read; then the menus'
	own tags, added to the map's: menu_tags.c) */
	if (!size || (address >= CE_IMAGE_TAG_CACHE_BASE && size > 0 &&
		ce_range_within(address - CE_IMAGE_TAG_CACHE_BASE, (unsigned long)size,
			CE_IMAGE_TAG_CACHE_SIZE + CE_CONVERSION_ROOM)) ||
		!cache_file_tags_are_ce() || pc_menu_owns(address, size))
	{
		return xbox_pointer(address);
	}
	if (misses < 16)
	{
		misses++;
		error(_error_silent, "Custom Edition map: its tags name %ld bytes at %08lx, outside them (read as zeroes)",
			size, address);
	}
	if (size < 0 || (unsigned long)size > CE_TAGS_SCRATCH_LIMIT)
	{
		error(_error_silent, "Custom Edition map: its tags are damaged; stopping");
		system_exit(-1);
	}
	if ((unsigned long)size <= SMALL_SCRATCH_SIZE)
	{
		if (!small_scratch)
			small_scratch = (byte *)system_malloc(SMALL_SCRATCH_SIZE);
		if (!small_scratch)
		{
			error(_error_silent, "Custom Edition map: no memory for %ld bytes of its tags read as zeroes; stopping", size);
			system_exit(-1);
		}
		zeroes = small_scratch;
	}
	else
	{
		if (!large_scratch)
			large_scratch = (byte *)system_malloc(CE_TAGS_SCRATCH_LIMIT);
		if (!large_scratch)
		{
			error(_error_silent, "Custom Edition map: no memory for %ld bytes of its tags read as zeroes; stopping", size);
			system_exit(-1);
		}
		zeroes = large_scratch;
	}
	memset(zeroes, 0, (size_t)size);
	return zeroes;
}

/* the length of a map's name without its family's suffix (@ce, @md or @pc),
at most 63 */
static int ce_map_file_name_length(
	char const *map_name)
{
	char const *at = strchr(map_name, '@');
	size_t length = at ? (size_t)(at - map_name) : strlen(map_name);

	return (int)(length < 63 ? length : 63);
}

unsigned long ce_map_crc32_add(
	unsigned long crc,
	void const *data,
	unsigned long size)
{
	byte const *at = (byte const *)data;

	/* (zlib's, the port's own: what a call takes is a uInt) */
	while (size)
	{
		unsigned long chunk = size < 0x40000000UL ? size : 0x40000000UL;

		crc = z_crc32(crc, at, (uInt)chunk);
		at += chunk;
		size -= chunk;
	}
	return crc & 0xffffffffUL;
}

boolean ce_map_checked_crc32(
	unsigned long *crc)
{
	*crc = ce_checked_digests.crc32;
	return ce_checked_digests.crc32_known;
}

void ce_map_checked_crc32_forget(
	void)
{
	ce_checked_digests.crc32_known = FALSE;
}

/* a map that passed, logged for its maker where it goes past what Halo CE
itself takes: it loads here all the same, but won't on Halo CE. Log lines
only, nothing refused */
static void ce_map_note_limits(
	HANDLE file,
	char const *map_name,
	unsigned long file_size,
	unsigned short opensauce_flags)
{
	char const *family = ce_map_family_name();
	int name_length = ce_map_file_name_length(map_name);
	char const *base_name = map_name;
	char header_name[CE_HEADER_NAME_SIZE + 1];
	long tag_limit = opensauce_flags ? CE_HALO_CE_OPENSAUCE_MAXIMUM_TAG_COUNT : CE_HALO_CE_MAXIMUM_TAG_COUNT;
	boolean same_name;
	int i;

	if (file_size > CE_HALO_CE_MAXIMUM_FILE_SIZE)
	{
		error(_error_silent, "%s map %.*s: for mappers: it is %lu MiB, over Halo CE's %d MiB, so it won't load there",
			family, name_length, map_name, file_size >> 20, CE_HALO_CE_MAXIMUM_FILE_SIZE >> 20);
	}
	if (ce_checking_tag_count > tag_limit)
	{
		error(_error_silent, "%s map %.*s: for mappers: it has %ld tags, over Halo CE's %ld%s, so it won't load there",
			family, name_length, map_name, ce_checking_tag_count, tag_limit, opensauce_flags ? " (with OpenSauce)" : "");
	}
	/* (the map's name without any folder before it) */
	for (i = 0; i < name_length; i++)
	{
		if (map_name[i] == '/' || map_name[i] == '\\')
			base_name = map_name + i + 1;
	}
	name_length -= (int)(base_name - map_name);
	memset(header_name, 0, sizeof(header_name));
	if (!ce_file_read(file, CE_HEADER_NAME_OFFSET, header_name, CE_HEADER_NAME_SIZE))
		return;
	/* (letter case aside, as Windows names files) */
	same_name = strlen(header_name) == (size_t)name_length;
	for (i = 0; same_name && i < name_length; i++)
	{
		char a = header_name[i], b = base_name[i];

		same_name = (a >= 'A' && a <= 'Z' ? a - 'A' + 'a' : a) == (b >= 'A' && b <= 'Z' ? b - 'A' + 'a' : b);
	}
	if (!same_name)
	{
		error(_error_silent, "%s map %.*s: for mappers: its header names it %s; Halo CE won't load it unless its "
			"file is named the same", family, name_length, base_name, header_name);
	}
}

/* a Custom Edition map, its header read and verified (cache_files_windows.c),
checked as above before it is opened: FALSE, with the reason logged and shown,
if it is refused */
#ifdef HALO_HALO2
static boolean ce_map_check_one(
#else
boolean ce_map_check(
#endif
	HANDLE file,
	char const *map_name,
	long file_length,
	long tag_data_offset,
	long tag_data_size)
{
	unsigned long file_size_high = 0;
	unsigned long file_size = GetFileSize(file, &file_size_high);
	unsigned long started = system_milliseconds();
	boolean valid;
	char const *family = ce_map_family_name();
	unsigned short opensauce_flags = 0;
	short online = _map_kind_online_allowed;

	ce_retry = FALSE;
	ce_refusal[0] = 0;
	ce_explanation[0] = 0;
	ce_message[0] = 0;
	ce_checking = TRUE;
	/* (the tag cache's size is this map's while it is checked, and its mod
	data set the one asked for: opensauce_map.c's hooks) */
	map_kind_check_started(map_name);
	ce_checking_bsp_count = 0;
	ce_checking_tag_count = 0;
	memset(&ce_checking_digests, 0, sizeof(ce_checking_digests));
	/* (an OpenSauce map's survey, logged before the checks: nothing for
	other maps outside SPV3 mode) */
	if (file_size != INVALID_FILE_SIZE && !file_size_high && !CE_KEEPING())
		ce_survey(file, map_name, file_size, (unsigned long)tag_data_offset, (unsigned long)tag_data_size);
	if (file_size == INVALID_FILE_SIZE || file_size_high || file_size > CE_MAXIMUM_FILE_SIZE)
		valid = ce_refuse("its size could not be read, or is over 2 GB");
	else if (file_length < CE_HEADER_SIZE || (unsigned long)file_length > file_size)
		valid = ce_refuse("it is cut short: its header says %ld bytes, the file has %lu", file_length, file_size);
	else if (ce_needs_opensauce(file, map_name, &opensauce_flags))
	{
		ce_refusal_explain("It needs OpenSauce.");
		valid = ce_refuse("it needs OpenSauce (its OpenSauce header asks for memory upgrades or mod data)");
	}
	else if (opensauce_flags &&
		(online = map_kind_online_rule(map_name, opensauce_flags, ce_map_multiplayer(file))) != _map_kind_online_allowed)
	{
		/* (an OpenSauce map only this game reads, in an online game: its
		multiplayer maps in a game of Chupathingy machines with the host's
		file alone, its campaigns offline, opensauce_maps.c) */
		if (online == _map_kind_online_wait)
		{
			/* (the host's map not known yet: asked again, nothing said) */
			ce_retry = TRUE;
			valid = ce_refuse("it is an OpenSauce map, and the host's file of it is not known yet");
		}
		else if (online == _map_kind_online_needs_host_file)
		{
			ce_refusal_explain("You need this exact version of %.*s.", ce_map_file_name_length(map_name), map_name);
			valid = ce_refuse("it is an OpenSauce map, and this file is not the host's");
		}
		else
		{
			ce_refusal_explain("OpenSauce maps play offline for now.");
			valid = ce_refuse("it is an OpenSauce map, and this is an online game: they play offline for now");
		}
	}
	else
		valid = ce_map_check_tags(file, file_size, (unsigned long)tag_data_offset, (unsigned long)tag_data_size);
	ce_checking = FALSE;
	/* (as a refused map's: the mod data set opened stays the open map's) */
	map_kind_check_done(CE_KEEPING() ? FALSE : valid);
	if (!valid && ce_retry)
		ce_message[0] = 0;
	else if (!valid)
	{
		error(_error_silent, "%s map %s refused: %s", family, map_name, ce_refusal);
		if (!CE_KEEPING())
		{
			map_kind_checked(map_name, ce_refusal);
			console_warning("%s map %s refused: %s", family, map_name, ce_refusal);
		}
		/* (the game shows it in place of the damaged disc error:
		cache_files_windows.c) */
		if (ce_explanation[0])
		{
			snprintf(ce_message, sizeof(ce_message), "%.*s can't be played. %s",
				ce_map_file_name_length(map_name), map_name, ce_explanation);
		}
		else
		{
			snprintf(ce_message, sizeof(ce_message), "%.*s can't be played. It is damaged or unsupported.",
				ce_map_file_name_length(map_name), map_name);
		}
	}
	else
	{
		/* (the map that passed is the one opened: cache_files_windows.c) */
		memcpy(ce_checked_bsps, ce_checking_bsps, sizeof(ce_checked_bsps));
		ce_checked_bsp_count = ce_checking_bsp_count;
		ce_checked_digests = ce_checking_digests;
		ce_checked_stale = FALSE;
		error(_error_silent, "%s map %s: checked (%lu ms)", family, map_name, system_milliseconds() - started);
		if (!CE_KEEPING())
		{
			ce_map_note_limits(file, map_name, file_size, opensauce_flags);
			map_kind_checked(map_name, NULL);
		}
	}
	return valid;
}

#ifdef HALO_HALO2
/* (one check at a time: ce_map_tags_read's on the kit's builder thread
shares the check's state) */
boolean ce_map_check(
	HANDLE file,
	char const *map_name,
	long file_length,
	long tag_data_offset,
	long tag_data_size)
{
	boolean valid;

	pthread_mutex_lock(&ce_check_lock);
	valid = ce_map_check_one(file, map_name, file_length, tag_data_offset, tag_data_size);
	pthread_mutex_unlock(&ce_check_lock);
	return valid;
}

void ce_map_tags_free(
	struct ce_map_tags *tags)
{
	if (tags->data)
		free(tags->data);
	tags->data = NULL;
	tags->size = 0;
}

int ce_map_tags_read(
	char const *path,
	char const *map_name,
	struct ce_map_tags *tags)
{
	/* (the state the game's last check left, for the map it opens: put
	back as it was after this one) */
	static struct ce_bsp_reference saved_bsps[CE_MAXIMUM_BSPS];
	static struct ce_map_digests saved_digests;
	long saved_bsp_count;
	boolean saved_stale;
	char saved_refusal[sizeof(ce_refusal)], saved_explanation[sizeof(ce_explanation)], saved_message[sizeof(ce_message)];
	boolean saved_retry;
	long saved_version;
	byte bytes[CE_HEADER_SIZE];
	struct content_map_info info;
	unsigned long file_size, file_size_high = 0, bytes_read = 0;
	long file_length, tag_data_offset, tag_data_size;
	HANDLE file;
	boolean valid;

	memset(tags, 0, sizeof(*tags));
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
	{
		snprintf(tags->reason, sizeof(tags->reason), "it cannot be read");
		return 0;
	}
	file_size = GetFileSize(file, &file_size_high);
	if (file_size == INVALID_FILE_SIZE || file_size_high || !ReadFile(file, bytes, sizeof(bytes), &bytes_read, NULL) ||
		bytes_read != sizeof(bytes) || !content_map_probe(bytes, sizeof(bytes), &info) || info.footer != 1 ||
		info.compressed || info.family != CONTENT_MAP_FAMILY_CUSTOM_EDITION)
	{
		CloseHandle(file);
		snprintf(tags->reason, sizeof(tags->reason), "it is not a Custom Edition map");
		return 0;
	}
	/* (its length and tag data as the game reads them before it checks a
	map: cache_files_windows.c) */
	file_length = (long)info.file_length;
	if (!file_length && file_size <= 0x7fffffff)
		file_length = (long)file_size;
	file_length = ce_map_header_file_length((long)info.version, file_length, (long)info.tag_data_offset,
		(long)info.tag_data_size, file_size);
	tag_data_offset = (long)info.tag_data_offset;
	tag_data_size = ce_map_header_tag_data_size((long)info.version, file_length, tag_data_offset,
		(long)info.tag_data_size);
	tags->file_size = file_size;
	memcpy(&tags->header_checksum, bytes + CE_HEADER_CHECKSUM_OFFSET, sizeof(tags->header_checksum));
	memcpy(tags->name, bytes + CE_HEADER_NAME_OFFSET, sizeof(tags->name) - 1);

	pthread_mutex_lock(&ce_check_lock);
	memcpy(saved_bsps, ce_checked_bsps, sizeof(saved_bsps));
	saved_bsp_count = ce_checked_bsp_count;
	saved_digests = ce_checked_digests;
	saved_stale = ce_checked_stale;
	memcpy(saved_refusal, ce_refusal, sizeof(saved_refusal));
	memcpy(saved_explanation, ce_explanation, sizeof(saved_explanation));
	memcpy(saved_message, ce_message, sizeof(saved_message));
	saved_retry = ce_retry;
	saved_version = ce_map_cache_version;

	ce_map_cache_version = CE_CACHE_VERSION_CUSTOM_EDITION;
	ce_kept_tags = tags;
	valid = ce_map_check_one(file, map_name, file_length, tag_data_offset, tag_data_size);
	ce_kept_tags = NULL;
	if (!valid)
		snprintf(tags->reason, sizeof(tags->reason), "%s", ce_refusal[0] ? ce_refusal : "it was refused");
	else if (!tags->data)
	{
		valid = FALSE;
		snprintf(tags->reason, sizeof(tags->reason), "its checked tags were not kept");
	}

	memcpy(ce_checked_bsps, saved_bsps, sizeof(saved_bsps));
	ce_checked_bsp_count = saved_bsp_count;
	ce_checked_digests = saved_digests;
	ce_checked_stale = saved_stale;
	memcpy(ce_refusal, saved_refusal, sizeof(saved_refusal));
	memcpy(ce_explanation, saved_explanation, sizeof(saved_explanation));
	memcpy(ce_message, saved_message, sizeof(saved_message));
	ce_retry = saved_retry;
	ce_map_cache_version = saved_version;
	pthread_mutex_unlock(&ce_check_lock);
	CloseHandle(file);
	if (!valid)
		ce_map_tags_free(tags);
	return valid ? 1 : 0;
}
#endif

/* a Custom Edition map's tags as they loaded (cache_files.c), after their
conversions, which write in place: what the game reads of them trusting the
checks above, checked again where it now is (the tag cache and the room
above it), so that no block a conversion wrote over can have moved any of
it: each tag's name and data, the scenario and its scripts, the weapons'
magazines and triggers, the animation graphs. FALSE, logged and shown as a
refusal is, if any of it has moved */
boolean ce_map_check_loaded(
	void *tag_instances,
	long tag_count,
	unsigned long scenario_tag_index,
	char const *map_name)
{
	struct ce_image image;
	struct ce_tag_instance const *scenario_instance;
	byte *scenario;
	long index;
	boolean valid = TRUE;

	ce_refusal[0] = 0;
	ce_explanation[0] = 0;
	ce_message[0] = 0;
	image.data = xbox_pointer(CE_IMAGE_TAG_CACHE_BASE);
	image.base = CE_IMAGE_TAG_CACHE_BASE;
	image.size = CE_IMAGE_TAG_CACHE_SIZE + CE_CONVERSION_ROOM;
	for (index = 0; valid && index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		char const *name = ce_image_pointer(&image, instance->name, 1);

		if ((instance->tag_index & 0xffff) != (unsigned long)index || !name ||
			!memchr(name, 0, MIN(image.base + image.size - instance->name, (unsigned long)CE_MAXIMUM_TAG_NAME_LENGTH)))
		{
			valid = ce_refuse("tag %ld's handle or name moved as it loaded", index);
		}
		/* (a structure BSP's is placed as it loads: cache_files.c) */
		else if (instance->group_tag == CE_BSP_GROUP ? instance->base_address != 0 :
			!ce_image_pointer(&image, instance->base_address, 4))
		{
			valid = ce_refuse("%s moved out of the tags as it loaded", name);
		}
	}
	if (valid)
	{
		scenario_instance = ce_tag_instance_get(tag_instances, tag_count, scenario_tag_index);
		scenario = scenario_instance && scenario_instance->group_tag == CE_SCENARIO_GROUP ?
			ce_image_pointer(&image, scenario_instance->base_address, CE_SCENARIO_BSPS_OFFSET + 0xc) : NULL;
		if (!scenario)
			valid = ce_refuse("its scenario moved as it loaded");
		else
		{
			valid = ce_scripts_check(&image, scenario) && ce_weapons_check(&image, tag_instances, tag_count) &&
				ce_animations_check(&image, tag_instances, tag_count);
		}
	}
	if (!valid)
	{
		char const *family = ce_map_family_name();

		error(_error_silent, "%s map %s refused as it loaded: %s", family, map_name, ce_refusal);
		console_warning("%s map %s refused as it loaded: %s", family, map_name, ce_refusal);
		snprintf(ce_message, sizeof(ce_message), "The %s map %.*s can't be played. It is damaged or unsupported.",
			family, ce_map_file_name_length(map_name), map_name);
	}
	return valid;
}

/* whether a structure BSP's reference (the scenario's, as a BSP loads:
cache_files.c) is one the map open was checked with, unchanged: its place
in the file, its size, where it loads and its tag */
boolean ce_map_bsp_reference_checked(
	void const *reference)
{
	struct ce_bsp_reference loading;
	long index;

	memcpy(&loading, reference, sizeof(loading));
	for (index = 0; index < ce_checked_bsp_count; index++)
	{
		struct ce_bsp_reference const *checked = &ce_checked_bsps[index];

		if (loading.file_offset == checked->file_offset && loading.file_size == checked->file_size &&
			loading.base_address == checked->base_address && loading.tag_index == checked->tag_index)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------- what the load reads, against what was checked */

/* (the first of a load's reads that is not what was checked: logged and
shown as a refusal is, the load stopped, the map checked again when it is
next opened) */
static boolean ce_map_loaded_changed(
	char const *what)
{
	char const *family = ce_map_family_name();

	if (!ce_load_changed)
	{
		error(_error_silent, "%s map refused as it loaded: %s changed since the map was checked", family, what);
		console_warning("%s map refused as it loaded: %s changed since the map was checked", family, what);
	}
	ce_load_changed = TRUE;
	ce_checked_stale = TRUE;
	return FALSE;
}

static boolean ce_map_loaded_matches(
	void const *data,
	unsigned long size,
	byte const checked[CE_DIGEST_SIZE],
	char const *what)
{
	byte digest[CE_DIGEST_SIZE];

	ce_digest(data, size, digest);
	return memcmp(digest, checked, CE_DIGEST_SIZE) ? ce_map_loaded_changed(what) : TRUE;
}

unsigned long ce_map_checked_tags_tail(
	void)
{
	return ce_checked_digests.tags_tail;
}

unsigned long ce_map_checked_spare_room(
	void)
{
	return ce_checked_digests.spare_room;
}

long ce_map_header_tag_data_size(
	long version,
	long file_length,
	long tag_data_offset,
	long tag_data_size)
{
	if (version == CE_CACHE_VERSION_RETAIL && tag_data_size == file_length && tag_data_offset >= CE_HEADER_SIZE &&
		tag_data_offset < file_length)
	{
		return file_length - tag_data_offset;
	}
	return tag_data_size;
}

long ce_map_header_file_length(
	long version,
	long file_length,
	long tag_data_offset,
	long tag_data_size,
	unsigned long file_size)
{
	long size = ce_map_header_tag_data_size(version, file_length, tag_data_offset, tag_data_size);

	/* (a length of the header's own at least, its tag data past that length
	and within the file: Halo PC's engine never checked a map's length
	against where its tag data ends, only that it was no more than its
	largest, and read the tag data from the file, cache_files.c) */
	if (file_length >= CE_HEADER_SIZE && file_size <= 0x7fffffff && (unsigned long)file_length < file_size &&
		tag_data_offset >= CE_HEADER_SIZE && size > 0 && (unsigned long)size <= file_size &&
		tag_data_offset > file_length - size && (unsigned long)tag_data_offset <= file_size - (unsigned long)size)
	{
		return (long)file_size;
	}
	return file_length;
}

boolean ce_map_loaded_tags_unchanged(
	void const *tag_data,
	unsigned long size)
{
	ce_load_changed = FALSE;
	if (!CE_MAP_HASHED)
		return TRUE;
	return ce_map_loaded_matches(tag_data, size, ce_checked_digests.tags, "its tag data");
}

void ce_resources_digest(
	byte const digest[CE_DIGEST_SIZE])
{
	memcpy(ce_checking_digests.resources, digest, CE_DIGEST_SIZE);
}

boolean ce_map_loaded_resources_unchanged(
	byte const digest[CE_DIGEST_SIZE])
{
	/* (none: they could not all be copied in, as they were when it was
	checked) */
	if (ce_load_changed)
		return FALSE;
	if (!digest)
		return ce_map_loaded_changed("a resource map's tags");
	if (!CE_MAP_HASHED)
		return TRUE;
	return memcmp(digest, ce_checked_digests.resources, CE_DIGEST_SIZE) ?
		ce_map_loaded_changed("a resource map's tags") : TRUE;
}

boolean ce_map_loaded_model_data_unchanged(
	byte const digest[CE_DIGEST_SIZE])
{
	if (ce_load_changed)
		return FALSE;
	if (!CE_MAP_HASHED)
		return TRUE;
	return memcmp(digest, ce_checked_digests.model_data, CE_DIGEST_SIZE) ? ce_map_loaded_changed("its model data") :
		TRUE;
}

boolean ce_map_loaded_bsp_unchanged(
	void const *reference,
	void const *bsp,
	unsigned long size)
{
	struct ce_bsp_reference loading;
	long index;

	memcpy(&loading, reference, sizeof(loading));
	for (index = 0; index < ce_checked_bsp_count; index++)
	{
		struct ce_bsp_reference const *checked = &ce_checked_bsps[index];

		if (loading.file_offset == checked->file_offset && loading.file_size == checked->file_size &&
			loading.base_address == checked->base_address && loading.tag_index == checked->tag_index &&
			size == checked->file_size)
		{
			/* (a BSP loads again and again as a game goes on: the map is
			refused from its next load, not stopped now) */
			ce_load_changed = FALSE;
			if (!CE_MAP_HASHED)
				return TRUE;
			return ce_map_loaded_matches(bsp, size, ce_checked_digests.bsps[index], "a structure BSP");
		}
	}
	return FALSE;
}

boolean ce_map_loaded_unchanged(
	void)
{
	return !ce_load_changed;
}

boolean ce_map_check_stale(
	void)
{
	return ce_checked_stale;
}

#endif
