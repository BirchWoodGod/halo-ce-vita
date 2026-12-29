/*
CE_MAP_CHECKS.H

What a Custom Edition map's data is read through while it is checked or
converted (ce_map_checks.c): an image of the map's tag cache, or of one of its
structure BSPs, and the reason a map is refused.
*/

#ifndef __CE_MAP_CHECKS_H
#define __CE_MAP_CHECKS_H
#pragma once

#ifdef HALO_CUSTOM_EDITION

#include <string.h>

/* ---------- constants */

enum
{
#ifndef HALO_CONSOLE_CE_MOVED_TAG_CACHE
	/* (cache_files.c's: where a Custom Edition map's tags are) */
	CE_IMAGE_TAG_CACHE_BASE = 0x40440000,
#endif
	CE_TAG_INSTANCE_SIZE = 0x20,
	/* the most one allocation of the port's converted models and level takes
	(ce_resources_allocate): a strip of a part's most triangles (ce_models.c),
	aligned */
	CE_LARGEST_CONVERSION_ALLOCATION = 0x20000,
	/* a SHA-256 (what a map was checked from: ce_map_loaded_*) */
	CE_DIGEST_SIZE = 32,
};

/* (and its size: Custom Edition's, or a mode's for the map being checked or
loaded, OpenSauce's for a map read with its memory upgrades:
map_kind_tag_cache_size, port/linux/game/opensauce_maps.c) */
#include "map_kind.h"
#include "content_map_header.h"
#ifdef HALO_CONSOLE_CE_MOVED_TAG_CACHE
/* a console that cannot have the map's tags where the map links them (the
Vita: no memory at an address of its choosing) moves them into the Xbox tag
cache as it reads them, with their structure BSPs (the port's
platform_ce_tags_read and platform_ce_bsp_read, called before anything here
or in cache_files.c reads what was read): the tag cache is the Xbox's then,
at its address and of its size (halo_port_features.h). The map is checked in
the tag cache itself, its tags and each BSP where they load
(ce_moved_maps.inc, at ce_bsp.c's end) */
#define CE_IMAGE_TAG_CACHE_BASE 0x803A6000UL
#define CE_IMAGE_TAG_CACHE_STOCK_SIZE 0x01600000UL
#define CE_IMAGE_TAG_CACHE_IN_PLACE ((byte *)xbox_pointer(CE_IMAGE_TAG_CACHE_BASE))
#define CE_BSP_CHECK_MEMORY(reference) ((byte *)xbox_pointer((reference).base_address))
#define CE_BSP_CHECK_MEMORY_FREE(memory) ((void)(memory))
#define CE_MOVED_ONLY(...) __VA_ARGS__
boolean platform_ce_tags_read(void *tags, unsigned long size);
boolean platform_ce_bsp_read(void *bsp, unsigned long size, unsigned long base_address);
struct ce_image;
boolean ce_map_tags_moved(void *tags, unsigned long size);
boolean ce_map_bsp_moved(struct ce_image const *bsp, unsigned long file_size, long index);
#else
#define CE_IMAGE_TAG_CACHE_STOCK_SIZE 0x01700000UL
#define CE_IMAGE_TAG_CACHE_IN_PLACE ((byte *)CE_IMAGE_TAG_CACHE_BASE)
#define CE_BSP_CHECK_MEMORY(reference) malloc((reference).file_size)
#define CE_BSP_CHECK_MEMORY_FREE(memory) free(memory)
#define CE_MOVED_ONLY(...)
#endif
#ifdef HALO_CE_MCC_MAPS
/* an MCC Halo CE map's structure BSP keeps its uncompressed vertices in a
block of the file of their own (ce_moved_maps.inc): its header's second word
is the block's bytes, not a count of Xbox vertex buffers, and its materials'
vertices are found in the block */
#define CE_MCC_ONLY(...) __VA_ARGS__
#define CE_BSP_HEADER_VERTEX_BYTES(word) 0
#define CE_BSP_LOADED_VERTICES(material) (ce_bsp_mcc_material_loaded(material) ? ce_bsp_mcc_vertices : ce_loaded_bsp_pointer)
#define CE_BSP_LOADED_LIGHTMAP_VERTICES(after) ce_bsp_mcc_lightmap_vertices(after)
boolean ce_bsp_mcc_material_check(unsigned long block_size, void const *material, unsigned long *data_size);
boolean ce_bsp_mcc_material_loaded(void const *material);
void *ce_bsp_mcc_vertices(unsigned long address, unsigned long size);
byte *ce_bsp_mcc_lightmap_vertices(byte *after);
void ce_bsp_vertex_block_end(void);
void *ce_loaded_bsp_pointer(unsigned long address, unsigned long size);
#else
#define CE_MCC_ONLY(...)
#define CE_BSP_HEADER_VERTEX_BYTES(word) (word)
#define CE_BSP_LOADED_VERTICES(material) ce_loaded_bsp_pointer
#define CE_BSP_LOADED_LIGHTMAP_VERTICES(after) (after)
#endif
#define CE_IMAGE_TAG_CACHE_SIZE (map_kind_tag_cache_size(CE_IMAGE_TAG_CACHE_STOCK_SIZE))

