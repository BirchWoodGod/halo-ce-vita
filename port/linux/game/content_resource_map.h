/*
CONTENT_RESOURCE_MAP.H

A resource map (bitmaps.map, sounds.map, loc.map: Custom Edition's, Halo PC
retail's, HaloMD's, MCC's), read once, header-only: its 16-byte header (its
type: 1 bitmaps, 2 sounds, 3 strings and fonts; the offsets of its paths and
of its table; how many resources) and each 12-byte entry of its table (its
path's offset in the paths, its size, its offset in the file), all
little-endian on every processor, and the table as a reader keeps it, with
the ways each looks a resource up in it (by its path, by where it is). What a
loader takes of one (how many, how large, what it does with a bad entry) and
where it looks when a resource isn't there (Custom Edition's for a HaloMD
map, MCC's shared sets for a Workshop item) stay its own; the checks here are
the ones every reader makes the same way. C89 too.
*/

#ifndef CONTENT_RESOURCE_MAP_H
#define CONTENT_RESOURCE_MAP_H

#include "content_bytes.h"

/* ---------- constants */

#define CONTENT_RESOURCE_HEADER_SIZE 16
#define CONTENT_RESOURCE_ENTRY_SIZE 12

enum
{
	CONTENT_RESOURCE_BITMAPS = 1,
	CONTENT_RESOURCE_SOUNDS = 2,
	CONTENT_RESOURCE_STRINGS = 3
};

/* ---------- types */

struct content_resource_header
{
	uint32_t type;
	uint32_t paths_offset;
	uint32_t table_offset;
	uint32_t count;
};

/* (as it is in the file: a table read whole into an array of these is read
in place by content_resource_table_read) */
struct content_resource_entry
{
	uint32_t path_offset;
	uint32_t size;
	uint32_t offset;
};

/* a resource map's table as a reader keeps it: its entries, read whole
(content_resource_table_read), and its paths, paths_size bytes with a
terminator after them (paths[paths_size] is 0), or NULL when they weren't
read. What else a reader keeps (its file, its rules) is its own. */
struct content_resource_table
{
	struct content_resource_entry *entries;
	uint32_t count;
	char *paths;
	uint32_t paths_size;
};

typedef char content_resource_entry_size_check[sizeof(struct content_resource_entry) == CONTENT_RESOURCE_ENTRY_SIZE ?
	1 : -1];

/* ---------- code */

/* a resource map's header, from its first CONTENT_RESOURCE_HEADER_SIZE bytes */
CONTENT_BYTES_INLINE void content_resource_header_read(const void *bytes, struct content_resource_header *header)
{
	const unsigned char *at = (const unsigned char *)bytes;

	header->type = content_u32le(at);
	header->paths_offset = content_u32le(at + 4);
	header->table_offset = content_u32le(at + 8);
	header->count = content_u32le(at + 12);
}

/* one entry of its table, from its CONTENT_RESOURCE_ENTRY_SIZE bytes */
CONTENT_BYTES_INLINE void content_resource_entry_read(const void *bytes, struct content_resource_entry *entry)
{
	const unsigned char *at = (const unsigned char *)bytes;

	entry->path_offset = content_u32le(at);
	entry->size = content_u32le(at + 4);
	entry->offset = content_u32le(at + 8);
}

/* count entries as the file has them, read whole into entries: each made
this processor's numbers, in place */
CONTENT_BYTES_INLINE void content_resource_table_read(struct content_resource_entry *entries, uint32_t count)
{
	uint32_t index;

	for (index = 0; index < count; index++)
	{
		struct content_resource_entry entry;

		content_resource_entry_read(&entries[index], &entry);
		entries[index] = entry;
	}
}

/* whether the header's paths come before its table, and its table (count
entries) is all in a file of file_size bytes */
CONTENT_BYTES_INLINE int content_resource_header_within(const struct content_resource_header *header,
	uint32_t file_size)
{
	return header->paths_offset <= header->table_offset && header->table_offset <= file_size &&
		header->count <= (file_size - header->table_offset) / CONTENT_RESOURCE_ENTRY_SIZE;
}

/* an entry's path: NULL when the paths weren't read or its offset is past
them */
CONTENT_BYTES_INLINE const char *content_resource_path(const struct content_resource_table *table, uint32_t index)
{
	uint32_t offset = table->entries[index].path_offset;

	return table->paths && offset < table->paths_size ? table->paths + offset : NULL;
}

/* the first entry whose path is name (compare: the reader's own, strcmp or
_stricmp), or -1 */
CONTENT_BYTES_INLINE long content_resource_find(const struct content_resource_table *table, const char *name,
	int (*compare)(const char *, const char *))
{
	uint32_t index;

	for (index = 0; index < table->count; index++)
	{
		const char *path = content_resource_path(table, index);

		if (path && !compare(path, name))
			return (long)index;
	}
	return -1;
}

/* the only entry whose path is name: -1 when none is, -2 when more than
one is */
CONTENT_BYTES_INLINE long content_resource_find_only(const struct content_resource_table *table, const char *name,
	int (*compare)(const char *, const char *))
{
	long found = content_resource_find(table, name, compare);
	uint32_t index;

	for (index = (uint32_t)found + 1; found >= 0 && index < table->count; index++)
	{
		const char *path = content_resource_path(table, index);

		if (path && !compare(path, name))
			return -2;
	}
	return found;
}

/* whether size bytes at offset lie within the resource */
CONTENT_BYTES_INLINE int content_resource_holds(const struct content_resource_entry *entry, uint32_t offset,
	uint32_t size)
{
	return offset >= entry->offset && size <= entry->size && offset - entry->offset <= entry->size - size;
}

/* entries in the order of where they are, then of their size (for qsort) */
CONTENT_BYTES_INLINE int content_resource_offset_compare(const void *a, const void *b)
{
	const struct content_resource_entry *first = (const struct content_resource_entry *)a;
	const struct content_resource_entry *second = (const struct content_resource_entry *)b;

	if (first->offset != second->offset)
		return first->offset < second->offset ? -1 : 1;
	if (first->size != second->size)
		return first->size < second->size ? -1 : 1;
	return 0;
}

/* of count entries in that order, the first at offset or past it (count if
none is) */
CONTENT_BYTES_INLINE uint32_t content_resource_first_at(const struct content_resource_entry *entries, uint32_t count,
	uint32_t offset)
{
	uint32_t low = 0, high = count;

	while (low < high)
	{
		uint32_t middle = low + (high - low) / 2;

		if (entries[middle].offset < offset)
			low = middle + 1;
		else
			high = middle;
	}
	return low;
}

#endif
