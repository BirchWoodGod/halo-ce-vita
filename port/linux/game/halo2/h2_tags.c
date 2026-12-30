/*
H2_TAGS.C

Halo 2's tags where they lie (h2_tags.h).

As Halo 2's engine reads its maps (Kirk's Halo 2 decomp, kirklandsig/
halo2-decompiled, commit f0ed32ff): cache_files_load_map
(map_tags_and_load_progress.cpp) reads the tag index to the base of the tag
memory and the tag data to its top, with no fixup and no byte swap, and a
tag is its index entry's address (cache_tag_instance_get,
cache_tag_instances.cpp: the datum's low 16 bits the slot, the whole datum
checked against the entry's; cache_tag_get_in_group: the group or either
parent). cache_files_load_structure_bsp reads a structure BSP to its own
address between them and points its structure and lightmap tags into it;
structure_change (scenario_structure_change.cpp) loads one at a time. A
block and a reference are 8 bytes each (tag_links.h s_tag_array,
s_tag_reference). Here the Xbox's file is mapped instead of read, and each
address is turned into a place in the file by its span: the index's (from
the base), the tag data's, the loaded BSP's.

MCC's maps keep the Xbox's 32-bit layout (8-byte blocks and references,
little-endian), deflated in chunks: the header (0x380 bytes) as it is, then
chunks of 0x40000 inflated bytes listed (compressed size, offset) by the
table at +0x310 (its count at +0x314), each a 2-byte zlib header and a raw
deflate stream (a chunk stored as it is has its size negative). Inflated,
the index is at +0x10 (its words offsets from itself), a tag at its address
less the mask at +0x2D0 plus the index's offset, the names' count, data,
size and offsets at +0x20, the string ids' count, data, size and offsets at
+0x30, the name at +0xB0, the scenario's path at +0xD0. Every MCC map has
one index of every tag of the game (23,131); a map's own tags have data, a
tag of shared.map's is listed with none and read from shared.map, the same
index and datum. (Read from the files, as h2_cache.c's reader does.)

The Xbox header (0x800 bytes): 'head', version 8, the index's offset and
size at 0x10/0x14, the tag data's size and the resident size at 0x18/0x1C,
the string ids' count, size, offsets and data at 0x164..0x170, the name at
0x198, the scenario's path at 0x1BC, the names' count, data, size and
offsets at 0x2C0..0x2CC, 'foot' at 0x7FC. A structure descriptor (the
scenario's block at 0x210, 0x44 each): the BSP block's file offset, size and
address, its structure BSP reference at 0x10 and lightmap's at 0x18; the
block's header has the structure BSP's address at +4, the lightmap's at +8,
'sbsp' at +0xC.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "h2_tags.h"
#include "h2_map_storage.h"
#include "../../../common/native/game/native_pages.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
#define H2_TAGS_PROTECT 1
#include <sys/mman.h>
#include <unistd.h>
#endif

/* (host memory: the C library's, never the Xbox address space's heap) */
#undef malloc
#undef calloc
#undef realloc
#undef free

/* ---------- the layouts that differ (h2_xbox_tags.inc's tables, read the
other way: a field at its Xbox offset found at MCC's) */

struct h2x_span
{
	unsigned short mcc, xb, bytes;
};

struct h2x_struct;

struct h2x_block
{
	unsigned short mcc, xb;
	struct h2x_struct const *element;
};

struct h2x_struct
{
	unsigned short mcc_size, xb_size;
	struct h2x_span const *spans;
	short span_count;
	struct h2x_block const *blocks;
	short block_count;
};

struct h2x_group
{
	unsigned long group_tag;
	struct h2x_struct const *root;
};

#define H2X_COUNT(a) ((short)(sizeof(a) / sizeof((a)[0])))
#define H2X_STRUCT(mcc_size, xb_size, spans, blocks) { mcc_size, xb_size, spans, H2X_COUNT(spans), blocks, H2X_COUNT(blocks) }
#define H2X_STRUCT_SPANS(mcc_size, xb_size, spans) { mcc_size, xb_size, spans, H2X_COUNT(spans), NULL, 0 }

#include "h2_xbox_tags.inc"

/* ---------- constants */

enum
{
	H2_HEADER_SIGNATURE = 0x68656164,   /* 'head' */
	H2_FOOTER_SIGNATURE = 0x666f6f74,   /* 'foot' */
	H2_TAGS_SIGNATURE = 0x74616773,     /* 'tags' */
	H2_SBSP_SIGNATURE = 0x73627370,     /* 'sbsp' */
	H2_XBOX_VERSION = 8,
	H2_XBOX_HEADER_SIZE = 0x800,
	H2_MCC_VERSION = 13,
	H2_MCC_HEADER_SIZE = 0x380,
	H2_MCC_CHUNK_SIZE = 0x40000,
	H2_MAXIMUM_TAGS = 0x10000,
	H2_SCENARIO_STRUCTURES = 0x210,
	H2_SCENARIO_STRUCTURE_SIZE = 0x44,
	H2_INDEX_HEADER_SIZE = 0x20,
	H2_INDEX_ENTRY_SIZE = 16,
	H2_GROUP_ENTRY_SIZE = 12,
};

/* ---------- structures */

/* an MCC file: its compressed bytes in place, its image inflated as read */
struct h2_mcc_file
{
	struct native_file_map file;
	struct native_pages pages;
	boolean pages_begun;
	int storage;                        /* (h2_map_storage.h's) */
	unsigned long long whole;
	unsigned long index_offset;
	unsigned long base;                 /* (mask less the index's offset, modulo 2^32) */
	unsigned long long region_offset;   /* (its image's place in the region) */
};