/* the room above the tag cache for the port's converted models and level
(port/linux/src/platform.h): its size, 0 if it is not mapped, and always 0
on a console or with the console's limits */
#include "halo_port_limits.h"
#if defined(HALO_PORT_CONSOLE_LIMITS) || defined(HALO_CONSOLE_LIMITS)
#define CE_CONVERSION_ROOM 0UL
#else
extern unsigned int platform_ce_conversion_room;
#define CE_CONVERSION_ROOM ((unsigned long)platform_ce_conversion_room)
#endif

/* ---------- structures */

/* (cache_files.c's) */
struct ce_tag_instance
{
	unsigned long group_tag;
	unsigned long parent_group_tags[2];
	unsigned long tag_index;
	unsigned long name;
	unsigned long base_address;
	unsigned long indexed;
	unsigned long unused;
};

/* bytes standing for the Xbox addresses [base, base + size): the map's tag
cache itself, or a copy of it (or of a BSP) being checked */
struct ce_image
{
	byte *data;
	unsigned long base;
	unsigned long size;
};

/* ---------- inline code */

/* a tag's field, of any alignment */
static inline unsigned long ce_read_long(
	byte const *at)
{
	unsigned long value;

	memcpy(&value, at, sizeof(value));
	return value;
}

static inline void ce_write_long(
	byte *at,
	unsigned long value)
{
	memcpy(at, &value, sizeof(value));
}

static inline short ce_read_short(
	byte const *at)
{
	short value;

	memcpy(&value, at, sizeof(value));
	return value;
}

static inline void ce_write_short(
	byte *at,
	short value)
{
	memcpy(at, &value, sizeof(value));
}

/* ---------- prototypes */

/* whether [offset, offset + size) lies within [0, limit), without overflow */
boolean ce_range_within(unsigned long offset, unsigned long size, unsigned long limit);

/* the bytes at address, if all size of them are in the image; else NULL */
void *ce_image_pointer(struct ce_image const *image, unsigned long address, unsigned long size);

/* a tag block (count, address) in the image at field: its elements, each
element_size bytes, all in the image, and no more than maximum_count of them;
FALSE (refused, naming what) if not. An empty block has no elements (NULL) */
boolean ce_image_block(struct ce_image const *image, void const *field, unsigned long element_size,
	unsigned long maximum_count, char const *what, long *count, byte **elements);

/* a tag data (size, flags, file offset, address) in the image at field: its
bytes, all in the image (NULL, and *size 0, if it is empty); FALSE (refused)
if not */
boolean ce_image_data(struct ce_image const *image, void const *field, char const *what, unsigned long *size,
	byte **data);

/* a tag instance's name, for messages */
char const *ce_image_tag_name(struct ce_image const *image, void const *instance);

/* the bytes at address where the loaded map's tags are (its own and its
resource maps' copied in after them: ce_loaded_tags_end), or in a block of
tag data the conversions placed elsewhere (ce_loaded_tags_add), if all size
of them are there; else NULL. What the conversions read through when a map
loads: its tags were checked, but one conversion's write may land on
another's field, and an address read after it is not trusted. Nothing else
in the tag cache or above it (a BSP, the conversions' vertices and strips)
is a tag's */
void *ce_loaded_pointer(unsigned long address, unsigned long size);

/* the same in the tag cache from the loaded map's lowest BSP up, where its
BSPs are (a 64 MB console's BSPs' window, with no memory below it) */
void *ce_loaded_bsp_pointer(unsigned long address, unsigned long size);

/* where the loaded map's tags end (ce_resources.c, as they load; 0 once
they unload: then no address is one of them), and a block of tag data a
conversion placed past them (ce_hud.c's button icons) */
void ce_loaded_tags_end(unsigned long end);

/* the lowest of the loaded map's BSPs (cache_files.c, as its tags load; 0
once they unload), which ce_loaded_bsp_pointer reads from */
void ce_loaded_bsps_low(unsigned long bsp_low);
void ce_loaded_tags_add(unsigned long address, unsigned long size);

/* a loaded map's tag instance's name, for messages ("<unnamed>" if it is
not one in its tag cache) */
char const *ce_loaded_tag_name(void const *instance);

