/*
NATIVE_TAGS.C

A title's tags read where they lie (native_tags.h): files held in place,
the tag instance table, the network ids by name.

tag_get, tag_try_and_get and the tag iterator follow the Halo 3 engine's
(Aaron Summers' Halo 3 decomp, summers-aaron, commit f0728e3:
include/tag_files/tag_groups.h tag_get; tu/blamlibxbox/cache_files.cpp
tag_instance_try_and_get, tag_try_and_get_unsafe, tag_iterator_next): a tag
is its instance's definition, a datum's salt is checked against its
instance's, and a group matches a tag of it or of a group under it (the
group table's three tags). Here the definition is an offset in the mapped
section, every one checked against it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

/* (the game's units are built as ANSI C; the file layer below wants the
system's POSIX calls) */
#undef _ANSI_SOURCE
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif

#include "native_tags.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
#define NATIVE_TAGS_MAPPING 0
#elif defined(_WIN32)
#define NATIVE_TAGS_MAPPING 1
#include <windows.h>
#else
#define NATIVE_TAGS_MAPPING 1
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

/* (host memory: the C library's, never the Xbox address space's heap) */
#undef malloc
#undef calloc
#undef realloc
#undef free

/* ---------- private code */

static unsigned long native_fnv_byte(
	unsigned long hash,
	unsigned char byte)
{
	return ((hash ^ byte) * 16777619UL) & 0xFFFFFFFFUL;
}

static boolean native_file_read_whole(
	struct native_file_map *map,
	char const *path,
	unsigned long long offset,
	unsigned long long size)
{
	FILE *file = fopen(path, "rb");
	unsigned char *bytes;
	boolean read = FALSE;

	if (!file)
		return FALSE;
	if (size < (unsigned long long)((size_t)-1) && (bytes = malloc((size_t)size + 1)) != NULL)
	{
#ifdef _WIN32
		read = _fseeki64(file, (long long)offset, SEEK_SET) == 0;
#else
		/* (a map is under 2 GB: the cache readers seek the same way) */
		read = offset < 0x7FFFFFFFULL && fseek(file, (long)offset, SEEK_SET) == 0;
#endif
		read = read && fread(bytes, 1, (size_t)size, file) == (size_t)size;
		if (read)
		{
			map->data = bytes;
			map->size = size;
			map->base = bytes;
			map->base_size = size;
			map->mapped = FALSE;
		}
		else
		{
			free(bytes);
		}
	}
	fclose(file);
	return read;
}

/* ---------- public code: files in place */

boolean native_file_mapping_available(void)
{
	return NATIVE_TAGS_MAPPING ? TRUE : FALSE;
}

boolean native_file_map_open(
	struct native_file_map *map,
	char const *path,
	unsigned long long offset,
	unsigned long long size,
	boolean allow_mapping)
{
	memset(map, 0, sizeof(*map));
	if (!path || !size)
		return FALSE;
	if (!allow_mapping || !NATIVE_TAGS_MAPPING)
		return native_file_read_whole(map, path, offset, size);
#if NATIVE_TAGS_MAPPING && defined(_WIN32)
	{
		HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		HANDLE mapping;
		SYSTEM_INFO system;
		LARGE_INTEGER length;
		unsigned long long start, within;
		void *view;

		if (file == INVALID_HANDLE_VALUE)
			return FALSE;
		if (!GetFileSizeEx(file, &length) || offset > (unsigned long long)length.QuadPart ||
			size > (unsigned long long)length.QuadPart - offset)
		{
			CloseHandle(file);
			return FALSE;
		}
		mapping = CreateFileMappingA(file, NULL, PAGE_READONLY, 0, 0, NULL);
		CloseHandle(file);
		if (!mapping)
			return native_file_read_whole(map, path, offset, size);
		GetSystemInfo(&system);
		within = offset % system.dwAllocationGranularity;
		start = offset - within;
		view = MapViewOfFile(mapping, FILE_MAP_READ, (DWORD)(start >> 32), (DWORD)(start & 0xFFFFFFFFUL), (SIZE_T)(size + within));
		if (!view)
		{
			CloseHandle(mapping);
			return native_file_read_whole(map, path, offset, size);
		}
		map->handle = mapping;
		map->base = view;
		map->base_size = size + within;
		map->data = (unsigned char const *)view + within;
		map->size = size;
		map->mapped = TRUE;
		return TRUE;
	}
#elif NATIVE_TAGS_MAPPING
	{
		int fd = open(path, O_RDONLY);
		off_t length;
		long page = sysconf(_SC_PAGESIZE);
		unsigned long long within, start;
		void *view;

		if (fd < 0)
			return FALSE;
		length = fd < 0 ? -1 : lseek(fd, 0, SEEK_END);
		if (length < 0 || (unsigned long long)length < offset || size > (unsigned long long)length - offset)
		{
			close(fd);
			return FALSE;
		}
		if (page <= 0)
			page = 4096;
		within = offset % (unsigned long long)page;
		start = offset - within;
		view = mmap(NULL, (size_t)(size + within), PROT_READ, MAP_PRIVATE, fd, (off_t)start);
		close(fd);
		if (view == MAP_FAILED)
			return native_file_read_whole(map, path, offset, size);
		map->base = view;
		map->base_size = size + within;
		map->data = (unsigned char const *)view + within;
		map->size = size;
		map->mapped = TRUE;
		return TRUE;
	}
#endif
	return FALSE;
}