struct h2_tags
{
	enum h2_tags_set set;
	char name[36];
	char scenario[260];
	struct native_tags table;
	unsigned long *sizes;
	long *name_offsets;
	long scenario_index, globals_index;
	unsigned long long open_microseconds;

	/* the string ids: count, the bytes of their text, and where their
	offsets and their text are (the Xbox's: in the file; MCC's: the image) */
	unsigned long string_count, string_size;
	unsigned char const *string_offsets, *string_data;

	/* (the Xbox's) the file whole, in place */
	struct native_file_map file;
	unsigned long long index_file, tag_data_file;
	unsigned long index_size, tag_data_size, tag_data_address;
	long structure_count;
	struct
	{
		unsigned long offset, size, address;
		long structure_tag, lightmap_tag;
		unsigned long structure_address, lightmap_address;
	} structures[H2_TAGS_MAXIMUM_STRUCTURES];
	long structure_selected;

	/* (MCC's) the map's and shared.map's images, side by side in one region */
	struct h2_mcc_file own, shared;
	boolean has_shared;
	unsigned char *region;
	unsigned long long region_size;
	boolean region_mapped;
};

/* ---------- private code */

static unsigned long read_le32(
	unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* (the game's clock: microseconds) */
unsigned long long vita_host_time_us(void);

static unsigned long long microseconds_now(void)
{
	return vita_host_time_us();
}

static void why_set(
	char *why,
	long why_size,
	char const *text)
{
	if (why && why_size > 0)
		snprintf(why, (size_t)why_size, "%s", text);
}

static boolean file_size_of(
	char const *path,
	unsigned long long *size)
{
	FILE *file = fopen(path, "rb");
	long end;

	if (!file)
		return FALSE;
	/* (a map is far smaller than 2 GB: ftell's long is enough) */
	end = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
	fclose(file);
	if (end <= 0)
		return FALSE;
	*size = (unsigned long long)end;
	return TRUE;
}

static boolean file_map_whole(
	struct native_file_map *map,
	char const *directory,
	char const *name)
{
	char path[1024];
	unsigned long long size;

	snprintf(path, sizeof(path), "%s%s.map", directory, name);
	return file_size_of(path, &size) && native_file_map_open(map, path, 0, size, TRUE);
}

/* (MCC) an image's bytes (NULL: not all there, or not inflated) */
static unsigned char const *mcc_image(
	struct h2_mcc_file *file,
	unsigned long long offset,
	unsigned long long size)
{
	return file->pages_begun ? native_pages_read(&file->pages, offset, size) : NULL;
}

/* (MCC) a stored pointer's offset in a file's image (NATIVE_TAG_NO_OFFSET:
not this file's) - the tags' part of it, from the index on */
static unsigned long long mcc_offset(
	struct h2_mcc_file const *file,
	unsigned long pointer,
	unsigned long long size)
{
	unsigned long long at = (unsigned long long)((pointer - file->base) & 0xFFFFFFFFUL);

	if (!file->pages_begun || at < file->index_offset || at > file->whole || size > file->whole - at)
		return (unsigned long long)NATIVE_TAG_NO_OFFSET;
	return at;
}

/* (the Xbox's) a stored pointer's place in the file (0: none): its span's
base subtracted - the tag data's, the loaded BSP's, the index's */
static unsigned long long xbox_offset(
	struct h2_tags const *tags,
	unsigned long pointer,
	unsigned long long size)
{
	unsigned long long at;

	if (!pointer)
		return 0;
	at = (unsigned long long)((pointer - tags->tag_data_address) & 0xFFFFFFFFUL);
	if (at < tags->tag_data_size && size <= tags->tag_data_size - at)
		return tags->tag_data_file + at;
	if (tags->structure_selected != NONE)
	{
		unsigned long address = tags->structures[tags->structure_selected].address;
		unsigned long bsp_size = tags->structures[tags->structure_selected].size;

		at = (unsigned long long)((pointer - address) & 0xFFFFFFFFUL);
		if (at < bsp_size && size <= bsp_size - at)
			return tags->structures[tags->structure_selected].offset + at;
	}
	at = (unsigned long long)((pointer - H2_TAGS_XBOX_BASE) & 0xFFFFFFFFUL);
	if (at < tags->index_size && size <= tags->index_size - at)
		return tags->index_file + at;
	return 0;
}

/* a tag's group's parents from the group table (count entries of 12 bytes:
the group, its parent, its parent's parent) */
static void instance_groups(
	struct native_tag_instance *instance,
	unsigned long group_tag,
	unsigned char const *groups,
	long group_count,
	long *last)
{
	long k;

	instance->group_tags[0] = group_tag;
	instance->group_tags[1] = instance->group_tags[2] = 0xFFFFFFFFUL;
	instance->group_index = 0xFFFF;
	if (!groups)
		return;
	for (k = 0; k < group_count; k++)
	{
		long g = (*last + k) % group_count;
		unsigned char const *entry = groups + H2_GROUP_ENTRY_SIZE * g;

		if (read_le32(entry) == group_tag)
		{
			instance->group_tags[1] = read_le32(entry + 4);
			instance->group_tags[2] = read_le32(entry + 8);
			instance->group_index = (unsigned short)g;
			*last = g;
			return;
		}
	}
}

/* the names table: each tag's offset in names checked to end there, -1 if not */
static boolean names_make(
	struct h2_tags *tags,
	unsigned char const *names,
	unsigned long names_size,
	unsigned char const *offsets,
	long count)
{
	long i;

	tags->name_offsets = malloc((size_t)(count ? count : 1) * sizeof(*tags->name_offsets));
	if (!tags->name_offsets)
		return FALSE;
	for (i = 0; i < count; i++)
	{
		unsigned long at = read_le32(offsets + 4 * i);

		tags->name_offsets[i] = at < names_size && memchr(names + at, 0, names_size - at) ? (long)at : -1;
	}
	tags->table.names = (char const *)names;
	tags->table.names_size = names_size;
	tags->table.name_offsets = tags->name_offsets;
	tags->table.name_count = count;
	return TRUE;
}

static boolean xbox_open(
	struct h2_tags *tags,
	char const *directory,
	char const *name,
	char *why,
	long why_size)
{
	unsigned char const *h, *index, *entries, *groups;
	unsigned long resident, name_count, name_data, name_bytes, name_offsets, string_offsets, string_data;
	unsigned long tags_pointer, groups_pointer, count, group_count;
	unsigned long long size;
	struct native_tag_pointer_rule rule;
	long i, last = 0;

	if (!file_map_whole(&tags->file, directory, name) || tags->file.size < H2_XBOX_HEADER_SIZE)
	{
		why_set(why, why_size, "the map file cannot be opened");
		return FALSE;
	}
	h = tags->file.data;
	size = tags->file.size;
	if (read_le32(h) != H2_HEADER_SIGNATURE || read_le32(h + 4) != H2_XBOX_VERSION || read_le32(h + 0x7FC) != H2_FOOTER_SIGNATURE)
	{
		why_set(why, why_size, "not a Halo 2 Xbox map");
		return FALSE;
	}
	tags->set = _h2_tags_set_xbox;
	memcpy(tags->name, h + 0x198, 31);
	memcpy(tags->scenario, h + 0x1BC, 255);
	tags->index_file = read_le32(h + 0x10);
	tags->index_size = read_le32(h + 0x14);
	tags->tag_data_size = read_le32(h + 0x18);
	resident = read_le32(h + 0x1C);
	tags->string_count = read_le32(h + 0x164);
	tags->string_size = read_le32(h + 0x168);
	string_offsets = read_le32(h + 0x16C);
	string_data = read_le32(h + 0x170);
	name_count = read_le32(h + 0x2C0);
	name_data = read_le32(h + 0x2C4);
	name_bytes = read_le32(h + 0x2C8);
	name_offsets = read_le32(h + 0x2CC);
	tags->tag_data_file = tags->index_file + tags->index_size;
	if (tags->index_size < H2_INDEX_HEADER_SIZE || resident < tags->index_size + tags->tag_data_size ||
		tags->index_file > size || (unsigned long long)tags->index_size + tags->tag_data_size > size - tags->index_file ||
		name_count > H2_MAXIMUM_TAGS || name_data > size || name_bytes > size - name_data || name_offsets > size ||
		4ULL * name_count > size - name_offsets || string_offsets > size || 4ULL * tags->string_count > size - string_offsets ||
		string_data > size || tags->string_size > size - string_data)
	{
		why_set(why, why_size, "its header's sizes are not the file's");
		return FALSE;
	}
	/* (cache_files_load_map: the tag data at the top of the tag memory) */
	tags->tag_data_address = (unsigned long)(H2_TAGS_XBOX_BASE + resident - tags->tag_data_size);
	tags->string_offsets = h + string_offsets;
	tags->string_data = h + string_data;
	index = h + tags->index_file;
	groups_pointer = read_le32(index);
	group_count = read_le32(index + 4);
	tags_pointer = read_le32(index + 8);
	count = read_le32(index + 0x18);
	if (read_le32(index + 0x1C) != H2_TAGS_SIGNATURE || count > H2_MAXIMUM_TAGS || count != name_count ||
		!(entries = xbox_offset(tags, tags_pointer, (unsigned long long)count * H2_INDEX_ENTRY_SIZE) ? h + xbox_offset(tags, tags_pointer, (unsigned long long)count * H2_INDEX_ENTRY_SIZE) : NULL))
	{
		why_set(why, why_size, "its tag index is damaged");
		return FALSE;
	}
	groups = group_count < 0x1000 && xbox_offset(tags, groups_pointer, (unsigned long long)group_count * H2_GROUP_ENTRY_SIZE) ?
		h + xbox_offset(tags, groups_pointer, (unsigned long long)group_count * H2_GROUP_ENTRY_SIZE) : NULL;
	/* (the section is the file: a tag's offset is its place in the file; the
	rule is the tag data's span, the one every tag root is in - h2_tag_pointer
	reads the index's and the BSP's spans too) */
	rule.virtual_base = (unsigned long long)tags->tag_data_address - tags->tag_data_file;
	rule.shift = 0;
	if (!native_tags_begin(&tags->table, h, (unsigned long)size, &rule, (long)count) ||
		!(tags->sizes = calloc((size_t)(count ? count : 1), sizeof(*tags->sizes))) ||
		!names_make(tags, h + name_data, name_bytes, h + name_offsets, (long)count))
	{
		why_set(why, why_size, "out of memory");
		return FALSE;
	}
	for (i = 0; i < (long)count; i++)
	{
		unsigned char const *entry = entries + H2_INDEX_ENTRY_SIZE * i;
		unsigned long group_tag = read_le32(entry), handle = read_le32(entry + 4);
		unsigned long address = read_le32(entry + 8), tag_size = read_le32(entry + 12);
		struct native_tag_instance *instance = &tags->table.instances[i];
		unsigned long long at;

		if (group_tag == 0xFFFFFFFFUL || (handle & 0xFFFF) != (unsigned long)i)
			continue;
		instance_groups(instance, group_tag, groups, (long)group_count, &last);
		instance->salt = (unsigned short)(handle >> 16);
		/* (a structure BSP's and its lightmap's: none until it is loaded) */
		at = address ? xbox_offset(tags, address, tag_size) : 0;
		if (at && at - tags->tag_data_file < tags->tag_data_size)
		{
			instance->offset = (unsigned long)at;
			tags->sizes[i] = tag_size;
		}
	}
	tags->scenario_index = native_tag_index(&tags->table, read_le32(index + 12));
	tags->globals_index = native_tag_index(&tags->table, read_le32(index + 16));
	return TRUE;
}

/* (MCC) a file's map, header and pages set (its image not yet placed) */
static boolean mcc_file_open(
	struct h2_mcc_file *file,
	char const *directory,
	char const *name)
{
	unsigned char const *h;

	if (!file_map_whole(&file->file, directory, name) || file->file.size < H2_MCC_HEADER_SIZE)
		return FALSE;
	h = file->file.data;
	if (read_le32(h) != H2_HEADER_SIGNATURE || read_le32(h + 4) != H2_MCC_VERSION)
		return FALSE;
	file->whole = read_le32(h + 8);
	file->index_offset = read_le32(h + 0x10);
	file->base = (read_le32(h + 0x2D0) - file->index_offset) & 0xFFFFFFFFUL;
	/* (stored whole or in chunks, by the header alone: h2_map_storage.h) */
	file->storage = h2_map_storage(h, (unsigned long)file->file.size, (unsigned long long)file->file.size);
	return file->storage != _h2_map_stored_none && file->index_offset < file->whole;
}

/* (MCC) a file's pages over its place in the region: the header as it is,
then each chunk */
static boolean mcc_file_pages(
	struct h2_mcc_file *file,
	unsigned char *image)
{
	unsigned char const *h = file->file.data;
	unsigned long table = read_le32(h + 0x310), chunks = read_le32(h + 0x314), k;
	unsigned long long at = H2_MCC_HEADER_SIZE;

	/* (stored whole: the file is the image, one page - a chunk table it
	still carries is not its own, h2_map_storage.h) */
	if (file->storage == _h2_map_stored_whole)
	{
		if (!native_pages_begin(&file->pages, &file->file, image, file->whole, 1))
			return FALSE;
		file->pages_begun = TRUE;
		return native_pages_set(&file->pages, 0, NATIVE_PAGE_STORED, 0, file->whole, 0, file->whole);
	}
	if (table > file->file.size || chunks > (file->file.size - table) / 8 ||
		!native_pages_begin(&file->pages, &file->file, image, file->whole, (long)chunks + 1))
	{
		return FALSE;
	}
	file->pages_begun = TRUE;
	if (!native_pages_set(&file->pages, 0, NATIVE_PAGE_STORED, 0, H2_MCC_HEADER_SIZE, 0, H2_MCC_HEADER_SIZE))
		return FALSE;
	for (k = 0; k < chunks; k++)
	{
		unsigned long stored = read_le32(h + table + 8 * k), offset = read_le32(h + table + 8 * k + 4);
		unsigned long long bytes = file->whole - at < H2_MCC_CHUNK_SIZE ? file->whole - at : H2_MCC_CHUNK_SIZE;
		boolean ok;

		if (at >= file->whole)
			return FALSE;
		/* (a chunk stored as it is: its size negative) */
		if (stored & 0x80000000UL)
			ok = native_pages_set(&file->pages, (long)k + 1, NATIVE_PAGE_STORED, offset, (unsigned long)-(long)stored, at, bytes);
		else
			ok = stored > 2 && native_pages_set(&file->pages, (long)k + 1, NATIVE_PAGE_DEFLATE, offset + 2ULL, stored - 2ULL, at, bytes);
		if (!ok)
			return FALSE;
		at += bytes;
	}
	return at == file->whole;
}

static void mcc_file_close(
	struct h2_mcc_file *file)
{
	if (file->pages_begun)
		native_pages_end(&file->pages);
	native_file_map_close(&file->file);
	memset(file, 0, sizeof(*file));
}

static boolean mcc_open(
	struct h2_tags *tags,
	char const *directory,
	char const *name,
	char *why,
	long why_size)
{
	unsigned char const *h, *index, *entries, *groups, *shared_entries = NULL, *p;
	unsigned long name_count, name_data, name_bytes, name_offsets, string_offsets, string_data;
	unsigned long count, group_count, entries_at;
	struct native_tag_pointer_rule rule;
	long i, last = 0;

	if (!mcc_file_open(&tags->own, directory, name))
	{
		why_set(why, why_size, "not a Halo 2 MCC map, or its header is damaged");
		return FALSE;
	}
	tags->set = _h2_tags_set_mcc;
	/* (shared.map, for the tags this one lists without data; shared.map
	itself has none to look for) */
	tags->has_shared = strcmp(name, "shared") != 0 && mcc_file_open(&tags->shared, directory, "shared");
	if (!tags->has_shared)
		mcc_file_close(&tags->shared);
	tags->region_size = tags->own.whole + (tags->has_shared ? tags->shared.whole : 0);
	tags->region = native_pages_image_reserve(tags->region_size, &tags->region_mapped);
	tags->shared.region_offset = tags->own.whole;
	if (!tags->region || !mcc_file_pages(&tags->own, tags->region) ||
		(tags->has_shared && !mcc_file_pages(&tags->shared, tags->region + tags->own.whole)))
	{
		why_set(why, why_size, "its compressed data cannot be read");
		return FALSE;
	}
	h = tags->own.file.data;
	memcpy(tags->name, h + 0xB0, 31);
	memcpy(tags->scenario, h + 0xD0, 255);
	name_count = read_le32(h + 0x20);
	name_data = read_le32(h + 0x24);
	name_bytes = read_le32(h + 0x28);
	name_offsets = read_le32(h + 0x2C);
	tags->string_count = read_le32(h + 0x30);
	string_data = read_le32(h + 0x34);
	tags->string_size = read_le32(h + 0x38);
	string_offsets = read_le32(h + 0x3C);
	index = mcc_image(&tags->own, tags->own.index_offset, H2_INDEX_HEADER_SIZE);
	if (!index || read_le32(index + 0x1C) != H2_TAGS_SIGNATURE)
	{
		why_set(why, why_size, "its tag index is damaged");
		return FALSE;
	}
	group_count = read_le32(index + 4);
	entries_at = read_le32(index + 8);
	count = read_le32(index + 0x18);
	if (count > H2_MAXIMUM_TAGS || count != name_count ||
		!(entries = mcc_image(&tags->own, (unsigned long long)tags->own.index_offset + entries_at, (unsigned long long)count * H2_INDEX_ENTRY_SIZE)) ||
		!(p = mcc_image(&tags->own, name_data, name_bytes)) ||
		!(tags->string_offsets = mcc_image(&tags->own, string_offsets, 4ULL * tags->string_count)) ||
		!(tags->string_data = mcc_image(&tags->own, string_data, tags->string_size)))
	{
		why_set(why, why_size, "its tag index, names or string ids cannot be read");
		return FALSE;
	}
	groups = group_count < 0x1000 ? mcc_image(&tags->own, (unsigned long long)tags->own.index_offset + read_le32(index),
		(unsigned long long)group_count * H2_GROUP_ENTRY_SIZE) : NULL;
	if (tags->has_shared)
	{
		unsigned char const *shared_index = mcc_image(&tags->shared, tags->shared.index_offset, H2_INDEX_HEADER_SIZE);

		if (shared_index && read_le32(shared_index + 0x1C) == H2_TAGS_SIGNATURE && read_le32(shared_index + 0x18) == count)
		{
			shared_entries = mcc_image(&tags->shared, (unsigned long long)tags->shared.index_offset + read_le32(shared_index + 8),
				(unsigned long long)count * H2_INDEX_ENTRY_SIZE);
		}
	}
	/* (the section is the region: the map's image, then shared.map's; the
	rule is the map's own - a shared.map pointer is read by h2_tag_pointer) */
	rule.virtual_base = tags->own.base;
	rule.shift = 0;
	if (!native_tags_begin(&tags->table, tags->region, (unsigned long)tags->region_size, &rule, (long)count) ||
		!(tags->sizes = calloc((size_t)(count ? count : 1), sizeof(*tags->sizes))) ||
		!(p = mcc_image(&tags->own, name_offsets, 4ULL * count)) ||
		!names_make(tags, mcc_image(&tags->own, name_data, name_bytes), name_bytes, p, (long)count))
	{
		why_set(why, why_size, "out of memory");
		return FALSE;
	}
	for (i = 0; i < (long)count; i++)
	{
		unsigned char const *entry = entries + H2_INDEX_ENTRY_SIZE * i;
		unsigned long group_tag = read_le32(entry), handle = read_le32(entry + 4);
		unsigned long address = read_le32(entry + 8), tag_size = read_le32(entry + 12);
		struct native_tag_instance *instance = &tags->table.instances[i];
		unsigned long long at = (unsigned long long)NATIVE_TAG_NO_OFFSET;

		if (group_tag == 0xFFFFFFFFUL || (handle & 0xFFFF) != (unsigned long)i)
			continue;
		instance_groups(instance, group_tag, groups, (long)group_count, &last);
		instance->salt = (unsigned short)(handle >> 16);
		if (address)
		{
			at = mcc_offset(&tags->own, address, tag_size);
		}
		else if (shared_entries && read_le32(shared_entries + H2_INDEX_ENTRY_SIZE * i + 4) == handle &&
			(address = read_le32(shared_entries + H2_INDEX_ENTRY_SIZE * i + 8)) != 0)
		{
			tag_size = read_le32(shared_entries + H2_INDEX_ENTRY_SIZE * i + 12);
			at = mcc_offset(&tags->shared, address, tag_size);
			if (at != (unsigned long long)NATIVE_TAG_NO_OFFSET)
				at += tags->shared.region_offset;
		}
		if (at != (unsigned long long)NATIVE_TAG_NO_OFFSET)
		{
			instance->offset = (unsigned long)at;
			tags->sizes[i] = tag_size;
		}
	}
	tags->scenario_index = native_tag_index(&tags->table, read_le32(index + 12));
	tags->globals_index = native_tag_index(&tags->table, read_le32(index + 16));
	return TRUE;
}

/* (MCC) size bytes at a place in the region, inflated (NULL: not there) */
static void const *mcc_region(
	struct h2_tags *tags,
	unsigned long long at,
	unsigned long long size)
{
	if (at < tags->own.whole)
		return mcc_image(&tags->own, at, size);
	if (tags->has_shared && at - tags->shared.region_offset < tags->shared.whole)
		return mcc_image(&tags->shared, at - tags->shared.region_offset, size);
	return NULL;
}

/* the structure BSPs' descriptors (the scenario's block) */
static unsigned char const *structure_descriptors(
	struct h2_tags *tags,
	long *count)
{
	void const *scenario = h2_tag_get(tags, tags->scenario_index);

	*count = 0;
	if (!scenario || h2_tag_size(tags, tags->scenario_index) < H2_SCENARIO_STRUCTURES + H2_TAG_BLOCK_SIZE)
		return NULL;
	return h2_tag_block(tags, (unsigned char const *)scenario + H2_SCENARIO_STRUCTURES, H2_SCENARIO_STRUCTURE_SIZE, count);
}

/* (the Xbox's) the structure BSP blocks, as the descriptors say */
static void xbox_structures_read(
	struct h2_tags *tags)
{
	long count, k;
	unsigned char const *descriptors = structure_descriptors(tags, &count);

	tags->structure_count = 0;
	for (k = 0; descriptors && k < count && k < H2_TAGS_MAXIMUM_STRUCTURES; k++)
	{
		unsigned char const *d = descriptors + H2_SCENARIO_STRUCTURE_SIZE * k;
		unsigned long offset = read_le32(d), size = read_le32(d + 4), address = read_le32(d + 8);
		unsigned char const *header;

		tags->structures[k].structure_tag = tags->structures[k].lightmap_tag = NONE;
		tags->structures[k].size = 0;
		if (size < 16 || offset > tags->file.size || size > tags->file.size - offset)
			continue;
		header = tags->file.data + offset;
		if (read_le32(header + 12) != H2_SBSP_SIGNATURE)
			continue;
		tags->structures[k].offset = offset;
		tags->structures[k].size = size;
		tags->structures[k].address = address;
		tags->structures[k].structure_address = read_le32(header + 4);
		tags->structures[k].lightmap_address = read_le32(header + 8);
		tags->structures[k].structure_tag = native_tag_index(&tags->table, read_le32(d + 0x14));
		tags->structures[k].lightmap_tag = native_tag_index(&tags->table, read_le32(d + 0x1C));
	}
	tags->structure_count = k;
}

/* (the Xbox's) a loaded BSP's tag pointed into it, or let go */
static void xbox_structure_tag(
	struct h2_tags *tags,
	long index,
	long structure,
	unsigned long address)
{
	unsigned long long at;
	unsigned long bsp_size = tags->structures[structure].size;

	if (index == NONE)
		return;
	at = (unsigned long long)((address - tags->structures[structure].address) & 0xFFFFFFFFUL);
	if (address && at < bsp_size)
	{
		tags->table.instances[index].offset = (unsigned long)(tags->structures[structure].offset + at);
		tags->sizes[index] = (unsigned long)(bsp_size - at);
	}
	else
	{
		tags->table.instances[index].offset = NATIVE_TAG_NO_OFFSET;
		tags->sizes[index] = 0;
	}
}

/* ---------- public code: the map */

struct h2_tags *h2_tags_open(
	char const *maps_directory,
	char const *name,
	char *why,
	long why_size)
{
	struct h2_tags *tags = calloc(1, sizeof(*tags));
	unsigned long long started = microseconds_now();
	unsigned char header[8];
	char path[1024];
	FILE *file;
	boolean opened;

	if (!tags)
	{
		why_set(why, why_size, "out of memory");
		return NULL;
	}
	tags->scenario_index = tags->globals_index = tags->structure_selected = NONE;
	snprintf(path, sizeof(path), "%s%s.map", maps_directory, name);
	file = fopen(path, "rb");
	if (!file || fread(header, 1, sizeof(header), file) != sizeof(header))
	{
		if (file)
			fclose(file);
		why_set(why, why_size, "the map file cannot be opened");
		free(tags);
		return NULL;
	}
	fclose(file);
	opened = read_le32(header + 4) == H2_MCC_VERSION ? mcc_open(tags, maps_directory, name, why, why_size) :
		xbox_open(tags, maps_directory, name, why, why_size);
	if (opened && tags->scenario_index == NONE)
	{
		why_set(why, why_size, "it names no scenario");
		opened = FALSE;
	}
	if (!opened)
	{
		h2_tags_close(tags);
		return NULL;
	}
	if (tags->set == _h2_tags_set_xbox)
	{
		xbox_structures_read(tags);
		/* (a multiplayer level's one BSP loaded, as the game's first
		structure_change would; a campaign's changes it as it plays) */
		if (tags->structure_count > 0)
			h2_tags_structure_select(tags, 0);
	}
	else
	{
		long count;

		structure_descriptors(tags, &count);
		tags->structure_count = count;
		tags->structure_selected = count > 0 ? 0 : NONE;
	}
	tags->open_microseconds = microseconds_now() - started;
	return tags;
}

void h2_tags_close(
	struct h2_tags *tags)
{
	if (!tags)
		return;
	native_tags_end(&tags->table);
	free(tags->sizes);
	free(tags->name_offsets);
	mcc_file_close(&tags->own);
	mcc_file_close(&tags->shared);
	native_pages_image_free(tags->region, tags->region_size, tags->region_mapped);
	native_file_map_close(&tags->file);
	free(tags);
}

enum h2_tags_set h2_tags_set(
	struct h2_tags const *tags)
{
	return tags->set;
}

char const *h2_tags_name(
	struct h2_tags const *tags)
{
	return tags->name;
}

char const *h2_tags_scenario_path(
	struct h2_tags const *tags)
{
	return tags->scenario;
}

struct native_tags *h2_tags_table(
	struct h2_tags *tags)
{
	return &tags->table;
}

long h2_tags_scenario(
	struct h2_tags const *tags)
{
	return tags->scenario_index;
}

long h2_tags_globals(
	struct h2_tags const *tags)
{
	return tags->globals_index;
}

void h2_tags_stats(
	struct h2_tags const *tags,
	struct h2_tags_stats *stats)
{
	memset(stats, 0, sizeof(*stats));
	stats->open_microseconds = tags->open_microseconds;
	stats->mapped_bytes = tags->file.size + tags->own.file.size + tags->shared.file.size;
	stats->image_bytes = tags->region_size;
	stats->inflated_bytes = tags->own.pages.bytes_inflated + tags->shared.pages.bytes_inflated;
	stats->pages_inflated = tags->own.pages.pages_inflated + tags->shared.pages.pages_inflated;
	stats->table_bytes = (unsigned long long)tags->table.count *
		(sizeof(*tags->table.instances) + sizeof(*tags->sizes) + sizeof(*tags->name_offsets));
}

/* ---------- public code: tags and fields */

void const *h2_tag_get(
	struct h2_tags *tags,
	long index)
{
	unsigned long offset;

	if (index == NONE)
		return NULL;
	index = (long)(unsigned short)index;
	if (index >= tags->table.count || (offset = tags->table.instances[index].offset) == NATIVE_TAG_NO_OFFSET)
		return NULL;
	if (tags->set == _h2_tags_set_mcc)
		return mcc_region(tags, offset, tags->sizes[index]);
	return native_tag_bytes(&tags->table, offset, tags->sizes[index]);
}

unsigned long h2_tag_size(
	struct h2_tags const *tags,
	long index)
{
	if (index == NONE)
		return 0;
	index = (long)(unsigned short)index;
	return index < tags->table.count ? tags->sizes[index] : 0;
}

void const *h2_tag_try_get(
	struct h2_tags *tags,
	unsigned long group_tag,
	unsigned long datum)
{
	long index = native_tag_index(&tags->table, datum);

	if (index == NONE || !native_tag_is_group(&tags->table, index, group_tag))
		return NULL;
	return h2_tag_get(tags, index);
}

void const *h2_tag_pointer(
	struct h2_tags *tags,
	unsigned long pointer,
	unsigned long long size)
{
	pointer &= 0xFFFFFFFFUL;
	if (!pointer)
		return NULL;
	if (tags->set == _h2_tags_set_mcc)
	{
		unsigned long long at = mcc_offset(&tags->own, pointer, size);

		if (at != (unsigned long long)NATIVE_TAG_NO_OFFSET)
			return mcc_image(&tags->own, at, size);
		at = tags->has_shared ? mcc_offset(&tags->shared, pointer, size) : (unsigned long long)NATIVE_TAG_NO_OFFSET;
		return at != (unsigned long long)NATIVE_TAG_NO_OFFSET ? mcc_image(&tags->shared, at, size) : NULL;
	}
	{
		unsigned long long at = xbox_offset(tags, pointer, size);

		return at ? tags->file.data + at : NULL;
	}
}

unsigned long h2_tag_u32(
	void const *p,
	unsigned long at)
{
	return read_le32((unsigned char const *)p + at);
}

short h2_tag_s16(
	void const *p,
	unsigned long at)
{
	unsigned char const *b = (unsigned char const *)p + at;

	return (short)(b[0] | (b[1] << 8));
}

float h2_tag_real(
	void const *p,
	unsigned long at)
{
	unsigned long bits = read_le32((unsigned char const *)p + at);
	unsigned int word = (unsigned int)bits;
	float value;

	memcpy(&value, &word, sizeof(value));
	return value;
}

void const *h2_tag_block(
	struct h2_tags *tags,
	void const *field,
	unsigned long element_size,
	long *count)
{
	long n;
	void const *elements;

	*count = 0;
	if (!field)
		return NULL;
	n = (long)(int)h2_tag_u32(field, 0);
	if (n <= 0 || n > H2_TAG_COUNT_MAXIMUM || !element_size)
		return NULL;
	elements = h2_tag_pointer(tags, h2_tag_u32(field, 4), (unsigned long long)n * element_size);
	if (elements)
		*count = n;
	return elements;
}

void const *h2_tag_block_element(
	struct h2_tags *tags,
	void const *field,
	long index,
	unsigned long element_size)
{
	long count;
	unsigned char const *elements = h2_tag_block(tags, field, element_size, &count);

	if (!elements || index < 0 || index >= count)
		return NULL;
	return elements + (unsigned long long)index * element_size;
}

long h2_tag_reference(
	struct h2_tags const *tags,
	void const *field)
{
	return field ? native_tag_index(&tags->table, h2_tag_u32(field, 4)) : NONE;
}

unsigned long h2_tag_reference_group(
	void const *field)
{
	unsigned long group = field ? h2_tag_u32(field, 0) : 0;

	return group == 0xFFFFFFFFUL ? 0 : group;
}

char const *h2_tags_string(
	struct h2_tags *tags,
	unsigned long string_id)
{
	unsigned long index = string_id & 0xFFFFFFUL, at;

	string_id &= 0xFFFFFFFFUL;
	if (!string_id || string_id == 0xFFFFFFFFUL || index >= tags->string_count || !tags->string_offsets || !tags->string_data)
		return "";
	at = read_le32(tags->string_offsets + 4 * index);
	if (at >= tags->string_size || !memchr(tags->string_data + at, 0, tags->string_size - at))
		return "";
	return (char const *)tags->string_data + at;
}

/* ---------- public code: structure BSPs */

long h2_tags_structure_count(
	struct h2_tags *tags)
{
	return tags->structure_count;
}

boolean h2_tags_structure_select(
	struct h2_tags *tags,
	long index)
{
	long previous = tags->structure_selected;

	if (index < 0 || index >= tags->structure_count)
		return FALSE;
	if (tags->set == _h2_tags_set_mcc)
	{
		tags->structure_selected = index;
		return TRUE;
	}
	if (!tags->structures[index].size)
		return FALSE;
	/* (cache_files_unload_structure_bsp, then cache_files_load_structure_bsp:
	the old one's tags have no data, the new one's point into it) */
	if (previous != NONE && previous != index)
	{
		xbox_structure_tag(tags, tags->structures[previous].structure_tag, previous, 0);
		xbox_structure_tag(tags, tags->structures[previous].lightmap_tag, previous, 0);
	}
	tags->structure_selected = index;
	xbox_structure_tag(tags, tags->structures[index].structure_tag, index, tags->structures[index].structure_address);
	xbox_structure_tag(tags, tags->structures[index].lightmap_tag, index, tags->structures[index].lightmap_address);
	return TRUE;
}

long h2_tags_structure_selected(
	struct h2_tags const *tags)
{
	return tags->structure_selected;
}

/* ---------- public code: words of the game's own */

boolean h2_tags_word_set(
	struct h2_tags *tags,
	void const *field,
	unsigned long bits)
{
	unsigned char const *p = (unsigned char const *)field;
	unsigned char *w;

	if (!p)
		return FALSE;
	if (tags->set == _h2_tags_set_mcc)
	{
		unsigned long long at;

		if (p < tags->region || p + 4 > tags->region + tags->region_size)
			return FALSE;
		at = (unsigned long long)(p - tags->region);
		/* (its pages inflated first, so they are never inflated over it) */
		if (!(w = (unsigned char *)mcc_region(tags, at, 4)))
			return FALSE;
	}
	else
	{
		if (p < tags->file.data || p + 4 > tags->file.data + tags->file.size)
			return FALSE;
		w = (unsigned char *)p;
	}
#if defined(H2_TAGS_PROTECT)
	/* (the Xbox's file mapped read-only and private: the page made writable,
	written - the system copies it, the file is untouched - and made read
	only again) */
	if (tags->set == _h2_tags_set_xbox && tags->file.mapped)
	{
		long page = sysconf(_SC_PAGESIZE);
		unsigned char *first, *last;

		if (page <= 0)
			page = 4096;
		first = (unsigned char *)((size_t)w & ~(size_t)(page - 1));
		last = (unsigned char *)((size_t)(w + 3) & ~(size_t)(page - 1));
		if (mprotect(first, (size_t)(last - first) + (size_t)page, PROT_READ | PROT_WRITE) != 0)
			return FALSE;
		w[0] = (unsigned char)bits;
		w[1] = (unsigned char)(bits >> 8);
		w[2] = (unsigned char)(bits >> 16);
		w[3] = (unsigned char)(bits >> 24);
		mprotect(first, (size_t)(last - first) + (size_t)page, PROT_READ);
		return TRUE;
	}
#endif
	/* (a mapping this build cannot make writable) */
	if (tags->set == _h2_tags_set_xbox && tags->file.mapped)
		return FALSE;
	w[0] = (unsigned char)bits;
	w[1] = (unsigned char)(bits >> 8);
	w[2] = (unsigned char)(bits >> 16);
	w[3] = (unsigned char)(bits >> 24);
	return TRUE;
}

/* ---------- public code: the layouts that differ */

struct h2_tag_layout const *h2_tag_layout_root(
	struct h2_tags const *tags,
	unsigned long group_tag)
{
	short g;

	if (tags->set != _h2_tags_set_mcc)
		return NULL;
	for (g = 0; g < H2X_COUNT(h2x_groups); g++)
	{
		if (h2x_groups[g].group_tag == group_tag)
			return (struct h2_tag_layout const *)h2x_groups[g].root;
	}
	return NULL;
}

struct h2_tag_layout const *h2_tag_layout_block(
	struct h2_tag_layout const *layout,
	unsigned long xbox_offset)
{
	struct h2x_struct const *table = (struct h2x_struct const *)layout;
	short k;

	for (k = 0; table && k < table->block_count; k++)
	{
		if (table->blocks[k].xb == xbox_offset)
			return (struct h2_tag_layout const *)table->blocks[k].element;
	}
	return NULL;
}

unsigned long h2_tag_layout_size(
	struct h2_tag_layout const *layout,
	unsigned long xbox_size)
{
	return layout ? ((struct h2x_struct const *)layout)->mcc_size : xbox_size;
}

void const *h2_tag_layout_field(
	struct h2_tag_layout const *layout,
	void const *structure,
	unsigned long xbox_offset,
	unsigned long size)
{
	struct h2x_struct const *table = (struct h2x_struct const *)layout;
	short k;

	if (!structure)
		return NULL;
	if (!table)
		return (unsigned char const *)structure + xbox_offset;
	for (k = 0; k < table->block_count; k++)
	{
		if (table->blocks[k].xb == xbox_offset && size <= H2_TAG_BLOCK_SIZE)
			return (unsigned char const *)structure + table->blocks[k].mcc;
	}
	for (k = 0; k < table->span_count; k++)
	{
		struct h2x_span const *span = &table->spans[k];

		if (xbox_offset >= span->xb && xbox_offset + size <= (unsigned long)span->xb + span->bytes &&
			span->mcc + (xbox_offset - span->xb) + size <= table->mcc_size)
		{
			return (unsigned char const *)structure + span->mcc + (xbox_offset - span->xb);
		}
	}
	return NULL;
}