/* the tag header and tag index (instances, tag_count of them) of the map
being checked or loaded, which no conversion writes over: from begin to
end, ce_tags_writable says whether a write lands on neither. The checks
(ce_map_checks.c) and each conversion at load (cache_files.c's) begin and
end it, so that a repair made when a map is checked is made, or passed over,
as it is when it loads */
void ce_tags_guard_begin(void const *tags, void const *instances, long tag_count);
void ce_tags_guard_end(void);
/* the same, for the loaded map's tag cache */
void ce_tags_guard_begin_loaded(void const *instances, long tag_count);

/* whether size bytes at field (a tag's, in the image or tag cache) lie off
the tag header and tag index while they are guarded (always, if they are
not); if not, the first is logged (ce_contained) */
boolean ce_tags_writable(void const *field, unsigned long size);

/* what a conversion passed over, a map's data outside its tags or over its
tag index: logged as the map loads (not as it is checked), the first only
for each conversion (ce_tags_guard_begin) */
void ce_contained(char const *format, ...);

/* the map being checked refused: the first reason given is kept (and
logged by ce_map_check); returns FALSE */
boolean ce_refuse(char const *format, ...);

/* the reason for the refusal that follows (called before ce_refuse), in a
player's words; only the first, and only before a refusal, is kept */
void ce_refusal_explain(char const *format, ...);

/* the same, for a map with no room in the tag cache: on a 64 MB console,
whose tag cache is the Xbox's, that it needs more memory */
void ce_refusal_explain_room(void);

/* more bytes of the room the conversions take, added to *bytes as a map is
checked: FALSE (refused, naming what) once that is more than the tag cache
and the room above it hold, which no map that fits needs. So the count
cannot wrap around (a block counted over and over, shared by many models or
lightmaps), and a check of such a map stops at once */
boolean ce_room_add(unsigned long *bytes, unsigned long more, char const *what);

/* the message for a player about the map ce_map_check refused last ("" if
it was accepted): the map, and the reason when ce_refusal_explain gave one */
char const *ce_map_refusal_message(void);

/* whether the map ce_map_check refused last is to be asked about again, its
refusal not kept: an OpenSauce map joined from a host whose file of it is
not known yet (map_kind.h, _map_kind_online_wait) */
boolean ce_map_refusal_retry(void);

/* whether a map is being checked (ce_map_check) rather than loaded */
boolean ce_map_checking(void);

/* a map's tags as they loaded, after their conversions (cache_files.c): what
the game reads of them trusting the checks checked again where it now is;
FALSE (logged and shown) if any of it has moved */
boolean ce_map_check_loaded(void *tag_instances, long tag_count, unsigned long scenario_tag_index,
	char const *map_name);

/* whether a structure BSP's reference (32 bytes, the scenario's) is one the
map open was checked with, unchanged: a BSP loads only from one */
boolean ce_map_bsp_reference_checked(void const *reference);

/* whether a map is hashed as it is checked, and again as it loads, to
compare the two (ce_map_loaded_*): not on the original Xbox, whose processor
has no SHA instructions, so the hashes would add seconds to each check and
each load. Its maps are still checked as they are opened, and nothing
there reads a hash */
#ifdef HALO_XBOX_CONSOLE
#define CE_MAP_HASHED 0
#else
#define CE_MAP_HASHED 1
#endif

/* what a map's load reads, against what was read as it was checked (the
bytes hashed: ce_map_checks.c; not on the original Xbox,
CE_MAP_HASHED, where only a resource map that can't be copied in, or a
BSP not checked, is refused). Each FALSE, logged, if they are not the
same, and the map is then checked again when it is next opened
(ce_map_check_stale): its tag data as read (which begins each load), its
tags with the resource maps' copied in (ce_resources.c: the hash of what
copying them in wrote, ce_resources_place; NULL if they could not all be
copied in), its model data's hash
(ce_model_data_digest), and a structure BSP as
read (32 bytes of its reference, then its bytes; a BSP not checked is
FALSE). Whether the load under way has found nothing changed */
boolean ce_map_loaded_tags_unchanged(void const *tag_data, unsigned long size);
/* the bytes of zeroes the map open was checked with after its tag data, as
its last tag's (a HaloMD map's that begins where its tag data ends,
ce_map_checks.c's ce_tags_tail), or 0: the load puts the same there, and
its resource maps' tags after them */
unsigned long ce_map_checked_tags_tail(void);
/* the bytes of the tag cache the map open was checked to leave free after
its tags, past what its models and structure BSPs' buffers take
(ce_resources_allocate_tags may give the tag validator that many) */
unsigned long ce_map_checked_spare_room(void);
/* a cache file's tag data size as its header gives it, or, a HaloMD map's
(version 7) whose header gives the file's length there, as some HaloMD tool
wrote it (greatwall_1, za_1), the rest of the file after its tag data's
offset, which Halo PC's loader read */
long ce_map_header_tag_data_size(long version, long file_length, long tag_data_offset, long tag_data_size);
/* a cache file's length as its header gives it, or, a Halo PC or HaloMD
map's whose header gives a length short of where its tag data ends within
the file (a mod tool grew The Homuculus's a10 without setting it again), the
file's own, which Halo PC's engine loaded it by */
long ce_map_header_file_length(long version, long file_length, long tag_data_offset, long tag_data_size,
	unsigned long file_size);