void native_file_map_close(
	struct native_file_map *map)
{
	if (!map->base)
		return;
	if (!map->mapped)
	{
		free(map->base);
	}
#if NATIVE_TAGS_MAPPING && defined(_WIN32)
	else
	{
		UnmapViewOfFile(map->base);
		if (map->handle)
			CloseHandle((HANDLE)map->handle);
	}
#elif NATIVE_TAGS_MAPPING
	else
	{
		munmap(map->base, (size_t)map->base_size);
	}
#endif
	memset(map, 0, sizeof(*map));
}

void native_file_map_release(
	struct native_file_map *map)
{
	if (!map->base || !map->mapped)
		return;
#if NATIVE_TAGS_MAPPING && !defined(_WIN32)
	/* (Windows trims a view's clean pages from the working set itself) */
	madvise(map->base, (size_t)map->base_size, MADV_DONTNEED);
#endif
}

/* ---------- public code: the tag table */

boolean native_tags_begin(
	struct native_tags *tags,
	unsigned char const *section,
	unsigned long section_size,
	struct native_tag_pointer_rule const *pointers,
	long count)
{
	long i;

	memset(tags, 0, sizeof(*tags));
	if (count < 0 || count > 0x10000)
		return FALSE;
	tags->section = section;
	tags->section_size = section_size;
	if (pointers)
		tags->pointers = *pointers;
	tags->instances = calloc((size_t)(count ? count : 1), sizeof(*tags->instances));
	if (!tags->instances)
		return FALSE;
	tags->count = count;
	for (i = 0; i < count; i++)
	{
		tags->instances[i].group_tags[0] = tags->instances[i].group_tags[1] = tags->instances[i].group_tags[2] = 0xFFFFFFFFUL;
		tags->instances[i].offset = NATIVE_TAG_NO_OFFSET;
		tags->instances[i].group_index = 0xFFFF;
	}
	return TRUE;
}

void native_tags_end(
	struct native_tags *tags)
{
	free(tags->instances);
	free(tags->keys);
	free(tags->key_slots);
	memset(tags, 0, sizeof(*tags));
}

unsigned long native_tag_offset(
	struct native_tags const *tags,
	unsigned long pointer,
	unsigned long long size)
{
	unsigned long long address = (unsigned long long)(pointer & 0xFFFFFFFFUL) << tags->pointers.shift, at;

	if (!pointer || address < tags->pointers.virtual_base)
		return NATIVE_TAG_NO_OFFSET;
	at = address - tags->pointers.virtual_base;
	if (at >= tags->section_size || size > tags->section_size - at)
		return NATIVE_TAG_NO_OFFSET;
	return (unsigned long)at;
}

void const *native_tag_bytes(
	struct native_tags const *tags,
	unsigned long offset,
	unsigned long long size)
{
	if (!tags->section || offset == NATIVE_TAG_NO_OFFSET || offset > tags->section_size || size > tags->section_size - offset)
		return NULL;
	return tags->section + offset;
}

void const *native_tag_get(
	struct native_tags const *tags,
	long index)
{
	if (index == NONE)
		return NULL;
	index = (long)(unsigned short)index;
	if (index >= tags->count)
		return NULL;
	return native_tag_bytes(tags, tags->instances[index].offset, 0);
}

long native_tag_index(
	struct native_tags const *tags,
	unsigned long datum)
{
	long index = (long)(datum & 0xFFFF);

	if ((datum & 0xFFFFFFFFUL) == 0xFFFFFFFFUL || index >= tags->count ||
		tags->instances[index].salt != (unsigned short)((datum >> 16) & 0xFFFF))
	{
		return NONE;
	}
	return index;
}

unsigned long native_tag_datum(
	struct native_tags const *tags,
	long index)
{
	if (index < 0 || index >= tags->count)
		return 0xFFFFFFFFUL;
	return ((unsigned long)tags->instances[index].salt << 16) | (unsigned long)index;
}

unsigned long native_tag_group(
	struct native_tags const *tags,
	long index)
{
	if (index < 0 || index >= tags->count || tags->instances[index].group_tags[0] == 0xFFFFFFFFUL)
		return 0;
	return tags->instances[index].group_tags[0];
}

boolean native_tag_is_group(
	struct native_tags const *tags,
	long index,
	unsigned long group_tag)
{
	struct native_tag_instance const *instance;

	if (index < 0 || index >= tags->count)
		return FALSE;
	instance = &tags->instances[index];
	if (instance->group_tags[0] == 0xFFFFFFFFUL)
		return FALSE;
	return group_tag == 0xFFFFFFFFUL || instance->group_tags[0] == group_tag || instance->group_tags[1] == group_tag ||
		instance->group_tags[2] == group_tag;
}

void const *native_tag_try_get(
	struct native_tags const *tags,
	unsigned long group_tag,
	unsigned long datum)
{
	long index = native_tag_index(tags, datum);

	if (index == NONE || !native_tag_is_group(tags, index, group_tag))
		return NULL;
	return native_tag_get(tags, index);
}

char const *native_tag_name(
	struct native_tags const *tags,
	long index)
{
	long at;

	if (!tags->names || !tags->name_offsets || index < 0 || index >= tags->name_count)
		return "";
	at = tags->name_offsets[index];
	if (at < 0 || (unsigned long)at >= tags->names_size)
		return "";
	return tags->names + at;
}

long native_tag_next(
	struct native_tags const *tags,
	unsigned long group_tag,
	long *next)
{
	while (*next >= 0 && *next < tags->count)
	{
		long index = (*next)++;

		if (tags->instances[index].offset != NATIVE_TAG_NO_OFFSET && native_tag_is_group(tags, index, group_tag))
			return index;
	}
	return NONE;
}

long native_tag_find(
	struct native_tags const *tags,
	unsigned long group_tag,
	char const *name)
{
	long i;

	for (i = 0; i < tags->count; i++)
	{
		if (tags->instances[i].offset == NATIVE_TAG_NO_OFFSET || tags->instances[i].group_tags[0] == 0xFFFFFFFFUL)
			continue;
		if (group_tag != 0xFFFFFFFFUL && tags->instances[i].group_tags[0] != group_tag)
			continue;
		if (!name || !strcmp(native_tag_name(tags, i), name))
			return i;
	}
	return NONE;
}

/* ---------- public code: network ids by name */

unsigned long native_tag_key(
	unsigned long group_tag,
	char const *name)
{
	unsigned long hash = 2166136261UL;
	int i;

	for (i = 3; i >= 0; i--)
		hash = native_fnv_byte(hash, (unsigned char)((group_tag >> (8 * i)) & 0xFF));
	for (; name && *name; name++)
		hash = native_fnv_byte(hash, (unsigned char)tolower((unsigned char)*name));
	/* (never NONE's bits, nor 0) */
	if (hash == 0xFFFFFFFFUL || !hash)
		hash = 1;
	return hash;
}

unsigned long native_tag_key_again(
	unsigned long key,
	long occurrence)
{
	char number[24];

	snprintf(number, sizeof(number), "#%ld", occurrence);
	return native_tag_key(key, number);
}

static boolean native_tag_keys_make(
	struct native_tags *tags)
{
	long slot_count, i;

	if (tags->keys)
		return TRUE;
	for (slot_count = 64; slot_count < 2 * tags->count; slot_count *= 2)
		;
	tags->keys = calloc((size_t)(tags->count ? tags->count : 1), sizeof(*tags->keys));
	tags->key_slots = calloc((size_t)slot_count, sizeof(*tags->key_slots));
	if (!tags->keys || !tags->key_slots)
	{
		free(tags->keys);
		free(tags->key_slots);
		tags->keys = NULL;
		tags->key_slots = NULL;
		return FALSE;
	}
	tags->key_mask = (unsigned long)slot_count - 1;
	tags->key_duplicates = 0;
	for (i = 0; i < tags->count; i++)
	{
		unsigned long key, slot;
		long occurrence;

		tags->keys[i] = NATIVE_TAG_NO_KEY;
		if (tags->instances[i].offset == NATIVE_TAG_NO_OFFSET || tags->instances[i].group_tags[0] == 0xFFFFFFFFUL)
			continue;
		key = native_tag_key(tags->instances[i].group_tags[0], native_tag_name(tags, i));
		/* (a second tag of one group and name: keyed again by its count, as
		Halo 2's keys are, so each tag has its own) */
		for (occurrence = 0;; occurrence++)
		{
			for (slot = key & tags->key_mask; tags->key_slots[slot]; slot = (slot + 1) & tags->key_mask)
			{
				if (tags->keys[tags->key_slots[slot] - 1] == key)
					break;
			}
			if (!tags->key_slots[slot])
				break;
			if (!occurrence)
				tags->key_duplicates++;
			key = native_tag_key_again(key, occurrence + 1);
		}
		tags->keys[i] = key;
		tags->key_slots[slot] = i + 1;
	}
	return TRUE;
}

long native_tag_find_key(
	struct native_tags *tags,
	unsigned long key)
{
	unsigned long slot;

	if (key == NATIVE_TAG_NO_KEY || !native_tag_keys_make(tags))
		return NONE;
	for (slot = key & tags->key_mask; tags->key_slots[slot]; slot = (slot + 1) & tags->key_mask)
	{
		long index = tags->key_slots[slot] - 1;

		if (tags->keys[index] == key)
			return index;
	}
	return NONE;
}

unsigned long native_tag_index_key(
	struct native_tags *tags,
	long index)
{
	if (index < 0 || index >= tags->count || !native_tag_keys_make(tags))
		return NATIVE_TAG_NO_KEY;
	return tags->keys[index];
}