boolean ce_map_loaded_resources_unchanged(byte const digest[CE_DIGEST_SIZE]);
boolean ce_map_loaded_model_data_unchanged(byte const digest[CE_DIGEST_SIZE]);
boolean ce_map_loaded_bsp_unchanged(void const *reference, void const *bsp, unsigned long size);
boolean ce_map_loaded_unchanged(void);

/* what copying the map being checked's resource maps' tags in wrote,
hashed (ce_resources.c) */
void ce_resources_digest(byte const digest[CE_DIGEST_SIZE]);

/* A map's checksum as Halo PC computes it: the CRC-32 of its structure BSPs
(in the scenario's order), its model data and its tag data, as the map
file holds them (c20's map checksum; Invader's calculate_map_crc and MEK's
map_crc32_calculator.py, GPL-3.0, describe the same rule). The header's
own value is whatever the tool that wrote the map put there, and map tools
can set it to anything. ce_map_crc32_add adds size bytes to a CRC begun at
0 (zlib's crc32 rule: the result of each call is the CRC-32 of everything
added so far; zlib's own, the port's copy). ce_map_checked_crc32 gives the computed one of the map open in the form
Halo's tools write it in the header (the CRC-32 without its final
inversion: zlib's, every bit flipped), FALSE when it was not computed (the
original Xbox, CE_MAP_HASHED) */
unsigned long ce_map_crc32_add(unsigned long crc, void const *data, unsigned long size);
boolean ce_map_checked_crc32(unsigned long *crc);
/* (a map opened unchecked, on a 64 MB console: cache_files_windows.c) the
map open's checksum not known, rather than the last checked map's */
void ce_map_checked_crc32_forget(void);

/* whether the map open changed since it was checked (a load found so): it
is opened, and checked, again (cache_files_windows.c) */
boolean ce_map_check_stale(void);

/* the cache version of the map being checked or loaded (ce_map_checks.c):
Custom Edition's (609), or Halo PC retail's (7: HaloMD's maps, played as
<name>@md, whose bitmaps' pixels and sounds' samples are at offsets in Halo
PC's own resource maps, found in Custom Edition's by their tags' paths:
ce_resources.c) */
enum
{
	CE_CACHE_VERSION_CUSTOM_EDITION = CONTENT_MAP_VERSION_CUSTOM_EDITION,
	CE_CACHE_VERSION_RETAIL = CONTENT_MAP_VERSION_HALO_PC,
};
extern long ce_map_cache_version;

/* the family of the map being checked or loaded, for messages: "Custom
Edition" or "HaloMD" */
char const *ce_map_family_name(void);

/* ---------- a map's model data */

/* A map's model data block: its vertices (vertex_data_size bytes), then its
triangle strips. Held whole in memory (whole). On a console
(HALO_CONSOLE_CE_MODEL_DATA_WINDOWS) it is read whole if there is room for
it, else through two windows, one over the vertices and one over the
strips, each moved to a part's as the parts are checked and made: the Halo
2 maps' are 11 to 14 MB, more than a 128 MB console has free while it checks
one (ce_models.c) */
enum
{
	CE_MODEL_DATA_WINDOW_SIZE = 0x20000,
};

struct ce_model_data
{
	byte const *whole;
	unsigned long size;
	unsigned long vertex_data_size;
	/* (a window's read: TRUE if all size bytes at offset were read) */
	boolean (*read)(void *context, unsigned long offset, void *buffer, unsigned long size);
	void *context;
	byte *held;
	byte *windows;
	unsigned long window_offsets[2];
	unsigned long window_sizes[2];
};

/* the size bytes at offset of the model data, at most
CE_MODEL_DATA_WINDOW_SIZE of them and all within it (the caller checked
that); NULL if they could not be read */
byte const *ce_model_data_at(struct ce_model_data *data, unsigned long offset, unsigned long size);

/* the model data read whole, or else its windows' memory taken (FALSE: there
is no memory even for those), and given back; nothing for model data already
held whole */
boolean ce_model_data_begin(struct ce_model_data *data);
void ce_model_data_end(struct ce_model_data *data);

/* the model data's SHA-256: of it whole, or read through its first window
(begun: ce_model_data_begin), which is then moved on; FALSE if it could
not all be read. With crc, the bytes are also added to *crc
(ce_map_crc32_add) */
boolean ce_model_data_digest(struct ce_model_data *data, byte digest[CE_DIGEST_SIZE], unsigned long *crc);

#endif

#endif
